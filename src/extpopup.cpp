// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

#include "extpopup.h"
#include <cstdio>
#include <algorithm>

namespace extpopup {

namespace {

int Dip(int dips, int dpi) {
    return (dips * dpi + 48) / 96;
}

}  // namespace

Rect Place(const Rect& bounds, int anchorRight, int wantW, int wantH, int dpi) {
    const int bw = bounds.right - bounds.left;
    const int bh = bounds.bottom - bounds.top;
    if (bw <= 0 || bh <= 0) return bounds;

    if (dpi <= 0) dpi = 96;

    const int minW = Dip(25, dpi);
    const int minH = Dip(25, dpi);
    if (bw < minW || bh < minH) return bounds;

    const int maxW = Dip(800, dpi);
    const int maxH = Dip(600, dpi);
    const int margin = Dip(8, dpi);

    // Unknown size defaults to 320x240 DIP so the panel has a sensible initial footprint before
    // the popup page finishes laying out and reports its real size.
    int w = wantW > 0 ? wantW : Dip(320, dpi);
    int h = wantH > 0 ? wantH : Dip(240, dpi);

    const int capW = std::min(maxW, std::max(minW, bw - 2 * margin));
    const int capH = std::min(maxH, std::max(minH, bh - 2 * margin));
    w = std::clamp(w, minW, capW);
    h = std::clamp(h, minH, capH);

    int right = anchorRight;
    int left = right - w;
    int top = bounds.top;
    int bottom = top + h;

    if (right > bounds.right) {
        right = bounds.right;
        left = right - w;
    }
    if (left < bounds.left) {
        left = bounds.left;
        right = left + w;
    }
    if (bottom > bounds.bottom) {
        bottom = bounds.bottom;
        top = bottom - h;
    }
    if (top < bounds.top) {
        top = bounds.top;
        bottom = top + h;
    }

    return Rect{left, top, right, bottom};
}

Request Decide(const std::wstring& openId, const std::wstring& id) {
    if (openId.empty()) return Request::Open;
    if (openId == id) return Request::Close;
    return Request::Switch;
}

Reaction React(Event e) {
    switch (e) {
    case Event::WindowResized:
    case Event::WindowMoved:
        return Reaction::Reposition;
    default:
        return Reaction::Close;
    }
}

std::string PopupScriptFor(const std::string& pageUrl) {
    std::string quoted = "\"";
    for (unsigned char ch : pageUrl) {
        if (ch == '"' || ch == '\\') { quoted += '\\'; quoted += (char)ch; }
        else if (ch < 0x20 || ch == '<' || ch == '>' || ch == '&') { char b[8]; snprintf(b, sizeof(b), "\\u%04x", ch); quoted += b; }
        else quoted += (char)ch;
    }
    quoted += "\"";
    return "window.__nnExtPopupPage=" + quoted + ";" + PopupScript();
}

const char* PopupScript() {
    static const char kScript[] = R"NNJS((function () {
  'use strict';
  if (typeof window === 'undefined') return;
  if (window.__nnExtPopupInit) return;
  window.__nnExtPopupInit = true;

  try {
    if (typeof chrome !== 'undefined' && chrome && chrome.tabs && typeof chrome.tabs.query === 'function') {
      var origQuery = chrome.tabs.query.bind(chrome.tabs);
      var targetPromise = null;
      try {
        // A new browser counts as the last focused window, so "the last focused one" may be this popup. The page
        // it was opened for is named by main.cpp (the address of the tab that was showing): look that tab up first.
        var asTarget = function (tabs) {
          if (tabs && tabs.length > 0 && tabs[0] && tabs[0].windowId != null) {
            return { id: tabs[0].id, windowId: tabs[0].windowId };
          }
          return null;
        };
        var pageUrl = typeof window.__nnExtPopupPage === 'string' ? window.__nnExtPopupPage : '';
        var viaFocus = function () {
          return origQuery({ active: true, lastFocusedWindow: true }).then(asTarget, function () { return null; });
        };
        var all = pageUrl ? origQuery({}) : null;
        if (all && typeof all.then === 'function') {
          targetPromise = all.then(function (tabs) {
            var hits = (tabs || []).filter(function (t) { return t && t.url === pageUrl && t.windowId != null; });
            var best = hits.filter(function (t) { return t.active; })[0] || hits[0];
            return best ? { id: best.id, windowId: best.windowId } : viaFocus();
          }, viaFocus);
        } else {
          targetPromise = viaFocus();
        }
      } catch (e) {
        targetPromise = null;
      }

      var getTarget = function () {
        return targetPromise || Promise.resolve(null);
      };

      var cloneWithWindow = function (info, windowId) {
        var out = Object.assign({}, info);
        delete out.currentWindow;
        out.windowId = windowId;
        return out;
      };

      chrome.tabs.query = function (info, cb) {
        if (!info || info.currentWindow !== true) {
          return origQuery.apply(this, arguments);
        }
        if (typeof cb === 'function') {
          getTarget().then(function (target) {
            var q = target ? cloneWithWindow(info, target.windowId) : info;
            try {
              origQuery(q, cb);
            } catch (e) {
              cb([]);
            }
          });
          return;
        }
        return getTarget().then(function (target) {
          var q = target ? cloneWithWindow(info, target.windowId) : info;
          return origQuery(q);
        });
      };

      if (chrome.windows && typeof chrome.windows.get === 'function') {
        var origGet = chrome.windows.get.bind(chrome.windows);
        var wrapWindowGetter = function (origFn) {
          return function (optsOrCb, maybeCb) {
            var opts = optsOrCb;
            var cb = maybeCb;
            if (typeof optsOrCb === 'function') {
              cb = optsOrCb;
              opts = undefined;
            }
            var hasOpts = opts !== undefined;
            if (typeof cb === 'function') {
              getTarget().then(function (target) {
                try {
                  if (target) {
                    if (hasOpts) origGet(target.windowId, opts, cb);
                    else origGet(target.windowId, cb);
                  } else {
                    if (hasOpts) origFn(opts, cb);
                    else origFn(cb);
                  }
                } catch (e) {
                  cb(undefined);
                }
              });
              return;
            }
            return getTarget().then(function (target) {
              if (target) {
                return hasOpts ? origGet(target.windowId, opts) : origGet(target.windowId);
              }
              return hasOpts ? origFn(opts) : origFn();
            });
          };
        };

        if (typeof chrome.windows.getCurrent === 'function') {
          chrome.windows.getCurrent = wrapWindowGetter(chrome.windows.getCurrent.bind(chrome.windows));
        }
        if (typeof chrome.windows.getLastFocused === 'function') {
          chrome.windows.getLastFocused = wrapWindowGetter(chrome.windows.getLastFocused.bind(chrome.windows));
        }
      }
    }
  } catch (e) {}

  try {
    var lastW = -1;
    var lastH = -1;
    var rafPending = false;
    var ro = null;
    var observedRoot = null;
    var observedBody = null;

    var reportSize = function () {
      rafPending = false;
      try {
        if (typeof window.__nnExtPopupSize !== 'function') return;
        if (typeof document === 'undefined' || !document || !document.documentElement) return;
        // The size the page declares for itself: its body box. The root's scroll size would never be smaller
        // than the panel is now (a block is as wide as its window), so the panel could only grow.
        var root = document.documentElement;
        var box = document.body || root;
        var rect = box.getBoundingClientRect();
        var w = Math.ceil(Math.max(box.scrollWidth || 0, rect.right || 0));
        var h = Math.ceil(Math.max(box.scrollHeight || 0, rect.bottom || 0));
        if (w !== lastW || h !== lastH) {
          lastW = w;
          lastH = h;
          window.__nnExtPopupSize(w, h);
        }
      } catch (e) {}
    };

    var scheduleSize = function () {
      if (rafPending) return;
      rafPending = true;
      if (typeof requestAnimationFrame === 'function') {
        requestAnimationFrame(reportSize);
      } else {
        rafPending = false;
        reportSize();
      }
    };

    var attachObservers = function () {
      try {
        if (typeof ResizeObserver !== 'function') return;
        if (typeof document === 'undefined' || !document) return;
        if (!ro) {
          ro = new ResizeObserver(function () {
            scheduleSize();
          });
        }
        if (document.documentElement && document.documentElement !== observedRoot) {
          observedRoot = document.documentElement;
          ro.observe(observedRoot);
        }
        if (document.body && document.body !== observedBody) {
          observedBody = document.body;
          ro.observe(observedBody);
        }
      } catch (e) {}
    };

    if (typeof document !== 'undefined' && document) {
      if (document.readyState === 'complete') {
        attachObservers();
        scheduleSize();
      } else {
        if (document.readyState !== 'loading') {
          attachObservers();
        }
        if (typeof document.addEventListener === 'function') {
          document.addEventListener('DOMContentLoaded', function () {
            attachObservers();
            scheduleSize();
          });
        }
        if (typeof window.addEventListener === 'function') {
          window.addEventListener('load', function () {
            attachObservers();
            scheduleSize();
          });
        }
      }
    }
  } catch (e) {}
})();)NNJS";
    return kScript;
}

