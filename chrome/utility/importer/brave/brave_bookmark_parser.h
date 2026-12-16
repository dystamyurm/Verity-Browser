// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CHROME_UTILITY_IMPORTER_BRAVE_BRAVE_BOOKMARK_PARSER_H_
#define CHROME_UTILITY_IMPORTER_BRAVE_BRAVE_BOOKMARK_PARSER_H_

#include <string_view>
#include <vector>

#include "components/user_data_importer/common/imported_bookmark_entry.h"

namespace importer {

std::vector<user_data_importer::ImportedBookmarkEntry> ParseBraveBookmarks(
    std::string_view json_string);

}  // namespace importer

#endif  // CHROME_UTILITY_IMPORTER_BRAVE_BRAVE_BOOKMARK_PARSER_H_
