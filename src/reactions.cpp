// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

#include "reactions.h"

namespace reactions {

Plan For(const Change& change) {
    Plan plan;
    switch (change.id) {
    case settings::Id::Scanlines:
        plan.themeBroadcast = true;
        plan.tabs = true;
        plan.state = true;
        plan.repaintStatus = true;
        break;
    case settings::Id::AutoUpdate:
        plan.notice = change.on ? L"AUTOMATIC UPDATES ON" : L"AUTOMATIC UPDATES OFF";
        break;
    case settings::Id::DlSubfolder:
    case settings::Id::DlCategories:
        if (change.on) plan.createDownloadDir = true;
        break;
    case settings::Id::Favicons:
    case settings::Id::WelcomeDismissed:
        plan.state = true;
        break;
    case settings::Id::BookmarksBar:
        plan.bookmarksBarDirty = true;
        plan.layout = true;
        plan.state = true;
        break;
    case settings::Id::BlockAds:
    case settings::Id::BlockTrackers:
        if (change.on) plan.loadBlocklist = true;
        plan.state = true;
        if (change.chromeUp) {
            plan.alert = change.id == settings::Id::BlockAds
                             ? (change.on ? L"AD BLOCKER ON - RELOAD A PAGE TO SEE THE EFFECT" : L"AD BLOCKER IS OFF")
                             : (change.on ? L"TRACKER BLOCKER ON - RELOAD A PAGE TO SEE THE EFFECT" : L"TRACKER BLOCKER IS OFF");
        }
        break;
    case settings::Id::StripTracking:
        plan.notice = change.on ? L"URL TRACKING STRIPPER ON" : L"URL TRACKING STRIPPER OFF";
        break;
    case settings::Id::Block3pCookies:
        plan.cookiePrefs = true;
        plan.notice = change.on ? L"BLOCK 3RD-PARTY COOKIES ON" : L"BLOCK 3RD-PARTY COOKIES OFF";
        break;
    case settings::Id::StrictReferrer:
        plan.notice = change.on ? L"STRICT CROSS-SITE REFERRER ON" : L"STRICT CROSS-SITE REFERRER OFF";
        break;
    case settings::Id::A11yTree:
        plan.a11yBrowsers = true;
        // Every browser gets accessibility, tabs included (pageeffects reaches them too): the tab
        // pass keeps the rule that an effect pageeffects sends to a tab is carried by `tabs`.
        plan.tabs = true;
        plan.notice = change.on ? L"SCREEN READER ACCESSIBILITY ON" : L"SCREEN READER ACCESSIBILITY OFF";
        break;
    case settings::Id::ReducedMotion:
        plan.themeBroadcast = true;
        plan.tabs = true;
        plan.notice = change.on ? L"REDUCED MOTION ON" : L"REDUCED MOTION OFF";
        break;
    case settings::Id::HighContrast:
        plan.themeBroadcast = true;
        plan.tabs = true;
        plan.notice = change.on ? L"HIGH CONTRAST THEME ON" : L"HIGH CONTRAST THEME OFF";
        break;
    case settings::Id::SmoothScroll:
    case settings::Id::SmoothStep:
    case settings::Id::SmoothTime:
        plan.tabs = true;
        break;
    case settings::Id::NetSpeed:
        plan.netSpeed = change.on ? 1 : 0;
        break;
    case settings::Id::ForceDark:
        plan.tabs = true;
        plan.state = true;
        plan.notice = change.on ? L"FORCE DARK MODE ON" : L"FORCE DARK MODE OFF";
        break;
    case settings::Id::LightMode:
        plan.themeBroadcast = true;
        plan.notice = change.on ? L"LIGHT MODE ON" : L"DARK MODE ON";
        break;
    case settings::Id::BgLimit:
    case settings::Id::BatterySaver:
    case settings::Id::BatteryAuto:
        plan.backgroundLimit = true;
        if (change.id != settings::Id::BgLimit) plan.tabs = true;
        plan.perfTimer = true;
        if (change.id == settings::Id::BatterySaver)
            plan.notice = change.batterySaverActive ? L"BATTERY SAVER ON" : L"BATTERY SAVER OFF";
        plan.perfPanel = true;
        break;
    case settings::Id::RamLimitMB:
        plan.perfTimer = true;
        plan.perfPanel = true;
        break;
    case settings::Id::NetLimitKB:
    case settings::Id::NetLimitAll:
        plan.networkLimit = true;
        plan.perfPanel = true;
        break;
    case settings::Id::MinFontSize:
        plan.notice = change.number > 0 ? (L"MINIMUM FONT SIZE: " + std::to_wstring(change.number) + L" PX (NEW TABS)")
                                        : L"MINIMUM FONT SIZE: DEFAULT";
        break;
    case settings::Id::DockDefault:
        plan.selectDock = change.number;
        break;
    case settings::Id::DockWidth:
        plan.dockWidth = change.number;
        break;
    case settings::Id::Lang:
        plan.themeBroadcast = true;
        plan.notice = change.text == L"id" ? L"BAHASA: INDONESIA" : L"LANGUAGE: ENGLISH";
        break;
    case settings::Id::DohMode:
    case settings::Id::DohProvider:
    case settings::Id::DohCustom:
        plan.dohPrefs = true;
        break;
    case settings::Id::AccentPreset:
    case settings::Id::AccentPink:
    case settings::Id::AccentCyan:
        plan.themeRefresh = true;
        plan.themeBroadcast = true;
        break;
    case settings::Id::TabLayout:
    case settings::Id::SideTabsCollapsed:
    case settings::Id::SideTabsWidth:
    case settings::Id::AddressBarWidth:
        // these move the chrome row, the side strip and the page, whoever changed them
        plan.layout = true;
        plan.state = true;
        break;
    case settings::Id::SideTabsHover:
        plan.resetSideRegion = !change.on;
        plan.layout = true;
        plan.state = true;
        break;
    case settings::Id::DiagLog:
        // the engine opens its log file while it starts, so the change waits for the next start
        plan.notice = change.on ? L"DIAGNOSTIC LOG ON - APPLIES AFTER RESTART" : L"DIAGNOSTIC LOG OFF - APPLIES AFTER RESTART";
        break;
    default: break;   // read when it is needed
    }
    return plan;
}

}  // namespace reactions
