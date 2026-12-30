// Pomocube focus lock — background service worker.
//
// The cube is the single source of truth for "am I focusing"; this worker is one
// consumer of that truth. It polls the cube's /focus.json every interval, and
// while the cube reports a running work timer it installs declarativeNetRequest
// rules that redirect distracting sites to a calm pause page: by default every
// site but the ones the owner allows, or, in block mode, only the ones they
// block. When the timer ends, pauses, or the session closes, the rules come off
// and the sites return.
//
// Why poll rather than subscribe: the cube's HTTP server is synchronous and
// cannot hold a live push open to every watcher, so /focus.json is a plain GET
// the consumer asks for. A Manifest V3 worker is also killed after ~30 s idle,
// so the schedule lives in chrome.alarms (which survives the worker sleeping)
// rather than a setInterval that would die with it. Chrome floors an alarm at
// about 30 s, so blocking can lag the glass by up to that much — the one real
// cost of the browser route, and acceptable for keeping someone off Reddit.

// SITE_GROUPS, SETTINGS_DEFAULTS, effectiveMode and resolveSites, shared with
// the options page so both read the settings the same way.
importScripts('sites.js');

const ALARM = 'pomo-focus-poll';
// A one-shot alarm at the moment a countdown is due to end, so the notice lands
// with the cube rather than up to a whole poll interval after it.
const END_ALARM = 'pomo-focus-end';
const NOTICE_ID = 'pomo-phase';
// Its own notice, so a phase notice and "unreachable" never replace each other.
const REACH_ID = 'pomo-reach';
const FETCH_TIMEOUT_MS = 4000;

// The last verdict, surfaced to the options/popup page and the toolbar badge so
// the owner can tell watching from blocking from a cube they cannot reach.
let status = { state: 'idle', blocking: false, at: 0, activity: '', endsInSec: 0 };

async function getSettings() {
  const stored = await chrome.storage.local.get(SETTINGS_DEFAULTS);
  return { ...SETTINGS_DEFAULTS, ...stored };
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

// The periodic alarm and the end-of-countdown alarm can fire in the same
// instant. Two polls running together would each read the old phase before
// either wrote the new one, and the owner would be told twice; a poll that
// arrives while one is in flight shares its result instead.
let inFlight = null;
function pollOnce() {
  if (!inFlight) inFlight = pollCube().finally(() => { inFlight = null; });
  return inFlight;
}

async function pollCube() {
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
    await announcePhase(data, settings);
    await noteReached(data);
    await scheduleEndAlarm(data);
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
    await announceUnreachable(settings);
  } finally {
    clearTimeout(timer);
  }
  updateBadge();
}

// Rules are replaced atomically: every rule we currently own is cleared and, when
// blocking, rebuilt from the settings. Cheaper to reason about than diffing.
// resourceTypes is main_frame alone - we redirect the page the owner navigates
// to, and let a page's own requests through. That matters most in allow mode:
// an allowed document still loads its fonts, scripts and sign-in frames from
// hosts nobody would think to list.
async function applyBlocking(shouldBlock, settings) {
  const existing = await chrome.declarativeNetRequest.getDynamicRules();
  const removeRuleIds = existing.map((r) => r.id);
  const addRules = shouldBlock ? buildRules(settings) : [];
  try {
    await chrome.declarativeNetRequest.updateDynamicRules({ removeRuleIds, addRules });
  } catch (err) {
    // A rule the browser refuses must not read as an unreachable cube, and
    // must not leave yesterday's rules standing: clear them and say why.
    console.error('Focus lock rules refused:', err);
    await chrome.declarativeNetRequest.updateDynamicRules({ removeRuleIds });
  }
}

const PAUSE_PAGE = '/blocked.html';

function buildRules(settings) {
  const { mode, domains, except } = resolveSites(settings);
  if (mode === 'block') {
    if (!domains.length) return [];
    const condition = { requestDomains: domains, resourceTypes: ['main_frame'] };
    if (except.length) condition.excludedRequestDomains = except;
    return [{
      id: 1,
      priority: 1,
      // One rule for the whole list, so the pause page names the host rather
      // than the list entry: the regex captures it from the address.
      action: { type: 'redirect', redirect: { regexSubstitution: pauseUrl() } },
      condition: { ...condition, regexFilter: SITE_PATTERN },
    }];
  }
  // Allow mode: every web page goes to the pause page except the listed
  // domains and the cube itself. The cube is let through by its origin rather
  // than as a domain, because a numeric link has no domain to list, and an
  // owner walled off from their own dashboard could not end the timer there.
  const rules = [{
    id: 1,
    priority: 1,
    action: { type: 'redirect', redirect: { regexSubstitution: pauseUrl() } },
    condition: {
      regexFilter: SITE_PATTERN,
      resourceTypes: ['main_frame'],
      ...(domains.length ? { excludedRequestDomains: domains } : {}),
    },
  }];
  const cube = parseLink(settings.link);
  if (cube) {
    rules.push({
      id: 2,
      priority: 2,
      action: { type: 'allow' },
      condition: { urlFilter: '|' + cube.origin + '/', resourceTypes: ['main_frame'] },
    });
  }
  return rules;
}

// The whole address is matched, so the substitution replaces all of it; the
// first group is the host, handed to the pause page to name.
const SITE_PATTERN = '^https?://([^/:?#]+)[^#]*';
function pauseUrl() {
  return chrome.runtime.getURL(PAUSE_PAGE) + '?site=\\1';
}

