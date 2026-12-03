// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

#include "straywin.h"

namespace straywin {

bool IsStray(const Facts& f) {
    static const std::wstring SUFFIX = L" - Chromium";
    if (f.className != L"Chrome_WidgetWin_1") return false;
    if (!f.topLevel || f.hasOwner || !f.visible || !f.captioned) return false;
    return f.title.size() > SUFFIX.size() && f.title.compare(f.title.size() - SUFFIX.size(), SUFFIX.size(), SUFFIX) == 0;
}

}  // namespace straywin
