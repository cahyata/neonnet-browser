// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

#include "menuacc.h"

#include <oleacc.h>

#include <algorithm>

namespace winui {

namespace {

// Child ids: 0 is the menu itself, row i is child i + 1. The rows are simple elements: they
// have no object of their own, so clients ask this object about them by id.
class MenuAccessible final : public IAccessible {
public:
    MenuAccessible(std::shared_ptr<MenuAccLink> link, IAccessible* proxy) : link_(std::move(link)), std_(proxy) {}
    ~MenuAccessible() { if (std_) std_->Release(); }

    // IUnknown
    STDMETHODIMP QueryInterface(REFIID riid, void** out) override {
        if (!out) return E_POINTER;
        if (riid == IID_IUnknown || riid == IID_IDispatch || riid == IID_IAccessible) {
            *out = static_cast<IAccessible*>(this);
            AddRef();
            return S_OK;
        }
        *out = nullptr;
        return E_NOINTERFACE;
    }
    STDMETHODIMP_(ULONG) AddRef() override { return (ULONG)InterlockedIncrement(&ref_); }
    STDMETHODIMP_(ULONG) Release() override {
        ULONG r = (ULONG)InterlockedDecrement(&ref_);
        if (!r) delete this;
        return r;
    }

    // IDispatch: the interface is used through its vtable, scripting is not supported.
    STDMETHODIMP GetTypeInfoCount(UINT* n) override { if (n) *n = 0; return S_OK; }
    STDMETHODIMP GetTypeInfo(UINT, LCID, ITypeInfo** t) override { if (t) *t = nullptr; return E_NOTIMPL; }
    STDMETHODIMP GetIDsOfNames(REFIID, LPOLESTR*, UINT, LCID, DISPID*) override { return E_NOTIMPL; }
    STDMETHODIMP Invoke(DISPID, REFIID, LCID, WORD, DISPPARAMS*, VARIANT*, EXCEPINFO*, UINT*) override { return E_NOTIMPL; }

