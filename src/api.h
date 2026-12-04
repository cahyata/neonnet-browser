// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// The answers to https://neonnet.ui/api/...: what one request does, and what the page gets back.
// The rules themselves live in the module that owns them (store, passwords, permissions,
// userscripts, commands, newtab, engines, settings); what only the window can do arrives through
// Hooks, which main.cpp fills once. Nothing here knows the window, the browser object or CEF.
//
// Run() is called on the thread requests::Check() names: what only reads on the IO thread, every
// change on the window thread, which does all changes.
#pragma once
#include "clearing.h"   // clearing::Request: the "clear browsing data" run the window owns
#include "requests.h"   // requests::Api: which request this is
#include <functional>
#include <string>

namespace api {

// What one /api request is answered with.
struct Answer {
    std::string body = "{}";
    const char* mime = "application/json";
    int status = 200;
};

// What the window does for a request. Every member belongs to the window thread.
struct Hooks {
    // A saved list changed: write it and refresh what the toolbar shows.
    std::function<void()> onStoreChanged;
    // The proxy state changed: apply it to the browsers and tell the toolbar.
    std::function<void()> onProxyChanged;
    // Push the toolbar's state to its page.
    std::function<void()> sendState;
    // A change the settings page asked for, already checked by settings::ValidSetValue().
    std::function<void(const std::wstring& key, const std::wstring& value)> applySetting;
    // The settings page and the proxy profiles, as JSON.
    std::function<std::string()> settingsJson;
    std::function<std::string()> proxyJsonList;
    // The proxy connection: turn it on (-1 toggle, 0 off, 1 on), choose a profile, the WebRTC choice.
    std::function<bool(int mode)> proxySetEnabled;
    std::function<bool(int id)> proxySelect;
    std::function<void(bool on)> proxySetWebRtc;
    // Save the profile in `body`, or remove one. False, with the reason in `error`, when it cannot be.
    std::function<bool(const std::string& body, std::string& error, int& savedId)> proxySave;
    std::function<bool(int id)> proxyDelete;
    // Post a download action (cancel, open, show, retry, folder) for one entry id.
    std::function<void(requests::Api kind, long long id)> downloadAction;
    // The downloads list changed: the status line must read it again.
    std::function<void()> bumpDownloadSeq;
    // "Clear browsing data": start one (false when one is already running) and read its status.
    std::function<bool(const clearing::Request& request)> clearStart;
    std::function<std::string()> clearStatusJson;
    // The settings page is recording a shortcut, or has stopped.
    std::function<void(bool on)> setKeyCapture;
    // The browser extensions: the list as JSON (empty in an incognito window); switch one on or off
    // (false when no installed extension has that id); open a page of one in a tab (false when there is
    // none); open the Chrome Web Store.
    std::function<std::string()> extensionsJson;
    std::function<bool(const std::wstring& id, bool on)> extensionEnable;
    std::function<bool(const std::wstring& id, const std::wstring& page)> extensionOpen;
    std::function<void()> extensionStore;
};

Answer Run(const Hooks& hooks, requests::Api kind, const std::wstring& query, const std::string& body);

}  // namespace api
