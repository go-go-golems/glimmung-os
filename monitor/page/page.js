// page.js — the monitor's page. It asks what tools/glim asks: the state and the
// new part of the log, about twice a second. Everything that comes from the
// machine is put into the page as text, never as HTML.
'use strict';
const $ = id => document.getElementById(id);
const make = (tag, cls, ...inside) => {
  const e = document.createElement(tag);
  if (cls) e.className = cls;
  e.append(...inside);
  return e;
};

/* ---- the key: tools/glim open puts it behind the "#" of the address. That
   part is never sent to a server. ---- */
const KEY = 'glimmung-key';
let key =
  new URLSearchParams(location.hash.slice(1)).get('key') ||
  localStorage.getItem(KEY) ||
  '';
if (location.hash) history.replaceState(null, '', location.pathname);
if (key) localStorage.setItem(KEY, key);

class Refused extends Error {}
class NoKey extends Error {}

async function ask(path, { method = 'GET', body, patience = 4000 } = {}) {
  const answer = await fetch(path, {
    method,
    body,
    headers: { 'Glimmung-Key': key },
    signal: AbortSignal.timeout(patience),
  });
  if (answer.status === 403) throw new NoKey();
  if (!answer.ok) throw new Refused((await answer.text()).trim());
  return answer;
}

/* ---- the sentence at the top ---- */
const count = (n, one, many) => `${n} ${n === 1 ? one : many}`;
const time = ms =>
  ms < 60000
    ? `${(ms / 1000).toFixed(1)} s`
    : `${Math.floor(ms / 60000)} min ${Math.floor(ms / 1000) % 60} s`;
const short = name => name.replace(/ \+ \d+$/, '');

let state = null;
function say(kind, words, name, why = '') {
  document.documentElement.dataset.state = kind;
  const now = [words, ...(name ? [' ', make('code', '', name)] : [])];
  if ($('now').textContent !== words + (name ? ' ' + name : ''))
    $('now').replaceChildren(...now);
  $('why').textContent = why;
  $('why').hidden = !why;
}

function show(s) {
  const same = JSON.stringify([s.boot, s.nucleus]) === show.last;
  show.last = JSON.stringify([s.boot, s.nucleus]);
  state = s;
  const n = s.nucleus,
    h = s.history;
  $('kept').textContent = h.off
    ? `There is none: ${h.off}`
    : h.card.off
      ? 'Only in memory'
      : 'Also on the card';
  $('kept').title = h.off || h.card.off || '';
  $('facts').textContent =
    (n ? `Start ${n.start} of boot ${s.boot}. Build ${n.build}. ` : '') +
    `The machine has been on for ${time(s.milliseconds)}.`;
  if (same) return;
  $('freeze').textContent = n && n.state === 'held' ? 'Continue' : 'Freeze';
  $('freeze').disabled = !n || n.state === 'crashed';
  $('again').disabled = !n;
  const held = n && n.processors.find(p => p.at);
  const silent = n
    ? n.processors.filter(p => p.state === 'does not answer').length
    : 0;
  if (!n) say('silent', 'No nucleus runs', '', 'Send one to start it.');
  else if (n.state === 'crashed')
    say(
      'crashed',
      'The nucleus crashed in',
      short(n.crash.at.name) || n.crash.at.address,
      n.crash.report.split('\n')[0].replace(/^nucleus: /, ''),
    );
  else if (n.state === 'held')
    say(
      'held',
      held ? 'The nucleus is held in' : 'The nucleus is held',
      held && (short(held.at.name) || held.at.address),
      silent
        ? `${count(silent, 'processor does', 'processors do')} not answer.`
        : '',
    );
  else say('running', 'The nucleus is running');
  processors(s);
}

/* ---- processors ---- */
const looks = address => {
  const b = make('button', 'address', address);
  b.type = 'button';
  b.title = 'Show the memory there';
  b.onclick = () => look(address);
  return b;
};
// where the reader of the source runs, on the developer's computer
const READER = 'http://127.0.0.1:8767/name/';
const source = p => {
  if (!p.name) return make('span', '', 'no name');
  const a = make('a', '', p.name);
  a.href = READER + encodeURIComponent(short(p.name));
  a.target = 'glimmung-reader';
  a.rel = 'noreferrer';
  a.title = 'Read the source';
  return a;
};
const way = (at, callers) =>
  make(
    'ol',
    'way',
    ...[at, ...callers].map(p =>
      make('li', '', source(p), looks(p.address)),
    ),
  );
