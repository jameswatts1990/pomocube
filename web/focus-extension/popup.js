// The toolbar popup. browser.js, sites.js, mark.js and status.js load first.

const NOW_IDS = { mark: 'nowMark', pill: 'nowPill', state: 'nowState', left: 'nowLeft', detail: 'nowDetail' };

async function show(poll) {
  const st = await askBackground(poll ? 'pollNow' : 'getStatus');
  if (st) renderNow(st, NOW_IDS);
}

async function load() {
  const s = await loadSettings();
  try {
    const origin = new URL(s.link).origin;
    document.getElementById('openApp').href = origin + '/';
    document.getElementById('openApp').hidden = false;
  } catch (_) {
    // No link yet: the popup's way forward is Settings.
    document.getElementById('settings').className = '';
    document.getElementById('check').hidden = true;
    document.getElementById('settings').classList.add('wide');
  }
  show(false);
}

document.getElementById('check').addEventListener('click', async (e) => {
  e.target.disabled = true;
  document.getElementById('nowState').textContent = 'Asking the cube\u2026';
  await show(true);
  e.target.disabled = false;
});
document.getElementById('settings').addEventListener('click', () => {
  api.runtime.openOptionsPage();
  window.close();
});
// The web app opens in a new tab; the popup has done its job.
document.getElementById('openApp').addEventListener('click', () => setTimeout(() => window.close(), 50));

document.addEventListener('DOMContentLoaded', load);
setInterval(() => show(false), 5000);
