// app.js — the reader's page: what is open and where, the card of a name, and
// keeping up with changes that the server announces.
import { makeDock, split, tile } from './dock.js';
import { $, $$, copy, get, make, menu, store, toast } from './dom.js';
import { base, app as list, drawFiles, showFiles } from './files.js';
import {
  commitHTML,
  commitsHTML,
  diaryHTML,
  homeHTML,
  manualHTML,
  nameHTML,
  reportsHTML,
  ticketHTML,
  ticketsHTML,
} from './pages.js';
import { app as people, drawPeople, me, showPeople } from './people.js';
import { OLD, esc, known, rawURL, srcURL, tag } from './text.js';
import {
  app as talk,
  bookmark,
  drawThreads,
  isNew,
  sync,
  threadURL,
} from './threads.js';
import {
  app as reading,
  arrive,
  bold,
  drawDoc,
  drawFile,
  frame,
  pageMenu,
  textMenu,
} from './views.js';

let state = null, // the server's last answer to /api/state
  log = [], // the newest commits
  lastFile = '';
const views = new Map(); // address -> what is shown there

// ---- addresses
const LISTS = {
  '/': ['home', 'Labs'],
  '/reports': ['reports', 'Reports'],
  '/tickets': ['tickets', 'Tickets'],
  '/diary': ['diary', 'Diary'],
  '/commits': ['commits', 'Commits'],
  '/comments': ['comments', 'Comments'],
  '/notes': ['notes', 'My notes'],
};
function parse(url) {
  const u = new URL(url, location.href),
    p = decodeURIComponent(u.pathname),
    at = /^lab-\d+$/.exec(u.searchParams.get('at') || '')?.[0] || '',
    is = (kind, more, key = u.pathname) => ({
      key,
      kind,
      hash: u.hash,
      ...more,
    });
  if (u.origin !== location.origin) return null;
  if (LISTS[p]) return is(LISTS[p][0]);
  const [, first, rest] = /^\/(\w+)\/(.+)$/.exec(p) || [],
    version = u.pathname + (at ? '?at=' + at : '');
  if (first === 'ticket' || first === 'commit') return is(first, { id: rest });
  if (first === 'lab') return is('doc', { path: `handbook/${rest}.md` });
  if (first === 'doc') {
    const own = srcURL(rest);
    return own === u.pathname ? is('doc', { path: rest }) : parse(own + u.hash);
  }
  if (first === 'src') return is('file', { path: rest, at }, version);
  if (first === 'name') return is('name', { id: rest, at }, version);
  return null;
}
// what is read shares tiles, and so does source
const group = key =>
  ['file', 'name'].includes(parse(key)?.kind) ? 'src' : 'read';
function label(key) {
  const p = parse(key),
    numbered = /^(handbook|reports)\/(\d+)-.*\.md$/.exec(p.path || ''),
    hint = 'Drag to move. Shift and an arrow key splits.';
  let text = LISTS[p.key]?.[1] || p.id || '',
    small = p.at ? 'lab ' + +p.at.slice(4) : '';
  if (p.kind === 'name') text = p.id.split('/').pop().split(':')[0];
  else if (numbered)
    text = (numbered[1] === 'reports' ? 'Report ' : 'Lab ') + +numbered[2];
  else if (p.path) {
    text = p.path.split('/').pop();
    small ||= p.path.startsWith(OLD)
      ? 'devloop'
      : /^ttmp\/[\d/]+\/([^/]+?)--/.exec(p.path)?.[1] ||
        (dock.all().some(k => k !== key && parse(k).path?.endsWith('/' + text))
          ? p.path.split('/').at(-2)
          : '');
  }
  return { label: text, small, hint: `${p.path || p.id || text}\n${hint}` };
}

