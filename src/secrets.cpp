// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

#include "secrets.h"
#include <windows.h>
#include <wincrypt.h>

namespace secrets {
namespace {

// Part of the key: it must stay as it is, or what is saved cannot be read any more.
const char ENTROPY[] = "NeonNet passwords v1";

DATA_BLOB Blob(const std::string& s) { return { (DWORD)s.size(), (BYTE*)s.data() }; }
DATA_BLOB Entropy() { return { (DWORD)(sizeof(ENTROPY) - 1), (BYTE*)ENTROPY }; }

}  // namespace

bool Protect(const std::string& plain, std::string& blob) {
    DATA_BLOB in = Blob(plain), entropy = Entropy(), out{};
    if (!CryptProtectData(&in, L"NeonNet", &entropy, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &out)) return false;
    blob.assign((const char*)out.pbData, out.cbData);
    LocalFree(out.pbData);
    return true;
}

bool Unprotect(const std::string& blob, std::string& plain) {
    DATA_BLOB in = Blob(blob), entropy = Entropy(), out{};
    if (!CryptUnprotectData(&in, nullptr, &entropy, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &out)) return false;
    plain.assign((const char*)out.pbData, out.cbData);
    SecureZeroMemory(out.pbData, out.cbData);
    LocalFree(out.pbData);
    return true;
}

std::string Encode(const std::string& bytes) {
    const DWORD flags = CRYPT_STRING_BASE64 | CRYPT_STRING_NOCRLF;
    DWORD size = 0;
    if (bytes.empty() || !CryptBinaryToStringA((const BYTE*)bytes.data(), (DWORD)bytes.size(), flags, nullptr, &size)) return {};
    std::string text(size, '\0');
    if (!CryptBinaryToStringA((const BYTE*)bytes.data(), (DWORD)bytes.size(), flags, text.data(), &size)) return {};
    text.resize(size);   // without the closing zero
    return text;
}

bool Decode(const std::string& text, std::string& bytes) {
    DWORD size = 0;
    if (text.empty() || !CryptStringToBinaryA(text.data(), (DWORD)text.size(), CRYPT_STRING_BASE64, nullptr, &size, nullptr, nullptr)) return false;
    std::string out(size, '\0');
    if (!CryptStringToBinaryA(text.data(), (DWORD)text.size(), CRYPT_STRING_BASE64, (BYTE*)out.data(), &size, nullptr, nullptr)) return false;
    out.resize(size);
    bytes = std::move(out);
    return true;
}

}  // namespace secrets
