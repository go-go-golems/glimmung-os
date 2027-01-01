// What Ctrl-K finds besides texts and names: a lab by its number, and the
// commands that one looks up again and again. Enter copies a command.
import { texts } from 'marginalia';
import { COMMANDS } from './lib/commands.js';
import { numbered } from './lib/numbers.js';

const commands = f => {
  for (const [title, copy, words = ''] of COMMANDS)
    f.entry(title, { copy, side: copy, words });
  return f.start();
};

/** @type {import("marginalia").Part} */
export default s => s
  .search('Commands', commands)
  // "5" and "arm 5"
  .search('Labs by number', f => f.answer((typed, c) => {
    const [, arm, n] = /^(arm )?(?:lab )?(\d)$/i.exec(typed.trim()) ?? [];
    return n && c.get(texts(arm ? 'Labs on Arm' : 'Labs'))
      .find(numbered(arm ? 'handbook/aarch64' : 'handbook', n));
  }))
  // the sources of SQLite, QuickJS and musl come after ours
  .search('file', f => f.rank(x => (x.path.startsWith('vendor/') ? 0.3 : 1)));
