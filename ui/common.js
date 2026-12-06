// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// What NeonNet's list pages share: history, bookmarks, downloads, passwords, permissions,
// extensions and settings. A page that has <!--nn:common--> in its head gets this script and
// common.css there (InsertCommonTags() in main.cpp), so its own style and script can build on them.

const $ = s => document.querySelector(s);

// ---- addresses

// An address a page may link to.
const safe = u => /^(https?:|file:)/i.test(u);
// The host of an address, or the whole address when it has none.
function host(u){ try { return new URL(u).host || u; } catch(e){ return u; } }

// ---- the app

// The JSON answer of https://neonnet.ui/api/<path>.
async function api(path){ const r = await fetch('/api/' + path, {cache: 'no-store'}); return r.json(); }
// A click handler that asks the app for `path` with api(), then calls `again` (the page's load) to show
// what changed. It takes the same arguments as the handler it replaces, so twoStep() can wrap it too.
function apiThen(path, again){ return async () => { await api(path); again(); }; }

// ---- language

// The app sets window.__nnLang when the page is loaded, and again when the user changes the language.
const inIndonesian = () => window.__nnLang === 'id';
// The locale dates are written in.
const dateLocale = () => inIndonesian() ? 'id-ID' : 'en-GB';

// A page is written in English. Its Indonesian is one list keyed by that English; these are the
// words the pages share, and a page adds its own with pageLanguage().
const WORDS = Object.assign(Object.create(null), {
  'Skip to main content': 'Lompat ke konten utama',
  'Clear filter': 'Kosongkan filter',
  'NeonNet pages': 'Halaman NeonNet',
  'SETTINGS': 'PENGATURAN', 'EXTENSIONS': 'EKSTENSI', 'BOOKMARKS': 'MARKAH', 'HISTORY': 'RIWAYAT', 'DOWNLOADS': 'UNDUHAN',
  'PASSWORDS': 'KATA SANDI', 'SITE PERMISSIONS': 'IZIN SITUS',
  'CANCEL': 'BATAL', 'SAVE': 'SIMPAN', 'SAVED': 'TERSIMPAN', 'DELETE': 'HAPUS', 'EDIT': 'UBAH',
  'CONFIRM?': 'YAKIN?',
  'TODAY': 'HARI INI', 'YESTERDAY': 'KEMARIN',
  'No matches for "{0}".': 'Tidak ada yang cocok dengan "{0}".'
});

// `english` in the language of the interface, with {0}, {1} ... replaced by `values`.
function tr(english, ...values){
  const text = inIndonesian() && english in WORDS ? WORDS[english] : english;
  return text.replace(/\{(\d)\}/g, (mark, i) => i < values.length ? values[i] : mark);
}

// What is written in the page itself: its text, tooltips, placeholders and ARIA labels that have an
// Indonesian entry. Returns the function that writes them in the language of the interface. What a
// page's script writes later is not covered by this; the script uses tr() for it.
function writtenText(){
  const found = [];
  const add = (english, write) => {
    const key = english.replace(/\s+/g, ' ').trim();
    // the space around the words stays as it is
    if(key in WORDS) found.push(() => write(inIndonesian() ? english.replace(/\S(?:[\s\S]*\S)?/, () => WORDS[key]) : english));
  };
  const walker = document.createTreeWalker(document.documentElement, NodeFilter.SHOW_TEXT);
  for(let node; (node = walker.nextNode());)
    if(!node.parentElement.closest('script,style')) add(node.nodeValue, text => { node.nodeValue = text; });
  // tip.js moves a title into data-nn-tip as soon as the page is parsed
  for(const name of ['data-nn-tip', 'title', 'placeholder', 'aria-label'])
    for(const el of document.querySelectorAll('[' + name + ']')) add(el.getAttribute(name), text => el.setAttribute(name, text));
  return () => found.forEach(write => write());
}

