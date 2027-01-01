// The pause page. A redirect target, and an extension page, so it can read the
// saved link from storage and ask the cube directly how long is left — the same
// /focus.json the worker polls. Best-effort: if the cube cannot be reached the
// page still stands on its static message. browser.js, sites.js and mark.js
// load first.

const params = new URLSearchParams(location.search);
const site = params.get('site');
if (site) document.getElementById('site').textContent = site;

// The lock's mark, shut: this page is what a shut lock looks like.
const markHost = document.getElementById('mark');
markHost.innerHTML = LOCK_MARKS.closed;
markHost.firstElementChild.classList.add('mark');

function parseLink(link) {
  try {
    const url = new URL(link);
    if (!url.searchParams.get('token')) return null;
    return url;
  } catch (_) {
    return null;
  }
}

// Always a way to the cube's own pages, which the lock never holds back: the
// timer can be ended there.
async function showAppLink() {
  const url = parseLink((await loadSettings()).link);
  if (!url) return;
  const a = document.getElementById('openApp');
  a.href = url.origin + '/';
  a.hidden = false;
}

async function tick() {
  const settings = await loadSettings();
  const link = settings.link;
  const url = parseLink(link);
  if (!url) return;
  try {
    const res = await fetch(url.toString(), { cache: 'no-store' });
    if (!res.ok) return;
    const data = await res.json();
    const leftEl = document.getElementById('left');
    const left = Number(data.endsInSec) > 0
      ? ' · ' + Math.ceil(data.endsInSec / 60) + ' min left' : '';
    // A break holds this page only when the owner keeps the shared list on
    // through breaks; it says so rather than claiming focus.
    const breakHeld = data['break'] && data.timing && !data.paused && settings.breaks === 'shared';
    if (data.focus || breakHeld) {
      // Still held: show what and how long, so the wall has a visible end.
      let msg = breakHeld ? 'On a break'
        : data.activity ? 'Focusing on ' + data.activity : 'Focusing';
      msg += left;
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

// The page the owner asked for rides in the fragment (pauseUrl() in
// background.js). Only an http or https address is followed; anything else
// reloads this page, which the worker has by then lifted or kept.
document.getElementById('reload').addEventListener('click', () => {
  const asked = location.hash.slice(1);
  if (/^https?:\/\//i.test(asked)) location.replace(asked);
  else location.reload();
});
showAppLink();
tick();
setInterval(tick, 10000);
