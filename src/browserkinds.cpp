// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

#include "browserkinds.h"

namespace browserkinds {

Registry::Registry() : toolbar_(0), panel_(0), extPopup_(0), extCtl_(0) {
    for (auto& d : dock_) d.store(0);
}

// The atomic that holds the kind's id, or nullptr for Tab and for a dock slot out of range.
std::atomic<int>* Registry::Slot(Kind kind, int slot) {
    switch (kind) {
    case Kind::Toolbar:  return &toolbar_;
    case Kind::Panel:    return &panel_;
    case Kind::ExtPopup: return &extPopup_;
    case Kind::ExtCtl:   return &extCtl_;
    case Kind::Dock:     return slot >= 0 && slot < DOCKS ? &dock_[slot] : nullptr;
    case Kind::Tab:      return nullptr;
    }
    return nullptr;
}

const std::atomic<int>* Registry::Slot(Kind kind, int slot) const {
    return const_cast<Registry*>(this)->Slot(kind, slot);
}

void Registry::Bind(Kind kind, int browserId, int slot) {
    if (std::atomic<int>* s = Slot(kind, slot)) s->store(browserId);
}

void Registry::Unbind(Kind kind, int slot) {
    if (std::atomic<int>* s = Slot(kind, slot)) s->store(0);
}

int Registry::IdOf(Kind kind, int slot) const {
    const std::atomic<int>* s = Slot(kind, slot);
    return s ? s->load() : 0;
}

Kind Registry::Of(int browserId, int* slot) const {
    if (browserId == 0) return Kind::Tab;
    if (toolbar_.load() == browserId) return Kind::Toolbar;
    if (panel_.load() == browserId) return Kind::Panel;
    if (extPopup_.load() == browserId) return Kind::ExtPopup;
    if (extCtl_.load() == browserId) return Kind::ExtCtl;
    for (int i = 0; i < DOCKS; i++) {
        if (dock_[i].load() == browserId) {
            if (slot) *slot = i;
            return Kind::Dock;
        }
    }
    return Kind::Tab;
}

bool Registry::Is(Kind kind, int browserId) const {
    return browserId != 0 && Of(browserId) == kind;
}

bool Registry::IsUi(int browserId) const {
    return Is(Kind::Toolbar, browserId) || Is(Kind::Panel, browserId);
}

}  // namespace browserkinds
