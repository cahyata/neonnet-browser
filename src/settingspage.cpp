// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// The settings page's JSON, moved out of main.cpp. Behaviour is unchanged: the same keys in the
// same order, the same quoting and the same numbers.
#include "settingspage.h"
#include "json.h"
#include "presets.h"

namespace settingspage {

std::string Build(const View& v) {
    auto b = [](bool x) { return x ? "true" : "false"; };
    std::string o = "{\"searchUrl\":" + JsonUtf8(v.searchUrl) + ",\"search\":" + JsonUtf8(v.searchId) +
                    ",\"engines\":" + v.enginesJson;
    o += std::string(",\"incognito\":") + b(v.incognito) + ",\"installed\":" + b(v.installed) +
         ",\"updState\":\"" + updstate::StateName(v.upd.state) + "\",\"updPercent\":" + std::to_string(v.upd.percent) +
         ",\"updVersion\":" + JsonUtf8(v.upd.version) +
         ",\"updResult\":" + JsonUtf8(updstate::ResultName(v.upd.result)) + ",\"updError\":" + JsonUtf8(v.upd.error) +
         ",\"defaultBrowser\":" + b(v.defaultBrowser) + ",\"strippedCount\":" + std::to_string(v.strippedCount) +
         ",\"passwordCount\":" + std::to_string(v.passwordCount) + ",\"blocked\":" + std::to_string(v.blockedCount) +
         ",\"scriptTotal\":" + std::to_string(v.scriptTotal) + ",\"scriptEnabled\":" + std::to_string(v.scriptEnabled) +
         ",\"extTotal\":" + std::to_string(v.extTotal) + ",\"extEnabled\":" + std::to_string(v.extEnabled) +
         ",\"downloadDir\":" + JsonUtf8(v.downloadDir);
    // The call site wrote this comma before AppendJson()'s text; with nothing to append, a bare comma
    // would leave an invalid object, so it is written with the text.
    if (!v.settingsFragment.empty()) o += "," + v.settingsFragment;
    o += ",\"dohProviders\":[";
    for (int i = 0; i < DOH_PROVIDER_COUNT; i++) {
        if (i) o += ",";
        o += "{\"id\":" + JsonUtf8(DOH_PROVIDERS[i].id) + ",\"name\":" + JsonUtf8(DOH_PROVIDERS[i].name) + ",\"tmpl\":" + JsonUtf8(DOH_PROVIDERS[i].tmpl) + "}";
    }
    o += "],\"accentPresets\":[";
    for (int i = 0; i < THEME_PRESET_COUNT; i++) {
        if (i) o += ",";
        o += "{\"id\":" + JsonUtf8(THEME_PRESETS[i].id) + ",\"name\":" + JsonUtf8(THEME_PRESETS[i].name) +
             ",\"pink\":" + JsonUtf8(THEME_PRESETS[i].pink) + ",\"cyan\":" + JsonUtf8(THEME_PRESETS[i].cyan) + "}";
    }
    auto exceptions = [&](const char* name, const std::vector<std::wstring>& list) {
        o += std::string("],\"") + name + "\":[";
        bool first = true;
        for (const auto& h : list) { if (!first) o += ","; first = false; o += JsonUtf8(h); }
    };
    exceptions("adsExempt", v.adsExempt);
    exceptions("trackersExempt", v.trackersExempt);
    exceptions("cookie3pExempt", v.cookie3pExempt);
    exceptions("darkExempt", v.darkExempt);
    o += "],\"version\":" + JsonUtf8(v.version) +
         ",\"chromium\":" + JsonUtf8(v.chromium) + "}";
    return o;
}

}  // namespace settingspage
