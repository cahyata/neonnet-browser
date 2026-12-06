// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// Tests of the rules for what Chromium asks the user (asks.h), through its interface: no CEF, no window.
// Run with: build.ps1 -Test
#include "asks.h"
#include "test.h"
#include <array>
#include <string>
#include <vector>

namespace {

using asks::Kind;

void EnterAndEscPickTheRightButtons() {
    asks::Layout a = asks::LayoutOf(Kind::Alert);
    CHECK(a.defaultButton == 1 && a.cancelButton == 1);   // one button, OK, and Esc gives it too

    asks::Layout c = asks::LayoutOf(Kind::Confirm);
    CHECK(c.defaultButton == 1 && c.cancelButton == 0);
    CHECK(asks::LayoutOf(Kind::Prompt).defaultButton == 1 && asks::LayoutOf(Kind::Prompt).cancelButton == 0);
    CHECK(asks::LayoutOf(Kind::Unload).defaultButton == 1 && asks::LayoutOf(Kind::Unload).cancelButton == 0);
    CHECK(asks::LayoutOf(Kind::PwSave).defaultButton == 1 && asks::LayoutOf(Kind::PwSave).cancelButton == 0);

    // Enter blocks a permission or a media request: the safe answer
    CHECK(asks::LayoutOf(Kind::Perm).defaultButton == asks::kSecondButton);
    CHECK(asks::LayoutOf(Kind::Perm).cancelButton == 0);
    CHECK(asks::LayoutOf(Kind::Media).defaultButton == asks::kSecondButton);
    CHECK(asks::LayoutOf(Kind::Media).cancelButton == 0);
}

void OnlyButtonOneAcceptsAPageQuestion() {
    CHECK(asks::Accepted(1));
    CHECK(!asks::Accepted(0));     // Cancel, or the dialog closed
    CHECK(!asks::Accepted(2));
}

void APermissionPromptReplies() {
    CHECK(asks::PermissionReply(1) == asks::PermReply::Accept);
    CHECK(asks::PermissionReply(2) == asks::PermReply::Deny);
    CHECK(asks::PermissionReply(0) == asks::PermReply::Dismiss);   // closed without a choice: asked again later
    CHECK(asks::PermissionReply(7) == asks::PermReply::Dismiss);
}

void ThePasswordDialogStoresDeniesOrWaits() {
    CHECK(asks::PasswordReply(1) == asks::PwReply::Store);
    CHECK(asks::PasswordReply(2) == asks::PwReply::NeverForSite);
    CHECK(asks::PasswordReply(0) == asks::PwReply::Nothing);   // NOT NOW keeps nothing
}

void ASiteKeepsAllowAndBlockButNotADismissal() {
    CHECK(asks::SiteAnswerFor(1, true) == permissions::ALLOW);
    CHECK(asks::SiteAnswerFor(2, true) == permissions::BLOCK);
    CHECK(asks::SiteAnswerFor(0, true) == permissions::ASK);   // dismissed: nothing kept
    CHECK(asks::SiteAnswerFor(7, true) == permissions::ASK);

    // no origin to keep it under: nothing is kept, whatever the button
    CHECK(asks::SiteAnswerFor(1, false) == permissions::ASK);
    CHECK(asks::SiteAnswerFor(2, false) == permissions::ASK);
}

void ASavedBlockDeniesEvenWhenOthersAreUnanswered() {
    using asks::Saved;
    const std::vector<int> blockAndAllow = { permissions::ALLOW, permissions::BLOCK };
    CHECK(asks::SavedFor(Kind::Perm, true, blockAndAllow) == Saved::Deny);
    CHECK(asks::SavedFor(Kind::Perm, true, { permissions::ASK, permissions::BLOCK }) == Saved::Deny);
    CHECK(asks::SavedFor(Kind::Media, true, { permissions::BLOCK }) == Saved::Deny);
}

void ASavedAllowIsAllowedWithoutAPrompt() {
    using asks::Saved;
    CHECK(asks::SavedFor(Kind::Perm, true, { permissions::ALLOW, permissions::ALLOW }) == Saved::Allow);
    CHECK(asks::SavedFor(Kind::Media, true, { permissions::ALLOW }) == Saved::Allow);
    CHECK(asks::SavedFor(Kind::Perm, true, {}) == Saved::Allow);   // no answers listed: all of them are allowed, as before
}

void AnUnansweredOrPartlyAnsweredRequestIsAsked() {
    using asks::Saved;
    CHECK(asks::SavedFor(Kind::Perm, true, { permissions::ALLOW, permissions::ASK }) == Saved::Ask);
    CHECK(asks::SavedFor(Kind::Perm, true, { permissions::ASK }) == Saved::Ask);
    // no origin: there is nothing saved to look at
    CHECK(asks::SavedFor(Kind::Perm, false, { permissions::BLOCK }) == Saved::Ask);
}

void OnlyPermissionRequestsAreAnsweredFromSavedChoices() {
    using asks::Saved;
    // a page's dialog is always asked, even for a site that blocks everything
    CHECK(asks::SavedFor(Kind::Alert, true, { permissions::BLOCK }) == Saved::Ask);
    CHECK(asks::SavedFor(Kind::Confirm, true, { permissions::ALLOW }) == Saved::Ask);
    CHECK(asks::SavedFor(Kind::Prompt, true, { permissions::ALLOW }) == Saved::Ask);
    CHECK(asks::SavedFor(Kind::Unload, true, { permissions::ALLOW }) == Saved::Ask);
    CHECK(asks::SavedFor(Kind::PwSave, true, { permissions::BLOCK }) == Saved::Ask);
}

void AnUnshownRequestGetsItsFallback() {
    // the window is closing, or the request could not be queued
    CHECK(asks::UnshownAnswer(Kind::Unload) == asks::Unshown::Leave);   // the page may go
    CHECK(asks::UnshownAnswer(Kind::Perm) == asks::Unshown::Dismiss);   // not a block: asked again later
    CHECK(asks::UnshownAnswer(Kind::Alert) == asks::Unshown::Refuse);
    CHECK(asks::UnshownAnswer(Kind::Confirm) == asks::Unshown::Refuse);
    CHECK(asks::UnshownAnswer(Kind::Prompt) == asks::Unshown::Refuse);
    CHECK(asks::UnshownAnswer(Kind::Media) == asks::Unshown::Refuse);   // cancelled
}

void TheMediaChoiceOpensSavesOrDoesNothing() {
    CHECK(asks::MediaAnswer(true, false) == asks::MediaReply::Open);
    CHECK(asks::MediaAnswer(false, true) == asks::MediaReply::Save);
    CHECK(asks::MediaAnswer(false, false) == asks::MediaReply::Nothing);   // Cancel
}

// A small table: Location (page bit 1), Camera (page bit 2, media bit 4), Microphone (page bit 4,
// media bit 8). Every other kind answers to no bit.
std::array<asks::PermBits, (size_t)permissions::Kind::Count> SmallTable() {
    std::array<asks::PermBits, (size_t)permissions::Kind::Count> t{};
    t[(size_t)permissions::Kind::Location] = { 1, 0 };
    t[(size_t)permissions::Kind::Camera] = { 2, 4 };
    t[(size_t)permissions::Kind::Microphone] = { 4, 8 };
    return t;
}

void TheBitsOfARequestBecomeItsPermissions() {
    auto t = SmallTable();
    const size_t n = t.size();
    using K = permissions::Kind;

    std::vector<K> k = asks::PermissionKinds(false, 2, t.data(), n);
    CHECK(k.size() == 1 && k[0] == K::Camera);

    // several at once, in the order of the kinds
    k = asks::PermissionKinds(false, 1 | 4, t.data(), n);
    CHECK(k.size() == 2 && k[0] == K::Location && k[1] == K::Microphone);

    // a request with no bit at all is Other
    k = asks::PermissionKinds(false, 0, t.data(), n);
    CHECK(k.size() == 1 && k[0] == K::Other);
}

void AnUnknownBitIsOtherAndKeepsTheKnownOnes() {
    auto t = SmallTable();
    const size_t n = t.size();
    using K = permissions::Kind;

    std::vector<K> k = asks::PermissionKinds(false, 2 | (1u << 20), t.data(), n);
    CHECK(k.size() == 2 && k[0] == K::Camera && k[1] == K::Other);

    k = asks::PermissionKinds(false, 1u << 20, t.data(), n);
    CHECK(k.size() == 1 && k[0] == K::Other);
}

void MediaRequestsUseTheMediaBits() {
    auto t = SmallTable();
    const size_t n = t.size();
    using K = permissions::Kind;

    // the camera's media bit is 4, its page bit is 2
    std::vector<K> k = asks::PermissionKinds(true, 4, t.data(), n);
    CHECK(k.size() == 1 && k[0] == K::Camera);

    // a page bit does not count as a media bit: Location has no media row, so this is Other
    k = asks::PermissionKinds(true, 1, t.data(), n);
    CHECK(k.size() == 1 && k[0] == K::Other);
}

void RequestsAreShownOneAfterTheOther() {
    asks::Serial<int> q;
    CHECK(!q.Busy());
    CHECK(q.Push(1));          // nothing on screen: the caller starts showing
    CHECK(q.Busy());
    CHECK(!q.Push(2));         // busy: queued, the caller keeps going
    CHECK(!q.Push(3));
    CHECK(q.Size() == 3);

    int v = 0;
    CHECK(q.Pop(v) && v == 1);
    CHECK(q.Pop(v) && v == 2);
    CHECK(q.Pop(v) && v == 3);
    CHECK(!q.Pop(v));          // empty: the queue is idle again
    CHECK(!q.Busy());

    CHECK(q.Push(4));          // the next request starts a new round
    CHECK(q.Pop(v) && v == 4);
    CHECK(!q.Pop(v));
}

}  // namespace

void AsksTests() {
    EnterAndEscPickTheRightButtons();
    OnlyButtonOneAcceptsAPageQuestion();
    APermissionPromptReplies();
    ThePasswordDialogStoresDeniesOrWaits();
    ASiteKeepsAllowAndBlockButNotADismissal();
    ASavedBlockDeniesEvenWhenOthersAreUnanswered();
    ASavedAllowIsAllowedWithoutAPrompt();
    AnUnansweredOrPartlyAnsweredRequestIsAsked();
    OnlyPermissionRequestsAreAnsweredFromSavedChoices();
    AnUnshownRequestGetsItsFallback();
    TheMediaChoiceOpensSavesOrDoesNothing();
    TheBitsOfARequestBecomeItsPermissions();
    AnUnknownBitIsOtherAndKeepsTheKnownOnes();
    MediaRequestsUseTheMediaBits();
    RequestsAreShownOneAfterTheOther();
}
