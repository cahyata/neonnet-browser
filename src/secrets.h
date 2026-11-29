// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// What the saved passwords (of sites and of proxy servers) are kept in: encrypted by Windows
// (DPAPI), so only this Windows account on this computer can read them, and written as base64.
#pragma once
#include <string>

namespace secrets {

bool Protect(const std::string& plain, std::string& blob);
bool Unprotect(const std::string& blob, std::string& plain);

std::string Encode(const std::string& bytes);
bool Decode(const std::string& text, std::string& bytes);   // false for empty text too

}  // namespace secrets
