// threads.js — comments with their answers, and notes to oneself: how one looks,
// how it is written, and which answers have been read.
import { $, $$, button, make, post, store, toast } from './dom.js';
import { esc, rich, srcURL, when } from './text.js';

// app.js puts these in: open(url), refresh(), counts()
export const app = {};

// ---- answers that have been read, kept in the browser
const seen = new Set(JSON.parse(store.get('seen') || '[]'));
export const isNew = id => !seen.has(id);
export function saw(ids) {
  const some = ids.filter(isNew);
  if (!some.length) return;
  some.forEach(i => seen.add(i));
  store.set('seen', JSON.stringify([...seen]));
  app.counts();
}
// an answer is read once it has been on the screen, in a window that is shown
const eye = new IntersectionObserver(es => {
  if (document.hidden) return;
  const now = es.filter(e => e.isIntersecting).map(e => e.target);
  now.forEach(e => eye.unobserve(e));
  saw(now.map(e => e.dataset.u));
});

// ---- one thread
const claude = m => m.author === 'claude';
const place = t => t.path.split('/').pop() + (t.line ? ':' + t.line : '');
export const threadURL = t =>
  t.url ||
  (t.path ? srcURL(t.path) : t.kind === 'note' ? '/notes' : '/comments') +
    '#t-' +
    t.id;
const onWords = s =>
  `<div class="was"><b>On these words:</b>${esc(s.length > 600 ? s.slice(0, 600) + ' …' : s)}</div>`;
const top = (t, where, text) =>
  (where && (t.path || t.url)
    ? `<a class="where" data-in href="${esc(threadURL(t))}">${esc(text)}</a>`
    : '') +
  (t.exact === false
    ? `<div class="was"><b>These lines have changed since. They were:</b>${esc(t.quote.join('\n'))}</div>`
    : '') +
  (t.sel ? onWords(t.sel) : '');

// where: say which file it is on, for a list of threads
export function threadEl(t, where) {
  const e = make(t.resolved ? 'details' : 'section');
  e.dataset.id = t.id;
  if (t.resolved) e.append(document.createElement('summary'));
  e.append(make('div', 'said'));
  fill(e, t, where);
  if (store.get('draft:reply:' + t.id)) reply(e);
  return e;
}
const reply = e =>
  $('.write textarea', e) ||
  composer(e, 'reply:' + e.dataset.id, 'Reply', text =>
    post(`/api/threads/${e.dataset.id}/message`, { text }),
  );
// (Re)write a thread's messages. What is being typed below them stays
function fill(e, t, where) {
  e._t = JSON.stringify(t);
  if (t.kind === 'note') return fillNote(e, t, where);
  e.className =
    'thread' + (t.waiting ? ' waiting' : '') + (t.resolved ? ' done' : '');
  if (t.resolved)
    $('summary', e).textContent =
      'Resolved: ' + t.messages[0].text.slice(0, 90);
  const said = $('.said', e),
    lastAnswer = t.messages.findLastIndex(claude);
  said.innerHTML =
    top(t, where, t.path ? place(t) : '') +
    t.messages
      .map((m, i) => {
        const id = t.id + ':' + m.id,
          fresh = claude(m) && isNew(id),
          back = t.waiting && i > lastAnswer;
        return `<div class="msg ${m.author}"${fresh ? ` data-u="${id}"` : ''}><span class="who"><b>${claude(m) ? 'Claude' : 'You'}</b> ${esc(when(m.ts))}${fresh ? ' <b class="wait">New</b>' : ''}${back ? ` <button type="button" class="back" data-m="${m.id}">Take back</button>` : ''}</span>${rich(m.text, { path: t.path || '', meaning: t.meaning })}</div>`;
      })
      .join('') +
    `<div class="act"><span class="stat">${t.waiting ? '<span class="wait">Waiting for an answer</span>' : ''}</span></div>`;
  // what nobody has answered yet can be taken back
  $$('.back', said).forEach(b => {
    const take = value =>
      post(`/api/threads/${t.id}/withdraw`, { id: +b.dataset.m, value }).then(
        () => value && toast('Taken back.', () => take(false), 'Undo'),
        x => toast(x.message),
      ).then(app.refresh);
    b.onclick = () => take(true);
  });
  $('.act', said).append(
    button('Reply', 'btn', () => reply(e).focus()),
    button(t.resolved ? 'Reopen' : 'Resolve', 'btn', async () => {
      await post(`/api/threads/${t.id}/resolve`, { value: !t.resolved });
      app.refresh();
    }),
  );
  $$('[data-u]', said).forEach(x => eye.observe(x));
}
// a note to oneself, or a bookmark: the same without text
function fillNote(e, t, where) {
  const m = t.messages[0],
    said = $('.said', e);
  e.className = 'thread mine';
  said.innerHTML =
    top(t, where, t.path ? place(t) : t.title || t.url || '') +
    `<div class="msg"><span class="who"><b>${m.text ? 'Note to myself' : 'Bookmark'}</b> ${esc(when(m.ts))}</span>${m.text ? rich(m.text, { path: t.path || '', meaning: t.meaning }) : ''}</div><div class="act"><span class="stat"></span></div>`;
  $('.act', said).append(
    button(m.text ? 'Edit' : 'Add a note', 'btn', () => {
      if ($('.write', e)) return $('textarea', e).focus();
      const key = 'edit:' + t.id;
      store.set('draft:' + key, store.get('draft:' + key) || m.text);
      composer(e, key, 'Save note', text =>
        post(`/api/threads/${t.id}/edit`, { text }),
      ).focus();
    }),
    button('Delete', 'btn', async e => {
      // a text is worth a second press
      const b = e.currentTarget;
      if (m.text && !b.dataset.sure) {
        b.dataset.sure = 1;
        b.textContent = 'Delete for good?';
        return;
      }
      await post(`/api/threads/${t.id}/delete`, {});
      app.refresh();
    }),
  );
}
export const bookmark = body =>
  post('/api/threads', { kind: 'note', ...body }).then(
    () => {
      toast('Bookmarked.', () => app.open('/notes'), 'My notes');
      app.refresh();
    },
    x => toast(x.message),
  );

