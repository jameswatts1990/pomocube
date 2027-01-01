// Pomocube focus lock — background service worker.
//
// The cube is the single source of truth for "am I focusing"; this worker is one
// consumer of that truth. It polls the cube's /focus.json every interval, and
// while the cube reports a running work timer it installs declarativeNetRequest
// rules that redirect distracting sites to a calm pause page: by default every
// site but the ones the owner allows, or, in block mode, only the ones they
// block - from the list of the side the timer belongs to, or the shared list.
// When the timer ends, pauses, or the session closes, the rules come off and
// the sites return.
//
// Why poll rather than subscribe: the cube's HTTP server is synchronous and
// cannot hold a live push open to every watcher, so /focus.json is a plain GET
// the consumer asks for. A Manifest V3 worker is also killed after ~30 s idle,
// so the schedule lives in api.alarms (which survives the worker sleeping)
// rather than a setInterval that would die with it. Chrome floors an alarm at
// about 30 s, so blocking can lag the glass by up to that much — the one real
// cost of the browser route, and acceptable for keeping someone off Reddit.

// browser.js (the one file of browser differences) and sites.js (the groups
// and the settings model, shared with the options page). Chrome runs this as a
// service worker and imports them; Firefox runs it as an event page whose
// manifest lists them first.
if (typeof importScripts === 'function') importScripts('browser.js', 'sites.js');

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
// side is the side whose list is in force (0 for the shared list on a break or
// with no timer); onBreak and colour are for the break badge (D7).
const IDLE = { blocking: false, activity: '', endsInSec: 0, side: 0, onBreak: false, colour: '' };
let status = { state: 'idle', at: 0, ...IDLE };

const getSettings = loadSettings;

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
  if (!inFlight) {
    inFlight = pollCube()
      .then(() => api.storage.session.set({ lastStatus: status }))
      .finally(() => { inFlight = null; });
  }
  return inFlight;
}

async function pollCube() {
  const settings = await getSettings();
  const url = parseLink(settings.link);
  if (!url) {
    status = { state: 'unconfigured', at: Date.now(), ...IDLE };
    await applyBlocking(null, settings);
    return updateBadge();
  }

  try {
    const res = await readCube(url);
    if (res.status === 401) {
      // A live cube that refuses the token: never block on a link that cannot be
      // read, whatever fail-open says, because the owner has no working link and
      // could not lift the block by finishing a timer.
      status = { state: 'badtoken', at: Date.now(), ...IDLE };
      await applyBlocking(null, settings);
      return updateBadge();
    }
    const data = res.data;
    // The cube derives "focus" as timing && !paused && !break, and names the
    // side the timer belongs to; each side holds back its own list, or the
    // shared one. A running break holds nothing back unless the owner chose the
    // shared list for breaks.
    const side = Number(data.side) || 0;
    const onBreak = Boolean(data['break']);
    const breakRunning = onBreak && Boolean(data.timing && !data.paused);
    const list = data.focus ? listFor(settings, side, false)
      : breakRunning ? listFor(settings, side, true) : null;
    await announcePhase(data, settings);
    await noteReached(data);
    await scheduleEndAlarm(data);
    status = {
      state: list ? 'blocking' : 'watching',
      blocking: Boolean(list),
      at: Date.now(),
      activity: data.activity || '',
      endsInSec: Number(data.endsInSec) || 0,
      side: onBreak ? 0 : side,
      onBreak: breakRunning,
      colour: typeof data.colour === 'string' ? data.colour : '',
      sharedList: !onBreak && list === settings.shared,
    };
    if (!(await applyBlocking(list, settings)) && list) {
      status = { ...status, state: 'refused', blocking: false };
    }
  } catch (_) {
    // Timed out, offline, cube asleep. Fail-open unblocks; fail-closed holds the
    // last rules in place rather than inventing a new verdict from no data.
    // Whether anything is held is read from the rules themselves: the worker
    // may have been stopped and woken since the last answer, and its memory
    // of it with it.
    const held = !settings.failOpen &&
      (await api.declarativeNetRequest.getDynamicRules()).length > 0;
    status = { state: 'unreachable', at: Date.now(), ...IDLE, blocking: held };
    if (settings.failOpen) await applyBlocking(null, settings);
    await announceUnreachable(settings);
  }
  updateBadge();
}

