// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// Tests of the downloads list and its rules (downloadlist.h): create then update, the states, the
// empty-value rules, the cap, removing and clearing, the JSON with a fake disk, and the text file.
// Run with: build.ps1 -Test
#include "downloadlist.h"
#include "test.h"
#include <string>
#include <vector>

namespace {

const long long T = 1600000000000LL;

struct Fixture {
    long long next = 1;
    downloadlist::List list{ [this] { return next++; } };
};

bool Update(downloadlist::List& list, unsigned cefId, const std::wstring& url, const std::wstring& path,
            const std::wstring& name, long long total, long long received, long long speed, int state,
            int connections, const std::wstring& category, const std::vector<int>* segs, long long now,
            bool& save) {
    return list.Update(cefId, url, path, name, total, received, speed, state, connections, category, segs, now, save);
}

void ANewDownloadThenItsProgress() {
    Fixture f;
    bool save = true;
    CHECK(Update(f.list, 7, L"https://x.test/a.zip", L"", L"", 0, 0, 0, downloadlist::Active, 0, L"", nullptr, T, save));
    CHECK(save);
    CHECK(f.list.Size() == 1);
    const downloadlist::Download& d = f.list.Items().back();
    CHECK(d.id == 1 && d.time == T && d.cefId == 7);
    CHECK(d.state == downloadlist::Active && d.connections == 1);
    CHECK(d.url == L"https://x.test/a.zip");
    CHECK(d.name == L"download");           // nothing named it
    CHECK(d.category == L"General");        // from that name

    // A progress report finds the same entry and saves nothing.
    CHECK(!Update(f.list, 7, L"", L"", L"", 0, 40, 1000, downloadlist::Active, 0, L"", nullptr, T + 1, save));
    CHECK(!save);
    CHECK(f.list.Size() == 1);
    CHECK(f.list.Items().back().received == 40 && f.list.Items().back().speed == 1000);
    CHECK(f.list.Items().back().time == T);   // the start time stays
}

void FinishingClearsTheRunningState() {
    Fixture f;
    bool save = false;
    std::vector<int> segs = { 50, 50 };
    Update(f.list, 3, L"https://x.test/f.bin", L"C:\\dl\\f.bin", L"", 100, 50, 10,
           downloadlist::Active, 4, L"Video", &segs, T, save);
    CHECK(save);
    CHECK(f.list.Items().back().segs.size() == 2 && f.list.Items().back().cefId == 3);
    CHECK(f.list.Items().back().name == L"f.bin");
    CHECK(f.list.Items().back().path == L"C:\\dl\\f.bin");
    CHECK(f.list.Items().back().connections == 4 && f.list.Items().back().category == L"Video");

    CHECK(Update(f.list, 3, L"", L"", L"", 0, 100, 0, downloadlist::Complete, 0, L"", nullptr, T + 1, save));
    CHECK(save);
    const downloadlist::Download& d = f.list.Items().back();
    CHECK(d.state == downloadlist::Complete);
    CHECK(d.cefId == 0 && d.segs.empty());
    CHECK(d.received == 100 && d.total == 100);

    // current behaviour: a report for a cefId that already finished starts a second entry, because
    // the finished one no longer holds that id.
    CHECK(Update(f.list, 3, L"", L"", L"", 0, 100, 0, downloadlist::Complete, 0, L"", nullptr, T + 2, save));
    CHECK(f.list.Size() == 2);
}

void EmptyValuesKeepTheOldOnes() {
    Fixture f;
    bool save = false;
    Update(f.list, 1, L"https://x.test/a", L"C:\\dl\\a.bin", L"name.bin", 10, 0, 0,
           downloadlist::Active, 2, L"Documents", nullptr, T, save);
    Update(f.list, 1, L"", L"", L"", 0, 5, 0, downloadlist::Active, 0, L"", nullptr, T + 1, save);
    const downloadlist::Download& d = f.list.Items().back();
    CHECK(d.url == L"https://x.test/a");
    CHECK(d.path == L"C:\\dl\\a.bin");
    CHECK(d.name == L"a.bin");          // the path names it, not the name it was given
    CHECK(d.connections == 2 && d.category == L"Documents" && d.total == 10);
    CHECK(d.received == 5);
}

void TheNameComesFromThePath() {
    Fixture f;
    bool save = false;
    Update(f.list, 1, L"", L"C:\\Users\\x\\Photo.JPG", L"other.txt", 0, 0, 0,
           downloadlist::Active, 0, L"", nullptr, T, save);
    CHECK(f.list.Items().back().name == L"Photo.JPG");
    CHECK(f.list.Items().back().category == L"Images");   // from the path's name, not the given one
}

void TheConnectionCountRules() {
    Fixture f;
    bool save = false;
    Update(f.list, 1, L"https://x.test/a", L"", L"a.bin", 0, 0, 0, downloadlist::Active, 0, L"", nullptr, T, save);
    CHECK(f.list.Items().back().connections == 1);   // 0 keeps the default
    Update(f.list, 1, L"", L"", L"", 0, 0, 0, downloadlist::Active, 8, L"", nullptr, T, save);
    CHECK(f.list.Items().back().connections == 8);
    CHECK(f.list.Serialize().find("\t0\t8\t") != std::string::npos);
}

void ARunningDownloadCannotBeRemoved() {
    Fixture f;
    bool save = false;
    Update(f.list, 1, L"https://x.test/a", L"", L"a.bin", 0, 0, 0, downloadlist::Active, 0, L"", nullptr, T, save);
    const long long active = f.list.Items().back().id;
    CHECK(!f.list.Remove(active));
    CHECK(f.list.Size() == 1);
    Update(f.list, 1, L"", L"", L"", 0, 0, 0, downloadlist::Complete, 0, L"", nullptr, T + 1, save);
    CHECK(f.list.Remove(active));
    CHECK(f.list.Size() == 0);
    CHECK(!f.list.Remove(active));
}

void ClearingKeepsWhatIsRunning() {
    Fixture f;
    bool save = false;
    Update(f.list, 1, L"", L"", L"a.bin", 0, 0, 0, downloadlist::Active, 0, L"", nullptr, T, save);
    Update(f.list, 2, L"", L"", L"b.bin", 0, 0, 0, downloadlist::Complete, 0, L"", nullptr, T + 1, save);
    Update(f.list, 3, L"", L"", L"c.bin", 0, 0, 0, downloadlist::Canceled, 0, L"", nullptr, T + 2, save);
    CHECK(f.list.Size() == 3);
    CHECK(f.list.ClearFinished() == 2);
    CHECK(f.list.Size() == 1 && f.list.Items().front().state == downloadlist::Active);
    CHECK(f.list.ClearFinished() == 0);
}

void TheCapNeverDropsARunningDownload() {
    Fixture f;
    bool save = false;
    Update(f.list, 1, L"", L"", L"a.bin", 0, 0, 0, downloadlist::Active, 0, L"", nullptr, T, save);
    const long long active = f.list.Items().front().id;
    for (unsigned i = 2; i <= downloadlist::MAX_DOWNLOADS + 1; i++)
        Update(f.list, i, L"", L"", L"b.bin", 0, 0, 0, downloadlist::Complete, 0, L"", nullptr, T, save);
    CHECK(f.list.Size() == downloadlist::MAX_DOWNLOADS);
    CHECK(f.list.Items().front().id == active);   // the running one is the oldest and stays
    CHECK(f.list.Items()[1].id != 2);             // the oldest finished one went
}

void TheActivePathIsComparedWithoutCase() {
    Fixture f;
    bool save = false;
    Update(f.list, 1, L"", L"C:\\DL\\File.ZIP", L"", 0, 0, 0, downloadlist::Active, 0, L"", nullptr, T, save);
    CHECK(f.list.PathActive(L"c:\\dl\\file.zip"));
    CHECK(!f.list.PathActive(L"c:\\dl\\other.zip"));
    Update(f.list, 1, L"", L"", L"", 0, 0, 0, downloadlist::Complete, 0, L"", nullptr, T + 1, save);
    CHECK(!f.list.PathActive(L"c:\\dl\\file.zip"));
}

void JsonShapeWithAFakeDisk() {
    Fixture f;
    bool save = false;
    Update(f.list, 1, L"https://x.test/a.zip", L"C:\\dl\\a.zip", L"", 100, 100, 0,
           downloadlist::Complete, 3, L"", nullptr, T, save);
    std::vector<int> segs = { 25, 25 };
    Update(f.list, 2, L"https://x.test/b.bin", L"C:\\dl\\b.bin", L"", 0, 50, 7,
           downloadlist::Active, 0, L"", &segs, T + 1, save);

    const downloadlist::FileProbe disk = [](const std::wstring& path, bool& openable) {
        openable = path == L"C:\\dl\\a.zip";
        return path == L"C:\\dl\\a.zip";
    };
    const std::string json = f.list.Json(disk);
    const std::string row =
        "{\"id\":1,\"time\":" + std::to_string(T) +
        ",\"state\":1,\"total\":100,\"received\":100,\"speed\":0,\"connections\":3,\"exists\":true,"
        "\"openable\":true,\"category\":\"Compressed\",\"segs\":[],\"name\":\"a.zip\","
        "\"url\":\"https://x.test/a.zip\"}";
    CHECK(json.find(row) != std::string::npos);          // the field order the page reads
    CHECK(json.find("\"state\":0") < json.find("\"state\":1"));   // newest first
    CHECK(json.find("\"exists\":false") != std::string::npos);    // the running one: no answer
    CHECK(json.find("\"segs\":[25,25]") != std::string::npos);

    // A complete entry with no path is not looked at.
    Fixture g;
    Update(g.list, 1, L"", L"", L"a.bin", 10, 10, 0, downloadlist::Complete, 0, L"", nullptr, T, save);
    int asked = 0;
    g.list.Json([&](const std::wstring&, bool& openable) { asked++; openable = true; return true; });
    CHECK(asked == 0);
}

void ParsingOldAndNewRows() {
    Fixture f;
    const std::string text =
        "1600000000000\thttps://a.test/f.zip\tf.zip\tC:\\dl\\f.zip\t100\t1\n"           // 6 columns
        "1600000000001\thttps://b.test/v.mp4\tv.mp4\tC:\\dl\\v.mp4\t200\t2\t4\tVideo\n" // 8 columns
        "1600000000002\thttps://c.test/d.pdf\td.pdf\tC:\\dl\\d.pdf\t300\t1\t2\t\n";     // empty category
    CHECK(f.list.Parse(text));
    CHECK(f.list.Size() == 3);
    const downloadlist::Download& a = f.list.Items()[0];
    CHECK(a.connections == 1 && a.category == L"Compressed");   // from the name
    CHECK(a.received == 100);                                    // complete
    const downloadlist::Download& b = f.list.Items()[1];
    CHECK(b.connections == 4 && b.category == L"Video");
    CHECK(b.received == 0);                                      // canceled
    const downloadlist::Download& c = f.list.Items()[2];
    CHECK(c.connections == 2 && c.category == L"Documents");     // the empty one fell back
}

void AnActiveRowOnDiskBecomesInterrupted() {
    Fixture f;
    CHECK(f.list.Parse("1600000000000\thttps://x.test/a\tA.bin\tC:\\dl\\A.bin\t10\t0\n"));
    CHECK(f.list.Size() == 1);
    CHECK(f.list.Items().front().state == downloadlist::Interrupted);
    CHECK(f.list.Items().front().received == 0);
}

void ParseReportsWhatItDoesNotUnderstand() {
    Fixture f;
    CHECK(!f.list.Parse("1\t2\t3\t4\t5\n"));                        // fewer than 6 columns
    CHECK(f.list.Size() == 0);
    CHECK(!f.list.Parse("0\thttps://x\tA\tC:\\A\t1\t1\n"));         // time not > 0
    CHECK(!f.list.Parse("1\thttps://x\t\tC:\\A\t1\t1\n"));          // empty name
    CHECK(!f.list.Parse("1\thttps://x\tA\tC:\\A\t1\t9\n"));         // state out of range
    CHECK(f.list.Size() == 0);

    // A bad line is skipped, the good ones stay.
    CHECK(!f.list.Parse("bad\n1\thttps://x\tA\tC:\\A\t1\t1\n"));
    CHECK(f.list.Size() == 1);
    CHECK(f.list.Parse(""));
}

void ParseAndSerializeRoundTrip() {
    Fixture a;
    bool save = false;
    Update(a.list, 1, L"https://x.test/a\tb", L"C:\\dl\\a\tb.zip", L"", 100, 40, 5,
           downloadlist::Active, 4, L"Compressed", nullptr, T, save);
    // current behaviour: the url is cleaned (a tab becomes a space); the path is not.
    CHECK(a.list.Items().front().url == L"https://x.test/a b");
    const std::string text = a.list.Serialize();

    Fixture b;
    CHECK(b.list.Parse(text));
    CHECK(b.list.Size() == 1);
    const downloadlist::Download& d = b.list.Items().front();
    CHECK(d.url == L"https://x.test/a b");
    CHECK(d.path == L"C:\\dl\\a\tb.zip");
    CHECK(d.state == downloadlist::Interrupted);   // it was running when NeonNet closed
    CHECK(d.connections == 4 && d.category == L"Compressed" && d.total == 100);
}

void JsonStopsAtThreeHundred() {
    Fixture f;
    bool save = false;
    for (unsigned i = 1; i <= 301; i++)
        Update(f.list, i, L"", L"", L"a.bin", 0, 0, 0, downloadlist::Complete, 0, L"", nullptr, T + i, save);
    const std::string json = f.list.Json([](const std::wstring&, bool&) { return false; });
    size_t rows = 0;
    for (size_t p = json.find("{\"id\":"); p != std::string::npos; p = json.find("{\"id\":", p + 1)) rows++;
    CHECK(rows == 300);
    CHECK(json.find("\"id\":301") != std::string::npos);
    CHECK(json.find("\"id\":1,") == std::string::npos);
}

}  // namespace

void DownloadListTests() {
    ANewDownloadThenItsProgress();
    FinishingClearsTheRunningState();
    EmptyValuesKeepTheOldOnes();
    TheNameComesFromThePath();
    TheConnectionCountRules();
    ARunningDownloadCannotBeRemoved();
    ClearingKeepsWhatIsRunning();
    TheCapNeverDropsARunningDownload();
    TheActivePathIsComparedWithoutCase();
    JsonShapeWithAFakeDisk();
    ParsingOldAndNewRows();
    AnActiveRowOnDiskBecomesInterrupted();
    ParseReportsWhatItDoesNotUnderstand();
    ParseAndSerializeRoundTrip();
    JsonStopsAtThreeHundred();
}
