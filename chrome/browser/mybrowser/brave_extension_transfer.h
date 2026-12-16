// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CHROME_BROWSER_MYBROWSER_BRAVE_EXTENSION_TRANSFER_H_
#define CHROME_BROWSER_MYBROWSER_BRAVE_EXTENSION_TRANSFER_H_

#include "base/files/file_path.h"

namespace mybrowser {

bool TransferBraveExtensions(const base::FilePath& source_profile,
                             const base::FilePath& target_profile);

}  // namespace mybrowser

#endif  // CHROME_BROWSER_MYBROWSER_BRAVE_EXTENSION_TRANSFER_H_
