// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// How a download is described: the downloads page and the toolbar's downloads popover both build
// their rows from this. A page that has <!--nn:download--> in its head gets this script there
// (InsertDownloadScript() in main.cpp). It reads no page and writes none: it turns one item of
// /api/downloads into words and into the buttons its row offers, and the page draws them.

const NNDownload = (() => {
  // The state of an item, as /api/downloads sends it.
  const ST = {ACTIVE: 0, DONE: 1, CANCELED: 2, FAILED: 3};

  // The words of a row in Indonesian; the English is the key. The toolbar has no dictionary of its
  // own, so these live here for both surfaces.
  const ID = {
    'DOWNLOADING': 'MENGUNDUH',
    'DONE': 'SELESAI',
    'FILE MISSING': 'BERKAS HILANG',
    'moved or deleted': 'dipindah atau dihapus',
    'CANCELED': 'DIBATALKAN',
    'INTERRUPTED': 'TERPUTUS',
    '{0} received': '{0} diterima',
    'CANCEL': 'BATAL',
    'OPEN': 'BUKA',
    'FOLDER': 'FOLDER',
    'RETRY': 'ULANGI',
    'TURBO {0}x': 'TURBO {0}x',
    'Remove from the list (the file is kept)': 'Hapus dari daftar (berkasnya tetap ada)'
  };
  const word = (english, ...values) => {
    const text = window.__nnLang === 'id' && english in ID ? ID[english] : english;
    return text.replace(/\{(\d)\}/g, (mark, i) => i < values.length ? values[i] : mark);
  };

  // 1536 -> "1.5 KB" (or "1,5 KB" in Indonesian). Bytes and anything of 100 or more have no decimal.
  function size(n){
    if(!(n > 0)) return '0 B';
    const u = ['B', 'KB', 'MB', 'GB', 'TB']; let i = 0;
    while(n >= 1024 && i < u.length - 1){ n /= 1024; i++; }
    const num = String(n >= 100 || i === 0 ? Math.round(n) : n.toFixed(1));
    return num.replace('.', window.__nnLang === 'id' ? ',' : '.') + ' ' + u[i];
  }

  // What a row says about its item: cls is 'run', 'ok' or 'bad' (for the colour), label the bold
  // word, extra the detail after it ('' when there is none) and pct how far a running download is
  // (0 to 100, 0 while the size is not known).
  function status(it){
    if(it.state === ST.ACTIVE){
      const known = it.total > 0;
      const pct = known ? Math.min(100, Math.floor(it.received * 100 / it.total)) : 0;
      const label = it.connections > 1 ? word('TURBO {0}x', it.connections) : word('DOWNLOADING');
      const extra = size(it.received) + (known ? ' / ' + size(it.total) + ' (' + pct + '%)' : '') +
        (it.speed > 0 ? ' - ' + size(it.speed) + '/s' : '');
      return {cls: 'run', label, extra, pct};
    }
    if(it.state === ST.DONE){
      return it.exists
        ? {cls: 'ok', label: word('DONE'), extra: size(it.total || it.received), pct: 0}
        : {cls: 'bad', label: word('FILE MISSING'), extra: word('moved or deleted'), pct: 0};
    }
    if(it.state === ST.CANCELED) return {cls: 'bad', label: word('CANCELED'), extra: '', pct: 0};
    return {cls: 'bad', label: word('INTERRUPTED'), extra: it.received > 0 ? word('{0} received', size(it.received)) : '', pct: 0};
  }

  // The buttons a row offers, in order. `kind` is also the name of the call to /api/downloads/<kind>
  // except 'folder', which is 'show'. `text` is the button's words and `title` its tooltip (or '').
  function actions(it){
    const out = [];
    const add = (kind, text, title) => out.push({kind, text, title: title || ''});
    if(it.state === ST.ACTIVE) add('cancel', word('CANCEL'));
    if(it.openable) add('open', word('OPEN'));
    if(it.exists) add('folder', word('FOLDER'));
    if(it.state === ST.CANCELED || it.state === ST.FAILED) add('retry', word('RETRY'));
    if(it.state !== ST.ACTIVE) add('remove', '✕', word('Remove from the list (the file is kept)'));
    return out;
  }

  // The call to /api/downloads/ that does `kind` for the item with this id.
  const call = (kind, id) =>
    fetch('/api/downloads/' + (kind === 'folder' ? 'show' : kind) + '?id=' + id, {cache: 'no-store'}).catch(() => {});

  return {ST, size, status, actions, call};
})();
