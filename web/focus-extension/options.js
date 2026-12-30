// Options + status page. Extension pages run under a strict CSP that forbids
// inline script, so this is a separate file rather than a <script> block.

// SITE_GROUPS, STARTER_GROUPS, SETTINGS_DEFAULTS, effectiveMode and
// resolveSites come from sites.js, loaded first, so this page and the worker
// read the settings the same way.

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

// The page keeps a draft for each mode, so flicking between Allow and Block
// to compare loses nothing typed into the other. Only the mode on show when
// Save is pressed becomes the lock's mode, but both drafts are kept.
const draft = {
  mode: 'allow',
  allow: { groups: [], sites: '' },
  block: { groups: [], sites: '' },
};

const MODE_COPY = {
  allow: {
    note: 'While you focus, only the sites below open. Every other page steps ' +
      'aside, and the cube\'s own pages always stay open.',
    own: 'Other sites to allow',
    saved: 'Saved. Only these sites open while a work timer runs.',
    perm: 'When you save, the browser asks to let the lock read the cube and ' +
      'redirect any site, because in this mode any site may need to step aside. ' +
      'Select <b>Allow</b>.',
  },
  block: {
    note: 'While you focus, the sites below step aside. Everything else stays open.',
    own: 'Other sites to block',
    saved: 'Saved. These sites are blocked whenever a work timer runs.',
    perm: 'When you save, the browser asks to let the lock read the cube and ' +
      'redirect the sites you chose, nothing more. Select <b>Allow</b>.',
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
  box.addEventListener('change', readGroups);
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
function renderGroups() {
  const mode = draft.mode;
  const main = el('groupsMain');
  const more = el('groupsMore');
  main.textContent = '';
  more.textContent = '';
  for (const g of SITE_GROUPS) {
    const card = groupCard(g);
    card.querySelector('input').checked = draft[mode].groups.includes(g.id);
    (g.use === mode ? main : more).append(card);
  }
  const otherTicked = SITE_GROUPS.some((g) => g.use !== mode && draft[mode].groups.includes(g.id));
  el('groupsMore').parentElement.open = otherTicked;
  el('groupsHeading').textContent = mode === 'allow' ? 'Groups to allow' : 'Groups to block';
}

function readGroups() {
  draft[draft.mode].groups = [...document.querySelectorAll('.group input:checked')].map((b) => b.value);
}

function showMode(mode) {
  // Keep what was typed for the mode being left before drawing the other.
  draft[draft.mode].sites = el('sites').value;
  draft.mode = mode;
  for (const r of document.querySelectorAll('input[name=mode]')) r.checked = r.value === mode;
  el('modeNote').textContent = MODE_COPY[mode].note;
  el('ownLabel').textContent = MODE_COPY[mode].own;
  el('permNote').innerHTML = MODE_COPY[mode].perm;
  el('sites').value = draft[mode].sites;
  renderGroups();
}

function load() {
  chrome.storage.local.get(SETTINGS_DEFAULTS, (s) => {
    el('link').value = s.link || '';
    // A new owner (no link saved yet) starts from the starter groups; anyone
    // who has saved sees exactly what they saved, even an empty choice.
    const fresh = !s.link;
    draft.allow.groups = fresh && !s.allowGroups.length ? STARTER_GROUPS.allow : s.allowGroups;
    draft.block.groups = fresh && !s.blockGroups.length ? STARTER_GROUPS.block : s.blockGroups;
    draft.allow.sites = (s.allowlist || []).join('\n');
    draft.block.sites = (s.blocklist || []).join('\n');
    draft.mode = effectiveMode(s);
    el('sites').value = draft[draft.mode].sites;
    showMode(draft.mode);
    el('blockDuringBreaks').checked = Boolean(s.blockDuringBreaks);
    el('intervalSec').value = s.intervalSec || 30;
    el('failOpen').checked = s.failOpen !== false;
    el('notify').checked = s.notify !== false;
  });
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
  const key = st.state === 'unreachable' && st.blocking ? 'unreachableHeld' : st.state;
  const [cls, label] = table[key] || table.idle;
  if (cls) dot.classList.add(cls);
  text.textContent = label;
  let d = '';
  if (st.state === 'blocking' || st.state === 'watching') {
    if (st.activity) d = 'Cube: ' + st.activity;
    if (st.endsInSec > 0) d += (d ? ' · ' : 'Cube: ') + Math.ceil(st.endsInSec / 60) + ' min left';
  }
  if (st.state === 'unreachable') {
    d = 'Check the cube is on and on the same network as this computer. A cube with no session open may simply be asleep.';
  }
  if (st.at) d += (d ? '  ·  ' : '') + 'checked ' + new Date(st.at).toLocaleTimeString();
  detail.textContent = d;
}

function refreshStatus() {
  chrome.runtime.sendMessage('getStatus', (st) => {
    if (chrome.runtime.lastError || !st) return;
    renderStatus(st);
  });
}

// Origins we must hold to do the job: the cube itself (to fetch /focus.json)
// and each site a rule may redirect (a declarativeNetRequest redirect needs
// host access to the request it redirects). Requested at Save because
// permissions.request must run inside a user gesture. Block mode asks for only
// the sites chosen; allow mode cannot know in advance which site the owner
// will wander to, so it has to ask for them all.
function requiredOrigins(link, mode, domains) {
  if (mode === 'allow') return ['*://*/*'];
  const origins = [];
  try {
    origins.push(new URL(link).origin + '/*');
  } catch (_) {
    /* an unparseable link is reported separately */
  }
  for (const d of domains) {
    origins.push(`*://${d}/*`, `*://*.${d}/*`);
  }
  return origins;
}

function ownSites(text) {
  return [...new Set(text.split('\n').map(normaliseDomain).filter(Boolean))];
}

function save() {
  readGroups();
  draft[draft.mode].sites = el('sites').value;
  const link = el('link').value.trim();
  const settings = {
    link,
    mode: draft.mode,
    allowGroups: draft.allow.groups,
    allowlist: ownSites(draft.allow.sites),
    blockGroups: draft.block.groups,
    blocklist: ownSites(draft.block.sites),
    blockDuringBreaks: el('blockDuringBreaks').checked,
    intervalSec: Math.max(15, Math.min(600, Number(el('intervalSec').value) || 30)),
    failOpen: el('failOpen').checked,
    notify: el('notify').checked,
  };

  let parsed;
  try {
    parsed = new URL(link);
  } catch (_) {
    el('saveNote').textContent = 'That focus link is not a valid address.';
    return;
  }
  if (!parsed.searchParams.get('token')) {
    el('saveNote').textContent = 'That link has no token. Copy the whole link from the cube.';
    return;
  }

  const { mode, domains } = resolveSites(settings);
  const origins = requiredOrigins(link, mode, domains);
  chrome.permissions.request({ origins }, (granted) => {
    if (!granted) {
      el('saveNote').textContent = mode === 'allow'
        ? 'Not saved. Allow mode needs Allow to reach the cube and hold back other sites.'
        : 'Not saved. The lock needs Allow to reach the cube and block those sites.';
      return;
    }
    chrome.storage.local.set(settings, () => {
      el('saveNote').textContent = mode === 'allow' && !domains.length
        ? 'Saved. With nothing allowed, every site but the cube steps aside while a work timer runs.'
        : MODE_COPY[mode].saved;
      // Show the tidied list, so the owner sees what the rules were built from.
      el('sites').value = (mode === 'allow' ? settings.allowlist : settings.blocklist).join('\n');
      // storage.onChanged reschedules and re-polls in the worker; ask for the
      // fresh verdict so the status card here updates at once.
      chrome.runtime.sendMessage('pollNow', (st) => {
        if (!chrome.runtime.lastError && st) renderStatus(st);
      });
      setTimeout(() => (el('saveNote').textContent = ''), 6000);
    });
  });
}

for (const r of document.querySelectorAll('input[name=mode]')) {
  r.addEventListener('change', () => { readGroups(); showMode(r.value); });
}
el('save').addEventListener('click', save);
el('check').addEventListener('click', () => {
  el('statusText').textContent = 'Checking…';
  chrome.runtime.sendMessage('pollNow', (st) => {
    if (!chrome.runtime.lastError && st) renderStatus(st);
  });
});

document.addEventListener('DOMContentLoaded', load);
// Keep the status fresh while the page is open.
setInterval(refreshStatus, 5000);
