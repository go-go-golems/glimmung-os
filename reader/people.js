// people.js — the people who are reading: my name and colour, where the others are,
// and their pointers and selections in the text.
//
// A place is a line of the file and a number of characters after its beginning. The
// windows have different widths, so a place in pixels would mean nothing.
import { $, $$, button, make, post, toast } from './dom.js';
import { esc, srcURL, tag } from './text.js';

// app.js puts these in: refresh(), open(url), views(), the view in use(), viewOf(e)
export const app = {};
export let me = null; // {id, name, colour}, or null without a cookie

const circle = p =>
  tag(
    'button.face.person-' + p.colour,
    { type: 'button', 'data-id': p.id },
    esc([...(p.name || '?')][0].toUpperCase()),
  );

let others = []; // [{id, name, colour, window, path, at, point, from, to}]
const called = p => p.name || 'Guest';
export function drawPeople(state) {
  if (state) me = state.me;
  const box = $('#people'),
    now = JSON.stringify([me, others.map(p => [p.id, p.name, p.colour, p.path])]);
  if (box.dataset.was === now) return;
  box.dataset.was = now;
  // somebody can have several windows: one circle, for one that shows a file
  const each = new Map();
  for (const p of others) if (!each.get(p.id)?.path) each.set(p.id, p);
  box.innerHTML =
    [...each.values()].map(circle).join('') + (me ? circle(me) : '');
  [...each.values()].forEach((p, i) => {
    const b = box.children[i],
      where = p.path ? 'is reading ' + p.path.split('/').pop() : 'is here';
    b.title = `${called(p)} ${where}`;
    b.setAttribute('aria-label', b.title);
    b.onclick = () => {
      const o = others.find(o => o.id === p.id && o.window === p.window);
      if (o?.path)
        app.open(srcURL(o.path, (o.from || o.point)?.[0] || 0, 0, o.at));
    };
  });
  if (!me) return;
  const b = box.lastElementChild;
  b.classList.add('me');
  b.title = me.name ? `You are ${me.name}` : 'Say who you are';
  b.onclick = () => nameMenu(b);
}

// a small window under my circle: name and colour
function nameMenu(by) {
  $('.menu')?.remove();
  const m = make(
      'form',
      'menu who',
      tag('input.field', {
        'aria-label': 'Your name',
        placeholder: 'Your name',
        maxlength: 40,
        value: me.name,
      }) +
        tag(
          'div.colours',
          { role: 'group', 'aria-label': 'Your colour' },
          [0, 1, 2, 3, 4, 5, 6, 7].map(c =>
            tag('button.face.person-' + c, {
              type: 'button',
              'data-c': c,
              'aria-label': 'Colour ' + (c + 1),
              'aria-pressed': String(c === me.colour),
            }),
          ),
        ) +
        tag('p.dim', {}, 'Others see it at your comments.'),
    ),
    field = $('input', m),
    off = () => {
      m.remove();
      removeEventListener('pointerdown', out, true);
    },
    out = e => m.contains(e.target) || off();
  let colour = me.colour;
  $('.colours', m).onclick = e => {
    if (!e.target.dataset.c) return;
    colour = +e.target.dataset.c;
    for (const b of $('.colours', m).children)
      b.setAttribute('aria-pressed', b === e.target);
  };
  m.append(button('Save', 'btn primary', () => m.requestSubmit()));
  // with braces: a handler that gives back false forbids the key
  m.onkeydown = e => {
    if (e.key === 'Escape') off();
  };
  m.onsubmit = async e => {
    e.preventDefault();
    try {
      await post('/api/me', { name: field.value, colour });
      off();
      app.refresh();
    } catch (x) {
      toast(x.message);
    }
  };
  document.body.append(m);
  const r = by.getBoundingClientRect();
  m.style.top = r.bottom + 5 + 'px';
  m.style.left = Math.max(8, r.right - m.offsetWidth) + 'px';
  addEventListener('pointerdown', out, true);
  field.focus();
}

// ---- places in a text
const SKIP = '.add, .fold, svg, .thread';
const texts = e => {
  const w = document.createTreeWalker(e, NodeFilter.SHOW_TEXT, n =>
      n.parentElement.closest(SKIP)
        ? NodeFilter.FILTER_REJECT
        : NodeFilter.FILTER_ACCEPT,
    ),
    out = [];
  while (w.nextNode()) out.push(w.currentNode);
  return out;
};
// the paragraph of a document or the line of a file that a node is in
const partOf = n => {
  const e = n?.nodeType === 3 ? n.parentElement : n;
  return e?.closest?.('.blk[data-a], .ln[data-n]');
};
const lineOf = e => +(e.dataset.a || e.dataset.n);
const words = e => $('.tx', e) || e;
function spot(node, offset) {
  const e = partOf(node);
  if (!e) return null;
  let n = 0;
  const at = document.createRange();
  at.setStart(node, offset);
  for (const t of texts(words(e))) {
    if (t === node) return [lineOf(e), n + offset];
    if (at.comparePoint(t, 0) >= 0) break; // it stands behind the place
    n += t.length;
  }
  return [lineOf(e), n];
}
// the same way back: [text node, offset], or the element if it has no text
function find(v, [line, n]) {
  const e =
    $(`.ln[data-n="${line}"]`, v.el) || $(`.blk[data-a="${line}"]`, v.el);
  if (!e) return null;
  const all = texts(words(e));
  for (const t of all) {
    if (n <= t.length) return [t, n];
    n -= t.length;
  }
  return all.length ? [all.at(-1), all.at(-1).length] : [e, 0];
}

