// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

#include "downloads.h"

#include <windows.h>
#include <winioctl.h>
#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <thread>

namespace downloads {
namespace {

std::wstring Lower(std::wstring s) {
    for (auto& c : s) c = (wchar_t)towlower(c);
    return s;
}

std::wstring FileName(const std::wstring& path) {
    const size_t slash = path.find_last_of(L"\\/");
    return slash == std::wstring::npos ? path : path.substr(slash + 1);
}

bool Forbidden(wchar_t c) { return wcschr(L"\\/:*?\"<>|", c) || c < 0x20; }

template <size_t N> bool OneOf(const std::wstring& s, const wchar_t* const (&list)[N]) {
    for (const wchar_t* item : list) if (s == item) return true;
    return false;
}

// Names Windows keeps for devices: "NUL.txt" is no file. Copied from ReservedName() in extdl.cpp.
bool ReservedName(const std::wstring& stem) {
    const std::wstring low = Lower(stem);
    static const wchar_t* const names[] = { L"con", L"prn", L"aux", L"nul" };
    for (const wchar_t* n : names) if (low == n) return true;
    if (low.size() == 4) {
        const std::wstring head = low.substr(0, 3);
        const wchar_t digit = low[3];
        if ((head == L"com" || head == L"lpt") && digit >= L'1' && digit <= L'9') return true;
    }
    return false;
}

// What Windows looks at before it runs a downloaded program or the macros in a document (the "mark of
// the web"). Chromium sets it on the files it writes itself; a fast download has to do the same.
void MarkFromInternet(const std::wstring& path) {
    HANDLE h = CreateFileW((path + L":Zone.Identifier").c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return;   // a drive that cannot hold the mark (FAT32)
    static const char ZONE[] = "[ZoneTransfer]\r\nZoneId=3\r\n";
    DWORD written = 0;
    WriteFile(h, ZONE, sizeof(ZONE) - 1, &written, nullptr);
    CloseHandle(h);
}

// size * i / n without the product overflowing: the same whole number for any size that fits.
long long PartStart(long long size, int i, int n) { return (size / n) * i + ((size % n) * i) / n; }

constexpr size_t WRITE_IN = 256 * 1024;                  // a part gathers this much before it is written
constexpr long long WORTH_TAKING = 2 * 1024 * 1024;      // a part with less left is not split again
constexpr int RETRIES = 3;                               // tries in a row that may get a part no further
constexpr long long PROGRESS = 64 * 1024;                // what counts as further

}  // namespace

// ---- file names and types

std::wstring CleanName(std::wstring name) {
    for (auto& c : name) if (Forbidden(c)) c = L'_';
    // Windows ignores dots and spaces at the end of a name
    while (!name.empty() && (name.back() == L'.' || name.back() == L' ')) name.pop_back();
    if (name.empty() || name == L"." || name == L"..") name = L"download";
    // a device name is no file name, with an extension or not: "nul.txt" becomes "_nul.txt"
    const size_t dot = name.find(L'.');
    if (ReservedName(dot == std::wstring::npos ? name : name.substr(0, dot))) name = L"_" + name;
    return name;
}

std::wstring Category(const std::wstring& name, const std::wstring& mime) {
    const std::wstring low = Lower(FileName(name));
    const size_t dot = low.find_last_of(L'.');
    const std::wstring ext = dot != std::wstring::npos ? low.substr(dot) : L"";
    static const wchar_t* const comp[] = { L".zip", L".rar", L".7z", L".tar", L".gz", L".tgz", L".bz2", L".xz", L".iso", L".img", L".cab", L".lzma", L".zst" };
    static const wchar_t* const prog[] = { L".exe", L".msi", L".msix", L".appx", L".bat", L".cmd", L".ps1", L".sh", L".jar", L".apk", L".dmg", L".deb", L".rpm", L".bin", L".vbs", L".scr", L".com" };
    static const wchar_t* const vid[]  = { L".mp4", L".mkv", L".avi", L".mov", L".wmv", L".flv", L".webm", L".m4v", L".mpg", L".mpeg", L".ts", L".3gp", L".3g2", L".ogv" };
    static const wchar_t* const mus[]  = { L".mp3", L".wav", L".flac", L".aac", L".ogg", L".opus", L".m4a", L".wma", L".alac", L".aiff", L".mid", L".midi" };
    static const wchar_t* const doc[]  = { L".pdf", L".doc", L".docx", L".xls", L".xlsx", L".ppt", L".pptx", L".txt", L".rtf", L".csv", L".odt", L".ods", L".odp", L".epub", L".mobi", L".md", L".json", L".xml", L".sql", L".chm" };
    static const wchar_t* const img[]  = { L".jpg", L".jpeg", L".png", L".gif", L".webp", L".svg", L".bmp", L".ico", L".tiff", L".tif", L".psd", L".ai", L".heic", L".avif" };
    if (!ext.empty()) {
        if (OneOf(ext, comp)) return L"Compressed";
        if (OneOf(ext, prog)) return L"Programs";
        if (OneOf(ext, vid)) return L"Video";
        if (OneOf(ext, mus)) return L"Music";
        if (OneOf(ext, doc)) return L"Documents";
        if (OneOf(ext, img)) return L"Images";
    }
    const std::wstring m = Lower(mime);
    auto has = [&](const wchar_t* text) { return m.find(text) != std::wstring::npos; };
    if (m.rfind(L"video/", 0) == 0) return L"Video";
    if (m.rfind(L"audio/", 0) == 0) return L"Music";
    if (m.rfind(L"image/", 0) == 0) return L"Images";
    if (has(L"pdf") || has(L"word") || has(L"excel") || has(L"spreadsheet") || has(L"presentation") || m.rfind(L"text/", 0) == 0) return L"Documents";
    if (has(L"zip") || has(L"rar") || has(L"7z") || has(L"compressed") || has(L"tar") || has(L"gzip")) return L"Compressed";
    if (has(L"msdownload") || has(L"x-executable") || has(L"x-msi")) return L"Programs";
    return L"General";
}

bool Openable(const std::wstring& path) {
    std::wstring name = Lower(FileName(path));
    // Windows ignores dots and spaces at the end of a name: "setup.exe." opens setup.exe
    while (!name.empty() && (name.back() == L'.' || name.back() == L' ')) name.pop_back();
    if (name.empty() || name.find(L':') != std::wstring::npos) return false;   // ':' names a stream inside a file
    const size_t dot = name.find_last_of(L'.');
    if (dot == std::wstring::npos) return true;
    static const wchar_t* const bad[] = {
        // programs, libraries, installers and packages
        L".exe", L".com", L".scr", L".pif", L".cpl", L".dll", L".sys", L".drv", L".ocx", L".jar", L".jnlp", L".xll", L".vsix",
        L".msi", L".msp", L".msu", L".mst", L".msix", L".msixbundle", L".appx", L".appxbundle", L".appinstaller", L".application",
        L".appref-ms", L".xbap", L".gadget", L".diagcab",
        // disk images that Windows mounts when opened
        L".iso", L".vhd", L".vhdx", L".img",
        // scripts, also of interpreters that may be installed
        L".bat", L".cmd", L".ps1", L".psm1", L".psd1", L".ps1xml", L".psc1", L".psc2", L".ps2", L".ps2xml", L".vb", L".vbs", L".vbe", L".js", L".jse",
        L".ws", L".wsf", L".wsh", L".wsc", L".sct", L".hta", L".msh", L".msh1", L".msh2", L".mshxml",
        L".py", L".pyw", L".pyz", L".pyzw", L".rb", L".pl", L".ahk",
        // shortcuts and files that change Windows or run something when opened
        L".lnk", L".url", L".website", L".scf", L".shb", L".shs", L".reg", L".inf", L".msc", L".chm", L".rdp",
        L".theme", L".themepack", L".settingcontent-ms", L".search-ms", L".library-ms" };
    return !OneOf(name.substr(dot), bad);
}

std::wstring FreePath(const std::wstring& dir, const std::wstring& name, const std::function<bool(const std::wstring&)>& taken) {
    const size_t dot = name.find_last_of(L'.');
    const bool hasExt = dot != std::wstring::npos && dot != 0;
    const std::wstring stem = hasExt ? name.substr(0, dot) : name, ext = hasExt ? name.substr(dot) : L"";
    std::wstring path = dir + L"\\" + name;
    for (int i = 1; i < 1000 && taken(path); i++) path = dir + L"\\" + stem + L" (" + std::to_wstring(i) + L")" + ext;
    return path;
}

bool Unplayable(std::wstring mime) {
    mime = Lower(mime);
    const size_t semi = mime.find(L';');
    if (semi != std::wstring::npos) mime.resize(semi);
    while (!mime.empty() && mime.back() == L' ') mime.pop_back();
    static const wchar_t* const list[] = {
        L"video/quicktime", L"video/3gpp", L"video/3gpp2", L"video/mp2t",
        L"video/x-matroska", L"video/x-msvideo", L"video/avi", L"video/x-ms-wmv", L"video/x-flv", L"video/mpeg",
        L"audio/m4a", L"audio/x-aac", L"audio/aacp", L"audio/x-ms-wma",
    };
    return OneOf(mime, list);
}

bool Attachment(const std::wstring& contentDisposition) {
    const size_t i = contentDisposition.find_first_not_of(L" \t");
    return i != std::wstring::npos && _wcsnicmp(contentDisposition.c_str() + i, L"attachment", 10) == 0;
}

std::wstring PlayerName(const std::wstring& name, const std::wstring& mimeIn) {
    static const wchar_t* const exts[] = { L".mp4", L".m4v", L".mov", L".m4a", L".aac", L".3gp", L".3g2", L".ts", L".mkv", L".avi",
                                           L".wmv", L".wma", L".flv", L".mpg", L".mpeg", L".webm", L".mp3", L".ogg", L".opus", L".wav" };
    std::wstring clean = name;
    for (auto& c : clean) if (Forbidden(c)) c = L'_';
    const size_t dot = clean.find_last_of(L'.');
    const bool hasExt = dot != std::wstring::npos && dot != 0;
    std::wstring stem = hasExt ? clean.substr(0, dot) : clean;
    std::wstring ext = hasExt ? Lower(clean.substr(dot)) : L"";
    if (!OneOf(ext, exts)) {
        std::wstring m = Lower(mimeIn);
        const size_t semi = m.find(L';');
        if (semi != std::wstring::npos) m.resize(semi);
        static const struct { const wchar_t* mime; const wchar_t* ext; } map[] = {
            { L"video/mp4", L".mp4" }, { L"video/x-m4v", L".m4v" }, { L"video/quicktime", L".mov" }, { L"video/3gpp", L".3gp" },
            { L"video/3gpp2", L".3g2" }, { L"video/mp2t", L".ts" }, { L"video/x-matroska", L".mkv" }, { L"video/x-msvideo", L".avi" },
            { L"video/avi", L".avi" }, { L"video/x-ms-wmv", L".wmv" }, { L"video/x-flv", L".flv" }, { L"video/mpeg", L".mpg" },
            { L"video/webm", L".webm" }, { L"audio/mp4", L".m4a" }, { L"audio/x-m4a", L".m4a" }, { L"audio/m4a", L".m4a" },
            { L"audio/aac", L".aac" }, { L"audio/x-aac", L".aac" }, { L"audio/aacp", L".aac" }, { L"audio/x-ms-wma", L".wma" },
            { L"audio/mpeg", L".mp3" }, { L"audio/ogg", L".ogg" }, { L"audio/webm", L".webm" }, { L"audio/wav", L".wav" },
        };
        ext.clear();
        for (const auto& e : map) if (m == e.mime) { ext = e.ext; break; }
        if (ext.empty()) return {};
    }
    if (stem.empty()) stem = L"video";
    if (stem.size() > 60) stem.resize(60);
    return stem + ext;
}

// ---- the fast download

long long SizeInParts(int status, const std::wstring& contentRange, long long known) {
    if (status != 206) return 0;
    long long total = 0;
    const size_t slash = contentRange.find(L'/');
    if (slash != std::wstring::npos && slash + 1 < contentRange.size() && contentRange[slash + 1] != L'*')
        total = _wtoi64(contentRange.c_str() + slash + 1);
    if (total <= 0 && known > 0) total = known;
    // A size nobody has (a petabyte) is a lie: refuse the parts and let the download run in one piece.
    return total > MAX_SIZE ? 0 : total;
}

Transfer::Transfer(Network& network, Disk& disk, long long size, int connections,
                   std::function<void(bool)> changed, std::function<void(State)> ended)
    : network_(network), disk_(disk), size_(size), wanted_(connections), changed_(std::move(changed)), ended_(std::move(ended)) {}

void Transfer::Start() {
    int n = std::max(1, std::min(16, wanted_));
    if (size_ / n < SPLIT_FROM) n = (int)std::max(1LL, size_ / SPLIT_FROM);
    parts_.resize(n);
    for (int i = 0; i < n; i++) {
        Part& p = parts_[i];
        p.start = p.pos = p.failedAt = PartStart(size_, i, n);
        p.end = i == n - 1 ? size_ - 1 : PartStart(size_, i + 1, n) - 1;
        p.active = true;
    }
    changed_(true);
    for (int i = 0; i < n; i++) Begin(i);
}

void Transfer::Cancel() { End(State::Canceled); }

int Transfer::PartOf(int request) const {
    if (request) for (int i = 0; i < (int)parts_.size(); i++) if (parts_[i].request == request) return i;
    return -1;
}

// Asks the server for what is left of a part.
void Transfer::Begin(int i) {
    if (state_ != State::Running) return;
    Part& p = parts_[i];
    if (p.pos > p.end) { PartFinished(i); return; }
    p.active = true;
    p.asked = p.pos;
    p.whole = p.pos == 0 && p.end == size_ - 1;
    p.request = network_.Request(p.pos, p.end);
    if (!p.request) PartFailed(i);
}

// Gives up the request of a part: what it still sends is not wanted.
void Transfer::Drop(int i) {
    const int request = parts_[i].request;
    parts_[i].request = 0;
    if (request) network_.Cancel(request);
}

void Transfer::Flush(int i) {
    Part& p = parts_[i];
    if (p.buffer.empty()) return;
    std::vector<char> chunk;
    chunk.swap(p.buffer);
    disk_.Write(p.bufferAt, std::move(chunk));
}

// Whether an answer is the one to the part's request. Anything else would end up in the wrong place in
// the file.
bool Transfer::Answers(const Part& part, int status, const std::wstring& contentRange) const {
    // a server that ignores the range may only be believed when the whole file was asked for
    if (status == 200) return part.whole;
    if (status != 206) return false;
    // "bytes first-last/size", the size possibly "*"
    long long first = -1, last = -1, size = -1;
    const int read = swscanf_s(contentRange.c_str(), L" %*[bytesBYTES] %lld-%lld/%lld", &first, &last, &size);
    return read >= 2 && first == part.asked && (read == 2 || size == size_);
}

void Transfer::Data(int request, int status, const std::wstring& contentRange, const char* data, size_t length) {
    const int i = PartOf(request);
    if (state_ != State::Running || i < 0 || length == 0) return;
    Part& p = parts_[i];
    if (!Answers(p, status, contentRange)) {
        Drop(i);
        PartFailed(i);
        return;
    }
    const long long left = p.end - p.pos + 1;
    if (left <= 0) {
        Drop(i);
        PartFinished(i);
        return;
    }
    const size_t take = (size_t)std::min<long long>((long long)length, left);
    if (p.buffer.empty()) {
        p.bufferAt = p.pos;
        p.buffer.reserve(WRITE_IN);
    }
    p.buffer.insert(p.buffer.end(), data, data + take);
    p.pos += take;
    received_ += take;
    if (p.buffer.size() >= WRITE_IN || p.pos > p.end) Flush(i);
    if (p.pos > p.end) {
        Drop(i);
        PartFinished(i);
    } else {
        changed_(false);
    }
}

void Transfer::Done(int request) {
    const int i = PartOf(request);
    if (state_ != State::Running || i < 0) return;
    parts_[i].request = 0;
    if (parts_[i].pos > parts_[i].end) PartFinished(i);
    else PartFailed(i);
}

// A part is complete: its connection takes over other work, or the transfer is over.
void Transfer::PartFinished(int i) {
    if (state_ != State::Running) return;
    Flush(i);
    const int n = (int)parts_.size();
    auto take = [&](long long from, long long to) {
        Part& p = parts_[i];
        p.start = p.pos = p.failedAt = from;
        p.end = to;
        p.retries = 0;
        p.done = false;
    };
    // 1. a part nobody is fetching any more
    for (int j = 0; j < n; j++) {
        Part& other = parts_[j];
        if (j == i || other.active || other.done || other.pos > other.end) continue;
        take(other.pos, other.end);
        other.pos = other.end + 1;
        other.done = true;
        Begin(i);
        return;
    }
    // 2. half of what the slowest connection still has to fetch
    int pick = -1;
    long long most = WORTH_TAKING;
    for (int j = 0; j < n; j++) {
        if (j == i || !parts_[j].active) continue;
        const long long left = parts_[j].end - parts_[j].pos + 1;
        if (left >= most) { most = left; pick = j; }
    }
    if (pick >= 0) {
        const long long middle = parts_[pick].pos + most / 2;
        take(middle, parts_[pick].end);
        parts_[pick].end = middle - 1;
        Begin(i);
        return;
    }

    parts_[i].active = false;
    parts_[i].done = true;
    changed_(true);

    bool anyActive = false, allDone = true;
    for (const Part& p : parts_) {
        if (p.active) anyActive = true;
        if (!p.done && p.pos <= p.end) allDone = false;
    }
    if (allDone && received_ >= size_) End(State::Complete);
    else if (!anyActive) End(State::Failed);
}

void Transfer::PartFailed(int i) {
    if (state_ != State::Running) return;
    Flush(i);
    Part& p = parts_[i];
    if (p.pos > p.end) { PartFinished(i); return; }
    if (p.pos - p.failedAt >= PROGRESS) p.retries = 0;
    p.failedAt = p.pos;
    if (p.retries < RETRIES) {
        p.retries++;
        Begin(i);
        return;
    }
    // left for a connection that works to take over
    p.active = false;
    p.done = false;
    for (const Part& other : parts_) if (other.active) return;
    End(State::Failed);
}

void Transfer::End(State result) {
    if (state_ != State::Running) return;
    state_ = result == State::Complete ? State::Finishing : result;
    for (int i = 0; i < (int)parts_.size(); i++) {
        if (result == State::Complete) Flush(i);
        else parts_[i].buffer.clear();
        Drop(i);
        parts_[i].active = false;
    }
    if (result == State::Complete) {
        disk_.Finish();   // it is over when the disk says the file is in place
        return;
    }
    disk_.Abort();
    ended_(result);
}

void Transfer::DiskFailed() {
    if (state_ == State::Running) End(State::Failed);
    else if (state_ == State::Finishing) { state_ = State::Failed; ended_(state_); }
}

void Transfer::Written(bool inPlace) {
    if (state_ != State::Finishing) return;
    state_ = inPlace ? State::Complete : State::Failed;
    ended_(state_);
}

std::vector<int> Transfer::PartPercents() const {
    std::vector<int> percent(parts_.size(), 0);
    for (size_t i = 0; i < parts_.size(); i++) {
        const Part& p = parts_[i];
        const long long span = p.end - p.start + 1, done = p.pos - p.start;
        if (p.done || span <= 0) percent[i] = 100;
        else percent[i] = (int)std::max(0LL, std::min(100LL, (done * 100) / span));
    }
    return percent;
}

// ---- the disk

// What the writing thread and its owner share. It lives until both are through with it.
struct PartFile::Shared {
    struct Order {
        enum Kind { Write, Finish, Abort } kind = Write;
        long long offset = 0;
        std::vector<char> data;
    };
    std::wstring target, part;
    std::function<void()> failed;
    std::function<void(bool)> finished;
    std::mutex mutex;
    std::condition_variable wake, over;
    std::deque<Order> orders;
    bool ending = false;   // Finish or Abort has been ordered
    bool done = false, inPlace = false;

