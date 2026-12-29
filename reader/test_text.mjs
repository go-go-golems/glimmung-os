// test_text.mjs — checks text.js, and formats every Markdown file and every
// source file of the repository: node reader/test_text.mjs, from the top folder
import { execSync } from 'node:child_process';
import { readFileSync } from 'node:fs';
import {
  blockHTML,
  blocks,
  highlight,
  known,
  langOf,
  oneLine,
  rich,
} from './text.js';

const list = execSync('git ls-files --cached --others --exclude-standard')
  .toString()
  .trim()
  .split('\n');
const same = (a, b) => {
  if (a === b) return;
  console.log('FAIL\n got ' + a + '\nwant ' + b);
  process.exitCode = 1;
};
const one = (s, ctx) =>
  blocks(s)
    .map(b => blockHTML(b, ctx))
    .join('');
const to = (s, ctx) =>
  [...one(s, ctx).matchAll(/href="([^"]*)"[^>]*>([^<]*)/g)]
    .map(m => m[2] + ' ' + m[1])
    .join(' | ');

known.files = [
  'boot/image.c',
  'boot/image.h',
  'boot/uefi/main.c',
  'nucleus/main.c',
  'handbook/README.md',
  'handbook/01-one.md',
  'reports/02-a-kernel-stops.md',
  'docs/a.png',
  'tools/ask-qemu',
  'README.md',
];
known.old = ['devloop/loader.c', 'devloop/kernel/main.c', 'devloop/build.sh'];

// ---- callouts
same(
  one('> [!summary]\n> a'),
  '<details class="callout" open><summary>Summary</summary><p>a</p></details>',
);
same(one('> a'), '<blockquote><p>a</p></blockquote>');

// ---- registers and instructions lead to the manuals
const regs = h =>
    [...h.matchAll(/data-reg="(\w+)"/g)].map(m => m[1]).join(' '),
  regsIn = (text, lang) =>
    regs(highlight(text, lang, { path: 'boot/image.c' }).join(''));
same(
  regs(one('CR3, TTBR1, `ttbr1`, `cli; hlt`, hlt, `EFER`')),
  'CR3 TTBR1_EL1 cli hlt EFER',
);
same(regs(one('[CR3](https://example.org) and XCR3, `at`')), '');
same(
  regsIn('a:\tcli\n\tmov %rax, %cr3\n\tmsr vbar_el1, x0', 'asm'),
  'cli CR3 VBAR_EL1',
);
same(
  regsIn(
    '__asm__ volatile("mov %0, %%cr2; hlt"); f("cli"); READ(esr_el1, x);',
    'c',
  ),
  'CR2 hlt ESR_EL1',
);

// ---- text for one processor
same(
  blocks('a\n\n<!-- arm -->\n\nb\n\n```\nc\n```\n\n<!-- both -->\nd')
    .map(b => b.kind + (b.only ? ':' + b.only : ''))
    .join(' '),
  'p p:arm code:arm p',
);

// ---- Markdown
same(
  one('a **b `c` d** and *it* 2*3*4'),
  '<p>a <b>b <code>c</code> d</b> and <i>it</i> 2*3*4</p>',
);
same(
  one('![A page, `ec`](docs/a.png)', { path: 'README.md' }),
  '<figure><img src="/picture/docs/a.png" alt="A page, `ec`" loading="lazy"><figcaption>A page, <code>ec</code></figcaption></figure>',
);
same(
  one('```mermaid Who asks *whom*\nA->>B: <b>\n```'),
  '<figure class="drawn"><mermaid-picture><pre>A-&gt;&gt;B: &lt;b&gt;</pre></mermaid-picture><figcaption>Who asks <i>whom</i></figcaption></figure>',
);
same(
  one('```svg\n<svg onload="x"/>\n```'),
  '<figure class="drawn"><img src="data:image/svg+xml,%3Csvg%20onload%3D%22x%22%2F%3E" alt="A drawing"></figure>',
);
same(
  one('- a\n  - b\n  - c\n- [x] d <!-- t:1 -->\n\n3. z'),
  '<ul><li>a<ul><li>b</li><li>c</li></ul></li><li class="task done">d</li></ul><ol start="3"><li>z</li></ol>',
);
same(one('Together\n571. It fits.'), '<p>Together 571. It fits.</p>');
same(
  one('| a | b |\n|---|---:|\n| `x|y` | 2 |'),
  '<div class="tw"><table><thead><tr><th>a</th><th class="num">b</th></tr></thead><tbody><tr><td><code>x|y</code></td><td class="num">2</td></tr></tbody></table></div>',
);
same(blocks('---\nA: b\n---\n\n# T')[0].a, 5);
same(
  one('at http://a.b/c. So'),
  '<p>at <a href="http://a.b/c" target="_blank" rel="noopener noreferrer">http://a.b/c</a>. So</p>',
);
same(oneLine('1. A *b*'), '1. A <i>b</i>');
// Obsidian's links: to a report that is here, and to a note that is not
same(
  one('[[REPORT - X - A kernel stops]], [[A kernel stops|this *one*]], [[B|b]]'),
  '<p><a href="/doc/reports/02-a-kernel-stops.md" data-in>A kernel stops</a>, <a href="/doc/reports/02-a-kernel-stops.md" data-in>this *one*</a>, b</p>',
);
// in a comment a new line stays one
same(
  rich('a\nb:\n| x | y |\n|---|---|\n| **1** | 2 |\nc\n1. d\n2. e'),
  '<p>a\nb:</p><div class="tw"><table><thead><tr><th>x</th><th>y</th></tr></thead><tbody><tr><td><b>1</b></td><td>2</td></tr></tbody></table></div><p>c</p><ol><li>d</li><li>e</li></ol>',
);

