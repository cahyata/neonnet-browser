// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

#include "updstate.h"
#include <cwctype>
#include <utility>

namespace updstate {

namespace {

std::wstring Upper(std::wstring s) {
    for (wchar_t& c : s) c = static_cast<wchar_t>(std::towupper(c));
    return s;
}

}  // namespace

bool AutoCheckDue(bool installedCopy, bool autoUpdate, unsigned long long nowMs, unsigned long long lastCheckMs) {
    if (!installedCopy || !autoUpdate) return false;
    const bool recent = lastCheckMs <= nowMs && nowMs - lastCheckMs < CHECK_INTERVAL_MS;
    return !recent;
}

const char* StateName(State s) {
    switch (s) {
    case State::Checking: return "checking";
    case State::Downloading: return "downloading";
    case State::Ready: return "ready";
    case State::Available: return "available";
    case State::Idle: break;
    }
    return "idle";
}

const wchar_t* ResultName(Result r) {
    switch (r) {
    case Result::UpToDate: return L"uptodate";
    case Result::Failed: return L"failed";
    case Result::None: break;
    }
    return L"";
}

Machine::Machine(std::wstring currentVersion) : currentVersion_(std::move(currentVersion)) {}

Snapshot Machine::Snap() const {
    return Snapshot{ state_, percent_, version_, result_, error_ };
}

MenuItem Machine::MenuOffer(bool incognito) const {
    MenuItem item;
    if (incognito) return item;
    if (state_ == State::Ready) {
        item.kind = MenuItem::Kind::Restart;
        item.label = L"Restart to update to v" + version_;
    } else if (state_ == State::Available) {
        item.kind = MenuItem::Kind::Download;
        item.label = L"Download v" + version_;
    }
    return item;
}

std::wstring Machine::StatusText() const {
    switch (state_) {
    case State::Downloading: return L"DOWNLOADING UPDATE v" + version_ + L"  " + std::to_wstring(percent_) + L"%";
    case State::Ready: return L"UPDATE v" + version_ + L" READY - INSTALLS WHEN NEONNET CLOSES";
    case State::Available: return L"NEONNET v" + version_ + L" IS AVAILABLE - SEE THE MENU";
    case State::Idle:
    case State::Checking: break;
    }
    return L"";
}

bool Machine::CanStartCheck(bool closing, bool incognito) const {
    return !closing && !incognito && state_ != State::Checking && state_ != State::Downloading &&
           state_ != State::Ready;
}

Effects Machine::StartCheck(bool manual, bool closing, bool incognito) {
    Effects e;
    if (closing || incognito) return e;
    if (state_ == State::Ready) {   // the update already waits for a restart
        if (manual) {
            e.notice = Notice::Show;
            e.text = L"UPDATE v" + version_ + L" IS READY - USE THE MENU TO RESTART";
        }
        return e;
    }
    if (!CanStartCheck(closing, incognito)) return e;   // a check or a download is under way

    state_ = State::Checking;
    manual_ = manual;
    result_ = Result::None;
    error_.clear();
    e.publish = true;
    e.startWorker = true;
    if (manual) {
        e.notice = Notice::Checking;
        e.text = L"CHECKING FOR UPDATES...";
    }
    return e;
}

Effects Machine::StartFailed(const std::wstring& error) {
    return EndFailed(error);
}

Effects Machine::OnProgress(int percent, const std::wstring& version) {
    state_ = State::Downloading;
    percent_ = percent;
    version_ = version;
    Effects e;
    e.publish = true;
    return e;
}

Effects Machine::OnReady(const std::wstring& version, const std::wstring& path) {
    state_ = State::Ready;
    version_ = version;
    path_ = path;
    result_ = Result::None;
    error_.clear();
    Effects e;
    e.publish = true;
    e.notice = Notice::Clear;
    return e;
}

Effects Machine::OnAvailable(const std::wstring& version, const std::wstring& page) {
    state_ = State::Available;
    version_ = version;
    page_ = page;
    result_ = Result::None;
    error_.clear();
    Effects e;
    e.publish = true;
    e.notice = Notice::Clear;
    return e;
}

Effects Machine::OnUpToDate() {
    state_ = State::Idle;
    result_ = Result::UpToDate;
    error_.clear();
    Effects e;
    e.publish = true;
    if (manual_) {
        e.notice = Notice::Show;
        e.text = L"NEONNET " + currentVersion_ + L" IS UP TO DATE";
    }
    return e;
}

Effects Machine::OnFailed(const std::wstring& error) {
    return EndFailed(error);
}

Effects Machine::EndFailed(const std::wstring& error) {
    state_ = State::Idle;
    result_ = Result::Failed;
    error_ = error;
    Effects e;
    e.publish = true;
    if (manual_) {
        e.notice = Notice::Show;
        e.text = L"UPDATE CHECK FAILED: " + Upper(error);
    }
    return e;
}

}  // namespace updstate
