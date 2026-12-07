# Changelog

The format follows [Keep a Changelog](https://keepachangelog.com/), and versions follow [Semantic Versioning](https://semver.org/).

## [Unreleased]

## [1.12.0] - 2026-12-07

### Security
- A link dragged from a web page and dropped on the toolbar replaced the toolbar with that website, which could then use the toolbar's commands, such as allowing the camera or the microphone for itself. The toolbar and the performance panel now refuse to leave their own page, and only that page can use their commands.
- A link containing a certain piece of text, opened from another program while NeonNet was your default browser, did not open and deleted the data of a running incognito session. That text is now only recognised when NeonNet starts itself with it.
- An install for all users unpacked its files from a copy in your own temporary folder while running with administrator rights, so another program running as you could swap that copy and get its files into Program Files. The copy is now made inside the install folder, which only administrators can change.
- A website could get one of NeonNet's own pages opened by sending the browser there with a server redirect, even after you typed its address, or through **Open link in new tab** on its link. Both are now refused.
- The toolbar's guard against `javascript:` addresses could be passed with a space in front. Spaces, tabs and control characters no longer get past it.
- With NeonNet as your default browser, a link opened from another program could carry a quote and start NeonNet with switches of its own, from uninstalling it to Chromium switches that run another program. Windows now hands the whole link over as one address, and NeonNet fixes the command an earlier version registered the next time it starts.

### Added
- **Crash report**: when NeonNet closes unexpectedly (an unhandled exception or `SIGABRT`), the next normal start shows a dialog with the error code and location and three actions: **Report problem** (opens a pre-filled GitHub issue without `crash.log`, local paths or visited addresses), **Open crash log**, or **Close**. When a tab's renderer crashes, the error page shows the code with **RELOAD** and **REPORT PROBLEM**.
- **Diagnostic log**: turn it on in **Settings > Updates & About**, or start NeonNet with `--neonnet-log`, and the browser engine's warnings and errors are written to `debug.log` in NeonNet's data folder (rotated at 1 MB). It is off by default, applies after a restart and is never written in an incognito window.
- **Side tabs**: the tab strip can stand on the left, 240 DIP wide or 48 DIP collapsed to site icons, with the toolbar moved into the window title bar so one row is saved. Turn it on in **Settings > LOOK > TOOLBAR**, from the tab strip's right-click menu, or with the **Toggle side tabs** command. A second setting keeps the address bar full width or short and centered. **Auto-collapse** (on by default) keeps the strip narrow and opens it over the page while the pointer is on it; the highlight of the active tab is one box that slides to the tab you choose. Drag the strip's right edge to resize it (160 to 400 DIP, double-click resets it); it opens and collapses with a short animation, which reduced motion turns off.
- Extensions from the Chrome Web Store can be installed: choose **Add to Chrome** in the store. When it is installed NeonNet says so in its status bar. The Extensions page (Ctrl+Shift+E) lists them, shows what each one can do and which sites it can reach (**Details**), turns one on or off from there, opens their options in a tab, and its **Manage** button opens Chromium's extensions page, where one is removed. An extension's popup opens as a panel under a puzzle button in the toolbar, over the page you are on, and closes on a click elsewhere, Escape or another tab. The same menu ends with **Manage extensions**, which opens the Extensions page. Extensions that other software registers system-wide (Internet Download Manager and the like), Chromium's own "Gemini in Chrome" and incognito windows stay out of this.
- The command palette finds more: back, forward, reload, home, next and previous tab, the address bar, the Performance, Updates, Reader Mode and Default browser settings, the all-sites permissions page, each search engine and proxy profile, and, once you type two letters, your downloads (open the file, or show it in its folder).
- **Tab search**: the `▾` button beside `+` now has a search box that filters the open tabs by title or address (↑/↓ and Enter to pick), and Ctrl+Shift+A opens it from the keyboard. The shortcut can be changed in Settings, and the command is in the command palette.
- A tab now shows the site's icon where it used to show its number (01, 02, ...). Until the icon has loaded, or when a site has none, a small globe stands in; NeonNet's own pages (the new tab page, Settings and so on) show a pink square with an N.
- **Drag a tab out of the strip**: past the strip's edge a tab now becomes a floating card that follows the pointer over the page, with its title in the theme's colours, and the tab itself stays in the strip, dimmed, as a placeholder where it came from. Coming back to the strip returns it to the reorder drag, so it never flickers at the edge. The card is drawn by a window of its own above the page, because a page's own window would cover it.
- **Command palette on Ctrl+K**, and easier to read. The results sit under small headings (Open tabs, Workspaces, Commands, Bookmarks, History, Downloads, Search). With nothing typed, the last five commands you ran come first under **Recent**. Tabs with the same address are one row with a count, a sleeping tab shows a moon, and a tab row shows the site's icon. The letters you typed are drawn in the accent colour. **Alt+1** to **Alt+9** runs the row with that number (the numbers show while Alt is held), **Ctrl+W** on a tab row closes that tab and keeps the palette open, and **Ctrl+Enter** on a web, bookmark or history row opens it in a new tab. The page behind the palette dims and fades in and out. **Ctrl+Shift+K** opens it too, and is the key to use on the history, bookmarks, downloads, passwords, permissions, extensions and settings pages, where **Ctrl+K** goes to their own search box.
- **Split View** is easier to use and harder to lose. The panes can be stacked top and bottom as well as side by side (**Rotate layout**, in the divider's buttons and the command palette). The divider shows buttons to swap the panes, rotate the layout, close the pane you are in or leave Split View, and each shows a label when you point at it. The active pane has an accent edge and the other one is dimmed. Drag a tab to the left, right, top or bottom edge of the page to start a split (the zones are wider than before, 40% of the width and 25% of the height), or onto a pane to replace it. Switching to another tab of the same workspace no longer ends Split View: it waits in the tab strip and comes back when you click either half of its pill. **Ctrl+Alt+Left** and **Ctrl+Alt+Right** move the focus between the panes, and the page's right-click menu has **Open link in other pane**.
- The address bar lists an open tab that matches what you type, with a **Switch to tab** button, so you can go to it instead of opening the page again.
- **One neon tooltip** for every button and link on NeonNet's pages and the toolbar, in place of the grey box Windows draws. It follows the theme, the accent colour and the interface language, and a button that holds only a symbol (✕, ◀, ▶) keeps its tooltip as its name for screen readers.
- **Reset to default** in Settings: an option whose value differs from the default shows a small arrow after its label, and one click puts the default back.
- NeonNet's menus, popups and panels now open with a short animation: the toolbar popups unroll from their button, the command palette opens from its own button, the `≡` menu fades in as it slides down, and the Social Dock and the performance panel slide open. The frame of the active link in Settings slides between sections, and a closing tab shrinks away instead of vanishing. **Reduced motion** turns all of them off.
- **A friendlier new tab page**: a neon cat above the search box follows the pointer with its eyes, blinks, falls asleep when you stop and answers when you click it. The greeting changes with the time of day (morning, afternoon, evening, night), and so does the sky in the dark theme, in English and Indonesian. Under the search box, **Continue** links to the last two pages you visited (it is not shown in an incognito window). Speed dial tiles show a coloured letter and slide in once. **Reduced motion** turns the cat's movement and the sliding off.

### Changed
- **Clean memory** no longer holds up the window while it trims: the working sets are emptied on a thread of its own (about 1 ms per process, 65 ms for 61), and the panel updates with the figures from after it.
- The colours of the `≡` menu, dialogs, tab strip and window now come from `design/tokens.json`, like the pages. `tools/gen_tokens.ps1` also writes `src/tokens.h`. The shortcut text in these menus is a little lighter than before (`#9378c8`).
- Disabled text in NeonNet's own menus and lists is a little lighter, so it is easier to read.
- A ready update now sits at the top of the `≡` menu, in the accent colour, above a separator.
- The `≡` menu groups its commands by what they do. **Split view** keeps its name with a tick when it is on, **Reader mode** says when the page has no reader view, and **History** says when it is off in an incognito window.
- The menu's title is **MENU** now, and screen readers announce its button as **Menu**.
- Typing an item's first letter in the `≡` menu jumps to it, and pressing the same letter again moves to the next match.
- The scanline effect no longer runs over the menu's command text; it stays on the frame, header and separators.
- The user guide's description of the `≡` menu follows the new order.
- On a short screen, where the `≡` menu used to run past the bottom and cut off its last commands, the window now stops at the screen edge and the commands scroll with the mouse wheel, Page Up / Page Down or the arrow keys, under a header that stays put. Menus that fit are unchanged.
- Screen readers can read the `≡` menu and the right-click menus: each item is announced with its name, shortcut, checked and unavailable state, and the spoken position follows the highlight.
- The proxy, Shield, zoom, downloads and tab-list popups work from the keyboard: the popup takes focus when it opens, Tab stays inside it, Esc closes it and focus goes back to its button. Their buttons say that they open a popup and whether it is open, the switches announce on or off, and the close, zoom and settings buttons have names. In the tab list the arrow keys are announced as a list, and Delete closes the chosen tab.
- The site information popup (the lock), the bookmark folder menu, the workspace popover and the command palette work from the keyboard and with a screen reader too: they take focus, name their buttons and choices, announce the chosen row, and give focus back when they close. Arrow keys move through the bookmark menu, Right opens a folder and Left goes up.
- The zoom popup announces the new value, the downloads popover keeps the keyboard focus when its list refreshes, and the Zoom button stays on screen while it has the focus.
- Extensions that are turned off are drawn without the extra fading, which had left their names at about 1.7:1 contrast; they are now about 3.2:1, as the disabled colour is meant to be.
- The performance panel no longer makes the window wait while it measures memory and CPU: each reading runs in the background (about 13 ms, and up to 68 ms at times) and the panel is updated when it arrives.
- The buttons in these popups are 32 px tall (the Shield switch 44 × 28), up from 24 px, and their text follows the interface language.
- The command palette opens with **Ctrl+K** now, not Ctrl+Shift+P. A shortcut you set yourself under **Settings > Keybindings** stays as it is.
- The Social Dock's header follows the browser's theme and accent colour (light mode and high contrast included) and draws the WhatsApp, Instagram and Discord logos in their own colours, not as one-colour sketches.
- The downloads, extensions, proxy and Shield popups share one look: a header with a close button, boxed rows and a footer button. The extensions popup gained an **EXTENSIONS** header and a **MANAGE EXTENSIONS** button.
- The `≡` menu has an icon on every row and gained **Passwords**, **Zoom in / out / Reset** and **Exit**.
- Every internal page has the same top bar height.
- NeonNet's own pages work with a keyboard, a touch screen and a screen reader (the history, bookmarks, downloads, passwords, permissions, extensions, settings and new tab pages, the performance panel, the warning page and the SIGNAL LOST page):
  - Buttons that repeated the same name on every row (OPEN, DELETE, EDIT, ALLOW, ✕) now say what they act on, such as the site, file or bookmark. Switches, choices and meters announce their state (on or off, pressed, expanded, progress), and the page you are on is marked in the top bar.
  - A list that rebuilds itself (after a delete, or the downloads page every second) keeps the keyboard focus on the control that took its place. Dialogs (the speed dial editor, the userscript editor) are announced as dialogs, keep **Tab** inside and give the focus back when they close.
  - The buttons that appear only on hover (EDIT and DELETE on the bookmarks page, the remove buttons of the history and downloads pages) stay visible where there is no hover, and are 32 px tall.
  - A request that fails now says so, with **RETRY** where it helps, instead of showing an empty list (**No history yet**, **No bookmarks yet**) or dropping a row that was not deleted. Settings says **COULD NOT SAVE**.
  - Actions that cannot be undone ask for a second click, as **DELETE** on a saved password already did: **FORGET SITE**, **DELETE ALL SAVED PASSWORDS**, cancelling a running download on the downloads page, **RESET ALL TO DEFAULTS**, closing a tab from the performance panel, and **CLEAR**, **RESET** and **FROM BOOKMARKS** on the new tab page. Removing a speed dial offers **UNDO** for five seconds.
  - The performance panel, the warning page, the new tab page and Settings are fully in Indonesian, including the certificate error names and the shortcut names. The new tab page writes the date and time in the interface language.
  - The SIGNAL LOST page and the warning page show the keyboard focus, and the SIGNAL LOST message is announced when the page opens. **GO BACK TO SAFETY** stays the page's first choice.
  - The performance panel's graphs follow the theme colours, and the light theme no longer draws them at about 1.4:1 contrast.
- The lists (history, bookmarks, downloads) are saved on a thread of their own, so a save no longer holds up the window for about 13 ms when the history is full.
- The RAM limit prefers to sleep a background tab whose renderer process no tab that stays awake uses, so the sleep frees a whole process instead of part of a shared one; within each kind it still takes the tab used longest ago.

### Fixes
- The downloads popover in the toolbar and the Downloads page described a download in different words (COMPLETE and DONE, CANCELLED and CANCELED, FAILED and INTERRUPTED) and the popover was always in English. Both now use the same words, sizes and buttons, and the popover follows the interface language.
- The close button on a narrow tab was squeezed and its corner cut off by the tab's slanted edge.
- The close buttons in the tab list were drawn with alternating green and purple fringes, the popup did not line up with its button, and the `▾` button sat higher than the `+` button.
- Side-panel dock apps now pick up changes to **Reduced motion** and **Smooth scrolling** immediately without needing to reload.
- Turning **Scanlines** off (or **High contrast** / **Reduced motion** on) now hides the scanline overlay on NeonNet's own pages, including pages that are already open.
- Turning on **Reduced motion** now turns off smooth scrolling on web pages immediately, as documented.
- Cutting long tab titles or workspace names and icons no longer splits emoji into broken characters.
- Saving many tabs with very long addresses no longer produces an unreadable `session.txt` over the size limit, and keeps pinned and active tabs first.
- A `workspaces.txt` file missing its counts line no longer drops its first workspace on the next save, and keeps a `.bad` backup.
- A pop-up that a web page opened (a link that asks for a new window, or `window.open`) always landed in workspace 1, even while you were in another one: it appeared on screen but not in the tab strip. It opens in the workspace you are in now.
- Moving one of the two tabs of **Split View** to another workspace left **Split View** on, with one of the tabs belonging to a workspace you had left. Moving one of them now closes **Split View**.
- Advertising and tracking requests were not blocked on a site whose address only begins like NeonNet's own pages, such as `neonnet.ui.example.com`.
- When one download ended, the progress of another one still running disappeared from the status bar and the toolbar until its next progress report.
- Advertising and tracking requests were not blocked on the first web page opened from the new tab page.
- Opening a new tab while **Split View** was active kept **Split View** on screen, hiding the new tab.
- Choosing **Stay** on a page's "Leave this site?" prompt when closing a tab removed the tab from the strip while leaving the page alive and hidden.
- The "SIGNAL LOST" page kept the default pink and cyan when you chose another accent colour, because it was drawn with colours of its own. It is now a NeonNet page like the warning page and follows the theme.

## [1.11.2] - 2026-11-29

### Security
- The browser engine moved from Chromium 156.0.8078.88 to 158.0.8127.89 (Chromium Embedded Framework 158.0.6). This brings Chrome's security fixes since that version, among them one for CVE-2026-125350, which Google reported as being exploited.
- A web page could read the password saved for its own site without anyone clicking anything, so any script running on that site could take it. A page can no longer reach the list of saved passwords or click it itself.
- A web page could make NeonNet download a video or audio file and open it in your media player on its own. That now needs a real click on the page.
- Files from fast (multi-connection) downloads were not marked as coming from the internet, so Windows ran downloaded programs without its SmartScreen warning and Office did not block their macros. They are marked now. Files downloaded with NeonNet 1.10.0 to 1.11.1 stay unmarked.
- The downloads page no longer offers to open a program or script whose name ends in a dot or a space, and also refuses Python scripts, add-ins, app packages and similar files.
- Extra safeguards: the performance panel can send only its own commands, and NeonNet believes a page about its process only when that process is one NeonNet started.

### Changes
- **MP4 video and AAC sound play in NeonNet.** The browser engine is now built with the H.264 and AAC codecs, so most `.mp4` and `.m4a` files no longer need your own media player.
- **Bahasa Indonesia** now covers the text of the history, bookmarks, downloads, passwords, permissions, extensions and settings pages, including messages, confirmations, permission names and dates. Before, much of it stayed in English. Menus, dialogs and the text the app itself sends (such as shortcut names and error messages) are still in English.
- The properties of `NeonNet.exe` and of the installer show the copyright line (**Details** tab).

### Fixes
- The new engine's "Gemini in Chrome" component is not loaded.
- The right-click menu of a text box no longer offers **Import passwords**, which opened a separate Chromium window with Chromium's own password manager, or **Use enhanced spell check**, a Google service.
- The user name and password of a proxy profile were never sent to the proxy server, so a proxy that asks for them did not work. HTTP and HTTPS proxies get them now (the browser engine cannot log in to a SOCKS5 server). A site that asks for a login of its own now shows its own page instead of SIGNAL LOST; NeonNet still cannot sign in to it.
- Passwords, bookmarks, history and the other lists NeonNet saves could be lost for good: when a file could not be read at start-up (held by another program, or damaged), NeonNet treated the list as empty and wrote over the file at the next change. A file that cannot be opened is now left alone and NeonNet says so; one it cannot fully understand is copied to `.bad` first.
- Saved passwords and proxy profiles that Windows could not decrypt were deleted at the next change. They stay in the file now.
- Saved files are forced onto the disk before they replace the old ones, so a power cut is less likely to leave a damaged file.
- With the interface in Indonesian, the **BERSIHKAN DAFTAR** button of the downloads page and the **HAPUS** button of Clear browsing data turned back into English after a click.
- After a change of language, pages that were already open still asked for the second click in the old language.
- With the interface in Indonesian, **+ NEW FOLDER** on the bookmarks page, **SET AS DEFAULT**, **CHECK NOW** and some headings in Settings stayed in English.
- After switching from Indonesian back to English, the permissions and extensions pages showed different wording than before.
- The Updates section of Settings was numbered 09, like the section before it. It is 10.
- In Settings, each folder name in the descriptions of two download options stood on a line of its own. They are part of the sentence again.
- The labels that screen readers read for the text boxes of NeonNet's pages follow a change of language.
- The downloads page kept showing the old entries when a search found nothing, a category was empty or the list had been cleared, and showed no message when there were no downloads.
- A fast download no longer saves a damaged file as finished when a server sends a different part of the file than the one asked for: that part is asked for again, and the download fails if it keeps happening.
- A fast download from a server that keeps breaking off no longer fails while the file is still arriving: only tries that bring it no further count.
- Closing NeonNet while a download was being finished could leave it as an unusable `.nnpart` file. NeonNet now waits for the file to be written.
- **Open in system player** works for a video link that forwards to another address: it no longer asks again or saves the file instead.
- An incognito window never writes the saved passwords: a delete request from it would have erased those of the normal window.

### Under the hood
- The seven list pages share one script and one style sheet (`ui/common.js`, `ui/common.css`) instead of a copy each.
- Each of those pages keeps its Indonesian in one list, keyed by the English written in the page.
- Who may send NeonNet a message, and on which thread it is answered, is decided in one module (`src/requests.cpp`), tested like the others. Everything a NeonNet page changes now happens on the window thread.
- The download rules and the fast download live in one module (`src/downloads.cpp`), tested against a stand-in server.
- Passwords, proxy profiles, search engines, the new tab page's note and links, and site permissions each have a module of their own, and every saved file is read and written by one (`src/files.cpp`).

### Improvements
- **Command palette** now also finds find next and previous, and the Settings sections for extensions, developer tools and accessibility, language, and social dock.

## [1.11.1] - 2026-11-28

### Security
- **Please update.** A website could take control of NeonNet's own functions: change settings, give itself site permissions such as the camera, and install a userscript that then runs on other pages, in some cases without a click. Only NeonNet's own pages can use these functions now, and websites can no longer open those pages. After updating, check `neonnet://extensions` and `neonnet://permissions` for scripts or permissions you do not recognise.
- The certificate and HTTPS-only warning page no longer runs a script placed in its address.

### Fixes
- Resetting one keyboard shortcut no longer gives two commands the same keys: the reset is refused and names the command that holds them.
- Toolbar tooltips and **About NeonNet** show your own shortcuts instead of the default ones.
- The command palette shows whether the tracker blocker is on.
- Ctrl+C, Ctrl+X, Ctrl+V, Ctrl+A, Ctrl+Z and Ctrl+Y can no longer be given to a command, which stopped them from working on web pages.

### Under the hood
- Commands and their keyboard shortcuts live in one module (`src/commands.cpp`), tested like the settings and sites modules.

## [1.11.0] - 2026-11-28

### Features
- **Light theme (Light Cyber Paper):** switch the toolbar, menus, dialogs and NeonNet's pages between dark and light in **Settings > UI theme mode** or from the command palette.
- **Bahasa Indonesia:** choose English or Indonesian for the interface in **Settings > Interface language** or on the new tab page.
- **Accessibility:** screen reader / UI Automation support, **Reduced motion** (follows Windows until you choose), a **High contrast** theme and a **minimum font size** for web pages.
- **Privacy:** tracking parameters (`utm_*`, `fbclid`, `gclid` and others) are removed during navigation, **Copy clean link** (right-click) and **Copy clean page URL** (command palette) copy an address without them, third-party cookies can be blocked with exceptions per site, and cross-site referrers can be trimmed to the origin.
- **Quick start tips:** a card on the new tab page, which you can dismiss and bring back in **Settings**.

### Fixes
- **Settings:** **HTTPS-only mode** and **network speed** showed OFF and could not be switched off.
- **Incognito:** per-site exceptions (shield, keep awake, Force Dark) are no longer written to the registry.
- **Search for selection** in the right-click menu uses the chosen search engine, not always Google.
- **Command palette** shows your own shortcuts, and offers the theme you are not already using.
- A tracker blocker exception now also keeps tracking parameters on the site's subdomains.
- Holding a shortcut no longer flips Split View, Reader Mode, Social Dock, the tracker blocker or the Force Dark exception back and forth.
- Testing a proxy no longer stalls other NeonNet pages while it waits.
- Typing a `neonnet://` address in the new tab box opens it.
- Two downloads with the same name that start together get separate files.
- **Smooth scrolling:** after a fast touchpad swipe the page no longer moves on by itself once the scrolling has stopped.
- **Per-site exceptions:** a list longer than about 30 sites is no longer read as empty at the next start (and then overwritten).
- **IP addresses:** each is a site of its own (`10.0.1.10` and `192.168.1.10` were both treated as `1.10`), and IPv6 addresses are no longer cut off. An exception saved earlier for an IP address has to be added again.
- A cookie exception typed with a user name in the address stores the host only.

### Changed
- Changing light mode, Force Dark or automatic updates on the Settings page shows the same status notice as the menu.
- A value in the registry that no setting offers (for example a hand-edited scroll step) now falls back to the default.

### Under the hood
- All settings live in one module (`src/settings.cpp`) with the project's first automated tests (`build.ps1 -Test`).
- Reading addresses and the per-site exception lists live in another (`src/sites.cpp`), tested the same way.

### Accessibility & UI
- **Light theme contrast:** the neon accents, `ON` green, danger red and yellow now reach 4.5:1 on every light surface. The accent is darkened until it passes instead of to a fixed brightness, and the Extensions page, the bookmarks drop-down and the VPN panel no longer use dark-theme-only colours in light mode.
- **Visible keyboard focus:** the address bar, search fields, selects, tabs, the `GO` button and the Settings index drew their focus ring outside a cut corner, where it was clipped away. The ring is now drawn inside the shape. The command palette and the workspace dialog show focus too.
- **Destructive actions:** delete, clear and cancel actions use a red role colour instead of the primary pink, and single deletes (bookmark, saved password, search engine, proxy profile, workspace) and **Clear browsing data** ask for a second click first.
- **Accent presets:** Cyber Matrix is lime (`#a6ff1f`) so it no longer matches the mint ON / incognito colour, and Solar Amber's secondary is blue so it no longer matches the yellow chrome highlight.
- **Page language:** every internal page sets `<html lang>` from the chosen interface language.
- **Readability:** no text below 11px, error and empty-state messages in sentence case, setting names in the strong text colour (cyan is for links and fields), a visible hover bar on rows, a 24px tab close button that also shows for the keyboard-focused tab, and placeholders that meet 4.5:1.
- Row actions on Bookmarks, History and Downloads stay reachable with the keyboard.
- **Screen readers:** every page has a `nav` for its page links, a skip link, a `main` landmark and a heading outline. Fields and toggles get accessible names from their setting label, status and error text is announced, and the toolbar popups are dialogs that hand focus back to the button that opened them.
- **Design tokens:** colours, spacing, cuts and type now live in `design/tokens.json` with role names (`surface`, `text-muted`, `accent-primary`, `danger`, ...). `tools/gen_tokens.ps1` (run by `build.ps1`) generates `ui/tokens.css`, which every NeonNet page receives first. Every page, and `main.cpp`, uses the role names; the old names (`--bg`, `--pink`, ...) are gone, and so are the duplicated colour lists in each page.
- **Component catalog:** `design/catalog.html` shows every token and component with the real `ui/tokens.css`, with buttons for the dark, light and high-contrast themes. Open it in a browser; no build is needed.
- **Scanlines** are lighter (8%) on NeonNet's own pages, Crimson Edge is a scarlet that no longer looks like the danger red, and the tab speaker icon is a 24px target.

## [1.10.0] - 2026-11-17

### Features
- **Turbo Multi-Connection Downloads (IDM Mode) & Auto-Categorized Folders:** parallel byte-range downloads (`HTTP 206 Partial Content`, configurable `4` / `8` / `16` connections) routed through Chromium's network stack (inheriting DoH, proxy, cookies, and TLS 1.3/ECH) with dynamic segment splitting, live per-segment progress bars, retry support, and automatic sorting into `Downloads\NeonNet Download\{Compressed,Programs,Video,Music,Documents,Images,General}`.
- **Toolbar Downloads Popover, Address Bar Zoom Badge & Tab Ergonomics:** added a toolbar downloads button (`⬇`) with live badge, segmented progress bars, and quick actions (`OPEN`, `FOLDER`, `RETRY`, `CANCEL`, `DOWNLOAD FOLDER`); a clickable zoom percentage badge in the address bar (`Ctrl`+wheel zoom in tabs); full title + URL hover tooltips on tabs; and horizontal mouse-wheel scrolling across the tab strip.
- **Split View (`Ctrl+Alt+S`), Reader Mode (`Ctrl+Alt+R`) & Social Dock (`Ctrl+Alt+W`):** view two tabs side-by-side with a draggable divider, toggle a clean Reader Mode overlay with four themes (`NEON`, `DARK`, `SEPIA`, `LIGHT`) and font controls, and open a resizable left Social Dock for WhatsApp, Instagram, and Discord.
- **Ad & Tracker Shield & Built-in YouTube Ad Skipper:** toolbar Shield popover with independent **Block Ads** and **Block Trackers** switches, per-site exceptions, blocked-domain list, and a native C++ YouTube ad skipper.
- **Performance Sidebar Sparklines & Battery Saver:** redesigned `PERF` panel (`Ctrl+Shift+M`) with 24-sample SVG RAM/CPU sparklines, segmented memory breakdown, custom-themed dropdowns, and Battery Saver (`ON/OFF` and `Auto <=25%`).
- **Force Dark Mode Exceptions & Full Settings Customization:** one-click per-site Force Dark Mode exclusion (`DARK` button in the address bar and lock panel), unified design-system scrollbars across all internal UI pages, and complete settings controls in `neonnet://settings`.

### Performance & Fixes
- **Zero-freeze large file downloads:** marked `.nnpart` download files as NTFS sparse files (`FSCTL_SET_SPARSE`), added 256 KB per-segment RAM write coalescing buffers, and offloaded all disk I/O onto a dedicated background disk worker thread so multi-gigabyte multi-connection downloads start immediately without UI stalls.

## [1.9.0] - 2026-11-14

### Features
- **Theme Accent:** choose or customize the neon accent color in **Settings**, synced across the browser chrome and internal UI pages.
- **Custom Keybindings:** view and remap keyboard shortcuts in **Settings**, applied across browser chrome, tabs, and DevTools.
- **New Tab Scratchpad & Speed Dial:** persistent local quick-notes scratchpad and customizable Speed Dial tiles on `neonnet://newtab`.
- **Custom Search Engines & Address Bar Engine Selector:** add, edit, and remove custom search engines (`%s` / `{query}`) in **Settings**, and switch the active search engine directly from the address bar dropdown.
- **Command Palette Alias Indexing:** expanded keyword aliases (such as `dns`, settings, and action terms) for faster command and settings discovery.

### Fixes
- **Anti-white-flash & dark child windows:** override Chromium child HWND background brushes and keep the Performance panel hidden until loaded so opening popups or panels no longer flashes white.
- **Workspace & popup focus handling:** close open chrome popups (including Edit Workspace) when focus moves into a tab, and ensure global shortcuts (such as Command Palette) work reliably regardless of whether focus is in a tab or chrome.

## [1.8.0] - 2026-11-14

### Features
- **Workspaces:** Opera GX-style workspaces and tab group switching (`327514e`).
- **Force Dark Mode:** added Force Dark Mode setting using Chromium Blink Auto Dark Mode (`305761a`).
- **YouTube Ad Skipper userscript:** bundled and auto-seeded on first run (`6f4f403`).
- **Settings & internal UI overhaul:** added index sidebar, live search bar, and unified sticky HUD topbar across internal UI pages, redesigned Extensions page with filter pills, switch toggles, and modal editor, plus **Check for updates** in Settings and smooth scroll on UI pages.
- **User guide & F1 Help:** added GitHub Pages user guide themed to NeonNet and `F1` help shortcut.

### Performance & Fixes
- **Runtime & New Tab optimizations:** optimized UI diffing, zero-alloc adblock lookup, GPU-composited transform for New Tab floor grid animation, auto-pause when idle/unfocused, and immediate resume on tab switch.
- **PDFs, popups & modal polish:** kept PDFs and tab/popup dispositions inside NeonNet instead of spawning Chromium, dimmed tab content behind modal dialogs, and themed `F7` Caret Browsing.

## [1.7.0] - 2026-11-13

### Features
- **Extensions (Userscripts):** added a built-in `.user.js` userscript manager (`Ctrl+Shift+E`, `≡` > **Extensions (Userscripts)**, `neonnet://extensions`, also linked from **Settings > EXTENSIONS**). Supports `@name`, `@namespace`, `@version`, `@author`, `@description`, `@match`, `@include`, `@exclude`, `@run-at` (`document-start`, `document-end`, `document-idle`), `GM_addStyle`, `GM_getValue`/`GM_setValue`/`GM_deleteValue`/`GM_listValues`, `GM_openInTab`, `GM_info`, `unsafeWindow`, and Promise `GM.*` APIs, with file import, drag-and-drop, an inline editor, and read-only execution in incognito windows. Chrome Web Store `.crx` extensions remain disabled (`disable-extensions`) so Chrome's own windows do not appear outside NeonNet.
- **Bookmark folders, bar, and HTML import/export:** organize bookmarks into nested folders on `neonnet://bookmarks`, toggle the **Bookmarks bar** under the address bar (`Ctrl+Shift+B`, `≡` > **Show bookmarks bar**, or **Settings > START**), and import/export standard Netscape Bookmark HTML files.
- **Network limiter:** cap download speed (in `KB/s` or `MB/s`) for all tabs or only background tabs from the Performance panel (`Ctrl+Shift+M`), applied via DevTools `Network.emulateNetworkConditions` and remembered across restarts.
- **Crash log:** unhandled exceptions, `SIGABRT`, and unexpected renderer terminations are recorded to `%LOCALAPPDATA%\NeonNet\crash.log` (rotated to `crash.prev.log` above 256 KB) with timestamp, NeonNet/Chromium/Windows versions, exception details, and stack frames.
- **New tab page idle optimization:** pauses the background grid CSS animation and clock timer whenever the tab is hidden (`visibilitychange`).
- Set as default browser. **Settings > DEFAULT BROWSER** has a **SET AS DEFAULT** button: it adds NeonNet to Windows' list of browsers (the URL handlers for http and https and the file handlers for .htm, .html, .shtml, .xht and .xhtml) and opens Windows' Default apps page, where you choose it. Windows 10 and 11 do not let a program choose itself, so the last step is yours. The settings page says whether NeonNet is already the default. The installer registers NeonNet in the same way. Links and .html files from other programs open in NeonNet (in the running window as a new tab).
- Installer: **CHANGE FOLDER** picks the folder to install into. A folder that already holds other things gets a `NeonNet` folder inside it, so that uninstalling never removes someone else's files. Running a newer installer by hand keeps the folder of the earlier install.
- Installer: **Install for all users** (asks for administrator rights through Windows' UAC prompt). It installs into `Program Files`, puts the shortcuts in the shared Start menu and desktop, and registers NeonNet for the whole computer. Uninstalling such a copy also asks for administrator rights. A copy for all users does not update itself (it lives where the user cannot write): it only reports new versions.
- Installer: **Choose NeonNet as my default browser when done** opens Windows' Default apps page after installing.

### Fixes
- Uninstalling no longer leaves the program folder behind when the final "NeonNet has been removed" message is read for more than a few seconds.

## [1.6.1] - 2026-11-13

### Fixes
- Closing the developer tools with their own X button no longer closes the whole browser. The button now closes only the developer tools (F12 did already).

## [1.6.0] - 2026-11-13

### Features
- Pin tabs: right-click a tab and choose **Pin tab**. A pinned tab sits at the left of the strip, is narrow (a pin and its number) and has no close button (Ctrl+W still closes it). Pinned tabs stay together at the left, and come back at the next start.
- Drag a tab to reorder it. The tab follows the mouse and the others make room. Pinned tabs move among the pinned ones, the others among the others.
- The tab right-click menu also has **Duplicate tab**, **Mute tab** (for a tab with sound), **Close other tabs** (pinned tabs stay) and **Close tab**.
- Developer tools (F12 or right-click > Inspect) open docked at the bottom of the NeonNet window, below the page, instead of in a separate window. They belong to the tab they inspect: another tab hides them, F12 again closes them. Window shortcuts pressed inside them (new tab, new incognito window, reopen tab, history, downloads, settings, next and previous tab, fullscreen) work as in the page instead of opening a Chromium window. The three-dot menu of the tools has a working **Dock side** (bottom, right, left, separate window) as in Chrome and Edge, and the choice is remembered; **Settings > DEVELOPER TOOLS** sets the same position. The device toolbar (phone and tablet sizes, Ctrl+Shift+M) works.
- Site information and permissions: a lock icon at the left of the address bar opens a panel with the connection state and, per site, Ask / Allow / Block for location, camera, microphone, notifications, clipboard and motion sensors. Answers to permission prompts are now remembered per site (in `sitepermissions.txt`, plain text; in memory only in an incognito window) and are listed in **neonnet://permissions**, where they can be changed or forgotten. A blocked permission is refused without a question.
- Smooth scrolling, built in (**Settings > SCROLLING**, on by default). The mouse wheel and the keyboard (arrows, space, page up and down, home, end) scroll with an easing animation, like the Smooth Scroll extension. The distance of a wheel step (short, normal, long) and the smoothness (snappy, smooth, very smooth) can be chosen, and a change applies to open pages at once. A touchpad, a page that handles the wheel itself, text fields and media controls are left alone.
- Network speed in the status bar, bottom left: download (cyan) and upload (pink), updated every second. It is the speed of the whole computer over Ethernet, Wi-Fi and mobile data, not of NeonNet alone. A switch is in **Settings > LOOK** (on by default).
- Certificate warning page. A site with a bad certificate (expired, wrong name, unknown authority ...) now opens a clear NeonNet warning with **GO BACK TO SAFETY** as the default. Under **ADVANCED** the site can be opened anyway, until NeonNet is closed.
- HTTPS-only mode (**Settings > SECURITY**, off by default). An `http://` address is opened over `https://` instead. If the site has no working secure version, a warning asks before plain http is used, for that site until NeonNet is closed. Addresses on this computer, on the local network, and IP addresses are left alone.
- Block trackers and ads (**Settings > SECURITY**, or **Block trackers and ads** in the `≡` menu; off by default). Requests that a page makes to an advertising or tracking site are cancelled, using a list of about 82 000 domains built from EasyList, EasyPrivacy and Peter Lowe's ad server list (`tools/make_blocklist.py` rebuilds it). The page itself, and a site's own requests, are never blocked. The settings page shows how many requests were blocked.
- Saved passwords. After you log in, NeonNet asks whether to save the password (SAVE, NEVER FOR THIS SITE, NOT NOW); clicking into a login field later offers the saved user names, and the password is filled in only after you click one. Passwords are encrypted with Windows DPAPI in `passwords.dat`. `neonnet://passwords` lists and deletes them (a password cannot be shown). A switch in **Settings > PASSWORDS** turns the offer off; incognito windows never save or fill. Chromium's own password manager and autofill (and their unthemed "save" bubbles) are turned off.
- Page dialogs and permission prompts are shown in the NeonNet theme instead of Chromium's own windows: a page's **alert**, **confirm** and **prompt** (with a text box), the **leave this site?** question (also for reload), and permission requests for camera, microphone, screen sharing, location, notifications, clipboard and the like. A permission prompt lists what the site wants, and **Enter blocks** (the safe answer). The answer is remembered for that site (see **Site information and permissions** above), so the site is not asked again. A page that asks from a background tab is brought to the front first; several dialogs are shown one after the other.
- Site icons on tabs, with a switch in **Settings > START > Site icons on tabs** (on by default). The icon comes from the page's own icon address and is fetched like any other image; only http(s) addresses are used.
- Restore the last session. **Settings > START > Continue where you left off** brings back all tabs of the last session at start-up. With it off (the default) NeonNet starts with the home page, and pinned tabs still come back. Restored tabs start asleep and load when you select them, so many tabs do not load at once. The tabs are written to `%LOCALAPPDATA%\NeonNet\session.txt` by NeonNet itself, a few seconds after every change, so a crash loses little. An incognito window never saves or restores tabs. Reopening a closed pinned tab (Ctrl+Shift+T) pins it again.

## [1.5.0] - 2026-11-12

### Features
- Performance panel (Ctrl+Shift+M, the `PERF` button, or **Performance panel** in the `≡` menu): a side panel docked to the right of the page. It shows the memory NeonNet uses (pages, browser, engine) and CPU, and lists every tab with its own memory and CPU, marking tabs that use a lot of CPU as HOT.
  - **Clean memory:** every page collects its garbage, then unused memory is handed back to Windows.
  - **Sleeping tabs:** put a tab, or all background tabs, to sleep. A sleeping tab frees its memory, stays in the tab strip (dimmed) and reloads when you select it.
  - **RAM limiter** (off, or 1 to 8 GB): above the limit, the background tab unused the longest is put to sleep.
  - **CPU limiter:** tabs you are not looking at keep running, but with low priority and in Windows' power-saving mode.
  - **Protected tabs:** a tab is not put to sleep on its own while it plays sound, while a text field on it holds text you typed, or when its site is on your **kept awake** list (the lock on a tab). "Sleep background tabs" and the RAM limiter skip these tabs and say so.
- Sound indicator and mute: a tab that plays sound shows a speaker in the tab strip. Click it to mute the tab (the speaker is then crossed out); the panel has the same button. A muted tab stays muted when it sleeps and wakes.

## [1.4.0] - 2026-11-12

### Features
- Clear browsing data, in a new **PRIVACY** section of the settings page. Choose a period (last hour, 24 hours, 7 days, 4 weeks, all time) and whether to clear cookies and site data, the cache and the browsing history, in any combination. History entries are removed by the time of the visit. Cookies are removed by the time they were created. Site data (local storage, offline data) is cleared for the sites that lost a cookie, the sites in your history for that period, and the pages open now. The cache is always cleared completely. In an incognito window it clears the incognito session. The history page's **CLEAR ALL** button is replaced by a **CLEAR BROWSING DATA** link to this section (with only the history ticked), so there is one place to clear things.
- The right-click menu is drawn in the NeonNet theme (the same look as the `≡` menu, with a green frame in an incognito window) instead of the native Windows menu. It shows shortcuts, dims unavailable items, and works with the keyboard (arrows, Enter, Esc).
- New right-click items: **Open link in incognito window**, **Open image in new tab**, **View page source** (in a NeonNet tab) and, for selected text, **Search** with your chosen search engine. Chromium's own versions of these opened stray Chromium windows, and its Cast, QR code and "send to your devices" items, spell-check language submenus and settings links are no longer shown.
- Incognito window (Ctrl+Shift+N, or **New incognito window** in the `≡` menu). It is a separate window with a green frame and an INCOGNITO badge, and its own in-memory profile: cookies, cache, local storage and sign-ins are not written to disk and are gone when the window closes. No history is recorded, and bookmarks are shown but cannot be changed. Downloaded files are kept as usual. Several incognito tabs share one session, and the normal window is not affected. Automatic updates are handled by the normal window.

## [1.3.0] - 2026-11-12

### Features
- Videos NeonNet cannot play (H.264 / AAC, such as most `.mp4` and `.mov` files) can be opened in your own media player. A direct link to such a file asks whether to open it in the system player, save it, or do nothing; on a page, clicking play on a video that cannot be played opens it in the system player (also videos that only load when played, such as `preload="none"`; the built-in play button sends no click event to the page, so the play event is used), and right-clicking a video adds **Open in system player**. The player gets a temporary copy, which NeonNet deletes once the player has closed it. NeonNet does not include or install any player or codec.
- A warning in the status bar when a site asks for DRM (Widevine, PlayReady, FairPlay), which NeonNet does not have, and when a video on a page fails because its format is not supported.

## [1.2.0] - 2026-11-12

### Features
- Downloads page (Ctrl+J, the `≡` menu, or the new tab page): every download with progress, speed and source; cancel, open and show in folder; search; remove rows or clear the list. The list is kept between runs. Programs and scripts cannot be opened from the page.
- Chromium's own download pop-up is turned off, because the downloads page replaces it.
- Address bar suggestions: bookmarks and history matches appear as you type (arrow keys, Enter, click, Esc), ranked by how well they match, how often and how recently you visited them, with inline completion of the best match. Nothing you type is sent anywhere for this.
- Settings page (Ctrl+, , the `≡` menu, or the new tab page): search engine (Google, DuckDuckGo, Bing, Brave or Ecosia), home page, whether to ask where to save each download (otherwise files go to the Downloads folder), scanlines and automatic updates.
- The home button and start-up use the home page from the settings.
- NeonNet's own pages show and accept short addresses in the address bar and on the command line: `neonnet://settings`, `neonnet://history`, `neonnet://bookmarks`, `neonnet://downloads`.
- An unknown NeonNet page shows a themed 404 page, and the tab is titled NOT FOUND.

### Fixes
- Zooming a NeonNet page (new tab, history, bookmarks, downloads) no longer zooms the toolbar. Chromium keeps zoom per site, and the toolbar shared one with those pages, so it shrank or was cut off. The toolbar now has its own address (chrome.neonnet.ui).
- NeonNet asks Windows for per-monitor DPI awareness itself, instead of relying on the engine to do it.
- The white link-address bubble and the zoom bubble from Chromium are turned off: NeonNet already shows both in its own status bar, so they appeared twice.
- The `≡` menu could open far to the left of its button on some screens. It is now placed from the right edge of the window, so a wrong screen-scale value can no longer move it by hundreds of pixels.

## [1.1.3] - 2026-11-12

### Fixes
- The loading bar animation now runs only while a page loads. It used to run all the time, using about 14% of a CPU core and some GPU even when idle.

## [1.1.2] - 2026-11-12

### Changes
- Version bump to test the automatic update from 1.1.1. No functional changes.

## [1.1.1] - 2026-11-12

### Fixes
- NeonNet no longer crashes when it is closed. The window was destroyed from inside the browser engine's close callback; it is now destroyed right after the callback returns.
- Automatic updates now install. The crash on close stopped the update installer from ever starting, and the installer is now also started before the engine shuts down.

## [1.1.0] - 2026-11-12

### Features
- Find in page: Ctrl+F opens a find bar with a match counter, next/previous (Enter, Shift+Enter, F3, Ctrl+G) and a match-case switch.
- Reopen closed tabs with Ctrl+Shift+T, at their old position, up to 25 tabs back.
- Bookmarks: the `☆` star in the address bar and Ctrl+D, a bookmarks page (Ctrl+Shift+O) with search, edit and delete, and the newest bookmarks on the new tab page.
- History: visits are kept for 90 days, with a history page (Ctrl+H) that can search, remove single visits or clear everything.
- New menu items for all of the above.
- The `≡` menu is drawn in the NeonNet theme (clipped corners, neon colors, scanlines) instead of the Windows menu style, and works with the arrow keys.

### Security
- NeonNet's own pages can no longer be loaded inside a frame by other sites.

## [1.0.0] - 2026-11-11

First release.

### Features
- Windows browser with a bundled Chromium 156 engine (through Chromium Embedded Framework 156.0.28), with the sandbox enabled.
- Synthwave / cyber-HUD theme: clipped-corner window frame, status bar, numbered tab strip, and a scanline effect that can be turned off.
- New tab page with a sunset, an animated grid, a search box and six quick links.
- "SIGNAL LOST" error page with a RETRY button, also used when a renderer crashes.
- Tabs; popups open as tabs (OAuth sign-ins keep working); "Open link in new tab"; middle-click to close a tab.
- Chrome-style keyboard shortcuts, the `≡` menu, zoom, print, fullscreen, downloads with a save dialog, and developer tools.
- Single window: starting NeonNet again with a URL adds a tab to the running window.
- Window position and the scanline setting are remembered.
- Per-user installer without admin rights, Start menu and desktop shortcuts, and uninstall from Settings > Apps (browsing data optionally removed too).
- Automatic updates from GitHub releases: background download, SHA-256 check, silent install when NeonNet closes, "Restart to update" in the menu, and an on/off switch.

### Known limitations
- No Widevine DRM, no extensions (extensions registered by other software are blocked), no find-in-page.
- Session cookies are not kept after the browser closes.
- Chromium processes take a few seconds to exit after the window closes.
