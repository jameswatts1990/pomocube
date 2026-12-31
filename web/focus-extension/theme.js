// The appearance, set before the page paints. Loaded in <head>, before the
// stylesheet has anything to draw, so a light page never flashes dark.
//
// Dark unless the owner chose light: a new cube's web app starts dark
// (DESIGN.md 2b), and the lock has no way to ask the cube which it is set to.
// Kept in the extension's own localStorage rather than with the settings, so
// it is read synchronously here, and so changing it does not set the
// background re-reading the cube as a settings change does.
(function () {
  let mode = 'dark';
  try {
    if (localStorage.getItem('appearance') === 'light') mode = 'light';
  } catch (_) {
    /* storage refused: stay dark */
  }
  document.documentElement.dataset.theme = mode;
}());

function setAppearance(mode) {
  const next = mode === 'light' ? 'light' : 'dark';
  document.documentElement.dataset.theme = next;
  try {
    localStorage.setItem('appearance', next);
  } catch (_) {
    /* kept for this page only */
  }
  return next;
}
