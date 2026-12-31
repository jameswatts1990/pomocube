// The settings page. Extension pages run under a strict CSP that forbids
// inline script, so this is a separate file rather than a <script> block.
//
// api and IS_FIREFOX come from browser.js; SITE_GROUPS, SETTINGS_LAYOUT,
// SIDES, starterList, resolveList, listsInUse, loadSettings and
// ensureSettingsLayout from sites.js; SITE_LOGOS from logos.js; putMark,
// renderNow and askBackground from status.js; setAppearance from theme.js.
// All load first, so this page and the background read the settings the
// same way.

const el = (id) => document.getElementById(id);

// A typed line may be a bare domain or a pasted URL; reduce both to the
// registrable-ish host the rules match on. Not a full public-suffix
// parse — a personal tool does not need one — but it strips scheme, path, and a
// leading www. so "https://www.reddit.com/r/x" and "reddit.com" agree.
function normaliseDomain(line) {
  let s = line.trim().toLowerCase();
  if (!s) return '';
  s = s.replace(/^[a-z]+:\/\//, '').split('/')[0].split('?')[0];
  s = s.replace(/^www\./, '');
  return /^[a-z0-9.-]+\.[a-z]{2,}$/.test(s) ? s : '';
}

function ownSites(text) {
  return [...new Set(text.split('\n').map(normaliseDomain).filter(Boolean))];
}

// The page keeps a draft of every list, so moving between the shared list and
// the sides, or between Allow and Block, loses nothing typed. Each list keeps
// a draft for each mode too: only the mode on show when Save is pressed
// becomes that list's mode, but both are kept.
function toDraft(list) {
  return {
    mode: list.mode === 'block' ? 'block' : 'allow',
    allow: { groups: [...(list.allowGroups || [])], sites: (list.allowlist || []).join('\n') },
    block: { groups: [...(list.blockGroups || [])], sites: (list.blocklist || []).join('\n') },
  };
}

function fromDraft(d) {
  return {
    mode: d.mode,
    allowGroups: d.allow.groups,
    allowlist: ownSites(d.allow.sites),
    blockGroups: d.block.groups,
    blocklist: ownSites(d.block.sites),
  };
}

const draft = {
  editing: 'shared', // 'shared' or a side, 1 to 4
  shared: toDraft(starterList()),
  sideUse: { 1: 'shared', 2: 'shared', 3: 'shared', 4: 'shared' },
  lists: { 1: toDraft(starterList()), 2: toDraft(starterList()),
    3: toDraft(starterList()), 4: toDraft(starterList()) },
};

// The link as last saved, so Check now and the web app link can tell a pasted
// link from the one the lock is using.
let savedLink = '';

// The list the editor is showing, or null when a side on the shared list is
// selected and there is nothing of its own to edit.
function editingDraft() {
  if (draft.editing === 'shared') return draft.shared;
  return draft.sideUse[draft.editing] === 'own' ? draft.lists[draft.editing] : null;
}

const MODE_COPY = {
  allow: {
    note: 'While you focus, only the sites below open. Every other page steps ' +
      'aside, and the cube\'s own pages always stay open.',
    own: 'Other sites to allow',
  },
  block: {
    note: 'While you focus, the sites below step aside. Everything else stays open.',
    own: 'Other sites to block',
  },
};

// ---------------------------------------------------------------------------
// Unsaved changes
// ---------------------------------------------------------------------------
// The page saves on Save, because Save is where the browser asks for leave to
// redirect sites; so it says when something on it is not saved yet.
let dirty = false;
function markDirty() {
  dirty = true;
  el('dirty').hidden = false;
  el('saveNote').textContent = '';
}
function markClean() {
  dirty = false;
  el('dirty').hidden = true;
}
window.addEventListener('beforeunload', (e) => {
  if (dirty) e.preventDefault();
});

// ---------------------------------------------------------------------------
// Groups
// ---------------------------------------------------------------------------
// A site's logo on a chip of its own colour, or its initial on a plain chip.
// Ink or white glyph by the colour's lightness, so Snapchat's yellow carries
// ink and X's black carries white.
function logoChip(domain) {
  const chip = document.createElement('span');
  chip.className = 'logo';
  const logo = SITE_LOGOS[domain];
  if (logo) {
    const [title, hex, path] = logo;
    const r = parseInt(hex.slice(0, 2), 16);
    const g = parseInt(hex.slice(2, 4), 16);
    const b = parseInt(hex.slice(4, 6), 16);
    const light = (0.2126 * r + 0.7152 * g + 0.0722 * b) / 255 > 0.6;
    chip.style.background = '#' + hex;
    chip.title = title;
    const svg = document.createElementNS('http://www.w3.org/2000/svg', 'svg');
    svg.setAttribute('viewBox', '0 0 24 24');
    svg.setAttribute('role', 'img');
    svg.setAttribute('aria-label', title);
    const p = document.createElementNS('http://www.w3.org/2000/svg', 'path');
    p.setAttribute('d', path);
    p.setAttribute('fill', light ? '#141916' : '#ffffff');
    svg.append(p);
    chip.append(svg);
  } else {
    chip.classList.add('initial');
    chip.title = domain;
    chip.setAttribute('aria-hidden', 'true');
    chip.textContent = domain.replace(/^www\./, '').charAt(0).toUpperCase();
  }
  return chip;
}

// A group's card shows its first six sites as logos and says how many it
// holds, so "Social" says what it means without opening anything; Show all
// opens the whole list in the card itself. The button sits outside the
// card's label, so opening the list never ticks the group.
const openGroups = new Set();

function siteChips(sites) {
  const chips = document.createElement('div');
  chips.className = 'chips';
  for (const s of sites) {
    const c = document.createElement('code');
    c.textContent = s;
    chips.append(c);
  }
  return chips;
}

function groupCard(g) {
  const card = document.createElement('div');
  card.className = 'group';
  const label = document.createElement('label');
  const box = document.createElement('input');
  box.type = 'checkbox';
  box.value = g.id;
  box.addEventListener('change', () => {
    readEditor();
    markDirty();
  });
  const text = document.createElement('span');
  const name = document.createElement('b');
  name.textContent = g.name;
  const logos = document.createElement('span');
  logos.className = 'logos';
  for (const d of g.sites.slice(0, 6)) logos.append(logoChip(d));
  const count = document.createElement('span');
  count.className = 'count';
  count.textContent = g.sites.length + ' sites';
  text.append(name, logos, count);
  label.append(box, text);

  const toggle = document.createElement('button');
  toggle.type = 'button';
  toggle.className = 'show-sites';
  const list = document.createElement('div');
  list.id = 'sites-' + g.id;
  list.append(siteChips(g.sites));
  if (g.except && g.except.length) {
    const except = document.createElement('p');
    except.className = 'except';
    except.textContent = 'Never blocks ' + g.except.join(', ') + '.';
    list.append(except);
  }
  toggle.setAttribute('aria-controls', list.id);
  const show = (open) => {
    list.hidden = !open;
    card.classList.toggle('open', open);
    toggle.setAttribute('aria-expanded', String(open));
    toggle.textContent = open ? 'Hide the sites' : 'Show all ' + g.sites.length + ' sites';
  };
  show(openGroups.has(g.id));
  toggle.addEventListener('click', () => {
    const open = !openGroups.has(g.id);
    if (open) openGroups.add(g.id); else openGroups.delete(g.id);
    show(open);
  });
  card.append(label, toggle, list);
  return card;
}

// The groups usually chosen in this mode come first; the rest wait under
// More groups, still choosable - someone may well allow YouTube for lectures.
function renderGroups(d) {
  const mode = d.mode;
  const main = el('groupsMain');
  const more = el('groupsMore');
  main.textContent = '';
  more.textContent = '';
  for (const g of SITE_GROUPS) {
    const card = groupCard(g);
    card.querySelector('input').checked = d[mode].groups.includes(g.id);
    (g.use === mode ? main : more).append(card);
  }
  const otherTicked = SITE_GROUPS.some((g) => g.use !== mode && d[mode].groups.includes(g.id));
  more.parentElement.open = otherTicked;
  el('moreGroupsSummary').textContent = mode === 'allow'
    ? 'More groups, usually blocked' : 'More groups, usually allowed';
  el('groupsHeading').textContent = mode === 'allow' ? 'Groups to allow' : 'Groups to block';
}

// Every site of every group, for the help's What each group covers.
function renderCoverage() {
  const body = el('coverageBody');
  body.textContent = '';
  for (const g of SITE_GROUPS) {
    const head = document.createElement('p');
    const name = document.createElement('b');
    name.textContent = g.name;
    head.append(name, ' \u00b7 usually ' + (g.use === 'allow' ? 'allowed' : 'blocked') +
      ' \u00b7 ' + g.sites.length + ' sites');
    if (g.except && g.except.length) {
      head.append(' \u00b7 never blocks ' + g.except.join(', '));
    }
    const block = document.createElement('div');
    block.style.marginBottom = 'var(--space-4)';
    block.append(head, siteChips(g.sites));
    body.append(block);
  }
}

// ---------------------------------------------------------------------------
// The editor
// ---------------------------------------------------------------------------
// The form into the list being edited. Called before anything redraws it.
function readEditor() {
  const d = editingDraft();
  if (!d) return;
  d[d.mode].groups = [...document.querySelectorAll('.group input:checked')].map((b) => b.value);
  d[d.mode].sites = el('sites').value;
}

function render() {
  const side = draft.editing === 'shared' ? 0 : draft.editing;
  for (const r of document.querySelectorAll('input[name=list]')) {
    r.checked = r.value === String(draft.editing);
    // A dot on a side's tab says it has its own list, without opening it.
    const own = r.value !== 'shared' && draft.sideUse[r.value] === 'own';
    r.nextElementSibling.classList.toggle('own', own);
  }
  el('sideUse').hidden = !side;
  for (const r of document.querySelectorAll('input[name=use]')) {
    r.checked = side ? r.value === draft.sideUse[side] : false;
  }
  const d = editingDraft();
  el('editor').hidden = !d;
  el('useNote').hidden = Boolean(d) || !side;
  if (side && !d) {
    el('useNote').textContent = 'Side ' + side + ' uses the shared list. Give it its own ' +
      'list to hold back something different while it runs.';
  }
  if (!d) return;
  for (const r of document.querySelectorAll('input[name=mode]')) r.checked = r.value === d.mode;
  el('modeNote').textContent = MODE_COPY[d.mode].note;
  el('ownLabel').textContent = MODE_COPY[d.mode].own;
  el('sites').value = d[d.mode].sites;
  renderGroups(d);
}

function renderMoreState() {
  const sec = Math.max(15, Math.min(600, Number(el('intervalSec').value) || 30));
  el('moreState').textContent = 'Every ' + Math.max(30, sec) + ' s \u00b7 ' +
    (el('failOpen').checked ? 'open if the cube is quiet' : 'held if the cube is quiet') + ' \u00b7 ' +
    (el('notify').checked ? 'notices on' : 'notices off');
}

// ---------------------------------------------------------------------------
// The link: Check now, and the way to the cube's web app
// ---------------------------------------------------------------------------
// Why a link cannot be used, in words, or '' for one that can be tried.
function linkProblem(link) {
  if (!link) return 'Paste your focus link first.';
  let url;
  try {
    url = new URL(link);
  } catch (_) {
    return 'That is not a web address. Copy the whole link from Focus link in the cube\u2019s web app.';
  }
  if (!/^https?:$/.test(url.protocol)) return 'The link should start with http://.';
  if (!url.searchParams.get('token')) return 'That link has no token. Copy the whole link from the cube.';
  return '';
}

function linkOrigin(link) {
  try {
    return new URL(link).origin;
  } catch (_) {
    return '';
  }
}

// The topbar's way to the cube's web app, from the link on the page, or the
// saved one while the field holds something unusable.
function renderAppLink() {
  const typed = el('link').value.trim();
  const origin = !linkProblem(typed) ? linkOrigin(typed) : linkOrigin(savedLink);
  el('openApp').hidden = !origin;
  if (origin) el('openApp').href = origin + '/';
}

function showLinkResult(text, tone) {
  const out = el('linkResult');
  out.className = 'link-result' + (tone ? ' ' + tone : '');
  out.textContent = text;
}

function describeAnswer(res, link) {
  if (res.state === 'badtoken') {
    return ['The cube answered, but refused this link. Copy it again from Focus link in the ' +
      'cube\u2019s web app: regenerating the PIN replaces it.', 'bad'];
  }
  if (res.state === 'unreachable') {
    const host = (() => { try { return new URL(link).host; } catch (_) { return 'the cube'; } })();
    return ['No answer from ' + host + '. Check the cube is on and on the same network as this ' +
      'computer. If pomocube.local does not open here, paste the numeric link from the same page.', 'bad'];
  }
  if (res.state !== 'answered') return ['That link cannot be used.', 'bad'];
  let now;
  const left = res.endsInSec > 0 ? ' \u00b7 ' + Math.ceil(res.endsInSec / 60) + ' min left' : '';
  if (res.focus) now = 'focusing' + (res.activity ? ' on ' + res.activity : '') + left;
  else if (res.onBreak) now = 'on a break' + left;
  else if (res.paused) now = 'paused';
  else if (res.active) now = 'open, with no timer running';
  else now = 'idle';
  const saved = link === savedLink;
  return ['Connected. Your cube is ' + now + '.' +
    (saved ? '' : ' Save to start the lock with this link.'), 'ok'];
}

// The guide to finding the link is for setting up. Once the link in the field
// has had an answer from the cube it steps out of the way, and stays out
// while the cube sleeps: the link that answered is remembered in this
// browser, and the guide returns only for a different link or one the cube
// has refused.
function connectedLink() {
  try {
    return localStorage.getItem('connectedLink') || '';
  } catch (_) {
    return '';
  }
}

function noteConnected(link, answered) {
  if (!link) return;
  try {
    if (answered) localStorage.setItem('connectedLink', link);
    else if (connectedLink() === link) localStorage.removeItem('connectedLink');
  } catch (_) {
    /* the guide simply stays */
  }
  renderWhere();
}

function renderWhere() {
  const link = el('link').value.trim();
  el('where').hidden = Boolean(link) && link === connectedLink();
}

// Check now tests the link in the field - pasted a moment ago or saved long
// since - rather than the saved one, so a link can be proved before Save.
// The browser's leave to reach the cube is asked for first, while the click
// still counts as one: Firefox refuses a request made after an await.
function checkNow() {
  const link = el('link').value.trim();
  const problem = linkProblem(link);
  if (problem) {
    showLinkResult(problem, 'bad');
    return;
  }
  const origin = linkOrigin(link) + '/*';
  let asked;
  try {
    asked = api.permissions.request({ origins: [origin] });
  } catch (_) {
    asked = Promise.resolve(false);
  }
  Promise.resolve(asked).catch(() => false).then((granted) => {
    if (!granted) {
      showLinkResult('The lock needs Allow to reach the cube. Select Check now again and choose Allow.', 'bad');
      return null;
    }
    return testLink(link);
  });
}

async function testLink(link) {
  el('check').disabled = true;
  showLinkResult('Asking the cube\u2026', '');
  const res = await askBackground({ type: 'testLink', link });
  el('check').disabled = false;
  if (el('link').value.trim() !== link) return; // the field moved on meanwhile
  const [text, tone] = res ? describeAnswer(res, link) : ['The lock did not answer. Reload this page.', 'bad'];
  showLinkResult(text, tone);
  if (res && (res.state === 'answered' || res.state === 'badtoken')) {
    noteConnected(link, res.state === 'answered');
  }
  // A saved link's answer is the lock's own state too: refresh the panel.
  if (link === savedLink) refreshStatus(true);
}

// A link pasted for a cube the browser already lets the lock reach is tested
// as it lands, with no button at all. One it may not reach yet waits for
// Check now, because only a click may ask for that leave.
let pasteTimer = 0;
function onLinkInput() {
  markDirty();
  renderAppLink();
  renderWhere();
  clearTimeout(pasteTimer);
  const link = el('link').value.trim();
  if (!link) {
    showLinkResult('', '');
    return;
  }
  if (linkProblem(link)) {
    showLinkResult('', '');
    return;
  }
  pasteTimer = setTimeout(async () => {
    let reachable = false;
    try {
      reachable = await api.permissions.contains({ origins: [linkOrigin(link) + '/*'] });
    } catch (_) {
      reachable = false;
    }
    if (reachable) testLink(link);
    else showLinkResult('Select Check now to test this link.', '');
  }, 400);
}

// ---------------------------------------------------------------------------
// Status and appearance
// ---------------------------------------------------------------------------
const NOW_IDS = { mark: 'nowMark', pill: 'nowPill', state: 'nowState', left: 'nowLeft', detail: 'nowDetail' };

async function refreshStatus(poll) {
  const st = await askBackground(poll ? 'pollNow' : 'getStatus');
  if (!st) return;
  renderNow(st, NOW_IDS);
  if (st.state === 'blocking' || st.state === 'watching') noteConnected(savedLink, true);
  else if (st.state === 'badtoken') noteConnected(savedLink, false);
}

const SUN = '<circle class="glyph" cx="12" cy="12" r="4"/><path class="glyph" d="M12 2.5v2M12 19.5v2M2.5 12h2M19.5 12h2M5.3 5.3l1.4 1.4M17.3 17.3l1.4 1.4M5.3 18.7l1.4-1.4M17.3 6.7l1.4-1.4"/>';
const MOON = '<path class="glyph" d="M19.5 14.5A8 8 0 0 1 9.5 4.5a8 8 0 1 0 10 10z"/>';

// The mark is the value, not the control (DESIGN.md 2b): the button shows
// the appearance the page is in, and pressing it moves to the other.
function renderAppearance() {
  const dark = document.documentElement.dataset.theme !== 'light';
  el('appearanceIcon').innerHTML = dark ? MOON : SUN;
  el('appearanceLabel').textContent = dark ? 'Dark' : 'Light';
  el('appearance').setAttribute('aria-label', 'Appearance: ' + (dark ? 'dark' : 'light') +
    '. Select for ' + (dark ? 'light' : 'dark') + '.');
}

// ---------------------------------------------------------------------------
// Load and save
// ---------------------------------------------------------------------------
async function load() {
  putMark(el('brandMark'), true);
  putMark(el('flowMark'), true);
  putMark(el('pauseMark'), true);
  // The flow figure's mark sits in an SVG; size it there.
  const flow = el('flowMark').firstElementChild;
  if (flow) {
    flow.setAttribute('width', '90');
    flow.setAttribute('height', '90');
  }
  renderAppearance();
  renderCoverage();
  await ensureSettingsLayout();
  const s = await loadSettings();
  savedLink = s.link || '';
  el('link').value = savedLink;
  draft.shared = toDraft(s.shared);
  for (const side of SIDES) {
    draft.sideUse[side] = s.sideUse[side] === 'own' ? 'own' : 'shared';
    draft.lists[side] = toDraft(s.lists[side] || starterList());
  }
  render();
  for (const r of document.querySelectorAll('input[name=breaks]')) {
    r.checked = r.value === (s.breaks === 'shared' ? 'shared' : 'open');
  }
  el('intervalSec').value = s.intervalSec || 30;
  el('failOpen').checked = s.failOpen !== false;
  el('notify').checked = s.notify !== false;
  renderMoreState();
  renderAppLink();
  renderWhere();
  markClean();
  refreshStatus(false);
  if (!savedLink) el('link').focus();
}

// Origins we must hold to do the job: the cube itself (to fetch /focus.json)
// and each site a rule may redirect (a declarativeNetRequest redirect needs
// host access to the request it redirects). Requested at Save because
// permissions.request must run inside a user gesture. Lists in block mode ask
// for only the sites chosen; a list in allow mode cannot know in advance which
// site the owner will wander to, so one is enough to ask for them all.
function requiredOrigins(link, lists) {
  const resolved = lists.map(resolveList);
  if (resolved.some((r) => r.mode === 'allow')) return ['*://*/*'];
  const origins = new Set();
  const origin = linkOrigin(link);
  if (origin) origins.add(origin + '/*');
  for (const r of resolved) {
    for (const d of r.domains) {
      origins.add(`*://${d}/*`);
      origins.add(`*://*.${d}/*`);
    }
  }
  return [...origins];
}

function note(text, bad, clearAfter) {
  const n = el('saveNote');
  n.textContent = text;
  n.classList.toggle('bad', Boolean(bad));
  if (clearAfter) setTimeout(() => { if (n.textContent === text) n.textContent = ''; }, clearAfter);
}

async function save() {
  readEditor();
  const link = el('link').value.trim();
  const breaks = document.querySelector('input[name=breaks]:checked');
  const settings = {
    layout: SETTINGS_LAYOUT,
    link,
    shared: fromDraft(draft.shared),
    sideUse: { ...draft.sideUse },
    lists: {},
    breaks: breaks && breaks.value === 'shared' ? 'shared' : 'open',
    intervalSec: Math.max(15, Math.min(600, Number(el('intervalSec').value) || 30)),
    failOpen: el('failOpen').checked,
    notify: el('notify').checked,
  };
  for (const side of SIDES) settings.lists[side] = fromDraft(draft.lists[side]);

  const problem = linkProblem(link);
  if (problem) {
    note('Not saved. ' + problem, true);
    el('link').focus();
    return;
  }

  // Asked before any await, while the click still counts as one.
  const inUse = listsInUse(settings);
  let granted = false;
  try {
    granted = await api.permissions.request({ origins: requiredOrigins(link, inUse) });
  } catch (_) {
    granted = false;
  }
  if (!granted) {
    note('Not saved. The lock needs Allow to reach the cube and hold back the sites ' +
      'your lists name.', true);
    return;
  }
  await api.storage.local.set(settings);
  savedLink = link;
  markClean();
  const allowNothing = inUse.map(resolveList).some((r) => r.mode === 'allow' && !r.domains.length);
  note(allowNothing
    ? 'Saved. A list that allows nothing sets every site but the cube aside while it runs.'
    : 'Saved. Each side holds back its list whenever its work timer runs.', false, 8000);
  // Show the tidied lists, so the owner sees what the rules were built from.
  draft.shared = toDraft(settings.shared);
  for (const side of SIDES) draft.lists[side] = toDraft(settings.lists[side]);
  render();
  renderMoreState();
  renderAppLink();
  // storage.onChanged reschedules and re-polls in the background; ask for the
  // fresh verdict so the Now panel updates at once.
  refreshStatus(true);
}

// ---------------------------------------------------------------------------
// Wiring
// ---------------------------------------------------------------------------
for (const r of document.querySelectorAll('input[name=list]')) {
  r.addEventListener('change', () => {
    readEditor();
    draft.editing = r.value === 'shared' ? 'shared' : Number(r.value);
    render();
  });
}
for (const r of document.querySelectorAll('input[name=use]')) {
  r.addEventListener('change', () => {
    readEditor();
    draft.sideUse[draft.editing] = r.value === 'own' ? 'own' : 'shared';
    render();
    markDirty();
  });
}
for (const r of document.querySelectorAll('input[name=mode]')) {
  r.addEventListener('change', () => {
    readEditor();
    const d = editingDraft();
    if (d) d.mode = r.value === 'block' ? 'block' : 'allow';
    render();
    markDirty();
  });
}
for (const r of document.querySelectorAll('input[name=breaks]')) r.addEventListener('change', markDirty);
for (const id of ['intervalSec', 'failOpen', 'notify']) {
  el(id).addEventListener('change', () => {
    renderMoreState();
    markDirty();
  });
}
el('sites').addEventListener('input', () => {
  readEditor();
  markDirty();
});
el('link').addEventListener('input', onLinkInput);
el('link').addEventListener('keydown', (e) => {
  if (e.key === 'Enter') checkNow();
});
el('check').addEventListener('click', checkNow);
el('save').addEventListener('click', save);
el('appearance').addEventListener('click', () => {
  setAppearance(document.documentElement.dataset.theme === 'light' ? 'dark' : 'light');
  renderAppearance();
});

document.addEventListener('DOMContentLoaded', load);
// Keep the Now panel fresh while the page is open.
setInterval(() => refreshStatus(false), 5000);
