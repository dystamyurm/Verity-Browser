// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/mybrowser/mybrowser_new_tab_page_ui.h"

#include "chrome/browser/profiles/profile.h"
#include "chrome/common/webui_url_constants.h"
#include "chrome/grit/mybrowser_resources.h"
#include "chrome/grit/mybrowser_resources_map.h"
#include "content/public/browser/web_ui.h"
#include "content/public/browser/web_ui_data_source.h"
#include "ui/webui/webui_util.h"

MyBrowserNewTabPageUI::MyBrowserNewTabPageUI(content::WebUI* web_ui)
    : content::WebUIController(web_ui) {
  Profile* profile = Profile::FromWebUI(web_ui);
  content::WebUIDataSource* source = content::WebUIDataSource::CreateAndAdd(
      profile, chrome::kChromeUINewTabPageHost);
  webui::SetupWebUIDataSource(source, kMybrowserResources,
                              IDR_MYBROWSER_NEW_TAB_PAGE_HTML);
}

MyBrowserNewTabPageUI::~MyBrowserNewTabPageUI() = default;
