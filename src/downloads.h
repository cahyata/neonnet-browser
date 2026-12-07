// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// Downloads: the rules for file names and types, and the fast download, which fetches one file in parts
// over several connections. No CEF and no window code: the network and what the user sees are connected
// from outside, and so can the disk be. Tests: tests/downloads_test.cpp.
//
// The rules are safe on any thread. A Transfer belongs to one thread.
#pragma once
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace downloads {

// ---- file names and types

// Characters Windows does not allow in a name become "_"; a name with nothing left becomes "download".
std::wstring CleanName(std::wstring name);
// The folder a file goes to, from its name or type: "Compressed", "Programs", "Video", "Music",
// "Documents", "Images" or "General".
std::wstring Category(const std::wstring& name, const std::wstring& mime = L"");
// False for programs, scripts and the like: NeonNet never opens those.
bool Openable(const std::wstring& path);
// `dir\name`, with " (1)", " (2)" ... before the extension for as long as `taken` says the path is in use.
std::wstring FreePath(const std::wstring& dir, const std::wstring& name, const std::function<bool(const std::wstring&)>& taken);
// A video or sound format NeonNet cannot play, by its MIME type.
bool Unplayable(std::wstring mime);
// The server asks for the file to be saved (Content-Disposition: attachment).
bool Attachment(const std::wstring& contentDisposition);
// The file name of a temporary copy for the system player. Its extension is always one of a media file,
// from the name or else from the type; empty when neither gives one.
std::wstring PlayerName(const std::wstring& name, const std::wstring& mime);

// ---- the fast download

// A smaller file is fetched in one piece.
constexpr long long SPLIT_FROM = 256 * 1024;
constexpr long long MAX_SIZE = 1LL << 50;   // the most a size in a Content-Range may claim (1 PiB)

// The size of the file, from the answer to a request for its first byte ("bytes=0-0"): 0 when the server
// does not hand out parts. `known` is the size the browser was told before.
long long SizeInParts(int status, const std::wstring& contentRange, long long known);

// What a transfer asks of the network. The answers come back through Transfer::Data() and Done(), never
// from inside Request().
struct Network {
    virtual ~Network() = default;
    // Asks for the bytes from..to of the file. A number for the request, or 0 when it cannot be made.
    virtual int Request(long long from, long long to) = 0;
    virtual void Cancel(int request) = 0;   // nothing more is expected of it
};

// Where the bytes go.
struct Disk {
    virtual ~Disk() = default;
    virtual void Write(long long offset, std::vector<char> data) = 0;
    virtual void Finish() = 0;   // everything is written: put the file in place, then report to Transfer::Written()
    virtual void Abort() = 0;    // throw away what was written
};

// Finishing: every byte has arrived and the disk is putting the file in place.
enum class State { Running, Finishing, Complete, Canceled, Failed };

class Transfer {
public:
    // `size` bytes over at most `connections` connections. `changed` says there is something new to show
    // (`now`: show it at once). `ended` is called once, with Complete, Canceled or Failed.
    Transfer(Network& network, Disk& disk, long long size, int connections,
             std::function<void(bool now)> changed, std::function<void(State)> ended);

    void Start();
    void Cancel();

    // ---- from the network
    void Data(int request, int status, const std::wstring& contentRange, const char* data, size_t length);
    void Done(int request);

    // ---- from the disk
    void DiskFailed();
    void Written(bool inPlace);

    // ---- what there is to show
    State state() const { return state_; }
    long long size() const { return size_; }
    long long received() const { return received_; }
    int connections() const { return (int)parts_.size(); }
    std::vector<int> PartPercents() const;

private:
    // A piece of the file and the request that fetches it.
    struct Part {
        long long start = 0, pos = 0, end = -1;   // the next byte wanted is `pos`, the last one `end`
        long long bufferAt = 0;
        std::vector<char> buffer;
        int retries = 0, request = 0;
        long long asked = 0;    // where the present request begins
        long long failedAt = 0; // how far the part was when a request for it last failed
        bool whole = false;     // it asks for the whole file
        bool active = false, done = false;
    };
    void Begin(int i);
    void Drop(int i);
    void Flush(int i);
    void PartFinished(int i);
    void PartFailed(int i);
    void End(State result);
    int PartOf(int request) const;
    bool Answers(const Part& part, int status, const std::wstring& contentRange) const;

    Network& network_;
    Disk& disk_;
    const long long size_;
    const int wanted_;
    long long received_ = 0;
    State state_ = State::Running;
    std::vector<Part> parts_;
    std::function<void(bool)> changed_;
    std::function<void(State)> ended_;
};

// The disk NeonNet uses: a thread of its own writes into "<target>.nnpart", which gets the target's name,
// and the mark of a file from the internet, when all of it is there.
class PartFile : public Disk {
public:
    // `failed`: writing went wrong. `finished`: the answer to Finish(). Both are called on the writing thread.
    PartFile(const std::wstring& target, std::function<void()> failed, std::function<void(bool inPlace)> finished);
    ~PartFile() override;   // throws the data away unless Finish() was asked for; does not wait

    void Write(long long offset, std::vector<char> data) override;
    void Finish() override;
    void Abort() override;
    // Waits until everything asked for has been done. True when the file is in place.
    bool Wait();

private:
    struct Shared;
    std::shared_ptr<Shared> shared_;
};

}  // namespace downloads
