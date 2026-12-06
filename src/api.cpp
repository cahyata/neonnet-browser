// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// The switch behind https://neonnet.ui/api/...: one case per request NeonNet's own pages send. What
// each one changes is in the module that owns it; what only the window can do comes in through
// api::Hooks (see api.h). Requests that only read answer on the IO thread, every change on the
// window thread (requests::Check() names it).
#include "api.h"
#include "actions.h"

#include <windows.h>
#include <cstdlib>

#include "commands.h"
#include "engines.h"
#include "json.h"
#include "listtext.h"
#include "newtab.h"
#include "passwords.h"
#include "permissions.h"
#include "settings.h"
#include "store.h"
#include "userscripts.h"

namespace api {

Answer Run(const Hooks& hooks, requests::Api kind, const std::wstring& query, const std::string& body) {
    using requests::Api;
    using listtext::HasQueryParam;
    using listtext::QueryParam;
    Answer a;
    const long long id = _wtoi64(QueryParam(query, L"id").c_str());
    auto fail = [](const std::string& error, int status = 400) {
        return Answer{ "{\"error\":" + JsonUtf8(listtext::Wide(error)) + "}", "application/json", status };
    };
    switch (kind) {
    case Api::History: a.body = store::HistoryJson(QueryParam(query, L"q"), 1500); break;
    case Api::HistoryDelete: if (store::DeleteHistory(id)) hooks.onStoreChanged(); break;

    case Api::Bookmarks: a.body = store::BookmarksJson(); break;
    case Api::BookmarkAdd:
    case Api::BookmarkFolder: {
        const long long made = kind == Api::BookmarkAdd
            ? store::AddBookmark(QueryParam(query, L"url"), QueryParam(query, L"title"), QueryParam(query, L"parent"))
            : store::AddFolder(QueryParam(query, L"title"), QueryParam(query, L"parent"));
        if (!made) return fail(kind == Api::BookmarkAdd ? "invalid address" : "invalid or duplicate folder");
        hooks.onStoreChanged();
        a.body = "{\"id\":" + std::to_string(made) + "}";
        break;
    }
    case Api::BookmarkDelete: if (store::DeleteBookmark(id)) hooks.onStoreChanged(); break;
    case Api::BookmarkEdit:
        if (!store::EditBookmark(id, QueryParam(query, L"title"), QueryParam(query, L"url"),
                                 QueryParam(query, L"parent"), HasQueryParam(query, L"parent")))
            return fail("could not save");
        hooks.onStoreChanged();
        break;
    case Api::BookmarkExport: a.body = store::ExportBookmarksHtml(); a.mime = "text/html; charset=utf-8"; break;
    case Api::BookmarkImport: {
        int added = 0, folders = 0;
        if (!store::ImportBookmarksHtml(body, added, folders)) return fail("could not import");
        if (added > 0 || folders > 0) hooks.onStoreChanged();
        a.body = "{\"added\":" + std::to_string(added) + ",\"folders\":" + std::to_string(folders) + "}";
        break;
    }

    case Api::ClearDataRun: {
        // The time range is a name, turned into a cut-off by clearing::Parse; the page never sends a time.
        bool cookies = QueryParam(query, L"cookies") == L"1", cache = QueryParam(query, L"cache") == L"1";
        bool history = QueryParam(query, L"history") == L"1";
        FILETIME ft; GetSystemTimeAsFileTime(&ft);
        long long nowMs = (((long long)ft.dwHighDateTime << 32 | ft.dwLowDateTime) / 10000) - 11644473600000LL;
        clearing::Request req;
        if (!clearing::Parse(QueryParam(query, L"range"), cookies, cache, history, nowMs, req)) return fail("invalid request");
        if (!hooks.clearStart(req)) return fail("already running", 409);
        a.body = "{\"started\":true}";
        break;
    }
    case Api::ClearDataStatus: a.body = hooks.clearStatusJson(); break;

    case Api::Downloads: a.body = store::DownloadsJson(); break;
    case Api::DownloadRemove: if (store::DownloadRemove(id)) { hooks.bumpDownloadSeq(); hooks.onStoreChanged(); } break;
    case Api::DownloadClear: store::DownloadsClear(); hooks.bumpDownloadSeq(); hooks.onStoreChanged(); break;
    // The page sends only an id; what to open is looked up from it, never taken from the request. The
    // action is posted, so the page has its answer even when the action asks a question first.
    case Api::DownloadCancel:
    case Api::DownloadOpen:
    case Api::DownloadShow:
    case Api::DownloadRetry:
    case Api::DownloadFolder:
        hooks.downloadAction(kind, id);
        break;

    case Api::Passwords: a.body = passwords::ListJson(); break;
    case Api::PasswordDelete: passwords::Remove((int)id); break;
    case Api::PasswordNeverRemove: passwords::NeverRemove(QueryParam(query, L"origin")); break;
    case Api::PasswordClear: passwords::Clear(); break;

    case Api::SitePerms: a.body = permissions::ListJson(); break;
    case Api::SitePermSet:
    case Api::SitePermReset: {
        std::wstring origin = QueryParam(query, L"origin"), key = QueryParam(query, L"key"), val = QueryParam(query, L"value");
        if (!permissions::ValidOrigin(origin)) return fail("invalid site");
        if (kind == Api::SitePermReset) permissions::Reset(origin);
        else if (permissions::Find(key) && (val == L"0" || val == L"1" || val == L"2")) permissions::Set(origin, key, _wtoi(val.c_str()));
        else return fail("invalid value");
        hooks.sendState();   // the lock icon panel shows the new values
        break;
    }
    case Api::SitePermClear: permissions::Clear(); hooks.sendState(); break;

    case Api::ChromeExt: a.body = hooks.extensionsJson(); break;
    case Api::ChromeExtEnable:
        if (!hooks.extensionEnable(QueryParam(query, L"id"), QueryParam(query, L"on") == L"1")) return fail("no such extension", 404);
        break;
    case Api::ChromeExtOpen:
        if (!hooks.extensionOpen(QueryParam(query, L"id"), QueryParam(query, L"page"))) return fail("no such page", 404);
        break;
    case Api::ChromeExtStore: hooks.extensionStore(); break;

    case Api::Userscripts: a.body = userscripts::ListJson(); break;
    case Api::UserscriptSave: {
        std::string err;
        const long long savedId = userscripts::SaveFromJson(body, err);
        if (!savedId) return fail(err, userscripts::IsReadOnly() ? 403 : 400);
        a.body = "{\"ok\":true,\"id\":" + std::to_string(savedId) + "}";
        break;
    }
    case Api::UserscriptToggle:
        if (!userscripts::SetEnabled(id, QueryParam(query, L"enabled") == L"1"))
            return fail("cannot update script", userscripts::IsReadOnly() ? 403 : 400);
        break;
    case Api::UserscriptDelete:
        if (!userscripts::Delete(id)) return fail("cannot delete script", userscripts::IsReadOnly() ? 403 : 400);
        break;

    case Api::Proxy: a.body = hooks.proxyJsonList(); break;
    // a proxy that is being switched on tells the window itself, once it is known to be reachable
    case Api::ProxyToggle: if (!hooks.proxySetEnabled(QueryParam(query, L"enabled") == L"1" ? 1 : 0)) hooks.onProxyChanged(); break;
    case Api::ProxySelect: if (!hooks.proxySelect((int)id)) hooks.onProxyChanged(); break;
    case Api::ProxyWebRtc: hooks.proxySetWebRtc(QueryParam(query, L"on") == L"1"); hooks.onProxyChanged(); break;
    case Api::ProxySave: {
        std::string err; int savedId = 0;
        if (!hooks.proxySave(body, err, savedId)) return fail(err);
        hooks.onProxyChanged();
        a.body = "{\"ok\":true,\"id\":" + std::to_string(savedId) + "}";
        break;
    }
    case Api::ProxyDelete:
        if (!hooks.proxyDelete((int)id)) return fail("not found", 404);
        hooks.onProxyChanged();
        break;

    case Api::Settings: a.body = hooks.settingsJson(); break;
    case Api::SettingSet: {
        const std::wstring key = QueryParam(query, L"key"), val = QueryParam(query, L"value");
        if (!actions::ValidRequest(key, val, engines::Exists(val))) return fail("invalid value");
        hooks.applySetting(key, val);   // done before the page is answered, so it can read the result back
        a.body = "{\"ok\":true}";
        break;
    }

    case Api::Keybindings: a.body = commands::SettingsJson(); break;
    case Api::KeybindingCapture: hooks.setKeyCapture(QueryParam(query, L"on") == L"1"); break;
    case Api::KeybindingSet: {
        std::string err;
        if (!commands::RebindFromJson(body, err)) return fail(err);
        hooks.sendState();
        a.body = commands::SettingsJson();
        break;
    }
    case Api::KeybindingReset: {
        std::string err;
        if (!commands::Reset(listtext::Utf8(QueryParam(query, L"id")), err)) return fail(err);
        hooks.sendState();
        a.body = commands::SettingsJson();
        break;
    }

    case Api::NewTab: a.body = newtab::Json(); break;
    case Api::NewTabNote: if (!newtab::SaveNoteFromJson(body)) return fail("invalid note payload"); break;
    case Api::NewTabDials: {
        std::string err;
        if (!newtab::SaveDialsFromJson(body, err)) return fail(err);
        break;
    }
    case Api::NewTabReset: newtab::ResetDials(); a.body = newtab::Json(); break;

    case Api::EngineSave: {
        std::string err;
        std::wstring savedId;
        if (!engines::SaveFromJson(body, err, savedId)) return fail(err);
        hooks.sendState();
        a.body = "{\"ok\":true,\"id\":" + JsonUtf8(savedId) + ",\"engines\":" + engines::Json(true) + "}";
        break;
    }
    case Api::EngineDelete:
        if (!engines::Remove(QueryParam(query, L"id"))) return fail("engine not found", 404);
        hooks.sendState();
        a.body = "{\"ok\":true,\"engines\":" + engines::Json(true) + "}";
        break;

    case Api::ProxyTest:   // see ProxyTestResource()
    case Api::Count:
        return { "not found", "text/plain", 404 };
    }
    return a;
}

}  // namespace api
