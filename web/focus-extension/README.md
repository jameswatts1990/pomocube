# Pomocube focus lock

A small browser extension for Chrome and Edge that watches your cube, holds
back distracting sites while a work timer is running, and tells you on the desktop
when a Pomodoro or a break is over. When the timer ends, pauses, or the session
closes, the sites come back on their own.

It is deliberately easy to switch off: it is friction, not a cage.

## At a glance

| | |
|---|---|
| **Works in** | Chrome and Edge (Manifest V3), loaded unpacked |
| **Reads** | The cube's read-only focus link, `/focus.json?token=…` |
| **Holds back** | Every site but the ones you allow (the default), or only the ones you block; only while a work timer runs |
| **Groups** | Ready-made lists to tick - Social, News, Video, Google Workspace, Code and more - plus sites of your own |
| **Breaks** | Sites open, unless you choose to keep blocking |
| **Tells you** | Pomodoro complete, break over, *Still on?*, and a cube that stops answering during a session |
| **If the cube goes quiet** | Sites open again by default; you can choose to hold the last block |
| **Lag** | Up to about 30 seconds after the glass, set by the browser |
| **Reaches** | This browser only, not other apps or your phone (see [Phone recipes](#phone-recipes)) |

The cube stays the single source of truth for "am I focusing"; the lock is one
consumer of that truth.

## Install

The cube's **Focus link** page (`/focus`, linked from **Today**, **Device** and
**Help**) walks through this with pictures, and gives you the link ready to
paste with a button that tests it.

1. Download [`focus-lock.zip`](https://jameswatts1990.github.io/pomocube/focus-lock.zip)
   and unzip it. (From a clone of this repository, use this folder instead.)
2. In Chrome or Edge, go to `chrome://extensions` (`edge://extensions`) and
   turn on **Developer mode**.
3. Select **Load unpacked** and choose the unzipped folder.
4. The lock's settings open by themselves. Paste the link from the cube's
   **Focus link** page.
5. Choose your sites. **Allow only these** is selected, with Google
   Workspace, Microsoft 365, Chat and meetings, and Search and reference
   ticked: while you focus, those open and every other site steps aside. Tick
   the groups you work in, add any sites of your own, or switch to **Block
   only these** to hold back just the groups and sites you choose instead.
6. Select **Save**, then **Allow** when the browser asks. In allow mode that
   grant covers every site, because any site may need to step aside; in block
   mode it covers the cube and the sites you chose, nothing more.

If the cube's `.local` name does not resolve in this browser, or two cubes
share a network, paste the numeric-address version of the link from the same
page.

The lock's toolbar button opens the same page, with a **Now** card at the top
that says what the lock is doing and a **Check now** button.

## Settings

| Setting | Default | What it does |
|---|---|---|
| **Focus link** | empty | The whole link copied from the cube's Focus link page, token and all. A link with no token is refused at Save. |
| **Allow only these** / **Block only these** | Allow | Allow: while you focus only the chosen sites open, and every other page goes to the pause page. Block: only the chosen sites go to the pause page. The cube's own pages always stay open. |
| **Groups** | Allow: Google Workspace, Microsoft 365, Chat and meetings, Search and reference. Block: Social, Video and streaming | Ready-made lists, below. Each mode keeps its own ticks, so switching back and forth loses nothing. |
| **Other sites to allow** / **to block** | empty | One per line, kept separately for each mode. Bare domains; `reddit.com` also covers `www.reddit.com` and other subdomains. A pasted address such as `https://www.reddit.com/r/x` is reduced to `reddit.com`. |
| **Keep the lock on during breaks** | off | A break is time the cube hands back, so sites open during one unless this is on. |
| **Check the cube every (seconds)** | 30 | From 15 to 600. The browser allows no less than about 30 seconds, whatever is set here. |
| **If the cube can't be reached, leave sites open** | on | With it off, a cube that is asleep or off the network keeps the last block in place until it answers again. |
| **Tell me when a Pomodoro or a break is over, or the cube stops answering** | on | One silent desktop notice for each change, never one for each check. |

The last three are under **More options**.

A lock set up before 0.6.0 stays in block mode with its list as it was: it
only becomes an allow list if you choose **Allow only these**.

### Groups

Any group can be allowed or blocked. The ones usually chosen in the mode on
show come first; the rest are under **More groups**. The full lists are in
[`sites.js`](sites.js).

| Group | Usually | For example |
|---|---|---|
| Social | blocked | facebook.com, instagram.com, x.com, tiktok.com, reddit.com, linkedin.com |
| News | blocked | bbc.co.uk, cnn.com, theguardian.com, nytimes.com, reuters.com, news.google.com |
| Video and streaming | blocked | youtube.com, netflix.com, twitch.tv, disneyplus.com, primevideo.com |
| Shopping | blocked | amazon.com, amazon.co.uk, ebay.com, etsy.com, temu.com (never the AWS console) |
| Games | blocked | steampowered.com, roblox.com, chess.com, epicgames.com |
| Sport | blocked | espn.com, skysports.com, theathletic.com, premierleague.com |
| Messaging | blocked | whatsapp.com, messenger.com, discord.com, telegram.org |
| Google Workspace | allowed | Docs, Drive, Gmail, Calendar, Meet, and Google sign-in |
| Microsoft 365 | allowed | office.com, sharepoint.com, Outlook, Teams, OneDrive, and Microsoft sign-in |
| Chat and meetings | allowed | slack.com, zoom.us, Teams, Meet, webex.com |
| Notes and projects | allowed | notion.so, trello.com, asana.com, atlassian.net, figma.com, overleaf.com |
| Code | allowed | github.com, gitlab.com, stackoverflow.com, developer.mozilla.org, pypi.org |
| Search and reference | allowed | Google search, bing.com, duckduckgo.com, wikipedia.org, dictionaries |
| Research papers | allowed | scholar.google.com, ncbi.nlm.nih.gov, arxiv.org, nature.com, doi.org |
| AI assistants | allowed | claude.ai, chatgpt.com, gemini.google.com, perplexity.ai |

Allow mode redirects only the page you navigate to, never what an allowed page
loads, so a document's fonts, scripts and embedded frames still arrive from
wherever they are served. A sign-in that sends you to another site does need
that site allowed: the office groups carry their own sign-in pages, and a
work single sign-on page can be added under **Other sites to allow**.

A cube that answers but *refuses the token* never causes a block, whichever
way the fail-open setting is set: you would have no working link to lift it
with.

### Notices

| Notice | When |
|---|---|
| **Pomodoro complete:** *activity* | A Pomodoro finishes and the glass asks what next. |
| **Break over** | A break finishes. |
| **Still on?** | The cube is asking whether you are still working. Answer on the cube within ten minutes, or the timer ends at when you were last seen. |
| **Cube unreachable** | The cube stops answering while a session is open. The notice says whether the lock is now off or holding the last block. |

The cube is silent by design, so the notices are silent too: they are a second
channel for an owner looking at a screen rather than the glass. The state the
browser first finds the cube in is never announced, and a cube that goes quiet
with no session open has usually just gone to sleep, so that is not announced
either.

### The toolbar badge

| Badge | Meaning |
|---|---|
| **25m** (red) | Blocking; a countdown has that many minutes left |
| **ON** (red) | Blocking an open-ended timer |
| *(none)* | Watching, no work timer running, or no link set yet |
| **OFF** (amber) | The cube cannot be reached and the lock has switched off |
| **ON** (amber) | The cube cannot be reached and the last block is being held |
| **!** (amber) | The cube refused this link: copy it again from Focus link |

Hover over the button for the same thing in a sentence.

### The pause page

A held-back site is redirected to a calm page, *Back to it.*, that names the site
and, while the cube can be reached, what you are focusing on and how many
minutes are left. Once the timer has ended it says so and offers to reload the
page.

## Permissions

| Permission | Why it is needed |
|---|---|
| `declarativeNetRequest` | To redirect held-back sites to the pause page without reading page content |
| `storage` | To keep your settings |
| `alarms` | To check the cube on a schedule that survives the browser putting the extension to sleep, and to catch the end of a countdown on time |
| `notifications` | For the Pomodoro complete, Break over, *Still on?* and Cube unreachable notices |
| Host access (optional) | Asked for at Save. Reading the cube needs access to its address, and redirecting a site needs access to that site. In block mode that is the cube and the sites you chose, nothing more; in allow mode any site may need redirecting, so it is every site. The lock still reads no page content. |

## Limits

- Governs **this browser only**, not other apps, other browsers or your phone.
  For the phone, see [Phone recipes](#phone-recipes) below.
- Up to about 30 to 60 seconds of lag after a timer starts, from the browser's
  alarm floor. The end of a countdown is caught on time by its own alarm.
- Managed work laptops often refuse extensions loaded with **Load unpacked**.
  Until the extension is published to a store, ask IT to allow it by its ID, or
  use it on a personal machine.
- Two clicks disable it. That is intended.

## How it works

The cube's firmware serves a small read-only endpoint:

```
GET http://pomocube.local/focus.json?token=…
{ "focus": true, "active": true, "timing": true, "paused": false,
  "break": false, "kind": "pomodoro", "phase": "running", "endsInSec": 1200,
  "activity": "Deep work" }
```

| Field | Meaning |
|---|---|
| `focus` | `true` only while a work timer is genuinely running: not paused, not on a break |
| `active` | A session is open |
| `timing`, `paused`, `break` | The raw flags, for a consumer with its own policy |
| `kind` | `pomodoro`, `open` (an open-ended timer) or `break` |
| `phase` | What the cube is waiting on (below) |
| `endsInSec` | Seconds left on a countdown; `0` for an open-ended timer, which has no end |
| `activity` | The name of the side in use |

`phase` is one of:

| Phase | On the glass |
|---|---|
| `idle` | No session open |
| `starting` | A side has just been set down and the timer is about to start |
| `running` | A timer or break is running |
| `paused` | Paused by hand, or because the cube is moving |
| `asking` | *Still on?* - the timer ends in ten minutes without an answer |
| `complete` | A Pomodoro has finished and the glass is asking what next |
| `breakOver` | A break has finished |
| `waiting` | A session is open with no timer running |

A wrong token is answered with **401**.

The extension polls this every interval and, while `focus` is true (or, with
**Keep blocking during breaks**, while a timer is running and not paused),
installs `declarativeNetRequest` rules that send pages to the pause page. In
block mode that is one rule for the chosen domains; in allow mode, one rule for
every web address except the chosen domains, and a higher-priority rule that
lets the cube's own address through. Only the page you navigate to is
redirected, not the requests a page makes. When the verdict goes false, the
rules come off.

A notice is raised on a *change* of phase, not on every poll: the last phase is
kept in session storage, which outlives the service worker sleeping, and polls
that overlap (the heartbeat and the end-of-countdown alarm firing together)
share one request. A one-shot alarm is set for the moment a running countdown
is due to end, so the notice lands with the cube rather than a poll later.

Polling, not pushing, because the cube's HTTP server cannot hold a live push
open to every watcher. A Manifest V3 service worker sleeps after about 30
seconds, so the schedule lives in `chrome.alarms`. Chrome floors an alarm at
about 30 seconds, so blocking can lag the glass by up to that much: the one
real cost of this route, and fine for keeping you off Reddit.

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

| Route | How |
|---|---|
| **iOS 27 or later** | Copy the prompt on that page, which already holds your link, and paste it into a new shortcut. |
| **Any version** | *Get Contents of URL* (your link) → *Get Dictionary Value* `focus` → *If* it is true: *Get Dictionary Value* `endsInSec`, *Adjust Date* (add that many seconds to Current Date), *Set Focus* Work on until the adjusted date. *Otherwise*: *Show Alert*. |
| **One tap** | An NFC sticker on the desk with a *Run Immediately* automation runs it when you tap the phone on the sticker. |

An open-ended timer has no end time, so the shortcut only follows Pomodoros.
A Focus silences notifications and can hide home-screen pages; it does not
stop an app opening.

### Start, pause, resume or end from the phone

The focus link only reads. To act on the timer, POST to the cube's `/control`
route with the separate control token from the Device page, as `token=` or in
an `X-Pomo-Token` header:

```
curl -X POST "http://pomocube.local/control" -d action=pause -d token=YOURTOKEN
```

| `action` | Does |
|---|---|
| `start` | With `side=1` to `4`: starts that side's timer, the way setting the cube down on it would, without the three-second wait. Only the side the cube is resting on, and never over a running or paused timer. The break side is chosen on the glass. |
| `pause` | Pauses the running timer |
| `resume` | Resumes a paused timer |
| `end` | Ends the session |

The cube answers **202** with `{"accepted":"pause","message":"Done."}` only
when the glass will carry the command out, and **409** when it cannot, with a
reason a shortcut can show as it is:

```
{"refused":"pause","reason":"menu-open",
 "message":"The cube's menu is open. Close it on the cube, then try again."}
```

| `reason` | Means |
|---|---|
| `menu-open` | Someone has the cube's menu open |
| `asking` | *Still on?* or *End this session?* is on the glass, and is the owner's to answer |
| `starting` | A timer is still starting |
| `nothing-running` | No timer is running |
| `already-paused` | The timer is already paused |
| `not-paused` | The timer is not paused |
| `moving` | The cube is in the hand or in a bag: set it down first |
| `no-session` | No session is open |
| `busy` | Another command arrived in the same instant |
| `other-face` | `start` only: the cube is resting on another side; the answer's `resting` field says which |
| `timer-running` | `start` only: a timer is running or paused; end it first |
| `side-disabled` | `start` only: that side is switched off |
| `battery-low` | `start` only: the battery is at its cut-off |
| `not-ready` | `start` only: setup or calibration is on the glass |

A refused command is not kept for later. A wrong token is answered with
**401**. On iPhone, *Get Contents of URL* with method POST and those form
fields does the same from a home-screen button; on Android, a Tasker *HTTP
Request* does. Keep the control token to yourself: unlike the focus link, it
can change what the cube is doing.

## Surfaces in step

The pause and options pages reuse the palette from `ESP32_S3_Pomodoro/Theme.h`
(paper `#f3f1eb`, surface `#fbfaf6`, ink `#141916`, muted `#525952`, mint accent
`#c9efe1`; the dark ground is ink). If those change in `Theme.h`, change them
here too: this is a fourth surface of the same product.
