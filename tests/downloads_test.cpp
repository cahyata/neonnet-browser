// Tests for downloads. Run with: build.ps1 -Test

#include "store.h"
#include "test.h"

namespace {

void WhatMayBeOpened() {
    auto opens = [](const wchar_t* name) { return store::DownloadOpenable(std::wstring(L"C:\\Downloads\\") + name); };
    for (const wchar_t* name : { L"report.pdf", L"photo.JPG", L"song.mp3", L"movie.mkv", L"notes.txt", L"archive.zip", L"README", L"my.setup.guide.docx",
                                 L"page.html", L"a file with spaces.png", L"trailing.dot.pdf." })
        CHECK(opens(name));
    for (const wchar_t* name : { L"setup.exe", L"SETUP.EXE", L"run.bat", L"run.cmd", L"install.msi", L"script.ps1", L"script.vbs", L"a.js", L"shortcut.lnk",
                                 L"change.reg", L"lib.dll", L"app.jar", L"script.py", L"script.pyw", L"addin.xll", L"app.msixbundle", L"app.appxbundle",
                                 L"app.appref-ms", L"fix.diagcab", L"x.settingcontent-ms", L"x.search-ms", L"remote.rdp", L"help.chm", L"photo.jpg.exe" })
        CHECK(!opens(name));
    // Windows ignores dots and spaces at the end of a name, so these are the programs themselves
    for (const wchar_t* name : { L"setup.exe.", L"setup.exe ", L"setup.exe...", L"setup.cmd. .", L"run.bat . ", L"script.py." })
        CHECK(!opens(name));
    CHECK(!opens(L"notes.txt:hidden.exe"));
    CHECK(!opens(L"setup.exe::$DATA"));
    CHECK(!opens(L"..."));
    CHECK(!opens(L""));
}

}  // namespace

void DownloadsTests() {
    WhatMayBeOpened();
}
