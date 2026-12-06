// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// One tooltip for every NeonNet page (and the toolbar), in place of the native box Windows draws
// for a title attribute. Pages keep writing `title`; this takes it over: the text moves to
// data-nn-tip (so the native box never opens) and the element keeps a name for screen readers.
// The toolbar's window is only as tall as its strip, so it can hook in: window.nnTipHooks =
// { shown(left, right, bottom), hidden() } is called when the tip opens and closes there.
(() => {
  const ATTR = 'data-nn-tip', DELAY = 350;
  let tip = null, owner = null, timer = 0;

  const take = el => {
    const t = el.getAttribute('title');
    if(t === null) return;
    el.removeAttribute('title');
    if(!t.trim()){ el.removeAttribute(ATTR); return; }
    el.setAttribute(ATTR, t);
    // an icon button with no other name keeps this one; a button that holds only a symbol (✕ ◀ ▶ ✎) has none either
    if(!el.hasAttribute('aria-label') && !/[\p{L}\p{N}]/u.test(el.textContent) && el.matches('button,a,[role=button]')) el.setAttribute('aria-label', t);
    if(el === owner) fill();
  };
  const sweep = root => {
    if(root.nodeType !== 1) return;
    if(root.hasAttribute('title')) take(root);
    for(const el of root.querySelectorAll('[title]')) take(el);
  };

  const hide = () => {
    clearTimeout(timer); timer = 0;
    if(!tip || !tip.classList.contains('on')) { owner = null; return; }
    tip.classList.remove('on'); owner = null;
    const h = window.nnTipHooks; if(h && h.hidden) h.hidden();
  };
  const fill = () => { if(tip && owner) tip.textContent = owner.getAttribute(ATTR) || ''; };

  const show = () => {
    if(!owner || !owner.isConnected || !owner.getAttribute(ATTR)) return;
    if(!tip){ tip = document.createElement('div'); tip.id = 'nn-tip'; tip.setAttribute('role', 'tooltip'); document.documentElement.appendChild(tip); }
    fill();
    tip.classList.add('on');
    const r = owner.getBoundingClientRect(), w = tip.offsetWidth, h = tip.offsetHeight, vw = document.documentElement.clientWidth, vh = document.documentElement.clientHeight;
    const left = Math.max(4, Math.min(vw - w - 4, Math.round(r.left + r.width / 2 - w / 2)));
    // below the element; above it when there is no room (and it fits there)
    let top = Math.round(r.bottom) + 6;
    const hooks = window.nnTipHooks;
    if(!(hooks && hooks.shown) && top + h > vh - 4 && r.top - h - 6 >= 4) top = Math.round(r.top) - h - 6;
    tip.style.left = left + 'px'; tip.style.top = top + 'px';
    if(hooks && hooks.shown) hooks.shown(left, left + w, top + h);
  };

  const arm = el => {
    const t = el && el.closest('[' + ATTR + ']');
    if(t === owner) return;
    hide();
    if(!t) return;
    owner = t;
    timer = setTimeout(show, DELAY);
  };

  document.addEventListener('mouseover', e => arm(e.target.closest ? e.target : e.target.parentElement), true);
  document.addEventListener('mouseout', e => { if(owner && !(e.relatedTarget && owner.contains(e.relatedTarget))) hide(); }, true);
  document.addEventListener('focusin', e => { if(e.target.matches && e.target.matches(':focus-visible')) { arm(e.target); clearTimeout(timer); timer = setTimeout(show, 0); } }, true);
  document.addEventListener('focusout', hide, true);
  for(const ev of ['mousedown', 'keydown', 'wheel', 'dragstart']) document.addEventListener(ev, hide, true);
  window.addEventListener('blur', hide);
  window.addEventListener('scroll', hide, true);

  new MutationObserver(list => {
    for(const m of list){
      if(m.type === 'attributes') take(m.target);
      else for(const n of m.addedNodes) sweep(n);
    }
  }).observe(document.documentElement, {subtree: true, childList: true, attributes: true, attributeFilter: ['title']});
  sweep(document.documentElement);
})();