// ---- opening
function open(url, { from, into, push = true } = {}) {
  const p = parse(url);
  if (!p) return;
  if (push && here() !== p.key + p.hash)
    history.pushState(null, '', p.key + p.hash);
  // source that is opened from a text stands beside that text
  const beside =
    from && !dock.has(p.key) && group(from) !== group(p.key) ? from : null;
  hideCard();
  if (innerWidth < 800) showFiles(false);
  dock.open(p.key, { into, beside });
  reach(p);
}
const here = () => location.pathname + location.search + location.hash;
// the place in a view that an address names
function reach(p) {
  const v = views.get(p.key);
  if (!p.hash || !v) return;
  v.goal = p.hash;
  if (v.ready) arrive(v);
}
function put(p, by, side) {
  history.pushState(null, '', p.key + p.hash);
  hideCard();
  dock.put(p.key, by, side);
  reach(p);
}
const LINK = 'a[data-in]';
const linkAt = e => {
  const a = e.target.closest?.(LINK);
  return a && !a.matches('.brand') ? parse(a.getAttribute('href')) : null;
};
const linkItems = (p, by) => [
  ['Open on the right', label(p.key).label, () => put(p, by, 'right')],
  ['Open below', '', () => put(p, by, 'bottom')],
  ['Open as a tab here', '', () => put(p, by)],
  ['Copy the link', '', () => copy(location.origin + p.key + p.hash)],
];

// ---- a view's life
const viewOf = e => [...views.values()].find(v => v.el.contains(e));
const alive = v => views.get(v.key) === v;
function mount(key) {
  const v = { ...parse(key), ready: false, dirty: false, top: 0 };
  v.el = make('section', 'view ' + v.kind);
  v.el.setAttribute('role', 'tabpanel');
  v.el.setAttribute('aria-label', label(key).label);
  views.set(key, v);
  v.loaded = load(v);
  return v.el;
}
// the labs, reports, tickets and commits, until something changes
let work = null;
function project() {
  if (work?.key !== state.tree) {
    const p = get('/api/work');
    work = { key: state.tree, p };
    p.catch(() => (work = null));
  }
  return work.p;
}
const WORK = {
  home: homeHTML,
  reports: reportsHTML,
  tickets: ticketsHTML,
  diary: diaryHTML,
  commits: commitsHTML,
  ticket: (d, v) => ticketHTML(d, v.id),
};
// what a view shows, from the server
async function data(v) {
  const q = more => '?' + new URLSearchParams(more),
    at = v.at ? { at: v.at } : {};
  if (v.kind in WORK) return project();
  if (v.kind === 'commit') return get('/api/commit' + q({ id: v.id }));
  if (v.kind === 'name') return get('/api/name' + q({ id: v.id, ...at }));
  if (v.kind === 'comments' || v.kind === 'notes') return get('/api/threads');
  const f = await get('/api/file' + q({ path: v.path, base: base(), ...at }));
  if (f.tag && !known.tagged[f.tag])
    known.tagged[f.tag] = await get('/api/files' + q({ at: f.tag }));
  return f;
}
async function draw(v, d) {
  const { threads, ...rest } = d;
  v.was = JSON.stringify(Array.isArray(d) ? 0 : rest);
  if (v.kind === 'file') return drawFile(v, d);
  if (v.kind === 'doc') return drawDoc(v, d, (await project()).labs);
  if (!v.sc) frame(v, true);
  if (v.kind === 'comments' || v.kind === 'notes') return drawThreads(v, d);
  v.sc.innerHTML =
    v.kind === 'commit'
      ? commitHTML(d)
      : v.kind === 'name'
        ? nameHTML(d, true)
        : WORK[v.kind](d, v);
}
async function load(v) {
  try {
    const d = await data(v);
    if (!alive(v)) return;
    await draw(v, d);
    v.ready = true;
    v.outline?.();
    if (v.goal) arrive(v);
  } catch (x) {
    v.ready = false;
    frame(v, true).sc.append(make('p', 'page dim', esc(why(x))));
    v.sc = null;
  }
}
const why = x =>
  x.message === 'Failed to fetch'
    ? 'The server is not running.'
    : x.message || String(x);

// ---- keeping up: the server says that something changed, the page asks what
let running = null,
  again = false;
