// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// The two files that keep the tabs between runs, workspaces.txt and session.txt (see
// docs/ARCHITECTURE.md, "Saved files" and "Tabs, workspaces and split view"): where they are, when
// they are read and written, and what a missing, unreadable or misunderstood file means. The text
// formats are in session.h; deciding which saved tabs come back is session::PlanStart(), and main.cpp
// creates the tabs. No CEF and no window code: the tests keep the files in memory.
#pragma once
#include "files.h"
#include "session.h"
#include <cstddef>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace sessionfiles {

// One saved file, as the rules here see it. FileStorage is the real one, the tests use memory.
struct Storage {
    virtual ~Storage() = default;
    virtual files::Saved::State Load(std::string& data) = 0;   // see files::Saved::Load()
    virtual void Unrecognised() {}                              // part of what was read cannot be understood
    virtual bool Save(const std::string& data) = 0;            // false: the file is as it was
};

// The file at `path`, through files::Saved, which keeps the rules of files.h.
class FileStorage : public Storage {
public:
    FileStorage(std::wstring path, size_t limit) : file_(std::move(path), limit) {}
    files::Saved::State Load(std::string& data) override { return file_.Load(data); }
    void Unrecognised() override { file_.Unrecognised(); }
    bool Save(const std::string& data) override { return file_.Save(data); }
private:
    files::Saved file_;
};

// The two files in `folder` (NeonNet's data folder, %LOCALAPPDATA%\NeonNet).
std::wstring WorkspacesPath(const std::wstring& folder);
std::wstring SessionPath(const std::wstring& folder);

// The files of one window. Made once the window knows whether it is incognito. An incognito window
// reads and writes neither file.
class Files {
public:
    // The two files in `folder`.
    Files(const std::wstring& folder, bool incognito);
    // The two stores the caller keeps (the tests pass memory); they must outlive this object.
    Files(Storage& workspaces, Storage& session, bool incognito);

    // The saved workspaces. A file that is missing or cannot be read gives none, and the strip then
    // makes the first workspace itself.
    session::WorkspaceList LoadWorkspaces();
    // Writes the workspaces, unless the file already holds this text.
    void SaveWorkspaces(const session::WorkspaceList& ws);
    // The saved tabs; none when the file is missing or cannot be read.
    std::vector<session::SavedTab> LoadSession();
    // Writes the open tabs, in strip order, unless the file already holds this text. A file that
    // cannot be written is left as it was.
    void SaveSession(const std::vector<session::SavedTab>& tabs);

private:
    std::unique_ptr<Storage> ownWorkspaces_, ownSession_;   // set only by the folder constructor
    Storage* workspaces_ = nullptr;
    Storage* session_ = nullptr;
    bool incognito_ = false;
    std::string lastWorkspaces_, lastSession_;   // what the files hold now, so an unchanged text is not written
};

}  // namespace sessionfiles
