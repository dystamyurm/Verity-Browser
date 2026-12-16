// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/utility/importer/brave/brave_bookmark_parser.h"

#include <stdint.h>

#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "base/json/json_reader.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/utf_string_conversions.h"
#include "base/time/time.h"
#include "components/user_data_importer/common/imported_bookmark_entry.h"
#include "url/gurl.h"

namespace importer {

namespace {

base::Time GetCreationTime(const base::DictValue& node) {
  const std::string* date_added = node.FindString("date_added");
  int64_t microseconds_since_windows_epoch;
  if (!date_added ||
      !base::StringToInt64(*date_added, &microseconds_since_windows_epoch)) {
    return base::Time();
  }
  return base::Time::FromDeltaSinceWindowsEpoch(
      base::Microseconds(microseconds_since_windows_epoch));
}

void ReadBookmarkChildren(
    const base::ListValue& children,
    bool in_toolbar,
    const std::vector<std::u16string>& path,
    std::vector<user_data_importer::ImportedBookmarkEntry>* bookmarks) {
  for (const base::Value& child : children) {
    const base::DictValue* node = child.GetIfDict();
    if (!node) {
      continue;
    }

    const std::string* type = node->FindString("type");
    const std::string* name = node->FindString("name");
    if (!type || !name) {
      continue;
    }

    const std::u16string title = base::UTF8ToUTF16(*name);
    if (*type == "folder") {
      user_data_importer::ImportedBookmarkEntry folder;
      folder.in_toolbar = in_toolbar;
      folder.is_folder = true;
      folder.path = path;
      folder.title = title;
      folder.creation_time = GetCreationTime(*node);
      bookmarks->push_back(std::move(folder));

      const base::ListValue* nested_children = node->FindList("children");
      if (nested_children) {
        std::vector<std::u16string> nested_path = path;
        nested_path.push_back(title);
        ReadBookmarkChildren(*nested_children, in_toolbar, nested_path,
                             bookmarks);
      }
      continue;
    }

    if (*type != "url") {
      continue;
    }

    const std::string* url = node->FindString("url");
    if (!url) {
      continue;
    }

    user_data_importer::ImportedBookmarkEntry bookmark;
    bookmark.in_toolbar = in_toolbar;
    bookmark.path = path;
    bookmark.title = title;
    bookmark.url = GURL(*url);
    bookmark.creation_time = GetCreationTime(*node);
    if (bookmark.url.is_valid()) {
      bookmarks->push_back(std::move(bookmark));
    }
  }
}

void ReadBookmarkRoot(
    const base::DictValue& roots,
    const char* root_name,
    bool in_toolbar,
    std::vector<user_data_importer::ImportedBookmarkEntry>* bookmarks) {
  const base::DictValue* root = roots.FindDict(root_name);
  if (!root) {
    return;
  }
  const base::ListValue* children = root->FindList("children");
  if (children) {
    std::vector<std::u16string> path;
    if (in_toolbar) {
      path.push_back(u"Bookmarks Bar");
    }
    ReadBookmarkChildren(*children, in_toolbar, path, bookmarks);
  }
}

}  // namespace

std::vector<user_data_importer::ImportedBookmarkEntry> ParseBraveBookmarks(
    std::string_view json_string) {
  std::vector<user_data_importer::ImportedBookmarkEntry> bookmarks;
  std::optional<base::DictValue> value =
      base::JSONReader::ReadDict(json_string, base::JSON_PARSE_RFC);
  if (!value) {
    return bookmarks;
  }

  const base::DictValue* roots = value->FindDict("roots");
  if (roots) {
    ReadBookmarkRoot(*roots, "bookmark_bar", true, &bookmarks);
    ReadBookmarkRoot(*roots, "other", false, &bookmarks);
  }
  return bookmarks;
}

}  // namespace importer
