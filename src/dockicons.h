// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// The brand logos on the social dock's header: WhatsApp, Instagram and Discord in their own colours,
// not a monochrome sketch in the theme's colour. Drawn with GDI+ so the curves are smooth.
#pragma once
#include <windows.h>

namespace dockicons {

constexpr int APPS = 3;   // must equal dock::APPS

// Draws the logo of app `idx` (0 WhatsApp, 1 Instagram, 2 Discord) centred in `r` on `dc`, as large as
// fits `r` with `pad` pixels to spare. Out-of-range `idx` draws nothing.
void Draw(HDC dc, int idx, const RECT& r, int pad);

}  // namespace dockicons