    void Add(Order order) {
        {
            std::lock_guard<std::mutex> lock(mutex);
            if (ending) return;
            if (order.kind == Order::Abort) orders.clear();   // what is still waiting is not wanted
            ending = order.kind != Order::Write;
            orders.push_back(std::move(order));
        }
        wake.notify_one();
    }

    Order Next() {
        std::unique_lock<std::mutex> lock(mutex);
        wake.wait(lock, [&] { return !orders.empty(); });
        Order order = std::move(orders.front());
        orders.pop_front();
        return order;
    }

    void Run() {
        HANDLE file = CreateFileW(part.c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        bool broken = file == INVALID_HANDLE_VALUE;
        if (broken) {
            failed();
        } else {
            // Mark the file sparse so writes far into it (e.g. at 1.2 GB) take no time: NTFS would
            // otherwise fill everything before them with zeroes first.
            DWORD ignored = 0;
            DeviceIoControl(file, FSCTL_SET_SPARSE, nullptr, 0, nullptr, 0, &ignored, nullptr);
        }
        bool result = false;
        for (;;) {
            Order order = Next();
            if (order.kind == Order::Write) {
                if (broken || order.data.empty()) continue;
                LARGE_INTEGER at; at.QuadPart = order.offset;
                DWORD written = 0;
                if (!SetFilePointerEx(file, at, nullptr, FILE_BEGIN) ||
                    !WriteFile(file, order.data.data(), (DWORD)order.data.size(), &written, nullptr) || written != (DWORD)order.data.size()) {
                    broken = true;
                    failed();
                }
                continue;
            }
            if (file != INVALID_HANDLE_VALUE) CloseHandle(file);
            if (order.kind == Order::Finish) {
                if (!broken) {
                    MarkFromInternet(part);   // before the file appears under its name
                    // no REPLACE_EXISTING: a file that appeared under this name meanwhile is not ours to overwrite
                    result = MoveFileExW(part.c_str(), target.c_str(), 0) != 0;
                }
                if (!result) DeleteFileW(part.c_str());
                finished(result);
            } else {
                DeleteFileW(part.c_str());
            }
            break;
        }
        {
            std::lock_guard<std::mutex> lock(mutex);
            done = true;
            inPlace = result;
        }
        over.notify_all();
    }
};

PartFile::PartFile(const std::wstring& target, std::function<void()> failed, std::function<void(bool)> finished)
    : shared_(std::make_shared<Shared>()) {
    shared_->target = target;
    shared_->part = target + L".nnpart";
    shared_->failed = std::move(failed);
    shared_->finished = std::move(finished);
    std::thread([shared = shared_] { shared->Run(); }).detach();
}

PartFile::~PartFile() { Abort(); }

void PartFile::Write(long long offset, std::vector<char> data) { shared_->Add({ Shared::Order::Write, offset, std::move(data) }); }
void PartFile::Finish() { shared_->Add({ Shared::Order::Finish }); }
void PartFile::Abort() { shared_->Add({ Shared::Order::Abort }); }

bool PartFile::Wait() {
    std::unique_lock<std::mutex> lock(shared_->mutex);
    shared_->over.wait(lock, [&] { return shared_->done; });
    return shared_->inPlace;
}

}  // namespace downloads
