// page.mjs ADDRESS [FOLDER FOR PICTURES] — a developer's way through the
// monitor's page, in a browser without a window. The machine has to run with
// trial=hang.
import { readFileSync } from 'node:fs';
import { browser } from '../tools/browser.mjs';

const [, , address, shots] = process.argv,
  AT = `http://${address}/`,
  key = readFileSync('out/key', 'utf8').trim(),
  bad = [];
let good = 0;
const check = (ok, what) => (ok ? good++ : bad.push(what));

const page = await browser.newPage({ viewport: { width: 1200, height: 760 } });
page.setDefaultTimeout(15000);
page.on('pageerror', e => bad.push(String(e.stack).slice(0, 300)));
page.on('console', m => {
  // the browser itself reports answers such as 403 and 409
  if (m.type() === 'error' && !/status of 4/.test(m.text()))
    bad.push('console: ' + m.text());
});
page.on('request', r => {
  if (!r.url().startsWith(AT) && !r.url().startsWith('data:'))
    bad.push('a request to another site: ' + r.url());
});
const picture = name =>
  shots && page.screenshot({ path: `${shots}/page-${name}.png` });
const now = text =>
  page
    .waitForFunction(
      t => document.querySelector('#now').textContent === t,
      text,
    )
    .then(() => good++)
    .catch(async () =>
      bad.push(`not "${text}" but "${await page.textContent('#now')}"`),
    );
const said = text =>
  page
    .waitForFunction(
      t => document.querySelector('#said').textContent.includes(t),
      text,
    )
    .then(() => good++)
    .catch(() => bad.push(`it never said "${text}"`));

// without the key it shows nothing, and a wrong one does not help
await page.goto(AT);
check(await page.isVisible('#unlock'), 'it asks for the key');
check(!(await page.isVisible('#main')), 'and shows nothing before');
await picture('locked');
await page.fill('#key', 'wrong');
await page.click('#unlock button');
await page.waitForSelector('#unlock:visible');
await page.fill('#key', key);
await page.click('#unlock button');
await now('The nucleus is running');

// tools/glim open brings the key behind the "#"
await page.evaluate(() => localStorage.clear());
await page.goto('about:blank');
await page.goto(AT + '#key=' + key);
await now('The nucleus is running');
check(page.url() === AT, 'the key is not in the address any more');
await page.waitForSelector('.line.nucleus');
check(
  (await page.textContent('#lines')).includes('the network is there'),
  'the log is there',
);
await picture('running');

// it hangs, and we see where
for (let i = 0; i < 20; i++) {
  await page.click('#freeze');
  await said('Frozen');
  if ((await page.textContent('#now')).includes('trial_hang')) break;
  await page.click('#freeze');
  await said('goes on');
}
await now('The nucleus is held in trial_hang');
check(
  /trial_hang.*trial_start.*kernel_main/s.test(
    await page.textContent('#processors'),
  ),
  'the way to the place',
);
await page.fill('#at', 'the_log');
await page.click('#look button');
await page.waitForSelector('#memory:visible');
check(
  (await page.textContent('#memory')).includes('nucleus:'),
  'the memory of the_log begins with its text',
);
check(
  /the_log$/.test(await page.textContent('#place')),
  'a variable has its own name: ' + (await page.textContent('#place')),
);
await picture('held');
await page.fill('#at', 'no_such_name');
await page.click('#look button');
await page.waitForSelector('#place.wrong');
check(
  (await page.textContent('#place')).includes('nothing called no_such_name'),
  'an unknown name',
);

// the history, in the place of the log
await page.click('#to-history');
await page.waitForSelector('#rows td');
check(!(await page.isVisible('#lines')), 'the log makes room for it');
check(
  (await page.textContent('#rows')).includes('trial=hang'),
  'the runs, with their settings',
);
check(
  (await page.textContent('#kept')) === 'Only in memory',
  'there is no card: ' + (await page.textContent('#kept')),
);
await page.click('text=Where each run stood');
await page.waitForFunction(() =>
  /trial_hang \+ \d+.*trial_start/s.test(
    document.querySelector('#rows').textContent,
  ),
);
await picture('history');
await page.fill('#question', 'delete from events');
await page.click('#ask button[type=submit]');
await page.waitForSelector('#answered.wrong');
check(
  (await page.textContent('#answered')).includes('not authorized'),
  'only questions: ' + (await page.textContent('#answered')),
);
await page.fill('#question', "select '<img src=x onerror=alert(1)>' as x");
await page.press('#question', 'Control+Enter');
await page.waitForFunction(() =>
  document.querySelector('#rows td')?.textContent.startsWith('<img'),
);
const [file] = await Promise.all([
  page.waitForEvent('download'),
  page.click('#save'),
]);
check(
  readFileSync(await file.path()).subarray(0, 15).toString() ===
    'SQLite format 3',
  'the file is a database',
);
await page.click('#to-log');
check(await page.isVisible('#lines'), 'back to the log');

// the same nucleus with another trial crashes, and the page says why
await page.fill('#settings', 'trial=null');
await page.click('#again');
// on AArch64 this line has a label of its own
const place = process.env.NUCLEUS?.includes('arm64') ? 'fault_null' : 'trial_null';
await now(`The nucleus crashed in ${place}`);
check(
  (await page.textContent('#why')).includes('writing to 10'),
  'the reason of the crash',
);
check(
  /(rax|x0 ) [0-9a-f]{16}/.test(await page.textContent('#lines')),
  'the registers are in the log',
);
await page.click('.line.nucleus.bad .address');
await page.waitForFunction(
  (place) =>
    new RegExp(place + ' \\+ \\d').test(document.querySelector('#lines').textContent),
  place,
);
await picture('crashed');
await page.emulateMedia({ colorScheme: 'dark' });
await picture('crashed-dark');
await page.setViewportSize({ width: 420, height: 900 });
await picture('narrow');
check(
  await page.evaluate(
    () => document.documentElement.scrollWidth <= innerWidth,
  ),
  'nothing sticks out on a narrow screen',
);
await page.setViewportSize({ width: 1200, height: 760 });

// a file that is no nucleus is refused, and a good one starts
await page.setInputFiles('#file', 'tests/page.mjs');
await said('Refused: this is not an ELF file');
await page.fill('#settings', 'trial=none');
await page.setInputFiles('#file', process.env.NUCLEUS ?? 'out/nucleus.elf');
await now('The nucleus is running');
await said('Start 3 has begun');
check(!(await page.isVisible('#why')), 'the old reason is gone');

// one click on "Restart machine" does nothing yet
await page.click('#reset');
check(
  (await page.textContent('#reset')) === 'Yes, restart it',
  'it asks once more',
);

// two clicks do. Then the old log is gone, also if the new machine has been on
// for longer than the old one
await page.click('#reset');
await said('The machine restarts');
await page.waitForTimeout(300);
await page.evaluate(() => (state.milliseconds = 0));
await page.waitForFunction(() =>
  document.querySelector('#facts').textContent.includes('of boot 2'),
);
await page.waitForSelector('.line.nucleus');
check(
  !(await page.textContent('#lines')).includes('boot 1,'),
  'the log of the machine before the restart is gone',
);
await browser.close();
for (const b of bad) console.log('FAILED ' + b);
console.log(`page: ${good} checks passed, ${bad.length} failed`);
process.exit(bad.length ? 1 : 0);
