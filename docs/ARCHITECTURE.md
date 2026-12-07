# Architecture

How NeonNet works inside, for anyone changing the code.

## Overview

```
NeonNet.exe  (Chromium Embedded Framework bootstrap, renamed)
   │  loads NeonNet.dll and calls RunWinMain()
   ▼
NeonNet.dll  (src/main.cpp)
   ├─ browser process: main window, tabs, menus, status bar
   └─ sub-processes (renderer, GPU, network, ...): handed straight to CEF

Main window (Win32, painted with GDI)
   ├─ "chrome" browser  → ui/chrome.html  (tab strip + address bar)
   ├─ tab browser 1     → web page
   ├─ tab browser 2     → web page (hidden while not active)
   └─ status bar and frame
```

NeonNet is a plain Win32 application that embeds Chromium through the Chromium Embedded Framework (CEF). Every tab is a separate CEF browser, placed as a child window inside the main window.

## Why there is a `NeonNet.exe` and a `NeonNet.dll`

Since CEF 138, the Chromium sandbox on Windows can only be used through CEF's prebuilt `bootstrap.exe`, which is built with Chromium's own toolchain. As a result:

- NeonNet's code is built as a **DLL** that exports `RunWinMain(hInstance, cmdLine, nCmdShow, sandbox_info, version_info)`.
- `bootstrap.exe` is renamed to `NeonNet.exe`. When started, it loads `NeonNet.dll` from the same folder and calls `RunWinMain`.
- `tools/rescopy.cpp` replaces the icon and version info inside `NeonNet.exe` with those of `NeonNet.dll`, so Explorer and Task Manager show NeonNet.

`RunWinMain` is called by every process: the browser process and each sub-process. Its first call, `CefExecuteProcess`, returns an exit code straight away in sub-processes. Everything after it runs only in the browser process.

## Threads and message loop

