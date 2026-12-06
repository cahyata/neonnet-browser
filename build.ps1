# Copyright (c) 2026 cahyata
# SPDX-License-Identifier: MIT

# Builds NeonNet.
#   build\app\              runnable app folder (NeonNet.exe + NeonNet.dll + Chromium runtime)
#   dist\NeonNet-Setup.exe   installer (setup stub + zipped app folder appended)
#   build\test\              test programs (-Test builds and runs them, nothing else)
#                            -Strict makes the test build use /W4 /WX; -Sanitize adds AddressSanitizer
# Usage: powershell -ExecutionPolicy Bypass -File build.ps1 [-NoInstaller] [-Clean] [-Test [-Strict] [-Sanitize]]
param([switch]$NoInstaller, [switch]$Clean, [switch]$Test, [switch]$Strict, [switch]$Sanitize)
$ErrorActionPreference = 'Stop'
$root = $PSScriptRoot
Set-Location $root
$cef = "$root\third_party\cef"

# --- MSVC environment (pick an install whose default toolset really has cl.exe) ---
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$vcvars = $null
foreach ($inst in (& $vswhere -all -products * -property installationPath)) {
    $verFile = Join-Path $inst 'VC\Auxiliary\Build\Microsoft.VCToolsVersion.default.txt'
    if (-not (Test-Path $verFile)) { continue }
    $ver = (Get-Content $verFile -TotalCount 1).Trim()
    if (Test-Path (Join-Path $inst "VC\Tools\MSVC\$ver\bin\Hostx64\x64\cl.exe")) { $vcvars = Join-Path $inst 'VC\Auxiliary\Build\vcvars64.bat'; break }
}
if (-not $vcvars) { throw 'No working MSVC toolset found.' }
cmd /c "`"$vcvars`" >nul 2>&1 && set" | ForEach-Object { if ($_ -match '^([^=]+)=(.*)$') { Set-Item -Path "env:$($matches[1])" -Value $matches[2] } }

function Run($exe, [string[]]$a) { & $exe @a; if ($LASTEXITCODE -ne 0) { throw "$exe failed ($LASTEXITCODE)" } }

# --- tests: the modules that need neither CEF nor a window (run before anything is downloaded) ---
if ($Test) {
    New-Item -ItemType Directory -Force build\test | Out-Null
    # 4127: the tests CHECK constants on purpose
    $warn = @(if ($Strict) { '/W4','/WX','/wd4127' } else { '/W3' })
    $asan = @(if ($Sanitize) { '/fsanitize=address','/Zi' })
    Run cl ($warn + $asan + @('/nologo','/EHsc','/utf-8','/wd4244','/wd4996','/std:c++20','/MT','/DUNICODE','/D_UNICODE','/DNOMINMAX','/DWIN32_LEAN_AND_MEAN',
             '/Isrc','/Fobuild\test\','/Febuild\test\tests.exe','tests\settings_test.cpp','tests\actions_test.cpp','tests\browserkinds_test.cpp','tests\uipages_test.cpp','tests\toolbarcmd_test.cpp','tests\sites_test.cpp','tests\commands_test.cpp',
             'tests\requests_test.cpp','tests\launchargs_test.cpp','tests\downloads_test.cpp','tests\dljobs_test.cpp','tests\files_test.cpp','tests\bookmarks_test.cpp','tests\history_test.cpp','tests\downloadlist_test.cpp','tests\listtext_test.cpp','tests\suggest_test.cpp','tests\proxies_test.cpp','tests\passwords_test.cpp','tests\permissions_test.cpp','tests\newtab_test.cpp','tests\engines_test.cpp','tests\tabs_test.cpp','tests\webrules_test.cpp','tests\sleep_test.cpp','tests\clearing_test.cpp','tests\perfpanel_test.cpp','tests\reactions_test.cpp','tests\proxyconn_test.cpp','tests\pageeffects_test.cpp', 'tests\session_test.cpp','tests\sessionfiles_test.cpp','tests\updstate_test.cpp','tests\popups_test.cpp','tests\pwcapture_test.cpp','tests\ctxmenu_test.cpp','tests\updfetch_test.cpp','tests\updater_test.cpp','tests\usrules_test.cpp','tests\chromestate_test.cpp','tests\geometry_test.cpp','tests\settingspage_test.cpp','tests\dock_test.cpp','tests\jsonval_test.cpp','tests\profileprefs_test.cpp','tests\straywin_test.cpp','tests\extdl_test.cpp','tests\extlist_test.cpp','tests\extscan_test.cpp','tests\extpopup_test.cpp','tests\extctl_test.cpp','tests\overlay_test.cpp','tests\asks_test.cpp','tests\crashreport_test.cpp',
             'src\actions.cpp','src\browserkinds.cpp','src\uipages.cpp','src\toolbarcmd.cpp','src\sleep.cpp','src\clearing.cpp','src\perfpanel.cpp','src\reactions.cpp','src\proxyconn.cpp','src\pageeffects.cpp', 'src\session.cpp','src\sessionfiles.cpp','src\updstate.cpp','src\popups.cpp','src\pwcapture.cpp','src\ctxmenu.cpp','src\webrules.cpp','src\tabs.cpp','src\store.cpp','src\bookmarks.cpp','src\history.cpp','src\downloadlist.cpp','src\listtext.cpp','src\suggest.cpp','src\files.cpp','src\engines.cpp','src\newtab.cpp','src\permissions.cpp','src\secrets.cpp','src\passwords.cpp','src\proxies.cpp','src\downloads.cpp','src\dljobs.cpp','src\settings.cpp','src\sites.cpp','src\commands.cpp','src\requests.cpp','src\launchargs.cpp','src\updfetch.cpp','src\updater.cpp','src\usrules.cpp','src\chromestate.cpp','src\geometry.cpp','src\overlay.cpp','src\asks.cpp','src\settingspage.cpp','src\dock.cpp','src\jsonval.cpp','src\profileprefs.cpp','src\straywin.cpp','src\extdl.cpp','src\extlist.cpp','src\extscan.cpp','src\extpopup.cpp','src\extctl.cpp','src\crashreport.cpp',
             '/link','advapi32.lib','crypt32.lib','winhttp.lib','bcrypt.lib'))
    Run build\test\tests.exe @()
    return
}

# --- 0. Chromium Embedded Framework (downloaded on demand, version pinned in cef_version.txt) ---
& "$root\tools\fetch_cef.ps1"
$cefVersion = (Get-Content "$root\cef_version.txt" -TotalCount 1).Trim()

if ($Clean) { Remove-Item -Recurse -Force build, dist -ErrorAction SilentlyContinue }
New-Item -ItemType Directory -Force build\obj\wrapper, build\obj\app, build\app, dist | Out-Null
# a different CEF version needs a fresh wrapper library and runtime files
if ((Test-Path build\cef.version) -and ((Get-Content build\cef.version -TotalCount 1).Trim() -ne $cefVersion)) {
    Remove-Item -Recurse -Force build\libcef_dll_wrapper.lib, build\obj\wrapper, build\app -ErrorAction SilentlyContinue
    New-Item -ItemType Directory -Force build\obj\wrapper, build\app | Out-Null
}
Set-Content build\cef.version $cefVersion
if (-not (Test-Path src\neonnet.ico)) { & "$root\tools\make_icon.ps1" -Out "$root\src\neonnet.ico" }

# Same defines/flags CEF's cmake uses for a Windows bootstrap (sandbox) build.
$defs = @('WIN32','_WIN32','_WINDOWS','UNICODE','_UNICODE','WINVER=0x0A00','_WIN32_WINNT=0x0A00','NTDDI_VERSION=NTDDI_WIN10_FE',
          'NOMINMAX','WIN32_LEAN_AND_MEAN','_HAS_EXCEPTIONS=0','NDEBUG','_NDEBUG','__STDC_CONSTANT_MACROS','__STDC_FORMAT_MACROS',
          'CEF_API_VERSION=CEF_API_VERSION_LAST','CEF_USE_SANDBOX','CEF_USE_BOOTSTRAP') | ForEach-Object { "/D$_" }
$cflags = @('/nologo','/c','/MP','/Gy','/GF','/GR-','/utf-8','/W3','/wd4100','/wd4127','/wd4244','/wd4324','/wd4996',
            '/std:c++20','/O2','/Ob2','/MT',"/I$cef",
            "/d1trimfile:$root") + $defs   # keep the local build path out of __FILE__ strings (no trailing \: it would escape the quote)

# --- 1. libcef_dll_wrapper.lib (built once) ---
$wrapperLib = 'build\libcef_dll_wrapper.lib'
if (-not (Test-Path $wrapperLib)) {
    Write-Host '== libcef_dll_wrapper (one time, ~1-2 min)'
    $srcs = Get-ChildItem "$cef\libcef_dll" -Recurse -Filter *.cc | ForEach-Object { $_.FullName }
    # object names must be unique: compile per directory into mirrored folders
    $groups = $srcs | Group-Object { Split-Path $_ -Parent }
    $objs = @()
    foreach ($grp in $groups) {
        $rel = $grp.Name.Substring($cef.Length + 1) -replace '[\\/]', '_'
        $od = "build\obj\wrapper\$rel\"
        New-Item -ItemType Directory -Force $od | Out-Null
        Run cl ($cflags + @('/DWRAPPING_CEF_SHARED', "/Fo$od") + $grp.Group)
        $objs += Get-ChildItem $od -Filter *.obj | ForEach-Object { $_.FullName }
    }
    Run lib (@('/nologo', "/OUT:$wrapperLib") + $objs)
}

# --- 2. NeonNet.dll ---
Write-Host '== NeonNet.dll'
& powershell -NoProfile -ExecutionPolicy Bypass -File tools\gen_tokens.ps1
if ($LASTEXITCODE -ne 0) { throw 'gen_tokens.ps1 failed' }
Push-Location src; Run rc @('/nologo', '/fo', '..\build\obj\app\app.res', 'app.rc'); Pop-Location
Run cl ($cflags + @('/Fobuild\obj\app\', 'src\main.cpp', 'src\api.cpp','src\actions.cpp','src\browserkinds.cpp','src\uipages.cpp','src\toolbarcmd.cpp', 'src\renderer.cpp', 'src\updater.cpp', 'src\updfetch.cpp', 'src\updstate.cpp', 'src\updwin.cpp', 'src\uninstall.cpp', 'src\store.cpp', 'src\bookmarks.cpp', 'src\history.cpp', 'src\downloadlist.cpp', 'src\listtext.cpp', 'src\suggest.cpp', 'src\perf.cpp', 'src\crash.cpp', 'src\crashreport.cpp', 'src\userscripts.cpp', 'src\usrules.cpp', 'src\chromestate.cpp','src\geometry.cpp', 'src\overlay.cpp', 'src\asks.cpp', 'src\settingspage.cpp', 'src\dock.cpp', 'src\dockicons.cpp', 'src\settings.cpp', 'src\sites.cpp', 'src\commands.cpp', 'src\requests.cpp', 'src\launchargs.cpp', 'src\downloads.cpp', 'src\dljobs.cpp', 'src\fastdl.cpp', 'src\files.cpp', 'src\engines.cpp', 'src\newtab.cpp', 'src\permissions.cpp', 'src\secrets.cpp', 'src\passwords.cpp', 'src\proxies.cpp', 'src\tabs.cpp', 'src\webrules.cpp', 'src\sleep.cpp', 'src\clearing.cpp', 'src\perfpanel.cpp', 'src\reactions.cpp', 'src\proxyconn.cpp', 'src\pageeffects.cpp', 'src\popups.cpp','src\pwcapture.cpp','src\winui.cpp','src\menuacc.cpp','src\ctxmenu.cpp', 'src\session.cpp', 'src\sessionfiles.cpp', 'src\jsonval.cpp','src\profileprefs.cpp','src\straywin.cpp','src\extdl.cpp','src\extlist.cpp','src\extscan.cpp','src\extpopup.cpp','src\extctl.cpp'))
$libs = @('build\obj\app\main.obj', 'build\obj\app\api.obj', 'build\obj\app\actions.obj', 'build\obj\app\browserkinds.obj','build\obj\app\uipages.obj', 'build\obj\app\toolbarcmd.obj', 'build\obj\app\renderer.obj', 'build\obj\app\updater.obj', 'build\obj\app\updfetch.obj', 'build\obj\app\updstate.obj', 'build\obj\app\updwin.obj', 'build\obj\app\uninstall.obj', 'build\obj\app\store.obj', 'build\obj\app\bookmarks.obj', 'build\obj\app\history.obj', 'build\obj\app\downloadlist.obj', 'build\obj\app\listtext.obj', 'build\obj\app\suggest.obj', 'build\obj\app\perf.obj', 'build\obj\app\crash.obj', 'build\obj\app\crashreport.obj', 'build\obj\app\userscripts.obj', 'build\obj\app\usrules.obj', 'build\obj\app\chromestate.obj', 'build\obj\app\geometry.obj', 'build\obj\app\overlay.obj', 'build\obj\app\asks.obj', 'build\obj\app\settingspage.obj', 'build\obj\app\dock.obj', 'build\obj\app\dockicons.obj', 'build\obj\app\settings.obj', 'build\obj\app\sites.obj', 'build\obj\app\commands.obj', 'build\obj\app\requests.obj', 'build\obj\app\launchargs.obj', 'build\obj\app\downloads.obj', 'build\obj\app\dljobs.obj', 'build\obj\app\fastdl.obj', 'build\obj\app\files.obj', 'build\obj\app\proxies.obj', 'build\obj\app\secrets.obj', 'build\obj\app\passwords.obj', 'build\obj\app\permissions.obj', 'build\obj\app\newtab.obj', 'build\obj\app\engines.obj', 'build\obj\app\tabs.obj', 'build\obj\app\webrules.obj', 'build\obj\app\sleep.obj', 'build\obj\app\clearing.obj', 'build\obj\app\perfpanel.obj', 'build\obj\app\reactions.obj', 'build\obj\app\proxyconn.obj', 'build\obj\app\pageeffects.obj', 'build\obj\app\popups.obj','build\obj\app\pwcapture.obj','build\obj\app\winui.obj','build\obj\app\menuacc.obj','build\obj\app\ctxmenu.obj', 'build\obj\app\session.obj', 'build\obj\app\sessionfiles.obj', 'build\obj\app\jsonval.obj', 'build\obj\app\profileprefs.obj', 'build\obj\app\straywin.obj', 'build\obj\app\extdl.obj', 'build\obj\app\extlist.obj', 'build\obj\app\extscan.obj', 'build\obj\app\extpopup.obj', 'build\obj\app\extctl.obj', 'build\obj\app\app.res', $wrapperLib, "$cef\Release\libcef.lib",
          'comctl32.lib','crypt32.lib','delayimp.lib','gdi32.lib','gdiplus.lib','rpcrt4.lib','shlwapi.lib','wintrust.lib','ws2_32.lib',
          'user32.lib','oleacc.lib','oleaut32.lib','ole32.lib','shell32.lib','advapi32.lib','dwmapi.lib','uuid.lib','winhttp.lib','bcrypt.lib')
Remove-Item build\app\NeonNet.lib, build\app\NeonNet.exp -ErrorAction SilentlyContinue
# winhttp/bcrypt are only used by the updater in the browser process; delay-loading keeps them
# out of sandboxed sub-processes, which also load NeonNet.dll
Run link (@('/nologo','/DLL','/OUT:build\app\NeonNet.dll','/IMPLIB:build\obj\app\NeonNet.lib','/SUBSYSTEM:WINDOWS','/OPT:REF','/OPT:ICF',
            '/DELAYLOAD:libcef.dll','/DELAYLOAD:winhttp.dll','/DELAYLOAD:bcrypt.dll') + $libs)

# --- 3. runtime files + NeonNet.exe (renamed CEF bootstrap with our icon/version) ---
Write-Host '== app folder'
$bin = 'chrome_elf.dll','d3dcompiler_47.dll','dxcompiler.dll','libcef.dll','v8_context_snapshot.bin','vk_swiftshader.dll','vk_swiftshader_icd.json','vulkan-1.dll'
foreach ($f in $bin) {
    $s = "$cef\Release\$f"; $d = "build\app\$f"
    if (-not (Test-Path $d) -or (Get-Item $s).LastWriteTime -ne (Get-Item $d).LastWriteTime) { Copy-Item $s $d -Force }
}
Copy-Item "$cef\Resources\*" build\app -Recurse -Force
# license notices that must ship with the binaries
Copy-Item "$cef\LICENSE.txt" build\app\LICENSE-CEF.txt -Force
Copy-Item "$cef\CREDITS.html" build\app\CREDITS.html -Force
Copy-Item "$root\THIRD_PARTY_NOTICES.md" build\app\THIRD_PARTY_NOTICES.md -Force
if (Test-Path "$root\LICENSE") { Copy-Item "$root\LICENSE" build\app\LICENSE.txt -Force }
if (-not (Test-Path build\rescopy.exe)) {
    & cl /nologo /O2 /MT /EHsc /DUNICODE /D_UNICODE tools\rescopy.cpp /Fobuild\obj\ /Febuild\rescopy.exe user32.lib | Out-Null
    if ($LASTEXITCODE -ne 0) { throw 'rescopy build failed' }
}
Copy-Item "$cef\Release\bootstrap.exe" build\app\NeonNet.exe -Force
Run build\rescopy.exe @('build\app\NeonNet.dll', 'build\app\NeonNet.exe')

if ($NoInstaller) { return }

# --- 4. installer: setup stub + zip payload appended + footer ---
Write-Host '== installer'
Push-Location installer; Run rc @('/nologo', '/fo', '..\build\obj\setup.res', 'setup.rc'); Pop-Location
Run cl @('/nologo','/O2','/MT','/EHsc','/std:c++17','/DUNICODE','/D_UNICODE','/Fobuild\obj\','/Febuild\setup-stub.exe',
         'installer\setup.cpp','build\obj\setup.res','/link','/SUBSYSTEM:WINDOWS',
         'user32.lib','gdi32.lib','ole32.lib','shell32.lib','shlwapi.lib','advapi32.lib','uuid.lib')
$zip = "$root\build\payload.zip"
Remove-Item $zip -ErrorAction SilentlyContinue
Push-Location build\app; Run tar @('-a', '-c', '-f', $zip, '*'); Pop-Location
$out = "$root\dist\NeonNet-Setup.exe"
$fs = [System.IO.File]::Create($out)
foreach ($part in "$root\build\setup-stub.exe", $zip) { $b = [System.IO.File]::OpenRead($part); $b.CopyTo($fs); $b.Close() }
$len = (Get-Item $zip).Length
$fs.Write([BitConverter]::GetBytes([UInt64]$len), 0, 8)
$fs.Write([System.Text.Encoding]::ASCII.GetBytes('NEONPAK1'), 0, 8)
$fs.Close()

# checksum file for the auto-updater; upload it to the release next to the installer
$hash = (Get-FileHash $out -Algorithm SHA256).Hash.ToLower()
[System.IO.File]::WriteAllText("$out.sha256", "$hash  NeonNet-Setup.exe`n", [System.Text.Encoding]::ASCII)

Get-Item build\app\NeonNet.exe, build\app\NeonNet.dll, $out, "$out.sha256" | Format-Table Name, @{n='MB';e={[math]::Round($_.Length/1MB,1)}}
