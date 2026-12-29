// files.js — the list at the left: labs, reports, source, tickets, devloop and
// what changed, and the field that finds a file or a name.
import { added } from './pages.js';
import { $, $$, get, store } from './dom.js';
import { OLD, esc, known, rawURL, srcURL, tag } from './text.js';

// app.js puts these in: state(), current() is the path of the view in use,
// log() the newest commits, since(commit) when another one is chosen
export const app = {};
export const base = () => store.get('base') || 'HEAD';

// The sections of texts for a reader, in this order: a name, which files, and for
// which processor, if it is only one.
// To add a document, put it into the folder. To add a section, add a line.
const TEXTS = [
  ['Labs', /^handbook\/[^/]+\.md$/],
  ['Additional documents', /^handbook\/additional-documents\/.+\.md$/],
  ['Labs on Arm', /^handbook\/aarch64\/.+\.md$/, 'arm'],
  ['Reports', /^reports\/[^/]+\.md$/],
];
const FIRST = ['boot', 'arch', 'nucleus', 'monitor', 'lib', 'user', 'services'];
const opened = new Set(
  JSON.parse(store.get('folders') || '["boot/","nucleus/"]'),
);
// the sections that are open. The one with the file in view opens by itself
const parts = new Set(JSON.parse(store.get('parts') || '["Labs"]'));
let drawn = '',
  was = '', // the file that was in view when we drew last
  found = []; // names that contain what is typed

// ---- one file, one folder
function file(p, text) {
  const s = app.state(),
    [open, waiting] = s.threads[p] || [];
  return tag(
    'a',
    {
      'data-in': true,
      href: srcURL(p),
      title: p,
      'aria-current': p === app.current() && 'page',
    },
    tag('span', {}, esc(text)),
    open > 0 &&
      tag(waiting ? 'small.wait' : 'small', { title: 'comments' }, `${open} ✎`),
    s.changed[p] && tag('small.good', {}, added(s.changed[p])),
  );
}
// its contents are made when it is opened: devloop has 2,000 files
function folder(pre, paths, text) {
  const on = opened.has(pre) || app.current().startsWith(pre),
    inner = new Map(),
    own = [];
  for (const p of on ? paths : []) {
    const i = p.indexOf('/', pre.length),
      d = p.slice(0, i + 1);
    if (i < 0) own.push(file(p, p.slice(pre.length)));
    else inner.set(d, [...(inner.get(d) || []), p]);
  }
  return tag(
    'details',
    { 'data-d': pre, open: on },
    tag('summary', {}, esc(text)),
    [...inner].map(([d, ps]) => folder(d, ps, d.slice(pre.length, -1))),
    own,
  );
}
// a ticket's path without its date and title
const short = p => p.replace(/^ttmp\/[\d/]+\/([^/]+?)--[^/]*/, '$1');
// 'handbook/01-initial-boot.md' is '1  initial boot'
const labName = p =>
  p
    .split('/')
    .pop()
    .replace(/\.md$/, '')
    .replace(/^0?(\d+)-/, '$1  ')
    .replaceAll('-', ' ')
    .replace(/^README$/, 'overview');

// ---- what the list says
const title = text => tag('h3', {}, text);
// contents are a function: they are made only for a section that is open
const part = (name, contents, only) =>
  tag(
    'details.part' + (only ? '.only-' + only : ''),
    { 'data-part': name, open: parts.has(name) },
    tag('summary', {}, tag('h3', {}, name)),
    parts.has(name) && contents(),
  );
