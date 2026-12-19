// Shared language handling for the Web Flasher (index.html) and the ATS-Mini simulator.
export const LANGS = ['pl', 'en', 'zh'];
export const HTML_LANG = { pl: 'pl', en: 'en', zh: 'zh-CN' };
export const DATE_LOCALE = { pl: 'pl-PL', en: 'en-GB', zh: 'zh-CN' };
const STORAGE_KEY = 'eczas_lang';
/** ats_lang_t of the ATS-Mini V4 LCD (firmware LANG PL|EN|ZH, simulator sim.lang). */
export const LCD_LANG = { pl: 0, en: 1, zh: 2 };

/** 'pl' | 'en' | 'zh' for a language tag / token (pl-PL, EN, zh-CN, zh_TW, cn, 中文), otherwise null. */
export function normalizeLang(value) {
  const v = String(value ?? '').trim().toLowerCase();
  if (!v) return null;
  if (v === 'cn' || v === '中文' || /^zh(?:[-_].*)?$/.test(v)) return 'zh';
  if (/^pl(?:[-_].*)?$/.test(v)) return 'pl';
  if (/^en(?:[-_].*)?$/.test(v)) return 'en';
  return null;
}

/** Language from the ?lang=pl|en|zh URL parameter (README / index.html → simulator.html links), or null. */
export function langFromUrl(search = globalThis.location ? globalThis.location.search : '') {
  try {
    return normalizeLang(new URLSearchParams(search || '').get('lang'));
  } catch {
    return null;
  }
}

/** Initial page language: ?lang= first, then the stored choice, then the browser language. */
export function resolveInitialLang(
  search = globalThis.location ? globalThis.location.search : '',
  storage = globalThis.localStorage,
  nav = globalThis.navigator,
) {
  return langFromUrl(search) || detectLang(storage, nav);
}

/** Same-site link (./index.html, ./simulator.html#x, ...) with ?lang=<lang> set (other params and #hash kept). */
export function withLangParam(href, lang) {
  const str = String(href ?? '');
  const hashAt = str.indexOf('#');
  const hash = hashAt >= 0 ? str.slice(hashAt) : '';
  const noHash = hashAt >= 0 ? str.slice(0, hashAt) : str;
  const qAt = noHash.indexOf('?');
  const base = qAt >= 0 ? noHash.slice(0, qAt) : noHash;
  const params = new URLSearchParams(qAt >= 0 ? noHash.slice(qAt + 1) : '');
  params.set('lang', lang);
  return `${base}?${params.toString()}${hash}`;
}

/** Points every link to index.html / simulator.html at the given language (?lang=...). */
export function updateLangLinks(root, lang) {
  if (!root || !LANGS.includes(lang)) return;
  root.querySelectorAll('a[href^="./index.html"], a[href^="./simulator.html"]').forEach((a) => {
    a.setAttribute('href', withLangParam(a.getAttribute('href'), lang));
  });
}

/** Keeps ?lang= of the address bar in sync with the chosen language (no reload, no history entry). */
export function syncUrlLang(lang, loc = globalThis.location, hist = globalThis.history) {
  if (!loc || !hist || typeof hist.replaceState !== 'function' || !LANGS.includes(lang)) return;
  try {
    const url = new URL(loc.href);
    if (url.searchParams.get('lang') === lang) return;
    url.searchParams.set('lang', lang);
    hist.replaceState(hist.state, '', url.toString());
  } catch {
    // file:// in some browsers / sandboxed iframes
  }
}

/** Stored choice first; otherwise the browser language: zh* → zh, pl* → pl, anything else → en. */
export function detectLang(storage = globalThis.localStorage, nav = globalThis.navigator) {
  let saved = null;
  try {
    saved = storage ? storage.getItem(STORAGE_KEY) : null;
  } catch {
    // Private mode without localStorage
  }
  if (LANGS.includes(saved)) return saved;
  const prefs = nav ? [...(nav.languages || []), nav.language].filter(Boolean) : [];
  const first = String(prefs[0] || '').toLowerCase();
  if (first.startsWith('zh')) return 'zh';
  if (first.startsWith('pl')) return 'pl';
  return 'en';
}

export function saveLang(lang, storage = globalThis.localStorage) {
  try {
    storage.setItem(STORAGE_KEY, lang);
  } catch {
    // Private mode without localStorage
  }
}

/** Page start: resolves the language, remembers an explicit ?lang= choice and tags the index ↔ simulator links. */
export function initPageLang(doc = globalThis.document) {
  const lang = resolveInitialLang();
  if (langFromUrl()) saveLang(lang);
  updateLangLinks(doc, lang);
  return lang;
}

/** Highlights the active [data-lang] button and calls onChange(lang) when another one is clicked
 *  (the choice is saved in localStorage, mirrored in ?lang= and in the index ↔ simulator links). */
export function bindLangSwitch(root, getLang, onChange) {
  if (!root) return () => {};
  const buttons = [...root.querySelectorAll('[data-lang]')];
  const sync = () => {
    const cur = getLang();
    buttons.forEach((b) => {
      const on = b.dataset.lang === cur;
      b.classList.toggle('active', on);
      b.setAttribute('aria-pressed', on ? 'true' : 'false');
    });
  };
  buttons.forEach((b) => b.addEventListener('click', () => {
    const lang = b.dataset.lang;
    if (!LANGS.includes(lang) || lang === getLang()) return;
    saveLang(lang);
    onChange(lang);
    syncUrlLang(lang);
    updateLangLinks(root.ownerDocument, lang);
    sync();
  }));
  sync();
  return sync;
}
