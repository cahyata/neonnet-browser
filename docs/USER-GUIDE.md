# User guide

## Installing

1. Run `NeonNet-Setup.exe`.
2. Choose the options before installing:
   - **Change folder:** where NeonNet goes. The default is `%LOCALAPPDATA%\Programs\NeonNet`. If you pick a folder that already holds other things, NeonNet goes into a `NeonNet` folder inside it.
   - **Create desktop shortcut:** adds a shortcut to the desktop.
   - **Install for all users:** installs for everyone who uses this computer, in `Program Files`. Windows asks for administrator permission.
   - **Choose NeonNet as my default browser when done:** opens Windows' Default apps page after installing (see [Default browser](#default-browser)).
   - **Launch NeonNet when done:** opens NeonNet right after installing.
3. Click **INSTALL**. Unpacking the Chromium runtime takes about 10–30 seconds.
4. When **INSTALL COMPLETE** appears, click **LAUNCH** or **FINISH**.

Good to know:
- By default NeonNet is installed for the current Windows account only, so no admin rights are needed. An install for all users needs them, and does not update itself: it only tells you that a new version exists (run the new installer to update it).
- It needs about 450 MB of disk space.
- If NeonNet is running, the installer asks you to close it first.
- Later versions install themselves (see [Updates](#updates)). You can also run a newer installer by hand: it shows the folder and kind of install you chose before, files are replaced and your browsing data is kept.

Windows SmartScreen may warn that the app is unrecognized, because the installer is not signed with a code signing certificate. Click **More info**, then **Run anyway**, if you trust where the file came from.

## Default browser

**Settings > DEFAULT BROWSER > SET AS DEFAULT** makes links from other programs (a link in a chat or a document, an `.html` file) open in NeonNet. NeonNet adds itself to Windows' list of browsers and opens Windows' **Default apps** page; there, search for **NeonNet** and choose it for `http`, `https` and the `.html` file types (or pick it in the list under "Set defaults for applications"). Windows does not let a program make itself the default, so this last step is yours. When NeonNet is already running, a link opens in it as a new tab.

The installer adds NeonNet to the list too, so the button is only needed for a copy that was not installed (for example one started from another folder: it is registered at the place it runs from). Uninstalling NeonNet removes its entries.

## The window

| Part | What it does |
|---|---|
| Top row | Logo, workspace switcher (`MAIN`, `+`), tab strip (each tab shows its site's icon: a globe until it loads or when the site has none, and a pink N on NeonNet's own pages), `+` button, the `▾` button that opens **Tab search**, and the minimize, maximize and close buttons. A workspace is a group of tabs; Alt+1 … Alt+9 switch between them |
| Navigation row | the sidebar icon (Social Dock), `[◀]` back, `[▶]` forward, `[⟳]` reload (`[✕]` stop while loading), `[⌂]` home, the globe icon (proxy tunnel, with a small dot while it is on), address bar (lock icon, `DARK` exception toggle, `READ` Reader Mode, clickable zoom badge when not `100%`, the NeonNet logo with a blocked-count badge for Shield: Ad & Tracker Blocker, `☆` bookmark star), the terminal-prompt icon (Command Palette), the gauge icon (Performance panel), `⬇` Downloads popover, the puzzle icon (Extensions), and `≡` menu. Press Enter in the address bar to open what you typed; there is no GO button |
| Find bar | Shown under the navigation row while you search the page (see [Find in page](#find-in-page)) |
| Thin line under the address bar | Animated pink-cyan bar while a page is loading |
| Status bar | Left: download and upload speed of the computer, then the status (LINK STABLE, LOADING..., SIGNAL LOST, the hovered link address, or download progress). Right: zoom (when not 100%), SCAN ON and the clock |

Pointing at a button or link on NeonNet's pages and toolbar shows its name in a small neon box after a moment, in the theme's colours and the interface language.

Moving and resizing:
- **Move:** drag an empty part of the tab row, or the status bar.
- **Maximize:** double-click an empty part of the tab row.
- **Resize:** drag a window edge or corner.

## Side tabs

To stand the tabs on the left edge instead of the top, open **Settings > LOOK > TOOLBAR** and set **Tab layout** to `SIDE`, or right-click the tab strip and choose **Move tabs to the side**. The tab strip becomes a 240 DIP column on the left (drag its right edge to resize from 160 to 400 DIP, or double-click the edge to reset), and the navigation buttons, address bar, extension icons and `≡` menu move up into the window title bar beside minimize, maximize and close, so the browser saves a row. `TOP` (or **Move tabs to the top**) brings back the tab row.

- **Collapse side tab strip:** shows the strip as a 48 DIP column of site icons instead of the full width (also via the `«`/`»` button at the top of the strip).
- **Auto-collapse side tab strip:** on by default. Keeps the strip narrow and opens it over the page while the pointer is on it, without moving the page.
- **Address bar width:** `FULL` stretches the address bar across the toolbar; `SHORT` keeps it at most 560 DIP, centered, and the free space beside it moves the window (also switchable by right-clicking the empty space of the address bar).

The command palette's **Tabs: Move to the Side / Top** and **Tabs: Collapse or Expand Side Tab Strip** do the same, and both commands can be given a shortcut under Settings → Keybindings.

## Address bar

| You type | What happens |
|---|---|
| A full address (`https://...`) | Opened as is |
| A domain (`github.com`, `wikipedia.org/wiki/Neon`) | Opened with `https://` |
| `localhost:3000` or an IP address | Opened with `http://` |
| `neonnet://settings` (also `history`, `bookmarks`, `downloads`) | One of NeonNet's own pages. The address bar shows this short form on those pages. |
| Anything else (`weather tokyo`) | Searched with your search engine (Google until you change it, see [Search engine](#search-engine)) |

Press Esc to cancel typing and restore the current page's address.

### Suggestions

While you type, a list opens under the address bar with matching bookmarks (`★`) and pages from your history (`⏱`), best match first. The first row is always what Enter does with the text as typed (open it, or search for it).

- **Up / Down:** move through the list. The address bar shows the chosen address; Enter opens it. Going up past the first entry brings back what you typed.
- **Click** a row to open it.
- **Switch to tab:** when what you typed matches a tab that is already open (two letters or more, in its title or address), up to three such tabs (not the one you are on, and not a new tab page) are listed under the first row, each with a **Switch to tab →** button. Click one to go to that tab instead of opening the page again.
- **Esc:** closes the list and keeps your text. Esc again restores the page's address.
- **Inline completion:** when the best match is a secure address that starts with what you typed, the rest is filled in and selected (`git` becomes `git`**`hub.com`**). Press Enter to accept it, or keep typing or press Backspace to ignore it.

Matches must contain every word you typed, in the address or the title. Pages you visit often, recently, or have bookmarked rank higher. Suggestions come only from your own bookmarks and history on this computer; nothing you type is sent to a server for them. Text you submit as a search goes to your search engine, as before.

## Command palette

Ctrl+K opens a box in the middle of the window, over a dimmed page. Type to find a tab, a command, a bookmark, a page from your history, a setting, a search engine or a proxy profile, and Enter runs the chosen row. On the history, bookmarks, downloads, passwords, permissions, extensions and settings pages Ctrl+K goes to the page's own search box, so open the palette there with Ctrl+Shift+K. The shortcut can be changed under **Settings > Keybindings**.

- **Where to look:** start with `@` to see open tabs only (across workspaces), or with `>` to see commands only.
- **Headings:** results sit under small headings: **Open tabs**, **Workspaces**, **Commands**, **Downloads**, **Bookmarks**, **History** and **Search**. Once you type two letters, your downloads are listed too (Enter opens the file, or shows it in its folder when it cannot be opened from here).
- **Recent:** with nothing typed, the last five commands you ran from the palette come first.
- **Tab rows:** a tab row shows the site's icon. Tabs with the same address are one row with a count (`x2`), and Enter goes to the one that is active, else the first. A sleeping tab has a moon. The letters you typed are in the accent colour.
- **Keys:** `↑` and `↓` move, **Alt+1** to **Alt+9** run the row with that number (the numbers show while Alt is held), **Ctrl+W** closes the tab of a tab row and keeps the palette open, **Ctrl+Enter** opens a web, bookmark or history row in a new tab, and Esc or a click outside closes the palette.

## Performance panel & Battery Saver

Ctrl+Shift+M or the gauge icon opens a panel on the right side of the window; the page gets narrower. Press the same keys, or `✕` in the panel, to close it. While it is closed it uses no memory itself.

- **Memory, CPU & Sparklines:** KPI cards with live 24-sample SVG sparklines and a segmented breakdown across **Pages**, **App**, and **Engine**. Tabs above 20% CPU are marked **HOT**.
- **Battery Saver:** shows live Windows battery percentage and AC status, with manual `ON/OFF` and `Auto <=25%`. When active, it throttles background tabs to EcoQoS and puts tabs idle for over 3 minutes to sleep.
- **Tabs:** each tab with its memory and CPU, largest first. A tab using at least 20% of the CPU is marked **HOT** and listed on top. A tab that shares a process with another one shows the shared figure with a `~`. Hover a row for the speaker (mute), the lock (keep this site awake), the moon (put to sleep) and the cross (close). Small tags show why a tab is protected: **SOUND**, **TYPING**, **AWAKE**.
- **Clean memory:** each page collects its garbage, then NeonNet asks Windows to take back memory it no longer needs. The number drops at once, and rises again as pages are used: it helps most when another program needs the RAM. Putting tabs to sleep frees much more.
- **Sleep background tabs / sleeping tabs:** a sleeping tab is closed to free its memory. It stays in the tab strip, dimmed and in italics, and loads again, at the same address, when you select it. What you had typed into a page, or a video playing in it, is lost when it goes to sleep, so tabs that have either are protected (see below). The tab you are looking at never sleeps.
- **Tabs that stay awake:** "Sleep background tabs" and the RAM limiter skip a tab that **plays sound**, one with **typed text** in a text field, text area or editable area (the check runs half a second after you stop typing, and the tab is free again once the field is empty or the page changes), and any tab of a site on the **kept awake** list. Put a site on the list with the lock on one of its tabs; it is shown under **KEPT AWAKE** in the panel, where `✕` takes it off. A notice in the status bar tells how many tabs were kept awake. You can still put a protected tab to sleep yourself with its moon button.
- **RAM limiter:** off, or 1, 2, 3, 4, 6 or 8 GB. While everything NeonNet uses is above the limit, the background tab unused the longest is put to sleep, one every few seconds, until the total is under the limit or only the current tab is left. A notice in the status bar says which tab it was. A tab that is loading is skipped.
- **CPU limiter:** background tabs keep working (a download, a chat, a build log), but with low priority and in Windows' power-saving mode, so they take less CPU and give way to what you are using. The selected tab always runs normally.
- **Network limiter:** cap the download speed (off, or in `KB/s` / `MB/s`) for **All tabs** or **Background tabs** only. Useful for keeping downloads or background streams from saturating your connection.

The limiters are remembered between runs and work with the panel closed. Windows' own "efficiency mode" needs Windows 10 version 1709 or later; without it only the lower priority applies.

## Sound and mute

A tab that is playing sound shows a speaker next to its number in the tab strip. Click the speaker to mute the tab: it turns into a crossed-out speaker that stays until you click it again, and the tab stays muted even when it goes to sleep and wakes up. The same button is in the performance panel.

Sound is detected from audio and video elements on the page that are playing, not muted and really producing audio, within a second or two. Sound made only through the Web Audio API (some games and synthesizers) is not detected, so such a tab shows no speaker, but muting still works on it.

## Keyboard shortcuts

| Keys | Action |
|---|---|
| Ctrl+K | Command palette, see [Command palette](#command-palette). Ctrl+Shift+K also opens it, and is the key to use on the list pages, where Ctrl+K goes to their search box |
| Ctrl+Alt+S | Toggle Split View (2 tabs side-by-side) |
| Ctrl+Alt+Left / Right | Focus left / right pane in Split View |
| Ctrl+Alt+R | Toggle Reader Mode (clean article view) |
| Ctrl+Alt+W | Toggle Social Dock (WhatsApp, Instagram, Discord) |
| Ctrl+Shift+M | Performance & Battery Saver panel |
| Ctrl+T | New tab |
| Ctrl+W or Ctrl+F4 | Close tab |
| Ctrl+Shift+T | Reopen the last closed tab |
| Ctrl+Shift+N | New incognito window (in an incognito window: a new tab) |
| Ctrl+F | Find in page |
| F3, Ctrl+G / Shift+F3, Ctrl+Shift+G | Next / previous match |
| Ctrl+D | Bookmark the page, or remove its bookmark |
| Ctrl+Shift+O | Bookmarks |
| Ctrl+Shift+B | Show or hide the bookmarks bar |
| Ctrl+H | History |
| Ctrl+J | Downloads |
| Ctrl+Shift+E | Extensions |
| Ctrl+, | Settings |
| Ctrl+Tab / Ctrl+Shift+Tab | Next / previous tab |
| Ctrl+Shift+A | **Tab search**: list the tabs of this workspace (the `▾` button beside `+` does the same) with the search box focused. Type to filter by title or address, ↑/↓ to choose, Enter to switch, Esc to close. Rebind it under Settings → Keybindings |
| Ctrl+1 … Ctrl+8 | Go to tab 1–8 |
| Ctrl+9 | Go to the last tab |
| Ctrl+L, F6 | Focus the address bar |
| F5, Ctrl+R | Reload |
| Alt+Left / Alt+Right | Back / forward |
| Alt+Home | Home page (the new tab page unless you set another) |
| Ctrl+= / Ctrl+- / Ctrl+0 | Zoom in / zoom out / reset zoom |
| Ctrl+P | Print |
| F1 | User guide (opens online documentation) |
| F7 | Caret browsing |
| F11 | Fullscreen (Esc to leave) |
| F12 | Developer tools (docked in the window, press again to close; choose the position in the tools' three-dot menu > Dock side, or in Settings > DEVELOPER TOOLS) |
| Middle-click a tab | Close that tab |

**Settings > KEYBINDINGS** changes these shortcuts. Two commands cannot share the same keys, and Ctrl+C, Ctrl+X, Ctrl+V, Ctrl+A, Ctrl+Z and Ctrl+Y are refused, because web pages need them to copy, cut, paste, select all, undo and redo.

## The `≡` menu

An update entry (**Restart to update** or **Download**) at the top when a newer version is ready, then new tab, new incognito window, reopen closed tab, command palette, passwords, bookmarks, history (off in an incognito window), downloads, **Extensions**, zoom in, zoom out, reset zoom, find in page, reader mode (dimmed when the page has no reader view), print, split view, fullscreen, scanlines on/off, developer tools, settings, the user guide, **About NeonNet** (Chromium version and the shortcut list), and **Exit**.

Use the mouse, or the arrow keys and Enter; typing an item's first letter jumps to it. On a short screen the menu scrolls with the mouse wheel, Page Up and Page Down, or the arrow keys. Esc, a click outside the menu, or another click on `≡` closes it.

## Right-click on a page

The menu is drawn in the NeonNet theme, like the `≡` menu: arrows and Enter, or the mouse; Esc or a click elsewhere closes it. It holds the usual commands for what you clicked (back, reload, save, print, copy, paste, select all and so on), plus:
- **Open link in new tab** and **Open link in incognito window:** shown when you right-click a link.
- **Open image in new tab:** shown when you right-click an image.
- **Search <engine> for "...":** shown when text is selected. It uses the search engine from Settings.
- **Copy clean link:** shown on a link. Copies its address without tracking parameters.
- **View page source:** shown when you right-click empty page space; opens in a new tab.
- **Open in system player:** shown when you right-click a video or audio player on a page. See [Videos NeonNet cannot play](#videos-neonnet-cannot-play).
- **Inspect:** opens the developer tools at the clicked element.

## Videos NeonNet cannot play

MP4 video and audio (H.264 and AAC), WebM (VP9, AV1, Opus) and MP3 play in NeonNet. Other formats, such as AVI, WMV and FLV, do not.

- **A link straight to a video file:** NeonNet asks what to do. **Yes** opens it in your media player (VLC, mpv, Windows' own player, whatever is set for that file type), **No** saves it, **Cancel** does nothing.
- **A video inside a page that fails:** the status bar shows `VIDEO FORMAT NOT SUPPORTED`. Click play on the video and it opens in your media player (a right-click and **Open in system player** does the same).
- **Temporary copy:** the player gets a copy in `%LOCALAPPDATA%\NeonNet\Temp\media`. NeonNet deletes it about two minutes after opening it, once no program holds it open: a player that is still showing the video keeps the file locked, so it stays until you close it. Anything left over is removed the next time NeonNet starts. If no program can open the file, it is moved to your Downloads folder instead.
- **Files you download on purpose** (a Download button, or a server that marks the file as an attachment) are saved as usual, without a question.
- **DRM:** when a site asks for DRM (Widevine and similar), the status bar shows `THIS SITE NEEDS DRM`. Protected video cannot be opened in a player either; it only exists encrypted.

## Incognito window

Ctrl+Shift+N, or **New incognito window** in the `≡` menu, opens a second NeonNet window with a green frame and an INCOGNITO badge.

- **Not saved:** cookies, cache, local storage and sign-ins live in memory only, so you are signed out of everything and nothing is left when the window closes. No browsing history is recorded.
- **Kept:** files you download stay on disk (the downloads page lists them until the window closes). Most settings you change there, such as HTTPS-only mode or the ad blocker, are saved and shared with the normal window. The search engine, interface language, light or dark theme, accent colours, the quick start tips and the proxy switch apply to the incognito window only. Search engines, keyboard shortcuts and proxy profiles cannot be edited there.
- **Site exceptions** (Shield, keep awake, Force Dark, third-party cookies) made in an incognito window apply to it only and are never saved.
- **Bookmarks** are shown, so the address bar and new tab page still suggest them, but they cannot be added, changed or removed from an incognito window. The history menu entry is turned off.
- **Several incognito tabs share one session.** Pressing Ctrl+Shift+N again, or starting NeonNet with the incognito option while it is open, adds a tab to the open incognito window. The normal window and its cookies are never touched, and the two do not see each other's sign-ins.
- **Updates** are checked by the normal window only.
- **What it does not do:** websites, your network and your internet provider can still see what you visit.

## Find in page

Ctrl+F opens the find bar under the address bar. Matches are highlighted as you type, and the counter shows which match is selected (`3/17`, or `0/0` in pink when nothing matches).

- **Enter** or `[▼]`: next match. **Shift+Enter** or `[▲]`: previous match.
- **Aa:** match upper and lower case exactly.
- **Esc** or `[✕]`: close the bar.

The find bar belongs to the tab it was opened in and closes when you switch to another tab. Ctrl+F or F3 brings it back with the last search.

## Smooth scrolling

The mouse wheel and the keyboard scroll with an animation instead of jumping: each wheel step glides to its place, and fast turning adds up. It works for arrow keys, space and Shift+space, page up and down, home and end as well. **Settings > SCROLLING** has the switch, the **scroll distance** (short, normal or long: how far one wheel step moves the page) and the **smoothness** (snappy, smooth or very smooth: how long the glide takes). A change applies to the pages that are open, no reload needed.

It stays out of the way where it would do harm: a touchpad (smooth already, with its own momentum), a page that handles the wheel itself (maps, editors), text fields, video and audio controls, and scrolling with Ctrl, Shift or Alt held (zoom and sideways scrolling). Only normal web pages are smoothed; NeonNet's own pages scroll as usual.

## Site information and permissions

The lock icon at the left of the address bar opens a panel for the page you are on. It says whether the connection is secure (https), not secure (http) or opened despite a certificate warning, and lists what the site may use: **location, camera, microphone, notifications, clipboard and motion sensors**. For each one choose **ASK** (NeonNet asks when the site wants it), **ALLOW** or **BLOCK**. **RESET THIS SITE** forgets all choices for the site; **ALL SITES** opens the full list at `neonnet://permissions`, also reachable from **Settings > SITE PERMISSIONS**.

When a site asks for something, the answer you give is remembered for that site. A change reaches a page that is already open when you reload it. Incognito windows keep answers in memory until the window closes.

## Network speed

The bottom left of the status bar shows the download speed (cyan, `▼`) and upload speed (pink, `▲`), in B/s, KB/s or MB/s, updated every second. It is the traffic of the whole computer on its Ethernet, Wi-Fi and mobile data adapters together, so a download in another program shows up too. Virtual adapters (VMware, VirtualBox, Hyper-V, VPN tunnels) are left out so nothing is counted twice. Switch it off in **Settings > LOOK > Network speed in the status bar**.

## Certificate warnings and HTTPS-only mode

When a site shows a certificate NeonNet cannot trust (expired, made for another name, issued by an unknown authority ...), the page is not loaded. A warning explains the problem. **GO BACK TO SAFETY** is the default button. **ADVANCED** shows the reason and a button to open the site anyway. That choice lasts for that site until NeonNet is closed, and nothing is saved. Anything you type into such a site can be read by an attacker.

**HTTPS-only mode** (Settings > SECURITY, off by default) opens every `http://` address over `https://`. If the secure address fails, a warning says the site is not secure, with **GO BACK TO SAFETY** as the default and a button to continue over plain http for that site until NeonNet is closed. Addresses on this computer or the local network (`localhost`, `*.local`, IP addresses and one-word names) are never changed.

## Blocking trackers and ads (Shield)

Click the NeonNet logo (the **Shield** button) at the right end of the address bar (or configure it in **Settings > SECURITY**) to toggle **Block Ads** (including built-in YouTube ad skipping) and **Block Trackers** independently. Both are on by default and use the EasyList, EasyPrivacy, and Peter Lowe lists (~82,000 domains) while keeping first-party requests intact. You can disable either blocker per site directly from the Shield popup, and inspect the **List of blocked trackers** on the current page. An exception covers the whole site, subdomains included; an IP address counts as a site of its own. **Settings > SECURITY** lists the exceptions and removes them.

## Tracking protection

In **Settings > SECURITY**:

- **Strip tracking parameters from URLs** (on by default): parameters such as `utm_*`, `fbclid`, `gclid` and `igshid` are removed when you open an address. A site where you turned the tracker blocker off keeps them. **Copy clean link** (right-click a link) and **Copy clean page URL** (command palette) copy an address without them.
- **Block third-party cookies** (off by default): cookies from other sites than the one you are on are blocked, while signing in to that site keeps working. For embedded sign-in or payment frames, add a host under **Third-party cookie site exceptions**. It covers exactly the host you type.
- **Strict cross-site Referrer** (off by default): another site is told only the address of the site you came from (`https://example.com/`), not the page or its query.

## DNS-over-HTTPS

**Settings > SECURITY > DNS-over-HTTPS** encrypts the lookup of host names. **Automatic** (default) uses it when your DNS server offers it, **Secure** always uses the provider you choose (Cloudflare, Google, Quad9, AdGuard, OpenDNS or your own `https://` template), and **Off** uses plain DNS.

## Proxy tunnel

The globe icon in the navigation row (a small dot on it shows when it is on) routes NeonNet's own traffic through a SOCKS5, HTTPS or HTTP proxy; other programs are not affected. Add server profiles in **Settings > PROXY TUNNEL** (proxy passwords are encrypted with Windows DPAPI). NeonNet first checks that the server can be reached, so a dead proxy does not cut your connection. **Prevent WebRTC IP leaks** stops WebRTC from going around the tunnel while it is on.

A **user name and password** in a profile are sent to an HTTP or HTTPS proxy server when it asks for them. With a wrong one, pages show SIGNAL LOST: correct it in the settings and reload. SOCKS5 servers that require a login do not work, because the browser engine has no way to log in to them.

## Theme and language

- **Light or dark:** **Settings > LANGUAGE, THEME & ACCENT > UI theme mode**, or **Theme: Switch to Light / Dark Mode** in the command palette, switches between Dark Synthwave and Light Cyber Paper. The `SIGNAL LOST` error page and warning pages follow your chosen theme and accent too.
- **Accent:** pick a neon preset or your own two colours in the same section.
- **Interface language:** English or Bahasa Indonesia, also switchable from the quick start tips on the new tab page. The history, bookmarks, downloads (including the toolbar popover), passwords, permissions, extensions, settings, new tab and error pages are translated. The toolbar is partly translated; menus, the command palette, notices, dialogs (including the crash alert), the performance panel, warning pages, shortcut names and most error messages are in English.

## Accessibility

In **Settings > ACCESSIBILITY**:

- **Screen reader / UI Automation support:** makes web pages and the toolbar readable by NVDA and Windows Narrator. Off by default.
- **Reduced motion:** turns off scanlines, animations, fades and smooth scrolling motion. It follows the Windows animation setting until you choose yourself.
- **High contrast:** stronger text and border contrast, no scanlines or shadows, and easily told apart accents. It follows Windows' high contrast setting until you choose yourself.
- **Minimum font size:** 12 to 20 px for web pages opened afterwards.

### NeonNet's own pages

NeonNet's own pages (history, bookmarks, downloads, passwords, permissions, extensions, settings, the new tab page, the performance panel and the warning and SIGNAL LOST pages) are written for the keyboard and for screen readers whatever these settings are:

- Buttons say what they act on (**DELETE** reads with the site or file it removes), switches and choices announce their state, and a failed request shows a message with **RETRY** instead of an empty list.
- A list that refreshes, such as the downloads page, keeps the keyboard focus where it was. Dialogs keep **Tab** inside and give the focus back when they close.
- Buttons that show only on hover stay visible on a touch screen, and are 32 px tall.
- An action that cannot be undone asks for a second click: **FORGET SITE**, **DELETE ALL SAVED PASSWORDS**, cancelling a download on the downloads page, **RESET ALL TO DEFAULTS**, and closing a tab from the performance panel. Removing a speed dial on the new tab page offers **UNDO** for five seconds.

## Quick start tips

A card on the new tab page shows the main shortcuts. Dismiss it with **DISMISS**; **Settings > START > Show Quick Start Tips on New Tab** brings it back.

## Split View, Reader Mode & Social Dock

- **Split View (`Ctrl+Alt+S`):** View 2 tabs side-by-side or stacked top/bottom in one combined tab-strip pill with a draggable center divider (minimum 320 DIP wide side-by-side, 160 DIP tall stacked; double-click to reset 50/50). Hovering the divider reveals buttons to swap panes, rotate layout (side-by-side / stacked; the command palette has it as **Rotate Split View Layout**), close the active pane, or exit Split View; the active pane is marked with an accent edge while the inactive pane dims slightly. You can also drag a tab to the left, right, top, or bottom edge of the page area to start Split View, or drop onto a pane while Split View is active to replace that pane (press `Esc` to cancel). Also available from a tab's right-click menu (**Split with active tab**, **Swap split panes**, **Exit split view**) and the `≡` menu. Switching to another tab or opening a new one keeps Split View waiting in the tab strip: click either half of the pill to bring both panes back. Closing or moving one of the split tabs to another workspace, or switching workspace, exits Split View.
- **Reader Mode (`Ctrl+Alt+R` / `READ` in address bar):** Strips ads, sidebars, and navigation into an isolated clean reading view with reading-time estimate, `A-`/`A+` font sizing, font family switcher (`SANS`/`SERIF`/`MONO`), and 4 themes (`NEON`, `DARK`, `SEPIA`, `LIGHT`). Default appearance can be set in **Settings**.
- **Social Dock (`Ctrl+Alt+W` / the sidebar icon at the left of the navigation row):** Opens a resizable left side dock for **WhatsApp**, **Instagram**, and **Discord** with unread indicators, reload, and per-app mute. External links clicked inside the dock open in the main browser.

## Extensions

Open `≡` > **Extensions**, press `Ctrl+Shift+E`, click **Manage extensions** at the bottom of the toolbar puzzle menu, or go to `neonnet://extensions` (also linked from **Settings > EXTENSIONS**).

### Chrome Web Store extensions

- **Installing:** Visit the Chrome Web Store (**Get extensions** on `neonnet://extensions`) and click **Add to Chrome**. A status bar notice confirms when the extension is added.
- **Toolbar puzzle button:** Lists your installed browser extensions. Click one to open its popup as a panel over the current page (closes on a click outside, Esc, or switching tabs). Click **Manage extensions** at the bottom to open `neonnet://extensions`.
- **Managing (`neonnet://extensions`):** Lists installed extensions with their icon, version and status. Click **Details** to inspect its source, ID, manifest, version, homepage, permissions (**What it can do**), website access (**Websites it can reach**), and date added, or to **Turn on** / **Turn off** the extension. Click **Options** to open its options page in a tab, or **Manage** (or **Remove in Chromium** inside Details) to open Chromium's extensions page where it can be removed.
- **What stays excluded:** System-registered external extensions (such as Internet Download Manager), Chromium's built-in "Gemini in Chrome", and incognito windows stay out of this.

### Userscripts (`.user.js`)

- **Built-in engine:** NeonNet also runs `.user.js` userscripts (compatible with Tampermonkey, Violentmonkey and Greasy Fork). Import or drag-and-drop `.user.js` files onto `neonnet://extensions`, write scripts in the inline editor, or toggle them on/off.
- **Supported headers and APIs:** `@name`, `@namespace`, `@version`, `@author`, `@description`, `@match`, `@include`, `@exclude`, `@run-at` (`document-start`, `document-end`, `document-idle`), `GM_addStyle`, `GM_getValue`, `GM_setValue`, `GM_deleteValue`, `GM_listValues`, `GM_openInTab`, `GM_info`, `unsafeWindow`, and the Promise-based `GM.*` equivalents. Scripts only run on normal `http://` and `https://` web pages (never on NeonNet's internal pages).
- **Incognito windows:** Existing enabled userscripts continue to run on sites, while adding, editing, toggling, or deleting scripts is disabled in incognito mode.

## Saved passwords

After you send a login form, and the page that follows no longer asks for a password, NeonNet asks **Save password?** with **SAVE**, **NEVER FOR THIS SITE** and **NOT NOW** (the question says **UPDATE** when the user name is already saved with another password). Later, click into the user name or password field of that site: a small list of saved user names opens under the field. Click one and the user name and password are filled in. NeonNet never fills a password without that click, and only for the exact site (address and port) it was saved for.

Passwords are stored in `%LOCALAPPDATA%\NeonNet\passwords.dat`, encrypted with Windows DPAPI: only your Windows account on this computer can read them, so copying the file elsewhere is of no use. `neonnet://passwords` (or **MANAGE** in the settings) lists the sites and user names, deletes one or all, and shows the sites you chose **NEVER** for. It cannot show a password. **Settings > PASSWORDS > Offer to save passwords** turns the question off; saved passwords can still be filled. An incognito window never saves or fills. Chromium's own password manager and address and card autofill are turned off, so no other copy of a password is kept.

Limits: sign-in on sites that ask in a separate pop-up (HTTP authentication) is not supported, see [Page dialogs](#page-dialogs-and-permission-prompts). Logins done with a script and no click or Enter key (and sites that change the page without leaving the form on screen) may not be offered.

## Page dialogs and permission prompts

When a page shows an alert, a question (OK / CANCEL), a box to type in, or asks "leave this site?", the dialog opens in the middle of the window in the NeonNet theme, with the name of the site in its title. The window behind it waits until you answer. Enter presses the highlighted button, Esc is the same as CANCEL (or STAY). In a prompt the text is selected, so you can type over it.

A **permission prompt** appears when a site wants to use your camera, microphone, location, notifications, the clipboard, or another feature of your device. It lists what it wants, and has **ALLOW** and **BLOCK**. Enter blocks; Esc dismisses the question without an answer (the site is told the permission was denied, and may ask again later). Your answer is remembered for that site, also after a restart (an incognito window keeps it only until the window closes), so the same site is not asked twice. Change or forget it with the lock icon in the address bar or at `neonnet://permissions` (see [Site information and permissions](#site-information-and-permissions)).

Not covered: NeonNet cannot sign in to a site that asks for a **user name and password** itself (HTTP sign-in); you see the page the site shows when no login is given. File choosers, print and the colour picker are windows of Windows or of Chromium.

## Pinned tabs and moving tabs

- **Reorder:** press a tab and drag it left or right. The other tabs make room as you pass them. Clicking a tab still selects it at once.
- **Pin:** right-click a tab and choose **Pin tab** (**Unpin tab** to undo). A pinned tab moves to the left end of the strip and becomes narrow, showing a pin and its number; hover it for the title. It has no close button and a middle click does not close it, but Ctrl+W and **Close tab** in its menu do. Pinned tabs can only be dragged among themselves, and other tabs cannot be dropped among them.
- **Tab menu:** besides pinning it has **Duplicate tab**, **Mute tab** / **Unmute tab** (when the tab has sound), **Close other tabs** (pinned tabs stay open) and **Close tab**.

## Tabs of the last session

Pinned tabs always come back when NeonNet starts. If **Continue where you left off** is on in the settings, all tabs of the last session come back, in their order, with the same tab selected. They come back asleep (dimmed): only the selected tab loads, the others load when you click them, so a session of thirty tabs starts as fast as one. The back/forward history, scroll position and what you typed into pages are not restored. If NeonNet is started with an address (a link from another program), that page opens as a new tab as well. An incognito window never saves or restores tabs. The tabs are saved a few seconds after each change and when NeonNet closes, so after a crash you lose at most a few seconds. The list is in `%LOCALAPPDATA%\NeonNet\session.txt`; delete the file to forget it.

## Reopening closed tabs

Ctrl+Shift+T reopens the most recently closed tab at its old position. Press it again for the one before, up to 25 tabs back. This works while NeonNet is open; the list starts empty at each start. The page reloads, but its back/forward history is not restored.

## Bookmarks

- **Add or remove:** press Ctrl+D or click `☆` in the address bar. The star turns yellow (`★`) on bookmarked pages. NeonNet's own pages cannot be bookmarked.
- **Bookmarks bar:** toggle with Ctrl+Shift+B, `≡` > **Show bookmarks bar**, or **Settings > START > Show bookmarks bar** (on by default). Shows top-level bookmarks and folders under the address bar; click a folder to open its items in a dropdown.
- **Bookmarks page:** Ctrl+Shift+O, the `≡` menu, or **BOOKMARKS** on the new tab page. Create folders, move items between folders, search, open, **EDIT**, **DELETE**, or **IMPORT HTML** / **EXPORT HTML** (standard Netscape Bookmark HTML format compatible with Chrome, Edge and Firefox).
- **New tab page:** once you have bookmarks, your nine newest replace the default quick links.

## History

Every page you open is recorded with its title and time, for 90 days (up to 20,000 visits). Pages that failed to load are left out.

Open it with Ctrl+H, the `≡` menu, or **HISTORY** on the new tab page. You can search it, remove single visits with `✕`, or click **CLEAR BROWSING DATA**, which opens the privacy section of the settings page with only the history ticked. There you choose the period (last hour to all time). Clearing the history does not clear cookies or the cache unless you tick them too.

## Settings

Ctrl+, , the `≡` menu (**Settings**), or **SETTINGS** on the new tab page opens the settings page. Every change is saved and applied at once. An option whose value is not the default shows a small arrow after its label; click it to put the default back. A change that could not be saved says **COULD NOT SAVE**.

| Setting | What it does |
|---|---|
| **Search engine** | Google, DuckDuckGo, Bing, Brave, Ecosia, or your own engine (a search address with `%s` or `{query}`). Used for text that is not an address, in the address bar and on the new tab page. You can also switch it from the **SEARCH WITH** chips under the suggestions while you type (the `+` chip opens this setting), or with the **Search engine** commands in the Command Palette. The address bar's hint shows which one is in use. |
| **Home page** | Opened at start-up (when NeonNet is started without an address) and by the home button. Empty means the NeonNet new tab page. Only `http://`, `https://` and `file:///` addresses are accepted. New tabs always show the new tab page. |
| **Site icons on tabs** | On (default): each tab shows the site's own icon between its number and its title (a pinned tab shows it in place of the pin). The icon is fetched from the site by the toolbar page, like an image on a web page. Off: no icons, nothing is fetched. |
| **Show bookmarks bar** | On (default): shows the bookmarks bar under the address bar (`Ctrl+Shift+B`). |
| **HTTPS-only mode** | Off by default. See [Certificate warnings and HTTPS-only mode](#certificate-warnings-and-https-only-mode). |
| **Block ads**, **Block trackers** | On by default. See [Blocking trackers and ads](#blocking-trackers-and-ads-shield). |
| **Tracking parameters**, **third-party cookies**, **strict Referrer** | See [Tracking protection](#tracking-protection). |
| **DNS-over-HTTPS**, **Proxy tunnel** | See [DNS-over-HTTPS](#dns-over-https) and [Proxy tunnel](#proxy-tunnel). |
| **Theme, accent, language** | See [Theme and language](#theme-and-language). |
| **Accessibility** | See [Accessibility](#accessibility). |
| **Offer to save passwords** | On (default): NeonNet asks to save a password after a login. See [Saved passwords](#saved-passwords). |
| **Smooth scrolling**, **Scroll distance**, **Smoothness** | See [Smooth scrolling](#smooth-scrolling). On by default. |
| **Network speed in the status bar** | On (default). See [Network speed](#network-speed). |
| **Continue where you left off** | Off (default): NeonNet starts with the home page. On: the tabs of the last session come back, asleep, and the home page is not opened. Pinned tabs come back either way. See [Tabs of the last session](#tabs-of-the-last-session). |
| **Clear browsing data** | Deletes cookies and site data, the cache and the browsing history, in any combination, for the last hour, 24 hours, 7 days, 4 weeks or all time. History goes by the time of the visit. Cookies and site data also sign you out of sites. Cookies go by the time they were created. Site data (local storage, offline data) is cleared for the sites that lost a cookie, the sites in your history for that period and the pages open now, so it can miss a site you have not visited recently. The cache is always cleared completely. Single visits, or everything at once, can also be removed on the history page. In an incognito window the incognito session is cleared. |
| **Turbo multi-connection downloads**, **Auto-categorized folders**, **Ask where to save each file** | See [Downloads](#downloads). By default, files are downloaded using parallel connections (`4`, `8`, or `16`) and sorted into `Downloads\NeonNet Download\{Compressed,Programs,Video,Music,Documents,Images,General}` without a save prompt. Turn on **Ask where to save each file** to choose the folder manually for every download. |
| **Scanlines** | The same switch as the `SCAN` button. |
| **Diagnostic log** | Off by default. When on, the browser engine's warnings and errors go to `%LOCALAPPDATA%\NeonNet\debug.log` (`debug.prev.log` when rotated at 1 MB). It applies after you restart NeonNet, or for one run with `NeonNet.exe --neonnet-log`. Addresses can appear in it, and an incognito window never writes it. Crashes always go to `crash.log`, whatever this says. |
| **Automatic updates** | See [Updates](#updates). Only the installed copy updates itself, so the switch is disabled in a copy started from another folder. |

The page also shows the NeonNet and Chromium versions.

## Scanlines

Toggle **Scanlines** in the `≡` menu or **Settings > LOOK** for a thin CRT line effect over every page. It is purely visual: it never blocks clicks, and your choice is remembered.

## Downloads

By default, NeonNet uses **Turbo Multi-Connection Downloads** (up to `4`, `8`, or `16` parallel `HTTP 206` byte-range connections with dynamic segment splitting) and automatically organizes files into categorized subfolders inside `Downloads\NeonNet Download` (`Compressed`, `Programs`, `Video`, `Music`, `Documents`, `Images`, and `General`). You can customize connection count, subfolder grouping, or enable **Ask where to save each file** in **Settings > FILES & APPEARANCE**.
| **Diagnostic log** | Off by default. When on, the browser engine's warnings and errors go to `%LOCALAPPDATA%\NeonNet\debug.log` (`debug.prev.log` when rotated at 1 MB). It applies after you restart NeonNet, or for one run with `NeonNet.exe --neonnet-log`. Addresses can appear in it, and an incognito window never writes it. Crashes always go to `crash.log`, whatever this says. |

Click the `⬇` button on the toolbar for a quick **Recent Downloads** popover with live segmented progress bars (sharing the same status labels, sizes, buttons, and language as the full page), or press Ctrl+J (`neonnet://downloads`) for the full Downloads manager with category filter pills (`ALL`, `COMPRESSED`, `PROGRAMS`, `VIDEO`, `MUSIC`, `DOCUMENTS`, `IMAGES`, `GENERAL`) and **OPEN DOWNLOAD FOLDER**:

- **CANCEL** stops a running download.
- **RETRY** restarts a canceled or interrupted download.
- **OPEN** opens a finished file with its default program.
- **FOLDER** shows the file in File Explorer.
- `✕` removes the row from the list. The file itself is kept.

**CLEAR LIST** (click twice) removes every finished row; running downloads stay. If a file was moved or deleted, its row says FILE MISSING.

For safety, **OPEN** is not offered for programs, scripts, add-ins and app packages (`.exe`, `.msi`, `.bat`, `.cmd`, `.ps1`, `.vbs`, `.js`, `.py`, `.lnk`, `.dll` and similar). Use FOLDER and check the file first. Downloaded files are marked as coming from the internet, so Windows may ask before it runs one.

Closing NeonNet stops the downloads that are still running (**RETRY** starts one again). A file that had already arrived completely is saved first.

## Updates

NeonNet updates itself:

1. About 10 seconds after it starts, and then once a day while it runs, NeonNet asks GitHub for the latest release.
2. If there is a newer version, it downloads the installer in the background. The status bar shows "DOWNLOADING UPDATE v1.0.1 42%".
3. The download is checked against the SHA-256 checksum published with the release. A file that does not match is deleted.
4. When it is ready, the status bar shows "UPDATE v1.0.1 READY - INSTALLS WHEN NEONNET CLOSES". The update is installed after you close NeonNet, and takes about 10–30 seconds.
5. The next time you open NeonNet, the status bar briefly shows "UPDATED TO NEONNET 1.0.1".

Options in the `≡` menu:

| Item | What it does |
|---|---|
| Restart to update to v… | Shown when an update is ready. Closes NeonNet, installs the update and opens NeonNet again. |
| Check for updates | Checks right away and shows the result in the status bar |
| Automatic updates | Turns the daily check on or off |

If an update fails, the status bar says so on the next start, and NeonNet tries again later.

Privacy: each check sends one request to `api.github.com`, and downloads come from GitHub. GitHub sees your IP address, like for any website. No other data is sent. Turn off **Automatic updates** to stop the checks.

Automatic updates only work for the copy installed for this user (in the folder the installer used). A copy started from anywhere else, and an install for all users, only tell you that a new version exists.

## Where things are stored

| What | Location |
|---|---|
| Application | `%LOCALAPPDATA%\Programs\NeonNet`, or the folder you chose (an install for all users: `Program Files\NeonNet`) |
| Profile (cookies, cache, sign-ins, site data) | `%LOCALAPPDATA%\NeonNet\Profile` |
| Saved passwords (encrypted) | `%LOCALAPPDATA%\NeonNet\passwords.dat` |
| Proxy profiles (passwords encrypted), search engines, new tab note and speed dial, site permissions, shortcuts, workspaces | `%LOCALAPPDATA%\NeonNet\proxies.dat`, `engines.dat`, `newtab.dat`, `sitepermissions.txt`, `keybindings.dat` and `workspaces.txt` |
| Tabs of the last session | `%LOCALAPPDATA%\NeonNet\session.txt` |
| History, bookmarks and downloads list | `%LOCALAPPDATA%\NeonNet\history.txt`, `bookmarks.txt` and `downloads.txt` (plain UTF-8 text) |
| Crash log (written if NeonNet or a tab renderer crashes) | `%LOCALAPPDATA%\NeonNet\crash.log` (and `crash.prev.log` when rotated); `crash.pending` triggers the startup crash alert on the next normal start (offering **Report problem** with a pre-filled GitHub issue without your log, paths or visited addresses, **Open crash log**, or **Close**) and is removed once read. On a tab crash, the error page offers **RELOAD** and **REPORT PROBLEM**. |
| Diagnostic log (only with **Diagnostic log** on or `--neonnet-log`) | `%LOCALAPPDATA%\NeonNet\debug.log` (and `debug.prev.log` when rotated) |
| Userscripts (Extensions) | `%LOCALAPPDATA%\NeonNet\userscripts\` (`index.txt` and `<id>.user.js`) |
| Downloaded updates (deleted after installing) | `%LOCALAPPDATA%\NeonNet\Updates` |
| Settings, site exceptions and window position | Registry `HKEY_CURRENT_USER\Software\NeonNet` |
| Shortcuts | Start menu `NeonNet`, and the desktop if chosen (an install for all users: the shared Start menu and desktop) |

**If one of these files is damaged or cannot be opened**, NeonNet does not throw away what is in it:

- A file it cannot open (another program holds it, for example) is left as it is. The status bar says `CANNOT READ ...` at start-up, and what you change in that list is gone after a restart (userscripts cannot be changed at all until then). Close the other program and restart NeonNet.
- A file it cannot fully understand is copied to the same name with `.bad` at the end (`.bad2` and so on) before NeonNet writes a new one. To go back, close NeonNet and put the copy in place of the file.
- Saved passwords and proxy profiles that Windows cannot decrypt (after moving the profile to another Windows account, for example) are not listed, but stay in the file. **DELETE ALL SAVED PASSWORDS** on the passwords page, shown when at least one password is listed, also removes the passwords among them.

| Diagnostic log (only with **Diagnostic log** on or `--neonnet-log`) | `%LOCALAPPDATA%\NeonNet\debug.log` (and `debug.prev.log` when rotated) |
Session cookies (cookies without an expiry date) are cleared when NeonNet closes, as in Chrome's default setup. Normal sign-in cookies are kept.

## Uninstalling

Open **Settings > Apps > Installed apps > NeonNet Browser > Uninstall**. For an install for all users Windows asks for administrator permission first. You are asked two things:
1. To confirm the uninstall.
2. Whether to also delete your browsing data (history, bookmarks, cookies, sign-ins). The default is **No**, so the data is still there if you install again later.

## FAQ

**Why is it so large?**
NeonNet carries a complete Chromium, so it does not depend on any other browser on the PC.

**Why doesn't Netflix play?**
Paid streaming services need the Widevine DRM module, which requires a separate license from Google. NeonNet does not have it, and shows a warning in the status bar when a site asks for it.

**Does NeonNet update itself?**
Yes, unless you turn off **Automatic updates** in the `≡` menu. See [Updates](#updates).

**Is it safe?**
NeonNet uses the same Chromium sandbox as Chrome. Its security depends on how recent the bundled Chromium is, so leave automatic updates on.

**Can I install Chrome Web Store extensions?**
Yes. Choose **Add to Chrome** in the Chrome Web Store, open extension popups from the toolbar puzzle button, and inspect, toggle, or remove them from `neonnet://extensions` (`Ctrl+Shift+E`). NeonNet also includes a built-in **Userscripts (`.user.js`)** manager for Tampermonkey/Greasy Fork-style scripts, plus built-in ad & tracker blocking and smooth scrolling in Settings.

**I have an older NeonNet installed. What happens when I install this one?**
The installer uses the same folder and replaces the older version. Close the old NeonNet before installing.
