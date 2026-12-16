// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CHROME_UTILITY_IMPORTER_BRAVE_BRAVE_IMPORTER_H_
#define CHROME_UTILITY_IMPORTER_BRAVE_BRAVE_IMPORTER_H_

#include "chrome/utility/importer/importer.h"

class BraveImporter : public Importer {
 public:
  BraveImporter();

  BraveImporter(const BraveImporter&) = delete;
  BraveImporter& operator=(const BraveImporter&) = delete;

  void StartImport(const user_data_importer::SourceProfile& source_profile,
                   uint16_t items,
                   ImporterBridge* bridge) override;

 private:
  void ImportBookmarks(const user_data_importer::SourceProfile& source_profile);
  void ImportHistory(const user_data_importer::SourceProfile& source_profile);
  void ImportPasswords(const user_data_importer::SourceProfile& source_profile);

  ~BraveImporter() override;
};

#endif  // CHROME_UTILITY_IMPORTER_BRAVE_BRAVE_IMPORTER_H_