// The browser stops this worker whenever it likes, and the status in memory
// goes with it. The last one is kept in storage.session, so the popup and the
// settings page read what the lock is doing rather than a fresh "Starting".
async function currentStatus() {
  if (status.at) return status;
  const { lastStatus } = await api.storage.session.get({ lastStatus: null });
  if (lastStatus && lastStatus.at) status = lastStatus;
  return status;
}

// One read of the cube, for the poll and for the settings page's Check now.
// Resolves to { status, data } for any answer the cube gives, and throws for
// no answer at all - a timeout, no network, a page that is not JSON.
async function readCube(url) {
  const controller = new AbortController();
  const timer = setTimeout(() => controller.abort(), FETCH_TIMEOUT_MS);
  try {
    const res = await fetch(url.toString(), { signal: controller.signal, cache: 'no-store' });
    if (res.status === 401) return { status: 401, data: null };
    return { status: res.status, data: await res.json() };
  } finally {
    clearTimeout(timer);
  }
}

// Check now on the settings page asks about the link in the field, which may
// not be saved yet: a pasted link is tested at once rather than after Save,
// and nothing is stored or blocked by the test. The answer says what the
// cube reports, in the words the status card uses.
async function testLink(link) {
  const url = parseLink(link);
  if (!url) return { state: 'invalid', at: Date.now() };
  try {
    const res = await readCube(url);
    if (res.status === 401) return { state: 'badtoken', at: Date.now() };
    const data = res.data || {};
    return {
      state: 'answered',
      at: Date.now(),
      focus: Boolean(data.focus),
      active: Boolean(data.active),
      onBreak: Boolean(data['break'] && data.timing && !data.paused),
      paused: Boolean(data.paused),
      activity: data.activity || '',
      side: Number(data.side) || 0,
      endsInSec: Number(data.endsInSec) || 0,
    };
  } catch (_) {
    return { state: 'unreachable', at: Date.now() };
  }
}

// Rules are replaced atomically: every rule we currently own is cleared and, when
// a list is in force, rebuilt from it. Cheaper to reason about than diffing, and
// a turn to a side with another list changes the rules on the next poll.
// resourceTypes is main_frame alone - we redirect the page the owner navigates
// to, and let a page's own requests through. That matters most in allow mode:
// an allowed document still loads its fonts, scripts and sign-in frames from
// hosts nobody would think to list.
// Resolves to false when the browser refused the rules, so the caller can say
// the lock is off rather than show Locked over an open browser.
async function applyBlocking(list, settings) {
  const existing = await api.declarativeNetRequest.getDynamicRules();
  const removeRuleIds = existing.map((r) => r.id);
  const addRules = list ? buildRules(list, settings) : [];
  try {
    await api.declarativeNetRequest.updateDynamicRules({ removeRuleIds, addRules });
    return true;
  } catch (err) {
    // A rule the browser refuses must not read as an unreachable cube, and
    // must not leave yesterday's rules standing: clear them and say why.
    console.error('Focus lock rules refused:', err);
    await api.declarativeNetRequest.updateDynamicRules({ removeRuleIds });
    return false;
  }
}

const PAUSE_PAGE = '/blocked.html';
const LOCAL_RULE_ID = 3; // and up, one per local pattern