function refresh() {
  again = true;
  return (running ||= (async () => {
    try {
      while (again) {
        again = false;
        await once();
      }
    } catch (x) {
      offline(x);
    } finally {
      running = null;
    }
  })());
}
const offline = x => {
  if (x && x.message !== 'Failed to fetch') console.error(x);
  $('#watch').textContent = 'The server is not running';
  $('#watch').className = 'stat wait';
};
async function once() {
  const was = state;
  state = await get('/api/state?base=' + base());
  known.files = state.files;
  drawPeople(state);
  bar();
  drawFiles();
  if (!was) return;
  if (was.app !== state.app && !$('.stale')) {
    const b = make(
      'button',
      'stale',
      'The reader itself has changed. Load it again',
    );
    b.onclick = () => location.reload();
    $('.bar').after(b);
  }
  const talked = was.comments !== state.comments;
  if (talked || was.tree !== state.tree)
    for (const v of [...views.values()]) {
      if (v.kind === 'commit' || (v.at && !talked)) continue;
      if (dock.shown(v.key)) await update(v);
      else v.dirty = true;
    }
  const had = new Set(was.answers.map(a => a.id)),
    some = state.answers.filter(a => !had.has(a.id) && isNew(a.id));
  // what appears before the reader's eyes needs no message
  setTimeout(() => {
    for (const a of some.filter(a => isNew(a.id)))
      toast(
        'Claude answered on ' + (a.path?.split('/').pop() || 'your question'),
        () => open(threadURL({ path: a.path, id: a.thread })),
      );
  }, 600);
}
const writing = v =>
  $$('.write textarea', v.el).some(
    t => t.value.trim() || t === document.activeElement,
  );
// bring one view up to date in place
async function update(v, force) {
  v.dirty = false;
  if (!v.ready) return load(v);
  let d;
  try {
    d = await data(v);
  } catch (x) {
    if (x.message === 'Failed to fetch') throw x;
    return load(v);
  }
  if (!alive(v)) return;
  if (Array.isArray(d)) {
    const mine = d.filter(t => (t.kind === 'note') === (v.kind === 'notes'));
    if (writing(v)) sync(v.el, mine, v.put, true);
    else await steady(v, () => draw(v, d));
    return;
  }
  const { threads, ...rest } = d;
  if (JSON.stringify(rest) === v.was) {
    if (!threads) return;
    v.F.threads = threads;
    sync(v.el, threads, v.put);
    if (v.kind === 'file') bold(v);
  } else if (writing(v) && !force) {
    if ($('.notice', v.el)) return;
    const n = make(
      'button',
      'notice',
      'The text here has changed. Show it; what you are writing is kept',
    );
    n.onclick = () => update(v, true);
    v.sc.parentNode.before(n);
  } else await steady(v, () => draw(v, d));
}
// draw a view again; the line or paragraph at its top stays where it is
async function steady(v, draw) {
  const edge = v.sc.getBoundingClientRect().top + 4,
    all = () => $$('.ln[data-n], .blk', v.el),
    text = e => ($('.tx', e) || e).textContent,
    at = all().findIndex(e => e.getBoundingClientRect().bottom > edge),
    e = all()[at],
    key = e && text(e),
    y = e?.getBoundingClientRect().top,
    old = v.sc.scrollTop;
  await draw();
  const now = all(),
    same = now
      .map((x, i) => [x, Math.abs(i - at)])
      .filter(([x]) => text(x) === key)
      .sort((a, b) => a[1] - b[1])[0]?.[0],
    to = e && (same || now[at]);
  if (to) v.sc.scrollTop += to.getBoundingClientRect().top - y;
  else v.sc.scrollTop = old;
}
// The server's stream, while the window is shown. A hidden one asks now and
// then instead: a browser allows only a few open connections to one server
let stream = null,
  slow = 0;
function listen() {
  stream?.close();
  stream = null;
  clearInterval(slow);
  if (document.hidden) {
    slow = setInterval(refresh, 5000);
    return;
  }
  stream = new EventSource('/api/events');
  stream.onmessage = refresh;
  stream.addEventListener('people', e => showPeople(JSON.parse(e.data)));
  stream.onerror = () => {
    offline();
    if (stream?.readyState === EventSource.CLOSED)
      slow = setTimeout(listen, 3000);
  };
}
document.addEventListener('visibilitychange', listen);

