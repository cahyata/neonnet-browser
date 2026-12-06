// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

#include "asks.h"

namespace asks {

Layout LayoutOf(Kind kind) {
    switch (kind) {
    case Kind::Alert: return { kAcceptButton, kAcceptButton };   // OK is the only button, and Esc gives it too
    case Kind::Perm:
    case Kind::Media: return { kSecondButton, kCancelButton };   // Enter blocks: the safe answer
    case Kind::Confirm:
    case Kind::Prompt:
    case Kind::Unload:
    case Kind::PwSave: return { kAcceptButton, kCancelButton };
    }
    return { kAcceptButton, kCancelButton };
}

bool Accepted(int button) { return button == kAcceptButton; }

PermReply PermissionReply(int button) {
    if (button == kAcceptButton) return PermReply::Accept;
    if (button == kSecondButton) return PermReply::Deny;
    return PermReply::Dismiss;
}

PwReply PasswordReply(int button) {
    if (button == kAcceptButton) return PwReply::Store;
    if (button == kSecondButton) return PwReply::NeverForSite;
    return PwReply::Nothing;
}

int SiteAnswerFor(int button, bool hasOrigin) {
    if (!hasOrigin) return permissions::ASK;
    if (button == kAcceptButton) return permissions::ALLOW;
    if (button == kSecondButton) return permissions::BLOCK;
    return permissions::ASK;
}

Saved SavedFor(Kind kind, bool hasOrigin, const std::vector<int>& answers) {
    if (kind != Kind::Perm && kind != Kind::Media) return Saved::Ask;
    if (!hasOrigin) return Saved::Ask;
    bool anyBlock = false, allAllow = true;
    for (int v : answers) {
        if (v == permissions::BLOCK) anyBlock = true;
        if (v != permissions::ALLOW) allAllow = false;
    }
    if (anyBlock) return Saved::Deny;
    if (allAllow) return Saved::Allow;
    return Saved::Ask;
}

Unshown UnshownAnswer(Kind kind) {
    if (kind == Kind::Unload) return Unshown::Leave;
    if (kind == Kind::Perm) return Unshown::Dismiss;
    return Unshown::Refuse;
}

MediaReply MediaAnswer(bool yes, bool no) {
    if (yes) return MediaReply::Open;
    if (no) return MediaReply::Save;
    return MediaReply::Nothing;
}

std::vector<permissions::Kind> PermissionKinds(bool media, uint32_t perms, const PermBits* rows, std::size_t count) {
    std::vector<permissions::Kind> out;
    uint32_t known = 0;
    for (std::size_t i = 0; i < count; i++) {
        const uint32_t flags = media ? rows[i].media : rows[i].bit;
        known |= flags;
        if (perms & flags) out.push_back((permissions::Kind)i);
    }
    if ((perms & ~known) || out.empty()) out.push_back(permissions::Kind::Other);
    return out;
}

}  // namespace asks
