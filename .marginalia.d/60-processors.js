// The page "Processors": what exists once for each of them. And on the card of
// such a name, where the other one is.
import { symbols } from 'marginalia';
import { inFolder, other, pairs, place } from './lib/processors.js';

const own = symbols('{arch,boot,lib,monitor,nucleus,programs}/**')
  .where(inFolder);

// "arch/x86_64/traps.h" and "arch/aarch64/traps.h" are about the same
const about = part => c => pairs(c.get(own)).filter(p => p.part === part);

const table = part => c => {
  const rows = about(part)(c).map(({ name, x86, arm }) =>
    `| \`${name}\` | ${place(x86)} | ${place(arm)} |`);
  return ['| Name | x86-64 | AArch64 |', '|---|---|---|', ...rows].join('\n');
};

/** @type {import("marginalia").Part} */
export default s => s
  .page('Processors', p => p
    .at('/processors')
    .about('The names that exist once for x86-64 and once for AArch64. ' +
      'Everything else is the same source for both.')
    .text('Which header asks for what, and why it is done like this, is in ' +
      '[arch/README.md](/doc/arch/README.md).')
    .section('What every kernel uses', x => x.text(table('arch')))
    .section('What the nucleus uses', x => x.text(table('nucleus')))
    .section('What the monitor uses', x => x.text(table('monitor'))))
  .card('symbol', c => c
    .where(inFolder)
    .own()
    .text((x, { get }) => {
      const there = other(x, get(own));
      return there && `On ${there.on}: ${place(there.symbol)}`;
    }));
