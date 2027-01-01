# Pomocube focus lock

A small browser extension for Chrome, Edge and Firefox that watches your cube, holds
back distracting sites while a work timer is running, and tells you on the desktop
when a Pomodoro or a break is over. When the timer ends, pauses, or the session
closes, the sites come back on their own.

It is deliberately easy to switch off: it is friction, not a cage.

## At a glance

| | |
|---|---|
| **Works in** | Chrome and Edge, loaded unpacked; Firefox 128 or later, as a separate download (Manifest V3, one source) |
| **Reads** | The cube's read-only focus link, `/focus.json?token=…` |
| **Holds back** | Every site but the ones you allow (the default), or only the ones you block; only while a work timer runs |
| **Groups** | Sixteen ready-made lists to tick, each shown by its sites' logos - Social, News, Video, Betting, Google Workspace, Code and more - plus sites of your own |
| **Per side** | One shared list, or a list of its own for any side |
| **Breaks** | Every site open, unless you choose to hold the shared list; the badge counts the break down in the break colour |
| **Tells you** | Pomodoro complete, break over, *Still on?*, and a cube that stops answering during a session |
| **Always open** | The cube's web app, at any address it has, and everything else on your own network |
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
4. The lock's settings open by themselves, in a tab. Paste the link from the
   cube's **Focus link** page and select **Check now**, then **Allow**: the
   lock asks the cube there and then and says what it is doing, before
   anything is saved. Once the cube has answered, the guide to finding the
   link steps out of the way; it comes back for a different link, or one the
   cube refuses.
5. Choose your sites. **Allow only these** is selected, with Google
   Workspace, Microsoft 365, Chat and meetings, and Search and reference
   ticked: while you focus, those open and every other site steps aside. Tick
   the groups you work in, add any sites of your own, or switch to **Block
   only these** to hold back just the groups and sites you choose instead.
6. Select **Save**, then **Allow** when the browser asks. In allow mode that
   grant covers every site, because any site may need to step aside; in block
   mode it covers the cube and the sites you chose, nothing more.

### In Firefox

