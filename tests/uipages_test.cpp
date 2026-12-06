// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// Tests of the page table (uipages.h) against the files it serves: every page embedded in app.rc
// is in the table with its own resource id, every page file in ui\ is embedded, and the aliases and
// unknown paths answer as they should. Reads ui\, src\app.rc and src\resource.h, so it runs from the
// repository root. Run with: build.ps1 -Test
#include "uipages.h"
#include "test.h"
#include "resource.h"
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>

namespace {

// The IDR_* names and their numbers, from the #define lines of src\resource.h.
std::map<std::string, int> ResourceNumbers() {
    std::map<std::string, int> numbers;
    std::ifstream in("src\\resource.h");
    std::string line;
    while (std::getline(in, line)) {
        std::istringstream words(line);
        std::string define, name;
        long value = 0;
        if ((words >> define >> name >> value) && define == "#define" && name.rfind("IDR_", 0) == 0)
            numbers[name] = (int)value;
    }
    return numbers;
}

struct Embedded {
    std::string idr;      // IDR_NAME
    std::string file;     // the html file name, e.g. settings.html
};

// Every line of src\app.rc of the form IDR_NAME RCDATA "..\\ui\\<file>.html".
std::vector<Embedded> EmbeddedPages() {
    std::vector<Embedded> pages;
    std::ifstream in("src\\app.rc");
    std::string line;
    while (std::getline(in, line)) {
        const size_t open = line.find('"');
        const size_t close = line.rfind('"');
        if (open == std::string::npos || close <= open) continue;
        std::istringstream words(line.substr(0, open));
        std::string idr, type;
        if (!(words >> idr >> type) || type != "RCDATA" || idr.rfind("IDR_", 0) != 0) continue;
        const std::string target = line.substr(open + 1, close - open - 1);
        const size_t slash = target.rfind('\\');
        const std::string file = slash == std::string::npos ? target : target.substr(slash + 1);
        if (file.size() > 5 && file.compare(file.size() - 5, 5, ".html") == 0) pages.push_back({ idr, file });
    }
    return pages;
}

std::wstring Wide(const std::string& s) { return std::wstring(s.begin(), s.end()); }

// Every embedded html page is in the table, served by its own resource id.
static void EmbeddedPagesAreServed() {
    const std::map<std::string, int> numbers = ResourceNumbers();
    const std::vector<Embedded> pages = EmbeddedPages();
    CHECK(!pages.empty());
    for (const Embedded& page : pages) {
        auto it = numbers.find(page.idr);
        if (it == numbers.end()) {
            printf("no #define for %s in src\\resource.h\n", page.idr.c_str());
            CHECK(false);
            continue;
        }
        const int served = uipages::ResourceFor(Wide(page.file));
        if (served != it->second) printf("page %s (%s) is served as %d, not %d\n", page.file.c_str(), page.idr.c_str(), served, it->second);
        CHECK(served == it->second);
    }
}

// Every html file in ui\ is embedded in app.rc, so none of them can be missing from the table.
static void EveryUiPageIsEmbedded() {
    std::set<std::string> embedded;
    for (const Embedded& page : EmbeddedPages()) embedded.insert(page.file);
    int files = 0;
    for (const auto& entry : std::filesystem::directory_iterator("ui")) {
        if (!entry.is_regular_file() || entry.path().extension() != ".html") continue;
        const std::string name = entry.path().filename().string();
        files++;
        if (!embedded.count(name)) printf("ui page not embedded in app.rc: %s\n", name.c_str());
        CHECK(embedded.count(name) == 1);
    }
    CHECK(files > 0);
}

// The table's paths: each is served, the aliases agree, and paths that are not pages give 0.
static void PagesAndAliases() {
    const wchar_t* paths[] = { L"chrome.html", L"newtab.html", L"", L"history.html", L"bookmarks.html", L"downloads.html",
                               L"settings.html", L"performance.html", L"warning.html", L"error.html", L"passwords.html",
                               L"permissions.html", L"extensions.html", L"userscripts.html" };
    for (const wchar_t* path : paths) {
        const int id = uipages::ResourceFor(path);
        if (!id) printf("table path has no resource: \"%ls\"\n", path);
        CHECK(id != 0);
    }
    CHECK(uipages::ResourceFor(L"") == uipages::ResourceFor(L"newtab.html"));
    CHECK(uipages::ResourceFor(L"") == IDR_NEWTAB);
    CHECK(uipages::ResourceFor(L"userscripts.html") == uipages::ResourceFor(L"extensions.html"));
    CHECK(uipages::ResourceFor(L"extensions.html") == IDR_EXTENSIONS);

    const wchar_t* unknown[] = { L"nosuch.html", L"settings.htm", L"Settings.html", L"../settings.html", L"api/settings", L"settings.html/" };
    for (const wchar_t* path : unknown) {
        if (uipages::ResourceFor(path)) printf("unknown path is served: \"%ls\"\n", path);
        CHECK(uipages::ResourceFor(path) == 0);
    }
}

}  // namespace

void UiPagesTests() {
    EmbeddedPagesAreServed();
    EveryUiPageIsEmbedded();
    PagesAndAliases();
}
