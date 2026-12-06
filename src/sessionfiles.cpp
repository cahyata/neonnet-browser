// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

#include "sessionfiles.h"

namespace sessionfiles {

std::wstring WorkspacesPath(const std::wstring& folder) { return folder + L"\\workspaces.txt"; }
std::wstring SessionPath(const std::wstring& folder) { return folder + L"\\session.txt"; }

Files::Files(const std::wstring& folder, bool incognito)
    : ownWorkspaces_(std::make_unique<FileStorage>(WorkspacesPath(folder), session::WORKSPACES_FILE_LIMIT)),
      ownSession_(std::make_unique<FileStorage>(SessionPath(folder), session::SESSION_FILE_LIMIT)),
      workspaces_(ownWorkspaces_.get()), session_(ownSession_.get()), incognito_(incognito) {}

Files::Files(Storage& workspaces, Storage& session, bool incognito)
    : workspaces_(&workspaces), session_(&session), incognito_(incognito) {}

session::WorkspaceList Files::LoadWorkspaces() {
    session::WorkspaceList ws;
    std::string data;
    if (!incognito_ && workspaces_->Load(data) == files::Saved::State::Read) {
        const session::WorkspacesRead r = session::ReadWorkspaces(data);
        if (r.header) lastWorkspaces_ = data;   // the file holds this text already: not written again unchanged
        if (!r.understood) workspaces_->Unrecognised();
        ws = r.ws;
    }
    return ws;
}

void Files::SaveWorkspaces(const session::WorkspaceList& ws) {
    if (incognito_) return;
    const std::string out = session::WorkspacesText(ws);
    if (out == lastWorkspaces_) return;
    if (workspaces_->Save(out)) lastWorkspaces_ = out;
}

std::vector<session::SavedTab> Files::LoadSession() {
    std::string data;
    if (incognito_ || session_->Load(data) != files::Saved::State::Read) return {};
    const session::SessionRead r = session::ReadSession(data);
    if (r.header) lastSession_ = data;
    if (!r.understood) session_->Unrecognised();
    return r.tabs;
}

void Files::SaveSession(const std::vector<session::SavedTab>& tabs) {
    if (incognito_) return;
    const std::string s = session::SessionText(tabs);
    if (s == lastSession_) return;
    if (session_->Save(s)) lastSession_ = s;
}

}  // namespace sessionfiles