// ---- the tracker: what Claude works on, and which comments wait. After some
// seconds it is only a circle: green if there is work, and the number of comments.
// The pointer, or a tap, opens it
let shownWork = '',
  shrink = 0;
function tracker() {
  const { doing: [now, ...next], queue } = state,
    row = (kind, text, url) =>
      tag(
        'p.' + kind,
        {},
        url ? tag('a', { 'data-in': true, href: url }, esc(text)) : esc(text),
      );
  const e = $('#doing'),
    key = JSON.stringify([state.doing, queue]);
  if (key === shownWork) return;
  shownWork = key;
  e.hidden = !now && !queue.length;
  e.dataset.n = queue.length || '';
  e.classList.toggle('busy', !!now);
  e.classList.remove('small');
  clearTimeout(shrink);
  shrink = setTimeout(() => e.classList.add('small'), 5000);
  $('#doing').innerHTML = [
    now && row('now', now),
    ...next.map(t => row('next', t)),
    ...queue
      .slice(0, 5)
      .map(t => row('asked', t.text, threadURL({ path: t.path, id: t.id }))),
    queue.length > 5 && row('asked', `and ${queue.length - 5} more`),
  ]
    .filter(Boolean)
    .join('');
}

// ---- the bar
function bar() {
  tracker();
  const w = $('#watch'),
    n = state.answers.filter(a => isNew(a.id)).length,
    count = n || state.waiting;
  w.textContent = state.watching ? 'Claude reads comments' : '';
  w.className = 'stat' + (state.watching ? ' on' : '');
  $('#nav-comments').innerHTML =
    'Comments' +
    (count
      ? tag(
          n ? 'span.count.new' : 'span.count',
          { title: n ? 'new answers' : 'waiting for an answer' },
          count,
        )
      : '');
  name();
}
// the window's title follows the view in use
function name() {
  const k = dock?.focus;
  document.title = (k ? label(k).label + ' · ' : '') + 'Glimmung OS';
  // a lab belongs to the labs, a report to the reports
  const [, first] = (k || '').split('/'),
    page = /^\/doc\/reports\//.test(k)
      ? '/reports'
      : { lab: '/', ticket: '/tickets', commit: '/commits' }[first] || k;
  $$('.bar nav a').forEach(a =>
    a.toggleAttribute('aria-current', a.getAttribute('href') === page),
  );
}
const root = document.documentElement,
  dark = () =>
    (root.dataset.theme ||
      (matchMedia('(prefers-color-scheme: dark)').matches
        ? 'dark'
        : 'light')) === 'dark';
function theme(t) {
  if (t) root.dataset.theme = t;
  $('#theme').textContent = dark() ? 'Light' : 'Dark';
}
$('#theme').onclick = () => {
  theme(dark() ? 'light' : 'dark');
  store.set('theme', root.dataset.theme);
};
theme(store.get('theme'));

// ---- the processor: parts of a text can be for one of them (blocks() in text.js)
function cpu(which) {
  root.dataset.cpu = which;
  $$('#cpu button').forEach(b =>
    b.setAttribute('aria-pressed', b.dataset.cpu === which),
  );
}
$('#cpu').onclick = e => {
  const which = e.target.dataset.cpu;
  if (!which) return;
  cpu(which);
  store.set('cpu', which);
};
cpu(store.get('cpu') || 'both');

