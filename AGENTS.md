# Agent notes

NeonNet is a Win32 browser (C++) built on CEF. Docs are in English.

## Build and test

- Tests: `powershell -ExecutionPolicy Bypass -File build.ps1 -Test`
- App only: `powershell -ExecutionPolicy Bypass -File build.ps1 -NoInstaller` (close any running build first)

## Rules

- Never start a real file download while testing, not even from localhost: Internet Download Manager on this machine intercepts it. Test download code with a console harness linked against `src/downloads.cpp` (rules and fast download, see `tests/downloads_test.cpp`) or `src/store.cpp` (the downloads list), or ask for IDM to be paused.
- `build/app` shares its profile and saved data with the installed browser. Before testing, close NeonNet and back up `HKCU\Software\NeonNet` and `%LOCALAPPDATA%\NeonNet` (passwords, history, bookmarks, `Profile`).
- After any code change, build the app right away without asking: close a running NeonNet first (`Stop-Process -Name neonnet` or the exe's name), then run the app-only build above.
- After merging a branch into `main`, build the app right away without asking, the same way (close a running NeonNet first, then the app-only build). A merge is a code change too.
- Run the app build and the tests as two separate calls, the app build first: a tool call returns only when its whole command ends, so chaining them makes the user wait for the tests before they can try the app. Run the tests after the app build has returned, or in the background. Set the call's `timeout` to the maximum (600000 ms): it is only a ceiling, a C++ build can pass the 2-minute default, and the call still returns as soon as the command ends.
- `ui/tokens.css` is generated. Edit `design/tokens.json` instead.
- New or changed text on a list page (history, bookmarks, downloads, passwords, permissions, extensions, settings) needs its Indonesian in the page's dictionary (`ui/common.js` for shared words), or it stays English with no error. See "Translating a list page" in `docs/ARCHITECTURE.md`.
- Extensions are on (`disable-extensions` is off). Keep `disable-component-extensions-with-background-pages` on, `extensions.block_external_extensions` seeded, and `persist_session_cookies` off (reasons in "Chromium settings and why" in `docs/ARCHITECTURE.md`).
- An installed extension (the profile has uBlock Origin Lite) blocks listed hosts before NeonNet sees them. To test NeonNet's own blocker, start `build\app\NeonNet.exe --disable-extensions`.
- A new source file starts with the header of its neighbours, as comments: `Copyright (c) <year> cahyata` and `SPDX-License-Identifier: MIT`. Generated files get none.
- Commits: use the `commit-craft` skill: plan the series, stage each group by name (never `git add -A` or `git add .` on a mixed tree), pass `secret_gate.py` and `message_linter.py`, and give a commit of 40+ lines or 4+ files a body that says why. Subjects are `type(scope): summary`. The skill's reminder to add `Co-Authored-By` (or any AI attribution line) does not apply here: leave it out of commits and PR descriptions.
- Do not push, tag or publish a release unless asked.
- A new big change (a new feature, a redesign, a change that touches many files) gets its own branch, named `type/short-name` (for example `feat/split-ux`). Create it before the first edit, not on `main`. Small fixes can stay on the current branch.

## Updating CEF

- Steps are in `docs/MAINTENANCE.md`. The version is pinned in `cef_version.txt`. Build with `-Clean`, then run the tests.
- Update with it: the Chromium badge in `README.md`, the `ENGINE` line in `docs/index.html`, and `CHANGELOG.md` (Unreleased, Security).
- Pick the version from the Chrome Releases blog too: the newest CEF build of a branch can still lack that branch's latest security fix.
- `-Clean` deletes `dist/`. Keep an installer there that is not on a GitHub release.
- A compile only proves the API still fits. Behaviour that `docs/ARCHITECTURE.md` ties to "this build" needs a check in the running app.

## Read when relevant

- Terms: `GLOSSARY.md`
- Design: `docs/ARCHITECTURE.md`
- Versioning and releases: `docs/MAINTENANCE.md`
