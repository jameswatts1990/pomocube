// The pause page. A redirect target, and an extension page, so it can read the
// saved link from storage and ask the cube directly how long is left — the same
// /focus.json the worker polls. Best-effort: if the cube cannot be reached the
// page still stands on its static message.

const params = new URLSearchParams(location.search);
const site = params.get('site');
if (site) document.getElementById('site').textContent = site;

function parseLink(link) {
  try {
    const url = new URL(link);
    if (!url.searchParams.get('token')) return null;
    return url;
  } catch (_) {
    return null;
  }
}

async function tick() {
  const { link } = await chrome.storage.local.get({ link: '' });
  const url = parseLink(link);
  if (!url) return;
  try {
    const res = await fetch(url.toString(), { cache: 'no-store' });
    if (!res.ok) return;
    const data = await res.json();
    const leftEl = document.getElementById('left');
    if (data.focus) {
      // Still focusing: show what and how long, so the wall has a visible end.
      let msg = data.activity ? 'Focusing on ' + data.activity : 'Focusing';
      if (Number(data.endsInSec) > 0) {
        msg += ' · ' + Math.ceil(data.endsInSec / 60) + ' min left';
      }
      leftEl.textContent = msg;
      document.getElementById('ended').hidden = true;
      document.getElementById('reload').hidden = true;
    } else {
      // The timer is done. The worker lifts the block on its next poll; a reload
      // then goes straight through, so offer that rather than leaving the owner
      // on a page that has outlived its reason.
      leftEl.textContent = '';
      document.getElementById('ended').hidden = false;
      document.getElementById('reload').hidden = false;
    }
  } catch (_) {
    /* cube asleep or off-network; keep the static message */
  }
}

document.getElementById('reload').addEventListener('click', () => location.reload());
tick();
setInterval(tick, 10000);