// ---- the card of a name
const card = $('#card');
let soon = 0;
const hideCard = () => {
  clearTimeout(soon);
  card.hidden = true;
};
async function showCard(a) {
  const id = a.dataset.id,
    v = viewOf(a),
    at = a.dataset.at ?? v?.at ?? '',
    q = new URLSearchParams({ id: id || '', ...(at && !id?.startsWith(OLD) && { at }) });
  let n;
  try {
    n = !a.dataset.reg && (await get('/api/name?' + q));
  } catch {
    return;
  }
  if (!a.isConnected) return;
  const r = a.getBoundingClientRect();
  card.innerHTML = n ? nameHTML(n, false) : manualHTML(a.dataset.reg);
  if (v) card.dataset.from = v.key;
  card.hidden = false;
  card.scrollTop = 0;
  const h = card.offsetHeight,
    below = r.bottom + 6,
    over = r.top - h - 6;
  card.style.top =
    (below + h < innerHeight
      ? below
      : over > 0
        ? over
        : Math.max(8, innerHeight - h - 8)) + 'px';
  card.style.left =
    Math.max(8, Math.min(r.left, innerWidth - card.offsetWidth - 12)) + 'px';
}
// The card of a name appears if the pointer rests on it, in a text and in source
document.addEventListener('pointerover', e => {
  const a = e.target.closest?.('[data-id]:is(a, .nm), .reg'),
    here = a?.closest('.prose, .lines');
  if (card.contains(e.target)) return clearTimeout(soon);
  clearTimeout(soon);
  if (here && e.pointerType === 'mouse' && !e.buttons)
    soon = setTimeout(() => showCard(a), 550);
  else if (!card.hidden && card.dataset.rest) soon = setTimeout(hideCard, 350);
  if (a) card.dataset.rest = here ? '1' : '';
});
document.addEventListener(
  'scroll',
  e => !card.contains(e.target) && hideCard(),
  true,
);

