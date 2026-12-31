// The focus lock in a real Chromium. focus_lock_test.js drives the background
// through a stubbed browser API, which accepts any rule it is handed; the real
// one compiles each regexFilter with RE2 under a 2 KB memory limit and refuses
// the whole update when one is over. That is how a shared allow list came to
// hold nothing back while the badge said Locked. So here the extension is
// loaded unpacked, a stand-in cube on 127.0.0.1 reports a running work timer,
// and pages are actually opened: a site the list does not name must land on
// the pause page, a site it names and the cube's own address must not.
//
//     node tests/focus_lock_browser_test.js
//
// Needs Playwright's Chromium (npm i playwright && npx playwright install
// chromium). The full browser, not the headless shell, which loads no
// extensions. Host access is granted in a temporary copy of the manifest, as
// the owner grants it at Save.
const fs = require('fs'), os = require('os'), path = require('path'), http = require('http');
const assert = require('assert');
const { chromium } = require('playwright');

const src = path.join(__dirname, '..', 'web', 'focus-extension');
const tmp = fs.mkdtempSync(path.join(os.tmpdir(), 'focus-lock-'));
const ext = path.join(tmp, 'ext');
fs.cpSync(src, ext, { recursive: true });
const manifest = JSON.parse(fs.readFileSync(path.join(ext, 'manifest.json'), 'utf8'));
manifest.host_permissions = manifest.optional_host_permissions;
fs.writeFileSync(path.join(ext, 'manifest.json'), JSON.stringify(manifest));

const answer = { focus: true, active: true, timing: true, paused: false, break: false,
  phase: 'running', endsInSec: 1200, activity: 'Deep', side: 1 };
const cube = http.createServer((req, res) => {
  res.writeHead(200, { 'Content-Type': req.url.startsWith('/focus.json') ? 'application/json' : 'text/html' });
  res.end(req.url.startsWith('/focus.json') ? JSON.stringify(answer) : '<p>cube</p>');
});

(async () => {
  await new Promise((r) => cube.listen(0, '127.0.0.1', r));
  const origin = 'http://127.0.0.1:' + cube.address().port;
  const ctx = await chromium.launchPersistentContext(path.join(tmp, 'profile'), {
    headless: true, channel: 'chromium',
    args: ['--disable-extensions-except=' + ext, '--load-extension=' + ext],
  });
  try {
    let [sw] = ctx.serviceWorkers();
    if (!sw) sw = await ctx.waitForEvent('serviceworker');
    const refused = [];
    sw.on('console', (m) => { if (/refused/i.test(m.text())) refused.push(m.text()); });

    // Every pattern the lock can hand the browser, asked one by one, so a
    // failure names the pattern rather than only the rule id.
    const verdicts = await sw.evaluate(async () => {
      const out = [];
      for (const regex of [SITE_PATTERN, ...LOCAL_PATTERNS]) {
        out.push({ regex, ...(await chrome.declarativeNetRequest.isRegexSupported({ regex })) });
      }
      return out;
    });
    for (const v of verdicts) assert.ok(v.isSupported, 'Chromium refuses ' + v.regex + ': ' + v.reason);

    const setList = (shared) => sw.evaluate(async ({ link, shared }) => {
      // With the layout marker, or the install handler, which may still be
      // running, takes the store for an older version's and clears it.
      await ensureSettingsLayout();
      await chrome.storage.local.set({ layout: SETTINGS_LAYOUT, link, shared });
      // A poll already in flight read the store before the write and is
      // shared rather than restarted; the second starts after it.
      await pollOnce();
      await pollOnce();
      return { status, rules: (await chrome.declarativeNetRequest.getDynamicRules()).length };
    }, { link: origin + '/focus.json?token=t', shared });

    const page = await ctx.newPage();
    const landsOn = async (url) => {
      try { await page.goto(url, { timeout: 15000 }); } catch (_) { /* offline is fine: only the redirect matters */ }
      return page.url();
    };
    const paused = (u) => u.startsWith('chrome-extension://') && u.includes('/blocked.html');

    // The shared allow list with Google Workspace alone, as the owner set it.
    let st = await setList({ mode: 'allow', allowGroups: ['google'], allowlist: [], blockGroups: [], blocklist: [] });
    assert.strictEqual(st.status.state, 'blocking');
    assert.ok(st.rules >= 3, 'rules installed: ' + st.rules);
    assert.ok(paused(await landsOn('https://example.com/')), 'example.com was not held back');
    assert.ok(!paused(await landsOn('https://docs.google.com/')), 'docs.google.com was held back');
    assert.ok(!paused(await landsOn(origin + '/')), "the cube's own page was held back");

    // A block list: only what it names steps aside.
    st = await setList({ mode: 'block', allowGroups: [], allowlist: [], blockGroups: [], blocklist: ['example.com'] });
    assert.strictEqual(st.status.state, 'blocking');
    assert.ok(paused(await landsOn('https://example.com/')), 'example.com was not blocked');
    assert.ok(!paused(await landsOn('https://example.org/')), 'example.org was blocked');

    assert.deepStrictEqual(refused, []);
    console.log('Focus lock holds sites back in Chromium.');
  } finally {
    await ctx.close();
    cube.close();
    fs.rmSync(tmp, { recursive: true, force: true });
  }
})().catch((e) => { console.error(e); process.exit(1); });