// The links to the other pages in the top bar: the one place that lists them. A page marks where they
// go with <nav class="hud-links" data-pages> and the link of the page itself reads as "on". Passwords
// and site permissions are reached from Settings, so they are not here. Written in English: the words
// are in WORDS, and pageLanguage() runs this before it collects the text to translate.
const HUD_PAGES = [['settings', 'SETTINGS'], ['extensions', 'EXTENSIONS'], ['bookmarks', 'BOOKMARKS'], ['history', 'HISTORY'], ['downloads', 'DOWNLOADS']];
function hudNav(){
  const nav = document.querySelector('nav.hud-links[data-pages]');
  if(!nav) return;
  const here = location.pathname.replace(/^\//, '').replace(/^userscripts\.html$/, 'extensions.html');
  for(const [name, label] of HUD_PAGES){
    const a = document.createElement('a');
    a.className = 'hud-link' + (here === name + '.html' ? ' on' : '');
    if(here === name + '.html') a.setAttribute('aria-current', 'page');
    a.href = location.origin + '/' + name + '.html';
    a.textContent = label;
    nav.appendChild(a);
  }
}

// Puts the page into the language of the interface, now and whenever the user changes it. `words` is
// the page's Indonesian, `redraw` writes again what the page's script wrote (it runs after a change,
// not now). Call it before the script writes anything into the page.
function pageLanguage(words, redraw){
  Object.assign(WORDS, words);
  hudNav();
  const written = writtenText();
  const show = () => { document.documentElement.lang = inIndonesian() ? 'id' : 'en'; written(); };
  window.__nnSetLang = () => { show(); redraw(); };
  show();
}

// ---- focus

const FOCUSABLE = 'a[href],button:not([disabled]),input:not([disabled]):not([type=hidden]),select:not([disabled]),textarea:not([disabled]),[tabindex]:not([tabindex="-1"])';
const visibleFocusable = root => [...root.querySelectorAll(FOCUSABLE)].filter(el => el.getClientRects().length);

// Runs `draw`, which rebuilds the list inside `root`, and gives the focus back if the rebuild took it
// away: to the control that is now where the focused one was (the next row after a delete, the last
// one when the list got shorter). Without it the focus falls to the page and a keyboard user starts again.
// `draw` may be async; keepFocus then returns its promise.
function keepFocus(root, draw){
  const a = document.activeElement;
  let path = null;
  if(a && a !== root && root.contains(a)){
    path = [];
    for(let n = a; n !== root; n = n.parentElement) path.unshift(Array.prototype.indexOf.call(n.parentElement.children, n));
  }
  const restore = value => {
    if(path && (!document.activeElement || document.activeElement === document.body)){
      let n = root;
      for(const i of path){ const c = n.children[i] || n.lastElementChild; if(!c) break; n = c; }
      const to = n.matches(FOCUSABLE) ? n : visibleFocusable(n)[0] || visibleFocusable(root).pop();
      if(to) to.focus({preventScroll: true});
    }
    return value;
  };
  const done = draw();
  return done && typeof done.then === 'function' ? done.then(restore) : restore(done);
}

// Makes `dialog` (the box, or the backdrop that holds it) a modal for assistive technology: role, name,
// Tab stays inside while it is shown, and the focus goes back to what opened it when it closes. It
// notices the page showing or hiding it (its class, style or hidden attribute), so the page's own
// open and close code stays as it is. `title` is the element that names it.
function dialogA11y(dialog, title){
  dialog.setAttribute('role', 'dialog');
  dialog.setAttribute('aria-modal', 'true');
  if(title){ if(!title.id) title.id = dialog.id + 'Title'; dialog.setAttribute('aria-labelledby', title.id); }
  const shown = () => !dialog.hidden && getComputedStyle(dialog).display !== 'none' && getComputedStyle(dialog).visibility !== 'hidden';
  let was = shown(), opener = null;
  new MutationObserver(() => {
    const now = shown();
    if(now && !was){ const a = document.activeElement; opener = a && a !== document.body && !dialog.contains(a) ? a : null; }
    else if(!now && was){
      const o = opener; opener = null;
      if(o && o.isConnected && (!document.activeElement || document.activeElement === document.body || dialog.contains(document.activeElement))) o.focus();
    }
    was = now;
  }).observe(dialog, {attributes: true, attributeFilter: ['class', 'style', 'hidden']});
  dialog.addEventListener('keydown', e => {
    if(e.key !== 'Tab' || !shown()) return;
    const items = visibleFocusable(dialog);
    if(!items.length) return;
    const first = items[0], last = items[items.length - 1];
    if(!dialog.contains(document.activeElement)){ e.preventDefault(); first.focus(); }
    else if(e.shiftKey && document.activeElement === first){ e.preventDefault(); last.focus(); }
    else if(!e.shiftKey && document.activeElement === last){ e.preventDefault(); first.focus(); }
  });
}

// ---- two clicks to act

// The first click arms the button for three seconds, the second one runs the action. Afterwards the
// button reads as before; `label()` says how, for a button whose words may change meanwhile.
function twoStep(btn, run, label){
  let before = '', timer = 0;
  const disarm = () => { clearTimeout(timer); timer = 0; btn.classList.remove('arm'); btn.textContent = label ? label() : before; };
  btn.onclick = async e => {
    if(e) e.stopPropagation();
    if(!timer){
      before = btn.textContent;
      btn.classList.add('arm'); btn.textContent = tr('CONFIRM?');
      timer = setTimeout(disarm, 3000);
      return;
    }
    disarm();
    await run();
  };
}

// ---- search

// Ctrl+K goes to `input` and selects what is in it.
function focusOnCtrlK(input){
  document.addEventListener('keydown', e => {
    if((e.ctrlKey || e.metaKey) && e.key.toLowerCase() === 'k'){ e.preventDefault(); input.focus(); input.select(); }
  });
}

// The search box in the top bar (#q), its button that empties it (#qClear) and Ctrl+K. `changed`
// runs when that button emptied the box, `typed` (else `changed`) after typing.
function searchBox(changed, typed = changed){
  const q = $('#q'), clear = $('#qClear');
  const mark = () => clear.classList.toggle('show', q.value.length > 0);
  q.addEventListener('input', () => { mark(); typed(); });
  clear.onclick = () => { q.value = ''; mark(); changed(); q.focus(); };
  focusOnCtrlK(q);
}