// ---- the mouse and the keyboard
document.addEventListener('click', e => {
  const r = e.target.closest?.('.lines .reg');
  if (r && !e.ctrlKey && !e.metaKey && !e.shiftKey && !e.button) {
    e.preventDefault();
    return showCard(r);
  }
  const a = e.target.closest?.(LINK + ', .nm');
  if (!a) return card.contains(e.target) || hideCard();
  if (e.ctrlKey || e.metaKey || e.shiftKey || e.button) return;
  e.preventDefault();
  // in source, a name shows its card; in the card, a name leads to its source
  if (a.matches('.nm') && a.closest('.lines')) {
    if (!String(getSelection()).length) showCard(a);
    return;
  }
  const v = viewOf(a),
    from = v?.key || (a.closest('#card') && card.dataset.from),
    lab = parse(a.getAttribute('href')),
    alone = !dock.all().some(k => group(k) === 'src');
  open(a.getAttribute('href'), { from });
  if (alone && /^\/lab\//.test(lab?.key) && innerWidth > 1100) beside(lab.key);
});
// the first source file that a lab talks about, beside the lab
async function beside(key) {
  await views.get(key)?.loaded;
  const v = views.get(key);
  if (!v) return;
  const some = $$('.prose :not(pre) > code a[data-in]', v.el).filter(
      a => parse(a.getAttribute('href'))?.kind === 'file' && !a.dataset.id,
    ),
    a = some.find(a => /\.[chS]\b/.test(a.textContent)) || some[0];
  if (!a || dock.all().some(k => group(k) === 'src')) return;
  const p = parse(a.getAttribute('href')),
    all = dock.all();
  dock.arrange(split('row', [keep(all), tile([p.key], p.key)], HALVES));
  reach(p);
  dock.use(key);
}
// a link can be dragged to where it is to open
document.addEventListener('pointerdown', e => {
  const p = linkAt(e);
  if (p)
    dock.drag(e, p.key, label(p.key).label, () => {
      history.pushState(null, '', p.key + p.hash);
      reach(p);
    });
});
document.addEventListener('dragstart', e => linkAt(e) && e.preventDefault());
document.addEventListener('contextmenu', e => {
  if (e.shiftKey || e.target.closest?.('textarea, input')) return;
  const v = viewOf(e.target),
    p = linkAt(e),
    more = p ? linkItems(p, v?.key || dock.focus) : [],
    text = v?.sc && v.F && !e.target.closest('.thread, .side, .head, .end');
  if (text) return textMenu(e, v, more);
  if (
    !p &&
    !(v && (v.kind in WORK || v.kind === 'commit' || v.kind === 'name'))
  )
    return;
  if (!p)
    more.push([
      'Bookmark this page',
      '',
      () => bookmark({ url: v.key, title: label(v.key).label }),
    ]);
  e.preventDefault();
  pageMenu(e.clientX, e.clientY, more);
});
document.addEventListener('keydown', e => {
  if (e.key === 'Escape') hideCard();
});
addEventListener('popstate', () => open(location.href, { push: false }));

// ---- the dock
const HALVES = [0.45, 0.55]; // so that 80 columns of source fit
// one tile for some views; the one in use, or one that was seen, is in front
const keep = keys =>
  tile(
    keys,
    keys.find(k => k === dock.focus) || keys.find(dock.shown) || keys[0],
  );
function sideBySide(dir) {
  const all = dock.all(),
    read = all.filter(k => group(k) === 'read'),
    src = all.filter(k => group(k) === 'src');
  dock.arrange(
    split(
      dir,
      [
        keep(read.length ? read : ['/']),
        keep(src.length ? src : [rawURL(lastFile || 'nucleus/main.c')]),
      ],
      dir === 'row' ? HALVES : [0.5, 0.5],
    ),
  );
}
$('#layouts').onclick = e =>
  menu(e.currentTarget, [
    ['Text beside source', '', () => sideBySide('row')],
    ['Text above source', '', () => sideBySide('col')],
    ['Everything in one tile', '', () => dock.arrange(keep(dock.all()))],
  ]);
const dock = makeDock($('#dock'), {
  mount,
  title: label,
  kind: group,
  shown(key) {
    const v = views.get(key);
    if (v.sc) v.sc.scrollTop = v.top;
    v.outline?.();
    if (v.dirty) update(v).catch(offline);
  },
  hidden(key) {
    const v = views.get(key);
    v.top = v.sc?.scrollTop || 0;
  },
  closed: key => views.delete(key),
  changed() {
    const k = dock.focus;
    if (k && parse(k).kind === 'file') lastFile = parse(k).path;
    if (location.pathname + location.search !== (k || '/'))
      history.replaceState(null, '', k || '/');
    store.set('layout', JSON.stringify(dock.save()));
    name();
    if (state) drawFiles();
  },
  menu: (into, by) =>
    menu(
      by,
      async q => [
        ...Object.entries(LISTS)
          .filter(([, x]) => x[1].toLowerCase().includes(q))
          .map(([url, x]) => [x[1], '', () => open(url, { into })]),
        ...(q ? await get('/api/find?q=' + encodeURIComponent(q)) : [])
          .slice(0, 8)
          .map(n => [
            n.name,
            `${n.path}:${n.line}`,
            () => open(rawURL(n.path, n.line), { into }),
          ]),
        ...(q ? [...known.files, ...known.old] : [])
          .filter(p => p.toLowerCase().includes(q))
          .slice(0, 20)
          .map(p => [
            p.split('/').pop(),
            p.slice(0, p.lastIndexOf('/') + 1),
            () => open(srcURL(p), { into }),
          ]),
      ],
      'Find a page, a file or a name',
    ),
  empty: () =>
    make(
      'p',
      'page dim',
      'Nothing is open. <a data-in href="/">Show the labs</a>',
    ),
});

Object.assign(people, {
  refresh,
  open,
  viewOf,
  used: () => views.get(dock.focus),
  views: () => [...views.values()].filter(v => dock.shown(v.key)),
});
Object.assign(talk, {
  me: () => me,
  open,
  refresh,
  counts: () => state && bar(),
});
Object.assign(list, {
  state: () => state,
  log: () => log,
  current: () => parse(dock.focus || '/')?.path || lastFile,
  since: () =>
    refresh().then(() => views.forEach(v => v.kind === 'file' && update(v))),
});
Object.assign(reading, { open, viewOf, state: () => state });

(async () => {
  try {
    [known.old, log] = await Promise.all([
      get('/api/old'),
      get('/api/work').then(d => d.log),
      once(),
    ]);
  } catch (x) {
    offline(x);
    setTimeout(() => location.reload(), 4000);
    return;
  }
  const url = here();

  try {
    if (dock.load(JSON.parse(store.get('layout')))) dock.render();
  } catch {}
  open(url, { push: false });
  history.replaceState(null, '', url);
  drawFiles();
  listen();
})();
