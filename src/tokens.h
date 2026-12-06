// NeonNet design tokens for native painting. Generated from design/tokens.json by tools/gen_tokens.ps1. Do not edit by hand.
#pragma once

namespace tok {
struct Palette { unsigned long surface; unsigned long surface_inset; unsigned long surface_raised; unsigned long surface_hover; unsigned long surface_raised_hover; unsigned long surface_active; unsigned long divider; unsigned long text; unsigned long text_strong; unsigned long text_muted; unsigned long text_disabled; unsigned long accent_primary; unsigned long accent_primary_soft; unsigned long accent_secondary; unsigned long highlight; unsigned long success; unsigned long danger; unsigned long surface_code; };
enum Theme { Dark, Light, ContrastDark, ContrastLight };
static const Palette kPalette[] = {
    { 0x2C0612, 0x20040A, 0x380A19, 0x3D0B1B, 0x450D1F, 0x60112D, 0x5E1A3A, 0xFFD8E8, 0xFFFFFF, 0xC87893, 0x733A4D, 0x972EFF, 0xC07BFF, 0xFFE500, 0x00D6FF, 0xA0FF35, 0x6D4DFF, 0x170207 },
    { 0xFAF2F4, 0xFFFFFF, 0xFFFFFF, 0xF7E5EA, 0xFAEDF1, 0xF4DEE4, 0xE8CBD4, 0x33101A, 0x1E070D, 0x8A5563, 0xC89CA8, 0x6C21B7, 0x581B96, 0x7A6D00, 0x0E4092, 0x4E6C04, 0x1C1CB9, 0xFFFFFF },
    { 0x000000, 0x000000, 0x000000, 0x140C0C, 0x000000, 0x000000, 0xFFFFFF, 0xFFFFFF, 0xFFFFFF, 0xFFE0E0, 0xD8B8B8, 0x00FFFF, 0x80FFFF, 0xFFFF00, 0x00FFFF, 0xAAFF00, 0x6666FF, 0x000000 },
    { 0xFFFFFF, 0xFFFFFF, 0xFFFFFF, 0xF0F0F0, 0xFFFFFF, 0xFFFFFF, 0x000000, 0x000000, 0x000000, 0x1A1A1A, 0x404040, 0xCC0000, 0xFF0000, 0x884400, 0x00387A, 0x226600, 0x0000AA, 0xFFFFFF },
};
} // namespace tok
