# NeonNet

NeonNet is a themed web browser for Windows. This file fixes the words used for its domain.

## Language

**Setting**:
A single choice the user makes that NeonNet remembers, with one name, one type, one default and one rule for which values are allowed. It also says whether an **Incognito window** may save it.
_Avoid_: option, preference, config key

**Action**:
Something the user asks for from a NeonNet page that happens once and leaves no value to remember, such as checking for an update. An action is not a **Setting**.
_Avoid_: command setting

**Command**:
Something NeonNet does when the user asks for it with a **Shortcut**, the menu, the command palette or a toolbar button, such as opening a new tab.
_Avoid_: action (see **Action**)

**Shortcut**:
The keys that run one **Command**. The user can change them, and one combination belongs to one command only. A few fixed keys, such as F5, run a command and cannot be changed.
_Avoid_: keybinding, hotkey, accelerator

**Incognito window**:
A window whose browsing leaves nothing behind once it is closed.
_Avoid_: private mode, ghost mode

**Saved list**:
Something NeonNet remembers as a list in a file of its own, such as the saved passwords, the search engines or the history. A **Setting** is a single choice, not a saved list.
_Avoid_: database, store

## Tabs

**Tab strip**:
All the tabs of a window in their order, left to right (top to bottom as **Side tabs**), with the pinned tabs at the start. NeonNet shows those of the active **Workspace**.
_Avoid_: tab bar, tab list

**Side tabs**:
The **Tab strip** standing on the left edge of the window instead of above the page, 240 DIP wide or 48 DIP collapsed to site icons. The **Toolbar** then shares the window title bar.
_Avoid_: vertical tabs, sidebar

**Toolbar**:
The browser's own controls above the page: navigation buttons, address bar, extension icons and the `≡` menu, painted by `ui/chrome.html`. With **Side tabs** it shares the top row with the window buttons.
_Avoid_: navigation bar, chrome

**Tab search**:
The popup under the `▾` button beside `+`: every tab of the active **Workspace** with a box that filters them by title or address. Ctrl+Shift+A opens it.
_Avoid_: tab list, tab finder

**Active tab**:
The one tab that commands, the address bar and the keyboard act on. The **Workspace** it belongs to remembers it.
_Avoid_: selected tab, current tab, focused tab

**Pinned tab**:
A tab the user keeps at the left end of the **Tab strip**. It is shown narrow and comes back at the next start.
_Avoid_: locked tab, sticky tab

**Workspace**:
A named group of tabs. Every tab belongs to exactly one, and one workspace is active, whose tabs are shown. There is always at least one.
_Avoid_: tab group, profile, space

**Session**:
The tabs and workspaces NeonNet keeps when it closes, which the setting "Continue where you left off" brings back at the next start. An **Incognito window** keeps none.
_Avoid_: saved tabs, restore data

**Split view**:
Two tabs shown side by side in one window. Each of the two is a **Pane**.
_Avoid_: dual view, tiling

**Pane**:
One of the two tabs of **Split view**, the left or the right one.
_Avoid_: half, split tab

## Websites

**Host**:
The name or IP address in a page's address, such as `news.example.co.uk`.
_Avoid_: domain

**Site**:
The part of a **Host** its owner registered, together with every host under it: `example.co.uk` for `news.example.co.uk`. An IP address is a site of its own.
_Avoid_: domain, root domain

**Origin**:
Protocol, **Host** and port together, such as `https://example.com`. Saved passwords and site permissions belong to exactly one origin.
_Avoid_: site (when one origin is meant)

**Site exception**:
A choice that one protection or behaviour does not apply to a **Site** or a **Host**, remembered until the user removes it.
_Avoid_: whitelist, exempt list

**Page effect**:
An effect NeonNet has on a page, or on its own pages, because of a **Setting** or a **Site exception**: the accessibility tree, reduced motion, high contrast, scanlines, Force Dark and smooth scrolling. It is set when the browser is created, when the page loads, and again when the setting changes.
_Avoid_: page style, page option
