# Roadmap

Planned features for NeonNet, roughly in the order they are worth doing. Effort: **S** = a day or less, **M** = a few days, **L** = a week or more. A ticked box means it is already released.

## Done

- [x] Tabs, address bar, back/forward/reload, zoom, print, DevTools, fullscreen
- [x] Find in page (1.1.0)
- [x] Reopen closed tab (1.1.0)
- [x] Bookmarks and history pages (1.1.0)
- [x] Themed `≡` menu (1.1.0)
- [x] Automatic updates with checksum check (1.0.0, working since 1.1.2)

Done without being planned here first (the planned ones are ticked in the lists below):

- [x] Short NeonNet addresses (`neonnet://settings`, `neonnet://history` ...) and a themed 404 page (1.2.0)
- [x] Home page setting, used by the home button and at start-up (1.2.0)
- [x] Ask-where-to-save switch for downloads (1.2.0)
- [x] Chromium's own pop-ups turned off where NeonNet shows the same thing itself: download bubble, link address bubble, zoom bubble (1.2.0)
- [x] Warning in the status bar when a site asks for DRM, and when a video cannot be played (1.3.0)
- [x] New right-click items: open link in incognito window, open image in new tab, view page source, search for the selected text (1.4.0)
- [x] History can be cleared by period from the settings page, with a link from the history page (1.4.0)
- [x] Tabs with sound, typed text or a kept-awake site are never put to sleep by the performance panel (1.5.0)
- [x] Site information panel (lock icon) with per-site permissions: location, camera, microphone, notifications, clipboard, sensors (1.6.0)
- [x] Smooth scrolling for the mouse wheel and the keyboard, with a setting (1.6.0)
- [x] Network speed (download and upload) at the bottom left of the status bar, with a setting (1.6.0)
- [x] Tab right-click menu: pin, duplicate, mute, close other tabs (1.6.0)
- [x] Light theme, Bahasa Indonesia interface and quick start tips (1.11.0)
- [x] Accessibility: screen reader support, reduced motion, high contrast, minimum font size (1.11.0)
- [x] Tracking parameter removal, third-party cookie blocking, strict referrer (1.11.0)

## Next: everyday use

- [x] **Address bar suggestions** from history and bookmarks (M, 1.2.0). Type a few letters, get matching pages and an inline completion. Most visible gap versus other browsers.
- [x] **Downloads page** (M, 1.2.0). Today a download only shows a status-bar line. Needs a list with progress, "open", "show in folder" and cancel, plus Ctrl+J.
- [x] **Choose the search engine** (S, 1.2.0). Plain text typed in the address bar goes to one fixed engine. Add a setting (for example Google, DuckDuckGo, Bing, Brave).
- [x] **Settings page** (M, 1.2.0). One place for home page, search engine, start-up behaviour, default download folder, scanlines and auto-update. Several of these are only in the menu or the registry now.
- [x] **Open unplayable videos in the system player, and warn about DRM** (M, 1.3.0). NeonNet has no H.264 or AAC (patent licences), so such videos are opened in the user's own player from a temporary copy that is deleted afterwards. The status bar warns when a site asks for DRM.
- [x] **Clear browsing data** (S, 1.4.0). Cookies, site data, cache and history, each for a chosen period.
- [x] **Permission prompts** (M, 1.6.0). Camera, microphone, location, notifications and similar requests show a NeonNet-themed prompt with allow and block. The choice is remembered per site and can be changed from the lock icon or `neonnet://permissions`. Page alerts and the leave-site question use the same themed window.
- [ ] **HTTP sign-in dialog** (M). Sites that ask for a user name and password (HTTP Basic) cannot be signed in to: only their 401 page is shown. `GetAuthCredentials` receives these requests (it answers proxy servers only), so what is missing is the dialog and its answer.

## Tabs and windows

