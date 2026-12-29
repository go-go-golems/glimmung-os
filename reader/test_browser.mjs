// test_browser.mjs — the way of a reader through the page, in a browser without
// a window: node reader/test_browser.mjs [FOLDER FOR PICTURES]. It starts a
// reader with an empty database of its own, never the one in use.
import { execFileSync, spawn } from 'node:child_process';
import { mkdtempSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';
import { browser } from '../tools/browser.mjs';

const here = dirname(fileURLToPath(import.meta.url)),
  shots = process.argv[2];
const port = 20000 + (process.pid % 20000),
  AT = 'http://127.0.0.1:' + port,
  env = {
    ...process.env,
    READER_PRIVATE: mkdtempSync(join(tmpdir(), 'reader-')),
  },
  server = spawn('python3', [join(here, 'server.py'), '--port', port], {
    env,
    stdio: ['ignore', 'pipe', 'inherit'],
  });
await new Promise(go => server.stdout.once('data', go));
// A new server first reads all names, of our source as it is and as of lab 1.
// That takes seconds, and longer beside other work. The page is not to blame.
for (const at of ['', '&at=lab-01'])
  await (await fetch(AT + '/api/file?path=boot/image.c' + at)).text();

const bad = [];
let good = 0;
const check = (ok, what) => (ok ? good++ : bad.push(what));
const watch = p => {
  p.setDefaultTimeout(8000);
  p.on(
    'console',
    m => m.type() === 'error' && bad.push('console: ' + m.text()),
  );
  p.on('pageerror', e => bad.push(String(e.stack).slice(0, 300)));
  p.on('request', r => {
    if (!r.url().startsWith(AT) && !r.url().startsWith('data:'))
      bad.push('a request to another site: ' + r.url());
  });
  return p;
};
const SHOWN = '.dview:not(.off)'; // a view that another tab does not cover
const picture = async (p, name) =>
  shots && (await p.screenshot({ path: join(shots, name + '.png') }));
const post = (u, data) =>
  fetch(AT + u, {
    method: 'POST',
    headers: { 'Content-Type': 'application/json' },
    body: JSON.stringify(data),
  }).then(r => r.json());

// ---- the main way: the labs, a lab, its source, a name, a comment
async function reading() {
  const p = watch(
    await browser.newPage({ viewport: { width: 1440, height: 900 } }),
  );
  await p.goto(AT);
  await p.locator('.labs a').first().click();
  // the lab is on the left, and source from it on the right
  await p.locator('.view.file .ln').first().waitFor();
  const [l, r] = await Promise.all(
    ['.view.doc', '.view.file'].map(s => p.locator(s).first().boundingBox()),
  );
  check(l.x + l.width <= r.x + 1, 'the lab is left of its source');
  check(/\/lab\/01/.test(p.url()), 'the address is the lab');
  const empty = await p
    .locator('.prose .blk.code')
    .evaluateAll(
      bs =>
        bs.filter(b => b.offsetHeight > b.lastChild.offsetHeight + 60).length,
    );
  check(!empty, empty + ' code blocks have empty space below them');
  await picture(p, 'lab');
  // a file and line in the text leads to that place, beside the lab
  const a = p.locator('.prose :not(pre) > code > a[href*="image.c"]').first();
  await a.click();
  await p.locator('.view.file:not(.off) h1', { hasText: 'image.c' }).waitFor();
  check(await p.locator('.view.doc:not(.off)').count(), 'the lab stays');
  // a name in the source shows its card
  const def = p.locator('.view.file:not(.off) .nm.def[data-id$="/map"]');
  await def.first().click();
  await p.locator('#card').waitFor();
  const card = await p.locator('#card').innerText();
  check(/map_image/.test(card), 'the card says who calls map()');
  check(/Lab 1/.test(card), 'the card says which lab explains map()');
  await picture(p, 'card');
  await p.locator('#card a', { hasText: 'map_image' }).click();
  check(await p.locator('#card').isHidden(), 'the card goes away');
  // the page of a name
  await p.goto(AT + '/name/boot/image.c/map');
  await p.locator('.name .uses tr').first().waitFor();
  await picture(p, 'name');
  // the list at the left: each file once, in sections that can be folded
  await p.goto(AT + '/lab/03-exceptions');
  const part = n => p.locator(`#tree [data-part="${n}"]`),
    fold = n => part(n).locator('summary').first().click();
  await part('Labs').locator('a').nth(3).waitFor();
  const labs = await part('Labs').locator('a').allInnerTexts();
  check(/overview/.test(labs[0]), 'the overview is the first of the labs');
  check(labs.length === new Set(labs).size, 'no lab is in the list twice');
  check((await part('Reports').locator('a').count()) === 0, 'reports are folded');
  await fold('Reports');
  await part('Reports').locator('a').first().waitFor();
  await fold('Labs');
  await p.reload();
  await part('Reports').locator('a').first().waitFor();
  await part('Labs').locator('a').nth(9).waitFor();
  check(
    (await part('Labs').locator('a').count()) > 9,
    'the section of the file in view opens by itself',
  );
  await fold('Labs');
  await part('Labs').locator('a').first().waitFor({ state: 'detached' });
  await p.reload();
  await part('Reports').locator('a').first().waitFor();
  // one lab for two processors
  const shown = async () => [
    await p.locator('.callout.only-arm:visible').count(),
    await p.locator('.callout.only-x86:visible').count(),
  ];
  await p.goto(AT + '/lab/01-initial-boot');
  await p.locator('.callout.only-arm').first().waitFor();
  const [arm, x86] = await shown();
  check(arm > 0 && x86 > 0, 'at first the text for both is there');
  await p.locator('#cpu button', { hasText: 'x86' }).click();
  check(`${await shown()}` === `0,${x86}`, 'x86 hides what is for Arm');
  check(await part('Labs on Arm').isHidden(), 'and their chapters');
  await p.locator('#cpu button', { hasText: 'Arm' }).click();
  check(`${await shown()}` === `${arm},0`, 'and the other way round');
  await p.reload();
  await p.locator('.callout.only-arm').first().waitFor();
  check(`${await shown()}` === `${arm},0`, 'the choice is remembered');
  await p.locator('#cpu button', { hasText: 'Both' }).click();
  // such a part is one piece, and can be folded
  const piece = p.locator('.callout.only-x86').first();
  check((await piece.locator('.blk').count()) > 0, 'its paragraphs are inside');
  await piece.locator('summary').first().click();
  check(await piece.locator('.blk').first().isHidden(), 'it can be folded');
  await piece.locator('summary').first().click();
  // and so can a section, up to the next heading of its level
  const head = t => p.locator('.blk h2', { hasText: t }),
    inner = p.locator('.blk h3:visible'),
    before = await inner.count();
  await head('Background').locator('.fold').click();
  check((await inner.count()) < before, 'a section is folded with its parts');
  check(await head('Implementation').isVisible(), 'the next one is not');
  await p.evaluate(() => (location.hash = 'tlb'));
  await p.locator('.blk h3', { hasText: 'TLB' }).waitFor();
  check((await inner.count()) === before, 'a link into it opens it');
  // a register has a card, and leads to the manual
  const cr3 = p.locator('.prose .reg[data-reg="CR3"]:visible').first();
  await cr3.scrollIntoViewIfNeeded();
  await p.waitForTimeout(200);
  await cr3.hover();
  await p.locator('#card a', { hasText: 'Intel manual, page' }).waitFor();
  check(/#page=\d+$/.test(await cr3.getAttribute('href')), 'CR3 has its page');
  await p.mouse.move(5, 5);
  await p.locator('#card').waitFor({ state: 'hidden' });
  // find a name, by the keyboard
  await p.keyboard.press('/');
  await p.keyboard.type('kernel_main');
  await p.locator('#tree a.fn', { hasText: 'kernel_main' }).first().click();
  await p.locator('.view.file:not(.off) h1', { hasText: 'main.c' }).waitFor();
  check((await p.locator('.ln.flash').count()) === 1, 'its line is shown');
  const word = p.locator('.view.file:not(.off) .ln.flash .nm').first();
  await word.scrollIntoViewIfNeeded();
  await p.waitForTimeout(200); // scrolling closes a card
  await word.hover();
  await p.locator('#card:visible').waitFor();
  check(true, 'in source, the card appears under the pointer');
  await p.mouse.move(5, 5);
  await p.locator('#card').waitFor({ state: 'hidden' });
  // the source of an earlier lab
  await p.goto(AT + '/src/nucleus/main.c?at=lab-01');
  await p
    .locator(SHOWN + ' .ln')
    .first()
    .waitFor();
  check(
    (await p
      .locator(SHOWN + ' .head select')
      .last()
      .inputValue()) === 'lab-01',
    'the source is as of lab 1',
  );
  await p.close();
}

// ---- two people: names, and what each may change and see
async function people() {
  const [a, b] = await Promise.all(
    [1300, 700].map(async width => {
      const c = await browser.newContext({ viewport: { width, height: 800 } }),
        p = watch(await c.newPage());
      await p.goto(AT + '/lab/02-physical-memory');
      await p.locator('.blk h2').first().waitFor();
      return p;
    }),
  );
  const write = async (p, text, name) => {
    const k = p.locator('.blk.p').first();
    await k.hover();
    await k.locator('.add').click();
    if (name) await p.locator('.write .name').fill(name);
    await p.locator('.write textarea').fill(text);
    await p.locator('.write .primary').click();
    await p.locator('.msg', { hasText: text }).waitFor();
  };
  await write(a, 'Is this from Ann?', 'Ann');
  const there = b.locator('.msg', { hasText: 'Is this from Ann?' });
  await there.waitFor();
  check(/^Ann /.test(await there.innerText()), 'a comment has a name');
  check((await there.locator('.edit').count()) === 0, 'only Ann can change it');
  const here = a.locator('.msg', { hasText: 'Is this from Ann?' });
  check(/^You /.test(await here.innerText()), 'for Ann it is her own');
  check((await here.locator('.edit').count()) === 1, 'and she can change it');
  // the name, by the circle at the top
  await b.locator('#people .me').click();
  await b.keyboard.type('  Bob   B. '); // the field has the keyboard
  const dots = b.locator('.menu.who .colours .face');
  const edges = await dots.evaluateAll(es =>
    es.map(e => getComputedStyle(e).borderTopWidth + e.offsetWidth),
  );
  check(edges.join() === Array(8).fill('2px22').join(), 'eight colours: ' + edges);
  await dots.nth(3).click();
  await b.locator('.menu.who .primary').click();
  await b.locator('#people .me[title="You are Bob B."]').waitFor();
  await write(b, 'And this from Bob?');
  await a.locator('.msg', { hasText: /^Bob B\. / }).waitFor();
  const named = await b.evaluate(() =>
    fetch('/api/me', {
      method: 'POST',
      headers: { 'Content-Type': 'application/json' },
      body: '{"name":"claude"}',
    }).then(r => r.status),
  );
  check(named === 400, 'nobody else is called Claude');
  bad.splice(0, bad.length, ...bad.filter(x => !/status of 400/.test(x)));
  // a link from another site leads to the same person
  const who = p =>
      p.evaluate(() =>
        fetch('/api/state')
          .then(r => r.json())
          .then(s => s.me.name),
      ),
    c = await b.context().newPage();
  await c.route('http://other.example/', r =>
    r.fulfill({ contentType: 'text/html', body: `<a href="${AT}/">go</a>` }),
  );
  await c.goto('http://other.example/');
  await c.click('a');
  await c.waitForURL(AT + '/');
  check((await who(c)) === 'Bob B.', 'still Bob after a link');
  await c.close();
  // among people: Claude is not asked, until somebody writes @claude
  const talk = b.locator('.thread', { hasText: 'And this from Bob?' }),
    field = talk.locator('.write textarea'),
    ask = talk.locator('.ask input');
  await talk.getByText('Reply', { exact: true }).click();
  check(await ask.isChecked(), 'Claude is asked, if nobody says otherwise');
  await talk.locator('.write button', { hasText: 'Cancel' }).click();
  await talk.locator('.edit').click();
  await ask.uncheck();
  await talk.locator('.write .primary').click();
  await talk.getByText('Claude is not asked').waitFor();
  const same = a.locator('.thread', { hasText: 'And this from Bob?' });
  await same.getByText('Claude is not asked').waitFor();
  check(!(await same.locator('.stat.wait').count()), 'it does not wait');
  await talk.getByText('Reply', { exact: true }).click();
  check(!(await ask.isChecked()), 'a reply goes on among people');
  await field.pressSequentially('What do you say, @claude');
  check((await ask.isChecked()) && (await ask.isDisabled()), '@claude asks');
  await picture(b, 'ask');
  await talk.locator('.write .primary').click();
  await same.getByText('Waiting for an answer').waitFor();
  // a note is for its author only
  const all = p => p.evaluate(() => fetch('/api/threads').then(r => r.json()));
  await a.evaluate(() =>
    fetch('/api/threads', {
      method: 'POST',
      headers: { 'Content-Type': 'application/json' },
      body: JSON.stringify({ kind: 'note', text: 'secret', path: 'README.md' }),
    }),
  );
  const notes = async p =>
    (await all(p)).filter(t => t.messages[0].text === 'secret').length;
  check((await notes(a)) === 1, 'Ann has her note');
  check((await notes(b)) === 0, 'and Bob has not');
  // who is here, and where they point and select. The windows differ in width
  await a.locator('#people .face[title*="Bob B. is reading"]').waitFor();
  const word = p =>
      p.locator('.blk.p', { hasText: 'Two owners write' }).first(),
    spotOf = (p, text) =>
      word(p).evaluate((e, text) => {
        const w = document.createTreeWalker(e, NodeFilter.SHOW_TEXT);
        while (w.nextNode()) {
          const i = w.currentNode.data.indexOf(text);
          if (i < 0) continue;
          const r = document.createRange();
          r.setStart(w.currentNode, i);
          r.setEnd(w.currentNode, i + text.length);
          const b = r.getBoundingClientRect();
          return { x: b.left, y: b.top, h: b.height, w: b.width };
        }
      }, text),
    from = await spotOf(b, 'owners');
  await b.mouse.move(from.x + 1, from.y + from.h / 2);
  await a.locator('.flag', { hasText: 'Bob B.' }).waitFor();
  await a.waitForTimeout(700); // it glides to its place
  const want = await spotOf(a, 'owners'),
    got = await a.locator('.flag').boundingBox();
  check(
    Math.abs(got.x - want.x) < 3 && Math.abs(got.y - want.y) < 5,
    `the flag is at ${got.x},${got.y} and not ${want.x},${want.y}`,
  );
  const to = await spotOf(b, 'same page');
  await b.mouse.down();
  await b.mouse.move(to.x + to.w, to.y + to.h / 2, { steps: 5 });
  await b.mouse.up();
  const chosen = await b.evaluate(() => String(getSelection()));
  const seen = await a
    .waitForFunction(
      n =>
        [...CSS.highlights].flatMap(([, h]) => [...h]).map(String)
          .find(t => t.replace(/\s+/g, ' ') === n.replace(/\s+/g, ' ')),
      chosen,
    )
    .then(h => h.jsonValue());
  check(/^owners .*page$/s.test(seen), 'the selection is there: ' + seen);
  await picture(a, 'people');
  await b.close();
  await a.locator('.flag').waitFor({ state: 'detached' });
  check((await a.locator('#people .face').count()) === 1, 'Bob is gone');
  await Promise.all([a, b].map(p => p.context().close()));
}

// ---- comments: on lines, on a paragraph; an answer; notes; a draft
async function talking() {
  const c = await browser.newContext({
      viewport: { width: 1300, height: 850 },
    }),
    p = watch(await c.newPage());
  await p.goto(AT + '/src/boot/image.h');
  const no = n => p.locator(`.ln[data-n="${n}"] .no`);
  await no(3).hover();
  await p.mouse.down();
  await no(5).hover();
  await p.mouse.up();
  await p.keyboard.type('Why is `map()` here?');
  await p.reload(); // what is written survives
  const box = p.locator('.write textarea');
  await box.waitFor();
  check((await box.inputValue()).startsWith('Why is'), 'the draft is kept');
  await p.locator('.write .primary').click();
  await p.locator('.thread.waiting').waitFor();
  check((await p.locator('.ln.has').count()) === 3, 'it is on three lines');
  await p.locator('#doing .asked', { hasText: 'Why is' }).waitFor();
  execFileSync('python3', [join(here, 'comments.py'), 'doing', 'one', 'two'], {
    env,
  });
  await p.locator('#doing .now', { hasText: 'one' }).waitFor();
  check((await p.locator('#doing p').count()) === 3, 'the tracker has all');
  await p.locator('#doing.small').waitFor();
  check((await p.locator('#doing').boundingBox()).width < 40, 'then it is small');
  await p.locator('#doing').hover();
  check(await p.locator('#doing .now').isVisible(), 'the pointer opens it');
  await p.mouse.move(300, 300);
  execFileSync('python3', [join(here, 'comments.py'), 'doing'], { env });
  await p.locator('#doing .now').waitFor({ state: 'detached' });
  // it can be changed until somebody has answered
  await p.locator('.edit').click();
  check((await box.inputValue()).startsWith('Why is'), 'its text can be edited');
  await box.fill('Why is `map()` here, and not there?');
  await p.locator('.write .primary').click();
  await p.locator('.msg', { hasText: 'and not there?' }).waitFor();
  check((await p.locator('.msg').count()) === 1, 'and stays one message');
  const list = await (await fetch(AT + '/api/threads')).json(),
    id = list[0].id;
  check(list[0].line === 3 && list[0].end === 5, 'from line 3 to 5');
  // an answer appears without loading the page again
  execFileSync('python3', [join(here, 'comments.py'), 'reply', id], {
    input: 'So that the loader can use it.',
    env,
  });
  await p.getByText('So that the loader can use it.').waitFor();
  check(!(await p.locator('.thread.waiting').count()), 'it is answered');
  check(
    await p.locator('.msg a.nm, .msg a[data-id]').count(),
    'map() is a link',
  );
  // it can be folded, and stays so when the page is loaded again
  await p.locator('.thread summary').click();
  await p.locator('.thread:not([open])').waitFor();
  check(!(await p.locator('.msg').first().isVisible()), 'folded: no messages');
  await p.reload();
  await p.locator('.thread:not([open])').waitFor();
  await p.locator('.thread summary').click();
  await p.locator('.thread[open]').waitFor();
  await p.locator('.thread .btn', { hasText: 'Resolve' }).click();
  await p.locator('.thread.done:not([open])').waitFor();
  check((await p.locator('.ln.has').count()) === 0, 'a resolved one is quiet');
  // elsewhere somebody writes to it: the page shows that
  await post(`/api/threads/${id}/message`, { text: 'And one thing more.' });
  await p.getByText('And one thing more.').first().waitFor();
  // a paragraph of a document, by the right button; a note is for oneself
  await p.goto(AT + '/doc/handbook/README.md');
  await p.locator('.blk.p').nth(1).click({ button: 'right' });
  await p.locator('.menu button', { hasText: 'Note to myself' }).click();
  await p.keyboard.type('Read this again');
  await p.keyboard.press('Control+Enter');
  await p.locator('.thread.mine').waitFor();
  await p.goto(AT + '/notes');
  await p.locator('.view.notes .msg').getByText('Read this again').waitFor();
  await p.goto(AT + '/comments');
  const all = p.locator('.view.comments .thread');
  await all.first().waitFor();
  check((await all.count()) === 1, 'the note is not a comment');
  await picture(p, 'comments');
  await c.close();
}

// ---- every page opens, in dark, on a narrow window, without an error
async function pages() {
  const c = await browser.newContext({
      viewport: { width: 420, height: 800 },
      colorScheme: 'dark',
    }),
    p = watch(await c.newPage()),
    work = await (await fetch(AT + '/api/work')).json(),
    old = await (await fetch(AT + '/api/old')).json(),
    urls = [
      '/',
      '/reports',
      '/tickets',
      '/diary',
      '/commits',
      '/comments',
      '/notes',
      '/commit/' + work.log[0].id,
      '/src/AGENTS.md',
      '/src/arch/x86_64/entry.S',
      ...work.tickets.map(t => '/ticket/' + t.id),
      ...work.labs.map(l => '/lab/' + l.slug),
      ...work.reports.map(r => '/doc/' + r.path),
      ...work.tickets.flatMap(t => t.docs.map(d => '/doc/' + d.path)),
      ...old.filter(f => /\/(loader|loop)\.c$/.test(f)).map(f => '/src/' + f),
    ];
  for (const u of urls) {
    await p.goto(AT + u);
    await p
      .locator(SHOWN)
      .locator('.page > *, .prose > *, .ln')
      .first()
      .waitFor()
      .catch(() => bad.push(u + ' stays empty'));
    const wide = await p.evaluate(() => {
      const s = document.querySelector('.dview:not(.off) .vscroll');
      return s.scrollWidth - s.clientWidth;
    });
    check(wide <= 0, `${u}: ${wide} pixels stick out`);
    check((await p.title()) !== 'Glimmung OS', u + ' has a title');
  }
  await picture(p, 'narrow');
  await c.close();
}

const safely = f =>
  f().catch(e => bad.push(`${f.name}: ${e.message.slice(0, 500)}`));
// ONLY=people runs one of them. people comes last: it adds comments
const only = f => !process.env.ONLY || process.env.ONLY === f.name;
await Promise.all([reading, talking, pages].filter(only).map(safely));
if (only(people)) await safely(people);
await browser.close();
server.kill();
if (bad.length) console.log(bad.join('\n'));
console.log(`browser: ${good} checks passed, ${bad.length} failed`);
process.exit(bad.length ? 1 : 0);
