// browser.mjs — a browser without a window, for tests of web pages. PLAYWRIGHT
// names the folder of the playwright package; without it, one from npm's cache
// is taken.
import { existsSync, readdirSync } from 'node:fs';
import { createRequire } from 'node:module';
import { homedir } from 'node:os';
import { join } from 'node:path';

const need = createRequire(import.meta.url),
  cache = join(homedir(), '.npm/_npx'),
  packages = process.env.PLAYWRIGHT
    ? [process.env.PLAYWRIGHT]
    : (existsSync(cache) ? readdirSync(cache) : [])
        .map(d => join(cache, d, 'node_modules/playwright'))
        .filter(existsSync);
export let browser;
for (const p of packages)
  browser ??= await need(p)
    .chromium.launch()
    .catch(() => null);
if (!browser) {
  console.error('no browser: set PLAYWRIGHT to the folder of the package');
  process.exit(2);
}
