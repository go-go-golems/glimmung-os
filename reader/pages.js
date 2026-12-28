// pages.js — the pages about the work, as HTML made from what the server sends:
// the labs, tickets, diaries, commits, and the page of a name.
import {
  esc,
  nameURL,
  oneLine,
  rawURL,
  rich,
  slug,
  srcURL,
  when,
} from './text.js';

const link = (url, inner, cls = '') =>
  `<a data-in${cls ? ` class="${cls}"` : ''} href="${esc(url)}">${inner}</a>`;
export const plural = (n, one, many = one + 's') =>
  `${n.toLocaleString('en')} ${n === 1 ? one : many}`;
export const added = ([a, r]) =>
  a === '-' ? 'binary' : [+a && '+' + a, +r && '−' + r].filter(Boolean).join(' ');
const last = p => p.split('/').pop();
const row = (url, title, about = '', side = '') =>
  link(
    url,
    `<b>${title}</b>${side ? `<i>${side}</i>` : ''}${about ? `<span>${about}</span>` : ''}`,
    'row',
  );
const rows = list => `<div class="rows">${list.join('')}</div>`;
const section = (title, inner, more = '') =>
  inner
    ? `<section><h2>${title}${more ? ` <small>${more}</small>` : ''}</h2>${inner}</section>`
    : '';
const page = (inner, cls = '') => `<div class="page ${cls}">${inner}</div>`;
const todo = t => t.tasks.filter(x => !x.done);
const ticketURL = t => '/ticket/' + encodeURIComponent(t.id);
const short = (s, n) => (s.length > n ? s.slice(0, n).replace(/\s\S*$/, '') + ' …' : s);

// ---- the first page
export function homeHTML(d) {
  const open = d.tickets.flatMap(t => todo(t).map(x => [t, x]));
  const labs = d.labs
    .map(
      l =>
        `<li>${link(
          '/lab/' + l.slug,
          `<b class="n">${l.n}</b><div><h3>${esc(l.title)}</h3><p>${oneLine(short(l.about, 230)).replace(/<\/?a[^>]*>/g, '')}</p><small>${plural(Math.max(1, Math.round(l.words / 200)), 'minute')} to read${l.tag ? '' : ' · being written'}</small></div>`,
        )}</li>`,
    )
    .join('');
  return page(
    `<header class="lead"><h1>Glimmung OS, lab by lab</h1>
<p>Each lab adds one ability to an operating system that begins as an empty folder. The text is on one side, the source it talks about on the other.</p>
<p>${link('/doc/handbook/README.md', 'How to work through the labs')}</p></header>
${labs ? `<ol class="labs">${labs}</ol>` : '<p class="dim">The first lab is being written. It will appear here by itself.</p>'}
<div class="two">
${section('Open tasks', open.length ? `<ul class="todo">${open.map(([t, x]) => `<li>${oneLine(x.text)} ${link(ticketURL(t), esc(t.id), 'dim')}</li>`).join('')}</ul>` : '')}
${section('Newest diary entries', rows(entries(d.tickets).slice(0, 6).map(stepRow)), link('/diary', 'all'))}
${section('Tickets', rows(d.tickets.map(ticketRow)))}
${section('Commits', commitRows(d.log.slice(0, 8), d.ahead), link('/commits', 'all') + (d.dirty ? ` · ${plural(d.dirty, 'file')} not committed` : ''))}
</div>`,
  );
}

// ---- the end of a lab: the files it changed, and the way on
export function labEndHTML(f, labs) {
  const i = labs.findIndex(l => l.path === f.path),
    near = (l, say) =>
      l ? link('/lab/' + l.slug, `<small>${say}</small>${l.n}. ${esc(l.title)}`) : '<span></span>',
    list = fs =>
      `<ul class="touched">${fs
        .map(
          ([p, a, r]) =>
            `<li>${link(srcURL(p, 0, 0, f.tag), esc(p))} <small>${added([a, r])}</small></li>`,
        )
        .join('')}</ul>`,
    first = i === 0;
  const files = f.tag
    ? section(
        first ? 'The files of this lab' : 'What this lab changed',
        list(f.files) +
          (f.beside.length
            ? `<details><summary>${plural(f.beside.length, 'other file')}: documents and tools for reading</summary>${list(f.beside)}</details>`
            : ''),
        `as they are in ${esc(f.tag)}`,
      )
    : '<p class="dim">This lab is still being written, so its links lead to the newest source.</p>';
  return `${files}<nav class="near">${near(labs[i - 1], '‹ Before')}${near(labs[i + 1], 'Next ›')}</nav>`;
}