function sectionOf(p) {
  if (!p) return '';
  const text = TEXTS.find(([, which]) => which.test(p));
  if (text) return text[0];
  if (p.startsWith(OLD)) return 'The earlier project';
  return p.startsWith('ttmp/') ? 'Tickets' : 'Source';
}
const nothing = text => tag('p.dim', {}, text);
function everything() {
  const { files, changed, tags } = app.state(),
    within = d => files.filter(p => p.startsWith(d)),
    tops = new Set(
      files.filter(p => p.includes('/')).map(p => p.split('/')[0]),
    );
  tops.delete('handbook');
  tops.delete('reports');
  tops.delete('ttmp');
  const source = [
    ...FIRST.filter(d => tops.delete(d)),
    ...tops, // what is left
  ];
  const tickets = new Set(
    within('ttmp/')
      .map(p => /^ttmp\/\d+\/\d+\/\d+\/[^/]+\//.exec(p)?.[0])
      .filter(Boolean),
  );
  const since = [
    ['HEAD', 'the last commit'],
    ...tags.map(t => [t, `the end of lab ${+t.slice(4)}`]).reverse(),
    ...app
      .log()
      .slice(1)
      .map(c => [c.id, `${c.id} ${c.subject}`]),
  ].map(([id, text]) =>
    tag('option', { value: id, selected: id === base() }, esc(text)),
  );
  const news = Object.keys(changed).sort();
  return [
    TEXTS.map(([name, which, only]) =>
      part(name, () => {
        const some = files.filter(p => which.test(p)),
          first = p => p.endsWith('/README.md');
        some.sort((a, b) => first(b) - first(a));
        return some.length
          ? some.map(p => file(p, labName(p)))
          : nothing(
              'Nothing yet. Files in handbook/additional-documents/ appear here.',
            );
      }, only),
    ),
    part('Source', () => [
      source.map(d => folder(d + '/', within(d + '/'), d)),
      files.filter(p => !p.includes('/')).map(p => file(p, p)),
    ]),
    part('Tickets', () =>
      [...tickets]
        .reverse()
        .map(d => folder(d, within(d), short(d).slice(0, -1))),
    ),
    known.old.length > 0 &&
      part('The earlier project', () => folder(OLD, known.old, 'devloop')),
    part('Changed', () => [
      tag(
        'select.btn',
        { id: 'base', 'aria-label': 'Show changes since' },
        since,
      ),
      news.length > 25 && !opened.has('changed')
        ? tag(
            'details',
            { 'data-d': 'changed' },
            tag('summary', {}, news.length + ' files'),
          )
        : news.map(p => file(p, short(p))),
      !news.length && nothing('Nothing.'),
    ]),
  ];
}
function matching(q) {
  const some = [...known.files, ...known.old].filter(p =>
    p.toLowerCase().includes(q),
  );
  const where = p => (p.startsWith(OLD) ? 'devloop' : p.split('/').pop());
  return [
    found.length > 0 && title('Names'),
    found
      .slice(0, 14)
      .map(n =>
        tag(
          'a.fn',
          { 'data-in': true, href: rawURL(n.path, n.line) },
          tag('span', {}, esc(n.name)),
          tag('small', {}, esc(where(n.path))),
        ),
      ),
    title('Files'),
    some.slice(0, 80).map(p => file(p, short(p))),
    !some.length && nothing('No file has that name.'),
  ];
}
export function drawFiles() {
  // only when another file comes into view, so that a section can be closed
  if (app.current() !== was) parts.add(sectionOf((was = app.current())));
  const q = $('#filter').value.trim().toLowerCase(),
    { files, changed, threads, tags } = app.state(),
    key = JSON.stringify([
      [q, app.current(), files, changed, threads, tags, found, base()],
      [known.old.length, app.log().length, ...opened, ...parts],
    ]);
  if (key === drawn) return;
  drawn = key;
  $('#tree').innerHTML = tag('div', {}, q ? matching(q) : everything());
  for (const d of $$('#tree details.part'))
    d.ontoggle = () => {
      if (d.open === parts.has(d.dataset.part)) return;
      parts[d.open ? 'add' : 'delete'](d.dataset.part);
      store.set('parts', JSON.stringify([...parts]));
      drawFiles();
    };
  for (const d of $$('#tree details:not(.part)'))
    d.ontoggle = () => {
      if (d.open === opened.has(d.dataset.d)) return;
      opened[d.open ? 'add' : 'delete'](d.dataset.d);
      store.set('folders', JSON.stringify([...opened]));
      if (d.open) drawFiles();
    };
  if ($('#base'))
    $('#base').onchange = e => {
      store.set('base', e.target.value);
      app.since();
    };
}

// ---- finding, and showing the list at all
$('#filter').oninput = async e => {
  const q = e.target.value.trim();
  drawFiles();
  const some =
    q.length > 1 && (await get('/api/find?q=' + encodeURIComponent(q)));
  if (q !== e.target.value.trim()) return;
  found = some || [];
  drawFiles();
};
$('#filter').onkeydown = e => {
  if (e.key === 'Enter') $('#tree a')?.click();
  if (e.key !== 'Escape') return;
  e.target.value = '';
  e.target.oninput(e);
  e.target.blur();
};
export function showFiles(on) {
  document.body.classList.toggle('nofiles', !on);
  $('#menu').setAttribute('aria-pressed', on);
  if (innerWidth >= 800) store.set('nofiles', on ? '' : '1');
}
$('#menu').onclick = () =>
  showFiles(document.body.classList.contains('nofiles'));
document.addEventListener('keydown', e => {
  if (e.key !== '/' || e.target.closest('input, textarea, select')) return;
  e.preventDefault();
  showFiles(true);
  $('#filter').focus();
});
showFiles(innerWidth >= 800 && store.get('nofiles') !== '1');
