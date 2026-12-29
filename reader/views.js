// views.js — a file and a document in a tile: their lines and paragraphs, how
// to comment on them, and the menu of the right mouse button.
import { $, $$, button, copy, make, menu, post, store } from './dom.js';
import { docSideHTML, fileSideHTML, labEndHTML } from './pages.js';
import {
  OLD,
  blockHTML,
  blocks,
  esc,
  frontLines,
  highlight,
  langOf,
  rawURL,
  slug,
  srcURL,
  tag,
} from './text.js';
import { bookmark, composer, fresh, threadEl, under } from './threads.js';

// app.js puts these in: open(url), viewOf(element), state()
export const app = {};
const cut = (s, n = 32) =>
  s.length > n ? s.slice(0, n).trim() + '…' : s.replace(/\s+/g, ' ');

// ---- moving in a view
export function scrollTo(v, e, room = 30) {
  // it may be in a part that is folded
  for (let c = e; (c = c?.parentElement.closest('details.callout')); )
    c.open = true;
  v.unfold?.(e);
  if (e)
    v.sc.scrollTop +=
      e.getBoundingClientRect().top - v.sc.getBoundingClientRect().top - room;
}
const flash = e => {
  e.classList.remove('flash');
  void e.offsetWidth;
  e.classList.add('flash');
};
// go to what an address names: #L12, #L12-14, #t-<thread>, #a-heading
export function arrive(v) {
  const g = decodeURIComponent(v.goal);
  v.goal = '';
  const t = /^#t-(\w+)$/.exec(g),
    l = /^#L(\d+)(?:-(\d+))?$/.exec(g);
  if (t) {
    const e = $(`.thread[data-id="${t[1]}"]`, v.el);
    if (!e) return;
    e.open = true;
    scrollTo(v, e, 70);
    flash(e);
  } else if (l && v.kind === 'file') {
    const a = +l[1],
      b = Math.min(+(l[2] || a), a + 400);
    // a few lines above it as well: the comment that explains it is there
    scrollTo(v, line(v, a), 110);
    for (let i = a; i <= b; i++) if (line(v, i)) flash(line(v, i));
  } else {
    const e = l
      ? $$('.blk', v.el).findLast(e => +e.dataset.a <= +l[1])
      : $$('.blk[data-slug]', v.el).find(e => '#' + e.dataset.slug === g);
    if (!e) return;
    scrollTo(v, e, 16);
    flash(e);
  }
}
const heading = (path, folder, name) =>
  tag(
    'h1',
    { title: path },
    tag('small', {}, esc(folder)),
    tag('span', {}, esc(name)),
  ) + tag('span.sp');
// what is above the text in a tile, and what scrolls
export function frame(v, bare) {
  const head = make('div', 'head'),
    body = make('div', 'vbody'),
    sc = make('div', 'vscroll');
  sc.tabIndex = -1;
  body.append(sc);
  v.el.replaceChildren(...(bare ? [] : [head]), body);
  v.sc = sc;
  return { head, body, sc };
}
const toggle = (head, text, on, set) => {
  const b = button(text, 'btn tog', () => {
    on = !on;
    b.setAttribute('aria-pressed', on);
    set(on);
  });
  b.setAttribute('aria-pressed', on);
  head.append(b);
  return b;
};
// a list beside a text, shown where there is room; its button turns that round
function side(v, head, body, html, name) {
  if (!html) return;
  const e = make('aside', 'side', html);
  e.setAttribute('aria-label', name);
  body.append(e);
  const b = toggle(head, name, false, () => {
    const on = !e.offsetWidth;
    v.el.classList.toggle('side-on', on);
    v.el.classList.toggle('side-off', !on);
  });
  v.outline = () => b.setAttribute('aria-pressed', !!e.offsetWidth);
}

// ---- a file
const line = (v, n) => $(`.ln[data-n="${n}"]`, v.el);

