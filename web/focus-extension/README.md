# Pomo Cube focus lock

A small browser extension that watches your cube and blocks distracting sites
while a work timer is running. The cube stays the single source of truth for
"am I focusing"; this is one consumer of that truth. When the timer ends,
pauses, or the session closes, the sites come back on their own.

It is deliberately easy to switch off — it is friction, not a cage.

## How it works

The cube's firmware serves a small read-only endpoint:

```
GET http://pomocube.local/focus.json?token=…
{ "focus": true, "active": true, "timing": true, "paused": false,
  "break": false, "kind": "pomodoro", "endsInSec": 1200, "activity": "Deep work" }
```

`focus` is `true` only while a work timer is genuinely running — not paused, not
on a break. The extension polls this every interval and, while `focus` is true,
installs `declarativeNetRequest` rules that redirect your blocklist to a calm
pause page. When it goes false, the rules come off.

Polling, not pushing, because the cube's HTTP server can't hold a live push open
to every watcher. A Manifest V3 service worker sleeps after ~30 s, so the
schedule lives in `chrome.alarms`. Chrome floors an alarm at about 30 seconds,
so blocking can lag the glass by up to that much — the one real cost of this
route, and fine for keeping you off Reddit.

## Install

1. In the cube dashboard, open **Config → Focus link** and press **Copy**.
2. In Chrome or Edge, go to `chrome://extensions`, turn on **Developer mode**,
   choose **Load unpacked**, and select this `focus-extension` folder.
3. Open the extension's options (the toolbar icon, or the Extensions menu).
4. Paste the focus link, list the sites to block (one per line), and **Save**.
   The browser will ask permission for the cube and those sites — that grant is
   what lets the lock read the cube and redirect the blocked pages.

If `pomocube.local` will not resolve in this browser (some networks and phones
can't), paste the numeric-address version of the link shown on the same card.

## Settings

- **Focus link** — the whole line copied from the dashboard, token and all.
- **Blocklist** — bare domains (`reddit.com` covers `www.` and other subdomains).
- **Keep blocking during breaks** — off by default; a break is time the cube
  hands back.
- **Check every N seconds** — floored at ~30 s by the browser.
- **If the cube can't be reached, leave sites open** — on by default. With it
  off, an asleep or off-network cube keeps the last block in place until it
  answers again. A cube that answers but *refuses the token* never blocks, either
  way — you'd have no working link to lift it with.

## Permissions

- `declarativeNetRequest` — to redirect blocked sites without reading page content.
- `storage`, `alarms` — settings and the poll schedule.
- Host access is **optional** and requested at Save for exactly the cube's
  address and the sites you list, nothing more. Redirecting a site to the pause
  page requires host access to that site; that is the only reason it is asked.

## Limits

- Governs **this browser only** — not other apps, other browsers, or your phone
  (for the phone, see the Shortcuts/Tasker recipes in the project docs).
- Up to ~30–60 s of latency after a timer starts or ends, per the alarm floor.
- Two clicks disable it. That is intended.

## Surfaces in step

The pause and options pages reuse the palette from `ESP32_S3_Pomodoro/Theme.h`
(paper `#f3f1eb`, surface `#fbfaf6`, ink `#141916`, muted `#525952`, mint accent
`#c9efe1`; the dark ground is ink). If those change in `Theme.h`, change them
here too — this is a fourth surface of the same product.
