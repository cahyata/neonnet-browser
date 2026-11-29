// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// The files NeonNet keeps its lists in (bookmarks, passwords, search engines, ...): every one
// of them is read and written here. Two rules hold for all of them: a save never leaves half a
// file, and what could not be read or understood is not lost.
#pragma once
#include <string>
#include <utility>
#include <vector>

namespace files {

// Writes `data` as the whole file. It goes into <path>.tmp, is forced onto the disk and then
// takes the place of the old file, so a crash or a power cut leaves the old file or the new one.
// False: it could not be written, and the old file is as it was.
bool Write(const std::wstring& path, const std::string& data);

// One saved file, for the one that reads and writes it. Not safe on two threads at once: the owner
// of the list locks.
class Saved {
public:
    enum class State {
        Read,        // `data` holds the whole file
        Missing,     // there is none yet
        Unreadable,  // there is one, but it cannot be read: Save() and Remove() refuse from now on
    };

    Saved() = default;
    // A file of `limit` bytes or more is not one NeonNet wrote: it counts as unreadable.
    Saved(std::wstring path, size_t limit) : path_(std::move(path)), limit_(limit) {}

    State Load(std::string& data);
    // The reader found something it does not understand and will not write back: the file as it is
    // then is copied to <path>.bad (.bad2, ... when that name is taken) before it is replaced.
    void Unrecognised() { copyFirst_ = true; }
    // As Write(), within the two rules above. False: the file is as it was.
    bool Save(const std::string& data);
    // Deletes the file, within the same rules.
    bool Remove();
    // True after Load() could not read the file, or Refuse().
    bool Blocked() const { return blocked_; }
    // For an owner that read a second file and failed: this one must then stay as it is too.
    void Refuse() { blocked_ = true; }

private:
    bool MayReplace();

    std::wstring path_;
    size_t limit_ = 0;
    bool blocked_ = false, copyFirst_ = false;
};

// The names (without the folder) of the files that could not be read since NeonNet started.
std::vector<std::wstring> Unreadable();

}  // namespace files
