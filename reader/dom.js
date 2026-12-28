// dom.js — small helpers for every part of the page: elements, the browser's
// storage, requests to the server, short messages and menus.
import { esc } from './text.js';

export const $ = (s, r = document) => r.querySelector(s);
export const $$ = (s, r = document) => [...r.querySelectorAll(s)];
export const make = (tag, cls = '', html = '') => {
  const e = document.createElement(tag);
  e.className = cls;
  e.innerHTML = html;
  return e;
};
export const button = (label, cls, act) => {
  const b = make('button', cls);
  b.type = 'button';
  b.textContent = label;
  b.onclick = act;
  return b;
};
// what this browser remembers. It may be full or forbidden: then nothing is
export const store = {
  get(k) {
    try {
      return localStorage.getItem(k);
    } catch {
      return null;
    }
  },
  set(k, v) {
    try {
      v ? localStorage.setItem(k, v) : localStorage.removeItem(k);
    } catch {}
  },
};
async function ask(u, options) {
  const r = await fetch(u, options),
    j = await r.json();
  if (!r.ok) throw new Error(j.error);
  return j;
}
export const get = u => ask(u);
export const post = (u, d) =>
  ask(u, {
    method: 'POST',
    headers: { 'Content-Type': 'application/json' },
    body: JSON.stringify(d),
  });
export const copy = t =>
  navigator.clipboard.writeText(t).then(
    () => toast('Copied.'),
    () => toast('The browser did not allow copying.'),
  );

export function toast(text, act, name = 'Open') {
  const t = make('div', 'toast', `<span>${esc(text)}</span>`),
    box = $('#toasts');
  let timer;
  const go = () => (timer = setTimeout(() => t.remove(), 8000));
  if (act)
    t.append(
      button(name, '', () => {
        t.remove();
        act();
      }),
    );
  const x = button('×', 'x', () => t.remove());
  x.setAttribute('aria-label', 'Dismiss');
  t.append(x);
  t.onmouseenter = () => clearTimeout(timer);
  t.onmouseleave = go;
  go();
  box.append(t);
  while (box.children.length > 3) box.firstChild.remove();
}

// A list to choose from, under a button or at a point. items is a list of
// [text, about, act], or with find a function that makes one from what is typed
export function menu(by, items, find) {
  $('.menu')?.remove();
  const m = make('div', 'menu'),
    list = make('div', 'items'),
    inp = make('input', 'field');
  const out = e => m.contains(e.target) || off(),
    off = () => {
      m.remove();
      removeEventListener('pointerdown', out, true);
      removeEventListener('blur', off);
    };
  const draw = async () => {
    const q = inp.value.trim().toLowerCase(),
      some = find ? await items(q) : items;
    if (q !== inp.value.trim().toLowerCase()) return;
    list.replaceChildren(
      ...some.map(([text, about, act]) => {
        const b = button(text, '', () => {
          off();
          act();
        });
        if (about) b.append(make('small', '', esc(about)));
        return b;
      }),
    );
    if (!some.length) list.append(make('p', 'dim', 'Nothing has that name.'));
    where();
  };
  const where = () => {
    const r = by.at
      ? { left: by.at[0], bottom: by.at[1], top: by.at[1] }
      : by.getBoundingClientRect();
    m.style.left =
      Math.max(8, Math.min(r.left, innerWidth - m.offsetWidth - 8)) + 'px';
    m.style.top =
      Math.max(8, Math.min(r.bottom + 3, innerHeight - m.offsetHeight - 8)) +
      'px';
  };
  if (find) {
    inp.placeholder = find;
    inp.setAttribute('aria-label', find);
    inp.oninput = draw;
    m.append(inp);
  }
  m.append(list);
  document.body.append(m);
  m.onkeydown = e => {
    const all = $$('button', list),
      i = all.indexOf(document.activeElement);
    if (e.key === 'Escape') {
      off();
      by.focus?.();
    } else if (e.key === 'ArrowDown' || e.key === 'ArrowUp') {
      e.preventDefault();
      const n = i + (e.key === 'ArrowDown' ? 1 : -1);
      (n < 0 ? (find ? inp : all.at(-1)) : all[n % all.length])?.focus();
    } else if (e.key === 'Enter' && e.target === inp) all[0]?.click();
  };
  addEventListener('pointerdown', out, true);
  addEventListener('blur', off);
  draw().then(() => (find ? inp : $('button', list))?.focus());
}