1. Download [`focus-lock-firefox.zip`](https://jameswatts1990.github.io/pomocube/focus-lock-firefox.zip)
   and unzip it. (From a clone, run `python scripts/build_focus_lock.py OUT`
   and unzip `OUT/focus-lock-firefox.zip`.)
2. Go to `about:debugging`, select **This Firefox**, then **Load Temporary
   Add-on…**, and choose `manifest.json` in the unzipped folder.
3. Carry on from step 4 above. Firefox asks for host access at Save in the
   same way; if it does not, grant it under the add-on's **Permissions** in
   `about:addons`.

Release Firefox keeps an add-on loaded this way only until it restarts, and
installs nothing permanently that Mozilla has not signed. To keep the lock
across restarts, use Firefox Developer Edition or Nightly with
`xpinstall.signatures.required` set to `false` in `about:config` and install the
zip from `about:addons` (**Install Add-on From File**), or sign it yourself as
an unlisted add-on on addons.mozilla.org.

If the cube's `.local` name does not resolve in this browser, or two cubes
share a network, paste the numeric-address version of the link from the same
page.

### Updating

Download the zip again and unzip it over the folder the lock was loaded from,
replacing its files. Then select **Update** at the top of
`chrome://extensions` (`edge://extensions`), or **Reload** beside the lock in
Firefox's `about:debugging`. The browser knows an unpacked lock by its folder,
so loading the new one from a different folder adds a second lock with none of
your settings; remove it and update the first instead.

The lock's toolbar button opens a small summary: what the lock is doing, how
long is left, **Check now**, **Settings** and a way to the cube's web app. The
settings page has the same **Now** panel beside the steps, and a **Help**
section under them that draws how the lock works, the two modes, the toolbar
button and the pause page, and lists every site in every group.

## Settings

| Setting | Default | What it does |
|---|---|---|
| **Focus link** | empty | The whole link copied from the cube's Focus link page, token and all. **Check now** beside it tests the link in the field, saved or not, and says whether the cube answered and what it is doing; a link the browser already lets the lock reach is tested as it is pasted. A link with no token is refused. |
| **Which list** | Shared | Tabs for the shared list and each of the four sides. A side uses **The shared list** until you give it **Its own list**; the list then holds only while that side runs. Each list has its own mode, groups and sites. |
| **Allow only these** / **Block only these** | Allow | Allow: while you focus only the chosen sites open, and every other page goes to the pause page. Block: only the chosen sites go to the pause page. The cube's own pages always stay open. |
| **Groups** | Allow: Google Workspace, Microsoft 365, Chat and meetings, Search and reference. Block: Social, Video and streaming | Ready-made lists, below. Each mode keeps its own ticks, so switching back and forth loses nothing. |
| **Other sites to allow** / **to block** | empty | One per line, kept separately for each mode. Bare domains; `reddit.com` also covers `www.reddit.com` and other subdomains. A pasted address such as `https://www.reddit.com/r/x` is reduced to `reddit.com`. |
| **During a break** | Every site open | A break is time the cube hands back, so every site opens. **The shared list** holds it through breaks as well, whichever side the break follows. |
| **Check the cube every (seconds)** | 30 | From 15 to 600. The browser allows no less than about 30 seconds, whatever is set here. |
| **If the cube can't be reached, leave sites open** | on | With it off, a cube that is asleep or off the network keeps the last block in place until it answers again. |
| **Tell me when a Pomodoro or a break is over, or the cube stops answering** | on | One silent desktop notice for each change, never one for each check. |

The last three are under **More options**. The page says **Unsaved changes**
beside **Save** until you save, since Save is where the browser asks for leave
to redirect sites.

**Appearance** in the page's top bar switches the lock's pages between dark,
the default - as a new cube's web app starts - and light. It is kept in this
browser only.

0.7.0 starts from its defaults: a lock that was set up on 0.6.0 or earlier
opens its settings on the first start after the update, with the link and the
lists to set again. 0.8.0 keeps 0.7.0's settings as they are: its new
sites join the groups they belong to, and its new group starts unticked.
0.8.1 keeps 0.8.0's, and makes Chrome and Edge hold sites back again: 0.8.0's
rule for your own network was too large for Chrome, which refused
every rule while the badge said the lock was on. 0.8.2 keeps 0.8.1's: its
pause page's **Reload the page** opens the page that was held back, and the
popup keeps its status when the browser stops the lock's background worker.
Every later version keeps what 0.8.1 stored, converting it if the way settings
are stored changes.

### Groups

Any group can be allowed or blocked. The ones usually chosen in the mode on
show come first; the rest are under **More groups**. The full lists are in
[`sites.js`](sites.js).

| Group | Usually | For example |
|---|---|---|
| Social | blocked | facebook.com, instagram.com, x.com, tiktok.com, reddit.com, threads.com, bsky.app, linkedin.com, quora.com, and the short links redd.it and fb.com |
| News | blocked | bbc.co.uk, theguardian.com, nytimes.com, cnn.com, Google News, Hacker News, msn.com (Edge's start page), the UK and US papers, tech news |
| Video and streaming | blocked | youtube.com and youtu.be, netflix.com, twitch.tv, disneyplus.com, primevideo.com, hbomax.com, ITVX, Channel 4 (never Google's sign-in step at accounts.youtube.com) |
| Shopping | blocked | amazon.co.uk, ebay.co.uk, etsy.com, temu.com, vinted.co.uk, the UK high street, Amazon's short links (never the AWS console) |
| Games | blocked | steampowered.com, roblox.com, chess.com, itch.io, browser-game sites, games news |
| Sport | blocked | premierleague.com, espn.com, skysports.com, score apps such as flashscore.com and fotmob.com, formula1.com |
| Betting and gambling | blocked | betfair.com, bet365.com, skybet.com, paddypower.com, draftkings.com, polymarket.com |
| Messaging | blocked | whatsapp.com, messenger.com, discord.com, telegram.org, Google Messages, and their invite links |
| Google Workspace | allowed | Docs, Drive, Gmail, Calendar, Meet, Keep, Classroom, and every step of Google sign-in |
| Microsoft 365 | allowed | Outlook, Teams, SharePoint, OneDrive, cloud.microsoft, and Microsoft sign-in |
| Chat and meetings | allowed | slack.com, zoom.us, Teams, Meet, webex.com, loom.com |
| Notes and projects | allowed | notion.so, trello.com, asana.com, Jira, miro.com, figma.com, canva.com, overleaf.com |
| Code | allowed | github.com, gitlab.com, stackoverflow.com, MDN, npm, PyPI, Microsoft Learn, the cloud consoles |
| Search and reference | allowed | Google search (.com and .co.uk), wikipedia.org, duckduckgo.com, bing.com, dictionaries, maps |
| Research papers | allowed | Google Scholar, PubMed, arXiv, bioRxiv, Europe PMC, the publishers, EMBL-EBI, Ensembl |
| AI assistants | allowed | claude.ai, chatgpt.com, gemini.google.com, perplexity.ai, mistral.ai |

Each card shows the logos of its first six sites, so a group says what it
holds at a glance; a site with no logo shows its initial. **Show all** on a
card opens its whole list in place, without ticking the group. The logos are the
sites' own marks, from [Simple Icons](https://simpleicons.org) (CC0), bundled
in `logos.js` rather than fetched, so the lock asks nothing of the network but
your cube. Some companies have asked Simple Icons not to carry their marks -
Microsoft, Amazon, LinkedIn and the BBC among them - and those show initials.

The lists were last reviewed on 31 December 2026: Threads moved to threads.com
and Max went back to HBO Max at hbomax.com in 2025, Microsoft 365 is moving to
cloud.microsoft, and Skype and Pocket have closed.

Allow mode redirects only the page you navigate to, never what an allowed page
loads, so a document's fonts, scripts and embedded frames still arrive from
wherever they are served. A sign-in that sends you to another site does need
that site allowed: the office groups carry their own sign-in pages, and a
work single sign-on page can be added under **Other sites to allow**.

### Always open

Addresses on your own network are never held back, in either mode: the cube
by its `.local` name, by the numeric address your router gave it today, or on
its setup network at `192.168.4.1`, and with it your router, a printer or a
NAS. Anything under `localhost`, `10.`, `172.16.` to `172.31.`, `192.168.` or
`169.254.`, or a name ending `.local`, `.lan`, `.home.arpa` or `.internal`,
always opens, and so does the address your focus link names. You can always
end a timer from the cube's web app, and the pause page has a button that
takes you there.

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

The button is the lock's own mark: the Pomocube disc and ring as the body of a
padlock. Its shackle is shut while sites are held back and open otherwise; the
badge says how long.

| Badge | Meaning |
|---|---|
| **25m** (red) | Blocking; a countdown has that many minutes left |
| **ON** (red) | Blocking an open-ended timer |
| **5m** (mint) | On a break with that many minutes left, in the break colour the glass uses, with every site open or the shared list held |
| *(none)* | Watching, no work timer running, or no link set yet |
| **OFF** (amber) | The cube cannot be reached and the lock has switched off |
| **ON** (amber) | The cube cannot be reached and the last block is being held |
| **!** (amber) | The cube refused this link: copy it again from Focus link. Or, with *Not held* in the popup, the browser refused the lock's rules and every site is open |

Hover over the button for the same thing in a sentence.

### The pause page

A held-back site is redirected to a calm page, *Back to it.*, that names the site
and, while the cube can be reached, what you are focusing on and how many
minutes are left, with a button to the cube's web app. Once the timer has ended
it says so and offers to reload the page.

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
- In release Firefox the lock lasts until the browser restarts (see
  [In Firefox](#in-firefox)).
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
  "activity": "Deep work", "side": 1, "colour": "#ffb38a" }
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
| `side` | The side whose timer is running or paused, 1 to 4, or 5 for a break taken on the base; `0` when no timer is |
| `colour` | That side's colour as `#rrggbb`, or the break colour on a break |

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
**During a break** set to the shared list, while a break is running and not
paused), picks the list - the side's own if it has one, otherwise the shared
one, and always the shared one on a break or from a cube too old to report
`side` - and
installs `declarativeNetRequest` rules that send pages to the pause page. In
block mode that is one rule for the chosen domains; in allow mode, one rule for
every web address except the chosen domains, and a higher-priority rule that
lets the cube's own address and the local network through (see
[Always open](#always-open)). Only the page you navigate to is
redirected, not the requests a page makes. When the verdict goes false, the
rules come off.

A notice is raised on a *change* of phase, not on every poll: the last phase is
kept in session storage, which outlives the service worker sleeping, and polls
that overlap (the heartbeat and the end-of-countdown alarm firing together)
share one request. A one-shot alarm is set for the moment a running countdown
is due to end, so the notice lands with the cube rather than a poll later.

The browser differences are in one file, [`browser.js`](browser.js): which
API object to call, the notice options Firefox refuses, and the badge's text
colour, which not every browser can set. The manifest's differences - an event
page that lists its scripts instead of a service worker, `options_ui`, and the
add-on's id, and a content security policy without Firefox's default
`upgrade-insecure-requests`, which would turn the read of
`http://pomocube.local` into an `https://` request the cube does not serve -
are written by `scripts/build_focus_lock.py` when it packages the Firefox zip;
the folder itself is the Chrome and Edge build.

The mark, its PNGs and `mark.js` are drawn by `scripts/focuslockicons.py`
(which also writes the firmware's `LockMark.h`, so the cube's Focus link page,
its tip cards and Help show the same padlock), and
`logos.js` by `scripts/sitelogos.py` from a Simple Icons package; neither is
edited by hand.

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

On the cube's own **Today** page, a signed-in browser has the same Pause,
Resume and End session as buttons on the live timer, with the same answers and
refusals, and needs no token.

## Surfaces in step

The lock's pages wear the cube's web app: `lock.css` declares the same palette
and scale as `ESP32_S3_Pomodoro/ConnectivityShell.cpp` and
`ESP32_S3_Pomodoro/Theme.h` (paper `#f3f1eb`, surface `#fbfaf6`, ink `#141916`,
ink surface `#212821`, muted `#525952` / `#aeb6af`, lime `#dfff72`, mint
`#c9efe1`, lilac `#d8d0ff`), the same rounded type, cards, fields, pill
buttons, ink top bar and ink hero panel, and the same dark override. The pause
page is the ink hero card on its own. The badge's break colour is the same
mint, or the colour the cube reports, with ink text. If those change in
`Theme.h`, change them here too: this is a fourth surface of the same product
(`docs/DESIGN.md` 21e).
