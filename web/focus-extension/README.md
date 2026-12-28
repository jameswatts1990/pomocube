# Pomo Cube focus lock

A small browser extension that watches your cube, blocks distracting sites
while a work timer is running, and tells you on the desktop when a Pomodoro or a
break is over. The cube stays the single source of truth for
"am I focusing"; this is one consumer of that truth. When the timer ends,
pauses, or the session closes, the sites come back on their own.

It is deliberately easy to switch off — it is friction, not a cage.

## How it works

The cube's firmware serves a small read-only endpoint:

```
GET http://pomocube-xxxx.local/focus.json?token=…
{ "focus": true, "active": true, "timing": true, "paused": false,
  "break": false, "kind": "pomodoro", "phase": "running", "endsInSec": 1200,
  "activity": "Deep work" }
```

`focus` is `true` only while a work timer is genuinely running — not paused, not
on a break. The extension polls this every interval and, while `focus` is true,
installs `declarativeNetRequest` rules that redirect your blocklist to a calm
pause page. When it goes false, the rules come off.

`phase` says what the cube is waiting on: `idle`, `starting`, `running`,
`paused`, `asking` ("Still on?" is on the glass, and the timer ends in ten
minutes without an answer), `complete` (a Pomodoro has finished and the glass
is asking what next), `breakOver`, or `waiting`. The extension raises a desktop
notice when it changes to `asking`, `complete` or `breakOver`, and sets a one-shot alarm for the moment
a running countdown is due to end, so the notice lands with the cube rather than
a poll later.

Every cube has a name of its own, `pomocube-` and four letters or digits taken
from its network hardware (the setup network is `POMO-CUBE-` and the same four).
The Device page's **Focus link** card gives the link with that name already in
it. Firmware that ships the per-cube names also answers to the old shared
`pomocube.local` for one release, so a link saved before then keeps working
until the next update; paste the new one from the card before that.

Polling, not pushing, because the cube's HTTP server can't hold a live push open
to every watcher. A Manifest V3 service worker sleeps after ~30 s, so the
schedule lives in `chrome.alarms`. Chrome floors an alarm at about 30 seconds,
so blocking can lag the glass by up to that much — the one real cost of this
route, and fine for keeping you off Reddit.

## Install

1. In the cube's web app, open **Device**, find the **Focus link** card and press **Copy**.
2. In Chrome or Edge, go to `chrome://extensions`, turn on **Developer mode**,
   choose **Load unpacked**, and select this `focus-extension` folder.
3. Open the extension's options (the toolbar icon, or the Extensions menu).
4. Paste the focus link, list the sites to block (one per line), and **Save**.
   The browser will ask permission for the cube and those sites — that grant is
   what lets the lock read the cube and redirect the blocked pages.

If the cube's `.local` name will not resolve in this browser (some networks and
phones can't), paste the numeric-address version of the link shown on the same card.

## Settings

- **Focus link** — the whole line copied from the dashboard, token and all.
- **Blocklist** — bare domains (`reddit.com` covers `www.` and other subdomains).
- **Keep blocking during breaks** — off by default; a break is time the cube
  hands back.
- **Check every N seconds** — floored at ~30 s by the browser.
- **Tell me when a Pomodoro or a break is over, or the cube stops answering** —
  on by default. A desktop notice, once per change, never for the state the
  browser found the cube in. "Cube unreachable" is raised once when the cube
  stops answering during an open session, and says whether the lock is now off
  (fail-open) or holding the last block. A cube that goes quiet with no session
  open has usually just gone to sleep, so that is not announced.
- **If the cube can't be reached, leave sites open** — on by default. With it
  off, an asleep or off-network cube keeps the last block in place until it
  answers again. Either way the popup says so in words, and the toolbar badge
  reads **OFF** while an unreachable cube has switched the lock off. A cube that answers but *refuses the token* never blocks, either
  way — you'd have no working link to lift it with.

## Permissions

- `declarativeNetRequest` — to redirect blocked sites without reading page content.
- `storage`, `alarms` — settings and the poll schedule.
- `notifications` — the Pomodoro-complete and break-over notices.
- Host access is **optional** and requested at Save for exactly the cube's
  address and the sites you list, nothing more. Redirecting a site to the pause
  page requires host access to that site; that is the only reason it is asked.

## Limits

- Governs **this browser only** — not other apps, other browsers, or your phone.
  For the phone, see **Phone recipes** below.
- Up to ~30–60 s of latency after a timer starts, per the alarm floor. The end
  of a countdown is caught on time by its own alarm.
- Managed work laptops often refuse extensions loaded with **Load unpacked**.
  Until the extension is published to a store, ask IT to allow it by its ID, or
  use it on a personal machine.
- Two clicks disable it. That is intended.

## Phone recipes

The phone is the distraction most people actually need held off, and no
extension reaches it. Both recipes read the same `/focus.json` link. They need
the phone on the same network as the cube, and the numeric-address form of the
link if your phone cannot resolve the cube's `.local` name (most Android phones
cannot).

### Android (Tasker)

1. **Profile → Time**: from 00:00 to 23:59, repeat every 2 minutes.
2. **Task**: *Net → HTTP Request*, method GET, URL your focus link, timeout 5 s.
3. *If* `%http_data` matches `*"focus":true*`: *Audio → Do Not Disturb*, mode
   *Priority* (or *Alarms only*).
4. *Else*: *Do Not Disturb*, mode *Allow all*.

Two minutes is a reasonable trade: each request is a few hundred bytes, and the
cube's endpoint never wakes it from sleep or touches its storage.

### iPhone (Shortcuts)

iOS does not let a shortcut poll a local address in the background, so the
iPhone version is started by you rather than by the cube:

1. New shortcut, *Get Contents of URL*: your focus link.
2. *Get Dictionary Value* `focus`, and *Get Dictionary Value* `endsInSec`.
3. *If* `focus` is true: *Set Focus*, Do Not Disturb, **On until** *Adjust
   Date* (current date plus `endsInSec` seconds). *Otherwise*: *Show Alert* "The
   cube is not timing anything".
4. Add it to the home screen, or to the action button, and run it as you turn the
   cube. The Focus lifts itself when the Pomodoro is due to end.

### Pause, resume or end from the phone

The focus link only reads. To act on the timer, POST to the cube's `/control`
route with the separate control token from the Device page:

```
curl -X POST "http://pomocube-xxxx.local/control" -d action=pause -d token=YOURTOKEN
```

`action` is `pause`, `resume` or `end`. The cube answers **202** with
`{"accepted":"pause"}` only when the glass will carry the command out, and
**409** when it cannot, with a reason a shortcut can show as it is:

```
{"refused":"pause","reason":"menu-open",
 "message":"The cube's menu is open. Close it on the cube, then try again."}
```

`reason` is one of `menu-open`, `asking` ("Still on?" or "End this session?"
is on the glass, and is the owner's to answer), `starting`, `nothing-running`,
`already-paused`, `not-paused`, `moving` (set the cube down first),
`no-session` or `busy` (another command arrived in the same instant). A
refused command is not kept for later. On iPhone, *Get Contents of URL* with
method POST and those two form fields does the same from a home-screen button;
on Android, a Tasker *HTTP Request* does. Keep the control token to yourself:
unlike the focus link, it can change what the cube is doing.

## Surfaces in step

The pause and options pages reuse the palette from `ESP32_S3_Pomodoro/Theme.h`
(paper `#f3f1eb`, surface `#fbfaf6`, ink `#141916`, muted `#525952`, mint accent
`#c9efe1`; the dark ground is ink). If those change in `Theme.h`, change them
here too — this is a fourth surface of the same product.
