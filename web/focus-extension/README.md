# Pomocube focus lock

A small browser extension that watches your cube, blocks distracting sites
while a work timer is running, and tells you on the desktop when a Pomodoro or a
break is over. The cube stays the single source of truth for
"am I focusing"; this is one consumer of that truth. When the timer ends,
pauses, or the session closes, the sites come back on their own.

It is deliberately easy to switch off — it is friction, not a cage.

## How it works

The cube's firmware serves a small read-only endpoint:

```
GET http://pomocube.local/focus.json?token=…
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
is asking what next), `breakOver`, or `waiting`. The extension raises one
desktop notice when the phase changes into `complete` ("Pomodoro complete:
*activity*"), `breakOver` ("Break over") or `asking` ("Still on?"), and sets a
one-shot alarm for the moment a running countdown is due to end, so the notice
lands with the cube rather than a poll later. The cube is silent by design;
this is the second channel for an owner who is looking at a screen rather than
the glass, so the notices are silent too.

A notice is raised on a *change*, not on every poll: the last phase is kept in
session storage, which outlives the service worker sleeping, and polls that
overlap (the heartbeat and the end-of-countdown alarm firing together) share one
request. The phase the browser first finds the cube in is never announced.

The **Focus link** page (`/focus`, linked from Today and Device) gives the link ready to paste, with a button that tests it. If
`pomocube.local` will not resolve on a computer, or two cubes share a network,
use the numeric-address version from the same card.

Polling, not pushing, because the cube's HTTP server can't hold a live push open
to every watcher. A Manifest V3 service worker sleeps after ~30 s, so the
schedule lives in `chrome.alarms`. Chrome floors an alarm at about 30 seconds,
so blocking can lag the glass by up to that much — the one real cost of this
route, and fine for keeping you off Reddit.

## Install

The cube's **Focus link** page (`/focus`) walks through this with pictures.

1. Download [`focus-lock.zip`](https://jameswatts1990.github.io/pomocube/focus-lock.zip)
   and unzip it. (From a clone of this repository, use this folder instead.)
2. In Chrome or Edge, go to `chrome://extensions` (`edge://extensions`) and turn
   on **Developer mode**.
3. Select **Load unpacked** and choose the unzipped folder.
4. The lock's settings open by themselves. Paste the link from the cube's
   **Focus link** page, check the sites and select **Save**, then **Allow**.
   That grant lets the lock read the cube and redirect only the sites listed.

The site list starts with six common distractions. Edit it before saving.
If the cube's `.local` name does not resolve in this browser, paste the
numeric version of the link from the same page.

## Settings

- **Focus link** — the whole link copied from the cube's Focus link page, token and all.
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

iOS does not let a shortcut check a local address in the background, so you
run it as you start. It turns on the Work Focus until the Pomodoro is due to
end. The cube's **Focus link** page has the full guide with pictures:

- **iOS 27 or later:** copy the prompt on that page, which already holds your
  link, and paste it into a new shortcut.
- **Any version:** *Get Contents of URL* (your link) → *Get Dictionary Value*
  `focus` → *If* it is true: *Get Dictionary Value* `endsInSec`, *Adjust Date*
  (add that many seconds to Current Date), *Set Focus* Work on until the
  adjusted date. *Otherwise*: *Show Alert*.
- **One tap:** an NFC sticker on the desk with a *Run Immediately* automation
  runs it when you tap the phone on the sticker.

An open-ended timer has no end time, so the shortcut only follows Pomodoros.
A Focus silences notifications and can hide home-screen pages; it does not
stop an app opening.

### Pause, resume or end from the phone

The focus link only reads. To act on the timer, POST to the cube's `/control`
route with the separate control token from the Device page:

```
curl -X POST "http://pomocube.local/control" -d action=pause -d token=YOURTOKEN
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