function processors(s) {
  const n = s.nucleus;
  const list = [
    make('li', '', make('b', '', s.monitor.processor), 'runs this monitor'),
  ];
  let first = true;
  for (const p of n ? n.processors : []) {
    const text = make('div', p.state === 'not started' ? 'none' : '', p.state);
    if (p.at) text.append(way(p.at, p.called_from));
    if (first && n.crash) text.append(way(n.crash.at, n.crash.called_from));
    first = false;
    list.push(make('li', '', make('b', '', p.number), text));
  }
  $('processors').replaceChildren(...list);
}

/* ---- the log ---- */
const MOST = 5000;
const ADDRESS = /\bffffffff[89a-f][0-9a-f]{7}\b/;
let from = 0,
  rest = '',
  speaker = '',
  build = '';
const lines = $('lines');
const forget = () => {
  lines.replaceChildren();
  from = 0;
  rest = speaker = build = '';
};

// An address in the log belongs to the build that wrote it. The monitor only
// knows the names of the one that runs.
function explain(address, of) {
  const b = make('button', 'address', address),
    name = make('i', '');
  b.type = 'button';
  b.title = 'What is there?';
  b.onclick = async () => {
    if (!state?.nucleus || state.nucleus.build !== of) {
      name.textContent = ' of another build';
      return;
    }
    const found = await ask('/symbols?at=' + address).then(r => r.json());
    name.textContent = ' ' + (found.name || 'no name');
  };
  return [b, name];
}

function line(text) {
  const [, who = '', what = text] = text.match(/^(\w+): (.*)$/s) || [];
  const e = make('div', 'line'),
    says = make('span', '');
  if (who === 'nucleus' && what.startsWith('build ')) {
    build = what.slice(6);
    e.classList.add('starts');
  }
  if (['loader', 'monitor', 'nucleus'].includes(who)) e.classList.add(who);
  if (/ fault|crashed|does not run|is gone|the stack is full/.test(what))
    e.classList.add('bad');
  for (const part of what.split(/\b(ffffffff[89a-f][0-9a-f]{7})\b/))
    if (who === 'nucleus' && ADDRESS.test(part))
      says.append(...explain(part, build));
    else says.append(part);
  e.append(make('b', '', who === speaker ? '' : who), says);
  if (who) e.title = who;
  speaker = who;
  return e;
}

const wanted = e =>
  e.textContent.toLowerCase().includes($('filter').value.toLowerCase());
const at_end = () =>
  lines.scrollHeight - lines.scrollTop - lines.clientHeight < 40;
const to_end = () => {
  lines.scrollTop = lines.scrollHeight;
  $('newest').hidden = true;
};
function add(text) {
  if (!text) return;
  const follow = at_end(),
    parts = (rest + text).split('\n');
  rest = parts.pop();
  const fresh = parts.filter(p => p.trim()).map(line);
  for (const e of fresh) e.classList.toggle('off', !wanted(e));
  lines.append(...fresh);
  while (lines.childElementCount > MOST) lines.firstChild.remove();
  if (follow) to_end();
  else if (fresh.length) $('newest').hidden = false;
}
lines.onscroll = () => at_end() && ($('newest').hidden = true);
$('newest').onclick = to_end;
$('filter').oninput = () => {
  for (const e of lines.children) e.classList.toggle('off', !wanted(e));
  to_end();
};

