// Today: the dashboard at /, and the live panel and strip it carries.
//
// One of the files Connectivity is split across, one per page or route
// family; see Connectivity.h for the class and ConnectivityPages.h for the
// few file-local helpers more than one page uses.

#include "Connectivity.h"
#include "LockMark.h"
#include "Theme.h"

#include <time.h>

namespace {

// jsonEscape() covers the JSON grammar, which is all handleLive() needs: its
// body is served as application/json and never parsed as markup. Seeding the
// same object into a <script> element is a different context - an activity name
// containing </script> would close the block and run whatever followed it, and
// activity names are typed by the owner. An escaped u003C is legal JSON that
// parses back to '<', so it neutralises </script>, <script and <!-- at once
// without changing the value the browser ends up with.
String scriptJson(const String& json) {
  String output;
  output.reserve(json.length() + 16);
  // Built from code points because the escape written literally in this file
  // would be a universal character name, and the compiler would fold it back
  // into the very '<' this exists to remove.
  const char ESCAPED_LT[] = {0x5C, 'u', '0', '0', '3', 'C', 0};
  for (size_t i = 0; i < json.length(); ++i) {
    if (json[i] == '<') {
      output += ESCAPED_LT;
    } else {
      output += json[i];
    }
  }
  return output;
}

// The same digits the glass is showing, formatted from CoreLogic rather than
// from a second copy of the rule - see timerDigitsText().
String liveDigits(uint32_t seconds) {
  char output[TIMER_DIGITS_SIZE];
  timerDigitsText(seconds, output, sizeof(output));
  return String(output);
}

}  // namespace

