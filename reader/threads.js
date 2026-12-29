// threads.js — comments with their answers, and notes to oneself: how one
// looks, how it is written, and which answers have been read.
import { $, $$, button, make, post, store, toast } from './dom.js';
import { esc, rich, srcURL, tag, when } from './text.js';

// app.js puts these in: open(url), refresh(), counts(), me(): {id, name, colour}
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
const whose = m =>
  claude(m) ? 'Claude' : m.mine ? 'You' : m.name || (m.person ? 'Guest' : 'Reader');
const place = t => t.path.split('/').pop() + (t.line ? ':' + t.line : '');
export const threadURL = t =>
  t.url ||
  (t.path ? srcURL(t.path) : t.kind === 'note' ? '/notes' : '/comments') +
    '#t-' +
    t.id;
const quote = (title, text) =>
  tag('div.was', {}, tag('b', {}, title), esc(text));
const onWords = s =>
  quote('On these words:', s.length > 600 ? s.slice(0, 600) + ' …' : s);
const GONE = 'These lines have changed since. They were:';
const top = (t, where, text) =>
  [
    where &&
      (t.path || t.url) &&
      tag('a.where', { 'data-in': true, href: threadURL(t) }, esc(text)),
    t.exact === false && quote(GONE, t.quote.join('\n')),
    t.sel && onWords(t.sel),
  ]
    .filter(Boolean)
    .join('');
const text = (t, m) => rich(m.text, { path: t.path || '', meaning: t.meaning });
const acts = (waiting, people) =>
  tag(
    'div.act',
    {},
    waiting
      ? tag('span.stat.wait', {}, 'Waiting for an answer')
      : tag('span.stat.dim', {}, people && 'Claude is not asked'),
  );
// what people have written since Claude's last answer
const since = t => t.messages.slice(t.messages.findLastIndex(claude) + 1);
const among = t => !t.waiting && !t.resolved && since(t).length > 0;

// where: say which file it is on, for a list of threads
export function threadEl(t, where) {
  const e = make('details'),
    head = document.createElement('summary');
  e.dataset.id = t.id;
  head.title = 'Fold or unfold. With Shift: all on this page';
  // With Shift, the others follow. It is saved here, because the browser's own
  // event for it comes later, and perhaps not before the page is left
  head.onclick = x => {
    x.preventDefault();
    const open = !e.open,
      all = $$('details.thread', e.closest('.dview') || document);
    for (const o of x.shiftKey ? all : [e]) {
      const now = open ? 'open' : 'shut';
      o.open = open;
      // only what differs from the usual is remembered
      store.set('fold:' + o._now.id, now === usual(o._now) ? '' : now);
    }
  };
  e.append(head, make('div', 'said'));
  fill(e, t, where);
  e.open = (store.get('fold:' + t.id) || usual(t)) === 'open';
  if (store.get('draft:reply:' + t.id) || store.get('draft:edit:' + t.id))
    e.open = true;
  if (store.get('draft:reply:' + t.id)) reply(e);
  return e;
}
const usual = t => (t.resolved ? 'shut' : 'open');
// the line that stays when a thread is folded
function fillHead(e, t) {
  const m = t.messages[0],
    note = t.kind === 'note',
    n = t.messages.length,
    fresh = t.messages.some(m => claude(m) && isNew(t.id + ':' + m.id));
  $('summary', e).innerHTML =
    tag(
      'span.kind',
      {},
      note ? (m.text ? 'Note' : 'Bookmark') : t.resolved ? 'Resolved' : 'Comment',
    ) +
    tag('span.first', {}, esc(m.text.slice(0, 200))) +
    tag(
      'span.n',
      {},
      fresh && tag('b.wait', {}, 'New '),
      t.waiting && tag('b.wait', {}, 'Waiting '),
      !note && `${n} ${n === 1 ? 'message' : 'messages'}`,
    );
}
const reply = e =>
  $('.write textarea', e) ||
  composer(
    e,
    'reply:' + e.dataset.id,
    'Reply',
    (text, ask) => post(`/api/threads/${e.dataset.id}/message`, { text, ask }),
    null,
    // as the message before it, so that people can go on among themselves
    e._now.messages.findLast(m => !claude(m))?.ask ?? true,
  );