/* ---- memory ---- */
let before = null;
async function look(what) {
  if (what) $('at').value = what;
  const word = $('at').value.trim();
  if (!word) return;
  try {
    let address = word,
      name = '';
    if (!/^(0x)?[0-9a-f]+$/i.test(word)) {
      const found = await ask('/symbols?name=' + encodeURIComponent(word));
      address = (await found.json()).address;
      if (address === '0')
        throw new Refused(`The nucleus has nothing called ${word}.`);
    }
    address = address.replace(/^0x/i, '').toLowerCase();
    const found = await ask('/symbols?at=' + address);
    name = (await found.json()).name.replace(/ \+ 0$/, '');
    const answer = await ask(`/memory?at=${address}&n=${$('bytes').value}`);
    dump(address, name, new Uint8Array(await answer.arrayBuffer()));
  } catch (e) {
    if (!(e instanceof Refused)) throw e;
    $('place').textContent = e.message;
    $('place').className = 'wrong';
    $('place').hidden = false;
    $('memory').hidden = true;
    before = null;
  }
}
function dump(address, name, now) {
  const old = before && before.address === address ? before.now : now;
  before = { address, now };
  $('place').textContent = address + (name ? `  ${name}` : '');
  $('place').className = '';
  const start = BigInt('0x' + address),
    out = [];
  for (let row = 0; row < now.length; row += 16) {
    const bytes = [...now.slice(row, row + 16)];
    const low = (start + BigInt(row)).toString(16).padStart(8, '0').slice(-8);
    out.push(make('span', '', low), '  ');
    bytes.forEach((b, i) => {
      const hex = b.toString(16).padStart(2, '0');
      out.push(old[row + i] === b ? hex : make('mark', '', hex), ' ');
    });
    const text = bytes.map(b =>
      b >= 32 && b < 127 ? String.fromCharCode(b) : '.',
    );
    out.push('   '.repeat(16 - bytes.length), ' ', text.join(''), '\n');
  }
  $('memory').replaceChildren(...out);
  $('place').hidden = $('memory').hidden = false;
}
$('look').onsubmit = e => {
  e.preventDefault();
  before = null;
  look().catch(trouble);
};
$('bytes').onchange = () => before && look().catch(trouble);

/* ---- the history: questions in SQL ---- */
const QUESTIONS = {
  Runs:
    'select run, start, why, settings, lost,\n' +
    '  round((ended - started) / 1e6, 1) as ms\n' +
    'from runs order by run desc',
  'What did this run do differently?': 'select * from differences limit 200',
  'Its last events':
    'select seq, round(ns / 1e6, 3) as ms, event, a, b from events\n' +
    'where run = (select max(run) from runs)\norder by seq desc limit 200',
  'Where each run stood':
    'select run, processor, depth, name from places\n' +
    'order by run desc, ns desc, processor, depth limit 100',
  'Memory at this moment':
    'select use, count(*) as frames, count(*) * 4 / 1024 as MiB\n' +
    'from frames group by use order by 2 desc',
};
// A number between -2 GiB and -1 GiB is an address in a kernel's image.
const shown = v =>
  v === null
    ? ''
    : typeof v === 'number' && v >= -(2 ** 31) && v < -(2 ** 30)
      ? (BigInt(v) + (1n << 64n)).toString(16)
      : String(v);
const answered = (text, wrong = false) => {
  $('answered').textContent = text;
  $('answered').className = wrong ? 'wrong' : '';
};
async function question(sql) {
  $('question').value = sql;
  answered('');
  try {
    const answer = await ask('/sql', { method: 'POST', body: sql });
    const { columns, rows, more, held, milliseconds } = await answer.json();
    const row = (tag, values) =>
      make(
        'tr',
        '',
        ...values.map(v =>
          make(tag, typeof v === 'number' ? 'number' : '', shown(v)),
        ),
      );
    $('rows').replaceChildren(
      make('table', '', row('th', columns), ...rows.map(r => row('td', r))),
    );
    // these two are not stored, but read from a nucleus that may go on
    const moving = !held && /\b(processors|frames)\b/i.test(sql);
    answered(
      `${more ? 'The first ' : ''}${count(rows.length, 'row', 'rows')} in ` +
        `${milliseconds} ms.` +
        (moving ? ' The nucleus was running meanwhile.' : ''),
    );
  } catch (e) {
    if (!(e instanceof Refused)) throw e;
    answered(e.message, true);
  }
}
$('questions').append(
  ...Object.entries(QUESTIONS).map(([name, sql]) => {
    const b = make('button', '', name);
    b.type = 'button';
    b.onclick = () => question(sql).catch(trouble);
    return b;
  }),
);
$('ask').onsubmit = e => {
  e.preventDefault();
  question($('question').value).catch(trouble);
};
$('question').onkeydown = e =>
  e.key === 'Enter' && (e.ctrlKey || e.metaKey) && $('ask').requestSubmit();
const turn_to = history => {
  $('history').hidden = !history;
  $('log').hidden = history;
  if (history && !$('question').value) question(QUESTIONS.Runs).catch(trouble);
};
$('to-history').onclick = () => turn_to(true);
$('to-log').onclick = () => turn_to(false);
$('save').onclick = async () => {
  try {
    const answer = await ask('/history.db', { patience: 60000 });
    const a = make('a', '');
    a.href = URL.createObjectURL(await answer.blob());
    a.download = `history-of-boot-${state?.boot}.db`;
    a.click();
    setTimeout(() => URL.revokeObjectURL(a.href), 60000);
  } catch (e) {
    if (e instanceof Refused) answered(e.message, true);
    else trouble(e);
  }
};