void Connectivity::handleDashboard() {
  if (!authenticated()) return requireLogin();
  if (!config_->isSetupComplete()) {
    server_.sendHeader("Location", "/setup");
    server_.send(302);
    return;
  }
  const time_t now = timeValid() ? time(nullptr) : 0;
  // Computed once and shared: the "Today" tile used to derive its own day
  // boundary from UTC (now - now % 86400) while the target bars below used
  // local midnight, so the two figures on the same page disagreed by the UTC
  // offset - an hour apart all summer under the default Europe/London zone.
  time_t localMidnight = 0;
  time_t weekMidnight = 0;
  if (now > 0) {
    struct tm local{};
    localtime_r(&now, &local);
    local.tm_hour = local.tm_min = local.tm_sec = 0;
    // Let mktime resolve DST for midnight itself rather than inheriting the
    // flag for the current time, which is wrong on the two transition days.
    local.tm_isdst = -1;
    struct tm week = local;
    localMidnight = mktime(&local);
    // The week's first midnight, stepped on the field for the same reason
    // focusBuckets() steps its weeks that way: across a clock change, seven
    // times 86400 seconds back is an hour off a midnight.
    week.tm_mday -= daysIntoWeek(static_cast<uint8_t>(week.tm_wday),
                                 timeLocale().weekStart);
    weekMidnight = mktime(&week);
  }
  // The one live element on the page. Everything else is history - closed
  // records, with the timer still open stepped onto them by the script - so
  // this is what tells the owner the tab is still true, and the script below
  // refreshes the page when it stops being so.
  //
  // It takes two forms. A timer with digits on it gets the full panel: the
  // cube's own face at the top of the page, with the rest of the page dimmed
  // behind it, because for as long as a timer is running that is the only thing
  // here that is not yesterday's news. An idle cube keeps the one-line strip -
  // there is nothing to enlarge, and a page that dimmed itself around "The cube
  // is idle." would be shouting about nothing.
  const bool liveFace = liveFaceReady();
  // Three regions the dashboard script swaps in place when the timer changes
  // phase (A9): the live panel, the strip that stands in for it, and the
  // figures. Each is always present, empty when it has nothing to show, so
  // the swap never has to work out where a region should go.
  String body = "<main>";
  // A Pause, Resume or End session posted with no script comes back here with
  // the cube's verdict (handleLiveControl()). Said as the cube said it: a
  // refusal in the cube's own sentence, and a yes only because the cube gave
  // one.
  if (server_.hasArg("control")) {
    const RemoteVerdict verdict = remoteVerdictFromCode(server_.arg("control").c_str());
    if (verdict == RemoteVerdict::Accept) {
      const String did = server_.arg("did");
      body += "<p class='cal-live ready' role='status'>";
      body += did == "pause"    ? "The cube has paused the timer."
              : did == "resume" ? "The cube has resumed the timer."
                                : "The cube has ended the session.";
      body += "</p>";
    } else {
      body += "<p class='error' role='alert'>";
      body += remoteVerdictText(verdict);
      body += "</p>";
    }
  }
  body += "<div id='dash-top'>";
  if (liveFace) {
    body += "<div class='screen-dim' aria-hidden='true'></div>";
    body += livePanel();
  }
  body += "</div>";
  body += "<div class='page-intro'>"
          "<h1>Today, at a glance.</h1><p class='lede'>Where your focus went today, side by side with your targets.</p></div>";
  // The pass the glass reads (focusSummary()): the streak, this week by side,
  // last week by day and side for the review, and the marks. Taken once, up
  // here, for every figure on the page that needs it.
  const DeviceConfig& c = config_->data();
  const HistoryStore::FocusSummary summary =
      history_->focusSummary(now, timeLocale().weekStart, c.ext.restDayMask);
  // The weekly review (C5), on the first day of the owner's week, above the
  // figures and outside the regions the script swaps, so Done stays done.
  if (now > 0) {
    struct tm local{};
    localtime_r(&now, &local);
    if (weekReviewDay(static_cast<uint8_t>(local.tm_wday), timeLocale().weekStart)) {
      uint16_t daily[4];
      uint8_t dailyCounted = 0;
      dailyTargets(daily, dailyCounted);
      uint8_t enabled = 0, weeklyCounted = 0;
      for (uint8_t side = 1; side <= 4; ++side) {
        const ActivityConfig& a = c.activities[side - 1];
        if (a.enabled) enabled = static_cast<uint8_t>(enabled | (1U << (side - 1)));
        if (weeklyTargetCounted(a.enabled, c.ext.weeklyTargetOnMask, side)) {
          weeklyCounted = static_cast<uint8_t>(weeklyCounted | (1U << (side - 1)));
        }
      }
      const int32_t today =
          civilDayNumber(local.tm_year + 1900, local.tm_mon + 1, local.tm_mday);
      const int32_t lastWeekFirst = today - 7;
      const WeekReview review = weekReview(
          summary.sides.lastWeek, weekdayOfCivilDay(lastWeekFirst), enabled, daily,
          dailyCounted, c.ext.weeklyTargetMinutes, weeklyCounted, c.ext.restDayMask);
      if (review.seconds > 0) {
        // Last week's marks: those crossed between its first midnight and this
        // week's, each the epoch the mark's record ended at.
        struct tm lastWeekStart = local;
        lastWeekStart.tm_hour = lastWeekStart.tm_min = lastWeekStart.tm_sec = 0;
        lastWeekStart.tm_mday -= 7;
        lastWeekStart.tm_isdst = -1;
        const time_t from = mktime(&lastWeekStart);
        body += weekReviewHtml(review, lastWeekFirst, summary.streakDays,
                               marksEarnedBetween(summary.marks, from, weekMidnight),
                               false);
      }
    }
  }
  body += "<div id='dash-strip'>";
  if (!liveFace) {
    body += "<p class='cal-live' id='live-strip' role='status' aria-live='polite'>" +
            liveStrip() + "</p>";
  }
  body += "</div><div id='dash-figures'>";
  // Above the tiles, not below them: the tiles are what the page is for, and a
  // warning printed under them is read after the reader has decided they are
  // done. Below the intro, though - the banner is not the page's subject.
  body += batteryBanner();
  body += storageBanner();
  // Before the first record, the page has nothing of the owner's to show, and
  // the tiles below read as zeros on a cube that has not been used. So it
  // shows how one is used instead, and goes for good with the first timer
  // saved: the same lifetime as the focus link's card, keyed on the history
  // itself so there is nothing extra to store.
  if (history_->isEmpty() && !live_.sessionActive) {
    // Start session comes first: a side set down on the standby clock starts
    // nothing since turn to start was retired, and this is the first thing a
    // new owner reads on their own network. Worded as the strip's first frame.
    body += "<section class='first-run'><h2>Your first session</h2><p class='muted'>"
            "Press <b>Start session</b> on the clock (double tap Pip for the "
            "clock first), then rest a numbered side on the desk. These are the screens you will meet, in order. "
            "<a href='/help'>Help</a> has every gesture.</p>";
    body += sessionStrip(-1);
    body += "</section>";
  }

  // The day's total target: the counted sides only, as the glass's day ring
  // counts them - enabled, and with their daily target switched on.
  // None at all on a rest day (C1), as on the glass.
  uint32_t targetMinutes = 0;
  for (uint8_t side = 1; side <= 4 && !summary.restToday; ++side) {
    const ActivityConfig& activity = config_->data().activities[side - 1];
    if (dailyTargetCounted(activity.enabled, config_->data().dailyTargetOffMask,
                           side)) {
      targetMinutes += activity.dailyTargetMinutes;
    }
  }
  // The timer and session still open, cut to what each figure adds. A timer
  // is not stamped with when today's part of it began, so its share of today
  // is its tracked time up to the seconds since midnight - exact unless it
  // was paused across midnight, which is minutes on one night at most.
  HistoryStore::LiveFigures open;
  const uint32_t sinceMidnight =
      localMidnight > 0 && now > localMidnight ? static_cast<uint32_t>(now - localMidnight) : 0;
  const uint32_t timerToday = min(live_.trackedSeconds, sinceMidnight);
  if (live_.onBreak) open.breakToday = timerToday;
  else open.workToday = timerToday;
  open.sessionOpen = live_.sessionActive;
  open.wall = liveWallSeconds();
  open.sessionToday = live_.sessionStart > 0 && live_.sessionStart >= localMidnight;
  open.sessionThisWeek = live_.sessionStart > 0 && live_.sessionStart >= weekMidnight;
  body += history_->dashboardHtml(
      now, localMidnight, weekMidnight, targetMinutes, open,
      now > 0 ? weekRingsHtml(summary.sides.week, live_.onBreak ? 0 : live_.side,
                              open.workToday)
              : String());
  // Offered until something has read the focus link once, then gone for good.
  // The feature is worth having and nothing on the cube points to it, so the
  // one page every owner opens carries the way in, wearing the lock's own mark
  // so the add-on is recognisable as the thing this card set up.
  if (!config_->focusLinkUsed()) {
    body += "<section class='tip-card'>" LOCK_MARK_SVG "<div><h2>Quiet distractions while you work</h2>"
            "<p class='muted'>Your browser or phone can set distracting sites aside "
            "whenever a work timer runs.</p></div>"
            "<a class='button' href='/focus'>Set up the focus link &rarr;</a></section>";
  }
  if (now > 0) {
    // Disabled sides are skipped rather than drawn at nought. A side the owner
    // switched off can never accrue a minute, so its bar was a target that
    // could not move and read as a day gone wrong.
    uint8_t shown = 0;
    String cards;
    // One scan of the store for all four rings, taken before the loop rather
    // than inside it. Asking per side read the whole history four times over to
    // draw one row.
    uint32_t sideSeconds[4] = {0, 0, 0, 0};
    history_->secondsForSidesSince(localMidnight, sideSeconds);
    uint8_t enabledSides = 0;
    for (uint8_t side = 1; side <= 4; ++side) {
      const ActivityConfig& activity = config_->data().activities[side - 1];
      if (!activity.enabled) continue;
      ++enabledSides;
      // A side whose target is switched off has asked to be left out of the
      // day, and a ring with nothing to fill towards would draw it at nought.
      if (sideFlag(static_cast<uint8_t>(config_->data().dailyTargetOffMask),
                   side)) {
        continue;
      }
      ++shown;
      // The running timer's side counts it now, the same as the tiles above.
      const uint32_t closedSeconds = sideSeconds[side - 1];
      const uint32_t liveSeconds =
          !live_.onBreak && live_.side == side ? open.workToday : 0;
      const uint32_t minutes = (closedSeconds + liveSeconds) / 60;
      const uint32_t percent = min(100UL, minutes * 100UL / activity.dailyTargetMinutes);
      // The ring is the product's mark for progress towards a target, on the
      // glass and on the live face above - so the day's targets use it too
      // rather than the browser's own bar. 3.6 degrees a percent, held as
      // integers because a fractional degree is invisible and the arithmetic
      // is cheaper.
      const uint32_t sweep = percent * 36 / 10;
      // data-side, data-target and data-base let the script step the ring,
      // its percentage and its figure as the running timer counts.
      cards += "<article class='rhythm-card' data-ring='side' data-side='" + String(side) +
               "' data-target='" + String(activity.dailyTargetMinutes) +
               "' data-base='" + String(closedSeconds) + "' style='--side-accent:" +
               colourHex(activity.colour) + "'><div class='rhythm-dial' style='--fill:" +
               String(sweep) +
               // Four rings sharing one label read identically to a screen
               // reader. The name is what tells them apart, and valuetext is
               // what stops the percentage being read without its minutes.
               "' role='progressbar' aria-valuemin='0' aria-valuemax='100' aria-valuenow='" +
               String(percent) + "' aria-valuetext='" + String(minutes) + " of " +
               String(activity.dailyTargetMinutes) + " minutes' aria-label='" +
               htmlEscape(activity.name) + ", today against a daily target of " +
               String(activity.dailyTargetMinutes) + " minutes'><span class='rhythm-pct'>" +
               String(percent) + "<small>%</small></span></div>"
               "<b><span class='side-dot' aria-hidden='true'></span>Side " + String(side) +
               "</b><span class='rhythm-name'>" + htmlEscape(activity.name) +
               "</span><span class='rhythm-figure'>" + String(minutes) + " / " +
               String(activity.dailyTargetMinutes) + "m</span></article>";
    }
    body += "<h2>Daily rhythm</h2>";
    if (summary.restToday) {
      body += "<div class='empty'>A rest day, so no daily targets today. Anything "
              "you do still counts, towards your totals and your streak. Rest days "
              "are set in <a href='/sides'>Sides</a>.</div>";
    } else if (shown) {
      body += "<div class='rhythm'>" + cards + "</div>";
    } else if (enabledSides) {
      body += "<div class='empty'>No side has a daily target switched on. Set "
              "one in <a href='/sides'>Sides</a>.</div>";
    } else {
      body += "<div class='empty'>Every side is switched off, so nothing is being "
              "tracked. Turn one back on in <a href='/sides'>Sides</a>.</div>";
    }
  } else {
    // Previously the whole section simply vanished, alongside a hero reading
    // nought - a clock that has never been set looked exactly like a day with
    // no work in it.
    body += "<h2>Daily rhythm</h2><div class='empty'>The cube's clock has not been "
            "set yet, so it cannot tell which minutes belong to today. Connect it "
            "to Wi-Fi, or use <b>Sync time now</b> on the Device page.</div>";
  }
  // Today's, rather than the last eight whenever they happened. The page is
  // "Today, at a glance" from its heading down, and a list that quietly reached
  // back into last week was the one thing on it that was not about today.
  //
  // Each session card lists the timers inside it. A session is the unit an
  // owner recognises - "this morning" - and which timers made it up is the
  // question they ask second. Laid out as History's list is - the day's
  // heading and figures, then its sessions behind one Show - so a day reads
  // the same on both pages; on Today that list is the one day.
  // Between the day's targets and its sessions: the other thing the day's work
  // is climbing towards. From the summary pass taken at the top of the page,
  // which the weekly review and the week tile's rings read too.
  body += marksNextHtml(summary);
  body += "<h2>Today's sessions</h2>";
  if (now > 0) {
    const HistoryStore::SessionDays days = sessionDays(now);
    body += history_->sessionsHtml(localMidnight, 8, false, timeLocale(), false, 0, &days);
  } else {
    body += "<div class='empty'>The cube's clock has not been set yet, so it cannot "
            "tell which sessions belong to today.</div>";
  }
  // The focus link stays reachable from here after the tip above has gone. The
  // tip retires once the link has been read, but an owner setting up a second
  // browser, or a phone, still starts from Today - and had nothing to follow.
  body += "<p class='actions'><a class='button' href='/history'>View history &rarr;</a>"
          "<a class='button secondary' href='/focus'>Set up focus &rarr;</a></p></div>";
  // /live touches no storage - see handleLive() - so the poll is cheap, and the
  // PAGE is reloaded only when a timer starts or stops, because that is the
  // only moment the closed records under the figures change - the open timer
  // is added to them in the browser (figures()). Not reloaded, in fact:
  // the page is fetched and its three regions swapped in place, so the
  // reader's scroll position, an open session card and the keyboard focus
  // outside them survive a pause or a finished Pomodoro (A9). Only a failed
  // fetch falls back to a reload. Reloading on a schedule
  // instead would scan the history file on a timer for as long as any tab
  // stayed open.
  //
  // Two cadences. The digits are stepped locally once a second, the way the
  // glass steps its own, so the panel is a clock rather than a figure that
  // lurches every poll. The poll itself only has to catch drift and state
  // changes: five seconds while a timer runs, because a panel this large still
  // counting after the timer has ended is the one failure worth spending a
  // request on, and the original twenty when there is nothing counting.
  //
  // Neither cadence runs while the tab is hidden. Every request holds the cube
  // at 160 MHz for twelve seconds (HARDWARE_NOTES), so a pinned tab polling
  // all day keeps it at its high clock all day for a page nobody is reading.
  // Hiding the tab stops the schedule and the local count; showing it polls at
  // once, and until that poll answers the face is marked stale, because the
  // figure it holds is however old the hiding made it. The tab's title goes
  // back to the page's own while hidden for the same reason: a countdown in
  // the title that nothing reconciles would miss a pause or a finish.
  body += "<script>(function(){"
          "const el=function(id){return document.getElementById(id);};"
          // Bound again after a swap, which replaces the nodes they name.
          "let panel,strip,lead,figEl,hint,nameEl,clockEl,kindEl,battEl,battText,acts,answer,said=null;"
          "function bind(){panel=el('live-panel');strip=el('live-strip');"
          "lead=el('live-lead');figEl=el('live-figure');hint=el('live-hint');"
          "nameEl=el('live-name');clockEl=el('live-clock');kindEl=el('live-kind');"
          "battEl=el('live-battery');battText=el('live-battery-text');"
          "acts=el('live-actions');answer=el('live-answer');"
          // A Pause swaps the panel when the cube confirms it; the answer the
          // owner was just given is carried into the new one for a while.
          "if(answer&&said&&Date.now()-said.at<20000){answer.className='live-answer'+(said.ok?'':' refused');"
          "answer.textContent=said.text;}}"
          "bind();if(!panel&&!strip)return;"
          // Seeded with the object the panel above was built from, so the clock
          // is already ticking rather than holding its first value until the
          // first poll lands.
          "let state=" + scriptJson(liveJson()) + ",stale=false,timer=0,busy=false;"
          // face is in the key because the two forms of this element are chosen
          // server-side: the panel appearing or leaving is a different page.
          // The battery's level and closed notice are in it too, so the banner
          // above the figures comes and goes with them without a reload.
          "function keyOf(s){return s.session+'|'+s.timing+'|'+s.face+'|'+s.name+'|'+s.battery+'|'+s.batteryClosed;}"
          // Keyed from the state the page was rendered from, not from nothing:
          // a first poll that only took note of what it found let a timer
          // started between the page loading and that poll keep the one-line
          // strip for the whole of its run, with the face never arriving.
          "let last=keyOf(state);"
          "const ORBIT=" + String(static_cast<uint32_t>(T_ORBIT_PIP_DEGREES)) + ";"
          "function pad(n){return (n<10?'0':'')+n;}"
          // timerDigitsText(), in the browser. The one place that rule is
          // written twice, and unavoidably: nothing else can format the local
          // ticks between polls.
          "function digits(s){const h=Math.floor(s/3600);"
          "return (h?pad(h)+':':'')+pad(Math.floor(s/60)%60)+':'+pad(s%60);}"
          "function figure(s){const m=Math.floor(s.seconds/60);let f;"
          "if(s.seconds<60){f=s.seconds+(s.seconds===1?' second':' seconds');}"
          "else if(m<60){f=m+(m===1?' minute':' minutes');}"
          "else{f=Math.floor(m/60)+' h '+(m%60)+' min';}"
          "return f+(s.countdown?' left':' so far');}"
          "function sentence(s){if(!s.session)return 'The cube is idle.';"
          "if(s.timing){const what=s['break']?'On a break':('Working on '+s.name);"
          "return what+' '+String.fromCharCode(183)+' '+figure(s);}"
          "if(s.paused&&s.offer)return 'Timer paused, waiting on whether to start '+s.offer+'.';"
          "if(s.paused)return 'Session running, timer paused.';"
          "return 'Session running, no timer.';}"
          // Written only when it actually changes, so the live region announces
          // at the granularity of the words - about once a minute - rather than
          // once for every second the digits step.
          "function set(node,text){if(node&&node.textContent!==text)node.textContent=text;}"
          // The tab carries the timer too, so a dashboard in a tab beside the
          // one being read still says how long is left - and says Done when a
          // Pomodoro finishes, which is the moment the glass is easiest to
          // miss. A page served over plain http is not a secure context, so the
          // browser offers it no notifications; the title is what it has. A
          // hidden tab gives it up, along with the polls that kept it true.
          "const base=document.title;"
          "function title(s){let t=base;"
          "if(s.phase==='complete')t='Done \\u00b7 '+s.name;"
          "else if(s.phase==='breakOver')t='Break over \\u00b7 Pomo';"
          "else if(s.phase==='asking')t='Still on? \\u00b7 Pomo';"
          "else if(s.timing)t=digits(s.seconds)+' \\u00b7 '+(s['break']?'Break':s.name);"
          "if(document.title!==t)document.title=t;}"
          // The day's figures under the panel: each span's closed records
          // (data-base) plus what is still open, so they count with the clock
          // rather than holding still until the timer closes. A today-bound
          // figure adds no more of the timer than has passed since midnight,
          // the same cut the server made when it rendered the span.
          "function since(){const m=new Date();m.setHours(0,0,0,0);"
          "return Math.max(0,Math.floor((Date.now()-m.getTime())/1000));}"
          "function figures(s){const brk=!!s['break'],tr=s.tracked||0,wall=s.session?(s.wall||0):0,"
          "day=Math.min(tr,since());"
          "document.querySelectorAll('[data-live]').forEach(function(n){const k=n.dataset.live;"
          "const t=n.dataset.day?day:tr;"
          "const v=(+n.dataset.base||0)+(k==='wall'?wall:(k==='break')===brk?t:0);"
          "set(n,n.dataset.unit==='h'?(v/3600).toFixed(1):String(Math.floor(v/60)));});"
          // A ring is a side's (data-side) or the day's, which any work fills.
          "document.querySelectorAll('[data-ring]').forEach(function(c){"
          "const mine=!brk&&(c.dataset.ring==='work'||s.side===+c.dataset.side);"
          "const tg=+c.dataset.target||1,v=(+c.dataset.base||0)+(mine?day:0);"
          "const m=Math.floor(v/60),p=Math.min(100,Math.floor(m*100/tg));"
          "const d=c.classList.contains('rhythm-dial')?c:c.querySelector('.rhythm-dial'),pc=c.querySelector('.rhythm-pct');"
          "if(d){d.style.setProperty('--fill',Math.floor(p*36/10));"
          "if(d.getAttribute('aria-valuenow')!==String(p))d.setAttribute('aria-valuenow',p);"
          "const vt=m+' of '+tg+' minutes';if(d.getAttribute('aria-valuetext')!==vt)d.setAttribute('aria-valuetext',vt);}"
          "if(pc&&pc.firstChild)set(pc.firstChild,String(p));"
          "set(c.querySelector('.rhythm-figure'),m+' / '+tg+'m');});}"
          "function paint(){if(!state)return;const s=state;title(s);figures(s);"
          "if(strip){set(strip,sentence(s));"
          "strip.className='cal-live'+(s.timing?' ready':'');return;}"
          "const d=digits(s.seconds);set(clockEl,d);"
          "clockEl.className='live-clock'+(d.length>5?' long':'');"
          "set(nameEl,s.name);set(kindEl,s.paused?'Paused':s.kind);"
          "kindEl.className='live-kind'+(s.paused?' paused':'');"
          "panel.style.setProperty('--live-accent',s.colour);"
          "if(s.target>0){"
          "const done=Math.min(1,Math.max(0,(s.target-s.seconds)/s.target));"
          "panel.style.setProperty('--live-sweep',Math.round(done*360));"
          "panel.style.setProperty('--live-spin',0);}"
          // Six degrees a second is one turn a minute, which is ORBIT_PERIOD_MS
          // - so the browser's pip sits where the glass's pip sits.
          "else{panel.style.setProperty('--live-sweep',ORBIT);"
          "panel.style.setProperty('--live-spin',(s.seconds%60)*6);}"
          // The battery chip: shown only below the glass's low line, and its
          // glyph filled to the figure. Hidden is an attribute, not a class,
          // so a reader skips it with the chip.
          "if(battEl){const low=s.battery&&s.battery!=='fine';battEl.hidden=!low;"
          "battEl.className='live-battery'+(s.battery==='critical'?' critical':'');"
          "set(battText,s.batteryText||'');const g=battEl.querySelector('i');"
          "if(g)g.style.width=Math.min(100,s.batteryPercent||0)+'%';}"
          "if(acts){const pb=acts.querySelector('[value=pause]'),rb=acts.querySelector('[value=resume]');"
          "if(pb)pb.hidden=!!s.paused;if(rb)rb.hidden=!s.paused;}"
          "set(lead,s['break']?'On a break.':('Working on '+s.name+'.'));"
          "set(figEl,(s.paused?'Paused '+String.fromCharCode(183)+' ':'')+figure(s));"
          "set(hint,s.phase==='asking'"
          "?('The cube is asking whether you are still on '+s.name+'. Answer it there, or it ends the timer at when you were last seen.')"
          ":s.paused&&s.offer"
          "?('The cube is asking whether to start '+s.offer+'. Answer it there.')"
          ":(s.paused?'Tap Resume on the cube, or end the timer there.'"
          ":'Tap the cube to pause, or hold it for the menu.'));}"
          // A clock that keeps counting after the cube stops answering is
          // exactly the lie the live element exists to prevent, so lost contact
          // stops the tick and says so on the panel itself.
          "function halt(text){stale=true;"
          "if(strip){strip.textContent=text;strip.className='cal-live';return;}"
          "panel.classList.add('stale');set(hint,text);}"
          // The swap. The figures always; the panel and strip only when the
          // panel itself appears or leaves, since paint() keeps a standing one
          // current on its own.
          "async function refresh(face){try{"
          "const r=await fetch(location.pathname,{cache:'no-store'});if(!r.ok)throw 0;"
          "const doc=new DOMParser().parseFromString(await r.text(),'text/html');"
          "const ids=face?['dash-top','dash-strip','dash-figures']:['dash-figures'];"
          "ids.forEach(function(id){const a=el(id),b=doc.getElementById(id);"
          "if(a&&b)a.innerHTML=b.innerHTML;});"
          "if(face){document.body.classList.toggle('live-focus',!!el('live-panel'));"
          "const lp=el('live-panel');if(lp)lp.classList.add('arrive');"
          "bind();faded=-1;shade();}"
          "}catch(e){location.reload();}}"
          // Session wall time runs through pauses, tracked time only while the
          // timer counts - the same split the store records them under. A
          // timer still inside its provisional window reports nothing tracked
          // and is left at nothing until a poll says it has been kept.
          "function advance(){if(stale||!state)return;"
          "if(state.session&&state.wall>0)state.wall++;"
          "if(!state.timing){figures(state);return;}"
          "if(state.tracked>0)state.tracked++;"
          "state.seconds=state.target>0?Math.max(0,state.seconds-1):state.seconds+1;"
          "paint();}"
          "function hidden(){return document.visibilityState==='hidden';}"
          // The only way a poll is scheduled, so a hidden tab schedules none.
          "function later(ms){clearTimeout(timer);timer=hidden()?0:setTimeout(poll,ms);}"
          // Stale without the lost-contact complaint: nothing has failed, the
          // figure is only old. Cleared by the next poll that answers.
          "function rest(){stale=true;if(document.title!==base)document.title=base;"
          "if(strip){set(strip,'Catching up with the cube.');strip.className='cal-live';return;}"
          "panel.classList.add('stale');set(hint,'Catching up with the cube.');}"
          "async function poll(){busy=true;try{const r=await fetch('/live',{cache:'no-store'});"
          // A lapsed session must not be reported as an idle cube.
          "if(r.status===401){busy=false;halt('Signed out. Reload to sign in again.');return;}"
          "if(!r.ok)throw 0;const s=await r.json();"
          "const key=keyOf(s);"
          "const swap=last!==key,faceSwap=swap&&state.face!==s.face;"
          "last=key;state=s;"
          "if(swap)await refresh(faceSwap);"
          // An answer that lands after the tab was hidden is already old by the
          // time anyone sees it, so it leaves the face stale for the next one.
          "if(hidden())rest();"
          "else{stale=false;if(panel)panel.classList.remove('stale');paint();}"
          "}catch(e){halt('Lost contact with the cube. Reload to try again.');}"
          // Every second through a countdown's last minute, so the tab says Done
          // when the glass does rather than up to five seconds after it; the
          // cube names the rest of the cadence, two seconds on external power.
          "busy=false;"
          "later(state&&state.timing?(state.countdown&&state.seconds<=60?1000:(state.poll||5000)):20000);}"
          // A poll still in flight when the tab returns schedules the next one
          // itself, so returning starts one only when none is running.
          "document.addEventListener('visibilitychange',function(){"
          "if(hidden()){clearTimeout(timer);timer=0;rest();}"
          "else if(!busy){clearTimeout(timer);poll();}});"
          // Scrolling is the way out of the dim, and now the main one: hover is
          // not, deliberately, so this is what has to carry it. Turning to the
          // history means scrolling to it, and by the time the panel has left
          // the top of the window the veil is only in the way of the figures
          // the owner scrolled down to read. It ramps rather than switches, so
          // the lights come up as the panel leaves, and it is a position rather
          // than a one-way trip - scrolling back to the panel dims again.
          //
          // Quantised rather than continuous:
          // the veil is blurring the whole viewport behind it, and re-rasterising
          // that on every scroll frame is the one thing on this page that could
          // actually stutter. Eighths across the ramp is a step roughly every
          // 32 px of scroll - under a pixel of blur at a time, which is below
          // what the eye separates - for a fraction of the repaints.
          //
          // Only the ramp lives here. What a ramp of 1 or 0 looks like is in
          // the CSS, which scales both the darkness and the blur by it.
          // D1. The answer is the cube's: a 202 is a command the glass will carry
          // out, and a 409 carries the reason in the cube's own words. Either
          // way the page polls at once rather than redrawing what it assumes
          // happened, so the face changes only when the cube says it has.
          // Delegated, because a swap replaces the form; a browser that cannot
          // name the button pressed posts the form instead, as with no script.
          "const DONE={pause:'The cube has paused the timer.',resume:'The cube has resumed the timer.',"
          "end:'The cube has ended the session.'};"
          "document.addEventListener('submit',async function(e){const f=e.target;"
          "if(!f||f.id!=='live-actions'||!e.submitter)return;e.preventDefault();"
          "const action=e.submitter.value,bs=f.querySelectorAll('button');"
          "bs.forEach(function(b){b.disabled=true;});"
          "if(answer){answer.className='live-answer';set(answer,'Asking the cube'+String.fromCharCode(8230));}"
          "let text,ok=false;"
          "try{const r=await fetch('/live/control',{method:'POST',cache:'no-store',"
          "body:new URLSearchParams({action:action,reply:'json'})});"
          "if(r.status===401){text='Signed out. Reload to sign in again.';}"
          "else{let j={};try{j=await r.json();}catch(x){}"
          "ok=r.status===202;text=ok?DONE[action]:(j.message||'The cube did not answer. Try again.');}"
          "}catch(x){text='Lost contact with the cube. Try again.';}"
          "bs.forEach(function(b){b.disabled=false;});"
          "said={text:text,ok:ok,at:Date.now()};"
          "if(answer){answer.className='live-answer'+(ok?'':' refused');set(answer,text);}"
          "if(!busy){clearTimeout(timer);poll();}});"
          "let faded=-1;"
          "function shade(){const dim=document.querySelector('.screen-dim');if(!dim)return;"
          "const ramp=Math.max(0,1-window.scrollY/260);"
          "const step=Math.round(ramp*8)/8;"
          "if(step!==faded){faded=step;dim.style.setProperty('--dim-fade',step);}}"
          "addEventListener('scroll',shade,{passive:true});shade();"
          "setInterval(advance,1000);paint();"
          "if(hidden())rest();else later(panel?5000:20000);})();</script></main>";
  sendPage(200, "Dashboard", body,
                                      liveFace ? String("live-focus") : String());
}

