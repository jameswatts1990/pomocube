// Pomo Cube focus lock — background service worker.
//
// The cube is the single source of truth for "am I focusing"; this worker is one
// consumer of that truth. It polls the cube's /focus.json every interval, and
// while the cube reports a running work timer it installs declarativeNetRequest
// rules that redirect the owner's blocklist to a calm pause page. When the timer
// ends, pauses, or the session closes, the rules come off and the sites return.
//
// Why poll rather than subscribe: the cube's HTTP server is synchronous and
// cannot hold a live push open to every watcher, so /focus.json is a plain GET
// the consumer asks for. A Manifest V3 worker is also killed after ~30 s idle,
// so the schedule lives in chrome.alarms (which survives the worker sleeping)
// rather than a setInterval that would die with it. Chrome floors an alarm at
// about 30 s, so blocking can lag the glass by up to that much — the one real
// cost of the browser route, and acceptable for keeping someone off Reddit.

const DEFAULTS = {
  link: '', // full link copied from the cube dashboard's Focus link card
  blocklist: [], // bare domains, e.g. "reddit.com"
  blockDuringBreaks: false, // by default a break is time the cube hands back
  intervalSec: 30, // floored to 30 s by chrome.alarms regardless
  failOpen: true, // an unreachable cube must not wall the whole browser
};

const ALARM = 'pomo-focus-poll';
const FETCH_TIMEOUT_MS = 4000;

// The last verdict, surfaced to the options/popup page and the toolbar badge so
// the owner can tell watching from blocking from a cube they cannot reach.
let status = { state: 'idle', blocking: false, at: 0, activity: '', endsInSec: 0 };

async function getSettings() {
  const stored = await chrome.storage.local.get(DEFAULTS);
  return { ...DEFAULTS, ...stored };
}

// One place that turns the saved link into the thing fetch() needs, so a
// half-typed or PIN-page link fails here with a clear state rather than deep in
// a rule update. Returns null when there is nothing usable yet.
function parseLink(link) {
  if (!link) return null;
  try {
    const url = new URL(link.trim());
    if (!/^https?:$/.test(url.protocol)) return null;
    if (!url.searchParams.get('token')) return null; // an unset link reads no state
    return url;
  } catch (_) {
    return null;
  }
}

async function pollOnce() {
  const settings = await getSettings();
  const url = parseLink(settings.link);
  if (!url) {
    status = { state: 'unconfigured', blocking: false, at: Date.now(), activity: '', endsInSec: 0 };
    await applyBlocking(false, settings);
    return updateBadge();
  }

  const controller = new AbortController();
  const timer = setTimeout(() => controller.abort(), FETCH_TIMEOUT_MS);
  try {
    const res = await fetch(url.toString(), { signal: controller.signal, cache: 'no-store' });
    if (res.status === 401) {
      // A live cube that refuses the token: never block on a link that cannot be
      // read, whatever fail-open says, because the owner has no working link and
      // could not lift the block by finishing a timer.
      status = { state: 'badtoken', blocking: false, at: Date.now(), activity: '', endsInSec: 0 };
      await applyBlocking(false, settings);
      return updateBadge();
    }
    const data = await res.json();
    // The cube already derives "focus" as timing && !paused && !break. Breaks are
    // opt-in here: including them means blocking through timing && !paused, which
    // is focus plus the break case.
    const shouldBlock = settings.blockDuringBreaks
      ? Boolean(data.timing && !data.paused)
      : Boolean(data.focus);
    status = {
      state: shouldBlock ? 'blocking' : 'watching',
      blocking: shouldBlock,
      at: Date.now(),
      activity: data.activity || '',
      endsInSec: Number(data.endsInSec) || 0,
    };
    await applyBlocking(shouldBlock, settings);
  } catch (_) {
    // Timed out, offline, cube asleep. Fail-open unblocks; fail-closed holds the
    // last rules in place rather than inventing a new verdict from no data.
    status = { state: 'unreachable', blocking: settings.failOpen ? false : status.blocking, at: Date.now(), activity: '', endsInSec: 0 };
    if (settings.failOpen) await applyBlocking(false, settings);
  } finally {
    clearTimeout(timer);
  }
  updateBadge();
}

// Rules are replaced atomically: every rule we currently own is cleared and, when
// blocking, rebuilt from the blocklist. Cheaper to reason about than diffing, and
// there are only ever a handful of rules. resourceTypes is main_frame alone — we
// redirect the page the owner navigates to, and let sub-resources simply fail
// rather than redirecting a hundred beacons to the pause page.
async function applyBlocking(shouldBlock, settings) {
  const existing = await chrome.declarativeNetRequest.getDynamicRules();
  const removeRuleIds = existing.map((r) => r.id);
  const addRules = shouldBlock
    ? settings.blocklist.map((domain, i) => ({
        id: i + 1,
        priority: 1,
        action: {
          type: 'redirect',
          redirect: { extensionPath: '/blocked.html?site=' + encodeURIComponent(domain) },
        },
        condition: { requestDomains: [domain], resourceTypes: ['main_frame'] },
      }))
    : [];
  await chrome.declarativeNetRequest.updateDynamicRules({ removeRuleIds, addRules });
}

function updateBadge() {
  const map = {
    blocking: { text: 'ON', colour: '#8d281e' },
    watching: { text: '', colour: '#525952' },
    unreachable: { text: '!', colour: '#b54500' },
    badtoken: { text: '!', colour: '#b54500' },
    unconfigured: { text: '', colour: '#525952' },
    idle: { text: '', colour: '#525952' },
  };
  const badge = map[status.state] || map.idle;
  chrome.action.setBadgeText({ text: badge.text });
  chrome.action.setBadgeBackgroundColor({ color: badge.colour });
}

// The alarm is the heartbeat; recreated whenever settings change so a new
// interval takes effect without a browser restart.
async function scheduleAlarm() {
  const settings = await getSettings();
  const minutes = Math.max(0.5, settings.intervalSec / 60);
  await chrome.alarms.clear(ALARM);
  chrome.alarms.create(ALARM, { periodInMinutes: minutes });
}

async function init() {
  await scheduleAlarm();
  await pollOnce();
}

chrome.runtime.onInstalled.addListener(init);
chrome.runtime.onStartup.addListener(init);
chrome.alarms.onAlarm.addListener((alarm) => {
  if (alarm.name === ALARM) pollOnce();
});

// The options page changes settings and wants the effect immediately, not on the
// next tick; it also reads back the live status to show the owner what is going on.
chrome.storage.onChanged.addListener((changes, area) => {
  if (area === 'local') init();
});
chrome.runtime.onMessage.addListener((msg, _sender, sendResponse) => {
  if (msg === 'pollNow') {
    pollOnce().then(() => sendResponse(status));
    return true; // async response
  }
  if (msg === 'getStatus') {
    sendResponse(status);
  }
});