export function drawFile(v, f) {
  v.F = f;
  v.wrap ??= store.get('nowrap') !== '1';
  v.showOld ??= store.get('removed') === '1';
  v.sel = null;
  v.outline = null;
  const name = f.path.split('/').pop(),
    ours = !f.path.startsWith(OLD),
    tags = app.state().tags,
    changed = f.hunks.length > 0,
    { head, body, sc } = frame(v);
  head.innerHTML = heading(f.path, f.path.slice(0, -name.length), name);
  if (ours && tags.length) {
    const s = make('select', 'btn');
    s.setAttribute('aria-label', 'Which version of the file');
    s.innerHTML =
      '<option value="">as it is now</option>' +
      tags
        .map(t => tag('option', { value: t }, `as of lab ${+t.slice(4)}`))
        .join('');
    s.value = f.at;
    s.classList.toggle('then', !!f.at);
    s.onchange = () => app.open(rawURL(f.path, 0, 0, s.value));
    head.append(s);
  }
  const top = make('div'),
    code = make('div');
  if (changed) {
    toggle(head, 'Removed', v.showOld, on => {
      v.showOld = on;
      store.set('removed', on ? '1' : '');
      lines();
    });
    head.append(button('Next change', 'btn', () => nextChange(v)));
  }
  toggle(head, 'Wrap', v.wrap, on => {
    v.wrap = on;
    store.set('nowrap', on ? '' : '1');
    code.classList.toggle('nowrap', !on);
  });
  if (f.path.endsWith('.md') && ours)
    head.append(button('Read', 'btn', () => app.open(srcURL(f.path))));
  side(v, head, body, fileSideHTML(f), 'Outline');
  sc.append(top, code);
  const meaning = Object.fromEntries(f.names?.map(n => [n.name, n]) || []),
    html = highlight(
      f.text,
      langOf(f.path, f.text),
      { path: f.path, at: f.at, meaning },
      f,
    );
  v.put = t => (t.at ? under(line(v, t.to), t) : top.append(threadEl(t)));

  function lines() {
    code.className = 'lines';
    code.classList.toggle('nowrap', !v.wrap);
    code.classList.toggle('showold', v.showOld);
    const say = 'Comment on line ',
      added = new Set(),
      gone = new Map();
    for (const h of f.hunks) {
      for (let i = h.at; i < h.at + h.n && i <= html.length; i++) added.add(i);
      if (h.old.length) gone.set(h.at, h.old);
    }
    const old = i =>
      ((v.showOld && gone.get(i)) || [])
        .map(s =>
          tag('div.ln.old', {}, tag('span.no'), tag('span.tx', {}, esc(s))),
        )
        .join('');
    code.innerHTML =
      html
        .map((h, i) => {
          const n = i + 1,
            cls =
              (added.has(n) ? '.new' : '') +
              (gone.has(n) && !v.showOld ? '.cut' : '');
          return (
            old(n) +
            tag(
              'div.ln' + cls,
              { 'data-n': n },
              tag('button.no', { tabindex: -1, 'aria-label': say + n }, n),
              tag('span.tx', {}, h),
            )
          );
        })
        .join('') + old(html.length + 1);
    f.threads.filter(t => t.at).forEach(v.put);
    bold(v);
    const d = JSON.parse(store.get('lines:' + f.path) || 'null');
    if (d && store.get('draft:line:' + f.path))
      askLines(v, ...whereNow(f, ...d), d[3], d[4]);
  }
  f.threads.filter(t => !t.at).forEach(v.put);
  lines();
}
// the numbers of lines with an open comment
export function bold(v) {
  $$('.ln.has', v.el).forEach(e => e.classList.remove('has'));
  for (const t of v.F.threads)
    if (t.at && !t.resolved)
      for (let i = t.at; i <= t.to; i++) line(v, i)?.classList.add('has');
}
// the lines a to b of an unsent comment, in a file that may have changed: the
// nearest place with the same text, or else the old numbers
function whereNow(f, a, b, was) {
  const all = f.text.split('\n'),
    q = was || [],
    hits = all
      .map((_, i) => i + 1)
      .filter(i => q.length && q.every((s, k) => all[i - 1 + k] === s))
      .sort((x, y) => Math.abs(x - a) - Math.abs(y - a));
  return hits.length ? [hits[0], hits[0] + q.length - 1] : [a, b];
}
function mark(v, a, b) {
  $$('.ln.sel', v.el).forEach(e => e.classList.remove('sel'));
  v.sel = a ? [Math.min(a, b), Math.max(a, b)] : null;
  if (v.sel)
    for (let i = v.sel[0]; i <= v.sel[1]; i++) line(v, i)?.classList.add('sel');
}
const linesOf = (f, a, b, sel) => ({
  path: f.path,
  at: f.at,
  line: a,
  end: b,
  quote: f.text.split('\n').slice(a - 1, b),
  sel,
});
function askLines(v, a, b, sel, note) {
  const f = v.F,
    all = f.text.split('\n'),
    s = fresh(sel);
  $('.lines .thread.fresh', v.el)?.remove();
  b = Math.min(b, all.length);
  a = Math.min(a, b);
  mark(v, a, b);
  line(v, b).after(s);
  const quote = all.slice(a - 1, b);
  store.set('lines:' + f.path, JSON.stringify([a, b, quote, sel, note]));
  return composer(
    s,
    'line:' + f.path,
    note
      ? 'Save note'
      : a === b
        ? 'Comment on line ' + a
        : `Comment on lines ${a} to ${b}`,
    (text, ask) =>
      post('/api/threads', {
        ...linesOf(f, a, b, sel),
        ...(note && { kind: 'note' }),
        text,
        ask,
      }),
    () => {
      s.remove();
      mark(v);
      store.set('lines:' + f.path, '');
    },
  );
}
function nextChange(v) {
  const y = v.sc.getBoundingClientRect().top + 40,
    last = v.F.text.split('\n').length,
    hs = v.F.hunks.map(h => line(v, Math.min(h.at, last))).filter(Boolean);
  scrollTo(v, hs.find(x => x.getBoundingClientRect().top > y + 4) || hs[0], 40);
}