// ---- nothing in a text becomes HTML or a script
same(one('[x](javascript:alert)'), '<p>x</p>');
same(one('[x](//a.b/c)'), '<p>x</p>');
same(
  one('<img src=x onerror=alert(1)> [<b>](https://a.b/"onx="1)'),
  '<p>&lt;img src=x onerror=alert(1)&gt; <a href="https://a.b/&quot;onx=&quot;1" target="_blank" rel="noopener noreferrer">&lt;b&gt;</a></p>',
);
same(
  highlight('/* </span><script> */', 'c', { path: 'a.c' })[0],
  '<span class="c">/* &lt;/span&gt;&lt;script&gt; */</span>',
);

// ---- files, lines and names become links
const map = {
    id: 'boot/image.c/map',
    name: 'map',
    path: 'boot/image.c',
    line: 91,
    kind: 'function',
  },
  info = {
    id: 'boot/image.h/info',
    name: 'info',
    path: 'boot/image.h',
    line: 5,
    kind: 'type',
  },
  lab = { path: 'handbook/01-one.md', at: 'lab-01', meaning: { map, info } };
same(
  to('in `boot/image.c:90–95,99`.', { path: 'x.md' }),
  'boot/image.c:90–95 /src/boot/image.c#L90-95 | 99 /src/boot/image.c#L99',
);
same(
  to('`map()` or `map`, a map, map() and struct info', lab),
  [
    'map /src/boot/image.c?at=lab-01#L91',
    'map /src/boot/image.c?at=lab-01#L91',
    'map /src/boot/image.c?at=lab-01#L91',
    'struct info /src/boot/image.h?at=lab-01#L5',
  ].join(' | '),
);
same(
  to('see [one](01-one.md#a-part), [two](../README.md) and `tools/ask-qemu`', {
    path: 'handbook/README.md',
  }),
  'one /lab/01-one#a-part | two /doc/README.md | tools/ask-qemu /src/tools/ask-qemu',
);
same(
  to('```c boot/image.h:5\nmap(1);\n```', lab),
  'boot/image.h:5 /src/boot/image.h?at=lab-01#L5 | map /src/boot/image.c?at=lab-01#L91',
);
// two of our files are called main.c: then no guess, but devloop has only one
same(to('`main.c:3`', { path: 'x.md' }), '');
same(
  to("devloop's `main.c:3`, `loader.c:329–433`", { path: 'x.md' }),
  'main.c:3 /src/devloop/kernel/main.c#L3 | loader.c:329–433 /src/devloop/loader.c#L329-433',
);
same(
  to('`book/kern/devloop/build.sh:70`', { path: 'x.md' }),
  'book/kern/devloop/build.sh:70 /src/devloop/build.sh#L70',
);

// ---- source: the server says where the names are
const h = highlight(
  '#include "image.h"\nint map(int a);',
  'c',
  { path: 'boot/a.c' },
  { links: [[2, 5, 0, 1]], names: [map] },
);
same(
  h[0],
  '<span class="p">#include</span> <span class="s"><a data-in href="/src/boot/image.h">&quot;image.h&quot;</a></span>',
);
same(
  h[1].includes(
    '<a class="nm function def" data-id="boot/image.c/map" href="/src/boot/image.c#L91">map</a>',
  ),
  true,
);

// ---- every file: no text is lost, and no tag stays open
known.files = list;
const open = h => {
  const stack = [];
  for (const [, end, tag] of h.matchAll(/<(\/?)(\w+)[^>]*>/g))
    if (/^(img|hr|br|input)$/.test(tag)) continue;
    else if (!end) stack.push(tag);
    else if (stack.pop() !== tag) return true;
  return stack.length > 0;
};
let texts = 0,
  sources = 0;
for (const p of list) {
  if (!/\.(md|c|h|S|ld|sh|py|m?js|css|html)$/.test(p)) continue;
  let text;
  try {
    text = readFileSync(p, 'utf8');
  } catch {
    continue; // deleted, but not yet for git
  }
  if (p.endsWith('.md')) {
    texts++;
    for (const b of blocks(text))
      if (open(blockHTML(b, { path: p }))) same(p + ':' + b.a, 'closed tags');
  } else {
    sources++;
    const back = highlight(text, langOf(p, text), { path: p })
      .map(l => l.replace(/<[^>]+>/g, ''))
      .join('\n')
      .replace(
        /&(lt|gt|quot|#39|amp);/g,
        (m, x) => ({ lt: '<', gt: '>', quot: '"', '#39': "'", amp: '&' })[x],
      );
    if (back !== text) same(p, 'the same text');
  }
}
if (!process.exitCode)
  console.log(`text ok: ${texts} documents, ${sources} sources`);
