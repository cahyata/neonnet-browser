// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// Tests for the downloads module (src/downloads.h): file names and types, the fast download against a
// server that exists only here, and the writing of the file. Run with: build.ps1 -Test

#include "downloads.h"
#include "test.h"
#include <windows.h>
#include <map>

using namespace downloads;

namespace {

// ---- file names and types

void WhatMayBeOpened() {
    auto opens = [](const wchar_t* name) { return Openable(std::wstring(L"C:\\Downloads\\") + name); };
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
    // installers, disk images and PowerShell session files
    CHECK(!Openable(L"C:\\d\\x.msu"));
    CHECK(!opens(L"x.iso"));
    CHECK(!opens(L"x.VHDX"));
    CHECK(!opens(L"x.vhd"));
    CHECK(!opens(L"x.img"));
    CHECK(!opens(L"x.ps2"));
    CHECK(!opens(L"x.psc2"));
    CHECK(!opens(L"x.ps2xml"));
    CHECK(Openable(L"C:\\d\\photo.png"));
    CHECK(!opens(L"notes.txt:hidden.exe"));
    CHECK(!opens(L"setup.exe::$DATA"));
    CHECK(!opens(L"..."));
    CHECK(!opens(L""));
}

void Names() {
    CHECK(CleanName(L"report.pdf") == L"report.pdf");
    CHECK(CleanName(L"a/b\\c:d*e?f\"g<h>i|j\tk") == L"a_b_c_d_e_f_g_h_i_j_k");
    for (const wchar_t* nothing : { L"", L".", L".." }) CHECK(CleanName(nothing) == L"download");
    // device names are not file names, with an extension or not
    CHECK(CleanName(L"NUL") == L"_NUL");
    CHECK(CleanName(L"nul.txt") == L"_nul.txt");
    CHECK(CleanName(L"COM1.pdf") == L"_COM1.pdf");
    CHECK(CleanName(L"lpt9") == L"_lpt9");
    CHECK(CleanName(L"console.txt") == L"console.txt");
    CHECK(CleanName(L"com10.txt") == L"com10.txt");
    // Windows ignores dots and spaces at the end of a name
    CHECK(CleanName(L"report.pdf.") == L"report.pdf");
    CHECK(CleanName(L"a  ") == L"a");

    CHECK(Category(L"a.ZIP") == L"Compressed");
    CHECK(Category(L"a.exe") == L"Programs");
    CHECK(Category(L"a.mp4") == L"Video");
    CHECK(Category(L"a.flac") == L"Music");
    CHECK(Category(L"a.pdf") == L"Documents");
    CHECK(Category(L"a.png") == L"Images");
    CHECK(Category(L"a.unknown") == L"General");
    CHECK(Category(L"C:\\x.y\\noextension") == L"General");
    CHECK(Category(L"noextension", L"video/webm") == L"Video");
    CHECK(Category(L"noextension", L"application/pdf") == L"Documents");
    CHECK(Category(L"noextension", L"application/x-msdownload") == L"Programs");
    CHECK(Category(L"a.zip", L"video/mp4") == L"Compressed");   // the name comes first

    auto free = [](const wchar_t* name, std::initializer_list<const wchar_t*> used) {
        return FreePath(L"C:\\D", name, [&](const std::wstring& path) {
            for (const wchar_t* u : used) if (path == std::wstring(L"C:\\D\\") + u) return true;
            return false;
        });
    };
    CHECK(free(L"a.txt", {}) == L"C:\\D\\a.txt");
    CHECK(free(L"a.txt", { L"a.txt" }) == L"C:\\D\\a (1).txt");
    CHECK(free(L"a.txt", { L"a.txt", L"a (1).txt" }) == L"C:\\D\\a (2).txt");
    CHECK(free(L"noext", { L"noext" }) == L"C:\\D\\noext (1)");
    CHECK(free(L".hidden", { L".hidden" }) == L"C:\\D\\.hidden (1)");

    CHECK(Unplayable(L"video/x-msvideo"));
    CHECK(Unplayable(L"Video/X-MS-WMV; codecs=x"));
    for (const wchar_t* mime : { L"video/mp4", L"video/x-m4v", L"audio/mp4", L"audio/x-m4a", L"Audio/AAC; codecs=x" })
        CHECK(!Unplayable(mime));   // H.264 and AAC are built into the engine
    CHECK(!Unplayable(L"video/webm"));
    CHECK(!Unplayable(L""));
    CHECK(Attachment(L"attachment; filename=a.mp4"));
    CHECK(Attachment(L"  Attachment"));
    CHECK(!Attachment(L"inline; filename=attachment.mp4"));
    CHECK(!Attachment(L""));

    CHECK(PlayerName(L"clip.mp4", L"") == L"clip.mp4");
    CHECK(PlayerName(L"clip.MKV", L"") == L"clip.mkv");
    CHECK(PlayerName(L"clip", L"video/mp4") == L"clip.mp4");
    CHECK(PlayerName(L"setup.exe", L"video/mp4") == L"setup.mp4");   // never a program's extension
    CHECK(PlayerName(L"setup.exe", L"application/x-msdownload").empty());
    CHECK(PlayerName(L"clip.mp4.exe", L"").empty());
    CHECK(PlayerName(L"", L"audio/mpeg; q=1") == L"video.mp3");
    CHECK(PlayerName(std::wstring(100, L'a') + L".mp4", L"") == std::wstring(60, L'a') + L".mp4");
    CHECK(PlayerName(L"a:b.mp4", L"") == L"a_b.mp4");
}

void Sizes() {
    CHECK(SizeInParts(206, L"bytes 0-0/1000", 0) == 1000);
    CHECK(SizeInParts(206, L"bytes 0-0/*", 5000) == 5000);
    CHECK(SizeInParts(206, L"", 5000) == 5000);
    CHECK(SizeInParts(206, L"bytes 0-0/*", 0) == 0);
    CHECK(SizeInParts(200, L"bytes 0-0/1000", 5000) == 0);
    CHECK(SizeInParts(0, L"", 5000) == 0);
    CHECK(SizeInParts(206, L"bytes 0-0/700000000000000000", 0) == 0);     // far more than a disk holds
    CHECK(SizeInParts(206, L"bytes 0-0/99999999999999999999999", 0) == 0);   // does not even fit a number
    CHECK(SizeInParts(206, L"bytes 0-0/1099511627776", 0) == 1099511627776LL);   // 1 TiB is believed
}

// ---- the fast download

constexpr long long KB = 1024, MB = 1024 * KB;

struct FakeNetwork : Network {
    struct Asked { long long from = 0, to = 0, sent = 0; bool open = false; };
    std::map<int, Asked> asked;
    int last = 0;
    bool refuse = false;
    int Request(long long from, long long to) override {
        if (refuse) return 0;
        asked[++last] = { from, to, 0, true };
        return last;
    }
    void Cancel(int request) override { asked[request].open = false; }
    std::vector<int> Open() const {
        std::vector<int> ids;
        for (const auto& a : asked) if (a.second.open) ids.push_back(a.first);
        return ids;
    }
    // the open request that begins at `from`, 0 when there is none
    int At(long long from) const {
        for (const auto& a : asked) if (a.second.open && a.second.from == from) return a.first;
        return 0;
    }
};

struct FakeDisk : Disk {
    std::string file;
    bool finished = false, aborted = false;
    void Write(long long offset, std::vector<char> data) override {
        if (file.size() < offset + data.size()) file.resize((size_t)offset + data.size(), '\0');
        memcpy(&file[(size_t)offset], data.data(), data.size());
    }
    void Finish() override { finished = true; }
    void Abort() override { aborted = true; }
};

std::string Content(long long size) {
    std::string s((size_t)size, '\0');
    unsigned x = 1;
    for (char& c : s) { x = x * 1103515245u + 12345u; c = (char)(x >> 16); }
    return s;
}

// One transfer against a server that holds `content` and answers when the test says so.
struct Server {
    std::string content;
    FakeNetwork net;
    FakeDisk disk;
    std::vector<State> ends;
    Transfer transfer;
    Server(long long size, int connections)
        : content(Content(size)),
          transfer(net, disk, size, connections, [](bool) {}, [this](State s) { ends.push_back(s); }) {}

