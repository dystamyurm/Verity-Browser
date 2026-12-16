// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/mybrowser/brave_extension_transfer.h"

#include <array>
#include <optional>
#include <string>
#include <string_view>

#include "base/files/file_enumerator.h"
#include "base/files/file_path.h"
#include "base/files/file_util.h"
#include "base/json/json_reader.h"
#include "base/json/json_writer.h"
#include "base/values.h"
#include "extensions/browser/extension_pref_names.h"

namespace mybrowser {
namespace {

constexpr char kBraveExtensionsDirectory[] = "Extensions";
constexpr char kSecurePreferences[] = "Secure Preferences";
constexpr char kPreferences[] = "Preferences";
constexpr char kExtensionSettings[] = "extensions";
constexpr char kSettings[] = "settings";
constexpr char kExtensionPath[] = "path";
constexpr char kExternalUpdateUrl[] = "external_update_url";
constexpr char kWebStoreUpdateUrl[] =
    "https://clients2.google.com/service/update2/crx";

bool IsValidExtensionId(std::string_view id) {
  if (id.size() != 32) {
    return false;
  }
  for (char c : id) {
    if (c < 'a' || c > 'p') {
      return false;
    }
  }
  return true;
}

base::FilePath FindManifestDirectory(const base::FilePath& path) {
  if (path.BaseName() == base::FilePath::FromASCII("manifest.json") &&
      base::PathExists(path)) {
    return path.DirName();
  }
  if (base::PathExists(path.AppendASCII("manifest.json"))) {
    return path;
  }

  base::FilePath selected;
  base::FileEnumerator version_directories(
      path, false, base::FileEnumerator::DIRECTORIES);
  for (base::FilePath candidate = version_directories.Next();
       !candidate.empty(); candidate = version_directories.Next()) {
    if (base::PathExists(candidate.AppendASCII("manifest.json")) &&
        candidate.BaseName().value() > selected.BaseName().value()) {
      selected = candidate;
    }
  }
  return selected;
}

base::FilePath GetExtensionPath(const base::FilePath& profile_path,
                                std::string_view id,
                                const base::DictValue& extension) {
  const std::string* stored_path = extension.FindString(kExtensionPath);
  base::FilePath path =
      stored_path ? base::FilePath::FromUTF8Unsafe(*stored_path)
                  : base::FilePath::FromUTF8Unsafe(std::string(id));
  if (!path.IsAbsolute()) {
    path = profile_path.Append(path);
  }

  base::FilePath manifest_directory = FindManifestDirectory(path);
  if (!manifest_directory.empty()) {
    return manifest_directory;
  }

  if (stored_path && !base::FilePath::FromUTF8Unsafe(*stored_path).IsAbsolute()) {
    manifest_directory = FindManifestDirectory(
        profile_path.AppendASCII(kBraveExtensionsDirectory)
            .Append(base::FilePath::FromUTF8Unsafe(*stored_path)));
    if (!manifest_directory.empty()) {
      return manifest_directory;
    }
  }

  return FindManifestDirectory(
      profile_path.AppendASCII(kBraveExtensionsDirectory).AppendASCII(id));
}

bool CopyIfMissing(const base::FilePath& source,
                   const base::FilePath& destination) {
  if (!base::PathExists(source) || base::PathExists(destination)) {
    return true;
  }
  if (!base::CreateDirectory(destination.DirName())) {
    return false;
  }
  if (base::DirectoryExists(source)) {
    return base::CopyDirectory(source, destination, true);
  }
  return base::CopyFile(source, destination);
}

bool CopyExtensionData(const base::FilePath& source_profile,
                       const base::FilePath& target_profile,
                       std::string_view id) {
  constexpr std::array<const char*, 4> kExtensionDataDirectories = {
      "Local Extension Settings", "Sync Extension Settings", "Extension State",
      "Extension Rules"};
  for (const char* directory : kExtensionDataDirectories) {
    const base::FilePath source =
        source_profile.AppendASCII(directory).AppendASCII(id);
    const base::FilePath destination =
        target_profile.AppendASCII(directory).AppendASCII(id);
    if (!CopyIfMissing(source, destination)) {
      return false;
    }
  }

  const base::FilePath source_indexeddb =
      source_profile.AppendASCII("IndexedDB");
  base::FileEnumerator databases(
      source_indexeddb, false,
      base::FileEnumerator::FILES | base::FileEnumerator::DIRECTORIES,
      base::FilePath::FromUTF8Unsafe("chrome-extension_" + std::string(id) +
                                     "_*")
          .value());
  for (base::FilePath source = databases.Next(); !source.empty();
       source = databases.Next()) {
    if (!CopyIfMissing(
            source, target_profile.AppendASCII("IndexedDB").Append(
                        source.BaseName()))) {
      return false;
    }
  }
  return true;
}

bool WriteWebStorePref(const base::FilePath& directory, std::string_view id) {
  if (!base::CreateDirectory(directory)) {
    return false;
  }
  base::DictValue pref;
  pref.Set(kExternalUpdateUrl, kWebStoreUpdateUrl);
  std::string json;
  if (!base::JSONWriter::Write(pref, &json)) {
    return false;
  }
  json.push_back('\n');
  return base::WriteFile(directory.AppendASCII(std::string(id) + ".json"),
                         json);
}

}  // namespace

bool TransferBraveExtensions(const base::FilePath& source_profile,
                             const base::FilePath& target_profile) {
  base::FilePath preferences_path =
      source_profile.AppendASCII(kSecurePreferences);
  if (!base::PathExists(preferences_path)) {
    preferences_path = source_profile.AppendASCII(kPreferences);
  }

  std::string preferences_json;
  if (!base::ReadFileToString(preferences_path, &preferences_json)) {
    return false;
  }

  std::optional<base::DictValue> preferences =
      base::JSONReader::ReadDict(preferences_json,
                                 base::JSON_PARSE_CHROMIUM_EXTENSIONS);
  if (!preferences) {
    return false;
  }
  const base::DictValue* extensions =
      preferences->FindDict(kExtensionSettings);
  const base::DictValue* settings =
      extensions ? extensions->FindDict(kSettings) : nullptr;
  if (!settings) {
    return false;
  }

  const base::FilePath web_store_directory =
      target_profile.AppendASCII("BraveExtensionImports");
  const base::FilePath local_extension_directory =
      target_profile.AppendASCII("Brave Imported Extensions");
  bool found_extension = false;
  bool succeeded = true;

  for (const auto [id, value] : *settings) {
    if (!IsValidExtensionId(id)) {
      continue;
    }
    const base::DictValue* extension = value.GetIfDict();
    if (!extension) {
      continue;
    }

    const base::FilePath extension_path =
        GetExtensionPath(source_profile, id, *extension);
    if (extension_path.empty()) {
      continue;
    }
    found_extension = true;

    const std::optional<bool> from_web_store =
        extension->FindBool(extensions::kPrefFromWebStore);
    if (from_web_store.value_or(false)) {
      succeeded &= WriteWebStorePref(web_store_directory, id);
    } else {
      const base::FilePath destination =
          local_extension_directory.AppendASCII(id);
      if (base::PathExists(destination)) {
        succeeded &= base::PathExists(destination.AppendASCII("manifest.json"));
      } else {
        succeeded &= base::CreateDirectory(local_extension_directory) &&
                     base::CopyDirectory(extension_path, destination, true);
      }
    }
    succeeded &= CopyExtensionData(source_profile, target_profile, id);
  }

  return found_extension && succeeded;
}

}  // namespace mybrowser