function buildRules(list, settings) {
  const { mode, domains, except } = resolveList(list);
  if (mode === 'block' && !domains.length) return [];
  let redirect;
  if (mode === 'block') {
    const condition = { requestDomains: domains, resourceTypes: ['main_frame'] };
    if (except.length) condition.excludedRequestDomains = except;
    // One rule for the whole list, so the pause page names the host rather
    // than the list entry: the regex captures it from the address.
    redirect = { ...condition, regexFilter: SITE_PATTERN };
  } else {
    // Allow mode: every web page goes to the pause page except the listed
    // domains.
    redirect = {
      regexFilter: SITE_PATTERN,
      resourceTypes: ['main_frame'],
      ...(domains.length ? { excludedRequestDomains: domains } : {}),
    };
  }
  const rules = [{
    id: 1,
    priority: 1,
    action: { type: 'redirect', redirect: { regexSubstitution: pauseUrl() } },
    condition: redirect,
  }];
  // The owner's own network is never held back, in either mode (sites.js,
  // LOCAL_PATTERNS): the cube's web app at whatever address it has today.
  LOCAL_PATTERNS.forEach((pattern, i) => rules.push({
    id: LOCAL_RULE_ID + i,
    priority: 3,
    action: { type: 'allow' },
    condition: { regexFilter: pattern, resourceTypes: ['main_frame'] },
  }));
  // And the cube by the link's own origin, for a cube reached by a name the
  // pattern cannot know - a router's DNS name, say. An owner walled off from
  // their own dashboard could not end the timer there.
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
// first group is the host, handed to the pause page to name. The whole match
// rides in the fragment, so once the timer ends the pause page can send the
// owner on to the page they asked for rather than reload itself.
const SITE_PATTERN = '^https?://([^/:?#]+)[^#]*';
function pauseUrl() {
  return api.runtime.getURL(PAUSE_PAGE) + '?site=\\1#\\0';
}

// The glass is the only thing on the cube that can say a Pomodoro has finished,
// and it is easy to miss from a monitor away. The phase the cube reports is
// remembered across worker restarts (storage.session), so a notice is raised
// once per change rather than once per poll, and never for the state the
// browser happened to find the cube in when it started.
async function announcePhase(data, settings) {
  const phase = typeof data.phase === 'string' ? data.phase : '';
  const { lastPhase } = await api.storage.session.get({ lastPhase: null });
  await api.storage.session.set({ lastPhase: phase });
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
    api.notifications.clear(NOTICE_ID);
    return;
  }
  showNotice(NOTICE_ID, {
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
  await api.storage.session.set({ lastReach: 'ok', lastActive: Boolean(data.active) });
  api.notifications.clear(REACH_ID);
}

async function announceUnreachable(settings) {
  const { lastReach, lastActive } =
    await api.storage.session.get({ lastReach: null, lastActive: false });
  await api.storage.session.set({ lastReach: 'unreachable' });
  if (!settings.notify || lastReach !== 'ok' || !lastActive) return;
  const message = settings.failOpen
    ? 'Focus lock off: every site is open until the cube answers again. ' +
      'Check it is on and on the same network.'
    : 'Keeping the last block in place until the cube answers again. ' +
      'Check it is on and on the same network.';
  showNotice(REACH_ID, {
    type: 'basic',
    iconUrl: 'icon128.png',
    title: 'Cube unreachable',
    message,
    priority: 1,
    silent: true,
  });
}

async function scheduleEndAlarm(data) {
  await api.alarms.clear(END_ALARM);
  const ends = Number(data.endsInSec) || 0;
  if (data.timing && !data.paused && ends > 0) {
    api.alarms.create(END_ALARM, { when: Date.now() + ends * 1000 + 1500 });
  }
}

// The toolbar title is the sentence the badge abbreviates, for a hover.
const TITLES = {
  blocking: 'Pomocube: blocking',
  watching: 'Pomocube: watching, no timer running',
  onBreak: 'Pomocube: on a break, every site open',
  breakHeld: 'Pomocube: on a break, holding the shared list',
  unreachable: 'Pomocube: cube unreachable, focus lock off',
  unreachableHeld: 'Pomocube: cube unreachable, keeping the last block',
  badtoken: 'Pomocube: the cube refused this link',
  refused: 'Pomocube: the browser refused the lock\'s rules, every site is open',
  unconfigured: 'Pomocube: no focus link yet',
  idle: 'Pomocube focus lock',
};

// The glass's break colour (Theme.h T_ACCENT_BREAK, mint), for a cube that
// does not send its own; and ink, the text the glass sets on it.
const BREAK_COLOUR = '#c9efe1';
const INK = '#141916';

function updateBadge() {
  const map = {
    blocking: { text: 'ON', colour: '#8d281e' },
    watching: { text: '', colour: '#525952' },
    // OFF rather than "!": the badge says what the lock is doing, and an
    // unreachable cube with fail-open has switched it off.
    unreachable: { text: 'OFF', colour: '#b54500' },
    unreachableHeld: { text: 'ON', colour: '#b54500' },
    badtoken: { text: '!', colour: '#b54500' },
    refused: { text: '!', colour: '#b54500' },
    unconfigured: { text: '', colour: '#525952' },
    idle: { text: '', colour: '#525952' },
  };
  let key = status.state === 'unreachable' && status.blocking ? 'unreachableHeld' : status.state;
  const badge = map[key] || map.idle;
  let text = badge.text;
  let colour = badge.colour;
  let ink = '#ffffff';
  // While a countdown runs, the badge carries the minutes left instead of ON:
  // the same fact, plus the one the owner actually wants to know.
  const minutes = status.endsInSec > 0 ? Math.ceil(status.endsInSec / 60) + 'm' : '';
  if (status.onBreak && (status.state === 'blocking' || status.state === 'watching')) {
    // D7. A break counts down too, in the colour the glass gives a break, with
    // ink on it as the glass sets it. Where it used to show nothing.
    key = status.state === 'blocking' ? 'breakHeld' : 'onBreak';
    text = minutes;
    colour = /^#[0-9a-f]{6}$/i.test(status.colour) ? status.colour : BREAK_COLOUR;
    ink = INK;
  } else if (status.state === 'blocking' && minutes) {
    text = minutes;
  }
  api.action.setTitle({ title: TITLES[key] || TITLES.idle });
  setLockIcon(status.blocking);
  api.action.setBadgeText({ text });
  api.action.setBadgeBackgroundColor({ color: colour });
  setBadgeTextColour(ink);
}

// The toolbar mark is the lock itself: shut while it holds sites back, open
// while it only watches. The badge says how long; the shackle says whether.
let iconShut = null;
function setLockIcon(shut) {
  if (iconShut === shut || !api.action.setIcon) return;
  iconShut = shut;
  const name = shut ? 'icon' : 'icon-open';
  api.action.setIcon({ path: { 16: name + '16.png', 32: name + '32.png' } });
}

// The alarm is the heartbeat; recreated whenever settings change so a new
// interval takes effect without a browser restart.
async function scheduleAlarm() {
  const settings = await getSettings();
  const minutes = Math.max(0.5, settings.intervalSec / 60);
  await api.alarms.clear(ALARM);
  api.alarms.create(ALARM, { periodInMinutes: minutes });
}

async function init() {
  await ensureSettingsLayout();
  await scheduleAlarm();
  await pollOnce();
}

// A fresh install opens the settings, so the owner lands on the one page that
// finishes the job rather than hunting for the add-on's icon. So does an
// update that found a layout from before 0.7.0, which starts from the defaults
// (see SETTINGS_LAYOUT): the owner has a link and lists to set again. An
// update from 0.8.1 on keeps everything and opens nothing.
api.runtime.onInstalled.addListener(async (details) => {
  const cleared = await ensureSettingsLayout();
  init();
  if (details.reason === 'install' || cleared) api.runtime.openOptionsPage();
});
api.runtime.onStartup.addListener(init);
api.alarms.onAlarm.addListener((alarm) => {
  if (alarm.name === ALARM || alarm.name === END_ALARM) pollOnce();
});

// The options page changes settings and wants the effect immediately, not on the
// next tick; it also reads back the live status to show the owner what is going on.
api.storage.onChanged.addListener((changes, area) => {
  if (area === 'local') init();
});
api.runtime.onMessage.addListener((msg, _sender, sendResponse) => {
  if (msg === 'pollNow') {
    pollOnce().then(() => sendResponse(status));
    return true; // async response
  }
  if (msg === 'getStatus') {
    currentStatus().then(sendResponse);
    return true;
  }
  if (msg && msg.type === 'testLink') {
    testLink(msg.link).then(sendResponse);
    return true;
  }
  return false;
});
