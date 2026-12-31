// Every difference between the browsers the focus lock runs in, in one file.
//
// The source is the same for Chrome, Edge and Firefox; the release script
// (scripts/build_focus_lock.py) packages it twice, changing only the manifest.
// What differs at run time is here, and nowhere else:
//
// - The namespace. Firefox offers `browser`, with promises; Chrome and Edge
//   offer `chrome`, whose Manifest V3 calls return promises too when given no
//   callback. Everything else in the lock calls `api`.
// - Notices. Firefox refuses a notification that names an option it does not
//   support - `silent` and `priority` among them - rather than ignoring it, so
//   they are taken off there. The notices stay silent in Firefox anyway: it
//   plays no sound for an extension's notification.
// - The badge's text colour. A break's badge is the light mint of the glass,
//   which white text would vanish into; setBadgeTextColor is newer than the
//   rest of the action API, so it is called only where it exists.

const api = globalThis.browser ?? globalThis.chrome;

// Firefox alone has runtime.getBrowserInfo.
const IS_FIREFOX = Boolean(globalThis.browser && globalThis.browser.runtime &&
  typeof globalThis.browser.runtime.getBrowserInfo === 'function');

function showNotice(id, options) {
  const opts = { ...options };
  if (IS_FIREFOX) {
    delete opts.silent;
    delete opts.priority;
  }
  return api.notifications.create(id, opts);
}

function setBadgeTextColour(colour) {
  if (api.action && typeof api.action.setBadgeTextColor === 'function') {
    api.action.setBadgeTextColor({ color: colour });
  }
}

// Where the browser lists its extensions, for the words on the options page.
const EXTENSIONS_PAGE = IS_FIREFOX ? 'about:addons' : 'chrome://extensions';
