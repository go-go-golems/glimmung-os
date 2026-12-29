// pages.js — the pages about the work, as HTML made from what the server sends:
// the labs, tickets, diaries, commits, and the page of a name.
import { manual } from './manuals.js';
import {
  esc,
  nameURL,
  oneLine,
  rawURL,
  rich,
  slug,
  srcURL,
  tag,
  when,
} from './text.js';

const link = (url, inner, cls = '') =>
  tag('a.' + cls, { 'data-in': true, href: url }, inner);
const dim = inner => tag('p.dim', {}, inner);
const small = inner => tag('small', {}, inner);
// for a place that is a link already: a link inside it is not allowed
const noLinks = html => html.replace(/<\/?a\b[^>]*>/g, '');
const plural = (n, one, many = one + 's') =>
  `${n.toLocaleString('en')} ${n === 1 ? one : many}`;
export const added = ([a, r]) =>
  a === '-'
    ? 'binary'
    : [+a && '+' + a, +r && '−' + r].filter(Boolean).join(' ');
const last = p => p.split('/').pop();
const short = (s, n) =>
  s.length > n ? s.slice(0, n).replace(/\s\S*$/, '') + ' …' : s;

// ---- the parts that every page is made of
const page = (cls, ...inner) => tag('div.page.' + cls, {}, inner);
const section = (title, inner, more) =>
  inner?.length
    ? tag('section', {}, tag('h2', {}, title, ' ', more && small(more)), inner)
    : '';
// a line to press: a title, something at its right end, and a text below
const row = (url, title, about, side) =>
  link(
    url,
    [
      tag('b', {}, title),
      side && tag('i', {}, side),
      about && tag('span', {}, about),
    ],
    'row',
  );
const files = list =>
  tag(
    'ul.touched',
    {},
    list.map(([url, path, ...count]) =>
      tag(
        'li',
        {},
        url ? link(url, esc(path)) : esc(path),
        ' ',
        small(added(count)),
      ),
    ),
  );
const todo = t => t.tasks.filter(x => !x.done);
const done = t => t.tasks.length - todo(t).length;
const ticketURL = t => '/ticket/' + encodeURIComponent(t.id);

// ---- the first page
const labCard = l =>
  tag(
    'li',
    {},
    link('/lab/' + l.slug, [
      tag('b.n', {}, l.n),
      tag(
        'div',
        {},
        tag('h3', {}, esc(l.title)),
        tag('p', {}, noLinks(oneLine(short(l.about, 230)))),
        small([
          plural(Math.max(1, Math.round(l.words / 200)), 'minute') + ' to read',
          !l.tag && ' · being written',
        ]),
      ),
    ]),
  );
export function homeHTML(d) {
  const open = d.tickets.flatMap(t =>
    todo(t).map(x =>
      tag('li', {}, oneLine(x.text), ' ', link(ticketURL(t), esc(t.id), 'dim')),
    ),
  );
  const labs = d.labs.length
    ? tag('ol.labs', {}, d.labs.map(labCard))
    : dim('The first lab is being written. It will appear here by itself.');
  const commits = [
    link('/commits', 'all'),
    d.dirty && ` · ${plural(d.dirty, 'file')} not committed`,
  ];
  return page(
    '',
    tag(
      'header.lead',
      {},
      tag('h1', {}, 'Glimmung OS, lab by lab'),
      tag(
        'p',
        {},
        'Each lab adds one ability to an operating system that begins as an ',
        'empty folder. The text is on one side, the source it talks about on ',
        'the other.',
      ),
      tag(
        'p',
        {},
        link('/doc/handbook/README.md', 'How to work with the labs'),
      ),
    ),
    labs,
    tag(
      'div.two',
      {},
      section('Reports', d.reports.map(reportRow)),
      section('Open tasks', open.length && [tag('ul.todo', {}, open)]),
      section(
        'Newest diary entries',
        entries(d.tickets).slice(0, 6).map(stepRow),
        link('/diary', 'all'),
      ),
      section('Tickets', d.tickets.map(ticketRow)),
      section('Commits', d.log.slice(0, 8).map(commitRow(d)), commits),
    ),
  );
}

// ---- the end of a lab: the files it changed, and the way on
export function labEndHTML(f, labs) {
  const i = labs.findIndex(l => l.path === f.path),
    near = (l, say) =>
      l
        ? link('/lab/' + l.slug, [small(say), `${l.n}. ${esc(l.title)}`])
        : tag('span'),
    list = fs =>
      files(fs.map(([p, ...n]) => [srcURL(p, 0, 0, f.tag), p, ...n]));
  const beside = () => [
    tag(
      'summary',
      {},
      plural(f.beside.length, 'other file'),
      ': documents and tools for reading',
    ),
    list(f.beside),
  ];
  return [
    f.tag
      ? section(
          i ? 'What this lab changed' : 'The files of this lab',
          [list(f.files), f.beside.length && tag('details', {}, beside())],
          `as they are in ${esc(f.tag)}`,
        )
      : dim(
          'This lab is still being written, so its links lead to the newest ' +
            'source.',
        ),
    tag(
      'nav.near',
      {},
      near(labs[i - 1], '‹ Before'),
      near(labs[i + 1], 'Next ›'),
    ),
  ].join('');
}

