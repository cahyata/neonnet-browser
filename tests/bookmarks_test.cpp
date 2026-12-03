// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// Tests of the bookmark list and its rules (bookmarks.h): adding, folders, deleting a subtree,
// moving, the text file, and the Netscape HTML exports of Chrome and Firefox.
// Run with: build.ps1 -Test
#include "bookmarks.h"
#include "test.h"
#include <string>
#include <vector>

namespace {

const long long T = 1600000000000LL;

struct Fixture {
    long long next = 1;
    bookmarks::List list{ [this] { return next++; } };
};

const bookmarks::Item* ItemById(const bookmarks::List& list, long long id) {
    for (const bookmarks::Item& e : list.Items()) if (e.id == id) return &e;
    return nullptr;
}

const bookmarks::Item* ItemByUrl(const bookmarks::List& list, const std::wstring& url) {
    for (const bookmarks::Item& e : list.Items()) if (!e.folder && e.url == url) return &e;
    return nullptr;
}

long long FolderId(const bookmarks::List& list, const std::wstring& title, const std::wstring& parent) {
    for (const bookmarks::Item& e : list.Items())
        if (e.folder && e.title == title && e.parent == parent) return e.id;
    return 0;
}

std::wstring ParentOf(const bookmarks::List& list, const std::wstring& url) {
    const bookmarks::Item* e = ItemByUrl(list, url);
    return e ? e->parent : L"<missing>";
}

void AddDedupesPerParentAndCreatesFolders() {
    Fixture f;
    const long long a = f.list.Add(L"https://a.test/", L"A", L"Work/News", T);
    CHECK(a != 0);
    CHECK(f.list.Size() == 3);   // Work, News, the bookmark
    CHECK(FolderId(f.list, L"Work", L"") != 0);
    CHECK(FolderId(f.list, L"News", L"Work") != 0);
    CHECK(ItemById(f.list, a) && ItemById(f.list, a)->parent == L"Work/News");
    CHECK(ItemById(f.list, a) && ItemById(f.list, a)->time == T);

    // The same address in the same parent, in another case, is not added twice.
    CHECK(f.list.Add(L"https://a.test/", L"Other title", L"work/news", T + 5) == a);
    CHECK(f.list.Size() == 3);

    // The same address in another parent is a second bookmark.
    const long long b = f.list.Add(L"https://a.test/", L"A", L"Work/Other", T);
    CHECK(b != 0 && b != a);
    CHECK(f.list.Size() == 5);   // folder Other and the bookmark

    // a root add is a third bookmark: copies in folders do not answer for it ...
    const long long r = f.list.Add(L"https://a.test/", L"Root", L"", T);
    CHECK(r != 0 && r != a && r != b);
    CHECK(f.list.Size() == 6);
    // ... and a second root add of the same address finds the first
    CHECK(f.list.Add(L"https://a.test/", L"Again", L"", T) == r);
    CHECK(f.list.Size() == 6);

    CHECK(f.list.Add(L"javascript:alert(1)", L"Bad", L"", T) == 0);
    CHECK(f.list.Add(L"https://neonnet.ui/x", L"Own", L"", T) == 0);
}

void EmptyTitleFallsBackToTheUrl() {
    Fixture f;
    const long long id = f.list.Add(L"https://x.test/", L"", L"", T);
    CHECK(id != 0);
    CHECK(ItemById(f.list, id) && ItemById(f.list, id)->title == L"https://x.test/");
}

void FolderNamesAreCleaned() {
    CHECK(bookmarks::CleanFolderName(L"  a/b\\c  ") == L"a-b-c");
    CHECK(bookmarks::CleanFolderName(L"a\tb") == L"a b");
    CHECK(bookmarks::CleanFolderName(L"   ").empty());
    const std::wstring longName(130, L'x');
    CHECK(bookmarks::CleanFolderName(longName).size() == 120);
    CHECK(bookmarks::CleanParentPath(L" /A//B/ ") == L"A/B");
    CHECK(bookmarks::CleanParentPath(L"").empty());
    CHECK(bookmarks::JoinPath(L"", L"x") == L"x");
    CHECK(bookmarks::JoinPath(L"a", L"b") == L"a/b");
}

void FoldersAreUniquePerParentWithoutCase() {
    Fixture f;
    const long long work = f.list.AddFolder(L"Work", L"", T);
    CHECK(work != 0);
    CHECK(f.list.AddFolder(L"work", L"", T) == 0);
    CHECK(f.list.Size() == 1);
    CHECK(f.list.AddFolder(L"WORK", L"Other", T) != 0);
    CHECK(f.list.Size() == 3);   // Other, WORK in Other
    CHECK(f.list.AddFolder(L"", L"", T) == 0);
    CHECK(f.list.AddFolder(L"  ", L"", T) == 0);
}

void DeletingAFolderTakesItsSubtree() {
    Fixture f;
    f.list.Add(L"https://root.test/", L"Root", L"", T);
    const long long work = f.list.AddFolder(L"Work", L"", T);
    f.list.Add(L"https://w.test/", L"W", L"Work", T);
    f.list.Add(L"https://n.test/", L"N", L"Work/News", T);
    f.list.Add(L"https://d.test/", L"D", L"Work/News/Deep", T);
    f.list.Add(L"https://keep.test/", L"Keep", L"Other", T);
    CHECK(f.list.Size() == 9);
    CHECK(work != 0 && f.list.Delete(work));
    CHECK(f.list.Find(L"https://w.test/") == 0);
    CHECK(f.list.Find(L"https://n.test/") == 0);
    CHECK(f.list.Find(L"https://d.test/") == 0);
    CHECK(f.list.Find(L"https://keep.test/") != 0);
    CHECK(f.list.Find(L"https://root.test/") != 0);
    CHECK(FolderId(f.list, L"Work", L"") == 0);
    const long long keep = f.list.Find(L"https://keep.test/");
    CHECK(keep != 0 && f.list.Delete(keep) && f.list.Find(L"https://keep.test/") == 0);
    CHECK(!f.list.Delete(999999));
}

void RenamingOrMovingAFolderRewritesItsChildren() {
    Fixture f;
    const long long work = f.list.AddFolder(L"Work", L"", T);
    const long long news = f.list.AddFolder(L"News", L"Work", T);
    const long long page = f.list.Add(L"https://page.test/", L"Page", L"Work/News", T);
    CHECK(work && news && page);

    CHECK(f.list.Edit(work, L"Office", L"", L"", true, T));
    CHECK(FolderId(f.list, L"Office", L"") == work);
    CHECK(FolderId(f.list, L"News", L"Office") == news);
    CHECK(ParentOf(f.list, L"https://page.test/") == L"Office/News");

    const long long other = f.list.AddFolder(L"Other", L"", T);
    CHECK(other && f.list.Edit(news, L"News", L"", L"Other", true, T));
    CHECK(FolderId(f.list, L"News", L"Other") == news);
    CHECK(ParentOf(f.list, L"https://page.test/") == L"Other/News");
}

void AFolderCannotMoveIntoItselfOrTakeATakenName() {
    Fixture f;
    const long long work = f.list.AddFolder(L"Work", L"", T);
    const long long news = f.list.AddFolder(L"News", L"Work", T);
    CHECK(work && news);
    CHECK(!f.list.Edit(work, L"Work", L"", L"Work", true, T));
    CHECK(!f.list.Edit(work, L"Work", L"", L"Work/News", true, T));
    CHECK(!f.list.Edit(work, L"  ", L"", L"", false, T));

    const long long other = f.list.AddFolder(L"Other", L"", T);
    CHECK(other && f.list.AddFolder(L"News", L"Other", T) != 0);
    CHECK(!f.list.Edit(news, L"News", L"", L"Other", true, T));
}

void EditingABookmarkChecksItsAddress() {
    Fixture f;
    const long long id = f.list.Add(L"https://ok.test/", L"OK", L"", T);
    CHECK(id != 0);
    CHECK(!f.list.Edit(id, L"T", L"javascript:alert(1)", L"", true, T));
    CHECK(!f.list.Edit(id, L"T", L"https://neonnet.ui/x", L"", true, T));
    CHECK(ItemById(f.list, id) && ItemById(f.list, id)->url == L"https://ok.test/");

    CHECK(f.list.Edit(id, L"New", L"https://new.test/", L"Folder", true, T));
    CHECK(ItemById(f.list, id) && ItemById(f.list, id)->title == L"New");
    CHECK(ItemById(f.list, id) && ItemById(f.list, id)->url == L"https://new.test/");
    CHECK(ItemById(f.list, id) && ItemById(f.list, id)->parent == L"Folder");
    CHECK(FolderId(f.list, L"Folder", L"") != 0);

    CHECK(f.list.Edit(id, L"", L"https://newer.test/", L"Folder", true, T));
    CHECK(ItemById(f.list, id) && ItemById(f.list, id)->title == L"https://newer.test/");
    CHECK(f.list.Edit(id, L"File", L"file:///C:/x.html", L"", true, T));
    CHECK(!f.list.Edit(999999, L"T", L"https://x.test/", L"", true, T));
}

void ExportThenImportKeepsTheList() {
    Fixture a;
    a.list.AddFolder(L"Work", L"", T);
    a.list.Add(L"https://x.test/?a=1&b=2", L"A & B <tag> \"q\"", L"Work", T + 1000);
    a.list.Add(L"https://root.test/", L"Root", L"", T + 2000);

    const std::string html = a.list.ExportHtml(T + 10000);
    CHECK(html.find("PERSONAL_TOOLBAR_FOLDER=\"true\"") != std::string::npos);
    CHECK(html.find("A &amp; B &lt;tag&gt; &quot;q&quot;") != std::string::npos);

    Fixture b;
    int marks = 0, folders = 0;
    CHECK(b.list.ImportHtml(html, T + 20000, marks, folders));
    CHECK(marks == 2);
    CHECK(folders == 1);   // the toolbar folder maps to the root
    CHECK(b.list.Size() == a.list.Size());

    for (const bookmarks::Item& e : a.list.Items()) {
        bool found = false;
        for (const bookmarks::Item& got : b.list.Items()) {
            if (got.folder != e.folder || got.title != e.title || got.parent != e.parent || got.url != e.url) continue;
            found = got.time == e.time;
        }
        CHECK(found);
    }
}

void ImportAChromeExport() {
    const std::string html =
        "<!DOCTYPE NETSCAPE-Bookmark-file-1>\n"
        "<META HTTP-EQUIV=\"Content-Type\" CONTENT=\"text/html; charset=UTF-8\">\n"
        "<DL><p>\n"
        "    <DT><H3 ADD_DATE=\"1600000000\" PERSONAL_TOOLBAR_FOLDER=\"true\">Bookmarks bar</H3>\n"
        "    <DL><p>\n"
        "        <DT><A HREF=\"https://one.test/?a=1&amp;b=2\" ADD_DATE=\"1600000001\">One &amp; Two</A>\n"
        "        <DT><H3 ADD_DATE=\"1600000002\">Folder &amp; Stuff</H3>\n"
        "        <DL><p>\n"
        "            <DT><A HREF=\"https://two.test/\" ADD_DATE=\"1600000003\">Two &#39;quoted&#39; &#x1F600;</A>\n"
        "            <DT><A HREF=\"https://no-date.test/\">No date</A>\n"
        "        </DL><p>\n"
        "    </DL><p>\n"
        "    <DT><A HREF=\"https://root.test/\" ADD_DATE=\"1600000004\">Root</A>\n"
        "</DL><p>\n";
    const long long now = 1700000000000LL;
    Fixture f;
    int marks = 0, folders = 0;
    CHECK(f.list.ImportHtml(html, now, marks, folders));
    CHECK(marks == 4);
    CHECK(folders == 1);
    CHECK(f.list.Find(L"https://one.test/?a=1&b=2") != 0);
    CHECK(f.list.Find(L"https://root.test/") != 0);
    CHECK(f.list.Find(L"https://no-date.test/") != 0);
    CHECK(FolderId(f.list, L"Folder & Stuff", L"") != 0);
    CHECK(ParentOf(f.list, L"https://two.test/") == L"Folder & Stuff");

    const bookmarks::Item* one = ItemByUrl(f.list, L"https://one.test/?a=1&b=2");
    CHECK(one && one->title == L"One & Two");
    CHECK(one && one->parent.empty() && one->time == 1600000001000LL);
    const bookmarks::Item* two = ItemByUrl(f.list, L"https://two.test/");
    CHECK(two && two->title == L"Two 'quoted' \xD83D\xDE00");
    const bookmarks::Item* undated = ItemByUrl(f.list, L"https://no-date.test/");
    CHECK(undated && undated->time == now);

    // The same file a second time adds nothing.
    CHECK(f.list.ImportHtml(html, now, marks, folders));
    CHECK(marks == 0 && folders == 0);
    CHECK(f.list.Size() == 5);
}

void ImportAFirefoxExport() {
    const std::string html =
        "<!DOCTYPE NETSCAPE-Bookmark-file-1>\n"
        "<DL><p>\n"
        "    <DT><H3 ADD_DATE=\"1500000000\" LAST_MODIFIED=\"1500000000\">Bookmarks Menu</H3>\n"
        "    <DL><p>\n"
        "        <DT><H3 ADD_DATE=\"1500000001\" PERSONAL_TOOLBAR_FOLDER=\"true\">Bookmarks Toolbar</H3>\n"
        "        <DL><p>\n"
        "            <DT><A HREF=\"https://toolbar.test/\" ADD_DATE=\"1500000002\">Toolbar</A>\n"
        "        </DL><p>\n"
        "        <DT><A HREF=\"https://menu.test/\" ADD_DATE=\"1500000003\">Menu</A>\n"
        "    </DL><p>\n"
        "</DL><p>\n";
    Fixture f;
    int marks = 0, folders = 0;
    CHECK(f.list.ImportHtml(html, T, marks, folders));
    CHECK(marks == 2);
    // current behaviour: a PERSONAL_TOOLBAR_FOLDER that is not at the top is an ordinary folder.
    CHECK(folders == 2);
    CHECK(FolderId(f.list, L"Bookmarks Menu", L"") != 0);
    CHECK(FolderId(f.list, L"Bookmarks Toolbar", L"Bookmarks Menu") != 0);
    CHECK(ParentOf(f.list, L"https://toolbar.test/") == L"Bookmarks Menu/Bookmarks Toolbar");
    CHECK(ParentOf(f.list, L"https://menu.test/") == L"Bookmarks Menu");
}

std::string Utf16Le(const std::string& text) {
    std::string out = { '\xFF', '\xFE' };
    for (char c : text) { out += c; out += '\0'; }
    return out;
}

void ImportUtf16() {
    const std::string html = Utf16Le("<DL><p><DT><A HREF=\"https://u.test/\" ADD_DATE=\"1600000000\">U</A></DL><p>");
    Fixture f;
    int marks = 0, folders = 0;
    CHECK(f.list.ImportHtml(html, T, marks, folders));
    CHECK(marks == 1 && folders == 0);
    CHECK(f.list.Find(L"https://u.test/") != 0);
    CHECK(f.list.ImportHtml("", T, marks, folders) == false);
    CHECK(marks == 0 && folders == 0);
}

void ParseAndSerializeRoundTrip() {
    Fixture a;
    a.list.AddFolder(L"Work", L"", T);
    a.list.Add(L"https://x.test/", L"back\\slash\ttab", L"Work", T + 1000);
    const std::string text = a.list.Serialize();
    // current behaviour: a title's control characters are already spaces by Add(), so the only
    // escapes in the file are a real backslash.
    CHECK(text.find("\\\\") != std::string::npos);
    CHECK(text.find("folder://") != std::string::npos);

    Fixture b;
    CHECK(b.list.Parse(text));
    CHECK(b.list.Size() == a.list.Size());
    for (const bookmarks::Item& e : a.list.Items()) {
        bool found = false;
        for (const bookmarks::Item& got : b.list.Items())
            if (got.folder == e.folder && got.title == e.title && got.parent == e.parent && got.url == e.url)
                found = got.time == e.time;
        CHECK(found);
    }
}

void ParseReportsWhatItDoesNotUnderstand() {
    Fixture f;
    CHECK(!f.list.Parse("not a line\n"));
    CHECK(f.list.Size() == 0);
    CHECK(!f.list.Parse("0\thttps://x.test/\tT\n"));
    CHECK(f.list.Size() == 0);
    CHECK(!f.list.Parse("\thttps://x.test/\tT\n"));
    CHECK(f.list.Size() == 0);
    CHECK(!f.list.Parse("1\tfolder://\t\n"));
    CHECK(!f.list.Parse("0\tfolder://\tName\n"));
    CHECK(f.list.Size() == 0);
    CHECK(f.list.Parse("1\tfolder://\tName\n"));
    CHECK(f.list.Size() == 1);

    // A bad line is skipped, the good ones stay.
    CHECK(!f.list.Parse("bad\n2\thttps://ok.test/\tOK\n"));
    CHECK(f.list.Size() == 1);
    CHECK(f.list.Find(L"https://ok.test/") != 0);
}

void ParseAddsTheFoldersAParentPathNeeds() {
    Fixture f;
    CHECK(f.list.Parse("2\thttps://a.test/\tA\tWork/News\n"));
    CHECK(f.list.Size() == 1);
    f.list.EnsureFolders();
    CHECK(f.list.Size() == 3);
    CHECK(FolderId(f.list, L"Work", L"") != 0);
    CHECK(FolderId(f.list, L"News", L"Work") != 0);
    CHECK(ParentOf(f.list, L"https://a.test/") == L"Work/News");

    Fixture g;
    CHECK(g.list.Parse("1\tfolder://\tWork\n2\tfolder://\tNews\tWork\n"));
    CHECK(g.list.Size() == 2);
    CHECK(FolderId(g.list, L"News", L"Work") != 0);
}

void JsonAndBarJson() {
    Fixture f;
    const long long work = f.list.AddFolder(L"Work", L"", T);
    f.list.Add(L"https://x.test/", L"A <B>", L"Work", T);
    const std::string json = f.list.Json();
    CHECK(json.find("\"folder\":true") != std::string::npos);
    CHECK(json.find("\"folder\":false") != std::string::npos);
    CHECK(json.find("A \\u003cB>") != std::string::npos);
    const std::string bar = f.list.BarJson(L"");
    CHECK(bar.find("\"id\":" + std::to_string(work)) != std::string::npos);
    CHECK(bar.find("\"path\":\"Work\"") != std::string::npos);
    CHECK(f.list.BarJson(L"Work").find("\"url\":\"https://x.test/\"") != std::string::npos);
}

void TheSharedAddressRule() {
    CHECK(bookmarks::Recordable(L"https://x.test/"));
    CHECK(bookmarks::Recordable(L"HTTP://x.test/"));
    CHECK(bookmarks::Recordable(L"file:///C:/x.html"));
    CHECK(!bookmarks::Recordable(L"javascript:alert(1)"));
    CHECK(!bookmarks::Recordable(L"https://neonnet.ui/x"));
    CHECK(bookmarks::Recordable(L"https://" + std::wstring(8180, L'a')));
    CHECK(!bookmarks::Recordable(L"https://" + std::wstring(8190, L'a')));
}

}  // namespace

void BookmarksTests() {
    AddDedupesPerParentAndCreatesFolders();
    EmptyTitleFallsBackToTheUrl();
    FolderNamesAreCleaned();
    FoldersAreUniquePerParentWithoutCase();
    DeletingAFolderTakesItsSubtree();
    RenamingOrMovingAFolderRewritesItsChildren();
    AFolderCannotMoveIntoItselfOrTakeATakenName();
    EditingABookmarkChecksItsAddress();
    ExportThenImportKeepsTheList();
    ImportAChromeExport();
    ImportAFirefoxExport();
    ImportUtf16();
    ParseAndSerializeRoundTrip();
    ParseReportsWhatItDoesNotUnderstand();
    ParseAddsTheFoldersAParentPathNeeds();
    JsonAndBarJson();
    TheSharedAddressRule();
}