/* ---- orders ---- */
const said = (text, wrong = false) => {
  $('said').textContent = text;
  $('said').className = wrong ? 'wrong' : '';
};
async function order(path, done, body) {
  said(body ? 'Sending …' : '');
  $('orders').inert = true;
  try {
    const s = await ask(path, { method: 'POST', body, patience: 30000 });
    if ((s.headers.get('Content-Type') || '').includes('json')) {
      const now = await s.json();
      show(now);
      said(done(now));
    } else said(done());
  } catch (e) {
    if (e instanceof Refused) said(`Refused: ${e.message}.`, true);
    else trouble(e);
  }
  $('orders').inert = false;
}
const start = body =>
  order(
    '/nucleus?set=' + encodeURIComponent($('settings').value.trim()),
    s => `Start ${s.nucleus.start} has begun.`,
    body,
  );
const freeze = () =>
  state?.nucleus?.state === 'held'
    ? order('/continue', () => 'It goes on.')
    : order('/freeze', () => 'Frozen.');
$('freeze').onclick = freeze;
$('again').onclick = () => start();
$('send').onclick = () => $('file').click();
$('file').onchange = () => {
  if ($('file').files[0]) start($('file').files[0]);
  $('file').value = '';
};
// The button asks once more in its own place, and forgets it after a moment.
let sure = 0;
const ask_twice = yes => {
  clearTimeout(sure);
  sure = yes ? setTimeout(ask_twice, 4000, false) : 0;
  $('reset').classList.toggle('sure', yes);
  $('reset').textContent = yes ? 'Yes, restart it' : 'Restart machine';
};
$('reset').onclick = () => {
  if (sure) order('/reset', () => 'The machine restarts.');
  ask_twice(!sure);
};

document.ondragover = e => {
  e.preventDefault();
  document.body.classList.add('over');
};
document.ondragleave = e =>
  e.relatedTarget || document.body.classList.remove('over');
document.ondrop = e => {
  e.preventDefault();
  document.body.classList.remove('over');
  if (e.dataTransfer.files[0] && key) start(e.dataTransfer.files[0]);
};
document.onkeydown = e => {
  if (e.target.closest('input, textarea, select') || e.ctrlKey || e.metaKey)
    return;
  if (e.altKey || $('main').hidden || $('orders').inert) return;
  if (e.key === 'f' && !$('freeze').disabled) freeze();
  if (e.key === 'a' && !$('again').disabled) start();
  if (e.key === '/') {
    e.preventDefault();
    $('filter').focus();
  }
};
$('freeze').title = 'Key: f';
$('again').title = 'Key: a';

/* ---- the loop ---- */
function locked(yes) {
  $('unlock').hidden = !yes;
  $('main').hidden = $('orders').hidden = yes;
  if (yes) {
    say('', 'The monitor is there');
    $('facts').textContent = '';
    show.last = '';
  }
}
let silent_since = 0;
function trouble(e) {
  if (e instanceof NoKey) {
    localStorage.removeItem(KEY);
    key = '';
    locked(true);
    return;
  }
  if (e instanceof Refused) return said(e.message, true);
  silent_since ||= Date.now();
  // one lost answer is no news
  if (Date.now() - silent_since < 1500) return;
  say('silent', 'The monitor does not answer');
  $('facts').textContent =
    `Silent for ${time(Date.now() - silent_since)}. This page keeps asking.`;
  show.last = '';
}
$('unlock').onsubmit = e => {
  e.preventDefault();
  key = $('key').value.trim();
  $('key').value = '';
  if (key) localStorage.setItem(KEY, key);
  locked(!key);
};

let looked = 0;
async function round() {
  const s = await ask('/state').then(r => r.json());
  silent_since = 0;
  // The machine has restarted: its log begins again. The time alone does not
  // say so, the new machine may have been on for longer when we reach it.
  if (state && (s.boot !== state.boot || s.milliseconds < state.milliseconds))
    forget();
  show(s);
  const news = await ask('/log?from=' + from);
  from = +news.headers.get('Glimmung-Next');
  add(await news.text());
  if ($('keep').checked && before && Date.now() - looked > 900) {
    looked = Date.now();
    await look();
  }
}
(async () => {
  locked(!key);
  for (;;) {
    if (key && !document.hidden) await round().catch(trouble);
    await new Promise(go => setTimeout(go, 400));
  }
})();
