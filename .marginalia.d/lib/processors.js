// A file in a folder x86_64/ or aarch64/ is for one processor. Many names exist
// in both.
const X86 = '/x86_64/', ARM = '/aarch64/';

/** Is this symbol for one processor only? */
export const inFolder = ({ path }) => path.includes(X86) || path.includes(ARM);

/** "arch/x86_64/traps.h:47", which the page makes a link of */
export const place = s => `\`${s.path}:${s.line}\``;

/** The names that both have: [{ name, part: "arch", x86, arm }] */
export function pairs(all) {
  const find = (folder, name, part) => all.find(s => s.name === name &&
    s.path.startsWith(part + folder));
  const seen = new Set(), found = [];
  for (const x86 of all) {
    const [part, rest] = x86.path.split(X86), key = `${part} ${x86.name}`;
    if (!rest || seen.has(key)) continue;
    seen.add(key);
    const arm = find(ARM, x86.name, part);
    if (arm) found.push({ name: x86.name, part, x86, arm });
  }
  return found;
}

/** The same name for the other processor: { on, symbol }, or null */
export function other({ name, path }, all) {
  const [from, to, on] = path.includes(X86)
    ? [X86, ARM, 'AArch64'] : [ARM, X86, 'x86-64'];
  const part = path.split(from)[0] + to;
  const symbol = all.find(s => s.name === name && s.path.startsWith(part));
  return symbol ? { on, symbol } : null;
}

/** Is this text about AArch64 alone? It says so at its beginning, and a text of
 * a ticket by the name of the ticket. How often it names files for AArch64 is
 * no sign: lab 1 does it more often than for x86-64, and is about both. */
export function aboutArm(text) {
  const beginning = text.slice(0, 600);
  const about = /^Ticket: (.*)$/m.exec(beginning)?.[1] ?? beginning;
  return /\b(arm|arm64|aarch64)\b/i.test(about) && !/\bx86/i.test(about);
}

/** Which symbol a word in a text means, if both processors have it: the one for
 * x86-64, which leads, unless the text is about AArch64. Without this, it is
 * the first that Marginalia knows: for x86-64 with clang, which reads that
 * build, and without clang the first by path, for AArch64. */
export function inThisText(word, all, text) {
  const [first] = all;
  if (!inFolder(first)) return first;
  const folder = aboutArm(text) ? ARM : X86;
  return all.find(s => s.path.includes(folder) && s.kind === first.kind) ??
    first;
}
