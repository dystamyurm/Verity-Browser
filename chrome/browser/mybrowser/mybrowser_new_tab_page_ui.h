// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CHROME_BROWSER_MYBROWSER_MYBROWSER_NEW_TAB_PAGE_UI_H_
#define CHROME_BROWSER_MYBROWSER_MYBROWSER_NEW_TAB_PAGE_UI_H_

#include "content/public/browser/web_ui_controller.h"

namespace content {
class WebUI;
}  // namespace content

class MyBrowserNewTabPageUI : public content::WebUIController {
 public:
  explicit MyBrowserNewTabPageUI(content::WebUI* web_ui);
  ~MyBrowserNewTabPageUI() override;
};

#endif  // CHROME_BROWSER_MYBROWSER_MYBROWSER_NEW_TAB_PAGE_UI_H_
