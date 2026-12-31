// What the lock is doing, in words, for the settings page's Now panel and the
// toolbar popup - one table, so the two cannot describe the same moment
// differently. mark.js loads first.

// Sets the lock's mark inside an element: shut while sites are held back,
// open otherwise, as the toolbar button is drawn.
function putMark(target, shut) {
  if (!target) return;
  target.innerHTML = shut ? LOCK_MARKS.closed : LOCK_MARKS.open;
  const svg = target.firstElementChild;
  svg.classList.add('mark');
  svg.setAttribute('aria-hidden', 'true');
}

// st is the background's status (background.js). Returns the pill's tone and
// word, the headline, the minutes left (0 for none), the line of detail, and
// whether the lock is shut.
function describeStatus(st) {
  const out = { tone: '', pill: 'Starting', title: 'Starting\u2026', left: 0, detail: '', shut: false };
  const reached = st.state === 'blocking' || st.state === 'watching';
  if (st.state === 'blocking') {
    Object.assign(out, { tone: 'blocking', pill: 'Locked', title: 'Holding sites back.', shut: true });
  } else if (st.state === 'watching') {
    Object.assign(out, { tone: 'watching', pill: 'Open', title: 'Watching. No work timer running.' });
  } else if (st.state === 'unreachable') {
    // Said in full: whether the lock is still doing anything is the whole
    // question when the cube goes quiet (N9).
    Object.assign(out, st.blocking
      ? { tone: 'warn', pill: 'No answer', title: 'Cube unreachable. Keeping the last block.', shut: true }
      : { tone: 'warn', pill: 'No answer', title: 'Cube unreachable. Every site is open.' });
    out.detail = 'Check the cube is on and on the same network as this computer. A cube with no ' +
      'session open may simply be asleep.';
  } else if (st.state === 'badtoken') {
    Object.assign(out, { tone: 'warn', pill: 'Refused', title: 'The cube refused this link.' });
    out.detail = 'Copy it again from Focus link in the cube\u2019s web app.';
  } else if (st.state === 'refused') {
    // The cube asked for a list and the browser would not take the rules:
    // said as plainly as an unreachable cube, never as Locked.
    Object.assign(out, { tone: 'warn', pill: 'Not held', title: 'The browser refused the rules. Every site is open.' });
    out.detail = 'Update the focus lock. If it is already the latest, the browser\u2019s ' +
      'extension console names the rule it refused.';
  } else if (st.state === 'unconfigured') {
    Object.assign(out, { pill: 'Not set up', title: 'Paste your focus link to start.' });
  }
  if (reached && st.onBreak) {
    out.pill = 'Break';
    out.title = st.state === 'blocking' ? 'On a break, holding the shared list.'
      : 'On a break. Every site is open.';
  }
  if (reached) {
    const parts = [];
    if (st.activity) parts.push(st.activity);
    if (st.side) parts.push('side ' + st.side);
    if (st.state === 'blocking' && !st.onBreak) {
      parts.push(st.sharedList ? 'the shared list' : 'its own list');
    }
    out.detail = parts.join(' \u00b7 ');
    if (st.endsInSec > 0) out.left = Math.ceil(st.endsInSec / 60);
  }
  if (st.at) {
    const when = 'Checked ' + new Date(st.at).toLocaleTimeString([], { hour: 'numeric', minute: '2-digit' });
    out.detail = out.detail ? out.detail + ' \u00b7 ' + when : when;
  }
  return out;
}

// Fills a Now panel: elements with the ids given, any of which may be absent.
function renderNow(st, ids) {
  const d = describeStatus(st);
  const get = (k) => (ids[k] ? document.getElementById(ids[k]) : null);
  putMark(get('mark'), d.shut);
  const pill = get('pill');
  if (pill) {
    pill.className = 'pill' + (d.tone ? ' ' + d.tone : '');
    pill.textContent = d.pill;
  }
  if (get('state')) get('state').textContent = d.title;
  const left = get('left');
  if (left) {
    left.hidden = !d.left;
    left.textContent = '';
    if (d.left) {
      const small = document.createElement('small');
      small.textContent = d.left === 1 ? 'minute left' : 'minutes left';
      left.append(String(d.left), small);
    }
  }
  if (get('detail')) get('detail').textContent = d.detail;
}

async function askBackground(message) {
  try {
    return await api.runtime.sendMessage(message);
  } catch (_) {
    return null;
  }
}