// The same sentence the script keeps current, rendered server-side so the strip
// is right on first paint rather than blank until the first poll lands.
String Connectivity::liveStrip() const {
  if (!live_.sessionActive) return "The cube is idle.";
  if (live_.timing) {
    const String what = live_.onBreak ? String("On a break")
                                      : String("Working on ") + htmlEscape(live_.activity);
    return what + " &#183; " + liveTimerText(live_);
  }
  if (live_.paused && live_.offer.length()) {
    return String("Timer paused, waiting on whether to start ") +
           htmlEscape(live_.offer) + ".";
  }
  if (live_.paused) return "Session running, timer paused.";
  return "Session running, no timer.";
}

// The kind line under the digits, worded exactly as renderTimer() words it. The
// cube and the browser must not disagree about what sort of timer this is.
String Connectivity::liveKindLabel() const {
  if (live_.onBreak) return "Break";
  return live_.pomodoro ? "Pomodoro" : "Open timer";
}

// A face is only worth enlarging when there are digits on it. An idle cube, or
// a session whose timer has not started, keeps the one-line strip - the panel
// would be a large empty circle asserting a timer that does not exist.
bool Connectivity::liveFaceReady() const {
  return live_.sessionActive && (live_.timing || live_.paused);
}

// The cube's timer face, rebuilt in the browser.
//
// Geometry is Theme.h read as fractions of the diameter rather than restated:
// the ring's outer radius is T_RING_OUTER of T_CENTRE and its inner radius is
// T_RING_INNER, so the annulus lands on the same fractions of the same circle
// the panel draws. The ring is a conic gradient, which starts at twelve and
// runs clockwise - the convention drawRing() spells out in trigonometry.
//
// An open-ended timer orbits the same short arc for the same reason: a filling
// ring on a timer with no target reads as one approaching full. The arc is
// T_ORBIT_PIP_DEGREES wide and its rotation is stepped once a second by the
// script below, which is the cadence the glass repaints at, so the two marks
// sit at the same angle when the cube and the browser are side by side.
String Connectivity::livePanel() const {
  const bool open = live_.targetSeconds == 0;
  // The pip's phase, from the figure rather than from trackedMs: an open timer
  // counts up, so its display seconds ARE its tracked seconds, and orbitPhase()
  // turns once a minute.
  const uint32_t sweep =
      open ? static_cast<uint32_t>(T_ORBIT_PIP_DEGREES)
           : (live_.seconds >= live_.targetSeconds
                  ? 360UL
                  : (live_.targetSeconds - live_.seconds) * 360UL /
                        live_.targetSeconds);
  const uint32_t spin = open ? (live_.seconds % 60UL) * 6UL : 0UL;
  const String lead = live_.onBreak
                          ? String("On a break.")
                          : String("Working on ") + htmlEscape(live_.activity) + ".";
  const String figure = live_.paused ? String("Paused &#183; ") + liveTimerText(live_)
                                     : liveTimerText(live_);
  // The ways out of a running timer, and out of a paused one, are the ones the
  // glass is offering at this moment - see renderTimer(). A paused timer over a
  // face the cube has been turned to offers Start and End timer rather than
  // Resume, so the offer is named here too: the panel is a second display, and
  // it may not describe a control the glass has stopped drawing.
  String hint = live_.paused
                    ? String("Tap Resume on the cube, or end the timer there.")
                    : String("Tap the cube to pause, or hold it for the menu.");
  if (live_.paused && live_.offer.length()) {
    hint = String("The cube is asking whether to start ") +
           htmlEscape(live_.offer) + ". Answer it there.";
  }

  // All three custom properties are declared on the panel, not on the face they
  // drive. They inherit, and the script updates them here - an inline style on
  // the face itself would outrank what it inherits and freeze the ring at the
  // angle the page was served with.
  String panel = "<section class='live-panel' id='live-panel' style='--live-accent:" +
                 colourHex(live_.colour) + ";--live-sweep:" + String(sweep) +
                 ";--live-spin:" + String(spin) +
                 "' aria-label='What the cube is doing now'>"
                 "<div class='live-say' id='live-say' role='status' aria-live='polite'>"
                 "<p class='eyebrow'>Live on the cube</p>"
                 "<p class='live-lead' id='live-lead'>" + lead + "</p>"
                 "<p class='live-figure' id='live-figure'>" + figure + "</p>"
                 "<p class='live-hint' id='live-hint'>" + hint + "</p>";
  // The glass's "Battery low" line beneath the timer, said here too, with the
  // figures the glass leaves to its menu. Always present, hidden while the
  // cell is fine, so the script can show it without a swap.
  {
    const BatteryReading& cell = hardware_->battery();
    const BatteryLevel level =
        cell.valid ? batteryLevelFor(cell.millivolts, cell.percent, cell.charging)
                   : BatteryLevel::Fine;
    char chip[BATTERY_WEB_TEXT_SIZE];
    batteryChipText(level, cell.percent, cell.minutesRemaining, chip, sizeof(chip));
    panel += "<p class='live-battery";
    if (level == BatteryLevel::Critical) panel += " critical";
    panel += "' id='live-battery'";
    if (level == BatteryLevel::Fine) panel += " hidden";
    panel += "><span class='battery-glyph' aria-hidden='true'><i style='width:";
    panel += static_cast<unsigned>(cell.percent > 100 ? 100 : cell.percent);
    panel += "%'></i></span><span id='live-battery-text'>";
    panel += htmlEscape(String(chip));
    panel += "</span></p>";
  }
  // D1: the cube's own verbs, outside the live region above so a reader is
  // not told about the buttons every time the figure changes. Posted as a
  // form, so they work with no script: the cube answers with a redirect
  // carrying its verdict. With script the answer lands in live-answer, and
  // paint() shows Pause or Resume as the timer moves.
  panel += "<form class='live-actions' id='live-actions' method='post' action='/live/control'>"
           "<button type='submit' name='action' value='pause'";
  if (live_.paused) panel += " hidden";
  panel += ">Pause</button><button type='submit' name='action' value='resume'";
  if (!live_.paused) panel += " hidden";
  panel += ">Resume</button>"
           "<button type='submit' name='action' value='end'>End session</button></form>"
           "<p class='live-answer' id='live-answer' role='status' aria-live='polite'></p>";
  panel += "</div>";
  // aria-hidden because every word on it is already in .live-say, and a face
  // that announced itself would read the activity name and the figure twice.
  panel += "<div class='live-face' id='live-face' aria-hidden='true'>"
           "<div class='live-face-stack'>"
           "<p class='live-name' id='live-name'>" + htmlEscape(live_.activity) + "</p>";
  const String digits = liveDigits(live_.seconds);
  panel += "<p class='live-clock" + String(digits.length() > 5 ? " long" : "") +
           "' id='live-clock'>" + digits + "</p>";
  panel += "<p class='live-kind" + String(live_.paused ? " paused" : "") +
           "' id='live-kind'>" + (live_.paused ? String("Paused") : liveKindLabel()) +
           "</p></div></div></section>";
  return panel;
}
