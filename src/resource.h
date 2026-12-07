// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

#pragma once

#define IDI_APP        101
#define IDR_CHROME     201
#define IDR_NEWTAB     202
#define IDR_HISTORY    203
#define IDR_BOOKMARKS  204
#define IDR_DOWNLOADS  205
#define IDR_SETTINGS   206
#define IDR_PERFORMANCE 207
#define IDR_WARNING    208
#define IDR_BLOCKLIST  209
#define IDR_PASSWORDS  210
#define IDR_PERMISSIONS 211
#define IDR_EXTENSIONS 212
#define IDR_YT_ADSKIP  213
#define IDR_TOKENS     214
#define IDR_COMMON_CSS 215
#define IDR_COMMON_JS  216
#define IDR_READER_JS  217
#define IDR_ERROR      218
#define IDR_DOWNLOAD_JS 219
#define IDR_TIP_CSS    220
#define IDR_TIP_JS     221

#define APP_VERSION    L"1.12.0"
#define APP_PUBLISHER  L"NeonNet"

// Where NeonNet keeps its data and how it registers itself.
#define APP_DIR_NAME   L"NeonNet"
#define REG_KEY        L"Software\\NeonNet"
#define UNINSTALL_KEY  L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\NeonNet"
#define SHORTCUT_NAME  L"NeonNet.lnk"

// GitHub repository (owner/name) whose latest release the auto-updater checks.
// Forks: change this to your own repository.
#define UPDATE_REPO    L"cahyata/neonnet-browser"

// Public documentation URL opened by F1 / Help (GitHub Pages).
#define DOCS_URL       L"https://cahyata.github.io/neonnet-browser/"