// ---- reports
const reportRow = r =>
  row(
    srcURL(r.path),
    esc(r.title),
    noLinks(oneLine(short(r.about, 230))),
    [esc(r.date), ` · ${plural(Math.round(r.words / 200), 'minute')} to read`],
  );
export const reportsHTML = d =>
  page(
    '',
    tag('h1', {}, 'Reports'),
    tag(
      'p.lead',
      {},
      'What the work has shown, told from the end: what we believed, what ',
      'corrected it, and what we would do again. The originals are in the ',
      'Obsidian vault.',
    ),
    d.reports.map(reportRow),
  );

// ---- tickets
const ticketRow = t =>
  row(ticketURL(t), esc(t.title), [
    esc(`${t.id} · ${t.status}`),
    ` · ${done(t)} of ${plural(t.tasks.length, 'task')} done`,
  ]);
export const ticketsHTML = d =>
  page('', tag('h1', {}, 'Tickets'), d.tickets.map(ticketRow));
const docRow = x =>
  row(
    srcURL(x.path),
    esc(x.title),
    noLinks(oneLine(x.about || '')),
    x.words && plural(x.words, 'word'),
  );
export function ticketHTML(d, id) {
  const t = d.tickets.find(t => t.id === id);
  if (!t) throw new Error('There is no such ticket.');
  const tasks = [...todo(t), ...t.tasks.filter(x => x.done)].map(x =>
    tag(x.done ? 'li.done' : 'li', {}, oneLine(x.text)),
  );
  const related = Object.entries(t.related).map(([p, note]) =>
    row(srcURL(p), esc(last(p)), esc(note)),
  );
  return page(
    '',
    tag('p.eyebrow', {}, esc(`${t.id} · ${t.status}`)),
    tag('h1', {}, esc(t.title)),
    t.about && tag('p.lead', {}, oneLine(t.about)),
    section('Documents', t.docs.map(docRow)),
    tag(
      'div.two',
      {},
      section(
        'Tasks',
        tasks.length && [tag('ul.todo', {}, tasks)],
        `${done(t)} of ${tasks.length} done`,
      ),
      section('Diary', t.steps.map(stepRow).reverse()),
      section('Results and sources', t.sources.map(docRow)),
      section(
        'Scripts',
        t.scripts.map(x =>
          row(rawURL(x.path), esc(last(x.path)), esc(x.about)),
        ),
      ),
      section('Files it is about', related),
    ),
  );
}

// ---- the diaries of all tickets, the newest entry of each ticket first
const entries = ts =>
  ts.flatMap(t => [...t.steps].reverse().map(s => ({ ...s, ticket: t })));
const stepRow = s =>
  row(
    srcURL(s.path, s.line),
    `${s.n}. ${esc(s.title)}`,
    noLinks(oneLine(short(s.about, 190))),
    s.ticket && esc(s.ticket.id),
  );
export const diaryHTML = d =>
  page(
    '',
    tag('h1', {}, 'Diary'),
    tag('p.lead', {}, 'What was tried, what failed and what was decided.'),
    d.tickets.map(t =>
      section(
        link(ticketURL(t), esc(t.id)),
        t.steps.map(stepRow).reverse(),
        esc(t.title),
      ),
    ),
  );

// ---- commits
const commitRow = d => c =>
  row('/commit/' + c.id, esc(c.subject), '', [
    esc(when(+c.ts)),
    d.ahead.includes(c.id) && ' · not pushed',
  ]);
export const commitsHTML = d =>
  page('', tag('h1', {}, 'Commits'), d.log.map(commitRow(d)));
const LINE = { '+': 'span.add', '-': 'span.del', '@': 'span.at' };
export function commitHTML(c) {
  const diff = c.diff
    .split('\n')
    .filter(l => !/^(index |--- |\+\+\+ |new file|deleted file)/.test(l))
    .map(l => {
      const f = /^diff --git a\/(.*) b\/\1$/.exec(l);
      return f
        ? tag('b', {}, esc(f[1]))
        : tag(LINE[l[0]] || 'span', {}, esc(l) || ' ');
    });
  const text = (c.body || '').replace(/^Co-Authored-By:.*$/gm, '').trim();
  return page(
    '',
    tag('p.eyebrow', {}, esc(`${c.id} · ${c.when.slice(0, 16)}`)),
    tag('h1', {}, esc(c.subject)),
    tag('div.prose', {}, rich(text)),
    section(plural(c.files.length, 'file'), [
      files(c.files.map(([p, a, r, here]) => [here && srcURL(p), p, a, r])),
    ]),
    section('Changes', [
      tag('pre.diff', {}, diff),
      c.cut && dim('The rest is too long to show here.'),
    ]),
  );
}