    std::wstring Range(long long from, long long to) const {
        return L"bytes " + std::to_wstring(from) + L"-" + std::to_wstring(to) + L"/" + std::to_wstring(content.size());
    }
    // Sends up to `most` more bytes of what a request asked for, in pieces, until it is no longer wanted.
    void Send(int id, long long most = -1, int status = 206) {
        FakeNetwork::Asked& a = net.asked[id];
        const long long length = a.to - a.from + 1;
        long long left = most < 0 ? length - a.sent : (std::min)(most, length - a.sent);
        while (left > 0 && a.open) {
            const long long n = (std::min)(left, 100 * KB);
            const long long at = a.from + a.sent;
            a.sent += n;
            left -= n;
            transfer.Data(id, status, Range(a.from, a.to), content.data() + at, (size_t)n);
        }
    }
    // The server ends the answer.
    void Close(int id) {
        if (!net.asked[id].open) return;
        net.asked[id].open = false;
        transfer.Done(id);
    }
    void Serve(int id) { Send(id); Close(id); }
    void ServeAll() {
        for (int guard = 0; guard < 1000 && !net.Open().empty(); guard++) Serve(net.Open().front());
    }
    bool Complete() {
        if (transfer.state() != State::Finishing || !disk.finished) return false;
        transfer.Written(true);
        return transfer.state() == State::Complete && ends == std::vector<State>{ State::Complete } &&
               disk.file == content && transfer.received() == (long long)content.size();
    }
};

void Splitting() {
    Server s(8 * MB, 8);
    s.transfer.Start();
    CHECK(s.transfer.connections() == 8);
    CHECK(s.net.Open().size() == 8);
    long long next = 0;
    for (int id : s.net.Open()) { CHECK(s.net.asked[id].from == next); next = s.net.asked[id].to + 1; }
    CHECK(next == 8 * MB);
    s.ServeAll();
    CHECK(s.Complete());
    for (int percent : s.transfer.PartPercents()) CHECK(percent == 100);

    // no part smaller than SPLIT_FROM, and never more than 16 connections
    Server small(600 * KB, 8);
    small.transfer.Start();
    CHECK(small.transfer.connections() == 2);
    small.ServeAll();
    CHECK(small.Complete());
    Server least(256 * KB, 8);
    least.transfer.Start();
    CHECK(least.transfer.connections() == 1);
    Server many(64 * MB, 100);
    many.transfer.Start();
    CHECK(many.transfer.connections() == 16);
}

void AFreeConnectionHelps() {
    Server s(32 * MB, 2);
    s.transfer.Start();
    const int second = s.net.At(16 * MB);
    s.Serve(s.net.At(0));
    // the first connection takes the second half of what the other one still has to fetch
    const int helper = s.net.At(24 * MB);
    CHECK(helper && s.net.asked[helper].to == 32 * MB - 1);
    s.Send(second);
    CHECK(s.net.asked[second].sent < 9 * MB);   // cut off where the helper begins
    CHECK(!s.net.asked[second].open);
    s.ServeAll();
    CHECK(s.Complete());
}

void BrokenConnections() {
    // what already arrived is not asked for again
    Server s(1 * MB, 1);
    s.transfer.Start();
    s.Send(1, 300 * KB);
    s.Close(1);
    CHECK(s.net.At(300 * KB) == 2);
    s.ServeAll();
    CHECK(s.Complete());

    // a part that keeps failing: three more tries, then it is given up and so is the transfer
    Server dead(1 * MB, 1);
    dead.transfer.Start();
    for (int i = 0; i < 4; i++) { CHECK(dead.transfer.state() == State::Running); dead.Close(dead.net.last); }
    CHECK(dead.net.last == 4);
    CHECK(dead.transfer.state() == State::Failed && dead.disk.aborted && dead.ends == std::vector<State>{ State::Failed });

    // tries that bring the file further do not use them up
    Server flaky(4 * MB, 1);
    flaky.transfer.Start();
    for (int i = 0; i < 40 && flaky.transfer.state() == State::Running; i++) {
        const int id = flaky.net.last;
        flaky.Send(id, 200 * KB);
        flaky.Close(id);
    }
    CHECK(flaky.Complete());

    // a few bytes each time are no way forward
    Server trickle(4 * MB, 1);
    trickle.transfer.Start();
    int tries = 0;
    for (; tries < 40 && trickle.transfer.state() == State::Running; tries++) {
        const int id = trickle.net.last;
        trickle.Send(id, 10);
        trickle.Close(id);
    }
    CHECK(tries == 4 && trickle.transfer.state() == State::Failed);

    // another connection takes over a part that was given up
    Server two(8 * MB, 2);
    two.transfer.Start();
    for (int i = 0; i < 4; i++) two.Close(two.net.At(4 * MB));
    CHECK(two.net.Open() == std::vector<int>{ 1 });
    two.Serve(1);
    CHECK(two.net.At(4 * MB));
    two.ServeAll();
    CHECK(two.Complete());

    // requests that cannot be made
    Server refused(1 * MB, 4);
    refused.net.refuse = true;
    refused.transfer.Start();
    CHECK(refused.transfer.state() == State::Failed && refused.ends.size() == 1);
}

void ServersThatIgnoreTheRange() {
    // "200, here is the file" is only right when the whole file was asked for
    Server whole(100 * KB, 1);
    whole.transfer.Start();
    whole.Send(1, -1, 200);
    CHECK(whole.Complete());
    Server split(8 * MB, 2);
    split.transfer.Start();
    split.Send(2, 100 * KB, 200);
    CHECK(!split.net.asked[2].open && split.transfer.received() == 0);

    // more than was asked for is cut off
    Server extra(1 * MB, 2);
    extra.transfer.Start();
    const std::string more = extra.content.substr(0, 600 * KB);
    extra.transfer.Data(1, 206, extra.Range(0, 512 * KB - 1), more.data(), more.size());
    CHECK(extra.transfer.received() == 512 * KB);
}

void WrongParts() {
    // an answer that is not the part asked for is not written anywhere
    for (const wchar_t* answer : { L"bytes 0-4194303/8388608", L"bytes 4194305-8388607/8388608", L"bytes 4194304-8388607/9000000", L"", L"nonsense" }) {
        Server s(8 * MB, 2);
        s.transfer.Start();
        s.transfer.Data(2, 206, answer, s.content.data(), 100 * KB);
        CHECK(s.transfer.received() == 0 && !s.net.asked[2].open);
        CHECK(s.net.At(4 * MB) == 3);   // asked for again
    }
    // the right start is enough: a server may hand out less than was asked for, or not name the size
    Server less(8 * MB, 2);
    less.transfer.Start();
    less.transfer.Data(2, 206, L"bytes 4194304-4200000/8388608", less.content.data() + 4 * MB, 1000);
    less.transfer.Data(1, 206, L"Bytes 0-100/*", less.content.data(), 100);
    CHECK(less.transfer.received() == 1100);
    // a server that only ever sends the start of the file ends in a failed download, not a wrong file
    Server wrong(8 * MB, 4);
    wrong.transfer.Start();
    for (int guard = 0; guard < 100 && !wrong.net.Open().empty(); guard++) {
        const int id = wrong.net.Open().front();
        const auto asked = wrong.net.asked[id];
        if (asked.from == 0) { wrong.Serve(id); continue; }
        wrong.transfer.Data(id, 206, wrong.Range(0, asked.to - asked.from), wrong.content.data(), 100 * KB);
    }
    CHECK(wrong.transfer.state() == State::Failed && !wrong.disk.finished);
    // "200, the whole file" arrives in many pieces
    Server whole(300 * KB, 1);
    whole.transfer.Start();
    whole.Send(1, -1, 200);
    CHECK(whole.net.last == 1);
    CHECK(whole.Complete());
}

void StoppingEarly() {
    Server s(8 * MB, 4);
    s.transfer.Start();
    s.Send(1, 1 * MB);
    s.transfer.Cancel();
    CHECK(s.transfer.state() == State::Canceled && s.disk.aborted && !s.disk.finished);
    CHECK(s.net.Open().empty());
    CHECK(s.ends == std::vector<State>{ State::Canceled });
    // whatever still arrives is ignored
    s.transfer.Data(1, 206, L"", s.content.data(), 100);
    s.transfer.Done(2);
    s.transfer.Cancel();
    CHECK(s.ends.size() == 1 && s.transfer.received() == 1 * MB);

    Server broken(8 * MB, 4);
    broken.transfer.Start();
    broken.transfer.DiskFailed();
    CHECK(broken.transfer.state() == State::Failed && broken.net.Open().empty() && broken.ends.size() == 1);

    Server late(1 * MB, 1);
    late.transfer.Start();
    late.Serve(1);
    late.transfer.Cancel();                            // everything has arrived: too late to cancel
    CHECK(late.transfer.state() == State::Finishing);
    late.transfer.Written(false);
    CHECK(late.transfer.state() == State::Failed && late.ends == std::vector<State>{ State::Failed });
}

// ---- the writing of the file

std::wstring TestDir() {
    wchar_t temp[MAX_PATH];
    GetTempPathW(MAX_PATH, temp);
    const std::wstring dir = std::wstring(temp) + L"neonnet-test-" + std::to_wstring(GetCurrentProcessId());
    CreateDirectoryW(dir.c_str(), nullptr);
    return dir;
}

bool Exists(const std::wstring& path) { return GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES; }

std::string Read(const std::wstring& path) {
    std::string data;
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return data;
    char buffer[65536];
    DWORD got = 0;
    while (ReadFile(h, buffer, sizeof(buffer), &got, nullptr) && got) data.append(buffer, got);
    CloseHandle(h);
    return data;
}

void Writing() {
    const std::wstring dir = TestDir(), target = dir + L"\\file.bin", part = target + L".nnpart";
    const std::string content = Content(1 * MB);
    auto piece = [&](size_t from, size_t n) { return std::vector<char>(content.begin() + from, content.begin() + from + n); };
    int failures = 0, finished = -1;
    auto onFailure = [&] { failures++; };
    auto done = [&](bool ok) { finished = ok ? 1 : 0; };
    {
        PartFile file(target, onFailure, done);
        file.Write(512 * KB, piece(512 * KB, 512 * KB));   // out of order, as parts arrive
        file.Write(0, piece(0, 512 * KB));
        file.Finish();
        file.Write(0, { 'x' });                              // too late: ignored
        CHECK(file.Wait());
    }
    CHECK(finished == 1 && failures == 0);
    CHECK(Read(target) == content && !Exists(part));
    CHECK(Read(target + L":Zone.Identifier").find("ZoneId=3") != std::string::npos);
    {
        PartFile file(target + L"2", onFailure, done);
        file.Write(0, piece(0, 1000));
        file.Abort();
        CHECK(!file.Wait());
    }
    CHECK(!Exists(target + L"2") && !Exists(target + L"2.nnpart"));
    finished = -1;
    {
        PartFile file(dir + L"\\no such folder\\file.bin", onFailure, done);
        file.Write(0, piece(0, 1000));
        file.Finish();
        CHECK(!file.Wait());
    }
    CHECK(failures == 1 && finished == 0);
    // a file that took the name meanwhile stays: the download is not put over it
    {
        const std::wstring taken = dir + L"\\taken.bin";
        HANDLE h = CreateFileW(taken.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        DWORD wrote = 0;
        WriteFile(h, "mine", 4, &wrote, nullptr);
        CloseHandle(h);
        finished = -1;
        PartFile file(taken, onFailure, done);
        file.Write(0, piece(0, 1000));
        file.Finish();
        CHECK(!file.Wait());
        CHECK(finished == 0 && Read(taken) == "mine" && !Exists(taken + L".nnpart"));
        DeleteFileW(taken.c_str());
    }
    DeleteFileW(target.c_str());
    RemoveDirectoryW(dir.c_str());
}

}  // namespace

void DownloadsTests() {
    WhatMayBeOpened();
    Names();
    Sizes();
    Splitting();
    AFreeConnectionHelps();
    BrokenConnections();
    ServersThatIgnoreTheRange();
    WrongParts();
    StoppingEarly();
    Writing();
}
