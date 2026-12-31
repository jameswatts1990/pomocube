// Options + status page. Extension pages run under a strict CSP that forbids
// inline script, so this is a separate file rather than a <script> block.

// api, IS_FIREFOX and EXTENSIONS_PAGE come from browser.js; SITE_GROUPS,
// SETTINGS_DEFAULTS, starterList, listFor, resolveList, listsInUse and
// ensureSettingsLayout from sites.js, both loaded first, so this page and the
// background script read the settings the same way.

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

// A group's card shows its first few sites, so "Social" says what it means
// without a tooltip.
function groupCard(g) {
  const label = document.createElement('label');
  label.className = 'group';
  const box = document.createElement('input');
  box.type = 'checkbox';
  box.value = g.id;
  box.addEventListener('change', readEditor);
  const text = document.createElement('span');
  const name = document.createElement('b');
  name.textContent = g.name;
  const sample = document.createElement('span');
  sample.className = 'muted';
  const shown = g.sites.slice(0, 3).join(', ');
  sample.textContent = g.sites.length > 3 ? shown + ' and ' + (g.sites.length - 3) + ' more' : shown;
  text.append(name, sample);
  label.append(box, text);
  return label;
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
  el('groupsMore').parentElement.open = otherTicked;
  el('groupsHeading').textContent = mode === 'allow' ? 'Groups to allow' : 'Groups to block';
}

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

async function load() {
  await ensureSettingsLayout();
  const s = await loadSettings();
  el('link').value = s.link || '';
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
  refreshStatus();
}

function renderStatus(st) {
  const dot = el('dot');
  const text = el('statusText');
  const detail = el('statusDetail');
  dot.className = 'dot';
  const table = {
    blocking: ['blocking', 'Blocking now.'],
    watching: ['watching', 'Watching — no timer running.'],
    // Said in full: whether the lock is still doing anything is the whole
    // question when the cube goes quiet (N9).
    unreachable: ['warn', "Cube unreachable. Focus lock off: every site is open until it answers."],
    unreachableHeld: ['warn', "Cube unreachable. Keeping the last block until it answers."],
    badtoken: ['warn', 'The cube refused this link. Copy it again from Focus link in the cube\'s web app.'],
    unconfigured: ['', 'Not set up yet. Paste your focus link below.'],
    idle: ['', 'Idle.'],
  };
  let key = st.state === 'unreachable' && st.blocking ? 'unreachableHeld' : st.state;
  let [cls, label] = table[key] || table.idle;
  if (st.onBreak) {
    [cls, label] = st.state === 'blocking'
      ? ['blocking', 'On a break, holding the shared list.']
      : ['watching', 'On a break — every site open.'];
  }
  if (cls) dot.classList.add(cls);
  text.textContent = label;
  let d = '';
  if (st.state === 'blocking' || st.state === 'watching') {
    if (st.activity) d = 'Cube: ' + st.activity;
    if (st.side) d += (d ? ' · ' : 'Cube: ') + 'side ' + st.side;
    if (st.state === 'blocking' && !st.onBreak) {
      d += (d ? ' · ' : '') + (st.sharedList ? 'the shared list' : 'its own list');
    }
    if (st.endsInSec > 0) d += (d ? ' · ' : 'Cube: ') + Math.ceil(st.endsInSec / 60) + ' min left';
  }
  if (st.state === 'unreachable') {
    d = 'Check the cube is on and on the same network as this computer. A cube with no session open may simply be asleep.';
  }
  if (st.at) d += (d ? '  ·  ' : '') + 'checked ' + new Date(st.at).toLocaleTimeString();
  detail.textContent = d;
}

async function ask(message) {
  try {
    return await api.runtime.sendMessage(message);
  } catch (_) {
    return null;
  }
}

async function refreshStatus() {
  const st = await ask('getStatus');
  if (st) renderStatus(st);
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
  try {
    origins.add(new URL(link).origin + '/*');
  } catch (_) {
    /* an unparseable link is reported separately */
  }
  for (const r of resolved) {
    for (const d of r.domains) {
      origins.add(`*://${d}/*`);
      origins.add(`*://*.${d}/*`);
    }
  }
  return [...origins];
}

function note(text, clearAfter) {
  el('saveNote').textContent = text;
  if (clearAfter) setTimeout(() => (el('saveNote').textContent = ''), clearAfter);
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

  let parsed;
  try {
    parsed = new URL(link);
  } catch (_) {
    note('That focus link is not a valid address.');
    return;
  }
  if (!parsed.searchParams.get('token')) {
    note('That link has no token. Copy the whole link from the cube.');
    return;
  }

  const inUse = listsInUse(settings);
  const origins = requiredOrigins(link, inUse);
  let granted = false;
  try {
    granted = await api.permissions.request({ origins });
  } catch (_) {
    granted = false;
  }
  if (!granted) {
    note('Not saved. The lock needs Allow to reach the cube and hold back the sites ' +
      'your lists name.');
    return;
  }
  await api.storage.local.set(settings);
  const allowNothing = inUse.map(resolveList).some((r) => r.mode === 'allow' && !r.domains.length);
  note(allowNothing
    ? 'Saved. A list that allows nothing sets every site but the cube aside while it runs.'
    : 'Saved. Each side holds back its list whenever its work timer runs.', 6000);
  // Show the tidied lists, so the owner sees what the rules were built from.
  draft.shared = toDraft(settings.shared);
  for (const side of SIDES) draft.lists[side] = toDraft(settings.lists[side]);
  render();
  // storage.onChanged reschedules and re-polls in the background; ask for the
  // fresh verdict so the status card here updates at once.
  const st = await ask('pollNow');
  if (st) renderStatus(st);
}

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
  });
}
for (const r of document.querySelectorAll('input[name=mode]')) {
  r.addEventListener('change', () => {
    readEditor();
    const d = editingDraft();
    if (d) d.mode = r.value === 'block' ? 'block' : 'allow';
    render();
  });
}
el('sites').addEventListener('input', readEditor);
el('save').addEventListener('click', save);
el('check').addEventListener('click', async () => {
  el('statusText').textContent = 'Checking…';
  const st = await ask('pollNow');
  if (st) renderStatus(st);
});

document.addEventListener('DOMContentLoaded', load);
// Keep the status fresh while the page is open.
setInterval(refreshStatus, 5000);
