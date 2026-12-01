# Maintenance and releases

## Updating Chromium

Installed copies of NeonNet update themselves from your GitHub releases, but only after you publish a release with a newer Chromium. Chrome ships a stable security update most weeks (see the [Chrome Releases blog](https://chromereleases.googleblog.com/)), and a new stable version comes out about every 4 weeks. A browser that is rarely updated becomes easier to attack through malicious websites.

Recommended schedule:
- Update at least once per Chromium stable release (about every 4 weeks).
- Update right away when there is news of an actively exploited Chrome vulnerability ("zero-day").

Steps:

1. Open https://cef-builds.spotifycdn.com/index.html, choose **Windows 64-bit**, and find the newest build in the **Stable** channel. Check its Chromium version against the [Chrome Releases blog](https://chromereleases.googleblog.com/) too: the newest CEF build of a branch can still lack that branch's latest security fix.
2. Copy its full version string, for example `157.0.12+gabcdef0+chromium-157.0.8100.55`, into `cef_version.txt`.
3. Rebuild from scratch:

   ```bash
   powershell -ExecutionPolicy Bypass -File build.ps1 -Clean
   ```

   `fetch_cef.ps1` downloads the new version and verifies its SHA-1. `build.ps1` discards the old wrapper automatically.
4. If the compile fails, the CEF API changed. Check the headers in `third_party/cef/include` and adjust `src/main.cpp`. Handler signatures do change between versions; for example, `OnBeforePopup` now takes a `popup_id` parameter.
5. Bring the documents up to date: the Chromium badge in `README.md` and the `ENGINE` line in `docs/index.html` (both show the major version), and an entry under **Security** in `CHANGELOG.md`.
6. Test (see the checklist below), bump NeonNet's patch version, and release. A release needs the codec build described next.

### CEF with H.264 and AAC

The official CEF download plays no H.264 or AAC. Releases use a CEF compiled from source with both:

```bash
powershell -ExecutionPolicy Bypass -File tools\build_cef_proprietary.ps1 -WorkDir D:\cef-build -InstallLocal
```

- The requirements are listed at the top of the script. The compile takes hours.
- Moving an existing checkout in `-WorkDir` to another version needs `automate-git.py --force-update`, which deletes `chromium\src`. The script does not pass it.
- Chromium's PGO profiles for Windows x64 and V8 must be in the checkout. The script does not download them; run these in `chromium\src`, with `depot_tools` on `PATH`:

  ```bash
  python3 tools/update_pgo_profiles.py --target=win64 update --gs-url-base=chromium-optimization-profiles/pgo_profiles
  python3 v8/tools/builtins-pgo/download_profiles.py download --depot-tools third_party/depot_tools --check-v8-revision
  ```

- `-InstallLocal` puts the result in `third_party/cef`. `build.ps1` keeps it as long as its version equals `cef_version.txt`. After a change of that file, or `fetch_cef.ps1 -Force`, the official download replaces it.
- Keep the archive from `chromium\src\cef\binary_distrib`, so that a lost `third_party/cef` does not need a new compile.

## Bumping the NeonNet version

The version number lives in four places. Change all of them:

| File | What to change |
|---|---|
| `src/resource.h` | `APP_VERSION` |
| `src/app.rc` | `FILEVERSION`, `PRODUCTVERSION`, `FileVersion`, `ProductVersion` |
| `installer/setup.rc` | Same as above |
| `docs/index.html` | The version badge next to the logo |

Then add an entry to `CHANGELOG.md`.

The auto-updater compares the release tag with `APP_VERSION`, so the tag must be `v` plus exactly that version (for example `v1.0.1`). A release whose tag is not newer than the installed version is ignored.

Suggested scheme:
- **Patch** (1.0.**1**): Chromium update or bug fix.
- **Minor** (1.**1**.0): new features.
- **Major** (**2**.0.0): big changes.

## Release checklist

- [ ] `build.ps1 -Test` passes
- [ ] `build.ps1 -Clean` finishes without errors
- [ ] An MP4 (H.264 / AAC) video plays in the app, which shows that the codec build of CEF was used
- [ ] `build/app/NeonNet.exe` opens and the new tab page looks right
- [ ] Heavy sites (YouTube, GitHub, Google Maps) work smoothly
- [ ] Tabs: create, switch, close, Ctrl+Tab, middle-click to close
- [ ] Back, forward, reload and home
- [ ] A non-existent address shows "SIGNAL LOST", and RETRY works
- [ ] A popup sign-in (for example "Sign in with Google") succeeds
- [ ] Video fullscreen can be entered and left, and F11 works
- [ ] Downloads show the save dialog and progress in the status bar
- [ ] The window can be moved, resized, maximized (double-click), minimized and closed
- [ ] Close and reopen: no stray Chromium windows, and the window position is remembered
- [ ] `NeonNet-Setup.exe --extract-to=<folder>` returns exit code 0, and the extracted app runs
- [ ] A real install, launch from the Start menu, then uninstall from Settings > Apps
- [ ] Auto update: with the previous version installed, publish the release, choose `≡` > Check for updates, wait for "READY", close NeonNet, and confirm the next start shows "UPDATED TO NEONNET <version>"

## Publishing on GitHub

The repository is `neonnet-browser`. The app itself is still called NeonNet.

### What goes into the repository

Everything not listed in `.gitignore`: `.github/`, `src/`, `tests/`, `ui/`, `design/`, `installer/`, `tools/`, `docs/`, `build.ps1`, `cef_version.txt`, `README.md`, `CHANGELOG.md`, `GLOSSARY.md`, `SECURITY.md`, `THIRD_PARTY_NOTICES.md`, `AGENTS.md`, `LICENSE` and `.gitignore`.

Keep out of the repository:

| Folder | Why |
|---|---|
| `third_party/cef/` | About 600 MB, and `fetch_cef.ps1` downloads it again |
| `build/`, `dist/` | Build output. `NeonNet-Setup.exe` (~180 MB) is also over GitHub's 100 MB file limit. |

### Creating a release (where the installer goes)

The installer is never committed. Upload it as a **Release** asset, which may be up to 2 GB per file:

1. Build with `build.ps1 -Clean` and go through the checklist above.
2. Tag the version:

   ```bash
   git tag v1.0.0
   ```

   ```bash
   git push origin v1.0.0
   ```

3. On GitHub: **Releases > Draft a new release**, pick the `v1.0.0` tag, write the release notes (copy from `CHANGELOG.md`), and upload **both** `dist/NeonNet-Setup.exe` and `dist/NeonNet-Setup.exe.sha256`. Keep those exact file names: the auto-updater ignores a release without them.
4. Mention the Chromium version (the contents of `cef_version.txt`) in the notes, so users know how recent the engine is.
5. Publish it as a normal release. Drafts and pre-releases are not offered to the auto-updater.

With the GitHub CLI, step 3 is one command:

```bash
gh release create v1.0.0 dist/NeonNet-Setup.exe dist/NeonNet-Setup.exe.sha256 --title "NeonNet 1.0.0" --notes-file CHANGELOG.md
```

Installed copies pick up the release within a day, or right away through `≡` > Check for updates.

### Forks

The updater checks the repository named by `UPDATE_REPO` in `src/resource.h` (`cahyata/neonnet-browser`). A fork that publishes its own releases must change it, or its users will receive updates from this repository.

## License obligations when distributing

NeonNet distributes Chromium and CEF binaries, so their license notices must ship with it. `build.ps1` already copies `CREDITS.html` (licenses of every Chromium component), `LICENSE-CEF.txt`, `THIRD_PARTY_NOTICES.md` and NeonNet's own `LICENSE.txt` into the app folder. Do not remove them from `build/app`.

- **Trademarks:** "Chrome" and "Google Chrome" are Google trademarks. Do not use that name or logo for NeonNet. Saying "built on Chromium" is fine.
- **Codecs:** releases include H.264 and AAC, which are covered by patents. Check the codec licensing before distributing a release.