NeonNet uses `CefRunMessageLoop()`: one UI thread runs both Windows messages and CEF work. This means:
- `WndProc` and all CEF UI-thread callbacks run on the same thread, so no locking is needed.
- Code on other threads: request handlers and `UiSchemeFactory::Create` (IO thread), and a few background workers (update check, block list loading, download disk writes, proxy test). The IO thread reads only atomics and data behind a mutex. What changes something happens on the UI thread: other threads send it there with `PostMessageW` (see [Messages and threads](#messages-and-threads)).

## Main window

The window uses the `WS_OVERLAPPEDWINDOW` style, so snapping, the minimize animation and the taskbar behave normally. The standard Windows frame is removed:

| Message | Handling |
|---|---|
| `WM_NCCALCSIZE` | The whole window becomes client area. When maximized, the frame thickness is subtracted so the window does not spill off the screen. |
| `WM_NCHITTEST` | 5 px edges for resizing, the clipped corners for diagonal resizing, and the status bar as a drag area (`HTCAPTION`) |
| `SetWindowRgn` | Polygon shape with the top-right and bottom-left corners clipped by 16 px. Removed while maximized or fullscreen. |
| `WM_PAINT` | Background, the pink frame line following the clipped corners, and the status bar. GDI with double buffering. |

All sizes are written in DIPs (96 dpi) and converted with `S()` for the monitor's DPI. `WM_DPICHANGED` is handled.

Layout (`Layout()`):

```
┌──────────────────────────────── window ────────────────────────────────┐
│ 5px frame                                                              │
│ ┌──────────── ChromeRect: chrome browser (84 DIP) ────────────────┐    │
│ ├──────────── ContentRect: active tab browser ────────────────────┤    │
│ ├──────────── StatusRect: GDI status bar (24 DIP) ────────────────┤    │
│ └──────────────────────────────────────────────────────────────────┘    │
└────────────────────────────────────────────────────────────────────────┘
```

Inactive tabs are hidden (`ShowWindow(SW_HIDE)` and `WasHidden(true)`) so Chromium can throttle them.

The rules behind those rectangles are in `src/geometry.h` / `geometry.cpp`, a module with no window, CEF or Win32 type: `geometry::Compute()` takes the client size, the DPI and the flags the layout reads (maximized, fullscreen, bookmarks bar, find bar, performance panel, dock, split view and its ratio, the dock width) and returns every rectangle (frame, chrome, chrome host, status, dock with its header, grip and page, content, panel, the two panes and the divider). `main.cpp` gathers the inputs from `g` and the settings and places the windows with `SetWindowPos`; the old helpers (`ChromeRect()`, `ContentRect()`, ...) are thin wrappers over one `Compute()` call, so their call sites did not change. `tests/geometry_test.cpp` pins every rule, including the small windows, where a part is empty rather than negative and the dock gives way so that the page keeps 200 DIP.

The social dock's state and transitions (open, the shown app, the width, the unread counts, the mute, dragging) are in `src/dock.h` / `dock.cpp`, a module with no CEF and no window code. `main.cpp` keeps one `dock::State`, calls `dock::SetOpen()` or `dock::Select()`, and carries out the returned `dock::Plan` in its fixed order (header, browser, garbage collection, layout, background limit, focus, header repaint, state message); `tests/dock_test.cpp` checks every transition.

## The chrome UI and how it talks to the app

The tab strip and address bar are an ordinary HTML page (`ui/chrome.html`) in a CEF browser of its own. Both directions:

**UI → app:** the UI calls `fetch('https://neonnet.ui/cmd?m=<command>')`. The `m` value is the command name and its arguments separated by newlines, URL-encoded. The UI sends them one at a time (each request waits for the previous one), so the app receives them in order.

| Command | Arguments | Action |
|---|---|---|
| `ready` | | The UI has loaded; send the state |
| `navigate` | URL | Load the URL in the active tab (`javascript:` URLs are rejected, also with the spaces, tabs or control characters Chromium ignores: `requests::IsScriptAddress()`) |
| `back`, `fwd`, `reload`, `stop` | | Navigation |
| `newtab` | | New tab |
| `select`, `close` | tab id | Select or close a tab |
| `scan` | | Toggle scanlines |
| `bookmark` | | Bookmark the active page, or remove its bookmark |
| `find` | text | Search the active tab |
| `findnext`, `findprev`, `findcase`, `findclose` | | Find bar buttons and keys |
| `menu` | x, y | Open the `≡` menu at the button |
| `min`, `max`, `quit` | | Window controls |
| `drag` | | Start moving the window (`WM_NCLBUTTONDOWN` + `HTCAPTION`) |
| `focusPage` | | Give focus back to the page |

**App → UI:** `SendState()` runs `window.__nn({...})` in the chrome browser with the full state: tabs (id, title, loading), active tab, URL, canBack, canFwd, loading, scan, max, canStar, starred, find, findCase, findText, search. The UI re-renders from that state. Two smaller messages exist: `findResult` (match count and selected match) and `focusFind`.

Every message the toolbar page gets (`window.__nn({...})`) is built by `src/chromestate.h` / `chromestate.cpp`, which has no CEF and no window code: the state (`chromestate::Build()`), the palette (`BuildPalette()`), the site, shield and theme pieces, and the small messages (find count, modal, workspace editor, focus). `main.cpp` gathers the values from the window, the tab strip, the store, the settings, the engines, the proxy and the download list, and the module writes the keys in their order and quotes them. It keeps the small rules the toolbar would otherwise hold: forward is off on an error page, a tab's icon is sent only while favicons are on, zoom is a percent, the bookmarks bar is `[]` while it is off, and the window caption falls back to "New tab" (`chromestate::WindowTitle()`). `tests/chromestate_test.cpp` pins the exact text, its escaping (it keeps `<` as it is and escapes U+2028 and U+2029, unlike `listtext::Json()`) and those rules.

What the toolbar sends back is read by `src/toolbarcmd.h` / `toolbarcmd.cpp` (`toolbarcmd::Parse()`, no CEF and no window code): a command word, then optionally a newline and its argument. It turns one message into a `Request` (a `Kind` and its numbers and texts, already clamped, `valid` false when an argument is missing or out of range), and `OnChromeCommand()` in `main.cpp` is a `switch` that carries it out. The argument rules (the dropdown size and corner, the strip width 160 to 400, `top` or `side`, the number of lines a menu message needs) are pinned in `tests/toolbarcmd_test.cpp`.

**Channel security:** `https://neonnet.ui/` is served by the app's own scheme handler, so these requests never reach the network. `/cmd` is accepted from the toolbar and, for its own `perf.*` commands, from the performance panel, but only from a main frame that shows that browser's own page (`chrome.html` or `performance.html`): the browser id alone is not enough. A UI browser cannot be navigated away from its page either: `OnBeforeBrowse` refuses any other main-frame address (a link dropped on the toolbar, say) and any frame inside it, and `RunInChrome()` and the panel update run no script while the page is not its own, so the tab list never reaches a website. Web pages in tabs cannot send commands.

**API security:** `/api/...` changes settings and data, so three things must hold.

- The request carries the **API key** in the `X-NeonNet-Key` header. `ApiKey()` is random for each run, and `ApiKeyTag()` puts it into every NeonNet page ahead of the page's own scripts, where it wraps `fetch()`. Pages therefore call the API with `fetch()` only; a navigation, a form or `XMLHttpRequest` is refused. What a tab shows does not prove who sent a request, which is why the key is needed.
- The request comes from a main frame that shows a NeonNet page.
- Web pages cannot open NeonNet's pages in the first place: `OnBeforePopup`, `OnOpenURLFromTab` and `OnBeforeBrowse` refuse it. What NeonNet loads itself (the address bar, menus, the warning page) and going back or forward still work.

A NeonNet page must never run script taken from its own address or from stored data, because that script would hold the key. `warning.html` opens `http` and `https` addresses only.

## Messages and threads

NeonNet is told things in three ways: its pages ask `https://neonnet.ui/api/...`, the toolbar and the performance panel ask `/cmd`, `/suggest` and `/bookmarks`, and the helper scripts in web pages send process messages. `src/requests.h` / `requests.cpp` decide for all of them **who may send** and, for the API, **which thread answers**. The module has no CEF and no window code: the caller describes the sender (which browser, main frame or not, the frame's address) with what the browser process knows itself, and `tests/requests_test.cpp` checks the rules.

| Function | Rule |
|---|---|
| `Check()` (`/api`) | The key of this run, from a main frame that shows a NeonNet page. Some addresses refuse an incognito window |
| `ShowsOwnPage()` | The toolbar shows exactly `chrome.html`, the panel exactly `performance.html` (a `?query` or `#fragment` is fine). Used by the rules below, by `OnBeforeBrowse` (a UI browser may only load its own page) and before the app runs script in either browser |
| `MayCommand()` | A main frame that shows the browser's own page, and then: the toolbar every command, the performance panel `perf.*` only |
| `MayReadToolbarData()` | The toolbar's main frame, while it shows the toolbar's page |
| `MayUsePasswords()` | The main frame of an http or https page in a tab, never in an incognito window |
| `MayReportMedia()` | A tab. Sound and typed text from any tab, the rest only from the shown one |

**Threads:** the module's table marks every API address `Network` (it only reads, and is answered on the IO thread) or `Window` (it changes something). A `Window` request is posted to the UI thread as `WM_APP_API` as soon as it arrives (`WindowResource`), because a page that is closing may be gone a moment later. The page gets its answer when the change is done, so a read that follows sees the result. `RunApi()` holds what each address does. Reading on the IO thread is safe because every store has its own lock or uses atomics. Two cases differ: the downloads actions are posted once more, so that a question they ask does not hold up the page's request, and `proxy/test` waits for the network on a thread that may block.

**Adding an API address:** an `Api` value and a table row in the requests module (`Window` if it changes anything), its case in `RunApi()`, and a line in `tests/requests_test.cpp`.

A JSON payload from a NeonNet page is read by `src/jsonval.h` / `jsonval.cpp` (`jsonval::Parse()`, strict RFC 8259 with no CEF) and decoded in the module that owns the data: `newtab::Decode()`, `commands::RebindFromJson()`, `engines::SaveFromJson()`, `proxies::DecodeProfile()` and `pwcapture::DecodeSubmit()`. So each rule about what a payload may hold is tested through the module that keeps it.

## Embedded pages

| URL | Resource | Used by |
|---|---|---|
| `https://neonnet.ui/chrome.html` | `IDR_CHROME` | Chrome browser |
| `https://neonnet.ui/newtab.html` | `IDR_NEWTAB` | New tabs and the home button |
| `https://neonnet.ui/history.html` | `IDR_HISTORY` | History page (Ctrl+H) |
| `https://neonnet.ui/bookmarks.html` | `IDR_BOOKMARKS` | Bookmarks page (Ctrl+Shift+O) |
| `https://neonnet.ui/downloads.html` | `IDR_DOWNLOADS` | Downloads page (Ctrl+J) |
| `https://neonnet.ui/extensions.html` | `IDR_EXTENSIONS` | Extensions page (Ctrl+Shift+E): the Chromium extensions, then the userscripts |
| `https://neonnet.ui/settings.html` | `IDR_SETTINGS` | Settings page (Ctrl+,) |
| `https://neonnet.ui/cmd?...` | | Command channel (answers 204) |
| `https://neonnet.ui/api/...` | | History and bookmarks data (JSON) |

The scripts NeonNet runs inside web pages are resources too: `ui/yt-adskip.user.js` (`IDR_YT_ADSKIP`, the YouTube ad skipper) and `ui/reader.js` (`IDR_READER_JS`, the reader-mode overlay), both read with `LoadUi()`.

Every response carries `X-Frame-Options: DENY`, so websites cannot load NeonNet's pages in a frame.

**Which pages exist** is one table, `src/uipages.h` / `uipages.cpp` (`uipages::ResourceFor()`: page path to embedded resource, with the aliases `""`/`newtab.html` and `userscripts.html`); `UiSchemeFactory` asks it, and `tests/uipages_test.cpp` fails when a `ui/*.html` file is not embedded in `src/app.rc` or an embedded page is missing from the table. The links to the other pages in the top bar of a list page are one list too, `HUD_PAGES` in `ui/common.js`: a page writes `<nav class="hud-links" data-pages></nav>` and `pageLanguage()` fills it, marking the page itself.

**What the app puts into a page** (`UiSchemeFactory`): the design tokens and the API key at the start of `<head>`; the theme, the accessibility script and the language (`window.__nnLang`) at its end. A language change reaches open pages as a new `window.__nnLang` and a call of `window.__nnSetLang()`.

**Shared by the list pages** (history, bookmarks, downloads, passwords, permissions, extensions, settings): `ui/common.css` (top bar, search box, focus ring, screen reader helpers) and `ui/common.js` (`$`, `api()`, `apiThen(path, again)`, `pageLanguage()` and `tr()`, `twoStep()`, `searchBox()`, `focusOnCtrlK()`, `safe()`, `host()`). `apiThen()` is the click handler that asks the app and then reloads the list (`onclick = apiThen('passwords/delete?id=3', load)`, or `twoStep(btn, apiThen(...))`); passwords and site permissions use it, the other list pages make their requests differently (no JSON answer, or errors swallowed), so they keep their own. A page asks for both with `<!--nn:common-->` in its head, before its own `<style>` (`InsertCommonTags()`), so its own rules and script build on them. Both are plain files in the page, so a name the script declares must not be declared again by a page. The toolbar, the new tab page, the performance panel and the warning page do not use them.

**How a download is described** is `ui/download.js` (`NNDownload`): `size()`, `status(item)` (colour class, label, detail, percent), `actions(item)` (the buttons a row offers) and `call(kind, id)` (the request to `/api/downloads/`), with its own Indonesian for those words. The downloads page and the toolbar's popover both build their rows from it, so a state or a button is added once. A page asks for it with `<!--nn:download-->` in its head (`InsertDownloadScript()`); the toolbar needs this because it has no `common.js`. Each surface keeps its own layout and its own extras: the page has the remove button, the popover closes itself after OPEN or FOLDER.

**Translating a list page.** The page is written in English, and `pageLanguage(words, redraw)` takes its Indonesian as one list keyed by that English (the words several pages use are in `common.js`). Text, tooltips, placeholders and ARIA labels written in the page are translated by that call and turn back into the original English. Text the script writes goes through `tr('English with {0}', value)`, and `redraw` writes it again after a change of language, so call `pageLanguage()` before the script writes anything. A changed English sentence needs its key changed too, or it stays English. Names the app sends (permissions) are keys as well; keyboard shortcut names and error messages from the app are shown as sent, in English.

## Saved files

Everything NeonNet keeps in a file under `%LOCALAPPDATA%\NeonNet` is read and written through `src/files.h` / `files.cpp`:

- **Writing** (`files::Write()`): into `<file>.tmp`, forced onto the disk, then moved over the old file. A crash or a power cut leaves the old file or the new one.
- **A file that cannot be read** (it exists, but another program holds it, or it is larger than the reader allows): `files::Saved` refuses to save or delete it until it has been read, so changes to that list last only until NeonNet closes. A normal window says so at start-up (`WarnAboutUnreadableFiles()`). A userscript whose file cannot be read blocks changes to all userscripts.
- **A file that is not understood** (a damaged line, another header, an entry the reader does not keep): the reader calls `Unrecognised()`, and the file is copied to `<file>.bad` (`.bad2`, ... if taken) before it is first replaced. A reader must accept everything its own writer writes, or every start leaves a copy.
- **Entries that cannot be decrypted** (passwords and proxy profiles) are written back as they are. **DELETE ALL SAVED PASSWORDS** on the passwords page (shown when at least one login is listed) also removes the logins among them.

Each saved list has a module, none with CEF or window code, and a test:

| Module | File | Holds |
|---|---|---|
| `passwords` (and `secrets`: DPAPI, base64) | `passwords.dat` | saved logins and the sites to save none for |
| `proxies` | `proxies.dat` | proxy server profiles; the tunnel's state is in `proxyconn` |
| `engines` | `engines.dat` | the user's search engines, and which engine is chosen (registry) |
| `newtab` | `newtab.dat` | the quick note and speed dial; `newtab::Decode()` reads the JSON |
| `permissions` | `sitepermissions.txt` | what each origin may do; `main.cpp` maps CEF's flags to them and tells Chromium (`OnSiteAnswer()`) |
| `commands` | `keybindings.dat` | changed shortcuts (see [Commands and shortcuts](#commands-and-shortcuts)) |
| `store` (rules in `history`, `bookmarks`, `downloadlist`) | `history.txt`, `bookmarks.txt`, `downloads.txt` | the three lists behind one lock, and their files |
| `userscripts` (rules in `usrules`) | `userscripts\` | userscripts |

The files of the workspaces and of the session of tabs (`workspaces.txt`, `session.txt`) belong to the window: `sessionfiles` (`src/sessionfiles.h` / `sessionfiles.cpp`) owns their paths, when they are read and written, and what a missing, unreadable or misunderstood file means, through a `Storage` seam (`FileStorage` over `files::Saved` in the window, memory in `tests/sessionfiles_test.cpp`). The `session` module (`src/session.h` / `session.cpp`) says what the text holds and which saved tabs come back (see [Tabs, workspaces and split view](#tabs-workspaces-and-split-view)). `main.cpp` creates the tabs and calls `sessionfiles::Files` once it knows whether the window is incognito.

## History and bookmarks

`src/store.cpp` is the owner: it keeps the three lists in memory, writes them to `%LOCALAPPDATA%\NeonNet\history.txt`, `bookmarks.txt` and `downloads.txt`, and holds the one SRW lock, the incognito flag and the id counter the lists share. They are saved two seconds after a change (`TIMER_SAVE`) and when NeonNet closes (see [Saved files](#saved-files)). The timer saves on a thread of its own (`store::SaveInBackground()`): with a full history (20,000 visits, about 3 MB) making the text and writing it took about 13 ms on the UI thread. One save runs at a time (`saveMu`, taken before the SRW lock); the dirty flags are cleared under the exclusive lock and the text is made under the shared one, so a change made meanwhile marks its list again and is saved the next time. When a save is still running the timer tries again in two seconds, and once closing it saves on the UI thread, where `SaveIfDirty()` waits for a running one, so the last save before exit is complete. The lock is there because the UI thread records visits and downloads while the IO thread serves the API.

The rules themselves are in modules without a lock, a file or a window: `src/history.h` / `history.cpp` own the visits (the reload rule, the title, forgetting, clearing by period, the distinct origins, the JSON, the text file — `unix-time-ms TAB url TAB title`, with tabs, newlines and backslashes escaped — and the 90-day and 20,000 cap), `src/bookmarks.h` / `bookmarks.cpp` own the bookmark list (parent paths, the folders, add, edit, move, delete with its subtree, the JSON the pages read, the text file and the Netscape HTML import and export), `src/downloadlist.h` / `downloadlist.cpp` own the downloads list (create or update, the states, remove and clear, the cap, the JSON, the text file), and `src/listtext.h` / `listtext.cpp` hold the text helpers the lists share (UTF-8 and UTF-16, escaping, JSON and HTML quoting, `Bare()`). `store.cpp` keeps each `List` behind its lock, gives it the shared id counter, passes `UnixMs()` in for every timestamp and checks incognito before it changes anything. So the rules are tested with a fake clock in `tests/history_test.cpp`, `tests/bookmarks_test.cpp` and `tests/downloadlist_test.cpp`, and the helpers in `tests/listtext_test.cpp`.

The history module is a `List` that takes an id source and the time: `Visit(prevId, url, now)` (a reload of the newest entry refreshes its time), `SetTitle`, `Forget`, `Delete`, `ClearSince`, `OriginsSince`, `Json`, `Parse`/`Serialize`, and `TrimOnLoad(now)` for the 90-day and 20,000 cap. The downloads module is a `List` too: `Update(cefId, …, now)` creates the entry the first time a CEF id is seen and then updates it, `Get`, `PathActive`, `Remove`, `ClearFinished`, `Json(fileProbe)` (the disk question comes in as a callback), `Parse`/`Serialize`, and the 500-entry cap that never drops a running download. `store.cpp` forwards to them under its lock, and the public API in `store.h` is unchanged.

- **Recording:** `OnAddressChange` calls `store::Visit()` for http, https and file URLs (also for same-page navigations such as `pushState`). Reloading the newest entry updates its time instead of adding a row. `OnTitleChange` fills in the title. `OnLoadError` removes the visit again with `store::Forget()`.
- **Limits:** visits older than 90 days, and anything beyond 20,000 visits, are dropped when NeonNet starts.
- **API** (`https://neonnet.ui/api/`, served by `ServeApi()`):

  | Path | Answer |
  |---|---|
  | `history?q=` | Up to 1,500 visits, newest first, filtered by title or URL |
  | `history/delete?id=` | Remove one visit. Removing history by period is `cleardata/run` (see "Clear browsing data"); the history page links to it |
  | `bookmarks` | All bookmarks and folders, oldest first |
  | `bookmarks/add?title=&url=&parent=`, `bookmarks/folder?title=&parent=`, `bookmarks/delete?id=`, `bookmarks/edit?id=&title=&url=&parent=` | Create, edit, move or delete bookmarks and folders (`folder://` on disk with optional 4th `parent` column); `edit` and `add` reject anything that is not http, https or file |
  | `bookmarks/import`, `bookmarks/export` | Import and export Netscape Bookmark HTML files |
  | `downloads` | Up to 300 downloads, newest first (state, sizes, speed, `exists`, `openable`) |
  | `downloads/remove?id=`, `downloads/clear` | Remove one finished download from the list, or all finished ones |
  | `downloads/cancel?id=`, `downloads/open?id=`, `downloads/show?id=` | Posted to the UI thread as `WM_APP_DOWNLOAD` (see Downloads below) |
  | `settings` | Current settings (search engine, engine list and search URL, scanlines, automatic updates, installed copy, home page, ask-where-to-save, Downloads folder, versions) |
  | `settings/set?key=&value=` | Change one setting. Keys: `search` (an engine id), `scan`, `autoUpdate`, `askDownload` (`0` or `1`), `home` (empty, or an http, https or file address under 500 characters). Anything else answers 400 |

  The API answers only NeonNet's own pages (403 otherwise, see "API security"). A website's `fetch`, even with `no-cors`, cannot read or change the lists. A change made through the API runs on the UI thread, which then saves and refreshes the star (`OnStoreChanged()`).

  The dispatch is `api::Run()` in `src/api.h` / `api.cpp`: one case per request, the rules left in the module that owns them, and everything only the window can do (a changed list, the proxy, the posted download action, the clear-data run) arriving through an `api::Hooks` struct that `main.cpp` fills once. `settings::actions::ValidRequest()` (`src/actions.h` / `actions.cpp`) owns which `settings/set` keys and values are accepted, including the actions the page sends under a name that is not a setting.
- **Pages:** `history.html`, `bookmarks.html` and the new tab page fetch this API and build their lists with `textContent`. Links are only made for http, https and file URLs.

## Toolbar host and zoom

The toolbar (`chrome.html`) is served from `https://chrome.neonnet.ui/`, a second host handled by the same `UiSchemeFactory`, while the pages (new tab, history, bookmarks, downloads) stay on `https://neonnet.ui/`. Chromium stores zoom per host. On one shared host, zooming a page also zoomed the toolbar, which sits in a fixed-height area, so it shrank or was clipped. Its `/cmd` requests are relative, so they go to the same host. The toolbar may also use `api/` from its own host (for the downloads panel); the performance panel may not.

## Downloads

`OnBeforeDownload` and `OnDownloadUpdated` in `Client` forward to `dljobs::Jobs` (`src/dljobs.h` / `dljobs.cpp`), which owns every running download, who drives it (Chromium or the fast transfer), its state transitions, cancel, fallback to Chromium, shutdown, the status line summary, and temporary copies for the system player. The module has no CEF and no window code: CEF callbacks (`BeforeCallback`, `ItemCallback`, `Probe`), `PartFile` (`DiskHandle`), prompts, the store and UI notifications sit behind a `Host` seam, implemented by `fastdl::Host` in `src/fastdl.h` / `fastdl.cpp` (the CEF requests, the disk adapter, and the app's services through `fastdl::Env`) and faked in `tests/dljobs_test.cpp`. `main.cpp` keeps the window glue around it: the save and media prompts, `OnFastDlMsg()`, and the `dljobs::Jobs` itself, which the CEF clients reach through `fastdl::Reporter`.

`Jobs` feeds `store::DownloadUpdate()`, which forwards to `downloadlist::List::Update()` (`src/downloadlist.h` / `downloadlist.cpp`, tested with a fake clock and a fake disk in `tests/downloadlist_test.cpp`). It creates the entry the first time it sees a CEF download id (so a download is listed as soon as the save path is chosen) and then updates sizes, speed and state. The list is written to `downloads.txt` (`time TAB url TAB name TAB path TAB total TAB state TAB connections TAB category`; the last two are optional when it is read) like the others, but only when a state changes (start, finish, cancel): saving on every progress report would keep restarting the 2-second save timer. Entries loaded from disk that were still running become `DL_INTERRUPTED`. At most 500 entries are kept, and a running one is never dropped.

`src/downloads.h` / `downloads.cpp` hold the download rules and the fast download; the module has no CEF and no window code.

- **Rules:** `CleanName()`, `Category()`, `FreePath()` (the " (1)" names), `Openable()`, `Unplayable()`, `Attachment()` and `PlayerName()`.
- **Start:** `dljobs::Jobs` asks where to save when the user wants that (`AskSavePath`). A probe (`StartProbe`) asks for the first byte; when `SizeInParts()` then gives at least `SPLIT_FROM` (256 KB), CEF's own stream is canceled and a `downloads::Transfer` takes over. Otherwise CEF downloads the file.
- **Parts:** the file is split into up to 16. A connection that is done takes over a part nobody is fetching, or half of what is left of the largest one (2 MB or more). An answer is used only when it is for what was asked: 206 with a `Content-Range` that starts there (and names the same size, if it names one), or 200 for the whole file. A part is given up after three tries in a row that each bring it less than 64 KB further.
- **Outside:** `Transfer` reaches the network through `Network` (`fastdl::FastNetwork` in `src/fastdl.cpp`: one `CefURLRequest` per part) and the disk through `Disk` (`PartFile`: a thread writes into `<file>.nnpart`, marks it as a file from the internet and renames it). The thread reports to the window thread with `WM_APP_FASTDL`.
- **The mark:** Windows looks at the `Zone.Identifier` stream before it runs a downloaded program or the macros in a document. Chromium sets it on what it writes itself, `PartFile` on a fast download.
- **Closing:** `Jobs::CloseAll()` puts finished files in place, cancels the others and waits for their writing, because the thread ends with the process.
- **Tests:** `tests/downloads_test.cpp` runs a transfer against a server that exists only in the test, and `PartFile` against real files; `tests/dljobs_test.cpp` checks every transition and ownership rule through the `Jobs` interface.

Not handled: a transfer fails when the server refuses all its connections, although a single stream might work, and parts are not compared by `ETag`.

`Jobs` keeps each active download's `ItemCallback` behind the seam so Chromium-driven downloads can be canceled. `downloads/cancel`, `open`, `show`, `retry` and `folder` post `WM_APP_DOWNLOAD` with the entry id, and `DoDownloadAction()` does the work after the page has its answer. The page never sends a path: the file is looked up by id in the list, must exist and be finished, and `OPEN` is refused for programs and scripts (`downloads::Openable()`). `SHOW` runs `explorer.exe /select,"<path>"`. `downloads.html` polls `/api/downloads` once a second while it is visible and updates rows in place, so buttons stay clickable.

`OnContextInitialized` also sets the Chromium preference `download_bubble.partial_view_enabled` to false (the "Don't show when downloads finish" option). Without it Chromium pops up its own unthemed download bubble after every download. A `disable-features=DownloadBubble` switch did not remove it; the preference does.

**Extensions from the Chrome Web Store.** With the `disable-extensions` switch off (see [Chromium settings and why](#chromium-settings-and-why)), the store's "Add to Chrome" shows Chromium's own "Add <name>?" dialog and then makes Chromium ask for the package through `OnBeforeDownload` like any other download (`https://clients2.google.com/service/update2/crx…`, type `application/x-chrome-extension`), and Chromium installs the extension only after that download finishes. `dljobs::Jobs` recognises it with `extdl::IsWebStoreInstall()` (`src/extdl.h` / `extdl.cpp`, no CEF and no window code, `tests/extdl_test.cpp`): https; the request and, when it has one, its origin on `clients2.google.com`, `clients2.googleusercontent.com` or `chromewebstore.google.com` (the exact host, with no login and no port); and the update service's path, a path ending in `.crx`, or that exact MIME type. A `.crx` from anywhere else stays an ordinary download. Such a download gets a temporary file in `%LOCALAPPDATA%\NeonNet\Temp\crx` (`TempExtPath()`; the name comes from `extdl::TempName()`, which keeps an extension id as `<id>.crx` and otherwise reduces the suggested name to letters, digits, `_` and `-`), `Continue()` is called on that file, and the job is kept out of the downloads list and the status line. `return false` is not used because it cancels the download, and Chromium would never get the package. Chromium reads the file after the download ends, so it is not deleted at once: `SweepTemp()` leaves it for 30 seconds and then deletes it as soon as Windows lets go — at start-up, every 20 seconds while the folder holds files, and in `BeginClose()`. The incognito window uses `Temp\crx-incognito`, like its player copies.

**Listing the installed extensions.** CEF 158 has no extension API, so NeonNet reads what Chromium leaves in the profile. `extscan::Installed()` (`src/extscan.cpp`, the only file access) reads `Default\Secure Preferences` and, for each folder in `Default\Extensions\<id>`, the newest version folder's `manifest.json` and `_locales\<en|en_US|en_GB|any>\messages.json`, and hands the text to `extlist::Build()` (`src/extlist.cpp`, no file, CEF or window code; `tests/extlist_test.cpp`). `Build()` decides what is listed: location 1 (installed) or 4 (`--load-extension`) only, never component or external ones such as the PDF viewer, a 32-letter id `a`–`p`, enabled unless `disable_reasons` or `state` says otherwise, `__MSG_key__` names resolved from the messages (the raw key when missing), and the options and popup pages only as paths inside the extension (nothing absolute, no `..`, no scheme). `extlist::PageUrl()` builds the address to open from a listed extension (`chrome-extension://<id>/<page>`, or `chrome://extensions/?id=<id>` for Manage); the page sends an id and one of `options` and `manage`, never an address, and an id that is not listed gets 404. The routes are `api/chromeext` (read), `api/chromeext/open` and `api/chromeext/store` (both refused in an incognito window, whose list is empty). Removing an extension stays on Chromium's own `chrome://extensions` page, which opens in a tab: `chrome.management.uninstall` needs a user gesture and still shows Chromium's own confirmation window, so there is nothing to hide. Each entry also carries its icon as a PNG data URL (`extscan` reads the file the manifest names, `extlist::PngDataUrl()` checks the signature), so the toolbar needs no file route. The details view (the **Details** button on a card, a dialog in `ui/extensions.html`) shows what `Build()` also reads from the manifest: `manifest_version`, an http(s) `homepage_url`, the API `permissions` by name (at most 40, names of letters, digits, `.` and `_` only), and the sites it can reach (`host_permissions`, match patterns that Manifest V2 keeps in `permissions`, and `content_scripts` matches; at most 30, deduplicated, with `allSites` set when one of them covers every site). The page turns known permission names into words (its dictionary holds the Indonesian) and shows an unknown name as it is. Removing stays on `chrome://extensions` (the dialog's button for it). The listing reads files Chromium writes lazily, so an extension that was just installed or switched shows after Chromium flushes its preferences, and the page reloads its list when it becomes visible again.

**Turning an extension on or off.** CEF 158 has no call for it, so a hidden browser (`g.extCtl`, 0x0, `SW_HIDE`, in the profile's request context, out of the tab, focus and request-blocking logic like the popup panel) shows `chrome://extensions`, and the script of `extctl::SetEnabledScript()` runs in it through `Runtime.evaluate` (`awaitPromise`): the page has `chrome.management`. `extctl` (`src/extctl.cpp`, no CEF, window or file code; `tests/extctl_test.cpp`) holds the rules: `ValidId()` (32 letters a to p, the only form that reaches a script), the script text, `ParseOutcome()` (reads the DevTools answer, never trusts its shape), `Pending` (message id to extension) and `Switcher`, which owns the queue, the 15 s retry budget, the pending switches and what is published. It reaches the window only through `extctl::Host` (`ExtCtlHost` in `src/main.cpp`: create the page, check it shows `chrome://extensions`, send the script, set the retry timer, store the state in `g_extEnabled`), so the whole flow is tested with a fake host. The route `api/chromeext/enable?id=&on=` (refused in incognito) checks the id is listed, starts the switch and answers at once; `ExtCtlObserver` passes the answer to `Switcher::Answer()` on the window thread, which publishes the state Chromium reports. Chromium writes its preferences lazily, so the list read from disk can be stale for many seconds: `extlist::Overlay()` puts the remembered state over the list until the file agrees. The details dialog asks `api/chromeext` every 300 ms (6 s at most) until the state it wanted shows. Right after the browser is made it may still be `about:blank`, and `chrome.management` can come a moment later: `Switcher::Flush()` retries every 250 ms for 15 s (`Switcher::RETRY_MS`, `MAX_TRIES`), and the script waits 5 s for it. A switch to off ends the extension's service worker; the profile gets `disable_reasons: [1]`.

**The popup panel.** An extension's popup is shown under a puzzle button in the toolbar (`#extb` in `ui/chrome.html`, shown only when an enabled extension has a popup). The menu under it ends with a **Manage extensions** row that opens `extensions.html` in a tab. The button sends the command `extpopup` with the id and the right edge of the button (CSS px). Everything that is a rule lives in `src/extpopup.cpp` (no CEF, no window; `tests/extpopup_test.cpp`): `Place()` puts the panel under the button, clamps it to Chrome's popup limits (25x25 to 800x600 DIP, 320x240 until the page reports its size) and to the page area; `Session` holds the one open panel and turns a toolbar request, a size report or a window event into a `Plan` (`close`, `open`, `move` + `rect`) that `main.cpp` only carries out (`RunExtPopupPlan()`). `React()` says which events close it: a click on a tab, selecting or navigating a tab, Escape, the same button again, a minimised window or the page closing itself; resizing the window moves it.

The panel is a child `CefBrowser` in the profile's request context, created at `about:blank` (`g.creatingExtPopup`) and then sent to `chrome-extension://<id>/<popup>`. CEF 158 gives every browser its own Chromium window, so inside a popup `chrome.tabs.query({currentWindow:true})` would answer with the popup itself, and a new browser counts as the last focused window. `PopupScriptFor(pageUrl)` therefore runs first in the popup (`Page.enable` + `Page.addScriptToEvaluateOnNewDocument` over `ExecuteDevToolsMethod`; injecting from the render process came too late for `chrome.*`): it finds the tab that was showing by its address and points `currentWindow`, `windows.getCurrent` and `windows.getLastFocused` at it. The same script reports the page's size through `__nnExtPopupSize` (a V8 function the render process defines for tagged extension frames), which arrives as `nn.extpopup.size` in CSS px and is converted with `MulDiv(x, dpi, 96)`. Clicks on the page arrive as `OnGotFocus` of a tab browser; Escape is caught in `OnPreKeyEvent` whichever browser reports it, because CEF attributes keys for the popup's window to another browser. The panel is refused in incognito windows.

## Performance panel

The panel is a second UI browser, `g.panel`, showing `performance.html` on `chrome.neonnet.ui` (like the toolbar: its own zoom, and allowed to use `/cmd`; `api/` stays closed to it). It is created when opened and closed when hidden, so it costs nothing while closed. `ContentRect()` loses `PANEL_DIP` on the right while it is open, `PanelRect()` is the strip it takes, and `Layout()` places it. `IsUiBrowser()` (toolbar or panel) replaces `IsChrome()` where the rule is "NeonNet's own UI": no popups, no context menu. The app pushes data to the page with `ExecuteJavaScript("nnPerf(json)")` every 2 seconds (`TIMER_PERF`; 4 seconds when only a limiter is on, the timer stops when nothing needs it), and the page sends commands as `perf.*` through `/cmd` (`OnPerfCommand()`); no other command is accepted from it.

**Tab to process:** a renderer sends its process id to the browser process from `OnContextCreated` for every main frame (`nn.pid`), which sets `Tab::pid`; it is believed only when it names a process NeonNet started (`perf::Started()`). CEF has no call for it, and a DevTools or task manager route does not map tabs to processes. Tabs that share a process (same site, related windows) get the same figures, flagged `shared`. Cross-process iframes use other processes and are not counted for the tab.

`perf.cpp` has the Windows part: `Sample()` takes one process snapshot, follows the parent ids from this process, and reads each one's private working set (`PROCESS_MEMORY_COUNTERS_EX2`, declared in `perf.cpp` because the header target is older) and CPU time, as a share of all processors since the last sample. The snapshot runs on a thread of its own and the window thread applies the result when it arrives: reading the whole process list costs about 13 ms (up to 68 ms at times), which would drop a frame of whatever the window was painting. `TrimWorkingSets()` calls `EmptyWorkingSet` on all of them, and `SetBackground()` sets `BELOW_NORMAL_PRIORITY_CLASS` plus the power-throttling state (EcoQoS). Clean memory (`CleanMemory()`) sends `HeapProfiler.collectGarbage` to every tab, and 1.2 seconds later (`TIMER_TRIM`) trims all working sets and samples again. Trimming changes the working set, not the commit: pages come back when used, so the drop is not a lasting saving.

**Sleeping tabs:** `UnloadTab()` sets `Tab::discarding` and calls `CloseBrowser(true)`; `OnBeforeClose()` then keeps the tab, sets `discarded` and clears the browser, instead of `CloseTab()`. `SelectTab()` calls `RestoreTab()`, which creates a new browser for the tab's address, like `CreateTab()`. The selected tab is never unloaded, and closing is forced, so a page cannot ask "leave this page?". `ApplyRamLimit()` runs every time `TIMER_PERF` fires and sleeps at most one tab per 5 seconds, so the figures can catch up. The battery saver sleeps the first background tab, in strip order, that has been idle for 3 minutes; the RAM limit sleeps the background tab with the oldest `lastActive` while the total is over the limit. A tab on screen (selected or in split view) is never slept by these. The CPU limiter (`ApplyBackgroundLimit()`) lowers the priority of the renderer of every background tab, and of the hidden dock apps, and remembers what it set per process. The rules behind these are in `src/sleep.h` / `sleep.cpp`, a module with no CEF and no window code, and `tests/sleep_test.cpp` checks them: `SleepFacts()` in `main.cpp` gathers each tab's facts, the module decides, and `main.cpp` carries the answer out (`UnloadTab()`, `perf::SetBackground()`, the notices). The network limiter (`ApplyNetworkLimit()`) caps the download speed of all tabs or background tabs via DevTools `Network.enable` and `Network.emulateNetworkConditions` (`NetLimitKB`, `NetLimitAll`). These settings are stored in the registry (`RamLimitMB`, `BgLimit`, `NetLimitKB`, `NetLimitAll`).

The panel's memory figures are split by `src/perfpanel.h` / `perfpanel.cpp`, a module with no windows and no CEF. `PushPerf()` fills its `Inputs` from the process snapshot, the pids of the tabs (0 when a tab has no process) and the dock apps, and the toolbar and panel pids, and `Measure()` returns the bytes of NeonNet itself (its own process plus the toolbar and panel processes that no tab or dock app uses), of the tabs and dock apps (each process once, however many tabs share it), and of the engine (everything else: GPU, network, utility; never below zero), together with the number of tabs and dock apps per process, which the page shows as `shared`. `tests/perfpanel_test.cpp` checks the arithmetic.

## Page effects

`src/pageeffects.h` / `pageeffects.cpp` decide which **page effects** (see [GLOSSARY](../GLOSSARY.md)) a browser gets, when, and with what value: the accessibility tree, reduced motion, high contrast, scanlines, Force Dark and smooth scrolling. The module has no CEF and no window code. `main.cpp` gathers the settings (`PageEffectsNow()`) and the facts about a tab (`PageOf()`: its browser, whether it is asleep, its address, and whether its host has a Force Dark exception), asks the module, and carries the answer out with the CEF and DevTools calls (`ApplyEffects()` and the `Apply...` functions). Within one page the effects are set in this order: accessibility, reduced motion, scanlines, Force Dark, smooth scrolling. `tests/pageeffects_test.cpp` checks the decisions. `pageeffects::ScanScript()` is the scanlines script text.

| When | Asked | Effects | Pages |
|---|---|---|---|
| A browser is created (`OnAfterCreated`) | `OnBrowserCreated()` | accessibility and reduced motion, when they are on | every browser |
| A tab's browser is created | `OnTabCreated()` | Force Dark, when it is on, before the first load | tabs |
| A tab's main frame starts loading (`OnLoadStart`) | `OnLoadStart()` | scanlines and Force Dark, always, so a setting changed since is taken over | tabs |
| A tab stops loading (`OnLoadingStateChange`) | `OnLoadFinished()` | scanlines | tabs |
| A renderer's main frame starts (`nn.pid`) | `OnRendererStart()` | smooth scrolling (`nn.cfg`), always | every main frame |
| A setting changes | `OnSettingChanged()` | see the table below | see the table below |
| The Force Dark site exceptions change | `OnExceptionsChanged()` | Force Dark | awake tabs |

| Setting | Effects | Pages |
|---|---|---|
| `A11yTree` | accessibility | every browser, the toolbar, the performance panel and the dock apps included |
| `Scanlines` | scanlines | tabs with a browser |
| `ReducedMotion` | reduced motion, scanlines, smooth scrolling | awake tabs (scanlines), tabs and dock apps with a browser (reduced motion, smooth scrolling) |
| `HighContrast` | scanlines | awake tabs |
| `SmoothScroll`, `SmoothStep`, `SmoothTime`, `BatterySaver`, `BatteryAuto` | smooth scrolling | tabs and dock apps with a browser |
| `ForceDark` | Force Dark | awake tabs |

A tab is **awake** when it has a browser and is not asleep. The toolbar and the performance panel are not tabs or dock apps. They get accessibility, reduced motion when they are created, and smooth scrolling from `nn.pid`, but no scanlines and no Force Dark. Dock apps also get reduced motion and smooth scrolling when those settings change. Scanlines are on when the setting is on and neither reduced motion nor high contrast is (`ScanlinesOn()`; the window's own scanline paint asks the same question). Force Dark is on for a web page with no exception: NeonNet's own pages and the toolbar are never darkened. Where the override is set, it is set on or off, so a page that is excepted, or has Force Dark switched off, gets it cleared. A new tab with Force Dark off is left alone. The battery saver settings also send the smooth scrolling settings, although those do not depend on them.

The theme's CSS for NeonNet's own pages (`ThemeRuleCss()`) hides their scanline overlay (`body::after` and the new tab page's `div#scan`) when `ScanlinesOn()` is false (including for high contrast and reduced motion), and hides animations for reduced motion. That is theme, not a page effect, and stays in `main.cpp`.

## Smooth scrolling

`SMOOTH_JS` is evaluated in the main frame of every http(s) page next to the other hooks. It listens for `wheel` and `keydown` on the window in the bubbling phase (so the page's own handlers run first and a handled event is left alone, `defaultPrevented`), finds the element that can scroll in that direction (`targetFor()`, falling back to the document), and animates it with `requestAnimationFrame` and `scrollTo({behavior: 'instant'})` (so a page's CSS `scroll-behavior` does not smooth twice). A new wheel step extends the target of a running animation and restarts the easing from the current position. Precision touchpad gestures are not touched, because they are smooth already and have their own momentum: an event is theirs when its `deltaY` is small (under 40) or fractional, when its `wheelDeltaY` is not a multiple of 120 (one wheel notch; a fast swipe sends big steps that are not), or when it comes within 500 ms of such an event. A touchpad event also stops a running animation.

The script learns its settings from the browser process: the renderer's `nn.pid` message (sent for every new page) is answered with `nn.cfg` (on, step, time), and a changed smooth scrolling setting sends `nn.cfg` to the main frame of every tab. Both are decided in `pageeffects` (see [Page effects](#page-effects)). The renderer keeps the script's receiving function in C++ (`g_cfgRecv`, by frame; registered through `__nnpc`, which the script removes from the global object), as for the password manager. Registry values: `SmoothScroll`, `SmoothStep` (70, 120 or 200: 120 means a 100 px wheel step moves 120 px) and `SmoothTime` (250, 400 or 700 ms).

## Docked developer tools

`OpenDevTools()` calls `ShowDevTools()` with `SetAsChild(g.hwnd, ContentRect())`: the tools are a child window of the NeonNet window (or, for the "separate window" position, a popup). `Tab::dev` holds their browser (set in `DevToolsClient::OnAfterCreated`, cleared in `OnBeforeClose`); F12 closes them when open (`CloseDevTools()`).

Docked tools work the way they do in Chrome: they are started with `can_dock=true` (`OnLoadEnd` loads their address once more with it, since an embedded window does not get it; that parameter is also what shows the device toolbar and the Dock side row of their menu) and then lay themselves out over the whole page area, bottom, right or left, leaving a hole where the page belongs. They report that hole with `setInspectedPageBounds`; `DEVTOOLS_DOCK_JS` (run in the tools page) wraps `DevToolsHost.sendMessageToEmbedder` and passes it on as a console message (`__NN_BOUNDS__x,y,w,h`) that `DevToolsClient::OnConsoleMessage` stores in `Tab::devHole` (scaled to pixels). `Layout()` puts the tools' window under everything (`HWND_BOTTOM`, full area) and the page's window into the hole. So a dock side change, the splitter and the device toolbar (which draws its frame inside the hole) need nothing else from NeonNet.

The same wrapper reports a dock side choice (`setPreference currentDockState`, as `__NN_DOCK__<side>`), which is saved in the registry (`DevToolsDock`: 0 bottom, 1 right, 2 left, 3 separate window; **Settings > DEVELOPER TOOLS** sets the same value). Changing between docked and a window of its own closes the tools and opens them again (`WM_APP_DEVOPEN`), because the kind of host window differs. The tools remember their own last side and start out unaware of NeonNet's choice, so after they load the script imports their `DockController` and sets the wanted side, then says `__NN_READY__`; dock messages before that are ignored. This depends on the tools frontend's module path and API of this Chromium version; if they change, the position may not follow the setting (the page then still shows fully).

## Site permissions and the lock panel

`src/permissions.cpp` lists the permissions NeonNet knows (key, label, question) and keeps the answers in `sitepermissions.txt` (a plain list: origin, key, 1 allow or 2 block), which an incognito window neither reads nor writes. `PERM_FLAGS` in `main.cpp` says which CEF permission and media flags mean each of them, and `PermKeys()` turns a request (`OnShowPermissionPrompt` or `OnRequestMediaAccessPermission`) into keys. `ShowDlgReq()` first looks each key up (`permissions::Get()`): any block denies, all allowed accepts, otherwise the themed dialog asks and the answer is stored for every key of the request. The module reports every change, and `OnSiteAnswer()` passes the JavaScript and pop-up answers on to Chromium's content settings.

`SendState()` adds `site` (`SiteJson()`: origin, host, kind secure/insecure/internal, `warn` for a certificate exception, and the permission values) to the state the toolbar gets. The lock panel in `chrome.html` is drawn like the address suggestions (the host makes the toolbar taller through `dropdown`, and clips the toolbar window to its top row plus the panel's x range so the page stays visible beside it). Its buttons send `siteperm\n<key>\n<0|1|2>`; the host applies it to the origin of the page that is shown, never to an address the toolbar names. `opentab` opens a NeonNet page in a new tab. `neonnet://permissions` (`ui/permissions.html`) uses `/api/siteperms`, `/set`, `/reset` and `/clear`, validated with `permissions::ValidOrigin()` and `permissions::Find()`.

## Network speed

`NetSample()` (every second, `TIMER_NET`) reads `GetIfTable()` and, per adapter of type Ethernet, IEEE 802.11 or mobile broadband that is operational and whose description does not name a virtual, VPN, TAP, Bluetooth or WAN miniport device, takes the difference of the 32-bit in and out octet counters since the last sample (unsigned subtraction, so a counter wrap is harmless) and divides it by the elapsed time. `Paint()` draws both rates in two fixed-width columns at the left of the status bar, so the status text after them does not jump. The timer stops when the setting is off, and a minimized window is not sampled. It measures the whole computer: per-process traffic is not available from the adapter counters.

## Proxy tunnel

`src/proxyconn.h` / `proxyconn.cpp` keep the state of the proxy tunnel: whether it is on, which saved profile it uses, the WebRTC choice, the last error, and the check of the server. The module has no Win32, CEF, sockets or threads; `main.cpp` supplies a `proxyconn::Host` (a TCP check on a thread, the registry, the window message) and carries out what `Current()` returns as CEF's `proxy` and `webrtc.ip_handling_policy` preferences. A check that finishes after a newer one, or after the user turned the proxy off, changes nothing; choosing a profile while the proxy is on or being checked starts a new check; a server that turns the saved login down and asks again at once gets it twice at most; an incognito window remembers nothing. `tests/proxyconn_test.cpp` checks these rules with a fake host that finishes each check when the test says. `main.cpp` holds one `proxyconn::Connection` (`Proxy()`) for the run, made with `g.incognito` from the command line: before the window is created, `ProxyLoad()` reads the saved choices from the registry after `proxies::Load()`, and after that the settings page, the toolbar, the command line and `GetAuthCredentials()` all go through it. The saved profiles are added and removed through `SaveProfile()` and `RemoveProfile()`, which also move the state (the first profile saved becomes the active one, and removing the last turns the proxy off); `Snapshot()` is what the rest of the window reads. `WM_APP_PROXY`, posted by `Changed()`, applies `Current()` to the browser's contexts.

## Certificate errors, HTTPS-only mode and the warning page

`OnCertificateError()` returns `false` (the load is cancelled) unless the user chose to proceed for that `host:port` earlier in this run (`g.certAllow`, then `callback->Continue()`). The cancelled navigation ends in `OnLoadError()`, which for a certificate code (-200 to -219) loads `https://neonnet.ui/warning.html?kind=cert&code=...&url=...` and shows the failed address in the address bar (`errorUrl`, as for the SIGNAL LOST page). The warning page is a NeonNet page, so its **PROCEED** button can call `/api/settings/set?key=proceed&value=cert|<url>`; `ApplySetting()` honours it only for an address NeonNet itself warned about (`g.warned`), so a web page that links to `warning.html` cannot create an exception. Exceptions live in memory only.

HTTPS-only mode (setting `HttpsOnly`): `OnBeforeBrowse()` asks `webrules::CheckNavigation()` about every main frame navigation of a tab (see [Web requests](#web-requests)). A `GET` to `http://` is sent to `https://` instead (unless the host cannot have a certificate: no dot, an IP address, `.local`, `.localhost` ...; or the host is in `g.httpAllow`): the handler cancels it and posts a `NavTask` that loads the new address. `Tab::upgrade` (a `webrules::HttpsUpgrade`) remembers both addresses until the tab goes to another page: when the `https://` load fails (`OnLoadError()` asks `Failed()`), the warning page `kind=https` is shown for the original address, and **CONTINUE** adds the host to `g.httpAllow`.

## Web requests

`src/webrules.h` / `webrules.cpp` decide what NeonNet does with the requests of a tab: the block list, which of ads and trackers a listed host is, trimming the referrer, tracking parameters and HTTPS-only mode. They also say what a failed load shows and remembers, and what a tab does with a new address. The module has no CEF and no window code; the handlers in `main.cpp` say what they know, ask once and carry the answer out. Hosts, sites and site exceptions come from `sites`. `tests/webrules_test.cpp` checks the rules with a small block list of its own.

| Function | Asked by | Answer | Thread |
|---|---|---|---|
| `CheckRequest()` | `GetResourceRequestHandler()` | allow, block (ad or tracker) or trim the referrer | any (NeonNet: IO) |
| `CheckNavigation()` | `OnBeforeBrowse()` | the address to load instead, if any | the one that owns the tab and `g.httpAllow` (UI) |
| `HttpsUpgrade::Failed()` | `OnLoadError()` | whether the failed load was an upgrade, and the address asked for | the same (UI) |
| `StripTrackingParams()` | **Copy clean link** (and `CheckNavigation()`) | the address without tracking parameters | any |
| `LoadBlocklist()`, `BlocklistReady()` | `LoadBlocklistAsync()` | | any |

`CheckRequest()` asks for the page's address and the referrer through `RequestFacts` only when the answer depends on them, because it runs for every request. With the referrer setting (`StrictReferrer`) on, a request to another site than its referrer's gets a handler that sends only the referrer's origin (`StrictReferrerHandler`).

`CheckNavigation()` takes tracking parameters (`StripTracking`) out of a `GET` first, unless the site is a tracker exception, and only otherwise looks at HTTPS-only mode (see [above](#certificate-errors-https-only-mode-and-the-warning-page)).

## Tracker and ad blocking

`ui/blocklist.txt` (a resource, `IDR_BLOCKLIST`) is generated by `tools/make_blocklist.py`: the `||domain^` rules (without path, and with no options or only third-party and resource-type options) of EasyList and EasyPrivacy, Peter Lowe's list, and `tools/blocklist-extra.txt`, with subdomains of listed domains dropped. The first time blocking is on, `LoadBlocklistAsync()` hands the resource to `webrules::LoadBlocklist()` on a background thread, which keeps it as a sorted list and then marks it ready; the list is never changed after that, so the IO thread reads it without a lock. `webrules::CheckRequest()` blocks a request only when blocking of its kind is on (a host containing a word such as `analytics` or `track` counts as a tracker, any other as an ad), the request is not a navigation, its host or a parent domain is listed, the page (main frame address) is not one of NeonNet's, is not the same site (`sites::SiteOf()`: the last two labels, three for `co.uk`-style endings) and its site is not an exception. `Client::GetResourceRequestHandler()` (IO thread) then returns a `BlockHandler`, whose `OnBeforeResourceLoad()` counts the request and returns `RV_CANCEL`. `g.blockedCount` is shown on the settings page. NeonNet's own pages and the toolbar are never filtered.

## Websites and site exceptions

`src/sites.h` / `sites.cpp` read hosts, **sites** and **origins** out of addresses (`HostOf()`, `SiteOf()`, `OriginOf()`, see [GLOSSARY](../GLOSSARY.md)) and own the five lists of **site exceptions**. Each list decides which hosts one entry covers (`EntryFor()`):

| `sites::List` | One entry covers | Registry value |
|---|---|---|
| `Ads`, `Trackers` | the whole site, subdomains included | `AdsExemptHosts`, `TrackersExemptHosts` |
| `ThirdPartyCookies` | exactly the host that was entered | `Cookie3pExemptHosts` |
| `ForceDark`, `KeepAwake` | one host, `www.` ignored | `ForceDarkExempt`, `KeepAwakeHosts` |

Callers ask `Excepted(list, host)`; they never match entries themselves. Reading is safe on any thread (request handlers ask on the IO thread). Lists change through `Toggle()`, `Add()`, `Remove()` and `Clear()` on the UI thread, which save the list (not in an incognito window) and call `OnSitesChanged()` in `main.cpp`: it applies cookie exceptions, sends Force Dark to the tabs (`pageeffects::OnExceptionsChanged()`) and refreshes the toolbar. Reloading a page is left to the shield button. `main.cpp` decides only which pages can have exceptions (`WebHost()`: http and https, not NeonNet's own pages), and `PageOf()` passes the answer on to the page effects. Values are stored as text, entries separated by `;`, through the same `settings::Storage` as the settings. Saved passwords and site permissions belong to one origin and keep their own lists; they use the address functions only.

## Helper scripts in web pages

`MEDIA_HOOK_JS`, `PW_HOOK_JS` and `SMOOTH_JS` are evaluated before a page's own scripts, but in the same JavaScript world: afterwards the page can replace any built-in and call anything it can reach. The two whose messages make the browser process act (the media reporter and the password manager) therefore:

- are strict, so the page cannot reach their functions through `.caller` or a stack trace;
- take the built-ins that matter before the page runs and call them through `Reflect.apply`: what builds the password list and listens to it, and what says whether the user has just done something;
- open a player or fill a password only after a trusted event, never after one the page made up.

What this cannot stop: a page that gets a real click from the user can still use it, for example by covering the password list with something else, or by playing a broken video on that click. Closing that would take a list drawn by the browser itself, or a question before the player opens.

## Saved passwords

`passwords.dat` holds one line per login (`E`, an encrypted blob with the site and user name, and an encrypted blob with the password) and one per never-save site (`N`); every blob is `CryptProtectData` output with a fixed entropy string (`secrets::Protect()`; changing the string would make every saved file unreadable), base64 encoded. `src/passwords.cpp` keeps the list: in memory the password stays encrypted and is decrypted for the moment of filling, and the list has a lock because the manager page reads it on the IO thread. An incognito window neither loads nor saves the file. Chromium's own password manager and autofill are turned off with preferences (`credentials_enable_service`, `profile.password_manager_enabled`, `autofill.*`) in both request contexts.

The page side is `PW_HOOK_JS`, evaluated in the main frame of every http(s) page in `OnContextCreated()` next to `MEDIA_HOOK_JS`. It receives two native functions (`send` and `reg`, removed from the global object at once, like the media reporter). It reports a login being sent (a trusted `submit`, click on a button, or Enter in a password field: `isTrusted` is checked), then whether the password field went away on the same page (`ok`) or what the next page shows (`page`, sent by every page). It shows the list of saved user names in a closed shadow root under the field, and fills the fields only when a trusted click on an entry comes back as a `fill` message. The browser process (`Client::OnPw()`) works from the frame's address as the browser knows it, never from what the page claims. Replies go to the renderer as the process message `nn.pw`; the renderer keeps the page's receiving function in C++ (`g_pwRecv`, by frame), out of the page's reach. The save question is a `DlgReq::PWSAVE` in the normal dialog queue.

`src/pwcapture.h` / `pwcapture.cpp` decide what each message does: which user names to offer, which login to fill, which login to keep in `Tab::pw` for 25 seconds, and when to ask to save it. The module has no CEF and no Windows headers; `main.cpp` supplies a `pwcapture::Host` over `passwords::`, the `SavePasswords` setting and `GetTickCount64()`, `pwcapture::DecodeSubmit()` reads a submitted login, and `main.cpp` carries out the result (a `nn.pw` reply or a `DlgReq::PWSAVE`). A submitted login is kept only when saving is on, the site is not on the never-save list, the password is 1..500 characters, the user name at most 300, and it is not the saved one; it is offered only while fresh and the page says the login worked, otherwise it is wiped. `tests/pwcapture_test.cpp` checks these rules with a fake host.

## Dialogs and permission prompts

`Client` is also a `CefJSDialogHandler` and a `CefPermissionHandler`. `OnJSDialog()` (alert, confirm, prompt), `OnBeforeUnloadDialog()`, `OnShowPermissionPrompt()` and `OnRequestMediaAccessPermission()` do not show anything: they put a `DlgReq` (kind, origin, text, and the CEF callback) in a posted `WM_APP_DIALOG` message and return `true`. The window procedure runs `OnDialogMsg()`, which queues the request and shows them one at a time with `ShowDlgReq()`; it then answers the callback (so a callback is never answered from inside the browser's own callback, the same pattern as the right-click menu). `RunDialog()` builds one window class (`NeonNetDialog`): title, message, optional `EDIT` controls and clipped buttons, painted like the menus (`PaintScanlines()` is shared with `PaintMenu()`). It disables the main window (`EnableWindow(FALSE)`) while it runs its own message loop, handles Enter, Esc and Tab itself, and answers `cancelId` when NeonNet closes, so no callback is left open. `g.permMemo` keeps allow/block answers by origin and permission set for the life of the process. Pages of NeonNet itself (`IsUiBrowser()`) never get a prompt: they are answered with "deny", which also stops Chromium's "access other apps on this device" bubble when the toolbar loads a site icon from a local address.

**Logins asked for by a server** reach `GetAuthCredentials()` only because of the `disable-chrome-login-prompt` switch (see [Chromium settings and why](#chromium-settings-and-why)). `Proxy().AuthLookup()` answers the proxy server that is in use (`proxies::IsServer()`) with its saved login, and nobody else; after two tries for the same server within three seconds it gives up, so a wrong password ends the request. Chromium keeps a login that worked and asks again only when it is turned down. A website's own request (HTTP sign-in) is not answered: its page for status 401 is shown, and the password manager does not cover it. SOCKS5 logins are not possible: Chromium offers a SOCKS5 server no way to log in. Fast download requests have no login handler of their own and rely on the login Chromium already keeps.

## Tabs, workspaces and split view

`src/tabs.h` / `tabs.cpp` own the **tab strip** (see [GLOSSARY](../GLOSSARY.md)): the order of the tabs, the **workspace** each one belongs to, the active workspace and the tab each one had last, the active tab, and the **split view** pair. The module has no CEF and no window code, and `tests/tabs_test.cpp` checks its rules. `main.cpp` keeps one `tabs::Strip` (`g.strip`) and no copy of any of this. Its `Tab` (the browser and everything about the page) derives from `tabs::Entry`; the strip owns the tabs and alone sets their id, workspace and pinned flag.

| What | Rule |
|---|---|
| Order | Pinned tabs always form the left end of the strip. A new tab or pop-up goes to the place asked for, or right after the active tab, but never among the pinned ones. A restored tab goes to the end of its group |
| Membership | A new tab or pop-up joins the active workspace. There is always a workspace, 12 at most |
| Selecting | Switches to the tab's workspace, which remembers it. Leaving a workspace remembers its active tab too |
| Closing the active tab | The other pane of split view takes over, else the tab now at its place in the workspace. A workspace on screen that is left without tabs gets a new one |
| Moving a tab to a workspace | That workspace remembers it. When it was active, the first tab left behind takes over |
| Switching workspaces | The tab it had last, else its first, else a new one |
| Deleting a workspace | Its tabs join the first of the others, which is switched to if the deleted one was active |
| A pop-up that never opened | When it was active, the first tab of the strip takes over |
| Split view | Two tabs, shown side by side. It ends when the user leaves it, a pane is closed or moved, or a workspace is switched to or added. Selecting or opening another tab of the workspace does not end it: it waits (`Strip::Held()`; `SplitView()` is empty meanwhile, so the layout shows the one tab) and comes back when one of its panes is selected, for instance from the pill in the tab strip. Selecting a tab of another workspace ends it. Either pane of the held split can be replaced with another tab of the same workspace (`Strip::ReplacePane()`, which swaps if the tab is already the other pane) |

An operation that can change the active tab is complete when it returns, and answers with a `tabs::Change`: the same tab stays (`Keep`), show the one the strip selected (`Show`), or open one because the active workspace has none (`Open`). `Follow()` in `main.cpp` carries that out: `ShowActiveTab()` (find bar, sleeping tab, fullscreen, layout, toolbar, limiters, focus), `CreateTab()`, or a redraw. Browsers, `Layout()`, focus, menus, the divider of split view (`g.splitRatio`), the list of closed tabs and both files stay in `main.cpp`.

The formats of both files and the start-up plan are in `src/session.h` / `session.cpp`, a module with no CEF and no window code, and `tests/session_test.cpp` checks them. `ReadWorkspaces()` and `ReadSession()` take the text of a file and return what they understood, with the verdict `understood` that `sessionfiles` turns into `Unrecognised()`; `WorkspacesText()` and `SessionText()` return the text to write, with the limits (12 workspaces, 200 saved tabs, 8000 characters of address, 200 of title, and 24, 4 and 16 characters of a workspace's name, icon and colour). `CleanLook()` cleans a workspace's texts the same way when it is read and when it is made or renamed. `PlanStart()` decides which saved tabs come back, whether a new tab opens, and which saved tab is selected; where a tab goes is still the strip's rule, so the plan asks a `tabs::Strip` of the same workspaces.

### Side tabs

The tab strip can stand on the left edge of the window instead of above the page ("side tabs", as Brave shows them). Three settings choose it, all under **Settings > Look > Toolbar**: `TabLayout` (`tabLayout`, `top` or `side`), `SideTabsCollapsed` (`sideTabsCollapsed`, off by default) and `AddressBarWidth` (`addressBarWidth`, `full` or `short`). The tab strip's right-click menu and the toolbar's `/cmd` commands `tablayout`, `sidecollapse` and `addrwidth` change them too. The layout and collapse commands (`sidetabs`, `sidecollapse`) have no default shortcut, can be rebound, and run from the command palette.

`geometry::Compute()` places the strip in `Frames::sideTabs`: from the chrome row down to the status bar, at the left edge, 240 DIP wide or 48 DIP collapsed to icons, and the page starts at its right edge. With the tabs on the side the chrome row loses the 38 DIP tab row and is 46 DIP tall, the address bar alone, so the toolbar paints in the window title bar beside the minimize, maximize and close buttons and one row is saved; the bookmarks and find rows still follow it. The strip gives way to the page's 200 DIP, the performance panel and the dock's 300 DIP, down to nothing in a window too narrow for all of them. Fullscreen hides it.

`AddressBarWidth` `short` keeps the address bar at most 560 DIP, centered, and the free space beside it is draggable title bar; `full` stretches it across the row as before.

The toolbar state carries the three choices as `tabLayout`, `sideCollapsed` and `addrWidth`, so `chrome.html` places the strip and the address bar without waiting for a settings round trip. The toolbar browser's region must include `Frames::sideTabs` beside `Frames::chrome`: the browser covers the whole interior and paints the merged top row and the vertical strip, and a region without the strip would clip it away.

**Width, hover and animation.** `SideTabsWidth` (160 to 400 DIP, default 240; `geometry` clamps it too) is the strip's full width; the toolbar sends `sidewidth` while its right-edge handle is dragged, throttled, and the window lays the page out again each time (`sideWidth` in the state). `SideTabsHover` (on by default) keeps the strip at 48 DIP and the toolbar opens it over the page. The toolbar window is clipped to a region, so a CSS transition would be cut off or leave a blank box: the toolbar animates the width itself, frame by frame (about 170 ms), and reports the width each frame with `sideregion <css px>`; the window widens the region to that width and raises the window, and `sideregion 0` releases it. Collapsing by button lays the page out at once and the strip shrinks over it; expanding by button opens the strip over the page first and then makes room for it. `prefers-reduced-motion` removes the animation.


## Tab order, pinned tabs and session restore

**Order:** the strip's order is the order on screen, left to right, and `SendState()` sends the tabs of the active workspace in it, with `pinned` for each tab. `chrome.html` sends `move`, `pin` and `tabmenu` commands (arguments separated by newlines: the tab id, then the new index among the tabs shown, or the click position and `devicePixelRatio`); `MoveTab()` passes the index to `Strip::Move()`, which keeps the tab in its own group (pinned or not). `ShowTabMenu()` opens the themed `RunMenu()` at the click and runs the choice itself (`T_PIN`, `T_DUP`, ...).

**Drag:** done in JavaScript with mouse events, not HTML5 drag and drop. A press selects the tab at once and records `drag`; after 5 px of movement the tab is lifted: it gets a `translateX` so it follows the pointer, and `insertBefore()` swaps it with a neighbour whenever its centre passes the neighbour's centre (only within the same pinned/unpinned group). `render()` returns early while a tab is dragged (a state push would rebuild the strip and lose the element), and the tab is found again by `data-id`, because the `select` answer of the press may already have rebuilt it. On release the final index is sent with `move`; the host answers with `SendState()` even when nothing moved, so the strip snaps back to the real order. A `mousemove` with no button down, or a window blur, ends a drag whose release was missed.

**Drag out of the strip:** more than 32 px past the strip's edge (below it for the top strip, to either side of the side panel) the tab floats: `chrome.html` sets `drag.floating`, keeps the tab in the strip as a dim placeholder (`.tab.dragging.floating`) and sends `splitdrag` 2 with the tab id and the offset the pointer holds it by (`grabX`, `grabY`, CSS px from its top left). The host shows `NeonNetTabDragGhost`: a `WS_EX_LAYERED | WS_EX_TRANSPARENT` child window of the frame, raised with `HWND_TOP` on every show, painted once per look through `UpdateLayeredWindow` (a 32 bpp DIB with the rounded card, its accent edge, a soft shadow and the title in `g.font`, all premultiplied by an alpha computed from the rounded rectangle's edge) and only moved on the following ones, at `GetCursorPos()` minus the grab offset, clamped to the window. It sits above the page's own windows and the split drop preview, and takes no mouse input; the pointer stays with the toolbar, which keeps its capture. Within 16 px of the strip the drag returns to reordering (hysteresis, so the two do not flicker at the edge); `splitdrag` 1 hides the card again and `splitdrag` 0 (`endDrag()`, so also Escape, a blur and a release the page did not see) ends it. `WM_ACTIVATE` losing the window hides the card too.

**Site icons:** `OnFaviconURLChange()` keeps the first `http(s)` icon address (under 2000 characters) in `Tab::icon`; `OnAddressChange()` clears it when the site changes. `SendState()` adds it to the tab as `icon` when the setting `Favicons` (default on) is on, and `chrome.html` loads it with an `img` (hidden again on error). The tab's icon slot (`.n`) holds a stand-in until the image has loaded (`icook` class): a pink N square for NeonNet's own pages (`neonnet.ui` or the new tab page), a globe for other sites. The host never downloads the icon itself.

**Session file:** `%LOCALAPPDATA%\NeonNet\session.txt`, written by NeonNet itself because Chromium's restore needs `persist_session_cookies`, which stays off (see the table below). First line `NEONNET-SESSION 1`, then one line per tab: flags (`P` pinned, `A` active, `-`), title, address, separated by tabs. Only `http://`, `https://` and `file:///` addresses are saved, at most 200 tabs and less than 4 MiB (the active tab and pinned tabs are kept first); a tab on an error page saves the address it failed to load (`DisplayUrl()`). `SendState()` calls `ScheduleSession()`, which starts `TIMER_SESSION` (3 s) unless it is already running, so the timer is not pushed back by a stream of changes; `SaveSession()` skips the write when the text is unchanged, and writes to `session.txt.tmp` and swaps it in with `MoveFileEx`. `BeginClose()` calls `SaveSession()` before anything is closed, because `OnBeforeClose()` removes tabs. After `g.closing` nothing is written, and an incognito process never reads or writes the file.

**Restore:** `OpenStartTabs()` (from `OnContextInitialized()`) reads both files, and `session::PlanStart()` decides which saved tabs come back. Without the registry value `RestoreSession` only the pinned tabs are kept, and the start address or home page is opened as a new tab after them; with it, all tabs are kept and the start address, if there is one, is added as a new tab. A new tab is also opened when no restored tab is in the active workspace. A lone saved new tab page that is not pinned is not restored (the home page is better). Restored tabs are `Tab`s with `discarded = true` and no browser, the same state as a tab put to sleep, added with `Strip::Restore()` (a workspace that no longer exists means the active one). Only the selected one gets a browser, through `Strip::Resume()`, `ShowActiveTab()` and `RestoreTab()`; when a new tab is opened instead, none of them does. Sleeping tabs show their saved title until they load.

## Sound, mute and sleep protection

**Mute:** `CefBrowserHost::SetAudioMuted()`, with `Tab::muted` kept in the tab, so it is applied again when the browser is recreated (`OnAfterCreated`). Checked against the Windows audio session meter: a tone played by a tab drops from 0.2 to 0 on mute and comes back on unmute.

**Detecting sound:** `CefAudioHandler` is never called in this Chrome-style build (a handler on the client got no callback at all, not even `GetAudioParameters`), and there is no audible-state callback, so the renderer detects it. `MEDIA_HOOK_JS` arms a 1-second timer when a media element fires `play` or `playing`. Each tick looks at the `video` and `audio` elements: playing, not ended, not muted, volume above zero, `readyState` of at least 3, and `webkitAudioDecodedByteCount` has grown since the last tick (so a video without an audio track does not count). If any qualifies it sends `r('audio','1')` (the process message `nn.media`), and the browser process sets `Tab::audioUntil` 3.5 seconds ahead. `OnAudioTimer()` (`TIMER_AUDIO`, 1 second) turns that into `Tab::audible`, which is false for a muted tab, and calls `SendState()` when it changes; `chrome.html` draws the speaker (`.snd` / `.muted`). Web Audio sound alone is not detected: it would need a patch of `AudioNode.prototype.connect` on every page, which was left out on purpose.

**Typed text:** the same hook watches `input` and `change` (capture phase) and, 500 ms after the last one, scans up to 300 `textarea`, `input` (not hidden, checkbox, radio, button, submit, search, file ...) and editable elements for a value with a non-space character. It reports changes only (`r('dirty','1'|'0')`) and `OnLoadStart` clears `Tab::dirty` for a new page.

**Protection:** `sleeppolicy::ProtectionOf()` returns `audio` (`audioUntil` still in the future, muted or not), `form` or `kept` (the page's host is on the keep-awake list, see "Websites and site exceptions"). `ApplyRamLimit()` and `perf.unloadbg` skip such tabs (`g.sleepBlocked` counts them for the panel, and the notice of `perf.unloadbg` says how many it kept awake); the per-tab moon button does not check, because the user chose it. The panel's lock sends `perf.keep`, and `✕` in the list sends `perf.unkeep` with the host.

## Clear browsing data

`settings.html` calls `api/cleardata/run?range=<hour|day|week|month|all>&cookies=0|1&cache=0|1` and polls `api/cleardata/status` (`state`: 0 idle, 1 running, 2 done, plus counts). The page sends a range name, never a time: `RunApi()` has `clearing::Parse()` (`src/clearing.h`) turn it into a cut-off, then `ClearRun().Start()` runs the steps on the UI thread. A second run while one is going is answered 409 and touches nothing, and the counts start at 0 for every run. The rules and the order of the steps live in `clearing::Run`, behind an `Eraser` seam: `WinEraser` in `main.cpp` does the CEF, DevTools and store work, and the tests use a fake (`tests/clearing_test.cpp`). CEF has no "delete everything since" call, so the work is split:

- **Cookies:** `WinEraser::ClearCookies()` calls `CefCookieManager::VisitAllCookies()` with `CookieClearer`, which sets `deleteCookie` for cookies whose `creation` (microseconds since 1601) is at or after the cut-off, and remembers their domains. The context is `g.reqCtx` in an incognito window, the global one otherwise.
- **Site data:** the visitor's destructor (it runs when the visit is over, also when there were no cookies) posts `WM_APP_CLEARSITES`, whose handler calls `clearing::Run::CookiesDone()`. That calls `WinEraser::ClearSiteData()`, which sends `Storage.clearDataForOrigin` through `ExecuteDevToolsMethod()` for each origin: both schemes of the cookie domains, `store::OriginsSince()` (history in the period), and the pages open now (cookies carry no port, and an incognito window has no history). Storage types are everything except cookies. This is a best match, not a full sweep: the engine offers no list of sites with stored data. At most 600 origins.
- **History:** `WinEraser::ClearHistory()` runs `store::ClearHistorySince()`, which removes the entries whose visit time is at or after the cut-off (all of them for 0), and `ClearHistoryData()` schedules the save and refreshes the toolbar state. With cookies selected it runs after the site data, inside `clearing::Run::CookiesDone()`, so `OriginsSince()` has read the history before it is removed. `api/cleardata/status` also reports `history`, the number of entries removed.
- **Cache:** `Network.clearBrowserCache` through `ExecuteDevToolsMethod()`, always the whole cache, from `WinEraser::ClearCache()`. `CefRequestContext::ClearHttpCache()` crashes libcef in this build (access violation at the same offset, in the normal profile and in an incognito one), so it is not used. Checked by fetching an asset with `cache: 'force-cache'` before and after: it is served from the cache before, and from the network after.

A DevTools command sent this way, followed by `Browser.close` from an external debugging client, crashed the process once on exit during testing; closing the window normally did not. The DevTools command has no observer registered, so nothing waits for its result.

## Right-click menu

`Client::RunContextMenu()` takes over the menu (CEF calls it for Chrome-style browsers). It copies the `CefMenuModel` into `MenuItem` rows right away (`AppendMenuModel()`; the model must not be kept), posts `WM_APP_CTXMENU`, and `ShowContextMenu()` runs `RunMenu()`, the same painted menu window as the `≡` menu, with the title `CONTEXT` and the menu's top-left corner at the cursor (`anchorLeft`). The position is the cursor position when the callback ran, not `params->GetXCoord()`, whose scale differs. The result goes to `callback->Continue()`, or `Cancel()` for Esc, so Chromium runs its own commands and `OnContextMenuCommand` gets ours. An empty model (the toolbar outside a text box) is cancelled at once.

Chromium's command ids in this build are large numbers, not below `MENU_ID_USER_FIRST`, so NeonNet's items are told apart by their own id range (`MENU_OPEN_LINK_TAB` to `MENU_SEARCH_SELECTION`). Chromium's commands that open a new tab or window do not use NeonNet's tabs: choosing View page source created a separate Chromium window with the omnibox popup. `ReplacedByNeonNet()` therefore hides them by label (open link or image in new tab, new window, incognito, view page source, inspect, search, Cast, QR code, send to your devices, language settings, copy link to highlight, import passwords, which opens Chromium's password manager, and use enhanced spell check, a Google service), and `OnBeforeContextMenu()` adds NeonNet's versions: they call `CreateTab()`, `LaunchIncognito(url)` or `ShowDevTools()`. Submenus (spell check, writing direction) are not shown. Commands that act inside the page (back, reload, save as, print, copy, paste, select all, spell-check suggestions) are left to Chromium and work through `Continue()`.

The rules for those items are in `src/ctxmenu.h` / `ctxmenu.cpp`, a module with no CEF and no window code. `main.cpp` reads the `CefContextMenuParams` into `ctxmenu::Facts` (the type flags, the link and source addresses, the media kind, the selection text, whether the window is incognito, and the search engine's name), asks `ctxmenu::For()` for a `Plan` (the items above Chromium's, in the order they are shown; whether a separator follows when the menu is not empty; View page source and Inspect below), and inserts it. `OnContextMenuCommand()` asks `ctxmenu::Command()` for the action and its address (or the text to search for) and carries it out. The order, the labels, the one-line shortening of the selection, and every check (an `http` link, `view-source` for http and file pages, fewer than 2000 characters to search) are decided and tested there (`tests/ctxmenu_test.cpp`).

## Incognito window

An incognito window is a second NeonNet process started with `--neonnet-incognito` (`LaunchIncognito()`, run by the `Incognito` command, Ctrl+Shift+N). `g` is a single global, so a process-per-window design avoids turning every function into one that takes a window.

Isolation has two layers. First, the process has its own `root_cache_path` (`%LOCALAPPDATA%\NeonNet\Incognito`), so it does not hold the normal profile's single-instance lock, and the engine's own files for it can be deleted. Second, and this is what keeps site data off the disk, `OnContextInitialized` creates a `CefRequestContext` with default settings (an empty `cache_path`, which Chromium treats as incognito: cookies, cache, local storage and the rest stay in memory) and `g.reqCtx` is passed to every `CreateBrowserSync` for tabs. Scheme handler factories and preferences are per request context, so `neonnet.ui`, `chrome.neonnet.ui` and the download bubble preference are registered on it as well. The toolbar itself stays on the global context; it stores nothing.

A `Local\NeonNetIncognitoSession` mutex makes the first incognito process the owner. A second one finds the mutex, fails `CefInitialize` on the same `root_cache_path`, and CEF delivers its arguments to the first through `OnAlreadyRunningAppRelaunch`: one incognito session with several tabs, like Chrome's single incognito window. The owner deletes a stale session folder at start (a crash or `Browser.close` leaves one). On a normal close it starts `StartIncognitoCleanup()`, because `CefShutdown()` can end the process without returning: a detached copy of NeonNet (`--neonnet-purge-incognito=<pid>`, handled at the top of `RunMain` before CEF starts) waits for the process to exit and deletes the folder.

In the process, `g.incognito` changes these things: `store::LoadBookmarksReadOnly()` reads `bookmarks.txt` but clears the file names, so `SaveIfDirty()` writes nothing; `Visit()`, `AddBookmark()`, `EditBookmark()` and `DeleteBookmark()` do nothing, so no history and no bookmark changes (downloads stay in memory only); window placement is neither restored nor saved; per-site exceptions (shield, keep awake, Force Dark) apply to that window only and are not written to the registry; updates and the start-up update report are skipped; the temporary player copies use `Temp\media-incognito`, so the normal window's sweep never touches them; and the process sets its own AppUserModelID so Windows gives it a separate taskbar button. The frame, menu marks and status bar line use `Accent()` (green), the toolbar and new tab page switch the `--pink` variable to green through `state.incognito` and `api/settings`, and the new tab page shows a short notice, including that websites and the network can still see the visits.

## Unplayable media and DRM

Releases bundle a CEF built from source with `proprietary_codecs=true ffmpeg_branding=Chrome` (`tools/build_cef_proprietary.ps1`, see [MAINTENANCE](MAINTENANCE.md#cef-with-h264-and-aac)), which brings patent licensing duties. Checked in this build with `canPlayType` and `MediaSource.isTypeSupported`: H.264, AAC, VP9, AV1, Opus and MP3 are accepted (HEVC too, on the PC used for the check), and `requestMediaKeySystemAccess` rejects Widevine. The official CEF download, which CI and a plain `build.ps1` use, has no H.264 or AAC. Nothing in NeonNet is switched on that difference: what the engine cannot play is noticed when it fails, and handed to the user's own player. The one exception is the type list in `downloads::Unplayable()` (below), which is written for the release engine: on the official one, a download of a type it leaves out for that reason is saved without a question.

The renderer side lives in `src/renderer.cpp` (`renderer::Handler()`, returned by `NeonApp::GetRenderProcessHandler()`, so renderer processes get it). That file never sees `App` or `g`, which a renderer process never fills in, so a stray use of them is a compile error. `OnContextCreated` puts a native function `__nn` on the global object of every http(s) page (not the NeonNet pages) and evaluates `MEDIA_HOOK_JS`, which takes the function and deletes the global before any page script runs, so a page cannot call it. The script wraps `navigator.requestMediaKeySystemAccess` (a rejected Widevine, PlayReady or FairPlay request reports `drm`) and listens, in the capture phase, for `error` events: a `<video>` or `<audio>` with error code 4, or the last `<source>` of an element whose `networkState` is 3 (`media`; the element itself has no error object in that case). When the whole page is that one element (a direct link to a file, shown by Chromium as a media document) it reports `mediadoc` with the content type. Each kind is sent once per page load as the process message `nn.media`. `Client::OnProcessMessageReceived` sets `g.alert`, which the status bar paints in pink above everything else for 12 seconds (`TIMER_ALERT`); `DRM` wins over `media`, because it explains the failure. Alerts are shown for the active tab only.

For `mediadoc`, and for a download of a type for which `downloads::Unplayable()` is true and that is not an attachment (`OnBeforeDownload`), a `MediaAsk` is posted as `WM_APP_MEDIA` and `AskMedia()` shows a Yes/No/Cancel box from the window procedure, not from inside the CEF callback. Chromium does not turn a direct `video/mp4` link into a download, with or without the codecs; it opens the media document, which is why the renderer reports a failure there. `Unplayable()` therefore leaves out `video/mp4`, `video/x-m4v`, `audio/mp4`, `audio/x-m4a` and `audio/aac` (it still lists `audio/m4a`, `audio/x-aac` and `audio/aacp`): a download of one of those five (a page's download button) is an ordinary download. For a media document the answer is stored by `Jobs::PrepareMediaDoc()` and `StartDownload()` is called; `OnBeforeDownload` recognises the address NeonNet asked for, also when the server forwards it to another, and skips the question. The context menu item (`MENU_OPEN_PLAYER`, shown for video and audio with an http(s) source) uses `Jobs::ExpectPlayerCopy()`. So does a real click on a failed `<video>`/`<audio>` (a capture-phase `click` listener in the hook reports `openplayer` with the source address; `Jobs::RequestPlayerCopy()` accepts only http(s), ignores it while a copy is being prepared or within 5 seconds of the last one, and then starts the download).

A copy for the player goes to `%LOCALAPPDATA%\NeonNet\Temp\media` (`TempMediaPath()`; `downloads::PlayerName()` only allows the extension of a media file, from the name or else the MIME type, so a server cannot make this start a program). `dljobs::Jobs` tracks which download id is a temporary copy so `OnDownloadUpdated` keeps it out of the downloads list; on completion `OpenTempMedia()` calls `ShellExecuteW` and `Jobs` records when it was opened. There is no reliable way to know when a player is finished (many hand the file to an already running instance, so the process started here exits at once), so `Jobs::SweepTemp()` deletes instead: every 20 seconds while the folder has files (`TIMER_TEMP`), at start-up and in `BeginClose()`. A file is deleted only when `TryDeleteTempFile()` succeeds, which Windows refuses while a player keeps it open, and not within two minutes of being opened (a player that has not opened it yet, or that reads it without a lock). Nothing is swept while a copy is still downloading. If `ShellExecuteW` finds no program, the file is moved to Downloads.

## Settings

`src/settings.h` / `settings.cpp` own every **setting** (see [GLOSSARY](../GLOSSARY.md)). One table row per setting says its name on the settings page, its name in storage, its type, default, allowed values and whether an incognito window may save it. Values live in the registry (`HKCU\Software\NeonNet`) behind a small `Storage` interface, so the tests use memory instead (`build.ps1 -Test`). The module has no CEF and no window code.

- **Reading** (`Flag()`, `Number()`, `Text()`) is safe on any thread. Flags and numbers are atomics, because request handlers on the IO thread read them for every request.
- **Changing** goes through `Set()` on the UI thread only, from the settings page, the menu, shortcuts, the toolbar, the performance panel and the developer tools alike. A value that is not allowed is rejected. A stored value that is not allowed counts as not stored.
- **Effects:** `Set()` calls `OnSettingChanged()` in `main.cpp` when a value differs from before. That is the one place that repaints, restarts timers, shows the status notice and so on. The page effects of a changed setting are decided in `pageeffects` (see [Page effects](#page-effects)).
- **Reactions:** what a changed setting does is decided by `src/reactions.h` / `reactions.cpp`, a module with no CEF and no window code (`tests/reactions_test.cpp`). `OnSettingChanged()` in `main.cpp` reads the new value and the few facts the reactions depend on, asks `reactions::For()`, and carries the plan out in one fixed order (download folder, blocklist, theme, cookie and DNS preferences, accessibility, background limit, tabs, network limit, speed, dock, bookmarks bar, side region reset, layout, state, status, performance timer, notice, alert, performance panel). `tests/reactions_test.cpp` checks every setting, and that a setting whose page effects reach a tab always runs the tab pass, so a reaction cannot go missing in one case. The settings that move the chrome row, the side strip and the page (`TabLayout`, `SideTabsCollapsed`, `SideTabsHover`, `SideTabsWidth`, `AddressBarWidth`) are rows there too: layout and state, and `resetSideRegion` when the hover strip is turned off.
- **JSON:** `AppendJson()` writes every setting into `api/settings`, so the page cannot miss one. The whole answer is built by `src/settingspage.h` / `settingspage.cpp` (`settingspage::Build()`): `SettingsJson()` in `main.cpp` only gathers a `View` (engine, update snapshot, counters, exception lists, the `AppendJson()` text) and the module writes the keys in their order and quotes them. `tests/settingspage_test.cpp` pins the exact text and its escaping.

**Adding a setting:** an `Id` and a table row in the settings module, a sample value in `tests/settings_test.cpp`, a case in `reactions::For()` if it has an effect, and the control in `ui/settings.html`. The control is a toggle button or a select with `data-setting="<name>"` (plus `data-fill="manual"` when its options are built at run time). The page's fill function sets it from `api/settings`, and its one binder saves each change, so no load line or handler is written for it. Its Indonesian words go in the page's dictionary (see "Translating a list page"). `SettingsPageUsesRealNames()` in `tests/settings_test.cpp` fails when a `data-setting` names no setting, when a select offers a value the setting does not allow, or when a setting has neither such a control nor an entry in its `ELSEWHERE` list of settings changed elsewhere (for example `sideTabsWidth`, dragged in the toolbar).

Not settings, and kept elsewhere: **actions** the page asks for (`checkUpdate`, `defaultBrowser`, `proceed`, removing per-site exceptions), which `src/actions.h` / `actions.cpp` owns, one table row for each with the rule for its value and one `case` in `ApplySetting()` per `actions::Kind` (`tests/actions_test.cpp` checks that no action name is also a setting), the search engine and other lists (`SearchEngine`, proxy profiles, site permissions), keyboard shortcuts (see below), and internal notes such as the window placement and the update check time.

`api/settings/set` runs on the UI thread like every change: `RunApi()` checks the value (`actions::ValidRequest()`: `settings::Allowed()` for a setting, the action's own rule for an action) and `ApplySetting()` calls `Set()` or runs the action before the page is answered, so the page can read the new value straight back. A changed search engine goes to the toolbar in the state message (`search`, the URL prefix that `chrome.html` appends the encoded query to). `newtab.html` reads `searchUrl` from `api/settings`. `HomeUrl()` is used by the `Home` command and for the first tab. With `AskDownload` off (the default), `OnBeforeDownload` calls `Continue(path, false)` with a path from `DownloadTarget()` in the Downloads folder (name sanitised, `" (n)"` added until the file is new).

## Commands and shortcuts

`src/commands.h` / `commands.cpp` own the list of **commands** and their **shortcuts** (see [GLOSSARY](../GLOSSARY.md)). One table row per command says its name (what the toolbar sends), its label and group on the settings page, its default shortcut, whether holding the keys repeats it and whether it also runs while the developer tools have the focus. The module has no CEF and no window code.

- **Pressed keys:** `OnKey()` says what a key means: run a command, go to a tab or workspace, leave fullscreen, move the focus, swallow a held key, or leave it to the page. The user's shortcuts come before the fixed keys (F5, Ctrl+F4, Ctrl+G, Ctrl+Shift+K, Ctrl+1-9, Alt+1-9, Esc, F6). `HandleShortcutKey()` and `DevToolsClient::OnPreKeyEvent()` in `main.cpp` carry that out; `ExecCmd()` does what each command does, whether a key, the menu or the toolbar asked.
- **Changed shortcuts:** `Rebind()` and `Reset()` refuse keys another command holds, and `Rebind()` also refuses the keys web pages need to copy, cut, paste, select all, undo and redo. They are saved in `%LOCALAPPDATA%\NeonNet\keybindings.dat` through a small `Storage` interface, so the tests use memory instead. An incognito window saves nothing.
- **Showing them:** the toolbar gets `KeysJson()` with every state and palette message and builds its tooltips from it; the menu and **About NeonNet** ask `Shortcut()`.

**Adding a command:** an `Id` and a table row in the commands module, its case in `ExecCmd()`, and where it should show: `ShowMenu()` or `buildPalCommands()` in `ui/chrome.html`. A command with a default shortcut or held-key rule also goes in `tests/commands_test.cpp`.

## Short addresses

NeonNet's pages are really `https://neonnet.ui/<name>.html`. `chrome.html` shows them as `neonnet://<name>` (`shownUrl()`) and turns a typed `neonnet://<name>` back into the real address (`toUrl()`); `NormalizeArgUrl()` does the same for a command-line argument. This is only a display and input alias: the page's origin, the history and the `api/` checks still use the real `https://neonnet.ui/` address. A real `neonnet://` scheme would have to be registered in every Chromium process and would give each page its own host, and so its own zoom.

## Address bar suggestions

The toolbar fetches `/suggest?q=` from its own host (`chrome.neonnet.ui`); the factory answers only the toolbar browser (403 for any other frame), and the text never leaves the process. `store::SuggestJson()` walks the bookmarks and the history under its lock through `suggest::Source`, so the entries are only borrowed (a history of 20,000 visits is not copied on every keystroke), and asks `suggest::Rank()` (`src/suggest.h` / `suggest.cpp`, the clock passed in) for up to 8 entries: bookmarks and history entries that contain every word of the query (case-insensitive, in the address or title), merged by address, scored by: address starts with the typed text (+60), else host starts with the first word (+45) or contains it (+25); a title word starts with a typed word (+8); bookmark (+25); visits (1.2 each, up to 25); recency (up to +20, decaying over about 10 days). `chrome.html` debounces input by 40 ms, drops answers that arrive out of order, and builds the list with `textContent`.

The list needs room over the page, so the toolbar browser grows: `chrome.html` measures the list and sends `dropdown <height in CSS px>` (0 when closed). `ChromeHostRect()` makes the toolbar window that tall and `Place()` raises it above the page windows. `ContentRect()` does not change, so the page below is not re-laid out. The window width does not change; a width change closes the list (a height change is expected, because the host causes it). Arrow keys, Enter and Esc are handled in the page itself.

## Find in page

Ctrl+F sets `g.findOpen`, which makes `ChromeRect()` `FIND_DIP` (34 DIP) taller, so the chrome browser shows the find row of `chrome.html` and the tabs move down. Each search calls `CefBrowserHost::Find(text, forward, matchCase, findNext=true)`. With `findNext=false` Chromium only highlights the matches without selecting one, and the first "next" would then select match 1 again. `OnFindResult` sends the count to the UI. Switching tabs, opening a tab or a popup closes the bar and calls `StopFinding(true)` on the old tab (`HideFind()`).

## Reopening closed tabs

`CloseTab()` pushes the tab's URL and strip position onto `g.closed` (at most 25; not while the window is closing, and never for the new tab page). Ctrl+Shift+T pops the newest one and creates the tab at the same position. Only the URL comes back, not the tab's back/forward history: CEF cannot move a navigation history between browsers.

The HTML files are embedded as `RCDATA` in `NeonNet.dll`, so there are no loose UI files that could be changed from outside.

## New windows and own pages

`src/popups.h` / `popups.cpp` decide what becomes of a window a page asks for (`OnBeforePopup`), and whether a web page may take its window to one of NeonNet's own pages (`OnBeforeBrowse`, `OnOpenURLFromTab`). The module has no CEF and no window code: `main.cpp` says what it knows (`IsUiBrowser()`, `g.closing`, `IsOwnPageAddress()`, `IsWaPanel()`, the disposition, `g.incognito`, and the opener's origin with its `popups` site permission) and carries the answer out (`CreateTab()`, `LaunchIncognito()`, `ShowNotice()`, the tab strip, `ChildInfo()`). The checks run in one order: the chrome UI and a closing window refuse; a web page may not open one of NeonNet's own pages; the WhatsApp panel opens a non-empty http(s) address as a foreground tab and refuses the popup either way; an off-the-record window opens the address as a tab in this window when it is already incognito, otherwise in a new incognito window; an origin whose `popups` permission is blocked gets the notice "POP-UP BLOCKED: <HOST>"; otherwise the popup is kept, so `window.opener` works for logins, and hosted as a new tab (`Tab::webOpened` is set when the web, not one of NeonNet's own pages, opened it). A load of one of NeonNet's own pages is refused for a web page, except a direct load or going back or forward, and except from a blank tab until the web has opened it. A server redirect to one of them is always refused, even on a typed load: the web chose that address, and NeonNet's own pages never redirect. The right-click menu (`src/ctxmenu.h`) follows the same rule: on a web page, a link or image to one of NeonNet's pages gets no open item, and its commands open nothing. `tests/popups_test.cpp` checks every branch in that order, including which check wins.

`src/asks.h` / `asks.cpp` hold the rules for what Chromium asks the user (`main.cpp` receives the callbacks, shows the dialogs and answers them). They say which request gets which dialog (`asks::Kind`), which button Enter and Esc pick (Enter blocks a permission prompt), what each answer means, and which answer is kept for the site: ALLOW or BLOCK, never a dismissal, and a saved BLOCK denies the request even when another permission of it is unanswered. When a request is not shown (the window is closing, or it could not be queued), a page's question is refused, "leave this site?" lets the page go, and a permission prompt is dismissed rather than denied. Requests are shown one at a time in the order they came (`asks::Serial`). `tests/asks_test.cpp` checks these rules.

## Tab lifecycle

| Event | What happens |
|---|---|
| New tab | `CreateTab()` opens a `Tab` in the strip, then calls `CefBrowserHost::CreateBrowserSync` with `SetAsChild(main window, ContentRect)`. `OnAfterCreated` matches the browser to the tab through `g.creatingTab`. |
| Popup (`window.open`, `target=_blank`) | `OnBeforePopup` opens a `Tab` in the strip and allows the popup as a child window in the content area. `window.opener` keeps working, so OAuth sign-ins work. The popup browser is matched through the `g.pendingPopups` queue. A popup that is aborted is taken out again (`Strip::Withdraw()`). |
| Title, URL, loading, back/forward | `OnTitleChange`, `OnAddressChange`, `OnLoadingStateChange` → `SendState()` |
| Load failure | `OnLoadError` (except `ERR_ABORTED`) loads the "SIGNAL LOST" page, `https://neonnet.ui/error.html?code=<n>&url=<failed address>`, a NeonNet page like `warning.html` (so it takes the tokens, the theme and the scanline rule from the scheme handler; its RETRY opens only an http, https, ftp or file address). The failed URL is kept in `errorUrl`, so the address bar keeps showing it and reload retries it. |
| Renderer crash | `OnRenderProcessTerminated` loads `https://neonnet.ui/error.html?code=<n>&crash=1&url=<url>`, which shows the error code, **RELOAD**, and **REPORT PROBLEM** (a GitHub new-issue link with version info and the code, never the crashed page's URL) |
| Closing a tab | `CloseTab()` calls `CloseBrowser(false)` first so `onbeforeunload` can keep the tab if the user chooses Stay; `OnBeforeClose()` then clears `t->browser` and calls `CloseTab()` to remove the tab from the strip |
| The page calls `window.close()` | `OnBeforeClose` removes the tab |
| The last tab of the workspace on screen is closed | A new tab is created right away, so the window is never empty |

## Other features

- **Scanlines:** `pageeffects::ScanScript()` is the script that inserts one `position:fixed` `div` with `pointer-events:none` and a line gradient; `ApplyScan()` runs it. It runs on `OnLoadStart` and when loading finishes (see [Page effects](#page-effects)). The script is idempotent: it never stacks overlays, and removes the overlay when scanlines are off.
- **`≡` menu:** a native menu cannot be recolored, so `RunMenu()` shows a `WS_POPUP` window (class `NeonNetMenu`) painted with GDI: clipped-corner region, pink outline, cyan highlight and scanlines drawn with `GdiAlphaBlend`. It runs its own message loop until an item is chosen, Esc is pressed or the popup loses activation, and returns the command like `TrackPopupMenu` does. A `menu` request that arrives within 250 ms of the menu closing is ignored, so a second click on `≡` closes the menu instead of reopening it. These owner-drawn windows — the menus, the dialog (`NeonNetDialog`) and the toast (`NeonNetToast`) — live in `src/winui.h` and `src/winui.cpp`. `main.cpp` passes their window, DPI scale, font face and theme colours through `winui::Env`; they keep no app state of their own beyond the window on screen. Their colours come from `design/tokens.json` (`tools/gen_tokens.ps1` writes `src/tokens.h` next to `ui/tokens.css`), through `Pal()` in `main.cpp`. A menu taller than the work area is capped to it: the "> MENU" header stays, the rows scroll under it (wheel, Page Up/Down, arrows, type-ahead scroll the highlighted row into view) and a ▲/▼ at the edge shows there is more. Typing a letter jumps to the next row that starts with it. The menu is also readable by screen readers: a GDI-painted window has no controls, so `MenuProc` answers `WM_GETOBJECT` with an `IAccessible` from `src/menuacc.cpp` (the menu is a `MENUPOPUP`, each row a `MENUITEM` or `SEPARATOR` with its shortcut, checked and unavailable state). It reads the rows through `MenuAccSource`, which `MenuState` implements; a link object, detached before the window is destroyed, keeps objects that a reader still holds from touching freed memory. The highlight moving sends `EVENT_OBJECT_FOCUS`, and opening and closing send the `EVENT_SYSTEM_MENU*` events a native menu sends.
- **Shortcuts:** `OnPreKeyEvent` catches keys before the page does, for every browser (chrome and tabs); see [Commands and shortcuts](#commands-and-shortcuts).
- **Fullscreen:** combines two sources: `fsUser` from F11, and `fsElement` from the page (for example a video) through `OnFullscreenModeChange`. In fullscreen the window covers the whole monitor and the chrome and status bar are hidden.
- **Downloads:** see [Downloads](#downloads); progress is also shown in the status bar.
- **Extensions (Userscripts):** `src/userscripts.cpp` stores `.user.js` scripts and `index.txt` in `%LOCALAPPDATA%\NeonNet\userscripts\` (read-only in incognito windows). A new script never takes the file of one the index no longer names. `OnLoadStart` injects `@run-at document-start` scripts and `OnLoadEnd` injects `document-end` / `document-idle` scripts into matching `http://` / `https://` main frames with `GM_addStyle`, `localStorage`-scoped `GM_getValue`/`GM_setValue`/`GM_deleteValue`/`GM_listValues`, `GM_openInTab`, `GM_info`, and `GM.*` wrappers, while keeping `neonnet.ui` pages excluded.

  The rules are in `src/usrules.h` / `usrules.cpp`, with no file, lock, resource, CEF or window: `SplitHttpUrl()` and `MatchPattern()` are the address parsing and Chrome's match-pattern syntax (`<all_urls>`, `*://host/*`, `https://*.example.com/*`), `MatchesUrl()` is the decision which script runs in which page (http and https only, never NeonNet's own pages, an `@exclude` before a `@match` or an `@include`), `ParseMeta()` reads the `// ==UserScript==` block, `SanitizeLabelUtf8()` the source label DevTools shows, `WrapScript()` the `(function(){ ... })()` with the GM helpers and `GM_info`, `ScriptToJson()` the entries `ListJson()` returns, and `ParseSavePayload()` the reader of the JSON the extensions page writes back. `userscripts.cpp` keeps the scripts on disk behind its lock and calls in here for every rule; `tests/usrules_test.cpp` pins what each one decides, including the edge cases.
- **Single instance:** CEF locks the profile folder. A second instance fails in `CefInitialize`, and Chromium forwards its command line to the first instance through `OnAlreadyRunningAppRelaunch`, which opens the URL in a new tab.
- **New tab page idle pause:** `ui/newtab.html` listens to `visibilitychange` (and checks `document.hidden`) to toggle `html.idle` (`animation-play-state: paused` on `#grid`) and stop the clock interval while the tab is hidden.

## Crash log

`src/crash.cpp` (`crash::Install` called in `RunMain` before and after `CefInitialize`) registers a Win32 unhandled-exception filter (`SetUnhandledExceptionFilter`) and `SIGABRT` handler in the browser process. On crash it writes a plain-text report (timestamp, NeonNet/Chromium/Windows versions, exception code, module+offset, and stack frames resolved via dynamically loaded `dbghelp.dll` with `RtlCaptureStackBackTrace` fallback) to `%LOCALAPPDATA%\NeonNet\crash.log` (rotated to `crash.prev.log` above 256 KB), and writes a small `crash.pending` marker (code, module+offset, timestamp) using plain Win32 file calls. `OnRenderProcessTerminated` also records unexpected renderer exits through `crash::LogSubprocess`.

On the next normal start of the owning (non-incognito) process, `CheckPendingCrash()` (posted via `WM_APP_CRASHREPORT` once the window is up) reads and deletes `crash.pending`, parses it through `src/crashreport.h` / `src/crashreport.cpp` (`ParsePending`, `PercentEncode`, `IssueUrl` — pure C++, no CEF or Windows calls, tested by `tests/crashreport_test.cpp`), and shows a themed `winui::RunDialog` with the error code, location, and **REPORT PROBLEM** (opening `https://github.com/<UPDATE_REPO>/issues/new` with pre-filled `title` and `body`, without `crash.log`, local paths, or visited URLs), **OPEN CRASH LOG** (`ShellExecuteW` on `crash.log`), and **CLOSE**.

## Diagnostic log

The engine's own log is off (`log_severity = LOGSEVERITY_DISABLE`) unless the `DiagLog` setting (**Settings > Updates & About > Diagnostics**) or the `--neonnet-log` switch (`launchargs::Launch::log`) is on. Then `RunMain` sets `LOGSEVERITY_WARNING` and `log_file` to `%LOCALAPPDATA%\NeonNet\debug.log`, after `RotateLog()` has moved a log above 1 MB to `debug.prev.log`. CEF hands the file to its sub-processes, so renderer, GPU and utility warnings land in the same file. The level cannot change after `CefInitialize`, so the setting applies at the next start (its notice says so). An incognito window never turns it on, because the log holds addresses. `crash.log` is separate and always on.


## Chromium settings and why

| Setting | Value | Reason |
|---|---|---|
| `root_cache_path` / `cache_path` | `%LOCALAPPDATA%\NeonNet\Profile` | Persistent per-user profile |
| `persist_session_cookies` | `false` | When `true`, CEF switches Chromium to "restore last session", and old tabs come back as plain Chromium windows outside NeonNet |
| `session.restore_on_startup` preference | `5` (new tab) | Extra safeguard for the same problem |
| `hide-crash-restore-bubble` switch | on | No "Restore pages?" bubble |
| `disable-extensions` switch | **off** | Extensions run: those added from the Chrome Web Store and `--load-extension`. What would otherwise load by itself is kept out: the extensions other software registers system-wide (Internet Download Manager and the like) by the `extensions.block_external_extensions` preference below, and the browser window Chromium opens after an install by `straywin` ("Stray Chromium windows"). |
| `disable-component-extensions-with-background-pages` switch | on | Chromium 158 brings "Gemini in Chrome" as a component extension with a background page, which Google pages may talk to. With this switch it never loads (tested with `--load-extension` extensions and the PDF viewer, both of which keep working). It is the only one that stops it: `--disable-features=Glic` and an `extensions.settings` "blocked" preference do not. The PDF viewer has no background page and stays. Adding a second `--disable-features` switch crashes CEF 158 at start: merge a feature into the value CEF already sets. |
| `extensions.block_external_extensions` preference | `true`, written into `Profile\Default\Preferences` before `CefInitialize` (`profileprefs::BlockExternalExtensionsIn()`) | Keeps the extensions other software registers system-wide (`HKCU`/`HKLM` `Software\Google\Chrome\Extensions`, for example Internet Download Manager) out of the profile once `disable-extensions` is lifted. Chromium reads it while it creates the profile, so `SetPreference()` in `OnContextInitialized()` is too late: a fresh profile had installed them by then. Not written for incognito. |
| `background_color` | `#12062c` | No white flash while pages load |
| Browser style | Chrome style (what CEF 158 gives a `SetAsChild` browser) | `SetAsChild` puts only the page in NeonNet's window, so all toolbar UI is NeonNet's. The style is still Chrome's, which is why Chromium's own bubbles are switched off in `BrowserSettings()` and why extensions would run through Chromium's own system: CEF 158 has no extension API of its own. |
| `disable-chrome-login-prompt` switch | on | Without it CEF leaves a server's login request to Chromium's prompt, which these browsers do not have, and `GetAuthCredentials()` is never called: a saved proxy login would never be sent |

### Stray Chromium windows

NeonNet shows pages only as child windows of its own window. With extensions on, Chromium still opens a top-level browser window of its own after an install (`New Tab - Chromium`, with the extension button and the "... has been added to Chromium" bubble), because the profile has no window of that kind. It is no `CefBrowser`, so `OnAfterCreated` never sees it. `main.cpp` listens with `SetWinEventHook` (`EVENT_OBJECT_SHOW` and `EVENT_OBJECT_NAMECHANGE`, this process only) and posts `WM_CLOSE` to a window that `straywin::IsStray()` accepts: class `Chrome_WidgetWin_1`, top level, no owner, visible, a title bar, and a title ending in ` - Chromium`. Its bubble is owned by it and goes with it. DevTools windows, NeonNet's own window and dialogs do not match. The rule has no window code; `tests/straywin_test.cpp` checks it. The bubble goes with the window, so the same hook shows NeonNet's own alert, "EXTENSION ADDED", once per window.

## Auto update

Code: `src/updstate.h` and `src/updstate.cpp` (the state machine: states, transitions, notices, status bar and menu text, and the 24-hour gate; no Win32, CEF or threads, tested by `tests/updstate_test.cpp`), `src/updfetch.h` and `src/updfetch.cpp` (one check end to end: what to ask for, which message a failure shows, when a downloaded installer is reused; no Win32, CEF or registry calls, tested by `tests/updfetch_test.cpp`), `src/updater.cpp` (network, parsing, hashing; no CEF code, its parsers tested by `tests/updater_test.cpp`), `src/updwin.h` and `src/updwin.cpp` (the WinHTTP/file `Host` and the updater thread), and the "Auto update" section of `src/main.cpp` (timers, messages and `ApplyUpdate()`). The repository it checks is `UPDATE_REPO` in `src/resource.h`.

```
start ──10 s──► MaybeAutoCheck ──(AutoCheckDue: installed copy, enabled, last check > 24 h ago)──► updater thread
                     ▲ hourly                                                     │
                                         GET api.github.com/repos/<repo>/releases/latest
                                                         │ newer tag?
                                         GET NeonNet-Setup.exe.sha256
                                         GET NeonNet-Setup.exe → Updates\NeonNet-Setup-<ver>.exe.part
                                                         │ SHA-256 matches, NEONPAK1 footer present
                                         rename to .exe, post a Ready event to the UI thread
close ──► CefShutdown ──► UpdateShutdown: run "<installer> --silent --wait-pid=<pid> [--relaunch]"
```

The state is `updstate::Machine` (`g.upd`), used only on the window thread. Each event is a method that returns an `updstate::Effects`: whether the state changed (so `ApplyUpdate()` copies `Snap()` for the settings page under `g_updMu`), what the status bar notice does, and whether to start the worker thread. The methods are `[[nodiscard]]`, so no transition is dropped by accident. The worker reports through `WM_APP_UPDATE`, and `OnUpdateMsg()` makes one call per report.

One check is `updfetch::Run()` (`src/updfetch.h`): given a `Host`, the repository, the version that runs now and the Updates folder, it asks for the latest release, remembers the check, parses the answer, compares versions and, in download mode, fetches the checksum and the installer and verifies them, and returns an `updfetch::Outcome`: Failed with the message the user sees, UpToDate, Available, or Ready with the installer's path. It also decides when an installer left by an earlier check can be reused, and it reports download progress only when the whole percent changes. `updwin::Host` in `src/updwin.cpp` is its `Host`: the WinHTTP requests through `upd::HttpGet()` (with the cancel flag), the file calls (create, SHA-256, footer, move, delete), the `LastUpdateCheck` write, and one `WM_APP_UPDATE` per progress report. `updfetch` itself calls no Win32, CEF or registry function, so `tests/updfetch_test.cpp` runs the whole sequence against a fake Host with files in memory.

| Event | From | Result | Status bar notice |
|---|---|---|---|
| `StartCheck` (timer, menu, settings page) | Idle, Available | Checking; the worker thread starts | a manual check: "CHECKING FOR UPDATES..." until the check ends |
| `StartCheck` while closing or in incognito | any | nothing | none |
| `StartCheck` while checking or downloading | Checking, Downloading | nothing | none |
| `StartCheck` while an update waits | Ready | nothing | a manual check: "UPDATE vX IS READY - USE THE MENU TO RESTART" |
| `OnProgress` | Checking, Downloading | Downloading, with the percent | unchanged |
| `OnReady` | Checking, Downloading | Ready | cleared |
| `OnAvailable` | Checking | Available (report only) | cleared |
| `OnUpToDate` | Checking | Idle, last result `uptodate` | a manual check: "NEONNET vX IS UP TO DATE" |
| `OnFailed`, or `StartFailed` when the thread cannot start | Checking, Downloading | Idle, last result `failed` with the error | a manual check: "UPDATE CHECK FAILED: ..." |

- The last result (`updResult` and `updError` on the settings page) is cleared when a check starts.
- While Downloading, Ready or Available, the status bar shows that line (after any notice). The menu offers "Restart to update to vX" when Ready and "Download vX" when Available. Incognito gets no update items.
- While a check runs, the menu does not offer an update that was Available. A check that fails leaves the offer off until a later check finds the update again.
- `updstate::AutoCheckDue()` is the hourly gate: only the installed copy, only with automatic updates on, and only when the last successful check (`LastUpdateCheck`) is 24 hours old or more.

Rules the updater follows:
- **HTTPS only.** Redirects to the GitHub CDN are followed; a downgrade to HTTP is refused (`WINHTTP_OPTION_REDIRECT_POLICY_DISALLOW_HTTPS_TO_HTTP`).
- **Exact assets only.** The installer and checksum URLs must be exactly `https://github.com/<UPDATE_REPO>/releases/download/<tag>/NeonNet-Setup.exe` and `.sha256`. Assets from any other location are ignored.
- **Only newer versions.** The release tag (`v1.2.3`) is compared with `APP_VERSION`; equal or older versions are never installed.
- **Verified before use.** The file must match the SHA-256 from the release and end with the installer's `NEONPAK1` footer. Otherwise it is deleted.
- **Installed copy only.** Downloads and installs happen only when `NeonNet.exe` runs from the folder that the installer registered for this user (`InstallLocation` of the Uninstall entry in `HKCU`, or the default `%LOCALAPPDATA%\Programs\NeonNet`): `IsInstalledCopy()`. Other copies (for example `build/app`) and an install for all users (`IsMachineInstall()`, registered in `HKLM`) only report a newer version.
- **Off the UI thread.** The worker runs on its own thread and reports through `PostMessageW(WM_APP_UPDATE)`. It never touches the browser state. At exit it is cancelled and given up to 5 seconds to stop.

The checksum protects against corrupted or swapped downloads, but it lives in the same GitHub release as the installer. Anyone who can publish releases in the repository can publish an update. Signing the installer (see [Installer](INSTALLER.md#code-signing)) and checking the signature before running it would close that gap.

Registry values under `HKCU\Software\NeonNet`:

| Value | Meaning |
|---|---|
| `AutoUpdate` | 0 = automatic updates off (missing = on) |
| `LastUpdateCheck` | Time of the last successful check (milliseconds since 1601) |
| `LastRunVersion` | Version of the last run, used for the "UPDATED TO" notice |
| `UpdateResult` | Error text written by a failed silent install, shown once on the next start |

Leftover installers in `%LOCALAPPDATA%\NeonNet\Updates` are deleted at the next start.

## Shutdown

`WM_CLOSE` calls `BeginClose()`, which:
1. saves the window position;
2. hides the window immediately;
3. closes DevTools, then calls `CloseBrowser(true)` on every browser.

Each `OnBeforeClose` removes its browser from `g_all`. Once all are closed, `MaybeFinishClose()` calls `DestroyWindow`, followed by `CefQuitMessageLoop()` and `CefShutdown()`. All Chromium processes usually exit within about 4–5 seconds. If an update is ready, `UpdateShutdown()` then starts the installer, which waits for this process to end.

## Uninstall

`NeonNet.exe --uninstall` (called from Settings > Apps):
1. for an install for all users, when not elevated: starts itself again with the `runas` verb (UAC) and ends;
2. asks for confirmation;
3. removes the shortcuts (shared ones for an install for all users) and the registry keys: the Uninstall entry, the browser registration (`browserreg::Unregister`, also the one under `HKCU` that the settings button may have added) and `HKCU\Software\NeonNet`;
4. shows "NeonNet has been removed" and, only after it was dismissed, starts a hidden `cmd /c timeout 3 & rmdir` that deletes the app folder after the process exits (earlier the cleanup started first and lost the race when the message was read slowly). The folder is the registered `InstallLocation`, and is only deleted when the exe really is in it;
5. also deletes the profile, if the user chose to.

The steps and the folder purge are in `src/uninstall.h` / `uninstall.cpp`; `main.cpp` only says where this copy runs from and where it was installed (`uninstall::Env`).

## Default browser registration

`src/browserreg.h` (header only, used by the app and the installer) writes the keys that make NeonNet appear in Settings > Default apps: the ProgIds `NeonNetURL` (with `URL Protocol`) and `NeonNetHTML` with `shell\open\command` = `"<exe>" --single-argument %1` (`browserreg::OpenCommand()`), `Software\Clients\StartMenuInternet\NeonNet` with `Capabilities`, and the value under `Software\RegisteredApplications`. They go under `HKCU` (an install for this user, and the settings button) or `HKLM` (an install for all users). A link or file then starts `NeonNet.exe --single-argument <url or path>`. `%1` is the link exactly as the program that opened it wrote it, so it may hold a quote and spaces; in quotes, as 1.11.2 and earlier registered it, such a link could close the quote and add switches (`--uninstall`, `--neonnet-incognito`, or Chromium's own, some of which start other programs). After `--single-argument` Chromium reads the rest of the line as one argument and no switch, and `src/launchargs.h` reads NeonNet's own switches and the address the same way (`tests/launchargs_test.cpp`). At start-up the normal window replaces a command an earlier version wrote for the same exe (`browserreg::UpgradeOpenCommand()`, under `HKCU`, and under `HKLM` when it may). `LaunchIncognito()` passes its address the same way. A new process hands the address to the running one (`OnAlreadyRunningAppRelaunch` -> `WM_APP_OPEN`) or starts with it (`NormalizeArgUrl()`, which turns an existing path into a `file:` address). Windows does not let a program become the default: that is stored in `UserChoice` under a hash only Windows' own pages can write, so NeonNet only opens `ms-settings:defaultapps?registeredAppUser=NeonNet` and reads `UserChoice` (`browserreg::IsDefault()`, both http and https must be `NeonNetURL`) to show the state.
