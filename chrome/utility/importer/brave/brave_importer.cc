// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/utility/importer/brave/brave_importer.h"

#include <windows.h>
#include <wincrypt.h>

#include <stdint.h>

#include <algorithm>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "base/base64.h"
#include "base/containers/span.h"
#include "base/files/file_util.h"
#include "base/json/json_reader.h"
#include "base/logging.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "base/win/scoped_localalloc.h"
#include "chrome/common/importer/importer_bridge.h"
#include "chrome/grit/generated_resources.h"
#include "chrome/utility/importer/brave/brave_bookmark_parser.h"
#include "components/user_data_importer/common/imported_bookmark_entry.h"
#include "components/user_data_importer/common/importer_data_types.h"
#include "components/user_data_importer/common/importer_url_row.h"
#include "crypto/aead.h"
#include "sql/database.h"
#include "sql/statement.h"
#include "url/gurl.h"

namespace {

inline constexpr sql::Database::Tag kBraveDatabaseTag{"BraveImporter"};

constexpr std::string_view kDpapiKeyPrefix = "DPAPI";
constexpr std::string_view kV10Prefix = "v10";

std::optional<std::string> DecryptWithDpapi(std::string_view ciphertext) {
  if (ciphertext.empty() ||
      ciphertext.size() > std::numeric_limits<DWORD>::max()) {
    return std::nullopt;
  }

  DATA_BLOB input = {};
  input.pbData =
      const_cast<BYTE*>(reinterpret_cast<const BYTE*>(ciphertext.data()));
  input.cbData = static_cast<DWORD>(ciphertext.size());

  DATA_BLOB output = {};
  if (!::CryptUnprotectData(&input, nullptr, nullptr, nullptr, nullptr,
                            CRYPTPROTECT_UI_FORBIDDEN, &output)) {
    return std::nullopt;
  }

  auto local_alloc = base::win::TakeLocalAlloc(output.pbData);
  if (output.cbData == 0) {
    return std::string();
  }
  std::string result(reinterpret_cast<const char*>(local_alloc.get()),
                      output.cbData);
  // Best-effort scrub of the LocalAlloc buffer before it's freed, since it
  // may hold the raw master key or a plaintext password.
  SecureZeroMemory(local_alloc.get(), output.cbData);
  return result;
}

std::optional<std::vector<uint8_t>> ReadBraveEncryptionKey(
    const base::FilePath& user_data_path) {
  std::string local_state_json;
  if (!base::ReadFileToString(user_data_path.AppendASCII("Local State"),
                               &local_state_json)) {
    return std::nullopt;
  }

  std::optional<base::DictValue> local_state =
      base::JSONReader::ReadDict(local_state_json, base::JSON_PARSE_RFC);
  if (!local_state) {
    return std::nullopt;
  }

  const base::DictValue* os_crypt = local_state->FindDict("os_crypt");
  const std::string* encrypted_key =
      os_crypt ? os_crypt->FindString("encrypted_key") : nullptr;
  if (!encrypted_key) {
    return std::nullopt;
  }

  std::optional<std::vector<uint8_t>> decoded_key =
      base::Base64Decode(*encrypted_key);
  if (!decoded_key || decoded_key->size() <= kDpapiKeyPrefix.size() ||
      !std::equal(kDpapiKeyPrefix.begin(), kDpapiKeyPrefix.end(),
                  decoded_key->begin())) {
    return std::nullopt;
  }

  const std::string encrypted_key_data(
      reinterpret_cast<const char*>(decoded_key->data() +
                                     kDpapiKeyPrefix.size()),
      decoded_key->size() - kDpapiKeyPrefix.size());
  std::optional<std::string> key = DecryptWithDpapi(encrypted_key_data);
  if (!key ||
      key->size() != crypto::aead::KeySizeFor(crypto::aead::AES_256_GCM)) {
    return std::nullopt;
  }

  std::vector<uint8_t> key_bytes(key->begin(), key->end());
  // Scrub the intermediate std::string copy of the master key.
  if (!key->empty()) {
    SecureZeroMemory(key->data(), key->size());
  }
  return key_bytes;
}

std::optional<std::string> DecryptBravePassword(
    std::string_view encrypted_password,
    const std::optional<std::vector<uint8_t>>& key) {
  if (base::StartsWith(encrypted_password, kV10Prefix)) {
    if (!key) {
      return std::nullopt;
    }

    const auto ciphertext = base::as_byte_span(encrypted_password);
    const size_t nonce_length =
        crypto::aead::NonceSizeFor(crypto::aead::AES_256_GCM);
    if (ciphertext.size() < kV10Prefix.size() + nonce_length) {
      return std::nullopt;
    }

    std::optional<std::vector<uint8_t>> plaintext = crypto::aead::Open(
        crypto::aead::AES_256_GCM, *key,
        ciphertext.subspan(kV10Prefix.size() + nonce_length),
        ciphertext.subspan(kV10Prefix.size(), nonce_length), {});
    if (!plaintext) {
      return std::nullopt;
    }
    if (plaintext->empty()) {
      return std::string();
    }
    std::string result(reinterpret_cast<const char*>(plaintext->data()),
                        plaintext->size());
    // Scrub the intermediate plaintext buffer.
    SecureZeroMemory(plaintext->data(), plaintext->size());
    return result;
  }

  if (!encrypted_password.empty() && encrypted_password.front() == 'v') {
    return std::nullopt;
  }
  return DecryptWithDpapi(encrypted_password);
}

}  // namespace

