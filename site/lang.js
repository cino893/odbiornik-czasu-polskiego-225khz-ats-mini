// Shared language handling for the Web Flasher (index.html) and the ATS-Mini simulator.
export const LANGS = ['pl', 'en', 'zh'];
export const HTML_LANG = { pl: 'pl', en: 'en', zh: 'zh-CN' };
export const DATE_LOCALE = { pl: 'pl-PL', en: 'en-GB', zh: 'zh-CN' };
const STORAGE_KEY = 'eczas_lang';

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

/** Highlights the active [data-lang] button and calls onChange(lang) when another one is clicked. */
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
    sync();
  }));
  sync();
  return sync;
}