// ---- a name: what it is, who uses it, who explains it
const count = n => (n > 1 ? ' ' + small('×' + n) : '');
const nameA = (n, at, times) =>
  tag(
    'span',
    {},
    tag(
      'a.nm',
      {
        'data-id': n.id,
        'data-at': at,
        href: srcURL(n.path, n.line, 0, at),
      },
      esc(n.name),
    ),
    count(times),
  );
function byFile(uses) {
  const out = new Map();
  for (const u of uses) out.set(u[0], [...(out.get(u[0]) || []), u]);
  return [...out];
}
// all: the page of the name; otherwise the card beside a word
// the card of a register or an instruction
export function manualHTML(name) {
  const { url, what, from } = manual(name);
  return (
    tag('h3', {}, esc(name)) +
    tag('p', {}, esc(what)) +
    tag(
      'p',
      {},
      tag('a', { href: url, target: '_blank', rel: 'noopener noreferrer' }, from),
    )
  );
}
export function nameHTML(n, all) {
  const at = n.at,
    here = (p, l, text) => link(srcURL(p, l, 0, at), text),
    title = all ? esc(n.name) : link(nameURL(n, at), esc(n.name)),
    uses = byFile(n.uses);
  // one line of the list; the card shows only the first few
  const part = (title, list, most) => {
    const some = all ? list : list.slice(0, most),
      more = list.length - some.length;
    return (
      list.length > 0 && [
        tag('dt', {}, title),
        tag(
          'dd',
          {},
          some.join(' '),
          more > 0 && ' ' + link(nameURL(n, at), `and ${more} more`, 'dim'),
        ),
      ]
    );
  };
  const defined = [
    here(n.path, n.line, esc(`${n.path}:${n.line}`)),
    ...n.also.map(([p, l]) =>
      tag(
        'span',
        {},
        tag('span.dim', {}, 'declared in '),
        here(p, l, esc(`${last(p)}:${l}`)),
      ),
    ),
  ];
  const explained = n.mentions.map(([p, title, ls]) =>
    [
      link(srcURL(p, ls[0]), esc(title)),
      ...(all ? ls.slice(1, 12) : []).map(l => link(srcURL(p, l), l, 'dim')),
    ].join(' '),
  );
  const list = tag(
    'dl',
    {},
    part('Defined in', defined, 3),
    part(
      'Called by',
      n.callers.map(([c, ls]) => nameA(c, at, ls.length)),
      8,
    ),
    part(
      'Calls',
      n.calls.map(c => nameA(c, at)),
      10,
    ),
    !all &&
      part(
        'Used in',
        uses.map(([p, us]) =>
          here(p, us[0][1], esc(last(p)) + count(us.length)),
        ),
        6,
      ),
    part('Explained in', explained, 4),
  );
  const table = ([p, us]) => [
    tag('h4', {}, here(p, us[0][1], esc(p))),
    tag(
      'table.uses',
      {},
      us.map(([, l, text, , by]) =>
        tag(
          'tr',
          {},
          tag('td', {}, here(p, l, l)),
          tag('td', {}, tag('code', {}, esc(text))),
          tag('td', {}, by && esc(by) + '()'),
        ),
      ),
    ),
  ];
  const parts = [
    tag('span.what', {}, esc(n.kind), n.of && ' of ' + esc(n.of)),
    tag('h3', {}, title),
    n.comments.map(([text]) => tag('div.note', {}, rich(text))),
    tag('pre.code-of', {}, esc(n.code)),
    list,
    n.how === 'text' && dim('Found by searching the text, without a compiler.'),
  ];
  if (!all) return tag('div', {}, parts);
  const places = plural(n.uses.length, 'place');
  return page('name', parts, section('Every use', uses.map(table), places));
}

// ---- beside a file or a document
export const fileSideHTML = f =>
  [
    f.mentions.length > 0 && tag('h3', {}, 'Explained in'),
    ...f.mentions.map(([p, title, ls]) => link(srcURL(p, ls[0]), esc(title))),
    f.outline?.length > 0 && tag('h3', {}, 'Defined here'),
    ...(f.outline || []).map(n =>
      link(rawURL(f.path, n.line, 0, f.at), esc(n.name), 'fn.' + n.kind),
    ),
  ]
    .filter(Boolean)
    .join('');
export const docSideHTML = (f, heads) =>
  tag('h3', {}, 'In this text') +
  heads
    .map(h =>
      link(
        srcURL(f.path) + '#' + slug(h.text),
        noLinks(oneLine(h.text)),
        h.kind,
      ),
    )
    .join('');
