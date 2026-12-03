// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

(() => {
  const HOST_ID = '__nn_reader_host';
  const existing = document.getElementById(HOST_ID);
  if (existing) {
    existing.remove();
    if (document.documentElement.dataset.nnOv !== undefined) {
      document.documentElement.style.overflow = document.documentElement.dataset.nnOv;
      delete document.documentElement.dataset.nnOv;
    }
    if (window.__nnReaderEsc) {
      window.removeEventListener('keydown', window.__nnReaderEsc, true);
      delete window.__nnReaderEsc;
    }
    return;
  }

  const badRe = /nav|sidebar|footer|header|menu|breadcrumb|comment|related|share|social|promo|banner|cookie|popup|modal|advert|sponsor|ad-|ads/i;
  const goodRe = /article|content|entry|post|story|main|body|text|prose|markdown/i;

  function scoreEl(el) {
    if (!el || el.offsetParent === null && el.tagName !== 'BODY') return -999;
    const cls = (el.className && typeof el.className === 'string' ? el.className : '') + ' ' + (el.id || '');
    if (badRe.test(cls) && !goodRe.test(cls)) return -200;
    const ps = el.querySelectorAll('p');
    let textLen = 0;
    for (const p of ps) {
      const t = (p.innerText || '').trim();
      if (t.length >= 25) textLen += t.length;
    }
    if (textLen < 120) {
      const t = (el.innerText || '').trim();
      if (t.length < 200) return 0;
      textLen = Math.min(t.length, 600);
    }
    let linkLen = 0;
    for (const a of el.querySelectorAll('a')) linkLen += (a.innerText || '').length;
    const linkDensity = textLen > 0 ? linkLen / textLen : 1;
    let sc = textLen * (1 - Math.min(0.85, linkDensity));
    if (el.tagName === 'ARTICLE' || el.tagName === 'MAIN') sc *= 1.45;
    if (goodRe.test(cls)) sc *= 1.3;
    return sc;
  }

  let best = document.querySelector('article, main, [role="main"]');
  let bestScore = best ? scoreEl(best) : 0;
  const cands = document.querySelectorAll('article, main, section, div');
  for (let i = 0; i < cands.length && i < 250; i++) {
    const sc = scoreEl(cands[i]);
    if (sc > bestScore) { bestScore = sc; best = cands[i]; }
  }
  if (!best || bestScore < 80) best = document.body;

  const clone = best.cloneNode(true);
  const rmSel = 'script, style, noscript, iframe, nav, aside, footer, header, form, button, input, select, textarea, [role="navigation"], [role="banner"], [role="complementary"], [class*="sidebar"], [class*="comment"], [class*="share"], [class*="social"], [class*="promo"], [class*="advert"], [class*="related"], [id*="sidebar"], [id*="comment"]';
  clone.querySelectorAll(rmSel).forEach(n => n.remove());
  clone.querySelectorAll('*').forEach(n => {
    n.removeAttribute('style');
    if (n.tagName === 'IMG') {
      if (!n.getAttribute('src') && n.dataset && n.dataset.src) n.setAttribute('src', n.dataset.src);
      n.removeAttribute('width'); n.removeAttribute('height');
    }
  });

  const h1 = document.querySelector('article h1, main h1, h1');
  const title = (h1 && h1.innerText.trim()) || document.title || location.hostname;
  const firstCloneH1 = clone.querySelector('h1');
  if (firstCloneH1 && firstCloneH1.innerText.trim() === title) firstCloneH1.remove();
  const metaAuthor = document.querySelector('meta[name="author"], meta[property="article:author"]');
  const author = metaAuthor ? metaAuthor.content.trim() : '';
  const words = (clone.innerText || '').trim().split(/\s+/).filter(Boolean).length;
  const mins = Math.max(1, Math.round(words / 200));

  document.documentElement.dataset.nnOv = document.documentElement.style.overflow || '';
  document.documentElement.style.overflow = 'hidden';

  const host = document.createElement('div');
  host.id = HOST_ID;
  host.style.cssText = 'position:fixed;inset:0;z-index:2147483647;';
  const shadow = host.attachShadow({ mode: 'open' });

  const themes = {
    neon:  { bg:'#0b051d', fg:'#e8dcff', muted:'#9b86c9', acc:'#00e5ff', acc2:'#ff2e97', bar:'#130930', border:'rgba(0,229,255,.28)', code:'#190c3d' },
    dark:  { bg:'#141418', fg:'#e4e4e7', muted:'#9ca3af', acc:'#38bdf8', acc2:'#f472b6', bar:'#1c1c22', border:'rgba(255,255,255,.12)', code:'#23232b' },
    sepia: { bg:'#f4ecd8', fg:'#2c241b', muted:'#786855', acc:'#9a4d1c', acc2:'#b45309', bar:'#ebe0c5', border:'rgba(120,104,85,.25)', code:'#e8dcc0' },
    light: { bg:'#fafafa', fg:'#18181b', muted:'#6b7280', acc:'#0284c7', acc2:'#db2777', bar:'#f1f1f4', border:'rgba(0,0,0,.12)', code:'#f0f0f5' }
  };
  let curTheme = (window.__nnReaderDef && window.__nnReaderDef.theme) || localStorage.getItem('__nn_rd_theme') || 'neon';
  if (!themes[curTheme]) curTheme = 'neon';
  let curSize = parseInt((window.__nnReaderDef && window.__nnReaderDef.size) || localStorage.getItem('__nn_rd_size') || '18', 10);
  if (!(curSize >= 14 && curSize <= 28)) curSize = 18;
  let curFont = (window.__nnReaderDef && window.__nnReaderDef.font) || localStorage.getItem('__nn_rd_font') || 'sans';

  const style = document.createElement('style');
  const wrap = document.createElement('div');
  wrap.className = 'nn-wrap';

  function applyVars() {
    const t = themes[curTheme];
    const fam = curFont === 'serif' ? 'Georgia, "Times New Roman", serif'
              : curFont === 'mono'  ? '"Cascadia Mono", Consolas, monospace'
              : 'system-ui, -apple-system, "Segoe UI", sans-serif';
    style.textContent = `
      :host { all: initial; }
      .nn-wrap { position:fixed; inset:0; overflow-y:auto; background:${t.bg}; color:${t.fg}; font-family:${fam}; font-size:${curSize}px; line-height:1.78; -webkit-font-smoothing:antialiased; }
      .nn-wrap::-webkit-scrollbar { width:7px; }
      .nn-wrap::-webkit-scrollbar-track { background:${t.bar}; border-left:1px solid ${t.border}; }
      .nn-wrap::-webkit-scrollbar-thumb { background:${t.acc}; opacity:.6; }
      .nn-wrap::-webkit-scrollbar-thumb:hover { background:${t.acc2}; }
      .nn-bar { position:sticky; top:0; z-index:10; display:flex; align-items:center; justify-content:space-between; gap:10px; padding:10px 20px; background:${t.bar}; border-bottom:1px solid ${t.border}; font:12px "Cascadia Mono", Consolas, monospace; }
      .nn-brand { color:${t.acc}; font-weight:bold; letter-spacing:1.2px; }
      .nn-ctrls { display:flex; align-items:center; gap:6px; flex-wrap:wrap; }
      .nn-btn { background:transparent; color:${t.fg}; border:1px solid ${t.border}; padding:4px 9px; cursor:pointer; font:inherit; font-size:11px; border-radius:3px; }
      .nn-btn:hover { border-color:${t.acc}; color:${t.acc}; }
      .nn-btn.on { background:${t.acc}; color:${t.bg}; border-color:${t.acc}; font-weight:bold; }
      .nn-btn.exit { border-color:${t.acc2}; color:${t.acc2}; margin-left:6px; }
      .nn-btn.exit:hover { background:${t.acc2}; color:${t.bg}; }
      .nn-art { max-width:740px; margin:36px auto 80px; padding:0 24px; }
      .nn-meta { font:12px "Cascadia Mono", Consolas, monospace; color:${t.muted}; margin-bottom:10px; letter-spacing:.5px; }
      .nn-title { font-size:1.95em; line-height:1.25; margin:0 0 18px; color:${t.fg}; font-weight:700; }
      .nn-sep { height:2px; background:linear-gradient(90deg, ${t.acc2}, ${t.acc}, transparent); margin:0 0 28px; opacity:.7; }
      .nn-body h1,.nn-body h2,.nn-body h3,.nn-body h4 { color:${t.acc}; line-height:1.35; margin:1.5em 0 .55em; }
      .nn-body p { margin:0 0 1.15em; }
      .nn-body a { color:${t.acc}; text-decoration:underline; text-underline-offset:3px; }
      .nn-body blockquote { margin:1.3em 0; padding:10px 18px; border-left:3px solid ${t.acc2}; background:${t.code}; color:${t.fg}; }
      .nn-body pre, .nn-body code { font-family:"Cascadia Mono", Consolas, monospace; background:${t.code}; border-radius:4px; }
      .nn-body pre { padding:14px 16px; overflow-x:auto; font-size:.86em; line-height:1.5; border:1px solid ${t.border}; }
      .nn-body code { padding:2px 5px; font-size:.88em; }
      .nn-body pre code { padding:0; background:none; }
      .nn-body img, .nn-body figure { max-width:100%; height:auto; display:block; margin:1.4em auto; border-radius:4px; }
      .nn-body ul, .nn-body ol { padding-left:1.5em; margin:0 0 1.15em; }
      .nn-body li { margin-bottom:.4em; }
      .nn-body table { width:100%; border-collapse:collapse; margin:1.3em 0; font-size:.9em; }
      .nn-body th, .nn-body td { border:1px solid ${t.border}; padding:7px 10px; text-align:left; }
    `;
  }

  const bar = document.createElement('div');
  bar.className = 'nn-bar';
  const brand = document.createElement('span');
  brand.className = 'nn-brand';
  brand.textContent = 'NEONNET // READER';
  const ctrls = document.createElement('div');
  ctrls.className = 'nn-ctrls';

  function mkBtn(txt, fn) {
    const b = document.createElement('button');
    b.className = 'nn-btn';
    b.textContent = txt;
    b.onclick = fn;
    return b;
  }

  const themeBtns = {};
  ['neon', 'dark', 'sepia', 'light'].forEach(k => {
    const b = mkBtn(k.toUpperCase(), () => {
      curTheme = k; localStorage.setItem('__nn_rd_theme', k);
      Object.entries(themeBtns).forEach(([tk, tb]) => tb.classList.toggle('on', tk === curTheme));
      applyVars();
    });
    if (k === curTheme) b.classList.add('on');
    themeBtns[k] = b;
    ctrls.appendChild(b);
  });

  const fontBtn = mkBtn(curFont.toUpperCase(), () => {
    const order = ['sans', 'serif', 'mono'];
    curFont = order[(order.indexOf(curFont) + 1) % order.length];
    localStorage.setItem('__nn_rd_font', curFont);
    fontBtn.textContent = curFont.toUpperCase();
    applyVars();
  });
  ctrls.append(
    mkBtn('A-', () => { curSize = Math.max(14, curSize - 2); localStorage.setItem('__nn_rd_size', curSize); applyVars(); }),
    mkBtn('A+', () => { curSize = Math.min(28, curSize + 2); localStorage.setItem('__nn_rd_size', curSize); applyVars(); }),
    fontBtn
  );

  function closeReader() {
    host.remove();
    console.log('__nn_reader_closed__');   // NeonNet clears the tab's reader flag (Client::OnConsoleMessage)
    if (document.documentElement.dataset.nnOv !== undefined) {
      document.documentElement.style.overflow = document.documentElement.dataset.nnOv;
      delete document.documentElement.dataset.nnOv;
    }
    if (window.__nnReaderEsc) {
      window.removeEventListener('keydown', window.__nnReaderEsc, true);
      delete window.__nnReaderEsc;
    }
  }
  const exitBtn = mkBtn('EXIT (ESC)', closeReader);
  exitBtn.classList.add('exit');
  ctrls.appendChild(exitBtn);
  bar.append(brand, ctrls);

  const art = document.createElement('article');
  art.className = 'nn-art';
  const meta = document.createElement('div');
  meta.className = 'nn-meta';
  meta.textContent = [location.hostname.replace(/^www\./, ''), author, mins + ' MIN READ'].filter(Boolean).join('  ·  ');
  const h1El = document.createElement('h1');
  h1El.className = 'nn-title';
  h1El.textContent = title;
  const sep = document.createElement('div');
  sep.className = 'nn-sep';
  const body = document.createElement('div');
  body.className = 'nn-body';
  body.appendChild(clone);
  art.append(meta, h1El, sep, body);

  applyVars();
  wrap.append(bar, art);
  shadow.append(style, wrap);
  document.documentElement.appendChild(host);

  window.__nnReaderEsc = e => { if (e.key === 'Escape') { e.preventDefault(); e.stopPropagation(); closeReader(); } };
  window.addEventListener('keydown', window.__nnReaderEsc, true);
})();