// lines are picked by a press on their numbers, or a drag over them
let pick = null;
const NUMBER = '.ln[data-n] .no';
document.addEventListener('pointerdown', e => {
  const n = e.target.closest?.(NUMBER);
  if (!n || e.button) return;
  e.preventDefault();
  const v = app.viewOf(n),
    i = +n.parentNode.dataset.n;
  pick = { v, from: e.shiftKey && v.sel ? v.sel[0] : i };
  mark(v, pick.from, i);
});
document.addEventListener('pointermove', e => {
  if (!pick || !(e.buttons & 1)) return;
  const n = document
    .elementFromPoint(e.clientX, e.clientY)
    ?.closest('.ln[data-n]');
  if (n && pick.v.el.contains(n)) mark(pick.v, pick.from, +n.dataset.n);
});
document.addEventListener('pointerup', () => {
  const v = pick?.v;
  pick = null;
  if (v?.sel) askLines(v, ...v.sel).focus({ preventScroll: true });
});
document.addEventListener('pointercancel', () => (pick = null));

// ---- a document: a lab, a diary or any other Markdown file
export function drawDoc(v, f, labs) {
  v.F = f;
  v.outline = null;
  const { head, body, sc } = frame(v),
    name = f.path.split('/').pop(),
    ls = f.text.split('\n'),
    box = make('article', 'prose'),
    lab = 'files' in f,
    ctx = { path: f.path, at: f.tag, meaning: f.meaning, old: f.old },
    meta = Object.fromEntries(
      ls
        .slice(1, Math.max(1, frontLines(ls) - 1))
        .map(l => /^(\w+): *['"]?(.*?)['"]?$/.exec(l))
        .filter(m => m?.[2])
        .map(m => [m[1], m[2]]),
    );
  const folder = f.path
    .slice(0, -name.length)
    .replace(/^ttmp\/[\d/]+([^/]+?)--[^/]*/, '$1');
  head.innerHTML = heading(f.path, folder, name);
  head.append(button('Source', 'btn', () => app.open(rawURL(f.path))));
  if (meta.Ticket) {
    const url = '/ticket/' + encodeURIComponent(meta.Ticket),
      more = [meta.DocType, meta.LastUpdated?.slice(0, 10)].filter(Boolean);
    box.append(
      make(
        'p',
        'eyebrow',
        tag('a', { 'data-in': true, href: url }, esc(meta.Ticket)) +
          more.map(x => ' · ' + esc(x)).join(''),
      ),
    );
  }
  // a report says when it was written, about which state, and by whom
  if (meta.commit)
    box.append(
      make(
        'p',
        'eyebrow',
        [
          esc((meta.written || meta.created || '').slice(0, 16).replace('T', ', ')),
          tag(
            'a',
            { 'data-in': true, href: '/commit/' + encodeURIComponent(meta.commit) },
            'commit ' + esc(meta.commit),
          ),
          esc(meta.model || ''),
          meta.session &&
            tag(
              'span',
              { title: `Session ${meta.session} in ${meta.worktree}` },
              'session ' + esc(meta.session.slice(0, 8)),
            ),
        ]
          .filter(Boolean)
          .join(' · '),
      ),
    );
  sc.append(box);
  const all = paragraphs(v, box, f, ctx),
    heads = all.filter(b => /^h[23]$/.test(b.kind));
  if (heads.length > 2) side(v, head, body, docSideHTML(f, heads), 'Outline');
  if (lab) box.append(make('footer', 'end', labEndHTML(f, labs)));
}
// Text for one processor: one line at its side, and it can be folded. Which ones
// are, is remembered until the page is loaded again
const folded = new Set();
function callout(only, id) {
  const e = make('details', 'callout only-' + only);
  e.append(make('summary', '', only === 'arm' ? 'Arm' : only));
  e.open = !folded.has(id);
  e.ontoggle = () => folded[e.open ? 'delete' : 'add'](id);
  return e;
}
// A section can be folded, too: all up to the next heading of its level or a
// higher one. The comments on a heading stay with it. Gives back what opens
// the sections around an element
function sections(box, path) {
  const id = d => `${path}#${d.dataset.slug}`,
    over = new Map(), // the folded headings above an element
    draw = () => {
      let open = []; // the headings that we are under: [level, element]
      const walk = parent => {
        for (const e of parent.children) {
          if (!e.matches('.blk, .callout, .thread, .fresh')) continue;
          const level = +e.querySelector(':scope > :is(h2, h3, h4)')?.tagName[1];
          if (level) open = open.filter(o => o[0] < level);
          if (e.matches('.blk'))
            over.set(
              e,
              open.map(o => o[1]).filter(d => folded.has(id(d))),
            );
          const last = e.matches('.blk, .callout')
            ? e
            : e.previousElementSibling;
          e.classList.toggle(
            'away',
            e === last
              ? open.some(o => folded.has(id(o[1])))
              : last.classList.contains('away'),
          );
          if (level) {
            open.push([level, e]);
            $('.fold', e).setAttribute('aria-expanded', !folded.has(id(e)));
          }
          if (e.matches('.callout')) walk(e);
        }
      };
      walk(box);
    };
  for (const d of $$('.blk[data-slug]', box)) {
    const h = $(':scope > :is(h2, h3, h4)', d);
    if (!h) continue;
    const b = button('', 'fold', () => {});
    b.setAttribute('aria-label', 'Fold this section');
    h.append(b);
    h.onclick = e => {
      if (e.target.closest('a') || String(getSelection()).length) return;
      folded[folded.has(id(d)) ? 'delete' : 'add'](id(d));
      draw();
    };
  }
  draw();
  return {
    draw,
    unfold: e => {
      let d = e;
      while (d && !d.matches('.blk')) d = d.previousElementSibling;
      const some = over.get(d) || [];
      some.forEach(h => folded.delete(id(h)));
      if (some.length) draw();
    },
  };
}
// Each paragraph has a + for a comment. v.ask(first, last, sel) starts one on
// some paragraphs, or on words in them
function paragraphs(v, box, f, ctx) {
  let part = null, // the callout that we are in, and for whom it is
    whose = '';
  const key = 'doc:' + f.path,
    els = blocks(f.text).map(b => {
      if ((b.only || '') !== whose) {
        whose = b.only || '';
        part = whose && callout(whose, `${f.path}#${b.a}`);
        if (part) box.append(part);
      }
      const d = make('div', 'blk ' + b.kind, blockHTML(b, ctx)),
        add = button('+', 'add', () => v.ask(d, d).focus());
      add.setAttribute('aria-label', 'Comment on this paragraph');
      d.dataset.a = b.a;
      if (/^h\d$/.test(b.kind)) d.dataset.slug = slug(b.text);
      d.prepend(add);
      (part || box).append(d);
      return [b, d];
    }),
    of = d => els.find(e => e[1] === d)[0];
  const body = (first, last, sel) => {
    const { path, line, end, quote } = linesOf(f, of(first).a, of(last).b);
    return { path, line, end, quote, sel };
  };
  v.bookmark = (...where) => bookmark(body(...where));
  v.ask = (first, last, sel, note) => {
    const old = last.nextElementSibling,
      draft = `${key}:${of(last).a}`,
      s = fresh(sel);
    if (old?.matches('.fresh')) old.remove();
    last.after(s);
    store.set('on:' + draft, JSON.stringify([of(first).a, sel, note]));
    return composer(
      s,
      draft,
      note ? 'Save note' : 'Comment',
      (text, ask) =>
        post('/api/threads', {
          ...body(first, last, sel),
          ...(note && { kind: 'note' }),
          text,
          ask,
        }),
      () => {
        s.remove();
        store.set('on:' + draft, '');
      },
    );
  };
  const { draw, unfold } = sections(box, f.path);
  v.unfold = unfold;
  v.put = t => {
    under((els.findLast(([b]) => t.at && b.a <= t.to) || els.at(-1))[1], t);
    draw();
  };
  if (els.length) f.threads.forEach(v.put);
  for (const [b, d] of els)
    if (store.get(`draft:${key}:${b.a}`)) {
      const [a, sel, note] = JSON.parse(store.get(`on:${key}:${b.a}`) || '[]');
      v.ask(els.find(e => e[0].a === a)?.[1] || d, d, sel, note);
    }
  return els.map(e => e[0]);
}

// ---- the right button: comment on the selected words, or on the line or
// paragraph under the pointer. With Shift, the browser shows its own menu
function selected(root) {
  const s = getSelection();
  if (!s.rangeCount || s.isCollapsed) return null;
  const range = s.getRangeAt(0),
    text = String(s).trim();
  return text && root.contains(range.commonAncestorContainer)
    ? { range, text }
    : null;
}
// the first and last of some elements that a range has text of
function ends(els, range) {
  const some = els.filter(e => {
    if (!range.intersectsNode(e)) return false;
    const r = document.createRange();
    r.selectNodeContents(e);
    // only the edge of the next line, after a drag to a line's end?
    return (
      r.compareBoundaryPoints(Range.END_TO_START, range) < 0 &&
      r.compareBoundaryPoints(Range.START_TO_END, range) > 0
    );
  });
  return some.length ? [some[0], some.at(-1)] : null;
}
// the selected text of some lines, without their numbers
const codeText = (txs, range) =>
  txs
    .map(t => {
      const r = range.cloneRange();
      if (!t.contains(range.startContainer)) r.setStart(t, 0);
      if (!t.contains(range.endContainer)) r.setEnd(t, t.childNodes.length);
      return r.toString();
    })
    .join('\n')
    .trim();
export const pageMenu = (x, y, items) => menu({ at: [x, y] }, items);

export function textMenu(e, v, more) {
  const sel = selected(v.sc),
    url = location.origin + v.key,
    items = sel ? [] : [...more];
  let on, note, book, hash;
  if (v.kind === 'file') {
    const at = sel
      ? ends($$('.ln[data-n] .tx', v.el), sel.range)?.map(t => t.parentNode)
      : [e.target.closest('.ln[data-n]')];
    if (!at?.[0]) return;
    const a = +at[0].dataset.n,
      b = +at.at(-1).dataset.n;
    if (sel)
      sel.text = codeText(
        $$('.ln[data-n]', v.el)
          .filter(l => +l.dataset.n >= a && +l.dataset.n <= b)
          .map(l => $('.tx', l)),
        sel.range,
      );
    on = a === b ? 'line ' + a : `lines ${a} to ${b}`;
    note = x => askLines(v, a, b, sel?.text, x);
    book = () => bookmark(linesOf(v.F, a, b, sel?.text));
    hash = '#L' + a + (b > a ? '-' + b : '');
  } else {
    const at = sel
      ? ends($$('.blk', v.el), sel.range)
      : [e.target.closest('.blk')];
    if (!at?.[0]) return;
    on = 'this paragraph';
    note = x => v.ask(at[0], at.at(-1), sel?.text, x);
    book = () => v.bookmark(at[0], at.at(-1), sel?.text);
    hash = '#L' + at[0].dataset.a;
  }
  const write = x => () => note(x).focus({ preventScroll: true });
  items.push(
    [sel ? `Comment on “${cut(sel.text)}”` : 'Comment on ' + on, '', write()],
    ['Note to myself', '', write(true)],
    ['Bookmark', '', book],
  );
  if (sel) items.push(['Copy', '', () => copy(sel.text)]);
  items.push(['Copy a link to ' + on, '', () => copy(url + hash)]);
  e.preventDefault();
  pageMenu(e.clientX, e.clientY, items);
}