// ---- tickets
const ticketRow = t =>
  row(
    ticketURL(t),
    esc(t.title),
    `${esc(t.id)} · ${esc(t.status)} · ${t.tasks.length - todo(t).length} of ${plural(t.tasks.length, 'task')} done`,
  );
export const ticketsHTML = d =>
  page('<h1>Tickets</h1>' + rows(d.tickets.map(ticketRow)));
export function ticketHTML(d, id) {
  const t = d.tickets.find(t => t.id === id);
  if (!t) throw new Error('There is no such ticket.');
  const doc = x =>
      row(srcURL(x.path), esc(x.title), oneLine(x.about), x.words ? plural(x.words, 'word') : ''),
    tasks = [...todo(t), ...t.tasks.filter(x => x.done)];
  return page(`<p class="eyebrow">${esc(t.id)} · ${esc(t.status)}</p>
<h1>${esc(t.title)}</h1>${t.about ? `<p class="lead">${oneLine(t.about)}</p>` : ''}
${section('Documents', rows(t.docs.map(doc)))}
<div class="two">
${section('Tasks', tasks.length ? `<ul class="todo">${tasks.map(x => `<li${x.done ? ' class="done"' : ''}>${oneLine(x.text)}</li>`).join('')}</ul>` : '', `${tasks.length - todo(t).length} of ${tasks.length} done`)}
${section('Diary', t.steps.length ? rows(t.steps.map(stepRow).reverse()) : '')}
${section('Results and sources', t.sources.length ? rows(t.sources.map(doc)) : '')}
${section('Scripts', t.scripts.length ? rows(t.scripts.map(x => row(rawURL(x.path), esc(last(x.path)), esc(x.about)))) : '')}
${section('Files it is about', Object.keys(t.related).length ? rows(Object.entries(t.related).map(([p, note]) => row(srcURL(p), esc(last(p)), esc(note)))) : '')}
</div>`);
}

// ---- the diaries of all tickets, the newest entry of each ticket first
const entries = ts =>
  ts.flatMap(t => [...t.steps].reverse().map(s => ({ ...s, ticket: t })));
const stepRow = s =>
  row(
    srcURL(s.path, s.line),
    `${s.n}. ${esc(s.title)}`,
    oneLine(short(s.about, 190)).replace(/<\/?a[^>]*>/g, ''),
    s.ticket ? esc(s.ticket.id) : '',
  );
export const diaryHTML = d =>
  page(
    '<h1>Diary</h1><p class="lead">What was tried, what failed and what was decided, step by step.</p>' +
      d.tickets
        .filter(t => t.steps.length)
        .map(t =>
          section(link(ticketURL(t), esc(t.id)), rows([...t.steps].reverse().map(stepRow)), esc(t.title)),
        )
        .join(''),
  );

// ---- commits
const commitRows = (log, ahead) =>
  rows(
    log.map(c =>
      row('/commit/' + c.id, esc(c.subject), '', esc(when(+c.ts)) + (ahead.includes(c.id) ? ' · not pushed' : '')),
    ),
  );
export const commitsHTML = d =>
  page('<h1>Commits</h1>' + commitRows(d.log, d.ahead));
export function commitHTML(c) {
  const files = c.files
    .map(
      ([p, a, r, here]) =>
        `<li>${here ? link(srcURL(p), esc(p)) : esc(p)} <small>${added([a, r])}</small></li>`,
    )
    .join('');
  const diff = c.diff
    .split('\n')
    .filter(l => !/^(index |--- |\+\+\+ |new file|deleted file)/.test(l))
    .map(l => {
      const f = /^diff --git a\/(.*) b\/\1$/.exec(l);
      if (f) return `<b>${esc(f[1])}</b>`;
      const cls = { '+': 'add', '-': 'del', '@': 'at' }[l[0]] || '';
      return `<span class="${cls}">${esc(l) || ' '}</span>`;
    })
    .join('');
  const text = (c.body || '').replace(/^Co-Authored-By:.*$/gm, '').trim();
  return page(`<p class="eyebrow">${esc(c.id)} · ${esc(c.when.slice(0, 16))}</p>
<h1>${esc(c.subject)}</h1><div class="prose">${rich(text)}</div>
${section(plural(c.files.length, 'file'), `<ul class="touched">${files}</ul>`)}
${section('Changes', `<pre class="diff">${diff}</pre>${c.cut ? '<p class="dim">The rest is too long to show here.</p>' : ''}`)}`);
}

