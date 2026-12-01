// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

#include "pageeffects.h"
#include "requests.h"

namespace pageeffects {

namespace {

// A tab with its browser open: what scanlines reach. A tab put to sleep has none.
bool TabWithBrowser(const Page& p) { return p.tab && p.hasBrowser; }

// A tab or dock app with its browser open: what smooth scrolling (and reduced motion on dock apps) reaches.
bool WebWithBrowser(const Page& p) { return (p.tab || p.dock) && p.hasBrowser; }

// A tab with its browser open and not put to sleep: what reduced motion, high contrast and Force Dark reach.
bool AwakeTab(const Page& p) { return TabWithBrowser(p) && !p.asleep; }

// NeonNet's own pages and the toolbar: a web page is darkened, these are not.
bool IsNeonNetPage(const std::wstring& url) {
    return url.rfind(requests::PAGES_ADDRESS, 0) == 0 || url.rfind(requests::TOOLBAR_ADDRESS, 0) == 0;
}

// Force Dark on a page: it is on, and the page is a web page with no exception. The override is set
// on every page that gets it, on or off, so this is the value to set.
bool ForceDarkOn(const Page& page, const Snapshot& now) {
    return now.forceDark && !IsNeonNetPage(page.url) && !page.darkExempt;
}

SmoothConfig SmoothOf(const Snapshot& now) { return { now.smooth && !now.reducedMotion, now.smoothStep, now.smoothTime }; }

}  // namespace

bool ScanlinesOn(const Snapshot& now) { return now.scanlines && !now.reducedMotion && !now.highContrast; }

std::wstring ScanScript(bool on) {
    std::wstring s = L"(()=>{try{if(window.top!==window)return;const ID='__neonnet_scan';const on=";
    s += on ? L"true" : L"false";
    s += L";function ap(){const e=document.getElementById(ID);"
         L"if(!on){if(e)e.remove();return;}if(e)return;"
         L"const d=document.createElement('div');d.id=ID;const st=d.style;"
         L"st.position='fixed';st.left='0';st.top='0';st.right='0';st.bottom='0';"
         L"st.pointerEvents='none';st.zIndex='2147483647';st.willChange='transform';st.contain='strict';"
         L"st.background='repeating-linear-gradient(0deg,rgba(0,0,0,0) 0px,rgba(0,0,0,0) 2px,rgba(0,0,0,.09) 2px,rgba(0,0,0,.09) 3px)';"
         L"(document.documentElement||document.body).appendChild(d);}"
         L"if(document.readyState==='loading')document.addEventListener('DOMContentLoaded',ap);else ap();"
         L"}catch(e){}})();";
    return s;
}

Effects OnBrowserCreated(const Snapshot& now) {
    Effects e;
    if (now.accessibility) e.accessibility = true;
    if (now.reducedMotion) e.reducedMotion = true;
    return e;
}

Effects OnTabCreated(const Page& page, const Snapshot& now) {
    Effects e;
    if (TabWithBrowser(page) && now.forceDark) e.forceDark = ForceDarkOn(page, now);
    return e;
}

Effects OnLoadStart(const Page& page, const Snapshot& now) {
    Effects e;
    if (TabWithBrowser(page)) {
        e.scanlines = ScanlinesOn(now);
        e.forceDark = ForceDarkOn(page, now);
    }
    return e;
}

Effects OnLoadFinished(const Page& page, const Snapshot& now) {
    Effects e;
    if (TabWithBrowser(page)) e.scanlines = ScanlinesOn(now);
    return e;
}

Effects OnRendererStart(const Snapshot& now) {
    Effects e;
    e.smooth = SmoothOf(now);
    return e;
}

// Which effects a setting reaches, and on which pages:
//   accessibility    every browser: the toolbar, the performance panel and the dock apps included
//   scanlines        tabs with a browser (a tab asleep has none)
//   reduced motion   awake tabs (scanlines and reduced motion), dock apps with a browser (reduced motion),
//                    and tabs and dock apps with a browser (smooth scrolling)
//   high contrast    awake tabs, for their scanlines
//   smooth scroll    tabs and dock apps with a browser; the battery saver re-sends them too, though they do not depend on it
//   Force Dark       awake tabs, each for its own address
Effects OnSettingChanged(settings::Id id, const Page& page, const Snapshot& now) {
    Effects e;
    if (!page.hasBrowser) return e;
    switch (id) {
    case settings::Id::A11yTree:
        e.accessibility = now.accessibility;
        break;
    case settings::Id::Scanlines:
        if (TabWithBrowser(page)) e.scanlines = ScanlinesOn(now);
        break;
    case settings::Id::ReducedMotion:
        if (AwakeTab(page) || (page.dock && page.hasBrowser)) e.reducedMotion = now.reducedMotion;
        if (AwakeTab(page)) e.scanlines = ScanlinesOn(now);
        if (WebWithBrowser(page)) e.smooth = SmoothOf(now);
        break;
    case settings::Id::HighContrast:
        if (AwakeTab(page)) e.scanlines = ScanlinesOn(now);
        break;
    case settings::Id::SmoothScroll: case settings::Id::SmoothStep: case settings::Id::SmoothTime:
    case settings::Id::BatterySaver: case settings::Id::BatteryAuto:
        if (WebWithBrowser(page)) e.smooth = SmoothOf(now);
        break;
    case settings::Id::ForceDark:
        if (AwakeTab(page)) e.forceDark = ForceDarkOn(page, now);
        break;
    default:
        break;
    }
    return e;
}

Effects OnExceptionsChanged(sites::List list, const Page& page, const Snapshot& now) {
    Effects e;
    if (list == sites::List::ForceDark && AwakeTab(page)) e.forceDark = ForceDarkOn(page, now);
    return e;
}

}  // namespace pageeffects