- [x] **Drag to reorder tabs** (M, 1.6.0).
- [x] **Pin tabs** (S, 1.6.0). Right-click a tab. Pinned tabs sit at the left, are narrow and come back at the next start.
- [x] **Restore tabs from the last session** (M, 1.6.0). Done by NeonNet itself (`session.txt`), not by Chromium, because `persist_session_cookies` must stay off (see [ARCHITECTURE.md](ARCHITECTURE.md)). Off by default; pinned tabs always come back; restored tabs start asleep.
- [x] **Private window** (M, 1.4.0). Ctrl+Shift+N opens an incognito window with an in-memory profile.
- [x] **Mute tab / audio indicator** (S, 1.5.0). A speaker on the tab, click to mute. Sound made only through the Web Audio API is not detected.
- [x] **Performance panel** (L, 1.5.0). Ctrl+Shift+M: memory and CPU per tab, memory cleaner, sleeping tabs, RAM and CPU limiters, tabs with sound, typed text or a kept-awake site are never slept on their own.
- [x] **Network limiter** (M, 1.7.0). Cap the download speed of all tabs or of background tabs, through the DevTools network conditions.
- [x] **Theme the right-click context menu** (M, 1.4.0). The menu uses the same painted window as the `≡` menu.

## Bookmarks and history

- [x] **Bookmark folders** (M, 1.7.0).
- [x] **Import bookmarks** from an HTML file exported by another browser (S, 1.7.0).
- [x] **Export bookmarks** to HTML (S, 1.7.0).
- [x] **Bookmarks bar** under the address bar (M, 1.7.0).

## Security and privacy

- [x] **Certificate error page** (S, 1.6.0). A NeonNet warning with GO BACK as the default; the site can be opened anyway under ADVANCED, for the rest of the run.
- [x] **HTTPS-only mode** (S, 1.6.0). Off by default; asks before falling back to http.
- [x] **Tracker and ad blocking** (L, 1.6.0). About 82 000 domains from EasyList, EasyPrivacy and Peter Lowe. On by default since the Shield got per-site exceptions (1.10.0). Not done: cosmetic (page element) filtering and rules with paths or scripts, which a full filter engine would add.
- [x] **Saved passwords** (L, 1.6.0). DPAPI, ask-to-save, fill only after a click, manager page. Not done: showing a password, import and export, a password check against leaked lists, and HTTP sign-in pop-ups (see the HTTP sign-in item under Next: everyday use).

## Platform

- [x] **Set as default browser** (S, 1.7.0). NeonNet registers its URL and file handlers and opens Windows' Default apps page; the choice itself stays with the user (Windows does not allow a program to choose itself).
- [x] **Installer: choose install folder and per-machine install** (M, 1.7.0). Not done: updating an install for all users by itself (it needs administrator rights each time).
- [ ] **Signed installer and executables** (M). Removes the SmartScreen warning. Needs a code-signing certificate.
- [ ] **Widevine DRM** (L). Needed for Netflix, Disney+ and similar; depends on a licence from the CDM vendor, and on H.264 and AAC, which are not built in because of patent licences. Not planned. NeonNet only warns in the status bar when a site asks for DRM, and opens videos it cannot play in the system player.
- [x] **Extensions (Userscripts)** (L, 1.7.0). Chrome Web Store `.crx` extensions remain disabled (`disable-extensions`) because NeonNet uses its own custom Alloy UI instead of Chrome's toolbar and windows; instead, `neonnet://extensions` adds a built-in `.user.js` userscript manager (`@match`, `@include`, `@exclude`, `@run-at`, `GM_*` APIs).

## Quality and maintenance

- [ ] **Look into the speed gap with Chrome** (M). Speedometer 3.1 scored about 18 in NeonNet 1.1.2 against about 24 in Chrome 157. Field trials, GPU and build type are ruled out; the engine is one major version older. Updating Chromium is the first thing to try (see "Updating Chromium" in [MAINTENANCE.md](MAINTENANCE.md)).
- [x] **Tests for the settings and site rules** (S, 1.11.0). `build.ps1 -Test`; further modules can follow.
- [ ] **Automated smoke test** (M). Start the app, load a page, close it and check the exit code is 0; this would have caught the crash on close earlier.
- [ ] **Update Chromium regularly** (S each time). Follow "Updating Chromium" in [MAINTENANCE.md](MAINTENANCE.md).
- [x] **Crash log** (S, 1.7.0). Write a short report when the app dies, so problems can be found without a debugger.
- [x] **New tab page: stop the background animation when the tab is hidden** (S, 1.7.0). The grid animation runs all the time.

## Suggested order

1. Address bar suggestions
2. Downloads page
3. Search engine and settings page
4. Drag-reorder and pinned tabs
5. Default browser registration
6. Certificate error page and permission prompts
7. Chromium update, then re-measure the speed gap