BraveImporter::BraveImporter() = default;

BraveImporter::~BraveImporter() = default;

void BraveImporter::StartImport(
    const user_data_importer::SourceProfile& source_profile,
    uint16_t items,
    ImporterBridge* bridge) {
  bridge_ = bridge;
  bridge_->NotifyStarted();

  if ((items & user_data_importer::HISTORY) && !cancelled()) {
    bridge_->NotifyItemStarted(user_data_importer::HISTORY);
    ImportHistory(source_profile);
    bridge_->NotifyItemEnded(user_data_importer::HISTORY);
  }

  if ((items & user_data_importer::FAVORITES) && !cancelled()) {
    bridge_->NotifyItemStarted(user_data_importer::FAVORITES);
    ImportBookmarks(source_profile);
    bridge_->NotifyItemEnded(user_data_importer::FAVORITES);
  }

  if ((items & user_data_importer::PASSWORDS) && !cancelled()) {
    bridge_->NotifyItemStarted(user_data_importer::PASSWORDS);
    ImportPasswords(source_profile);
    bridge_->NotifyItemEnded(user_data_importer::PASSWORDS);
  }

  if ((items & user_data_importer::EXTENSIONS) && !cancelled()) {
    bridge_->NotifyItemStarted(user_data_importer::EXTENSIONS);
    bridge_->NotifyItemEnded(user_data_importer::EXTENSIONS);
  }

  bridge_->NotifyEnded();
}

void BraveImporter::ImportBookmarks(
    const user_data_importer::SourceProfile& source_profile) {
  std::string json_string;
  if (!base::ReadFileToString(
          source_profile.source_path.AppendASCII("Bookmarks"),
          &json_string)) {
    return;
  }

  std::vector<user_data_importer::ImportedBookmarkEntry> bookmarks =
      importer::ParseBraveBookmarks(json_string);
  if (!bookmarks.empty() && !cancelled()) {
    bridge_->AddBookmarks(bookmarks,
                          bridge_->GetLocalizedString(IDS_BOOKMARK_GROUP));
  }
}