namespace {
bool SameRect(const Rect& a, const Rect& b) {
    return a.left == b.left && a.top == b.top && a.right == b.right && a.bottom == b.bottom;
}
}  // namespace

Plan Session::Move(const Rect& bounds, int dpi) {
    Plan p;
    const Rect r = Place(bounds, anchor_, wantW_, wantH_, dpi);
    if (SameRect(r, placed_)) return p;
    placed_ = r;
    p.move = true;
    p.rect = r;
    return p;
}

Plan Session::Request(const std::wstring& id, int anchorRight, const Rect& bounds, int dpi) {
    Plan p;
    const bool wasOpen = !id_.empty();
    const extpopup::Request what = Decide(id_, id);
    if (what == extpopup::Request::Close) {
        Closed();
        p.close = true;
        return p;
    }
    p.close = wasOpen;   // Switch: the other one goes first
    Closed();
    id_ = id;
    anchor_ = anchorRight;
    placed_ = Place(bounds, anchor_, 0, 0, dpi);
    p.open = true;
    p.rect = placed_;
    return p;
}

Plan Session::Resize(int wantW, int wantH, const Rect& bounds, int dpi) {
    if (id_.empty() || (wantW == wantW_ && wantH == wantH_)) return {};
    wantW_ = wantW;
    wantH_ = wantH;
    return Move(bounds, dpi);
}

Plan Session::On(Event e, const Rect& bounds, int dpi) {
    if (id_.empty()) return {};
    switch (React(e)) {
    case Reaction::Close: {
        Closed();
        Plan p;
        p.close = true;
        return p;
    }
    case Reaction::Reposition: return Move(bounds, dpi);
    case Reaction::Keep: break;
    }
    return {};
}

void Session::Closed() {
    id_.clear();
    anchor_ = wantW_ = wantH_ = 0;
    placed_ = Rect();
}

}  // namespace extpopup
