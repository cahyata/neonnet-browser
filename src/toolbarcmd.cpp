// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

#include "toolbarcmd.h"
#include <algorithm>
#include <cstdlib>
#include <stdlib.h>
#include <vector>

namespace toolbarcmd {
namespace {

struct WordRow {
    const wchar_t* word;
    Kind kind;
};

// Every command word the toolbar sends, except "perf.<anything>" (see Parse).
const WordRow WORDS[] = {
    { L"ready", Kind::Ready },             { L"navigate", Kind::Navigate },       { L"back", Kind::Back },
    { L"fwd", Kind::Forward },             { L"reload", Kind::Reload },           { L"stop", Kind::Stop },
    { L"newtab", Kind::NewTab },           { L"mute", Kind::Mute },               { L"proxy.toggle", Kind::ProxyToggle },
    { L"proxy.select", Kind::ProxySelect }, { L"proxy.webrtc", Kind::ProxyWebRtc }, { L"engine.select", Kind::EngineSelect },
    { L"palette", Kind::Palette },         { L"split", Kind::Split },             { L"splitswap", Kind::SplitSwap },
    { L"splitrotate", Kind::SplitRotate }, { L"splitwith", Kind::SplitWith },     { L"splitdrag", Kind::SplitDrag },     { L"splitdrop", Kind::SplitDrop },
    { L"reader", Kind::Reader },           { L"wa", Kind::Wa },
    { L"darkexempt", Kind::DarkExempt },   { L"shield.refresh", Kind::ShieldRefresh }, { L"shield.ads", Kind::ShieldAds },
    { L"shield.trackers", Kind::ShieldTrackers }, { L"shield.siteads", Kind::ShieldSiteAds },
    { L"shield.sitetrackers", Kind::ShieldSiteTrackers }, { L"exec", Kind::Exec },   { L"extpopup", Kind::ExtPopup },
    { L"perf", Kind::Perf },               { L"home", Kind::Home },               { L"dropdown", Kind::Dropdown },
    { L"siteperm", Kind::SitePerm },       { L"opentab", Kind::OpenTab },         { L"close", Kind::Close },
    { L"pin", Kind::Pin },                 { L"move", Kind::Move },               { L"tabmenu", Kind::TabMenu },
    { L"bmmenu", Kind::BmMenu },           { L"wsmenu", Kind::WsMenu },           { L"wscreate", Kind::WsCreate },
    { L"wsupdate", Kind::WsUpdate },       { L"wsswitch", Kind::WsSwitch },       { L"wsdelete", Kind::WsDelete },
    { L"select", Kind::Select },           { L"scan", Kind::Scan },               { L"bookmark", Kind::Bookmark },
    { L"tablayout", Kind::TabLayout },     { L"sidecollapse", Kind::SideCollapse }, { L"sideregion", Kind::SideRegion },
    { L"sidewidth", Kind::SideWidth },     { L"addrwidth", Kind::AddrWidth },     { L"find", Kind::Find },
    { L"findnext", Kind::FindNext },       { L"findprev", Kind::FindPrev },       { L"findcase", Kind::FindCase },
    { L"findclose", Kind::FindClose },     { L"focusPage", Kind::FocusPage },     { L"min", Kind::Min },
    { L"max", Kind::Max },                 { L"quit", Kind::Quit },               { L"drag", Kind::Drag },
    { L"menu", Kind::Menu },               { L"scrim", Kind::Scrim },
};

// The lines of the argument, split on every '\n'. Always at least one element.
std::vector<std::wstring> Fields(const std::wstring& arg) {
    std::vector<std::wstring> f;
    for (size_t s = 0;;) {
        const size_t e = arg.find(L'\n', s);
        f.push_back(arg.substr(s, e == std::wstring::npos ? std::wstring::npos : e - s));
        if (e == std::wstring::npos) break;
        s = e + 1;
    }
    return f;
}

Kind KindOf(const std::wstring& cmd) {
    for (const WordRow& row : WORDS)
        if (cmd == row.word) return row.kind;
    return Kind::Unknown;
}

int Int(const std::wstring& s) { return _wtoi(s.c_str()); }

}  // namespace

Request Parse(const std::wstring& msg) {
    Request r;
    const size_t nl = msg.find(L'\n');
    const std::wstring cmd = msg.substr(0, nl);
    const std::wstring arg = nl == std::wstring::npos ? std::wstring() : msg.substr(nl + 1);
    r.name = cmd;
    if (cmd.rfind(L"perf.", 0) == 0) {
        r.kind = Kind::PerfCommand;
        r.valid = true;
        r.text = arg;
        return r;
    }
    r.kind = KindOf(cmd);
    if (r.kind == Kind::Unknown) return r;
    r.valid = true;
    const std::vector<std::wstring> f = Fields(arg);

    switch (r.kind) {
    case Kind::Navigate:
        r.text = arg;
        r.valid = !arg.empty();
        break;
    case Kind::NewTab:
    case Kind::EngineSelect:
    case Kind::Exec:
    case Kind::OpenTab:
        r.text = arg;
        break;
    case Kind::Find:
        r.text = arg.substr(0, 1000);
        break;
    case Kind::Mute:
    case Kind::SplitWith:
    case Kind::SplitDrop:
    case Kind::Close:
    case Kind::Pin:
    case Kind::WsSwitch:
    case Kind::WsDelete:
    case Kind::ProxySelect:
        r.n[0] = Int(arg);
        break;
    case Kind::Select:
        r.n[0] = Int(arg);
        r.flag = arg.find(L'\n') == std::wstring::npos;
        break;
    case Kind::ProxyToggle:
        r.n[0] = arg.empty() ? -1 : (arg == L"1" ? 1 : 0);
        break;
    case Kind::ProxyWebRtc:
    case Kind::Scrim:
        r.flag = arg == L"1";
        break;
    case Kind::SplitDrag: {
        // 0 over, 1 inside the strip, 2 floating: the first line, then the tab and the grab offset.
        auto at = [&f](size_t i) { return i < f.size() ? Int(f[i]) : 0; };
        r.n[0] = std::clamp(at(0), 0, 2);
        r.n[1] = at(1);
        r.n[2] = at(2);
        r.n[3] = at(3);
        break;
    }
    case Kind::ExtPopup: {
        const size_t p = arg.find(L'\n');
        r.valid = p != std::wstring::npos;
        if (r.valid) {
            r.text = arg.substr(0, p);
            r.n[0] = Int(arg.substr(p + 1));
        }
        break;
    }
    case Kind::Dropdown: {
        auto at = [&f](size_t i) { return i < f.size() ? Int(f[i]) : 0; };
        r.n[0] = std::clamp(at(0), 0, 2400);
        r.n[1] = std::max(0, at(1));
        r.n[2] = std::max(0, at(2));
        r.n[3] = std::max(0, at(3));
        r.n[4] = std::clamp(at(4), 0, 40);
        if (r.n[0] == 0) r.n[1] = r.n[2] = r.n[3] = r.n[4] = 0;
        break;
    }
    case Kind::SitePerm: {
        const size_t b = arg.find(L'\n');
        r.text = arg.substr(0, b);
        r.text2 = b == std::wstring::npos ? std::wstring() : arg.substr(b + 1);
        break;
    }
    case Kind::Move:
        r.valid = f.size() > 1;
        if (r.valid) { r.n[0] = Int(f[0]); r.n[1] = Int(f[1]); }
        break;
    case Kind::TabMenu:
    case Kind::WsMenu:
        r.valid = f.size() > 3;
        if (r.valid) {
            r.n[0] = Int(f[0]); r.n[1] = Int(f[1]); r.n[2] = Int(f[2]);
            r.ratio = wcstod(f[3].c_str(), nullptr);
        }
        break;
    case Kind::BmMenu:
        r.valid = f.size() > 5;
        if (r.valid) {
            r.id64 = _wtoi64(f[0].c_str());
            r.flag = f[1] == L"1";
            r.text = f[2];
            r.n[0] = Int(f[3]); r.n[1] = Int(f[4]);
            r.ratio = wcstod(f[5].c_str(), nullptr);
        }
        break;
    case Kind::WsCreate:
        r.valid = f.size() > 2;
        if (r.valid) { r.text = f[0]; r.text2 = f[1]; r.text3 = f[2]; }
        break;
    case Kind::WsUpdate:
        r.valid = f.size() > 3;
        if (r.valid) { r.n[0] = Int(f[0]); r.text = f[1]; r.text2 = f[2]; r.text3 = f[3]; }
        break;
    case Kind::SideRegion:
        r.n[0] = std::clamp(Int(arg), 0, 400);
        break;
    case Kind::SideWidth:
        r.n[0] = Int(arg);
        r.valid = r.n[0] >= 160 && r.n[0] <= 400;
        break;
    case Kind::TabLayout:
        r.text = arg;
        r.valid = arg == L"top" || arg == L"side";
        break;
    case Kind::AddrWidth:
        r.text = arg;
        r.valid = arg == L"full" || arg == L"short";
        break;
    case Kind::SideCollapse:
        r.valid = arg == L"toggle";
        break;
    case Kind::Menu:
        r.n[0] = Int(f[0]);
        r.n[1] = f.size() > 1 ? Int(f[1]) : 0;
        r.ratio = f.size() > 2 ? wcstod(f[2].c_str(), nullptr) : 0;
        if (!(r.ratio >= 0.5 && r.ratio <= 8)) r.ratio = 0;
        break;
    default:
        break;
    }
    return r;
}

}  // namespace toolbarcmd
