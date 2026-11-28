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

// ---- language

// The app sets window.__nnLang when the page is loaded, and again when the user changes the language.
const inIndonesian = () => window.__nnLang === 'id';

// The links in the top bar, in the order they are in every page.
const NAV_LINKS = {
  en: ['SETTINGS', 'EXTENSIONS', 'BOOKMARKS', 'HISTORY', 'DOWNLOADS'],
  id: ['PENGATURAN', 'EKSTENSI', 'MARKAH', 'RIWAYAT', 'UNDUHAN']
};

// `apply(isId)` puts the page's own words in; the links of the top bar are done here. It runs when
// the app changes the language, and at once when the page starts in Indonesian, unless `atStart`
// is false (for a page that applies the language when its data has arrived). Returns the function
// that applies a language ('en' or 'id') to the page.
function pageLanguage(apply, atStart = true){
  const change = lang => {
    const isId = lang === 'id', words = NAV_LINKS[isId ? 'id' : 'en'];
    document.documentElement.lang = isId ? 'id' : 'en';
    document.querySelectorAll('.hud-link').forEach((a, i) => { if(words[i]) a.textContent = words[i]; });
    apply(isId);
  };
  window.__nnSetLang = change;
  if(atStart && inIndonesian()) change('id');
  return change;
}

// ---- two clicks to act

// The label of a button that waits for its second click.
const confirmLabel = () => inIndonesian() ? 'YAKIN?' : 'CONFIRM?';

// The first click arms the button for three seconds, the second one runs the action. Afterwards the
// button reads as before; `label()` says how, for a button whose words may change meanwhile.
function twoStep(btn, run, label){
  let before = '', timer = 0;
  const disarm = () => { clearTimeout(timer); timer = 0; btn.classList.remove('arm'); btn.textContent = label ? label() : before; };
  btn.onclick = async e => {
    if(e) e.stopPropagation();
    if(!timer){
      before = btn.textContent;
      btn.classList.add('arm'); btn.textContent = confirmLabel();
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
