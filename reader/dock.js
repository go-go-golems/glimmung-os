// dock.js — a window of tiles. A tile shows one view at a time behind a strip
// of tabs; tiles sit side by side or stacked. The arrangement is a small tree:
//   a tile   { t: 'tile', id, views: [key, ...], active: key }
//   a split  { t: 'split', dir: 'row' | 'col', kids: [...], sizes: [...] }
// where the sizes are fractions that sum to 1. Strips, gutters and views all
// lie flat in one element and are placed by numbers worked out from the tree,
// so a view that moves is never taken out of the page: it keeps its scroll
// position and what is being written in it.
import { esc, tag } from './text.js';

const EDGE = 0.22, // of a tile: a drop here splits it on that side
  STRIP = 36, // px; style.css draws the strip as high
  LEAST = 0.08; // of a split: the smallest share a gutter leaves

const el = (cls, tag = 'div') =>
  Object.assign(document.createElement(tag), { className: cls });

// ---- the tree
let ids = 0;
export const tile = (views, active) => ({
  t: 'tile',
  id: 't' + ++ids,
  views,
  active: active || views[0],
});
export const split = (dir, kids, sizes) => ({
  t: 'split',
  dir,
  kids,
  sizes: sizes || kids.map(() => 1 / kids.length),
});
const tiles = n => (!n ? [] : n.t === 'tile' ? [n] : n.kids.flatMap(tiles));

// Drop what is not allowed in a tree: a view twice, a tile without views, a
// split with one child, and a split inside another of the same direction.
export function clean(n, seen = new Set()) {
  if (!n) return null;
  if (n.t === 'tile') {
    n.views = n.views.filter(
      k => typeof k === 'string' && !seen.has(k) && seen.add(k),
    );
    if (!n.views.includes(n.active)) n.active = n.views[0];
    n.id ||= 't' + ++ids;
    return n.views.length ? n : null;
  }
  const kids = [],
    sizes = [];
  n.kids.forEach((k, i) => {
    const c = clean(k, seen),
      s = n.sizes[i] > 0 ? n.sizes[i] : 1 / n.kids.length;
    if (!c) return;
    if (c.t === 'split' && c.dir === n.dir)
      c.kids.forEach((g, j) => {
        kids.push(g);
        sizes.push(s * c.sizes[j]);
      });
    else {
      kids.push(c);
      sizes.push(s);
    }
  });
  if (kids.length < 2) return kids[0] || null;
  const sum = sizes.reduce((a, b) => a + b, 0);
  return {
    t: 'split',
    dir: n.dir === 'col' ? 'col' : 'row',
    kids,
    sizes: sizes.map(s => s / sum),
  };
}

// Put a new tile beside the tile `at`, on the side left, right, top or bottom.
export function splitAt(n, at, side, fresh) {
  if (n === at) {
    const first = side === 'left' || side === 'top';
    return split(
      side === 'left' || side === 'right' ? 'row' : 'col',
      first ? [fresh, n] : [n, fresh],
    );
  }
  if (n.t === 'split') n.kids = n.kids.map(k => splitAt(k, at, side, fresh));
  return n;
}

// Where each tile and gutter is, in px, for a tree drawn in a w by h box.
export function rects(n, x, y, w, h, out = { tiles: [], gutters: [] }) {
  if (n.t === 'tile') {
    out.tiles.push({ tile: n, x, y, w, h });
    return out;
  }
  const row = n.dir === 'row',
    room = (row ? w : h) - (n.kids.length - 1);
  let at = 0;
  n.kids.forEach((k, i) => {
    const size = Math.max(0, room * n.sizes[i]);
    if (row) rects(k, x + at, y, size, h, out);
    else rects(k, x, y + at, w, size, out);
    at += size;
    if (i < n.kids.length - 1) {
      out.gutters.push(
        row
          ? { split: n, i, room, x: x + at, y, w: 1, h }
          : { split: n, i, room, x, y: y + at, w, h: 1 },
      );
      at += 1;
    }
  });
  return out;
}

