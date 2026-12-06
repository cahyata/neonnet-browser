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
