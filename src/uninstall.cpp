// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// The Windows side of an uninstall and of the incognito folder purge. See uninstall.h.

#include "uninstall.h"

#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>

#include "browserreg.h"
#include "resource.h"

namespace uninstall {
namespace {

std::wstring KnownFolder(REFKNOWNFOLDERID id) {
    PWSTR p = nullptr; std::wstring r;
    if (SUCCEEDED(SHGetKnownFolderPath(id, 0, nullptr, &p))) r = p;
    CoTaskMemFree(p);
    return r;
}

bool IsElevated() {
    HANDLE t = nullptr; TOKEN_ELEVATION e{}; DWORD n = 0; bool r = false;
    if (OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &t)) {
        r = GetTokenInformation(t, TokenElevation, &e, sizeof(e), &n) && e.TokenIsElevated;
        CloseHandle(t);
    }
    return r;
}

bool SameDir(const std::wstring& a, const std::wstring& b) {
    if (a.empty() || b.empty()) return false;
    std::wstring x = a, y = b;
    while (x.size() > 3 && x.back() == L'\\') x.pop_back();
    while (y.size() > 3 && y.back() == L'\\') y.pop_back();
    return _wcsicmp(x.c_str(), y.c_str()) == 0;
}

// The part of a folder path after its last backslash.
std::wstring LeafOf(std::wstring dir) {
    while (dir.size() > 3 && dir.back() == L'\\') dir.pop_back();
    const size_t slash = dir.find_last_of(L'\\');
    return slash == std::wstring::npos ? dir : dir.substr(slash + 1);
}

// The cmd.exe commands that take the program out of its folder once this process has exited. A folder
// the installer made (named NeonNet) goes whole. A folder the user picked and named otherwise may have
// had other things put in it since, so only the files of the program are deleted, and the folder itself
// only if nothing else is left in it.
std::wstring RemoveProgramFolder(const std::wstring& dir) {
    if (_wcsicmp(LeafOf(dir).c_str(), APP_DIR_NAME) == 0) return L" & rmdir /s /q \"" + dir + L"\"";
    static const wchar_t* const files[] = {
        L"NeonNet.exe", L"NeonNet.dll", L"libcef.dll", L"chrome_elf.dll", L"d3dcompiler_47.dll", L"dxcompiler.dll",
        L"libEGL.dll", L"libGLESv2.dll", L"vk_swiftshader.dll", L"vk_swiftshader_icd.json", L"vulkan-1.dll",
        L"chrome_100_percent.pak", L"chrome_200_percent.pak", L"resources.pak", L"icudtl.dat",
        L"v8_context_snapshot.bin", L"snapshot_blob.bin", L"LICENSE.txt", L"LICENSE-CEF.txt", L"CREDITS.html",
        L"THIRD_PARTY_NOTICES.md" };
    std::wstring cmd;
    for (const wchar_t* f : files) cmd += L" & del /f /q \"" + dir + L"\\" + f + L"\"";
    cmd += L" & rmdir /s /q \"" + dir + L"\\locales\"";
    cmd += L" & rmdir \"" + dir + L"\"";   // not /s: it stays when something else is in it
    return cmd;
}

}  // namespace

void PurgeDir(const std::wstring& dir) {
    if (dir.size() < 20) return;   // never a drive root or a short path by mistake
    std::wstring from = dir; from.push_back(L'\0');
    SHFILEOPSTRUCTW op{};
    op.wFunc = FO_DELETE;
    op.pFrom = from.c_str();
    op.fFlags = FOF_NOCONFIRMATION | FOF_NOERRORUI | FOF_SILENT;
    SHFileOperationW(&op);
}

int Run(const Env& env) {
    const bool machine = env.machine;
    // An install for all users has to be removed with administrator rights: ask Windows for them and run again.
    if (machine && !IsElevated()) {
        wchar_t exe[MAX_PATH]; GetModuleFileNameW(nullptr, exe, MAX_PATH);
        SHELLEXECUTEINFOW sei{ sizeof(sei) };
        sei.lpVerb = L"runas"; sei.lpFile = exe; sei.lpParameters = L"--uninstall"; sei.nShow = SW_SHOWNORMAL;
        if (!ShellExecuteExW(&sei)) MessageBoxW(nullptr, L"NeonNet is installed for all users. Removing it needs administrator rights.", L"NeonNet uninstall", MB_OK | MB_ICONWARNING);
        return 0;
    }
    if (MessageBoxW(nullptr, L"Uninstall NeonNet from this computer?", L"NeonNet uninstall",
                    MB_YESNO | MB_ICONQUESTION) != IDYES) return 0;
    bool wipe = MessageBoxW(nullptr, machine ? L"Also delete your own browsing data (history, cookies, saved logins)?\nOther users of this computer keep theirs."
                                             : L"Also delete browsing data (history, cookies, saved logins)?",
                            L"NeonNet uninstall", MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) == IDYES;
    std::wstring installDir = env.installDir;
    if (installDir.empty()) installDir = env.localAppData + L"\\Programs\\" + APP_DIR_NAME;
    DeleteFileW((KnownFolder(machine ? FOLDERID_CommonPrograms : FOLDERID_Programs) + L"\\" + SHORTCUT_NAME).c_str());
    DeleteFileW((KnownFolder(machine ? FOLDERID_PublicDesktop : FOLDERID_Desktop) + L"\\" + SHORTCUT_NAME).c_str());
    if (machine) { RegDeleteTreeW(HKEY_LOCAL_MACHINE, UNINSTALL_KEY); browserreg::Unregister(HKEY_LOCAL_MACHINE); }
    RegDeleteTreeW(HKEY_CURRENT_USER, UNINSTALL_KEY);
    browserreg::Unregister(HKEY_CURRENT_USER);   // the browser entry this user may have added from the settings page
    RegDeleteTreeW(HKEY_CURRENT_USER, REG_KEY);

    const std::wstring& local = env.localAppData;
    std::wstring script = L"/c timeout /t 3 /nobreak >nul";
    if (SameDir(env.selfDir, installDir) && installDir.size() > 12) script += RemoveProgramFolder(installDir);
    script += L" & rmdir /s /q \"" + local + L"\\" + APP_DIR_NAME + L"\\Updates\"";
    if (wipe) script += L" & rmdir /s /q \"" + local + L"\\" + APP_DIR_NAME + L"\"";
    // Tell the user first: the folder cannot be deleted while this program is still running, and the cleanup
    // below only waits a few seconds, so it must start after the message was dismissed.
    MessageBoxW(nullptr, L"NeonNet has been removed.", L"NeonNet uninstall", MB_OK | MB_ICONINFORMATION);
    if (script.find(L"rmdir") != std::wstring::npos) {
        wchar_t sys[MAX_PATH]; GetSystemDirectoryW(sys, MAX_PATH);
        ShellExecuteW(nullptr, L"open", (std::wstring(sys) + L"\\cmd.exe").c_str(), script.c_str(), sys, SW_HIDE);
    }
    return 0;
}

}  // namespace uninstall