    // IAccessible
    STDMETHODIMP get_accParent(IDispatch** p) override {
        if (!p) return E_POINTER;
        *p = nullptr;
        return std_ ? std_->get_accParent(p) : S_FALSE;
    }
    STDMETHODIMP get_accChildCount(LONG* n) override {
        if (!n) return E_POINTER;
        MenuAccSource* s = Src();
        *n = s ? s->AccRowCount() : 0;
        return s ? S_OK : E_FAIL;
    }
    STDMETHODIMP get_accChild(VARIANT v, IDispatch** p) override {
        if (!p) return E_POINTER;
        *p = nullptr;
        int row;
        HRESULT hr = Resolve(v, row);
        if (FAILED(hr)) return hr;
        if (row < 0) { AddRef(); *p = static_cast<IAccessible*>(this); return S_OK; }
        return S_FALSE;   // a simple element: no object of its own
    }
    STDMETHODIMP get_accName(VARIANT v, BSTR* name) override {
        if (!name) return E_POINTER;
        *name = nullptr;
        int row;
        HRESULT hr = Resolve(v, row);
        if (FAILED(hr)) return hr;
        std::wstring text = row < 0 ? Src()->AccTitle() : Src()->AccGetRow(row).name;
        if (text.empty()) return S_FALSE;
        *name = SysAllocString(text.c_str());
        return *name ? S_OK : E_OUTOFMEMORY;
    }
    STDMETHODIMP get_accValue(VARIANT, BSTR* p) override { if (p) *p = nullptr; return S_FALSE; }
    STDMETHODIMP get_accDescription(VARIANT, BSTR* p) override { if (p) *p = nullptr; return S_FALSE; }
    STDMETHODIMP get_accRole(VARIANT v, VARIANT* role) override {
        if (!role) return E_POINTER;
        VariantInit(role);
        int row;
        HRESULT hr = Resolve(v, row);
        if (FAILED(hr)) return hr;
        role->vt = VT_I4;
        role->lVal = row < 0 ? ROLE_SYSTEM_MENUPOPUP : Src()->AccGetRow(row).separator ? ROLE_SYSTEM_SEPARATOR : ROLE_SYSTEM_MENUITEM;
        return S_OK;
    }
    STDMETHODIMP get_accState(VARIANT v, VARIANT* state) override {
        if (!state) return E_POINTER;
        VariantInit(state);
        int row;
        HRESULT hr = Resolve(v, row);
        if (FAILED(hr)) return hr;
        state->vt = VT_I4;
        state->lVal = 0;
        if (row < 0) return S_OK;
        const AccRow r = Src()->AccGetRow(row);
        if (r.separator) return S_OK;
        if (r.disabled) state->lVal |= STATE_SYSTEM_UNAVAILABLE;
        else state->lVal |= STATE_SYSTEM_FOCUSABLE | STATE_SYSTEM_SELECTABLE;
        if (r.hot) state->lVal |= STATE_SYSTEM_FOCUSED | STATE_SYSTEM_SELECTED | STATE_SYSTEM_HOTTRACKED;
        if (r.checked) state->lVal |= STATE_SYSTEM_CHECKED;
        if (!r.visible) state->lVal |= STATE_SYSTEM_OFFSCREEN;
        return S_OK;
    }
    STDMETHODIMP get_accHelp(VARIANT, BSTR* p) override { if (p) *p = nullptr; return S_FALSE; }
    STDMETHODIMP get_accHelpTopic(BSTR* file, VARIANT, LONG* topic) override {
        if (file) *file = nullptr;
        if (topic) *topic = 0;
        return S_FALSE;
    }
    STDMETHODIMP get_accKeyboardShortcut(VARIANT v, BSTR* keys) override {
        if (!keys) return E_POINTER;
        *keys = nullptr;
        int row;
        HRESULT hr = Resolve(v, row);
        if (FAILED(hr)) return hr;
        if (row < 0) return S_FALSE;
        const AccRow r = Src()->AccGetRow(row);
        if (r.keys.empty()) return S_FALSE;
        *keys = SysAllocString(r.keys.c_str());
        return *keys ? S_OK : E_OUTOFMEMORY;
    }
    STDMETHODIMP get_accFocus(VARIANT* v) override {
        if (!v) return E_POINTER;
        VariantInit(v);
        MenuAccSource* s = Src();
        if (!s) return E_FAIL;
        v->vt = VT_I4;
        v->lVal = CHILDID_SELF;
        for (int i = 0, n = s->AccRowCount(); i < n; i++)
            if (s->AccGetRow(i).hot) { v->lVal = i + 1; break; }
        return S_OK;
    }
    STDMETHODIMP get_accSelection(VARIANT* v) override {
        if (!v) return E_POINTER;
        VariantInit(v);
        MenuAccSource* s = Src();
        if (!s) return E_FAIL;
        for (int i = 0, n = s->AccRowCount(); i < n; i++)
            if (s->AccGetRow(i).hot) { v->vt = VT_I4; v->lVal = i + 1; return S_OK; }
        return S_FALSE;   // VT_EMPTY: nothing selected
    }
    STDMETHODIMP get_accDefaultAction(VARIANT v, BSTR* action) override {
        if (!action) return E_POINTER;
        *action = nullptr;
        int row;
        HRESULT hr = Resolve(v, row);
        if (FAILED(hr)) return hr;
        if (row < 0) return S_FALSE;
        const AccRow r = Src()->AccGetRow(row);
        if (r.separator || r.disabled) return S_FALSE;
        *action = SysAllocString(L"Execute");
        return *action ? S_OK : E_OUTOFMEMORY;
    }
    STDMETHODIMP accSelect(LONG flags, VARIANT v) override {
        int row;
        HRESULT hr = Resolve(v, row);
        if (FAILED(hr)) return hr;
        if (row < 0 || !(flags & (SELFLAG_TAKEFOCUS | SELFLAG_TAKESELECTION))) return S_FALSE;
        const AccRow r = Src()->AccGetRow(row);
        if (r.separator || r.disabled) return S_FALSE;
        Src()->AccSelect(row);
        return S_OK;
    }
    STDMETHODIMP accLocation(LONG* x, LONG* y, LONG* w, LONG* h, VARIANT v) override {
        if (!x || !y || !w || !h) return E_POINTER;
        *x = *y = *w = *h = 0;
        int row;
        HRESULT hr = Resolve(v, row);
        if (FAILED(hr)) return hr;
        RECT r{};
        if (row < 0) {
            if (!GetWindowRect(link_->hwnd, &r)) return E_FAIL;
        } else {
            const AccRow a = Src()->AccGetRow(row);
            POINT tl{ a.rect.left, a.rect.top }, br{ a.rect.right, a.rect.bottom };
            ClientToScreen(link_->hwnd, &tl);
            ClientToScreen(link_->hwnd, &br);
            r = { tl.x, tl.y, br.x, br.y };
        }
        *x = r.left; *y = r.top; *w = r.right - r.left; *h = r.bottom - r.top;
        return S_OK;
    }
    STDMETHODIMP accNavigate(LONG dir, VARIANT start, VARIANT* end) override {
        if (!end) return E_POINTER;
        VariantInit(end);
        int row;
        HRESULT hr = Resolve(start, row);
        if (FAILED(hr)) return hr;
        const int n = Src()->AccRowCount();
        int target = -2;   // -2: nothing there
        if (row < 0) {
            if (dir == NAVDIR_FIRSTCHILD) target = n > 0 ? 0 : -2;
            else if (dir == NAVDIR_LASTCHILD) target = n > 0 ? n - 1 : -2;
            else return std_ ? std_->accNavigate(dir, start, end) : S_FALSE;   // siblings of the menu itself
        } else if (dir == NAVDIR_NEXT || dir == NAVDIR_DOWN) {
            target = row + 1 < n ? row + 1 : -2;
        } else if (dir == NAVDIR_PREVIOUS || dir == NAVDIR_UP) {
            target = row > 0 ? row - 1 : -2;
        } else if (dir == NAVDIR_FIRSTCHILD || dir == NAVDIR_LASTCHILD) {
            return S_FALSE;   // a row has no children
        } else {
            return S_FALSE;   // left and right: the menu is one column
        }
        if (target == -2) return S_FALSE;
        end->vt = VT_I4;
        end->lVal = target + 1;
        return S_OK;
    }
    STDMETHODIMP accHitTest(LONG x, LONG y, VARIANT* v) override {
        if (!v) return E_POINTER;
        VariantInit(v);
        MenuAccSource* s = Src();
        if (!s) return E_FAIL;
        POINT p{ x, y };
        RECT win{};
        if (!GetWindowRect(link_->hwnd, &win) || !PtInRect(&win, p)) return S_FALSE;   // VT_EMPTY: outside
        ScreenToClient(link_->hwnd, &p);
        v->vt = VT_I4;
        v->lVal = CHILDID_SELF;
        for (int i = 0, n = s->AccRowCount(); i < n; i++) {
            const AccRow r = s->AccGetRow(i);
            if (r.visible && PtInRect(&r.rect, p)) { v->lVal = i + 1; break; }
        }
        return S_OK;
    }
    STDMETHODIMP accDoDefaultAction(VARIANT v) override {
        int row;
        HRESULT hr = Resolve(v, row);
        if (FAILED(hr)) return hr;
        if (row < 0) return S_FALSE;
        const AccRow r = Src()->AccGetRow(row);
        if (r.separator || r.disabled) return S_FALSE;
        Src()->AccInvoke(row);
        return S_OK;
    }
    STDMETHODIMP put_accName(VARIANT, BSTR) override { return S_FALSE; }
    STDMETHODIMP put_accValue(VARIANT, BSTR) override { return S_FALSE; }

private:
    MenuAccSource* Src() const { return link_ ? link_->src : nullptr; }

