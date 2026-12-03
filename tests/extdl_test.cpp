// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// Tests for the extdl module (src/extdl.h): which downloads are a Chrome Web Store extension being
// installed, and the safe name its temporary package gets. Run with: build.ps1 -Test

#include "extdl.h"
#include "test.h"
#include <string>

namespace {

const wchar_t* const ID = L"abcdefghijklmnopabcdefghijklmnop";
const wchar_t* const CRX_URL = L"https://clients2.google.com/service/update2/crx?response=redirect&prodversion=158";
const wchar_t* const STORE_PAGE = L"https://chromewebstore.google.com/detail/name/abcdefghijklmnopabcdefghijklmnop";

void TheStoreInstallIsRecognised() {
    CHECK(extdl::IsWebStoreInstall(CRX_URL, STORE_PAGE, L"application/x-chrome-extension"));
    CHECK(extdl::IsWebStoreInstall(CRX_URL, L"", L""));   // no origin, and no type
    CHECK(extdl::IsWebStoreInstall(L"https://clients2.google.com/service/update2/crx", L"", L"text/html"));
    CHECK(extdl::IsWebStoreInstall(L"https://clients2.googleusercontent.com/crx/download/a/b.crx", L"", L""));
    CHECK(extdl::IsWebStoreInstall(L"https://chromewebstore.google.com/pkg/a.crx", L"", L""));
    CHECK(extdl::IsWebStoreInstall(L"https://clients2.google.com/pkg/EXT.CRX", L"", L""));

    // the store's type on a store host is enough, and its spelling does not matter
    CHECK(extdl::IsWebStoreInstall(L"https://clients2.google.com/anything", L"", L"application/x-chrome-extension"));
    CHECK(extdl::IsWebStoreInstall(L"https://clients2.google.com/anything", L"", L" Application/X-Chrome-Extension "));
    CHECK(extdl::IsWebStoreInstall(L"https://chromewebstore.google.com/detail/x", L"", L"application/x-chrome-extension"));
    CHECK(!extdl::IsWebStoreInstall(L"https://clients2.google.com/anything", L"", L"application/x-chrome-extension; charset=utf-8"));

    // the scheme and the host, in any case, and nothing else
    CHECK(extdl::IsWebStoreInstall(L"HTTPS://CLIENTS2.GOOGLE.COM/service/update2/crx", L"", L""));
    CHECK(extdl::IsWebStoreInstall(L"https://CLIENTS2.GOOGLEUSERCONTENT.COM/x.crx", L"", L""));
    CHECK(!extdl::IsWebStoreInstall(L"http://clients2.google.com/service/update2/crx", STORE_PAGE, L"application/x-chrome-extension"));
    CHECK(!extdl::IsWebStoreInstall(L"ftp://clients2.google.com/x.crx", L"", L""));
    CHECK(!extdl::IsWebStoreInstall(L"//clients2.google.com/x.crx", L"", L""));
    CHECK(!extdl::IsWebStoreInstall(L"", L"", L"application/x-chrome-extension"));

    // a host is that host: no extra labels, no look-alikes, no login, no port, no trailing dot
    CHECK(!extdl::IsWebStoreInstall(L"https://clients2.google.com.evil.example/service/update2/crx", L"", L""));
    CHECK(!extdl::IsWebStoreInstall(L"https://clients2.googleusercontent.com.evil.example/x.crx", L"", L""));
    CHECK(!extdl::IsWebStoreInstall(L"https://sub.clients2.google.com/x.crx", L"", L""));
    CHECK(!extdl::IsWebStoreInstall(L"https://clients2.google.com./x.crx", L"", L""));
    CHECK(!extdl::IsWebStoreInstall(L"https://clients2.google.com:443/service/update2/crx", L"", L""));
    CHECK(!extdl::IsWebStoreInstall(L"https://clients2.google.com@evil.example/service/update2/crx", L"", L""));
    CHECK(!extdl::IsWebStoreInstall(L"https://evil.example/clients2.google.com/service/update2/crx", L"", L""));
    CHECK(!extdl::IsWebStoreInstall(L"https://evil.example/a.crx", L"", L"application/x-chrome-extension"));

    // the page that asked for it has to be the store too
    CHECK(!extdl::IsWebStoreInstall(CRX_URL, L"https://example.com/page", L"application/x-chrome-extension"));
    CHECK(!extdl::IsWebStoreInstall(CRX_URL, L"http://chromewebstore.google.com/detail/x", L""));
    CHECK(!extdl::IsWebStoreInstall(CRX_URL, L"https://chromewebstore.google.com.evil.example/x", L""));
    CHECK(extdl::IsWebStoreInstall(CRX_URL, L"https://CLIENTS2.GOOGLE.COM/service/update2/crx", L""));

    // a path, not a query, names the package
    CHECK(extdl::IsWebStoreInstall(L"https://clients2.google.com/a.crx?x=1", L"", L""));
    CHECK(!extdl::IsWebStoreInstall(L"https://clients2.google.com/download?file=a.crx", L"", L""));
    CHECK(!extdl::IsWebStoreInstall(L"https://clients2.google.com/service/update2/crx-notes", L"", L""));
    CHECK(!extdl::IsWebStoreInstall(L"https://clients2.google.com/", L"", L""));
}

void TheTemporaryNameIsSafe() {
    CHECK(extdl::TempName(ID) == std::wstring(ID) + L".crx");
    CHECK(extdl::TempName(std::wstring(ID) + L".crx") == std::wstring(ID) + L".crx");
    CHECK(extdl::TempName(L"ABCDEFGHIJKLMNOPABCDEFGHIJKLMNOP.CRX") == std::wstring(ID) + L".crx");
    CHECK(extdl::TempName(L"ABCDEFGHIJKLMNOPABCDEFGHIJKLMNOP.exe") == std::wstring(ID) + L".crx");

    // a name that is not an id is reduced to a plain file name
    CHECK(extdl::TempName(L"..\\..\\evil.crx") == L"evil.crx");
    CHECK(extdl::TempName(L"C:\\Users\\x\\..\\..\\evil.crx") == L"evil.crx");
    CHECK(extdl::TempName(L"../../x") == L"x.crx");
    CHECK(extdl::TempName(L"my extension (1).crx") == L"my_extension_1.crx");
    CHECK(extdl::TempName(L"a*b?c<d>e|f:g.crx") == L"a_b_c_d_e_f_g.crx");
    CHECK(extdl::TempName(L"..") == L"extension.crx");
    CHECK(extdl::TempName(L".") == L"extension.crx");
    CHECK(extdl::TempName(L"") == L"extension.crx");
    CHECK(extdl::TempName(L"folder\\") == L"extension.crx");
    CHECK(extdl::TempName(L"con") == L"extension.crx");
    CHECK(extdl::TempName(L"CON.crx") == L"extension.crx");
    CHECK(extdl::TempName(L"LPT9.txt") == L"extension.crx");
    CHECK(extdl::TempName(L"COM0") == L"COM0.crx");

    // 32 letters outside a-p are a name, not an id
    const std::wstring notId(32, L'q');
    CHECK(extdl::TempName(notId) == notId + L".crx");

    const std::wstring longName(200, L'a');
    const std::wstring cut = extdl::TempName(longName);
    CHECK(cut.size() == 68 && cut.substr(cut.size() - 4) == L".crx");

    // never a path and never something Windows reads as a device
    const wchar_t* const inputs[] = { L"..\\..\\x", L"/etc/passwd", L"C:\\x", L"a\\b/c:d", L".." };
    for (const wchar_t* in : inputs) {
        const std::wstring out = extdl::TempName(in);
        CHECK(!out.empty());
        CHECK(out.find_first_of(L"\\/:") == std::wstring::npos);
        CHECK(out != L"." && out != L"..");
        CHECK(out.size() > 4 && out.substr(out.size() - 4) == L".crx");
    }
}

}  // namespace

void ExtdlTests() {
    TheStoreInstallIsRecognised();
    TheTemporaryNameIsSafe();
}
