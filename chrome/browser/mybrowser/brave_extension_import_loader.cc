// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/mybrowser/brave_extension_import_loader.h"

#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "base/files/file_enumerator.h"
#include "base/files/file_path.h"
#include "base/files/file_util.h"
#include "base/functional/bind.h"
#include "base/json/json_reader.h"
#include "base/memory/ref_counted.h"
#include "base/task/thread_pool.h"
#include "base/values.h"
#include "chrome/browser/extensions/external_loader.h"

namespace mybrowser {
namespace {

constexpr char kExtensionImportsDirectory[] = "BraveExtensionImports";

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

base::DictValue LoadExtensionPrefs(const base::FilePath& directory) {
  base::DictValue prefs;
  base::FileEnumerator files(directory, false, base::FileEnumerator::FILES,
                             FILE_PATH_LITERAL("*.json"));
  for (base::FilePath file = files.Next(); !file.empty(); file = files.Next()) {
    const std::string id = file.RemoveExtension().BaseName().AsUTF8Unsafe();
    if (!IsValidExtensionId(id)) {
      continue;
    }
    std::string json;
    if (!base::ReadFileToString(file, &json)) {
      continue;
    }
    std::optional<base::DictValue> extension = base::JSONReader::ReadDict(
        json, base::JSON_PARSE_CHROMIUM_EXTENSIONS);
    if (extension) {
      prefs.Set(id, std::move(*extension));
    }
  }
  return prefs;
}

class BraveExtensionImportLoader : public extensions::ExternalLoader {
 public:
  explicit BraveExtensionImportLoader(base::FilePath directory)
      : directory_(std::move(directory)) {}

  void StartLoading() override {
    if (!base::ThreadPool::PostTaskAndReplyWithResult(
            FROM_HERE, {base::MayBlock()},
            base::BindOnce(&LoadExtensionPrefs, directory_),
            base::BindOnce(&BraveExtensionImportLoader::OnLoadComplete,
                           base::RetainedRef(this)))) {
      LoadFinished(base::DictValue());
    }
  }

 private:
  friend class base::RefCountedThreadSafe<extensions::ExternalLoader>;

  ~BraveExtensionImportLoader() override = default;

  void OnLoadComplete(base::DictValue prefs) {
    LoadFinished(std::move(prefs));
  }

  const base::FilePath directory_;
};

}  // namespace

scoped_refptr<extensions::ExternalLoader>
CreateBraveExtensionImportLoader(const base::FilePath& profile_path) {
  return base::MakeRefCounted<BraveExtensionImportLoader>(
      profile_path.AppendASCII(kExtensionImportsDirectory));
}

}  // namespace mybrowser
