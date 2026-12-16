// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CHROME_BROWSER_MYBROWSER_BRAVE_EXTENSION_IMPORT_LOADER_H_
#define CHROME_BROWSER_MYBROWSER_BRAVE_EXTENSION_IMPORT_LOADER_H_

#include "base/files/file_path.h"
#include "base/memory/scoped_refptr.h"

namespace extensions {
class ExternalLoader;
}

namespace mybrowser {

scoped_refptr<extensions::ExternalLoader>
CreateBraveExtensionImportLoader(const base::FilePath& profile_path);

}  // namespace mybrowser

#endif  // CHROME_BROWSER_MYBROWSER_BRAVE_EXTENSION_IMPORT_LOADER_H_