// ---- several threads in a view
// Bring them up to date one by one; put(t) places a new one
export function sync(root, ts, put, where) {
  const have = new Map(
    $$('.thread[data-id]', root).map(e => [e.dataset.id, e]),
  );
  for (const [id, e] of have) if (!ts.some(t => t.id === id)) e.remove();
  for (const t of ts) {
    const e = have.get(t.id);
    if (!e) put(t);
    else if (e._t !== JSON.stringify(t)) {
      if ((e.tagName === 'DETAILS') === t.resolved) fill(e, t, where);
      else {
        const n = threadEl(t, where),
          w = $('.write', e);
        if (w && !$('.write', n)) n.append(w);
        e.replaceWith(n);
      }
    }
  }
}
// after the threads that already follow an element
export function under(e, t) {
  while (e.nextElementSibling?.matches('.thread')) e = e.nextElementSibling;
  e.after(threadEl(t));
}

// ---- writing: the draft survives a reload, and the text a failed save
export function composer(host, key, name, send, gone) {
  const w = make(
    'form',
    'write',
    `<textarea class="field" aria-label="${esc(name)}" placeholder="${name === 'Save note' ? 'A note to yourself' : 'Ask a question or leave a comment'}"></textarea><div class="act"><button class="btn primary">${esc(name)}</button><button type="button" class="btn">Cancel</button><span class="dim">Ctrl+Enter sends</span><span class="wait" role="alert"></span></div>`,
  );
  const ta = $('textarea', w),
    [ok, no] = $$('button', w),
    end = () => {
      store.set('draft:' + key, '');
      w.remove();
      gone?.();
    };
  ta.value = store.get('draft:' + key) || '';
  ta.oninput = () => store.set('draft:' + key, ta.value);
  ta.onkeydown = e => {
    if (e.key !== 'Enter' || !(e.ctrlKey || e.metaKey)) return;
    e.preventDefault();
    w.requestSubmit();
  };
  no.onclick = end;
  w.onsubmit = async e => {
    e.preventDefault();
    if (!ta.value.trim() || ok.disabled) return;
    ok.disabled = true;
    try {
      await send(ta.value.trim());
      end();
      app.refresh();
    } catch (x) {
      $('.wait', w).textContent =
        x.message === 'Failed to fetch'
          ? 'The server is not running. Your text is kept.'
          : x.message;
      ok.disabled = false;
    }
  };
  host.append(w);
  return ta;
}
// a new thread's box, with the selected words it is about
export function fresh(sel) {
  return make('section', 'thread fresh', sel ? onWords(sel) : '');
}

// ---- the lists of all comments and of all notes
const LISTS = {
  comments: {
    groups: [
      ['Waiting for an answer', t => t.waiting],
      ['Answered', t => !t.waiting && !t.resolved],
      ['Resolved', t => t.resolved],
    ],
    title: 'Comments',
    begin: 'Ask a general question',
    say: 'Ask',
    none: 'No comments yet. Select some words in a lab, a document or a file, and use the right mouse button. Or press a line number in a file, or the + beside a paragraph.',
  },
  notes: {
    groups: [
      ['Notes', t => t.messages[0].text],
      ['Bookmarks', t => !t.messages[0].text],
    ],
    title: 'My notes',
    begin: 'New note',
    say: 'Save note',
    none: 'Nothing here yet. Use the right mouse button on a line, a paragraph or some selected words, and choose “Note to myself” or “Bookmark”. Notes stay on this computer, and Claude is not shown them.',
  },
};
export function drawThreads(v, all) {
  const l = LISTS[v.kind],
    note = v.kind === 'notes',
    ts = all.filter(t => (t.kind === 'note') === note),
    list = make('div', 'list'),
    page = make('div', 'page', `<h1>${l.title}</h1>`);
  const write = () => {
    if ($('.fresh', list)) return $('.fresh textarea', list);
    const s = fresh();
    list.prepend(s);
    return composer(
      s,
      v.kind,
      l.say,
      text => post('/api/threads', { text, ...(note && { kind: 'note' }) }),
      () => s.remove(),
    );
  };
  page.append(button(l.begin, 'btn', () => write().focus()), list);
  for (const [name, f] of l.groups) {
    const some = ts.filter(f);
    if (some.length)
      list.append(make('h2', '', name), ...some.map(t => threadEl(t, true)));
  }
  if (!ts.length) list.append(make('p', 'dim', l.none));
  if (store.get('draft:' + v.kind)) write();
  v.put = t => list.prepend(threadEl(t, true));
  v.sc.replaceChildren(page);
}