void BraveImporter::ImportHistory(
    const user_data_importer::SourceProfile& source_profile) {
  sql::DatabaseOptions options;
  options.set_exclusive_locking(false).set_read_only(true);
  sql::Database database(options, kBraveDatabaseTag);
  if (!database.Open(source_profile.source_path.AppendASCII("History"))) {
    LOG(WARNING) << "Brave history import could not open the database "
                 << "(SQLite error " << database.GetErrorCode() << ").";
    return;
  }

  sql::Statement statement(database.GetUniqueStatement(
      "SELECT url, title, visit_count, typed_count, last_visit_time, hidden "
      "FROM urls WHERE visit_count > 0"));
  if (!statement.is_valid()) {
    LOG(WARNING) << "Brave history import could not prepare its query "
                 << "(SQLite error " << database.GetErrorCode() << ").";
    return;
  }

  std::vector<user_data_importer::ImporterURLRow> rows;
  while (statement.Step() && !cancelled()) {
    GURL url(statement.ColumnStringView(0));
    if (!url.is_valid() || url.SchemeIs("chrome") || url.SchemeIs("brave")) {
      continue;
    }

    user_data_importer::ImporterURLRow row(url);
    row.title = statement.ColumnString16(1);
    row.visit_count = statement.ColumnInt(2);
    row.typed_count = statement.ColumnInt(3);
    row.last_visit = statement.ColumnTime(4);
    row.hidden = statement.ColumnBool(5);
    rows.push_back(std::move(row));
  }

  if (!statement.Succeeded()) {
    LOG(WARNING) << "Brave history import failed while reading entries "
                 << "(SQLite error " << database.GetErrorCode() << ").";
    return;
  }

  if (!rows.empty() && !cancelled()) {
    LOG(INFO) << "Brave history import found " << rows.size() << " entries.";
    bridge_->SetHistoryItems(rows, user_data_importer::VISIT_SOURCE_BROWSED);
  } else if (!cancelled()) {
    LOG(WARNING) << "Brave history import found no entries.";
  }
}

void BraveImporter::ImportPasswords(
    const user_data_importer::SourceProfile& source_profile) {
  const std::optional<std::vector<uint8_t>> key =
      ReadBraveEncryptionKey(source_profile.app_path);

  sql::DatabaseOptions options;
  options.set_exclusive_locking(false).set_read_only(true);
  sql::Database database(options, kBraveDatabaseTag);
  if (!database.Open(source_profile.source_path.AppendASCII("Login Data"))) {
    LOG(WARNING) << "Brave password import could not open the database "
                 << "(SQLite error " << database.GetErrorCode() << ").";
    return;
  }

  sql::Statement statement(database.GetUniqueStatement(
      "SELECT origin_url, action_url, username_element, username_value, "
      "password_element, password_value, signon_realm, blacklisted_by_user "
      "FROM logins"));
  if (!statement.is_valid()) {
    LOG(WARNING) << "Brave password import could not prepare its query "
                 << "(SQLite error " << database.GetErrorCode() << ").";
    return;
  }

  size_t imported_password_count = 0;
  size_t undecryptable_password_count = 0;
  while (statement.Step() && !cancelled()) {
    user_data_importer::ImportedPasswordForm form;
    form.url = GURL(statement.ColumnStringView(0));
    if (!form.url.is_valid()) {
      continue;
    }
    form.action = GURL(statement.ColumnStringView(1));
    form.username_element = statement.ColumnString16(2);
    form.username_value = statement.ColumnString16(3);
    form.password_element = statement.ColumnString16(4);
    form.signon_realm = statement.ColumnString(6);
    form.blocked_by_user = statement.ColumnBool(7);

    if (!form.blocked_by_user) {
      const std::string encrypted_password = statement.ColumnBlobAsString(5);
      if (!encrypted_password.empty()) {
        std::optional<std::string> password =
            DecryptBravePassword(encrypted_password, key);
        if (!password) {
          ++undecryptable_password_count;
          continue;
        }
        form.password_value = base::UTF8ToUTF16(*password);
      }
    }

    if (!form.username_value.empty() || !form.password_value.empty() ||
        form.blocked_by_user) {
      bridge_->SetPasswordForm(form);
      ++imported_password_count;
    }
  }
  if (!statement.Succeeded()) {
    LOG(WARNING) << "Brave password import failed while reading entries "
                 << "(SQLite error " << database.GetErrorCode() << ").";
    return;
  }
  LOG(INFO) << "Brave password import accepted " << imported_password_count
            << " entries and skipped " << undecryptable_password_count
            << " undecryptable entries.";
  if (imported_password_count == 0 && undecryptable_password_count > 0) {
    LOG(WARNING) << "Brave password import could not decrypt any entries.";
  }
}