// ---- a name: what it is, who uses it, who explains it
const WHAT = {
  function: 'function',
  type: 'type',
  macro: 'macro',
  constant: 'constant',
  variable: 'variable',
  member: 'member',
  parameter: 'parameter',
  local: 'local variable',
  label: 'label',
};
const spot = (p, l) => `${last(p)}:${l}`;
const nameA = (n, at, more = '') =>
  `<span><a class="nm" data-id="${esc(n.id)}" data-at="${esc(at)}" href="${esc(srcURL(n.path, n.line, 0, at))}">${esc(n.name)}</a>${more}</span>`;
// all: the page of the name; otherwise the card beside a word
export function nameHTML(n, all) {
  const at = n.at,
    here = (p, l, text) => link(srcURL(p, l, 0, at), text || esc(spot(p, l))),
    part = (title, list, most) => {
      if (!list.length) return '';
      const some = all ? list : list.slice(0, most),
        more = list.length - some.length;
      return `<dt>${title}</dt><dd>${some.join(' ')}${more ? ` ${link(nameURL(n, at), `and ${more} more`, 'dim')}` : ''}</dd>`;
    };
  const doc = ([p, title, ls]) =>
    link(srcURL(p, ls[0]), esc(title)) +
    (all && ls.length > 1
      ? ls.slice(1, 12).map(l => ' ' + link(srcURL(p, l), l, 'dim')).join('')
      : '');
  const where = `${WHAT[n.kind] || n.kind}${n.of ? ` of ${esc(n.of)}` : ''}`,
    title = `<span class="what">${where}</span><h3>${all ? esc(n.name) : link(nameURL(n, at), esc(n.name))}</h3>`;
  const list = `<dl>
${part('Defined in', [here(n.path, n.line, esc(`${n.path}:${n.line}`)), ...n.also.map(([p, l]) => `<span class="dim">declared in</span> ${here(p, l)}`)], 3)}
${part('Called by', n.callers.map(([c, ls]) => nameA(c, at, ls.length > 1 ? ` <small>×${ls.length}</small>` : '')), 8)}
${part('Calls', n.calls.map(c => nameA(c, at)), 10)}
${all ? '' : part('Used in', byFile(n.uses).map(([p, us]) => here(p, us[0][1], `${esc(last(p))} <small>×${us.length}</small>`)), 6)}
${part('Explained in', n.mentions.map(doc), 4)}
</dl>`;
  const comments = n.comments
      .map(([t]) => `<p class="note">${rich(t).replace(/^<p>|<\/p>$/g, '').replace(/<\/p><p>/g, '<br><br>')}</p>`)
      .join(''),
    code = `<pre class="code-of">${esc(n.code)}</pre>`,
    text =
      n.how === 'text'
        ? '<p class="dim">Found by searching the text, without a compiler.</p>'
        : '';
  if (!all) return title + comments + code + list + text;
  const uses = byFile(n.uses)
    .map(
      ([p, us]) =>
        `<h4>${here(p, us[0][1], esc(p))}</h4><table class="uses">${us
          .map(
            ([, l, s, how, by]) =>
              `<tr><td>${here(p, l, l)}</td><td><code>${esc(s)}</code></td><td>${by ? esc(by) + '()' : ''}</td></tr>`,
          )
          .join('')}</table>`,
    )
    .join('');
  return page(
    `${title}${comments}${code}${list}${text}${section('Every use', uses, plural(n.uses.length, 'place'))}`,
    'name',
  );
}
function byFile(uses) {
  const out = new Map();
  for (const u of uses) out.set(u[0], [...(out.get(u[0]) || []), u]);
  return [...out];
}

// ---- beside a file or a document
export function fileSideHTML(f) {
  const doc = ([p, title, ls]) => link(srcURL(p, ls[0]), esc(title));
  return (
    (f.mentions.length
      ? '<h3>Explained in</h3>' + f.mentions.map(doc).join('')
      : '') +
    (f.outline?.length
      ? '<h3>Defined here</h3>' +
        f.outline
          .map(n => link(rawURL(f.path, n.line, 0, f.at), esc(n.name), 'fn ' + n.kind))
          .join('')
      : '')
  );
}
export const docSideHTML = (f, heads) =>
  '<h3>In this text</h3>' +
  heads
    .map(h =>
      link(srcURL(f.path) + '#' + slug(h.text), oneLine(h.text).replace(/<[^>]+>/g, ''), h.kind),
    )
    .join('');