// The glass is the only thing on the cube that can say a Pomodoro has finished,
// and it is easy to miss from a monitor away. The phase the cube reports is
// remembered across worker restarts (storage.session), so a notice is raised
// once per change rather than once per poll, and never for the state the
// browser happened to find the cube in when it started.
async function announcePhase(data, settings) {
  const phase = typeof data.phase === 'string' ? data.phase : '';
  const { lastPhase } = await chrome.storage.session.get({ lastPhase: null });
  await chrome.storage.session.set({ lastPhase: phase });
  if (!settings.notify || lastPhase === null || lastPhase === phase) return;
  let title = '';
  let message = '';
  if (phase === 'complete') {
    // The activity leads, in the title, because a notice is read at a glance
    // and "complete" alone does not say which of four sides has finished.
    title = data.activity ? 'Pomodoro complete: ' + data.activity : 'Pomodoro complete';
    message = 'Take your break, or add five minutes, on the cube.';
  } else if (phase === 'breakOver') {
    title = 'Break over';
    message = 'Turn the cube to what you are working on next.';
  } else if (phase === 'asking') {
    // "Still on?" ends the timer if nobody answers, so this is the one notice
    // that has a deadline: an owner at the computer can answer it in time.
    title = 'Still on?';
    message = (data.activity ? 'The cube is asking whether you are still on ' +
      data.activity + '. ' : 'The cube is asking whether you are still working. ') +
      'Answer on the cube within ten minutes, or the timer ends at when you were last seen.';
  } else {
    // Any other change retires a notice that is no longer true.
    chrome.notifications.clear(NOTICE_ID);
    return;
  }
  chrome.notifications.create(NOTICE_ID, {
    type: 'basic',
    iconUrl: 'icon128.png',
    title,
    message,
    priority: 1,
    // The cube is silent by design, and this notice is its second channel
    // rather than an alarm: it is seen, not heard.
    silent: true,
  });
}

// N9: a cube that stops answering used to lift the block behind a "!" on the
// badge, which nobody reads mid-task. The owner is told, once, in words - but
// only when it costs them something: a session was open when the cube was last
// heard from. A cube that drops off while idle has usually gone to sleep, and
// saying so every evening would teach the owner to ignore the notice.
async function noteReached(data) {
  await chrome.storage.session.set({ lastReach: 'ok', lastActive: Boolean(data.active) });
  chrome.notifications.clear(REACH_ID);
}

async function announceUnreachable(settings) {
  const { lastReach, lastActive } =
    await chrome.storage.session.get({ lastReach: null, lastActive: false });
  await chrome.storage.session.set({ lastReach: 'unreachable' });
  if (!settings.notify || lastReach !== 'ok' || !lastActive) return;
  const message = settings.failOpen
    ? 'Focus lock off: every site is open until the cube answers again. ' +
      'Check it is on and on the same network.'
    : 'Keeping the last block in place until the cube answers again. ' +
      'Check it is on and on the same network.';
  chrome.notifications.create(REACH_ID, {
    type: 'basic',
    iconUrl: 'icon128.png',
    title: 'Cube unreachable',
    message,
    priority: 1,
    silent: true,
  });
}

async function scheduleEndAlarm(data) {
  await chrome.alarms.clear(END_ALARM);
  const ends = Number(data.endsInSec) || 0;
  if (data.timing && !data.paused && ends > 0) {
    chrome.alarms.create(END_ALARM, { when: Date.now() + ends * 1000 + 1500 });
  }
}

// The toolbar title is the sentence the badge abbreviates, for a hover.
const TITLES = {
  blocking: 'Pomocube: blocking',
  watching: 'Pomocube: watching, no timer running',
  unreachable: 'Pomocube: cube unreachable, focus lock off',
  unreachableHeld: 'Pomocube: cube unreachable, keeping the last block',
  badtoken: 'Pomocube: the cube refused this link',
  unconfigured: 'Pomocube: no focus link yet',
  idle: 'Pomocube focus lock',
};

function updateBadge() {
  const map = {
    blocking: { text: 'ON', colour: '#8d281e' },
    watching: { text: '', colour: '#525952' },
    // OFF rather than "!": the badge says what the lock is doing, and an
    // unreachable cube with fail-open has switched it off.
    unreachable: { text: 'OFF', colour: '#b54500' },
    unreachableHeld: { text: 'ON', colour: '#b54500' },
    badtoken: { text: '!', colour: '#b54500' },
    unconfigured: { text: '', colour: '#525952' },
    idle: { text: '', colour: '#525952' },
  };
  const key = status.state === 'unreachable' && status.blocking ? 'unreachableHeld' : status.state;
  const badge = map[key] || map.idle;
  chrome.action.setTitle({ title: TITLES[key] || TITLES.idle });
  // While blocking a countdown, the badge carries the minutes left instead of
  // ON: the same fact, plus the one the owner actually wants to know.
  let text = badge.text;
  if (status.state === 'blocking' && status.endsInSec > 0) {
    text = Math.ceil(status.endsInSec / 60) + 'm';
  }
  chrome.action.setBadgeText({ text });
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

// A fresh install opens the settings, so the owner lands on the one page that
// finishes the job rather than hunting for the add-on's icon.
chrome.runtime.onInstalled.addListener((details) => {
  init();
  if (details.reason === 'install') chrome.runtime.openOptionsPage();
});
chrome.runtime.onStartup.addListener(init);
chrome.alarms.onAlarm.addListener((alarm) => {
  if (alarm.name === ALARM || alarm.name === END_ALARM) pollOnce();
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