// (Re)write a thread's messages. What is being typed below them stays
function fill(e, t, where) {
  const before = e._now;
  e._t = JSON.stringify(t);
  e._now = t;
  fillHead(e, t);
  if (before && before.resolved !== t.resolved) {
    e.open = !t.resolved;
    store.set('fold:' + t.id, '');
  }
  if (t.kind === 'note') return fillNote(e, t, where);
  e.className =
    'thread' + (t.waiting ? ' waiting' : '') + (t.resolved ? ' done' : '');
  const said = $('.said', e),
    lastAnswer = t.messages.findLastIndex(claude);
  said.innerHTML =
    top(t, where, t.path ? place(t) : '') +
    t.messages
      .map((m, i) => {
        const id = t.id + ':' + m.id,
          fresh = claude(m) && isNew(id),
          back = !t.resolved && i > lastAnswer && !claude(m) && (m.mine || !m.person);
        return tag(
          'div.msg.' + m.author,
          { 'data-u': fresh && id },
          tag(
            'span.who',
            {},
            tag('b', { class: m.person && 'person-' + m.colour }, esc(whose(m))),
            ' ' + esc(when(m.ts)),
            fresh && ' ' + tag('b.wait', {}, 'New'),
            back &&
              tag(
                'span.mend',
                {},
                tag('button.edit', { 'data-m': m.id }, 'Edit'),
                tag('button.back', { 'data-m': m.id }, 'Take back'),
              ),
          ),
          text(t, m),
        );
      })
      .join('') +
    acts(t.waiting, among(t));
  // what nobody has answered yet can be changed, or taken back
  $$('.edit', said).forEach(b => {
    b.onclick = () => {
      const id = +b.dataset.m,
        key = `edit:${t.id}:${id}`;
      if ($('.write', e)) return $('textarea', e).focus();
      const m = t.messages.find(m => m.id === id);
      store.set('draft:' + key, store.get('draft:' + key) || m.text);
      composer(
        e,
        key,
        'Save',
        (text, ask) => post(`/api/threads/${t.id}/edit`, { id, text, ask }),
        null,
        m.ask,
      ).focus();
    };
  });
  $$('.back', said).forEach(b => {
    const take = value =>
      post(`/api/threads/${t.id}/withdraw`, { id: +b.dataset.m, value })
        .then(
          () => value && toast('Taken back.', () => take(false), 'Undo'),
          x => toast(x.message),
        )
        .then(app.refresh);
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
    tag(
      'div.msg',
      {},
      tag(
        'span.who',
        {},
        tag('b', {}, m.text ? 'Note to myself' : 'Bookmark'),
        ' ' + esc(when(m.ts)),
      ),
      m.text && text(t, m),
    ) +
    acts();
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
    else if (e._t !== JSON.stringify(t)) fill(e, t, where);
  }
}
// after the threads that already follow an element
export function under(e, t) {
  while (e.nextElementSibling?.matches('.thread')) e = e.nextElementSibling;
  e.after(threadEl(t));
}

// ---- writing: the draft survives a reload, and the text a failed save
// send(text, ask): ask is false for a message to the other people only
export function composer(host, key, name, send, gone, ask = true) {
  const hint =
    name === 'Save note'
      ? 'A note to yourself'
      : 'Ask a question or leave a comment';
  // who has no name yet can say it here
  const note = name === 'Save note',
    nameless = !note && app.me && !app.me()?.name,
    w = make(
      'form',
      'write',
      tag('textarea.field', { 'aria-label': name, placeholder: hint }) +
        tag(
          'div.act',
          {},
          nameless &&
            tag('input.field.name', {
              'aria-label': 'Your name',
              placeholder: 'Your name',
              maxlength: 40,
            }),
          tag('button.btn.primary', {}, esc(name)),
          tag('button.btn', { type: 'button' }, 'Cancel'),
          !note &&
            tag(
              'label.ask',
              { title: 'Without it, only people are asked. @claude also asks' },
              '<input type="checkbox">Ask Claude',
            ),
          tag('span.dim', {}, 'Ctrl+Enter sends'),
          tag('span.wait', { role: 'alert' }),
        ),
    );
  const ta = $('textarea', w),
    [ok, no] = $$('button', w),
    box = $('.ask input', w),
    end = () => {
      store.set('draft:' + key, '');
      store.set('ask:' + key, '');
      w.remove();
      gone?.();
    };
  ta.value = store.get('draft:' + key) || '';
  // the server has the same rule (store.asks)
  const mention = () => {
    if (!box) return;
    box.disabled = /(?<!\w)@claude\b/i.test(ta.value);
    box.checked = box.disabled || ask;
  };
  if (box) {
    ask = { yes: true, no: false }[store.get('ask:' + key)] ?? !!ask;
    box.onchange = () => {
      ask = box.checked;
      store.set('ask:' + key, ask ? 'yes' : 'no');
    };
  }
  mention();
  ta.oninput = () => {
    store.set('draft:' + key, ta.value);
    mention();
  };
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
      const said = $('.name', w)?.value.trim();
      if (said) await post('/api/me', { name: said });
      await send(ta.value.trim(), box?.checked);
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
      ['Among people', among],
      ['Answered', t => !t.waiting && !t.resolved && !among(t)],
      ['Resolved', t => t.resolved],
    ],
    title: 'Comments',
    begin: 'Ask a general question',
    say: 'Ask',
    none:
      'No comments yet. Select some words in a lab, a document or a file, ' +
      'and use the right mouse button. Or press a line number in a file, or ' +
      'the + beside a paragraph.',
  },
  notes: {
    groups: [
      ['Notes', t => t.messages[0].text],
      ['Bookmarks', t => !t.messages[0].text],
    ],
    title: 'My notes',
    begin: 'New note',
    say: 'Save note',
    none:
      'Nothing here yet. Use the right mouse button on a line, a paragraph ' +
      'or some selected words, and choose “Note to myself” or “Bookmark”. ' +
      'Notes stay on this computer, and Claude is not shown them.',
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
      (text, ask) =>
        post('/api/threads', { text, ask, ...(note && { kind: 'note' }) }),
      () => s.remove(),
    );
  };
  page.append(
    button(l.begin, 'btn', () => write().focus()),
    list,
  );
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