// ---- the dock. `host` knows the views:
//   title(key)  { label, small, hint }     what the tab says
//   kind(key)   'read' or 'src'             views of a kind share a tile
//   mount(key)  the element of a view, made when it is first shown
//   shown(key)  it is on the screen now    hidden(key), closed(key)
//   changed()   the arrangement or the focus changed: save it
//   menu(tile, button)                     the + of a strip
//   empty()     the element for a dock without views
export function makeDock(root, host) {
  let tree = null,
    focus = null, // the key of the view the person used last
    turn = 0;
  const strips = new Map(), // tile id -> element
    views = new Map(), // key -> element
    used = new Map(), // tile id -> when it was last used
    visible = new Set();
  let gutters = [],
    flat = null,
    blank = null;

  const find = key => tiles(tree).find(t => t.views.includes(key));
  const narrow = () => root.clientWidth < 700;
  // a narrow window shows one tile with every tab; the tree itself is kept
  const drawn = () => {
    if (!tree || !narrow()) return tree;
    const all = tiles(tree).flatMap(t => t.views);
    flat = {
      ...(flat || tile([])),
      views: all,
      active: all.includes(focus) ? focus : tiles(tree)[0].active,
    };
    return flat;
  };
  const recent = list =>
    [...list].sort((a, b) => (used.get(b.id) || 0) - (used.get(a.id) || 0))[0];

  function use(key) {
    const t = find(key);
    if (!t) return;
    used.set(t.id, ++turn);
    if (focus === key && t.active === key) return;
    focus = key;
    t.active = key;
    render();
  }

  // ---- drawing
  function render() {
    tree = clean(tree);
    if (!find(focus)) focus = recent(tiles(tree))?.active || null;
    const shown = drawn(),
      list = tiles(shown),
      open = new Set(tiles(tree).flatMap(t => t.views));
    for (const [id, e] of strips)
      if (!list.some(t => t.id === id)) {
        e.remove();
        strips.delete(id);
      }
    for (const [key, e] of views)
      if (!open.has(key)) {
        if (visible.delete(key)) host.hidden(key);
        e.remove();
        views.delete(key);
        host.closed(key);
      }
    list.forEach(strip);
    blank?.remove();
    blank = shown ? null : host.empty();
    if (blank) root.append(blank);
    const now = new Set(list.map(t => t.active));
    for (const key of visible)
      if (!now.has(key)) {
        visible.delete(key);
        host.hidden(key);
        views.get(key).classList.add('off');
      }
    const fresh = [...now].filter(k => !visible.has(k));
    for (const key of fresh)
      if (!views.has(key)) {
        const e = host.mount(key);
        e.classList.add('dview');
        views.set(key, e);
        root.append(e);
        // by element: a view may have been renamed since
        const mine = () => use([...views].find(([, x]) => x === e)?.[0]);
        e.addEventListener('pointerdown', mine, true);
        e.addEventListener('focusin', mine);
      }
    place();
    for (const key of fresh) {
      views.get(key).classList.remove('off');
      visible.add(key);
      host.shown(key);
    }
    host.changed();
  }

  function strip(t) {
    let s = strips.get(t.id);
    if (!s) {
      s = el('dstrip');
      s.dataset.tile = t.id;
      s.innerHTML =
        tag('div.dtabs', { role: 'tablist' }) +
        tag('button.tabact', { title: 'Open something in this tile' }, '+');
      s.lastChild.onclick = e => {
        used.set(t.id, ++turn);
        host.menu(
          tiles(tree).find(x => x.id === t.id) || null,
          e.currentTarget,
        );
      };
      strips.set(t.id, s);
      root.append(s);
    }
    s.classList.toggle('here', t.views.includes(focus));
    const html = t.views
      .map(k => {
        const v = host.title(k),
          on = k === t.active;
        return tag(
          on ? 'div.dtab.on' : 'div.dtab',
          { 'data-key': k },
          tag(
            'button.lbl',
            {
              role: 'tab',
              'aria-selected': String(on),
              tabindex: on ? 0 : -1,
              title: v.hint,
            },
            esc(v.label),
            v.small && ' ' + tag('small', {}, esc(v.small)),
          ),
          tag(
            'button.x',
            { tabindex: -1, 'aria-label': 'Close ' + v.label },
            '×',
          ),
        );
      })
      .join('');
    if (s._html !== html) {
      const at = s.contains(document.activeElement)
        ? document.activeElement.closest('.dtab')?.dataset.key
        : null;
      s._html = html;
      s.firstChild.innerHTML = html;
      if (at)
        (
          s.querySelector(`[data-key="${CSS.escape(at)}"] .lbl`) ||
          s.querySelector('.dtab.on .lbl')
        )?.focus();
    }
  }

  const put = (e, x, y, w, h) =>
    Object.assign(e.style, {
      left: x + 'px',
      top: y + 'px',
      width: w + 'px',
      height: Math.max(0, h) + 'px',
    });
  // scroll a full strip so that its active tab can be read; once per change, so
  // that the reader can scroll it too
  function follow(s, key) {
    if (s._at === key) return;
    s._at = key;
    const on = s.querySelector('.dtab.on'),
      box = s.firstChild;
    if (!on) return;
    const end = on.offsetLeft + on.offsetWidth - box.clientWidth;
    box.scrollLeft = Math.min(on.offsetLeft - 8, Math.max(box.scrollLeft, end));
  }

  function place() {
    const shown = drawn();
    if (!shown) {
      gutters.forEach(g => g.remove());
      gutters = [];
      return;
    }
    const r = rects(shown, 0, 0, root.clientWidth, root.clientHeight);
    for (const { tile: t, x, y, w, h } of r.tiles) {
      put(strips.get(t.id), x, y, w, STRIP);
      follow(strips.get(t.id), t.active + w);
      const v = views.get(t.active);
      if (v) put(v, x, y + STRIP, w, h - STRIP);
    }
    while (gutters.length > r.gutters.length) gutters.pop().remove();
    r.gutters.forEach((g, i) => {
      const e = (gutters[i] ||= root.appendChild(gutter()));
      e._g = g;
      e.className = 'dgutter ' + g.split.dir;
      e.setAttribute(
        'aria-orientation',
        g.split.dir === 'row' ? 'vertical' : 'horizontal',
      );
      const both = g.split.sizes[g.i] + g.split.sizes[g.i + 1];
      e.setAttribute(
        'aria-valuenow',
        Math.round((g.split.sizes[g.i] / both) * 100),
      );
      put(e, g.x, g.y, g.w, g.h);
    });
  }

  // ---- resizing
  function resize(g, share) {
    const s = g.split.sizes,
      both = s[g.i] + s[g.i + 1],
      a = Math.max(LEAST, Math.min(both - LEAST, share));
    if (both <= 2 * LEAST) return;
    s[g.i] = a;
    s[g.i + 1] = both - a;
    place();
  }
  function gutter() {
    const e = el('dgutter');
    e.setAttribute('role', 'separator');
    e.setAttribute('aria-label', 'Resize the tiles');
    e.tabIndex = 0;
    e.onpointerdown = d => {
      if (d.button) return;
      d.preventDefault();
      const g = e._g,
        row = g.split.dir === 'row',
        from = row ? d.clientX : d.clientY,
        was = g.split.sizes[g.i];
      e.setPointerCapture(d.pointerId);
      document.body.classList.add(row ? 'resizing-x' : 'resizing-y');
      e.onpointermove = m =>
        resize(g, was + ((row ? m.clientX : m.clientY) - from) / g.room);
      e.onpointerup = e.onpointercancel = () => {
        e.onpointermove = e.onpointerup = e.onpointercancel = null;
        document.body.classList.remove('resizing-x', 'resizing-y');
        host.changed();
      };
    };
    e.onkeydown = k => {
      const g = e._g,
        by = { ArrowLeft: -1, ArrowUp: -1, ArrowRight: 1, ArrowDown: 1 }[k.key];
      if (!by) return;
      k.preventDefault();
      resize(g, g.split.sizes[g.i] + by * 0.03);
      host.changed();
    };
    e.ondblclick = () => {
      const g = e._g,
        s = g.split.sizes;
      resize(g, (s[g.i] + s[g.i + 1]) / 2);
      host.changed();
    };
    return e;
  }

  // ---- moving a view: by a drag, or by Shift and an arrow on its tab
  // to: { tile, index } puts it among that tile's tabs, { tile, side } splits
  function move(key, to) {
    const from = find(key),
      fresh = to.side && tile([key]);
    if (to.side && from === to.tile && from.views.length === 1) return;
    let index = to.index ?? to.tile.views.length;
    if (from) {
      const i = from.views.indexOf(key);
      from.views.splice(i, 1);
      if (from.active === key)
        from.active = from.views[Math.min(i, from.views.length - 1)];
      if (from === to.tile && i < index) index--;
    }
    if (fresh) tree = splitAt(tree, to.tile, to.side, fresh);
    else {
      to.tile.views.splice(index, 0, key);
      to.tile.active = key;
    }
    focus = key;
    used.set((fresh || to.tile).id, ++turn);
    render();
  }

  function target(x, y, key) {
    if (!tree || narrow()) return null;
    const o = root.getBoundingClientRect();
    for (const r of rects(tree, o.left, o.top, o.width, o.height).tiles) {
      if (x < r.x || x >= r.x + r.w || y < r.y || y >= r.y + r.h) continue;
      const t = r.tile;
      if (y < r.y + STRIP) {
        const tabs = [...strips.get(t.id).querySelectorAll('.dtab')].map(e =>
            e.getBoundingClientRect(),
          ),
          n = tabs.findIndex(b => x < b.left + b.width / 2),
          index = n < 0 ? tabs.length : n,
          left = n < 0 ? tabs.at(-1)?.right || r.x : tabs[n].left;
        return {
          to: { tile: t, index },
          say: 'move here',
          box: [Math.min(left, r.x + r.w - 3) - 1, r.y + 5, 2, STRIP - 10],
          marker: true,
        };
      }
      const by = r.y + STRIP,
        bh = r.h - STRIP,
        fx = (x - r.x) / r.w,
        fy = (y - by) / bh,
        [d, side] = [
          [fx, 'left'],
          [1 - fx, 'right'],
          [fy, 'top'],
          [1 - fy, 'bottom'],
        ].sort((a, b) => a[0] - b[0])[0],
        alone = t.views.length === 1 && t.views[0] === key;
      if (d < EDGE && !alone) {
        const w = side === 'left' || side === 'right' ? r.w / 2 : r.w,
          h = side === 'top' || side === 'bottom' ? bh / 2 : bh;
        return {
          to: { tile: t, side },
          say: {
            left: 'split left',
            right: 'split right',
            top: 'split above',
            bottom: 'split below',
          }[side],
          box: [
            side === 'right' ? r.x + w : r.x,
            side === 'bottom' ? by + h : by,
            w,
            h,
          ],
        };
      }
      return {
        to: { tile: t },
        say: t.views.includes(key) ? 'stay here' : 'add as a tab',
        box: [r.x, by, r.w, bh],
      };
    }
    return null;
  }
  // Follow a press on something that stands for a view. It becomes a drag after
  // 6 px; a press that never moves stays a click. then() runs after a drop
  function drag(e, key, label, then) {
    if (e.button || e.pointerType === 'touch') return;
    const x0 = e.clientX,
      y0 = e.clientY;
    let ghost = null,
      hint = null,
      goal = null;
    const over = m => {
      if (!ghost) {
        if (Math.hypot(m.clientX - x0, m.clientY - y0) < 6) return;
        ghost = document.body.appendChild(el('drag-ghost'));
        hint = document.body.appendChild(el('drop-hint'));
        hint.append(document.createElement('span'));
        document.body.classList.add('dragging-view');
        getSelection().removeAllRanges();
      }
      goal = target(m.clientX, m.clientY, key);
      ghost.textContent = label + ' ';
      ghost.append(
        Object.assign(document.createElement('small'), {
          textContent: goal ? goal.say : 'drop on a tile',
        }),
      );
      ghost.style.left =
        Math.min(m.clientX + 12, innerWidth - ghost.offsetWidth - 4) + 'px';
      ghost.style.top = m.clientY + 10 + 'px';
      hint.hidden = !goal;
      if (goal) {
        hint.classList.toggle('marker', !!goal.marker);
        hint.firstChild.textContent = goal.marker ? '' : goal.say;
        put(hint, ...goal.box);
      }
    };
    const done = up => {
      removeEventListener('pointermove', over, true);
      removeEventListener('pointerup', done, true);
      removeEventListener('pointercancel', done, true);
      removeEventListener('keydown', stop, true);
      if (!ghost) return;
      ghost.remove();
      hint.remove();
      document.body.classList.remove('dragging-view');
      // the click that follows a drag is not a click
      const eat = c => {
        c.preventDefault();
        c.stopPropagation();
      };
      addEventListener('click', eat, { capture: true, once: true });
      setTimeout(() => removeEventListener('click', eat, true), 50);
      if (up.type !== 'pointerup' || !goal) return;
      move(key, goal.to);
      then?.();
    };
    const stop = k => {
      if (k.key === 'Escape') done(k);
    };
    addEventListener('pointermove', over, true);
    addEventListener('pointerup', done, true);
    addEventListener('pointercancel', done, true);
    addEventListener('keydown', stop, true);
  }

  // Shift and an arrow: to the next tile on that side, or into a new one there
  function shift(key, side) {
    if (narrow()) return;
    const all = rects(tree, 0, 0, root.clientWidth, root.clientHeight).tiles,
      me = all.find(r => r.tile.views.includes(key)),
      mid = r => [r.x + r.w / 2, r.y + r.h / 2],
      row = side === 'left' || side === 'right',
      sign = side === 'left' || side === 'top' ? -1 : 1,
      next = all
        .filter(r => r !== me)
        .map(r => ({
          r,
          gap:
            sign < 0
              ? row
                ? me.x - (r.x + r.w)
                : me.y - (r.y + r.h)
              : row
                ? r.x - (me.x + me.w)
                : r.y - (me.y + me.h),
          off: Math.abs(mid(r)[row ? 1 : 0] - mid(me)[row ? 1 : 0]),
        }))
        .filter(c => c.gap > -2)
        .sort((a, b) => a.gap - b.gap || a.off - b.off)[0];
    if (next) move(key, { tile: next.r.tile });
    else move(key, { tile: me.tile, side });
    strips.get(find(key).id).querySelector('.dtab.on .lbl')?.focus();
  }

  root.addEventListener('pointerdown', e => {
    const tab = e.target.closest('.dtab');
    if (tab && !e.target.closest('.x'))
      drag(e, tab.dataset.key, host.title(tab.dataset.key).label);
  });
  root.addEventListener('mousedown', e => {
    if (e.button === 1 && e.target.closest('.dtab')) e.preventDefault();
  });
  root.addEventListener('auxclick', e => {
    const tab = e.target.closest('.dtab');
    if (tab && e.button === 1) close(tab.dataset.key);
  });
  root.addEventListener('click', e => {
    const tab = e.target.closest('.dtab');
    if (!tab) return;
    if (e.target.closest('.x')) close(tab.dataset.key);
    else use(tab.dataset.key);
  });
  root.addEventListener('keydown', e => {
    const lbl = e.target.closest?.('.dtab .lbl');
    if (!lbl) return;
    const key = lbl.closest('.dtab').dataset.key,
      side = {
        ArrowLeft: 'left',
        ArrowRight: 'right',
        ArrowUp: 'top',
        ArrowDown: 'bottom',
      }[e.key];
    if (side && e.shiftKey) {
      e.preventDefault();
      shift(key, side);
    } else if (side === 'left' || side === 'right') {
      e.preventDefault();
      const all = tiles(drawn()).find(t => t.views.includes(key)).views,
        n = all.length,
        to = all[(all.indexOf(key) + (side === 'left' ? n - 1 : 1)) % n];
      use(to);
      root.querySelector(`.dtab[data-key="${CSS.escape(to)}"] .lbl`)?.focus();
    } else if (e.key === 'Delete') {
      e.preventDefault();
      close(key);
    }
  });
  new ResizeObserver(() => {
    // crossing into or out of the one-tile form changes the strips
    if (tree && narrow() !== !!strips.has(flat?.id)) render();
    else place();
  }).observe(root);

  function close(key) {
    const t = find(key);
    if (!t) return;
    const i = t.views.indexOf(key);
    t.views.splice(i, 1);
    if (t.active === key) t.active = t.views[Math.max(0, i - 1)];
    if (focus === key) focus = t.active || null;
    render();
  }

  return {
    // Show a view. If it is not open yet: in the tile asked for (into), else in
    // the last used tile with views of its kind, else in a new tile. With
    // beside: key, that view's tile is left as it is, so both can be read.
    open(key, { into, beside } = {}) {
      if (!find(key)) {
        const all = tiles(tree),
          kind = host.kind(key),
          busy = beside && !narrow() ? find(beside) : null,
          free = all.filter(t => t !== busy),
          own = free.filter(t => t.views.some(k => host.kind(k) === kind)),
          read = free.filter(t => t.views.some(k => host.kind(k) !== 'src')),
          t = all.includes(into)
            ? into
            : recent(own) ||
              (kind !== 'src' && recent(read)) ||
              (busy && recent(free));
        if (!tree) tree = tile([key]);
        else if (t) t.views.splice(t.views.indexOf(t.active) + 1, 0, key);
        else {
          const fresh = tile([key]);
          tree = splitAt(
            tree,
            recent(all),
            kind === 'src' ? 'right' : 'left',
            fresh,
          );
        }
      }
      const t = find(key);
      used.set(t.id, ++turn);
      t.active = key;
      focus = key;
      render();
    },
    // Put a view beside the tile that shows "by", on that side, or
    // among its tabs without a side. One that is open elsewhere moves there
    put(key, by, side) {
      const t = find(by);
      if (!t || narrow()) return this.open(key);
      move(key, side ? { tile: t, side } : { tile: t });
    },
    close,
    use,
    drag,
    // the titles may have changed: a second file of the same name
    retitle: () => tiles(drawn()).forEach(strip),
    arrange(t) {
      tree = t;
      render();
    },
    // a view goes on under another key, in the same place and undisturbed
    rename(key, to) {
      const t = find(key);
      if (!t || find(to)) return;
      t.views[t.views.indexOf(key)] = to;
      if (t.active === key) t.active = to;
      if (focus === key) focus = to;
      if (views.has(key)) views.set(to, views.get(key));
      views.delete(key);
      if (visible.delete(key)) visible.add(to);
      render();
    },
    has: key => !!find(key),
    all: () => tiles(tree).flatMap(t => t.views),
    shown: key => visible.has(key),
    get focus() {
      return focus;
    },
    save: () => ({ tree, focus }),
    load(o) {
      const strict = n =>
        n?.t === 'tile'
          ? Array.isArray(n.views) && tile(n.views.map(String), n.active)
          : n?.t === 'split' && Array.isArray(n.kids) && Array.isArray(n.sizes)
            ? split(
                n.dir,
                n.kids.map(strict).filter(Boolean),
                n.sizes.map(Number),
              )
            : null;
      tree = clean(strict(o?.tree) || null);
      focus = o?.focus || null;
      return !!tree;
    },
    render,
  };
}