// ---- what I tell the others
const mine = [...crypto.getRandomValues(new Uint8Array(4))]
  .map(x => x.toString(16).padStart(2, '0'))
  .join('');
let point = null, // [view, line, characters]
  told = '',
  last = 0,
  timer = 0,
  busy = false;
function place() {
  const s = getSelection(),
    v = (point && point[0].el.isConnected && point[0]) || app.used();
  if (!v?.path) return {};
  const out = { path: v.path, at: v.at || '' };
  if (point?.[0] === v) out.point = point.slice(1);
  if (s.rangeCount && !s.isCollapsed) {
    const r = s.getRangeAt(0);
    if (app.viewOf(r.startContainer.parentElement) === v) {
      out.from = spot(r.startContainer, r.startOffset);
      out.to = spot(r.endContainer, r.endOffset);
    }
  }
  return out;
}
async function tell() {
  timer = 0;
  if (!me || document.hidden) return;
  if (busy) return soon(); // the last place counts, so it is sent afterwards
  const d = { window: mine, ...place() },
    now = JSON.stringify(d);
  if (now === told && Date.now() - last < 5000) return;
  told = now;
  last = Date.now();
  busy = true;
  try {
    await post('/api/here', d);
  } catch {
    told = ''; // once more with the next movement
  }
  busy = false;
}
const soon = () => (timer ||= setTimeout(tell, 80));
function pointed(e) {
  const v = e.target.closest && app.viewOf(e.target);
  if (!v?.path) return;
  const c = document.caretPositionFromPoint?.(e.clientX, e.clientY),
    r = !c && document.caretRangeFromPoint?.(e.clientX, e.clientY),
    s = c
      ? spot(c.offsetNode, c.offset)
      : r && spot(r.startContainer, r.startOffset);
  if (!s) return;
  point = [v, ...s];
  soon();
}
addEventListener('pointermove', pointed, { passive: true });
addEventListener('pointerdown', pointed, { passive: true });
document.addEventListener('selectionchange', soon);
setInterval(tell, 1000); // another document, and a sign of life
const leave = () => {
  told = '';
  navigator.sendBeacon(
    '/api/here',
    new Blob([JSON.stringify({ window: mine, gone: true })], {
      type: 'application/json',
    }),
  );
};
addEventListener('pagehide', leave);
document.addEventListener('visibilitychange', () =>
  document.hidden ? leave() : tell(),
);

// ---- what I see of them
const flags = new Map(); // window -> its flag
export function showPeople(list) {
  others = list;
  drawPeople();
  paint();
}
function paint() {
  const ranges = Array.from({ length: 8 }, () => []),
    left = new Set(flags.keys());
  for (const p of others)
    for (const v of app.views()) {
      if (!v.sc || v.path !== p.path || (v.at || '') !== p.at) continue;
      if (p.from && p.to) {
        const a = find(v, p.from),
          b = find(v, p.to);
        if (a && b) {
          const r = document.createRange();
          r.setStart(...a);
          r.setEnd(...b);
          ranges[p.colour].push(r);
        }
      }
      if (p.point && flag(v, p)) left.delete(v.key + p.window);
    }
  for (const k of left) {
    flags.get(k).remove();
    flags.delete(k);
  }
  if (globalThis.CSS?.highlights)
    ranges.forEach((rs, c) =>
      rs.length
        ? CSS.highlights.set('person-' + c, new Highlight(...rs))
        : CSS.highlights.delete('person-' + c),
    );
}
// Put the flag of a person to their place in a view. False: it is not visible
function flag(v, p) {
  const at = find(v, p.point);
  if (!at) return false;
  // the character behind the place, or the edge of the one before it: a range
  // without a character has no size in some browsers
  const r = document.createRange(),
    [n, i] = at,
    text = n.nodeType === 3 && n.length > 0;
  r.setStart(n, text && i === n.length ? i - 1 : i);
  if (text) r.setEnd(n, Math.min(i + 1, n.length));
  let b = [...r.getClientRects()].at(0) || r.getBoundingClientRect();
  if (text && i === n.length) b = new DOMRect(b.right, b.top, 0, b.height);
  if (!b.height) b = (at[0].parentElement || at[0]).getBoundingClientRect();
  if (!b.height) return false; // folded, or for the other processor
  const key = v.key + p.window,
    box = v.sc.getBoundingClientRect();
  let f = flags.get(key);
  if (!f) flags.set(key, (f = make('div', '', '<span></span>')));
  if (f.parentElement !== v.sc) v.sc.append(f);
  const to = `translate(${Math.round(b.left - box.left + v.sc.scrollLeft)}px, ${Math.round(b.top - box.top + v.sc.scrollTop)}px)`,
    spot = p.point.join();
  f.className = 'flag person-' + p.colour + (f.classList.contains('still') ? ' still' : '');
  f.firstChild.textContent = called(p);
  f.style.transform = to;
  f.style.height = Math.min(b.height, 30) + 'px';
  if (f.dataset.spot !== spot) {
    f.dataset.spot = spot;
    f.classList.remove('still');
    clearTimeout(f.timer);
    f.timer = setTimeout(() => f.classList.add('still'), 5000);
  }
  return true;
}
// the text may move below them: a comment, a folded part, another width
setInterval(() => others.length && paint(), 500);