    // varChild -> row index, or -1 for the menu itself. The menu may have closed since the
    // client got this object (Src() is null then).
    HRESULT Resolve(const VARIANT& v, int& row) const {
        row = -1;
        MenuAccSource* s = Src();
        if (!s) return E_FAIL;
        if (v.vt != VT_I4) return E_INVALIDARG;
        if (v.lVal == CHILDID_SELF) return S_OK;
        const int i = (int)v.lVal - 1;
        if (i < 0 || i >= s->AccRowCount()) return E_INVALIDARG;
        row = i;
        return S_OK;
    }

    LONG ref_ = 1;
    std::shared_ptr<MenuAccLink> link_;
    IAccessible* std_ = nullptr;   // the system's object for the window: parent and siblings
};

} // namespace

std::shared_ptr<MenuAccLink> MakeMenuAccLink(HWND hwnd, MenuAccSource* src) {
    auto l = std::make_shared<MenuAccLink>();
    l->hwnd = hwnd;
    l->src = src;
    return l;
}

LRESULT AnswerMenuGetObject(const std::shared_ptr<MenuAccLink>& link, WPARAM wp, LPARAM lp) {
    if (!link || !link->src || (LONG)lp != OBJID_CLIENT) return 0;
    IAccessible* std_ = nullptr;
    CreateStdAccessibleObject(link->hwnd, OBJID_CLIENT, IID_IAccessible, reinterpret_cast<void**>(&std_));
    auto* acc = new MenuAccessible(link, std_);
    LRESULT r = LresultFromObject(IID_IAccessible, wp, acc);
    acc->Release();
    return r;
}

} // namespace winui
