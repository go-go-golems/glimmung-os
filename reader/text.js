// text.js — text into HTML: highlighted source, Markdown, and links from the
// names and files that a text mentions. Text from files and comments is escaped
// here, before it becomes HTML.
//
// "ctx" says where a text comes from and what its words mean:
//   path     the file it is in
//   at       the lab whose source it talks about, such as lab-01, or ''
//   meaning  {word: {id, path, line, kind}} for names of our source
//   old      the same for names that only devloop has
import { instruction, manual, register } from './manuals.js';
export const known = { files: [], old: [], tagged: {} };
export const OLD = 'devloop/';

export const esc = s =>
  String(s).replace(
    /[&<>"']/g,
    c =>
      ({
        '&': '&amp;',
        '<': '&lt;',
        '>': '&gt;',
        '"': '&quot;',
        "'": '&#39;',
      })[c],
  );

// An element as HTML: tag('a.dim', { href }, inner, ...). Values of attributes
// are escaped here; "inner" is HTML already. What is false or null is left out.
export function tag(what, attrs = {}, ...inner) {
  const [name, ...classes] = what.split('.'),
    all = { class: classes.filter(Boolean).join(' '), ...attrs },
    text = Object.entries(all)
      .filter(([, v]) => v !== '' && v !== false && v != null)
      .map(([k, v]) => (v === true ? ' ' + k : ` ${k}="${esc(v)}"`))
      .join(''),
    html = inner.flat(9).filter(x => x || x === 0);
  return `<${name}${text}>${html.join('')}</${name}>`;
}

// ---- addresses
const enc = p => p.split('/').map(encodeURIComponent).join('/');
const lineHash = (a, b) => (a ? `#L${a}${b && +b !== +a ? '-' + b : ''}` : '');
const asOf = (at, path) => (at && !path.startsWith(OLD) ? '?at=' + at : '');
// a file as it is, line by line
export const rawURL = (p, a, b, at) =>
  '/src/' + enc(p) + asOf(at, p) + lineHash(a, b);
// the page for a file: a lab, a document to read, or source
export const srcURL = (p, a, b, at) => {
  const lab = /^handbook\/(\d\d-[\w-]+)\.md$/.exec(p);
  if (lab) return '/lab/' + lab[1] + lineHash(a, b);
  if (p.endsWith('.md') && !p.startsWith(OLD))
    return '/doc/' + enc(p) + lineHash(a, b);
  return rawURL(p, a, b, at);
};
export const nameURL = (n, at) => '/name/' + enc(n.id) + asOf(at, n.path);

// ---- the files and names that a text mentions
const EARLIER = /^(?:.*\/)?book\/kern\/devloop\//;
const FILE =
  /((?:[\w.-]+\/)*[\w.-]*[\w-]\.(?:c|h|S|ld|py|sh|md|mjs|js|css|html|txt|cfg)\b)(?::(\d+)(?:[-–](\d+))?((?:,\d+(?:[-–]\d+)?)*))?/g;
// Which file a text means by p: ours, if there is one; devloop's, if the text
// around it speaks of devloop, or if only devloop has it.
export function pick(p, ctx, old) {
  if (EARLIER.test(p)) p = p.replace(EARLIER, OLD);
  const ours = (ctx.at && known.tagged[ctx.at]) || known.files,
    end = '/' + p.replace(/^\.\//, '');
  if (ours.includes(p) || known.old.includes(p)) return p;
  const near = (ctx.path || '').split('/').slice(0, -1).join('/') + end,
    mine = ours.filter(x => x.endsWith(end)),
    depth = x => x.split('/').length,
    theirs = known.old
      .filter(x => x.endsWith(end) && !x.startsWith(OLD + 'vendor/'))
      .sort((a, b) => depth(a) - depth(b));
  if ((ctx.path || '').startsWith(OLD))
    return known.old.includes(near) ? near : theirs[0];
  if (ours.includes(near)) return near;
  if (old && theirs.length) return theirs[0];
  if (mine.length) return mine.length === 1 ? mine[0] : '';
  return theirs.length === 1 ? theirs[0] : '';
}
const has = (o, w) => (o && Object.hasOwn(o, w) ? o[w] : null);
const meant = (w, ctx, old) =>
  has(ctx.meaning, w) || (old && has(ctx.old, w)) || null;
// [[from, to, address, name]]: "code" is for text between `backquotes`, where a
// name needs no () behind it
function refs(text, ctx, code, old) {
  const out = [],
    add = (a, b, url, n) => out.push([a, b, url, n]);
  for (const m of text.matchAll(FILE)) {
    const p = pick(m[1], ctx, old);
    if (!p) continue;
    const more = m[4] || '';
    let at = m.index + m[0].length - more.length;
    add(m.index, at, srcURL(p, m[2], m[3], ctx.at));
    for (const x of more.split(',').slice(1)) {
      const [a, b] = x.split(/[-–]/);
      add(at + 1, at + 1 + x.length, srcURL(p, a, b, ctx.at));
      at += 1 + x.length;
    }
  }
  // tools/ask-qemu has no ending that could tell what it is
  const plain = code && /^[\w-]+\/[\w./-]+/.exec(text)?.[0];
  if (plain && !out.length && known.files.includes(plain))
    add(0, plain.length, srcURL(plain, 0, 0, ctx.at));
  const NAMES = /\b(struct|union|enum) (\w+)|\b([A-Za-z_]\w*)\(|^(\w+)$/g;
  for (const m of text.matchAll(NAMES)) {
    const w = m[2] || m[3] || m[4],
      n = meant(w, ctx, old);
    if (!n || (m[2] && n.kind !== 'type')) continue;
    if (m[3] && !code && text[m.index + w.length + 1] !== ')') continue;
    if (m[4] && (!code || (n.kind === 'variable' && !w.includes('_'))))
      continue;
    const at = n.path.startsWith(OLD) ? '' : ctx.at;
    add(
      m.index,
      m.index + m[0].length - (m[3] ? 1 : 0),
      srcURL(n.path, n.line, 0, at),
      n,
    );
  }
  // registers, and instructions at the beginning of a piece of code
  for (const m of text.matchAll(/\b[A-Z][A-Z\d_]+\b/g))
    if (register(m[0]))
      add(m.index, m.index + m[0].length, '', { manual: register(m[0]) });
  if (code)
    for (const m of text.matchAll(/(?<=^|; ?)[a-z]+\d?(?![\w(.\/-])/g))
      if (instruction(m[0]))
        add(m.index, m.index + m[0].length, '', { manual: m[0] });
  out.sort((x, y) => x[0] - y[0]);
  return out.filter((x, i) => !i || x[0] >= out[i - 1][1]);
}
// a register or an instruction: to the manual, in a window of its own
const reg = name =>
  `<a class="reg" data-reg="${name}" href="${esc(manual(name).url)}"` +
  ' target="_blank" rel="noopener noreferrer">';
const open = ([, , url, n], ctx, cls = '') =>
  n?.manual
    ? reg(n.manual)
    : `<a data-in${cls} href="${esc(url)}"${
    n ? ` data-id="${esc(n.id)}" data-at="${esc(ctx.at || '')}"` : ''
  }>`;
function linked(text, ctx, code, old) {
  let h = '',
    at = 0;
  for (const r of refs(text, ctx, code, old)) {
    h += esc(text.slice(at, r[0])) + open(r, ctx);
    h += esc(text.slice(r[0], r[1])) + '</a>';
    at = r[1];
  }
  return h + esc(text.slice(at));
}

// ---- highlighting: one pass over a file, by language
const KW =
  'break case continue default do else enum extern for goto if inline return sizeof static struct switch typedef union volatile while const register asm __asm__ __attribute__';
const TY =
  'void char short int long signed unsigned float double u8 u16 u32 u64 s8 s16 s32 s64 i8 i16 i32 i64 size_t wide va_list';
const PY =
  'and as assert async await break class continue def del elif else except finally for from global if import in is lambda nonlocal not or pass raise return try while with yield None True False';
const SH =
  'if then else elif fi for in do done while until case esac function return exit set export local shift trap eval exec cd echo printf';
const JS =
  'break case catch class const continue default delete do else export extends finally for function if import in instanceof let new of return switch this throw try typeof var void while async await null true false undefined';
const words = s => new Set(s.split(' '));
const NUM =
    /\b0[xX][0-9a-fA-F]+[uUlL]*\b|\b\d[\d_]*(?:\.\d+)?(?:[eE][+-]?\d+)?[uUlLfF]*\b/y,
  ID = /[A-Za-z_$][\w$]*/y;
const STR = /"(?:\\[\s\S]|[^"\\\n])*"|'(?:\\[\s\S]|[^'\\\n])*'/y;
const LANG = {
  c: {
    rules: [
      ['c', /\/\*[\s\S]*?(?:\*\/|$)|\/\/[^\n]*/y],
      ['s', STR],
      ['p', /^[ \t]*#[ \t]*\w+(?:[ \t]*<[^>\n]*>)?/my],
      ['n', NUM],
    ],
    kw: words(KW),
    ty: words(TY),
  },
  asm: {
    rules: [
      [
        'c',
        /\/\*[\s\S]*?(?:\*\/|$)|\/\/[^\n]*|#(?!\s*(?:define|include|if|ifdef|ifndef|else|endif|undef)\b)[^\n]*/y,
      ],
      ['s', STR],
      ['p', /^[ \t]*#[ \t]*\w+/my],
      ['p', /\.[a-z]\w*/y],
      ['k', /%[a-z]\w*/y],
      ['n', /\$?(?:0x[0-9a-fA-F]+|\b\d+)\b/y],
    ],
    kw: new Set(),
    ty: new Set(),
  },
  py: {
    rules: [
      ['s', /[rbfRBF]{0,2}(?:"""[\s\S]*?(?:"""|$)|'''[\s\S]*?(?:'''|$))/y],
      ['c', /#[^\n]*/y],
      [
        's',
        /[rbfRBF]{0,2}"(?:\\[\s\S]|[^"\\\n])*"|[rbfRBF]{0,2}'(?:\\[\s\S]|[^'\\\n])*'/y,
      ],
      ['p', /^[ \t]*@[\w.]+/my],
      ['n', NUM],
    ],
    kw: words(PY),
    ty: new Set(),
  },
  sh: {
    rules: [
      ['c', /(?<![\w$"'{\\])#[^\n]*/y],
      ['s', /"(?:\\[\s\S]|[^"\\])*"|'[^']*'/y],
      ['p', /\$(?:\{[^}\n]*\}|\w+|[@#?*$!-])/y],
      ['n', /(?<![\w.\/-])\d+\b/y],
    ],
    kw: words(SH),
    ty: new Set(),
  },
  js: {
    rules: [
      ['c', /\/\*[\s\S]*?(?:\*\/|$)|\/\/[^\n]*/y],
      ['s', /`(?:\\[\s\S]|[^`\\])*`/y],
      ['s', STR],
      ['n', NUM],
    ],
    kw: words(JS),
    ty: new Set(),
  },
  css: {
    rules: [
      ['c', /\/\*[\s\S]*?(?:\*\/|$)/y],
      ['s', STR],
    ],
    kw: new Set(),
    ty: new Set(),
  },
  text: { rules: [], kw: new Set(), ty: new Set() },
};
export const langOf = (p, text) => {
  const e = p.split('.').pop();
  return (
    {
      c: 'c',
      h: 'c',
      ld: 'c',
      dts: 'c',
      S: 'asm',
      s: 'asm',
      py: 'py',
      sh: 'sh',
      js: 'js',
      mjs: 'js',
      css: 'css',
    }[e] || (/^#!.*\bsh\b/.test(text || '') ? 'sh' : 'text')
  );
};

// The lines of a source text. f.links has the place of every name, as the
// server found it. A piece of code in a document has none: there a word is
// looked up in ctx.meaning.
export function highlight(text, lang, ctx, f = {}) {
  const L = LANG[lang],
    lines = [''],
    spots = new Map((f.links || []).map(x => [x[0] + ':' + x[1], x]));
  let from = 0; // where the current line begins in the text
  const put = (open, s, close) =>
    s.split('\n').forEach((x, i) => {
      if (i) lines.push('');
      if (x) lines[lines.length - 1] += open + esc(x) + close;
    });
  const comment = (s, open_, close) => {
    let at = 0;
    for (const r of refs(s, ctx, false, false)) {
      put(open_, s.slice(at, r[0]), close);
      put(open_ + open(r, ctx), s.slice(r[0], r[1]), '</a>' + close);
      at = r[1];
    }
    put(open_, s.slice(at), close);
  };
  const included = s => {
    // the file that #include "names" stands for
    const line = text.slice(text.lastIndexOf('\n', i) + 1, i),
      up = ctx.path.split('/').slice(0, -1);
    if (!/^\s*#\s*include\s*$/.test(line)) return '';
    for (const x of s.slice(1, -1).split('/'))
      if (x === '..') up.pop();
      else if (x !== '.') up.push(x);
    const p = up.join('/');
    return known.files.includes(p) || known.old.includes(p) ? p : '';
  };
  const name = (w, i) => {
    const s = spots.get(lines.length + ':' + (i - from + 1));
    if (s) {
      const n = f.names[s[2]],
        url = srcURL(n.path, n.line, 0, ctx.at);
      return put(
        `<a class="nm ${n.kind}${s[3] ? ' def' : ''}"` +
          ` data-id="${esc(n.id)}" href="${esc(url)}">`,
        w,
        '</a>',
      );
    }
    if (L.kw.has(w)) return put('<span class="k">', w, '</span>');
    if (L.ty.has(w)) return put('<span class="t">', w, '</span>');
    const n = !f.links && meant(w, ctx),
      call = /^\s*\(/.test(text.slice(i + w.length, i + w.length + 3));
    if (n && (call || ['type', 'macro', 'constant'].includes(n.kind)))
      return put(
        open([0, 0, srcURL(n.path, n.line, 0, ctx.at), n], ctx, ' class="nm"'),
        w,
        '</a>',
      );
    const before = text.slice(from, i),
      r =
        (lang === 'asm' || lang === 'c') && /_el\d$/i.test(w)
          ? register(w)
          : lang === 'asm' && /(^|[:;])\s*$/.test(before) && instruction(w);
    put(r ? reg(r) : '', w, r ? '</a>' : '');
  };
  // the instructions in the strings of __asm__
  const inAsm = (s, o) => {
    let at = 0;
    const NAMES =
      /(?<=%%)cr\d\b|\b[a-z]\w*_el\d\b|(?<=^"|; ?|\\[nt])[a-z]+\d?(?![\w(])/g;
    for (const m of s.matchAll(NAMES)) {
      const r =
        register(m[0]) || register(m[0].toUpperCase()) || instruction(m[0]);
      if (!r) continue;
      put(o, s.slice(at, m.index), '</span>');
      put(o + reg(r), m[0], '</a></span>');
      at = m.index + m[0].length;
    }
    put(o, s.slice(at), '</span>');
  };
  let i = 0,
    plain = '';
  const flush = () => {
    if (plain) put('', plain, '');
    plain = '';
  };
  const step = s => {
    i += s.length;
    const n = s.lastIndexOf('\n');
    if (n >= 0) from = i - s.length + n + 1;
  };
  if (lang === 'text') {
    comment(text, '', '');
    return lines;
  }
  outer: while (i < text.length) {
    for (const [cls, re] of L.rules) {
      re.lastIndex = i;
      const m = re.exec(text);
      if (!m || !m[0]) continue;
      flush();
      const o = `<span class="${cls}">`,
        file = cls === 's' && lang === 'c' && included(m[0]);
      if (cls === 'c') comment(m[0], o, '</span>');
      else if (file)
        put(
          `${o}<a data-in href="${srcURL(file, 0, 0, ctx.at)}">`,
          m[0],
          '</a></span>',
        );
      else if (
        lang === 'c' &&
        cls === 's' &&
        text.lastIndexOf('__asm__', i) > text.lastIndexOf(');', i)
      )
        inAsm(m[0], o);
      else if (lang === 'asm' && cls === 'k' && /^%cr\d$/.test(m[0]))
        put(o + reg(register(m[0].slice(1).toUpperCase())), m[0], '</a></span>');
      else put(o, m[0], '</span>');
      step(m[0]);
      continue outer;
    }
    ID.lastIndex = i;
    const w = ID.exec(text);
    if (w) {
      flush();
      name(w[0], i);
      i += w[0].length;
      continue;
    }
    plain += text[i];
    step(text[i]);
  }
  flush();
  return lines;
}

// ---- Markdown: the part of it that documents and comments use
// Where a link in a document leads: a relative one to a file of the repository
function target(url, ctx) {
  const own =
    /^(?:http:\/\/(?:127\.0\.0\.1|localhost):8767)?(\/(?!\/).*)$/.exec(url);
  if (own) return { in: own[1] };
  if (/^https?:\/\//.test(url)) return { out: url };
  if (/^[\w+.-]+:/.test(url) || !ctx.path) return null;
  const [path, hash = ''] = url.split('#'),
    at = ctx.path.split('/').slice(0, -1);
  if (!path) return { in: srcURL(ctx.path) + '#' + hash };
  for (const x of path.split('/'))
    if (x === '..') at.pop();
    else if (x && x !== '.') at.push(x);
  let p = at.join('/');
  if (known.files.includes(p + '/README.md')) p += '/README.md';
  if (!known.files.includes(p)) return null;
  const l = /^L(\d+)(?:-L?(\d+))?$/.exec(hash);
  return {
    in: srcURL(p, l?.[1], l?.[2], ctx.at) + (hash && !l ? '#' + hash : ''),
  };
}
function picture(url, ctx) {
  const t = /\.(png|jpe?g|gif|webp|svg)$/i.test(url) && target(url, ctx);
  return t?.in ? t.in.replace(/^\/src\//, '/picture/').replace(/\?.*/, '') : '';
}
// [[NOTE]] or [[NOTE|words]], as Obsidian writes it: a report that we have too
function note(name, words) {
  const own = name.split(' - ').pop(),
    end = '-' + slug(own) + '.md',
    p = known.files.find(x => x.startsWith('reports/') && x.endsWith(end));
  return anchor(p && { in: srcURL(p) }, esc(words || own));
}
const OUT = { target: '_blank', rel: 'noopener noreferrer' };
const anchor = (t, inner) =>
  !t
    ? inner
    : t.in
      ? tag('a', { href: t.in, 'data-in': true }, inner)
      : tag('a', { href: t.out, ...OUT }, inner);
// one line: `code`, **bold**, *italics*, [links](to), files and names. A link's
// own text gets no links inside it
function inline(s, ctx, old, inLink) {
  const parts = [],
    keep = h => '\u0001' + (parts.push(h) - 1) + '\u0002',
    refs = (t, code) => (inLink ? esc(t) : linked(t, ctx, code, old));
  // what must stay in one piece is cut out first and put back at the end
  let h = s
    .replace(/[\u0001\u0002]/g, '')
    .replace(
      /(`[^`]+`)|!?\[((?:`[^`]*`|[^\]`])+)\]\(([^()\s]+)\)|(https?:\/\/[^\s<)`]*[^\s<)`.,:;!?])|\[\[([^\]|]+)(?:\|([^\]]+))?\]\]/g,
      (m, code, text, url, bare, name, words) => {
        if (name) return keep(note(name, words));
        if (code) return keep(`<code>${refs(code.slice(1, -1), true)}</code>`);
        if (bare) return keep(anchor(target(bare, ctx), esc(bare)));
        const shown = m[0] === '!' && picture(url, ctx);
        return keep(
          shown
            ? `<img src="${esc(shown)}" alt="${esc(text)}" loading="lazy">`
            : anchor(target(url, ctx), inline(text, ctx, old, true)),
        );
      },
    );
  h = refs(h, false)
    .replace(/\*\*([^*]+)\*\*/g, '<b>$1</b>')
    .replace(/(^|[\s(])\*([^\s*](?:[^*]*[^\s*])?)\*(?![\w*])/g, '$1<i>$2</i>');
  return h.replace(/\u0001(\d+)\u0002/g, (m, i) => parts[i]);
}
export const oneLine = (text, ctx = {}) =>
  inline(text, ctx, /devloop/i.test(text));
// a comment: Markdown too, but a new line stays one
export const rich = (text, ctx = {}) =>
  blocks(text, true)
    .map(b => partHTML(b, ctx, false))
    .join('');
// the lines between two --- at the top of a document: how many there are
export const frontLines = ls =>
  ls[0] === '---' ? ls.indexOf('---', 1) + 1 : 0;
// A document, block by block. A comment has nothing hidden: neither lines at
// its top nor <!-- -->. Some of these say for which processor the text is from there
// on: <!-- x86 -->, <!-- arm --> and <!-- both -->
export function blocks(text, comment) {
  const out = [],
    ls = text.split('\n');
  let i = comment ? 0 : frontLines(ls),
    only = '';
  const add = (kind, a, more) =>
    out.push({ kind, a: a + 1, b: i, ...(only && { only }), ...more });
  while (i < ls.length) {
    const a = i,
      l = ls[i];
    if (!l.trim() || (!comment && /^<!--.*-->\s*$/.test(l))) {
      const m = /^<!-- (x86|arm|both) -->/.exec(l);
      if (m) only = m[1] === 'both' ? '' : m[1];
      i++;
      continue;
    }
    if (l.startsWith('```')) {
      i++;
      while (i < ls.length && !ls[i].startsWith('```')) i++;
      i++;
      const text = ls.slice(a + 1, i - 1).join('\n');
      i = Math.min(i, ls.length);
      add('code', a, { info: l.slice(3).trim(), text });
      continue;
    }
    const h = /^(#{1,6}) (.*)/.exec(l);
    if (h) {
      i++;
      add('h' + Math.min(h[1].length, 4), a, { text: h[2] });
      continue;
    }
    if (/^(-{3,}|\*{3,})\s*$/.test(l)) {
      i++;
      add('hr', a, { text: '' });
      continue;
    }
    if (l.startsWith('|') && /^\|[\s:|-]+$/.test(ls[i + 1] || '')) {
      while (i < ls.length && ls[i].startsWith('|')) i++;
      add('table', a, { text: ls.slice(a, i).join('\n') });
      continue;
    }
    if (l.startsWith('>')) {
      while (i < ls.length && ls[i].startsWith('>')) i++;
      const t = ls.slice(a, i).map(x => x.replace(/^> ?/, ''));
      add('quote', a, { text: t.join('\n') });
      continue;
    }
    // inside a paragraph only "1." begins a list: a line can start with "571."
    const kind = /^[-*] /.test(l) ? 'ul' : /^\d+\. /.test(l) ? 'ol' : 'p';
    while (
      i < ls.length &&
      ls[i].trim() &&
      !/^(```|#{1,6} )/.test(ls[i]) &&
      (kind !== 'p' || i === a || !/^([-*] |1\. |\||>)/.test(ls[i])) &&
      (kind !== 'ul' || i === a || !/^1\. /.test(ls[i])) &&
      (kind !== 'ol' || i === a || !/^[-*] /.test(ls[i]))
    )
      i++;
    add(kind, a, { text: ls.slice(a, i).join('\n') });
  }
  return out;
}
// a list, and the lists inside its items
function listHTML(text, one) {
  const m = /^(\d+)\. /.exec(text),
    kind = m ? 'ol' : 'ul',
    items = text.split(/\n(?=[-*] |\d+\. )/).map(l => {
      const ls = l.replace(/^([-*]|\d+\.) /, '').split('\n'),
        k = ls.findIndex((x, i) => i && /^\s+([-*]|\d+\.) /.test(x)),
        own = (k < 0 ? ls : ls.slice(0, k)).join(' '),
        sub = k < 0 ? [] : ls.slice(k),
        by = sub.length ? /^\s*/.exec(sub[0])[0].length : 0,
        box = /^\[([ xX])\] /.exec(own);
      return (
        `<li${box ? ` class="task${box[1] === ' ' ? '' : ' done'}"` : ''}>` +
        one(own.replace(/^\[[ xX]\] /, '').replace(/\s*<!--.*?-->/g, '')) +
        (k < 0 ? '' : listHTML(sub.map(x => x.slice(by)).join('\n'), one)) +
        '</li>'
      );
    });
  return tag(kind, { start: m && m[1] !== '1' && m[1] }, items);
}
function tableHTML(text, one) {
  // a | inside `code` or after a backslash belongs to the cell
  const cells = l =>
    (l.replace(/^\||\|\s*$/g, '').match(/(?:\\\||`[^`]*`|[^|])+/g) || []).map(
      c => one(c.trim().replaceAll('\\|', '|')),
    );
  const [head, line, ...body] = text.split('\n'),
    num = line
      .replace(/^\||\|\s*$/g, '')
      .split('|')
      .map(c => (/-:\s*$/.test(c) ? ' class="num"' : '')),
    row = (l, t) =>
      '<tr>' +
      cells(l)
        .map((c, i) => `<${t}${num[i] || ''}>${c}</${t}>`)
        .join('') +
      '</tr>';
  const rows = body.map(l => row(l, 'td'));
  return tag(
    'div.tw',
    {},
    tag('table', {}, tag('thead', {}, row(head, 'th')), tag('tbody', {}, rows)),
  );
}
export const slug = s =>
  s
    .toLowerCase()
    .replace(/[^\w\s-]/g, '')
    .trim()
    .replace(/\s+/g, '-');
export const blockHTML = (b, ctx = {}) => partHTML(b, ctx, true);
function partHTML(b, ctx, join) {
  const old = /devloop/i.test(b.text),
    one = s => inline(join ? s.replace(/\s*\n\s*/g, ' ') : s, ctx, old);
  if (b.kind === 'code') {
    // ```mermaid and ```svg are drawn. The words behind that are the caption.
    // As an image, an SVG cannot run anything, not even one from a comment
    const drawn = /^(mermaid|svg)\b\s*(.*)$/.exec(b.info);
    if (drawn)
      return tag(
        'figure.drawn',
        {},
        drawn[1] === 'svg'
          ? tag('img', {
              src: 'data:image/svg+xml,' + encodeURIComponent(b.text),
              alt: drawn[2] || 'A drawing',
            }).replace('</img>', '')
          : `<mermaid-picture><pre>${esc(b.text)}</pre></mermaid-picture>`,
        drawn[2] && tag('figcaption', {}, one(drawn[2])),
      );
    // ```c boot/image.c:90   the code is from there
    const [lang, from] = b.info.split(/\s+/),
      m = /^(.*?)(?::(\d+)(?:[-–](\d+))?)?$/.exec(from || ''),
      path = from && pick(m[1], ctx, /devloop/.test(from)),
      known_ = LANG[lang] ? lang : langOf('x.' + lang),
      body = highlight(b.text, known_, ctx).join('\n');
    return (
      (path
        ? tag(
            'a.from',
            { 'data-in': true, href: srcURL(path, m[2], m[3], ctx.at) },
            esc(from),
          )
        : '') + `<pre><code>${body}</code></pre>`
    );
  }
  if (b.kind === 'hr') return '<hr>';
  if (b.kind === 'ul' || b.kind === 'ol') return listHTML(b.text, one);
  if (b.kind === 'table') return tableHTML(b.text, one);
  if (b.kind === 'quote') {
    // > [!summary] and the like can be folded, and may have a title behind it
    const [all, name, title] = /^\[!(\w+)\][+-]? *(.*)\s*/.exec(b.text) || [''],
      inner = blocks(b.text.slice(all.length), true)
        .map(x => partHTML(x, ctx, join))
        .join('');
    return name
      ? tag(
          'details.callout',
          { open: true },
          tag('summary', {}, one(title || name[0].toUpperCase() + name.slice(1))),
          inner,
        )
      : `<blockquote>${inner}</blockquote>`;
  }
  // a picture alone is a figure, and the text in the brackets its caption
  const alone = /^!\[([^\]]+)\]\([^()\s]+\)$/.exec(b.text.trim());
  if (alone && one(b.text).startsWith('<img'))
    return tag('figure', {}, one(b.text), tag('figcaption', {}, one(alone[1])));
  return `<${b.kind}>${one(b.text)}</${b.kind}>`;
}

export const when = ts => {
  const d = new Date(ts * 1000),
    t = d.toLocaleTimeString([], { hour: '2-digit', minute: '2-digit' });
  return d.toDateString() === new Date().toDateString()
    ? t
    : d.toLocaleDateString([], { day: 'numeric', month: 'short' }) + ', ' + t;
};
