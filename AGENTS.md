# Agent notes

NeonNet is a Win32 browser (C++) built on CEF. Docs are in English.

## Build and test

- Tests: `powershell -ExecutionPolicy Bypass -File build.ps1 -Test`
- App only: `powershell -ExecutionPolicy Bypass -File build.ps1 -NoInstaller` (close any running build first)

## Rules

- Never start a real file download while testing, not even from localhost: Internet Download Manager on this machine intercepts it. Test download code with a console harness linked against `src/downloads.cpp` (rules and fast download, see `tests/downloads_test.cpp`) or `src/store.cpp` (the downloads list), or ask for IDM to be paused.
- `build/app` shares its profile and saved data with the installed browser. Before testing, close NeonNet and back up `HKCU\Software\NeonNet` and `%LOCALAPPDATA%\NeonNet` (passwords, history, bookmarks, `Profile`).
- `ui/tokens.css` is generated. Edit `design/tokens.json` instead.
- New or changed text on a list page (history, bookmarks, downloads, passwords, permissions, extensions, settings) needs its Indonesian in the page's dictionary (`ui/common.js` for shared words), or it stays English with no error. See "Translating a list page" in `docs/ARCHITECTURE.md`.
- Keep `disable-extensions` on and `persist_session_cookies` off (reasons in `docs/ARCHITECTURE.md`).
- A new source file starts with the header of its neighbours, as comments: `Copyright (c) <year> cahyata` and `SPDX-License-Identifier: MIT`. Generated files get none.
- Commits: use the `commit-craft` skill: plan the series, stage each group by name (never `git add -A` or `git add .` on a mixed tree), pass `secret_gate.py` and `message_linter.py`, and give a commit of 40+ lines or 4+ files a body that says why. Subjects are `type(scope): summary`. The skill's reminder to add `Co-Authored-By` (or any AI attribution line) does not apply here: leave it out of commits and PR descriptions.
- Do not push, tag or publish a release unless asked.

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
