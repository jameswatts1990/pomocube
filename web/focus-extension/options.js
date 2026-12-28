// Options + status page. Extension pages run under a strict CSP that forbids
// inline script, so this is a separate file rather than a <script> block.

const DEFAULTS = {
  link: '',
  blocklist: [],
  blockDuringBreaks: false,
  intervalSec: 30,
  failOpen: true,
  notify: true,
};

const el = (id) => document.getElementById(id);

// A typed line may be a bare domain or a pasted URL; reduce both to the
// registrable-ish host the blocklist rules match on. Not a full public-suffix
// parse — a personal tool does not need one — but it strips scheme, path, and a
// leading www. so "https://www.reddit.com/r/x" and "reddit.com" agree.
function normaliseDomain(line) {
  let s = line.trim().toLowerCase();
  if (!s) return '';
  s = s.replace(/^[a-z]+:\/\//, '').split('/')[0].split('?')[0];
  s = s.replace(/^www\./, '');
  return /^[a-z0-9.-]+\.[a-z]{2,}$/.test(s) ? s : '';
}

// Offered in the box until the first save, so a new owner edits a list rather
// than starting from nothing. Never saved on their behalf.
const STARTER_SITES = ['reddit.com', 'youtube.com', 'x.com', 'facebook.com', 'instagram.com', 'tiktok.com'];

function load() {
  chrome.storage.local.get(DEFAULTS, (s) => {
    el('link').value = s.link || '';
    const sites = s.link ? s.blocklist || [] : STARTER_SITES;
    el('blocklist').value = sites.join('\n');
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
    unreachable: ['warn', "Cube unreachable. Focus lock off: blocked sites are open until it answers."],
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

// Origins we must hold to do the job: the cube itself (to fetch /focus.json) and
// each blocklisted site (a declarativeNetRequest redirect needs host access to
// the request it redirects). Requested at Save because permissions.request must
// run inside a user gesture. Least-privilege: only the sites actually listed.
function requiredOrigins(link, domains) {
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

function save() {
  const link = el('link').value.trim();
  const domains = el('blocklist').value.split('\n').map(normaliseDomain).filter(Boolean);
  const settings = {
    link,
    blocklist: [...new Set(domains)],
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

  const origins = requiredOrigins(link, settings.blocklist);
  chrome.permissions.request({ origins }, (granted) => {
    if (!granted) {
      el('saveNote').textContent = 'Not saved. The lock needs Allow to reach the cube and block those sites.';
      return;
    }
    chrome.storage.local.set(settings, () => {
      el('saveNote').textContent = 'Saved. These sites are blocked whenever a work timer runs.';
      // storage.onChanged reschedules and re-polls in the worker; ask for the
      // fresh verdict so the status card here updates at once.
      chrome.runtime.sendMessage('pollNow', (st) => {
        if (!chrome.runtime.lastError && st) renderStatus(st);
      });
      setTimeout(() => (el('saveNote').textContent = ''), 6000);
    });
  });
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
