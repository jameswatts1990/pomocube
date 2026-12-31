// The page shell and everything every page shares: the navigation, the
// stylesheet, the head and foot, the icon and manifest, the marks sprite and
// the shelf it draws, a side's colour, and the escaping and field helpers.
//
// One of the files Connectivity is split across, one per page or route
// family; see Connectivity.h for the class and ConnectivityPages.h for the
// few file-local helpers more than one page uses.

#include "Connectivity.h"
#include "AppIcons.h"
#include "ConnectivityPages.h"
#include "FirmwareInfo.h"
#include "LifeArt.h"
#include "MarkSprite.h"
#include "Theme.h"

#include <string.h>
#include <time.h>


String Connectivity::navigation(const String& path) {
  struct Tab {
    const char* href;
    const char* icon;
    const char* label;
  };
  // The marks are drawn, one set, in ConnectivityPages.h (DESIGN.md 2e).
  static const Tab TABS[] = {{"/", NAV_TODAY, "Today"},
                             {"/history", NAV_CHART, "History"},
                             {"/sides", NAV_SIDES, "Sides"},
                             {"/status", NAV_DEVICE, "Device"},
                             {"/config", NAV_GEAR, "Settings"},
                             // Last, and a question mark rather than an object:
                             // the other five name a place in the app and this
                             // one names a question about the cube, so it reads
                             // as the odd tab out on purpose.
                             {"/help", NAV_HELP, "Help"}};
  String nav;
  // The six marks are most of the bar; reserved so the loop does not realloc.
  nav.reserve(2560);
  nav = "<header class='topbar'><a class='brand' href='/' aria-label='Pomocube home'>"
        "<span class='brand-mark' aria-hidden='true'></span><span>Pomocube</span></a>"
        "<nav aria-label='Primary'>";
  for (const Tab& tab : TABS) {
    // Exact match only. "/" is a prefix of every path, and /config carries a
    // ?cal= notice, so a startsWith test would light two tabs at once.
    const bool current = path == tab.href;
    nav += "<a href='";
    nav += tab.href;
    nav += "'";
    if (current) nav += " aria-current='page'";
    // The marks are ornament beside the word they sit next to. Left exposed,
    // the typed glyphs they replaced had a screen reader read the tab bar as
    // "white circle Today, north east arrow History, black circle Device".
    nav += "><span class='nav-icon' aria-hidden='true'>";
    nav += tab.icon;
    nav += "</span>";
    nav += tab.label;
    nav += "</a>";
  }
  // +=, not a returned operator+: a failed reallocation there empties the
  // whole bar rather than dropping its last fragment.
  nav += "</nav></header>";
  return nav;
}

// ---------------------------------------------------------------------------
// The stylesheet
// ---------------------------------------------------------------------------
// Served from /style.css rather than inlined in every page, and that is a
// memory decision before it is a bandwidth one.
//
// Inlined, a page was one String holding the whole ~29 KB sheet plus its own
// body, and assembling it needed a contiguous block of about 45 KB while the
// body, a full copy of the body, and the old buffer were all still live. This
// board reports no PSRAM (docs/DEVELOPMENT.md), so that block comes out of internal SRAM
// with 57,600 B already gone to the canvas. Settings and Help were the two
// bodies large enough to lose that bet.
//
// They lost it silently, which is the part worth remembering. Arduino's String
// operator+ invalidates the entire accumulated temporary when a reallocation
// fails, so `body + "<footer>..."` did not truncate - it became empty, taking
// the body and the first half of the footer with it, and the owner was served a
// page reading only "Read at 14:32". Nothing was logged. The shell below is
// assembled with += for that reason: a failure there drops one fragment rather
// than the document.
//
// Out of the page, the sheet is also cacheable, which is the speed half. It was
// re-sent in full on every request to a server that accepts one connection at a
// time.
static const char STYLESHEET[] =
         // --------------------------------------------------------------
         // The palette, declared once for both appearances
         // --------------------------------------------------------------
         // Light is the base and dark is a token override, so a colour added
         // here has to be given a value on both grounds or it is visibly
         // missing on one of them - which is the check the previous single
         // block could not perform.
         //
         // Three groups. The first four - paper, ink, surface, muted - SWAP:
         // --ink is "text on the current ground" and --paper is that ground,
         // so anything already written in terms of them inverts for free.
         // --ink-ground and --veil never move, because the hero card, the live
         // panel and the dimming veil are dark by structure rather than by
         // preference (DESIGN.md 2) and a light hero card is not this product.
         // --on-invert is the text on anything filled with --ink, which is the
         // one pairing that cannot be expressed by the swap alone.
         ":root{color-scheme:light;--paper:#f3f1eb;--surface:#fbfaf6;--ink:#141916;--muted:#525952;"
         "--line:#dedfd8;--lime:#dfff72;--lilac:#d8d0ff;--coral:#ff826d;--mint:#c9efe1;--apricot:#ffce94;"
         "--ink-ground:#141916;--veil:#141916;--on-invert:#fff;--brand-disc:#141916;"
         "--card-bg:rgba(251,250,246,.86);--card-line:rgba(20,25,22,.07);"
         "--card-lift:rgba(255,255,255,.7);--bloom-1:rgba(216,208,255,.5);"
         "--bloom-2:rgba(201,239,225,.65);--field-bg:#fff;--field-line:#d5d8d1;"
         "--hover-bg:#fff;--label:#4f5650;--inset:#f0efe9;--track:#e4e5df;"
         "--step-track:#dcddd7;--dash:#cdd0c8;--chip-bg:#e7e9e3;--chip-ink:#4e554f;"
         "--halo:rgba(20,25,22,.08);--navbar:rgba(20,25,22,.94);"
         "--shadow:0 18px 48px rgba(26,34,29,.08);--muted-ink:#aeb6af}"
         // One scale for space and type (DESIGN.md 1a). Space steps by 4 px
         // up to 16 and widens after it, so neighbouring steps stay far
         // enough apart to read as different on purpose. Type is in rem, so the
         // reader's browser text size still reaches it; 13 px is the floor,
         // because the tracked uppercase labels stopped being words below it.
         // --stack is the one spacing token that predates the scale and keeps
         // its name as an alias, so nothing that uses it moves.
         ":root{--space-1:4px;--space-2:8px;--space-3:12px;--space-4:16px;"
         "--space-5:24px;--space-6:32px;--space-7:48px;--stack:var(--space-4);"
         "--text-xs:.8125rem;--text-sm:.875rem;--text-base:.9375rem;"
         "--text-lg:1.0625rem;--text-xl:1.25rem;--text-2xl:1.5rem;"
         "--text-3xl:2rem;--text-4xl:3rem;"
         "--radius-sm:8px;--radius-field:14px;--radius:24px;--radius-pill:999px;"
         // One inset for every boxed surface (DESIGN.md 1a): two cards side by
         // side start their text on the same line, whichever kind they are.
         "--card-pad:var(--space-5)}"
         "@media(max-width:719px){:root{--card-pad:20px}}"
         // The dark ground is T_INK - the same value the cube's timer has
         // always used - so the two surfaces agree on what "dark" is, and the
         // blooms and card lifts come right down: at their paper strengths a
         // pale disc on near-black reads as a light leak rather than as depth.
         "html[data-theme=dark]{color-scheme:dark;--paper:#141916;--surface:#212821;"
         "--ink:#f3f1eb;--muted:#aeb6af;--line:#2b322d;--on-invert:#141916;"
         "--brand-disc:#2b322d;--card-bg:rgba(33,40,33,.66);"
         "--card-line:rgba(255,255,255,.07);--card-lift:rgba(255,255,255,.03);"
         "--bloom-1:rgba(216,208,255,.13);--bloom-2:rgba(201,239,225,.11);"
         "--field-bg:#212821;--field-line:#39413a;--hover-bg:#212821;--label:#aeb6af;"
         "--inset:#1b211d;--track:#2b322d;--step-track:#2b322d;--dash:#39413a;"
         "--chip-bg:#262d27;--chip-ink:#aeb6af;"
         "--halo:rgba(243,241,235,.12);--navbar:rgba(33,40,33,.95);"
         "--shadow:0 18px 48px rgba(0,0,0,.5)}"
         "*{box-sizing:border-box}html{background:var(--paper);scroll-behavior:smooth}"
         // With the page drawn to the edges (viewport-fit=cover), a phone on its
         // side would put the first letters of every line under the notch. The
         // insets are zero everywhere else.
         "body{padding:0 env(safe-area-inset-right) 0 env(safe-area-inset-left);margin:0;background:var(--paper);color:var(--ink);font:var(--text-base)/1.5 ui-rounded,'SF Pro Rounded','Avenir Next',Avenir,system-ui,sans-serif;-webkit-font-smoothing:antialiased}"
         "body:before{content:'';position:fixed;z-index:-1;inset:-20vh -20vw auto;height:55vh;background:radial-gradient(circle at 80% 20%,var(--bloom-1),transparent 45%),radial-gradient(circle at 15% 10%,var(--bloom-2),transparent 40%)}"
         "h1,h2,h3,p{margin-top:0}h1{font-size:clamp(2rem,9vw,4rem);line-height:.98;letter-spacing:-.055em;margin-bottom:var(--space-4)}"
         "h2{font-size:var(--text-xl);letter-spacing:-.03em;margin:var(--space-6) 0 var(--space-4)}h3{font-size:var(--text-lg);margin:var(--space-5) 0 var(--space-3)}"
         "a{color:inherit;text-underline-offset:3px}.lede{font-size:var(--text-lg);color:var(--muted);max-width:35rem}"
         // Code samples are single unbroken tokens - a JSON body, an address -
         // and a browser will not break one, so on a phone they ran off the
         // card. Allowed to break anywhere, as the prompt block already is.
         "code{overflow-wrap:anywhere}"
         // The diagnostic report, shown when it is copied (Device page). Fixed
         // width and unwrapped so its columns stay columns.
         ".diag-text{display:block;width:100%;min-height:240px;margin-top:var(--space-3);"
         "padding:var(--space-3);border:1px solid var(--field-line);border-radius:14px;"
         "background:var(--field-bg);color:var(--ink);font-family:ui-monospace,Menlo,Consolas,monospace;"
         "font-size:var(--text-xs);line-height:1.4;white-space:pre;overflow:auto;resize:vertical}"
         // The small tracked labels - eyebrows, table heads, pills, the split
         // labels and the tab names - sit on the type scale's floor rather
         // than at 10-11 px, where uppercase loses the word shapes it is read
         // by. Tracking comes down from .14em to .08em as they grow, so the
         // line is no wider than it was and the letters read as a word.
         ".eyebrow{margin-bottom:var(--space-3);color:var(--muted);font-size:var(--text-xs);font-weight:800;letter-spacing:.08em;text-transform:uppercase}"
         ".topbar{height:76px;display:flex;align-items:center;justify-content:space-between;gap:var(--space-4);max-width:1320px;margin:auto;padding:var(--space-3) var(--space-5)}"
         ".brand{display:flex;align-items:center;gap:var(--space-3);font-size:var(--text-lg);font-weight:800;text-decoration:none;letter-spacing:-.03em}"
         ".brand-mark{display:grid;place-items:center;width:26px;height:26px;border-radius:50%;background:var(--brand-disc);box-shadow:0 0 0 3px rgba(223,255,114,.5)}"
         ".brand-mark:after{content:\"\";width:10px;height:10px;border:3px solid var(--lime);border-radius:50%;border-top-color:transparent}"
         // One bar on every width: the phone's floating tab bar, carried up to
         // the desktop topbar rather than a row of loose pills beside it. The
         // bar is always ink, in both themes, so its colours are fixed values
         // rather than theme variables - a themed current tab drew dark ink on
         // the dark bar in the light theme and vanished.
         //
         // Concentric corners: a tab's radius is the bar's less its padding
         // and border (20 - 4 - 1), so the selected tab is a rounded
         // rectangle nested in the bar rather than a circle that meets its edge.
         //
         // Every rule names .topbar nav, never a bare nav. Help's jump list is
         // a <nav> too (D4), and the bare rules dressed it as a second ink
         // bar: the search field and the links forced side by side on it, and
         // in the light theme the links' ink on the bar's ink.
         ".topbar nav{display:flex;gap:var(--space-1);padding:var(--space-1);border:1px solid rgba(255,255,255,.1);border-radius:20px;background:var(--navbar);box-shadow:0 10px 30px rgba(20,25,22,.14)}"
         ".topbar nav a{display:flex;align-items:center;gap:var(--space-2);padding:var(--space-2) var(--space-3);border-radius:15px;color:#aeb5af;font-size:var(--text-xs);font-weight:700;text-decoration:none}.topbar nav a:hover{background:#29302b;color:#fff}"
         // The marks (ConnectivityPages.h) are drawn a quarter larger than the
         // label's em, which puts a 2.25-unit stroke at about the weight of
         // the bold label beside it: 1.5 px on a desktop, 2 px on a phone.
         ".nav-icon{display:inline-grid;place-items:center;flex:none;width:1.25em;height:1.25em}.nav-icon svg{width:100%;height:100%}"
         // The pen every mark shares, here once rather than on each <svg> of
         // every page. A part that keeps its own fill or weight says so in its
         // own attributes, which win over what it inherits from here.
         ".glyph{fill:none;stroke:currentColor;stroke-width:2.25;stroke-linecap:round;stroke-linejoin:round}"
         // The tab you are on, marked by fill rather than by colour alone so it
         // survives a greyscale render and a colour-blind reader.
         ".topbar nav a[aria-current=page]{background:#f3f1eb;color:#141916}"
         // 1320 rather than the 1040 it was: at 1040 a desktop browser showed the
         // app as a column down the middle half of the window. Width goes to
         // the grids, which reflow to more columns. Prose standing on the page
         // keeps its own measure, so a wide window never means a long line;
         // prose inside a card fills the card. Held to 75ch there, a note under
         // a full-width field stopped halfway across and left the right half of
         // every wide card empty.
         "main{width:min(100%,1320px);margin:auto;padding:var(--space-6) var(--space-4) var(--space-6)}main>p:not(.actions):not(.chart-empty),.page-intro p{max-width:75ch}main.setup{width:min(100%,860px)}.page-intro{margin-bottom:var(--space-5)}.page-intro h1{margin-bottom:var(--space-3)}"
         // When the live panel leads the dashboard it is the page's subject, so
         // it sits up under the nav rather than below the 62 px every other
         // page opens with, and the title keeps --space-6 from it. The largest
         // gap on the page had been above the panel and the smallest between
         // it and the title, which said the title belonged to the panel. The
         // rule: the space above a heading is at least twice the space below.
         ".live-focus main{padding-top:var(--space-4)}"
         ".grid{display:grid;grid-template-columns:repeat(2,minmax(0,1fr));gap:var(--space-3)}"
         "article,section,form{border:1px solid var(--card-line);border-radius:var(--radius);background:var(--card-bg);box-shadow:0 1px 0 var(--card-lift);padding:var(--card-pad);margin:var(--space-3) 0}"
         ".grid article{margin:0;min-width:0}.grid article>b,article>b{display:block;color:var(--muted);font-size:var(--text-xs);letter-spacing:.08em;text-transform:uppercase}"
         "strong{display:block;margin-top:var(--space-2);font-size:var(--text-2xl);line-height:1.1;letter-spacing:-.04em;font-variant-numeric:tabular-nums;overflow-wrap:anywhere}"
         // ------------------------------------------------------------------
         // The bottom of a card is the card's own padding
         // ------------------------------------------------------------------
         // Nothing inside a card adds to it. Between siblings a bottom margin
         // is doing work and collapses to the larger of the pair, so removing
         // it at the TAIL costs nothing: there is no sibling below to be
         // separated from, only the padding, which the margin then pushes the
         // card open past.
         //
         // Left alone it is whatever the last element happened to carry, and
         // that is a different number in every card: the browser's own 1em
         // under a <p>, `label`'s 7 px, the 12 px on a nested form, 14 px on
         // .side-grid, 18 px on .cal-step, 6 px on .cal-restart. The cards
         // that ended that way showed bottoms of 26, 27, 32, 34, 35 and 38 px
         // against a top of 20 - the side cards' target note and their break
         // presets, the setup side cards' Pomodoro tick, the life-support
         // panel and each reminder's interval note, the focus link, the time
         // zone, the Security section's regenerate form and the sign-out one,
         // and the calibration panel, which moved between three of those
         // values as the capture progressed. Measured in a browser, because
         // which margin survives to the tail is not readable from the sheet.
         //
         // Stated once here rather than fixed per card, so a card that ends in
         // a paragraph tomorrow cannot reintroduce it.
         "article>:last-child,section>:last-child,form>:last-child,"
         // A page's own <script> is display:none and still the last child, so
         // the element the owner sees at the bottom of the card is the one
         // before it. Two cards end that way - the focus link and the time
         // zone - and both kept their paragraph margin under :last-child
         // alone. A browser without :has() gets the old, slightly deeper
         // bottom on those two rather than a broken rule.
         "article>:has(+script:last-child),section>:has(+script:last-child),"
         "form>:has(+script:last-child){margin-bottom:0}"
         // And the top, for the same reason. A section opening on its <h2> kept
         // the heading's 32 px margin above it inside the padding, so every
         // Settings card started with a band of nothing taller than a field.
         "article>:first-child,section>:first-child,form>:first-child{margin-top:0}"
         // Not a tail that collapses: on a wide screen .preset-row is a
         // four-column grid, so each label's bottom margin sits inside its own
         // cell and the row is as tall as all four of them. Zeroing the last
         // child alone would leave the other three holding the card open.
         ".preset-row label{margin-bottom:0}"
         // The panels that are ink by structure rather than by appearance
         // restate the caption colour for their own ground. Without it a shared
         // class such as .metric-note brought light --muted (#525952) onto ink
         // at 2.5:1, which is how the line under "Focused today" went faint in
         // the light theme only. Dark already resolved to this value.
         ".hero-card,.live-panel,.chart-card,.gesture,.cube-card{--muted:var(--muted-ink)}"
         ".hero-card{position:relative;isolation:isolate;overflow:hidden;display:grid;grid-template-columns:1fr auto;align-items:center;gap:var(--space-4);margin:var(--space-2) 0 var(--space-4);padding:var(--card-pad);background:var(--ink-ground);color:#fff;border:0;box-shadow:var(--shadow)}"
         ".hero-card:after{content:'';position:absolute;width:180px;height:180px;border-radius:50%;right:-70px;top:-90px;background:var(--lilac);filter:blur(2px);opacity:.9}"
         ".hero-card .eyebrow{color:#aeb6af}.hero-value{position:relative;z-index:1;font-size:clamp(3.6rem,17vw,6.5rem);letter-spacing:-.08em;margin:var(--space-2) 0}.hero-value small{font-size:.17em;letter-spacing:0;color:#b6beb8;margin-left:var(--space-2)}"
         // The hero's ring is a rhythm dial on ink: the live face's track and
         // the card's own ground inside it, so it is the same mark as the four
         // below rather than a cut-out of the paper page.
         ".hero-card .rhythm-dial{margin:0;z-index:1}"
         ".hero-card .rhythm-dial:before{background:#2b322d;background:conic-gradient(var(--side-accent,var(--mint)) 0 calc(var(--fill,0) * 1deg),#2b322d 0)}"
         ".hero-card .rhythm-dial:after{background:var(--ink-ground)}"
         // ------------------------------------------------------------------
         // The live panel
         // ------------------------------------------------------------------
         // The site's ink hero card carrying the cube's own timer face, because
         // a running timer is the one thing on this page that is true only for
         // as long as you are looking at it. It takes the hero card's structure
         // - ink ground, words on the left, a circle on the right - at a size
         // that makes it the page rather than a line above it.
         //
         // --face is the diameter, and every measurement inside is a fraction
         // of it, so the face holds its proportions from 240 px down to a
         // phone. At 240 it IS the panel: the same circle, at the same size.
         // In rem rather than px, so the figures inside it follow a browser's
         // own text size as the rest of the page does (WCAG 1.4.4); at the
         // default 16 px, 15rem is the panel's 240.
         ".live-panel{--face:clamp(9.375rem,42vw,15rem);position:relative;z-index:31;overflow:hidden;display:grid;grid-template-columns:1fr auto;align-items:center;gap:var(--space-5);margin:0 0 var(--space-6);padding:var(--card-pad);border:0;border-radius:var(--radius);background:var(--ink-ground);color:#fff;box-shadow:0 0 0 1px rgba(255,255,255,.05),0 0 110px -34px var(--live-accent,var(--lilac)),0 34px 84px rgba(20,25,22,.5)}"
         // The hero card's lilac bloom, taken in the running side's colour -
         // one colour per side, everywhere. Blurred far harder than the hero
         // card blurs its own: at 2 px this disc is two and a half times the
         // size and reads as a circle clipped by the corner rather than as
         // light coming off the side that is running.
         ".live-panel:after{content:'';position:absolute;width:230px;height:230px;border-radius:50%;right:-84px;top:-108px;background:var(--live-accent,var(--lilac));filter:blur(34px);opacity:.55}"
         ".live-panel .eyebrow{color:#aeb6af}.live-say{position:relative;z-index:1;min-width:0}"
         ".live-lead{margin:0;font-size:clamp(1.7rem,6vw,2.85rem);line-height:1.03;letter-spacing:-.05em;font-weight:800;overflow-wrap:anywhere}"
         ".live-figure{margin:var(--space-4) 0 0;color:var(--live-accent,var(--mint));font-size:clamp(1.02rem,3.2vw,1.3rem);font-weight:800;letter-spacing:-.02em;font-variant-numeric:tabular-nums}"
         ".live-hint{margin:var(--space-4) 0 0;color:#aeb6af;font-size:var(--text-xs);font-weight:700}"
         // Two stacked discs rather than one masked ring: a browser without
         // mask-image would otherwise paint a filled circle over the digits.
         // The outer disc is inset to T_RING_OUTER of the radius and the inner
         // one to T_RING_INNER, which leaves the ring exactly the 10 px the
         // panel draws. The solid track is declared before the conic gradient,
         // so a browser without conic-gradient gets the track and no arc rather
         // than no ring at all.
         ".live-face{position:relative;z-index:1;flex:none;width:var(--face);height:var(--face);border-radius:50%;background:var(--ink-ground);display:grid;place-items:center;box-shadow:0 0 0 1px rgba(255,255,255,.05),0 20px 44px rgba(0,0,0,.34)}"
         ".live-face:before,.live-face:after{content:'';position:absolute;border-radius:50%}"
         ".live-face:before{inset:1.667%;background:#2b322d;background:conic-gradient(var(--live-accent,var(--mint)) 0 calc(var(--live-sweep,0) * 1deg),#2b322d 0);transform:rotate(calc(var(--live-spin,0) * 1deg))}"
         ".live-face:after{inset:5.833%;background:var(--ink-ground)}"
         ".live-face-stack{position:relative;z-index:1;display:grid;justify-items:center;gap:calc(var(--face) * .022);width:76%;text-align:center}"
         // The face's own eyebrow tracking is the glass's: .13em, close to the
         // .14em T_EYEBROW_TRACKING gives a 9 pt label per character. The
         // site's labels came down to .08em when they grew to 13 px; the face
         // quotes the cube, whose label did not grow.
         ".live-name{margin:0;max-width:100%;overflow:hidden;text-overflow:ellipsis;white-space:nowrap;color:var(--live-accent,var(--mint));font-size:calc(var(--face) * .062);font-weight:800;letter-spacing:.13em;text-transform:uppercase}"
         // MM:SS on the glass is 4 digits at 28 px and a colon at 12 px on a
         // 240 px face - 52% of the diameter. This ratio puts the browser's
         // rounded numerals at about the same width. Past an hour the string
         // gains a pair and steps down a face, as it does on the cube.
         ".live-clock{margin:0;font-size:calc(var(--face) * .21);line-height:1.04;letter-spacing:-.05em;font-weight:800;font-variant-numeric:tabular-nums}"
         ".live-clock.long{font-size:calc(var(--face) * .155)}"
         ".live-kind{margin:0;color:#aeb6af;font-size:calc(var(--face) * .054);font-weight:800;letter-spacing:.13em;text-transform:uppercase}"
         ".live-kind.paused{color:var(--coral)}"
         // Contact lost. The face is greyed rather than hidden, because the
         // last figure it held is still worth reading - it just is not now.
         // The opacity eases, so losing the cube reads as a connection going
         // away rather than a repaint gone wrong; the desaturation stays a
         // step, because animating a filter is what stalls a phone. A literal
         // opacity, not one fed through var(), so the transition actually runs
         // (see the veil above for the case where it does not).
         ".live-face{transition:opacity .6s ease}"
         ".live-panel.stale .live-face{opacity:.42;filter:saturate(.35)}"
         // A poll that finds the cube on another side swaps the panel whole;
         // it arrives over 200 ms instead of appearing. The panel alone, never
         // #dash-top: that also holds the veil, and fading an ancestor of a
         // backdrop filter both breaks the blur and costs a full repaint.
         "@keyframes arrive{from{opacity:0}}.live-panel.arrive{animation:arrive .2s ease-out}"
         "@media(prefers-reduced-motion:reduce){.live-face{transition:none}.live-panel.arrive{animation:none}}"
         ".live-panel.stale .live-hint{color:var(--coral)}"
         // "The screen dims": while a timer is running, one veil is drawn across
         // the whole window and the panel is lifted through it, so the running
         // clock is the only thing at full strength and the day's history is
         // behind glass.
         //
         // A veil over the page, rather than opacity on the page. Fading a
         // section that holds an ink card on a paper ground drags the two
         // towards each other until the card is a flat grey slab and the page
         // looks broken; a veil darkens both and leaves the relation between
         // them intact. It is also much the kinder of the two to contrast -
         // opacity pulls text towards its own background, while a veil moves
         // text and ground the same way.
         //
         // The veil darkens AND blurs, because darkening alone still leaves the
         // history legible enough to read past. Behind glass, the figures are
         // plainly there and plainly not the subject, which is the whole point
         // of the state.
         //
         // The blur is what carries most of it, and that is deliberate: the
         // darkness has a ceiling this design cannot pass. The panel's ground
         // is T_INK, the darkest value in the palette, and it is a hero card
         // only because the page around it is paper (DESIGN.md 2). Take the
         // page far enough down and it arrives at the panel's own value - both
         // dark, nothing lifted. At .66 on its own the panel had already
         // stopped winning. Blur has no such ceiling, because the panel is not
         // blurred at all, so depth comes from there.
         //
         // .46 over 7 px still left the history close enough to read past -
         // owners asked for the page to go further down. It now sits at .6
         // over 12 px, and what keeps the panel winning so near the ceiling is
         // its edge rather than its ground: while the page is dimmed the panel
         // carries a brighter hairline and a wider glow in the running side's
         // colour (body.live-focus .live-panel below), so it reads as lit from
         // within rather than as one more dark shape on a dark page.
         //
         // Hover is deliberately not a way out. It was, and it was wrong: the
         // pointer sits somewhere on the page almost all of the time, so the
         // effect this state exists to produce was off almost all of the time,
         // and moving the mouse across the window flickered the entire page.
         // What replaces it is intent - scrolling, or tabbing in. Both say the
         // owner has turned to the history; neither fires by accident.
         //
         // So the ways out are: scroll (see the script, which ramps the veil
         // away as the panel leaves), keyboard focus, and a contrast or
         // reduced-transparency preference, which clears it before it is ever
         // drawn. Nothing is ever behind it unreachably - pointer-events keeps
         // it from swallowing a click on what it covers, so a link under the
         // veil is still a link.
         //
         // --dim-fade is the scroll ramp's one input, and both the darkness and
         // the blur are scaled by it so they leave together. The magnitudes
         // stay here rather than in the script: the script says how far the
         // page has been scrolled, this says what that looks like.
         //
         // The topbar is lifted with the panel, because you still have to
         // navigate, and on a phone the nav is a fixed bar that would otherwise
         // sit under the veil it is meant to float above.
         //
         // 30 and 31, rather than 1 and 2, and the gap is the point. The veil
         // has to out-rank every layer on the page it is covering, and several
         // of those layers are z-index:1 - .hero-value and the hero's day ring
         // lift over the hero card's own blurred disc, .rhythm-pct
         // lifts a percentage over its dial. At z-index:1 the veil merely tied
         // with them, and a tie is settled by document order: the veil is the
         // first child of main, so it lost to every one of them and the biggest
         // number on the page stayed lit while everything around it dimmed.
         //
         // Numbering the veil above the content rather than renumbering the
         // content is what stops that returning. Nothing on this page needs to
         // sit between the history and the veil, so anything a later card
         // introduces at z-index:1 is under it by construction. The panel and
         // the topbar are the two deliberate exceptions and say so.
         // No transition, and that is not an omission.
         //
         // Chrome will not update a transitioned property whose value is
         // computed through var() on an unregistered custom property: declare
         // `transition:opacity` here and the ramp below moves --dim-fade all
         // the way from 1 to 0 while the computed opacity stays at .46 for the
         // whole scroll. Measured, not assumed - and it took the veil with it
         // in both directions, since adding backdrop-filter to the same
         // transition froze the blur too. Registering --dim-fade with @property
         // did not help either.
         //
         // Nothing is lost. The ramp is driven by scroll position, which is
         // direct manipulation: it wants to track the finger, not ease behind
         // it. The eighths below are what keep it from reading as a switch.
         ".screen-dim{position:fixed;z-index:30;inset:0;background:var(--veil);opacity:calc(.6 * var(--dim-fade,1));-webkit-backdrop-filter:blur(calc(12px * var(--dim-fade,1))) saturate(.25);backdrop-filter:blur(calc(12px * var(--dim-fade,1))) saturate(.25);pointer-events:none}"
         "main:focus-within .screen-dim,.topbar:focus-within ~ main .screen-dim{opacity:0;-webkit-backdrop-filter:none;backdrop-filter:none}"
         "body.live-focus .topbar{position:relative;z-index:31}"
         "body.live-focus:before{opacity:.4}"
         "body.live-focus .live-panel{box-shadow:0 0 0 1px rgba(255,255,255,.14),0 0 150px -28px var(--live-accent,var(--lilac)),0 34px 84px rgba(0,0,0,.55)}"
         // No reduced-motion rule for the veil: there is nothing to suppress.
         // It has no transition and no animation - it tracks scroll position,
         // which the owner is moving themselves.
         "@media(prefers-contrast:more){.screen-dim{display:none}}"
         "@media(prefers-reduced-transparency:reduce){.screen-dim{display:none}}"
         ".metrics{display:grid;grid-template-columns:repeat(2,minmax(0,1fr));gap:var(--space-3)}.metric-card{min-height:126px}.metric-card:nth-child(2){background:var(--lilac)}.metric-card:nth-child(3){background:var(--mint)}.metric-card:nth-child(4){background:#ffe0d9}"
         // An accent fill is a light value on either ground (DESIGN.md 3),
         // so these three cards do not follow the appearance - and cannot
         // inherit text from a page that does. Both values are the paper
         // palette's, restated: identical in light, and the reason lilac
         // and mint do not end up carrying near-white captions in dark.
         ".metric-card:nth-child(2),.metric-card:nth-child(3),.metric-card:nth-child(4){color:#141916;--muted:#525952}"
         ".metric-card .metric-value{font-size:var(--text-2xl)}.metric-note{display:block;margin-top:var(--space-2);color:var(--muted);font-size:var(--text-xs)}"
         ".target-card{padding:var(--card-pad)}.side-dot{display:inline-block;width:10px;height:10px;margin-right:var(--space-2);border-radius:50%;background:var(--side-accent,var(--mint));vertical-align:baseline}.target-row{display:flex;align-items:flex-end;justify-content:space-between;gap:var(--space-3)}.target-row strong{font-size:var(--text-lg);text-align:right}.target-card progress{width:100%;height:9px;margin-top:var(--space-4);border:0;border-radius:99px;overflow:hidden;background:var(--track)}.target-card progress::-webkit-progress-bar{background:var(--track)}.target-card progress::-webkit-progress-value{background:var(--ink);border-radius:99px}.target-card progress::-moz-progress-bar{background:var(--ink);border-radius:99px}"
         "label{display:block;margin:var(--space-4) 0 var(--space-2);color:var(--label);font-size:var(--text-xs);font-weight:750;letter-spacing:.02em}"
         "input,select{appearance:none;width:100%;min-height:50px;margin-top:var(--space-2);padding:var(--space-3) var(--space-4);border:1px solid var(--field-line);border-radius:14px;outline:0;background:var(--field-bg);color:var(--ink);font-family:inherit;font-size:var(--text-lg);font-weight:600;line-height:1.2;transition:border-color .18s,box-shadow .18s}"
         "input:focus,select:focus{border-color:#7769ef;box-shadow:0 0 0 4px rgba(119,105,239,.12)}input[type=color]{width:100%;height:50px;padding:var(--space-1);cursor:pointer}input[type=checkbox]{appearance:auto;width:20px;min-height:20px;margin:0 var(--space-2) 0 0;vertical-align:middle;accent-color:var(--ink)}"
         "input[type=radio]{appearance:auto;width:20px;min-height:20px;margin:0;vertical-align:middle;accent-color:var(--ink)}"
         ".choice{margin:var(--space-4) 0 0;padding:0;border:0}"
         ".choice legend{padding:0;color:var(--label);font-size:var(--text-xs);font-weight:750;letter-spacing:.02em}"
         ".choice label{display:grid;grid-template-columns:auto minmax(0,1fr);gap:var(--space-1) var(--space-3);margin:var(--space-2) 0 0;padding:var(--space-3) var(--space-4);border:1px solid var(--field-line);border-radius:14px;background:var(--field-bg);color:var(--ink);font-size:var(--text-base);font-weight:700;letter-spacing:0;cursor:pointer}"
         ".choice label input{grid-area:1/1;align-self:center;margin:0}"
         ".choice label b{grid-area:1/2;font-weight:800}"
         ".choice label span{grid-area:2/2;color:var(--muted);font-size:var(--text-xs);font-weight:600}"
         ".choice label:has(:checked){border-color:var(--ink);background:var(--inset)}"
         // A folded card: History's export, import and delete. The summary is
         // the card's heading, so a closed fold is one row with a chevron and
         // an open one is the card it always was. A form inside it drops its
         // own frame - a card inside a card reads as a mistake.
         "details.fold{margin:0 0 var(--space-3);border:1px solid var(--card-line);border-radius:var(--radius);background:var(--card-bg);box-shadow:0 1px 0 var(--card-lift)}"
         "details.fold>summary{display:flex;align-items:center;justify-content:space-between;gap:var(--space-4);padding:var(--card-pad);font-size:var(--text-lg);font-weight:800;cursor:pointer;list-style:none}"
         "details.fold>summary::-webkit-details-marker{display:none}"
         "details.fold>summary:after{content:'';flex:none;width:8px;height:8px;border-right:2px solid var(--muted);border-bottom:2px solid var(--muted);transform:translateY(-2px) rotate(45deg)}"
         "details.fold[open]>summary:after{transform:translateY(2px) rotate(-135deg)}"
         // Under the title, what the group is set to now (foldStart()). A line
         // of its own rather than beside the title, so a long readout wraps
         // under it at 320 px instead of pushing the chevron off the card.
         "details.fold>summary>span{min-width:0}"
         ".fold-state{display:block;margin-top:var(--space-1);color:var(--muted);font-size:var(--text-sm);font-weight:700}"
         // Settings' reminders, inside their fold: rows ruled apart rather than
         // four cards with an accent bar, which inside a fold would be a card
         // inside a card. The dot carries the colour the glass pulses in.
         ".reminders{display:grid;gap:0 var(--space-6);margin-top:var(--space-4)}"
         ".reminder{min-width:0;padding:var(--space-4) 0;border-top:1px solid var(--line)}"
         ".reminder h3{display:flex;align-items:center;gap:var(--space-2);margin:0 0 var(--space-1)}.reminder h3 .side-dot{margin:0}.reminder h3 .rem-mini{flex:none;width:28px;height:auto}"
         ".fold-body{padding:0 var(--card-pad) var(--card-pad)}.fold-body h3{margin:var(--space-4) 0 var(--space-2)}"
         ".fold-body form{margin:0;padding:0;border:0;background:none;box-shadow:none}"
         "details.advanced{margin:var(--space-4) 0 0}"
         "details.advanced>summary{display:flex;align-items:center;gap:var(--space-2);padding:var(--space-2) 0;color:var(--muted);font-size:var(--text-xs);font-weight:800;letter-spacing:.08em;text-transform:uppercase;cursor:pointer;list-style:none}"
         "details.advanced>summary::-webkit-details-marker{display:none}"
         "details.advanced>summary:hover{color:var(--ink)}"
         "details.advanced>summary:after{content:'';width:7px;height:7px;border-right:2px solid currentColor;border-bottom:2px solid currentColor;transform:translateY(-2px) rotate(45deg)}"
         "details.advanced[open]>summary:after{transform:translateY(1px) rotate(-135deg)}"
         // ------------------------------------------------------------------
         // The switch, as setup's Pomodoro switch and the reminders' wear it
         // ------------------------------------------------------------------
         // A real checkbox restyled, rather than a div wearing a role. It keeps
         // the native semantics a screen reader and a keyboard already
         // understand, the form posts an ordinary checkbox field,
         // and it needs no script - which matters on a page the cube serves
         // itself with nothing to fall back on.
         //
         // The row overrides the shared `label` rule deliberately: this is a
         // control with a name beside it rather than a caption above a field,
         // so it takes the body ink at reading size instead of the small
         // uppercase-ish label grey.
         ".ap-row{display:flex;align-items:center;gap:var(--space-3);margin:var(--space-4) 0 var(--space-2);color:var(--ink);font-size:var(--text-base);font-weight:750;letter-spacing:0;cursor:pointer}"
         // Kept in the layout at 1 px rather than display:none, which would
         // take the input out of the tab order and leave the switch reachable
         // only by pointer.
         ".ap-row input[type=checkbox]{position:absolute;width:1px;height:1px;min-height:0;margin:0;padding:0;border:0;opacity:0}"
         ".ap-row input[type=checkbox]:focus-visible{outline:0}"
         ".ap-track{position:relative;flex:none;width:58px;height:32px;border:1px solid var(--field-line);border-radius:999px;background:var(--track)}"
         // The ring the input can no longer show for itself, moved to the part
         // that is actually visible.
         ".ap-row input[type=checkbox]:focus-visible+.ap-track{outline:3px solid #7769ef;outline-offset:2px}"
         ".ap-knob{position:absolute;top:2px;left:2px;display:grid;place-items:center;width:26px;height:26px;border-radius:50%;background:var(--ink);color:var(--on-invert)}"
         // The track keeps one value in both states. The site marks a chosen
         // thing by FILL - the current tab, a finished setup step - and the
         // knob already is that fill, so tinting the groove as well would be
         // the same statement made twice in a second colour.
         ".ap-row input[type=checkbox]:checked+.ap-track .ap-knob{transform:translateX(26px)}"
         // The exception: the Pomodoro switch on setup's side cards. There the
         // choice is the brand's own idea - a side that is a Pomodoro - so on
         // it takes the lime fill. Lime as a FILL with ink on it, never as
         // text on paper (DESIGN.md 3), so it holds in both themes.
         ".setup-sides .side-switch input:checked+.ap-track{border-color:var(--lime);background:var(--lime)}"
         ".setup-sides .side-switch input:checked+.ap-track .ap-knob{background:#141916}"
         ".ap-knob{transition:transform .2s ease}"
         "@media(prefers-reduced-motion:reduce){.ap-knob{transition:none}}"
         "button,.button{display:inline-flex;align-items:center;justify-content:center;gap:var(--space-2);min-height:50px;border:0;border-radius:999px;padding:var(--space-3) var(--space-5);background:var(--ink);color:var(--on-invert);font-family:inherit;font-size:var(--text-base);font-weight:800;line-height:1;text-decoration:none;cursor:pointer;box-shadow:0 8px 20px rgba(20,25,22,.14)}button:hover,.button:hover{transform:translateY(-1px)}"
         // The lift eases rather than snapping, and a press sinks a pixel, so
         // the page answers the finger before the cube's reply arrives - the
         // pressed pill on the glass in the browser's own terms. Transform and
         // shadow only, which the compositor handles without a repaint.
         "button,.button{transition:transform .12s ease,box-shadow .12s ease}button:active,.button:active{transform:translateY(1px)}"
         "@media(prefers-reduced-motion:reduce){button,.button{transition:none}button:hover,.button:hover,button:active,.button:active{transform:none}}"
         // The lift is for a button standing on its own. In a row of actions,
         // a table or a fold, a button that rises nudges against its
         // neighbours and the row looks loose under the pointer.
         ".actions :is(button,.button):hover,table :is(button,.button):hover,details.fold :is(button,.button):hover{transform:none}"
         // input:focus above sets outline:0 and replaces the ring with a
         // box-shadow, which is invisible in forced-colours mode and was never
         // extended to buttons, links or the twelve checkboxes - so tabbing
         // through the configuration form showed nothing at all. One real
         // outline, on everything focusable, keyboard focus only.
         "a:focus-visible,button:focus-visible,.button:focus-visible,input:focus-visible,select:focus-visible,summary:focus-visible{outline:3px solid #7769ef;outline-offset:2px}"
         "form>button,form>.button{margin-top:var(--space-2)}.danger{background:#ffe3df;color:#8d281e;box-shadow:none}.muted{color:var(--muted)}.error{padding:var(--space-3) var(--space-3);border-radius:12px;background:#ffe3df;color:#8d281e;font-weight:700}"
         // Setup's head, on the scale. The back link is a fixed 24 px row, and
         // step 1 - which has none - pads its title down by the row and its gap,
         // so all five steps start their title on the same line and the page does
         // not jump when Back appears. Padding rather than margin: a margin would
         // collapse into the bar's and leave step 1 short by that much.
         ".setup-progress{display:flex;align-items:center;gap:var(--space-2);margin:0 0 var(--space-4)}.setup-progress span{height:5px;flex:1;border-radius:var(--radius-pill);background:var(--step-track)}.setup-progress .done{background:var(--ink)}"
         ".back-link{display:block;width:fit-content;margin-bottom:var(--space-5);color:var(--muted);font-weight:700;line-height:var(--space-5);text-decoration:none}"
         ".setup-progress+.page-intro{padding-top:var(--space-7)}"
         ".activity-card{position:relative;padding-top:var(--space-6);overflow:hidden}.activity-card:before{content:'';position:absolute;left:0;right:0;top:0;height:7px;background:var(--side-accent,var(--apricot))}.activity-card.side-2:before{background:var(--side-accent,var(--lilac))}.activity-card.side-3:before{background:var(--side-accent,var(--coral))}.activity-card.side-4:before{background:var(--side-accent,var(--lime))}.side-chip{flex:none;display:grid;place-items:center;width:28px;height:28px;border-radius:50%;background:var(--ink);color:var(--on-invert);font-size:var(--text-xs);font-weight:850}"
         // The chip used to float in the top corner over 54 px of padding held
         // open for it, which left every side card starting with an empty band
         // the height of a heading. It now leads the card's header row, the
         // number, the name and where the face sits read as one line, and the
         // card starts with what it is about.
         // Every form in the calibration panel is a control inside a card, not a
         // card of its own. Only Recalibrate had been flattened, so on Sides the
         // Capture button and "Wrong side? Start again" each sat in a second
         // box inside the calibration card. In setup, .setup form flattens them
         // anyway, and the one gap that mattered was missing: Recalibrate is a
         // form with no margin, Continue a link with none, and the two pills
         // touched.
         ".cal-redo,.cal-skip,.cal-step form,.cal-restart{padding:0;border:0;border-radius:0;background:none;box-shadow:none}"
         ".cal-now{color:var(--muted);font-size:var(--text-xs)}"
         ".cal-redo,.cal-step form{margin:0}.cal-step form>button,.cal-redo>button{margin-top:0}.cal-redo+.button{margin-top:var(--space-3)}"
         ".cal-track{display:flex;gap:var(--space-2);margin:0 0 var(--space-4);padding:0;list-style:none}.cal-track li{display:grid;place-items:center;width:34px;height:34px;border-radius:50%;border:1px solid var(--line);background:var(--surface);color:var(--muted);font-size:var(--text-xs);font-weight:850}.cal-track .done{border-color:var(--ink);background:var(--ink);color:var(--on-invert)}.cal-track .now{border-color:var(--ink);color:var(--ink);box-shadow:0 0 0 4px var(--halo)}"
         ".cal-step{margin:0 0 var(--space-4)}.cal-step h3{margin:var(--space-2) 0 var(--space-3);font-size:var(--text-2xl);letter-spacing:-.03em}.cal-live{margin:0 0 var(--space-4);padding:var(--space-3) var(--space-3);border-radius:12px;background:var(--inset);font-weight:700}.cal-live.ready{background:#e2f0e4;color:#1f5130}.cal-live.muted{color:var(--muted)}"
         // Every action says what it did (DESIGN.md 16), and the sentence that
         // says so arrives rather than appears: a drop of a few pixels over
         // 180 ms draws the eye to it on a page that otherwise reloaded looking
         // the same. The history card it describes is already the redirect's
         // #session- fragment and already open; on a success it also carries
         // the sentence's own green for a moment, so the eye joins the two -
         // mixed into the card's surface, so it is a tint on paper and on ink.
         // :has() rather than a server flag - a browser without it simply
         // shows no tint, which is the page as it was.
         "@keyframes said{from{opacity:0;transform:translateY(-6px)}}.cal-live.ready[role=status]{animation:said .18s ease-out}"
         "@keyframes changed{0%,25%{background-color:color-mix(in srgb,#1f5130 18%,var(--surface))}}main:has(.cal-live.ready[role=status]) .session-card:target{animation:changed 1.6s ease-out}"
         "@media(prefers-reduced-motion:reduce){.cal-live.ready[role=status]{animation:none}main:has(.cal-live.ready[role=status]) .session-card:target{animation:none;outline:2px solid #1f5130;outline-offset:2px}}"
         // Setup step 1's time and date: a card whose closed face is the
         // summary - each setting named, with what it looks like - and whose
         // open face is the four fields.
         "details.setup-locale{margin:var(--space-4) 0;padding:var(--card-pad);border:1px solid var(--card-line);border-radius:var(--radius);background:var(--card-bg)}"
         "details.setup-locale>summary{display:grid;gap:var(--space-3);cursor:pointer;list-style:none}"
         "details.setup-locale>summary::-webkit-details-marker{display:none}"
         ".setup-locale-head{display:grid;gap:var(--space-1)}.setup-locale-head .muted{font-size:var(--text-sm)}"
         ".setup-locale-rows{display:grid;grid-template-columns:auto minmax(0,1fr);gap:var(--space-2) var(--space-4);font-size:var(--text-sm)}"
         ".setup-locale-key{color:var(--muted);font-weight:700}.setup-locale-rows [data-of]{font-weight:800}"
         ".setup-locale-change{color:var(--ink);font-size:var(--text-sm);font-weight:800;text-decoration:underline}"
         "details.setup-locale[open] .setup-locale-rows,details.setup-locale[open] .setup-locale-change{display:none}"
         ".cal-skip{margin:0 0 var(--space-5);color:var(--muted);font-size:var(--text-xs)}.cal-skip button{margin-top:0}.cal-mirror{margin:calc(var(--space-2) * -1) 0 var(--space-4);font-size:var(--text-xs)}.cal-restart{margin:0 0 var(--space-2);color:var(--muted);font-size:var(--text-xs);font-weight:700}.link-button{width:auto;min-height:0;margin:0;padding:0;background:none;color:var(--muted);font-size:var(--text-xs);font-weight:800;text-decoration:underline;box-shadow:none}.link-button:hover{color:var(--ink);transform:none}"
         ".login{max-width:440px;padding-top:9vh;text-align:center}.login h1{font-size:clamp(2.8rem,13vw,4.2rem)}.login .lede{margin:0 auto var(--space-5)}.login form{text-align:left;box-shadow:var(--shadow)}.login button{width:100%}.login-mark{display:grid;place-items:center;width:76px;height:76px;margin:0 auto var(--space-6);border-radius:50%;background:var(--brand-disc);box-shadow:0 0 0 10px rgba(223,255,114,.5)}.login-mark span{width:28px;height:28px;border:7px solid var(--lime);border-radius:50%;border-top-color:transparent}.privacy-note{margin-top:var(--space-4);color:var(--muted);font-size:var(--text-xs)}"
         ".table-wrap{width:100%;overflow-x:auto;border:1px solid var(--line);border-radius:20px;background:var(--surface)}table{width:100%;border-collapse:collapse;font-size:var(--text-sm)}th,td{text-align:left;padding:var(--space-3) var(--space-4);border-bottom:1px solid var(--line)}th{color:var(--muted);font-size:var(--text-xs);letter-spacing:.08em;text-transform:uppercase}tr:last-child td{border-bottom:0}"
         ".session-list{display:grid}.session-card{margin:0;overflow:hidden;border:0;border-top:1px solid var(--line);border-radius:0;background:none;box-shadow:none}.session-list>.session-card:first-child{border-top:0}.session-head{display:flex;align-items:flex-start;justify-content:space-between;gap:var(--space-4)}.session-head :is(h3,h4){margin:0;font-size:var(--text-lg);font-variant-numeric:tabular-nums}.session-sides{display:flex;flex-wrap:wrap;gap:var(--space-1) var(--space-3);margin:var(--space-1) 0 0;color:var(--muted);font-size:var(--text-sm)}.session-sides span{display:inline-flex;align-items:center}.session-lead{flex:none;margin:0;text-align:right}.session-lead strong{display:block;font-size:var(--text-2xl);line-height:1.1;font-variant-numeric:tabular-nums}.session-lead span{color:var(--muted);font-size:var(--text-xs)}.session-outcomes{margin:var(--space-3) 0 0;color:var(--muted);font-size:var(--text-xs)}.session-outcomes b{color:var(--ink)}"
         ".empty{padding:var(--space-6);text-align:center;color:var(--muted);border:1px dashed var(--dash);border-radius:20px}.actions{display:flex;flex-wrap:wrap;gap:var(--space-2)}.actions .button{box-shadow:none;background:var(--field-bg);color:var(--ink);border:1px solid var(--line)}"
         // The footer alone clears the phone's fixed nav. Main used to as well, so
         // a phone page ended in two nav-heights of nothing. The clearance is
         // the bar (68 px with its 13 px labels) and its 10 px offset, then
         // --space-4 of air, plus the home indicator's inset - the bar sits
         // above that inset too, so without it the last line of the page was
         // under the bar on exactly the phones that have one.
         "footer{max-width:1320px;margin:auto;padding:0 var(--space-4) calc(var(--space-7) + var(--space-6) + var(--space-4) + env(safe-area-inset-bottom));color:var(--muted);font-size:var(--text-xs)}"
         // ------------------------------------------------------------------
         // One gap below every box
         // ------------------------------------------------------------------
         // Cards carry their own margin; the boxes that are not cards - an
         // empty state, a table, a list of sessions, a grid of tiles - carried
         // none, so whatever came next sat flush against them. "View all
         // history" touched the empty Today box above it. Rather than a margin
         // on each button that happened to follow one, every such box keeps
         // the same --stack under it, and an action row keeps it above, so a
         // button is spaced from anything it follows.
         // The card eyebrow is the article's own first <b> - a child, never any
         // bold inside it. As a descendant rule it caught every <b> in a card's
         // prose too, and Help printed BALANCED and BATTERY LOW on lines of
         // their own in the middle of a sentence.
         // Help's questions: grouped cards of rows, each a native disclosure. Two
         // columns once there is room, aligned to the top so a group that is
         // opened does not stretch its neighbour.
         ".faq-groups{display:grid;gap:var(--space-3);margin-bottom:var(--stack)}"
         // The group's top is the card inset like any card's; its bottom is
         // shorter by the last row's own padding, which already stands there.
         ".faq-group{margin:0;padding:var(--card-pad) var(--card-pad) var(--space-3)}.faq-group>h3:first-child{margin-top:0}"
         // Two columns that pack rather than a grid of rows. The groups run from
         // three questions to nine, and in a grid each short group sat beside a
         // long one with a gap the height of the difference under it.
         // break-inside keeps a group whole; the margin stands in for the gap
         // a column layout does not have between items.
         ".faq-group h3{margin:var(--space-4) 0 var(--space-1);color:var(--muted);font-size:var(--text-xs);font-weight:800;letter-spacing:.08em;text-transform:uppercase}"
         ".faq{border-top:1px solid var(--line)}.faq-group h3+.faq{border-top:0}"
         ".faq>summary{display:flex;align-items:center;justify-content:space-between;gap:var(--space-4);padding:var(--space-3) 0;font-weight:750;cursor:pointer;list-style:none}.faq>summary::-webkit-details-marker{display:none}"
         ".faq>summary:after{content:'+';flex:none;display:grid;place-items:center;width:24px;height:24px;border-radius:50%;background:var(--inset);color:var(--muted);font-weight:800;line-height:1}.faq[open]>summary:after{content:'\\2212'}"
         ".faq>p{margin:0 0 var(--space-4);color:var(--muted);font-size:var(--text-sm);line-height:1.55}"
         "@media(min-width:960px){.faq-groups{display:block;columns:2;column-gap:var(--space-3)}.faq-groups>.faq-group{break-inside:avoid;margin:0 0 var(--space-3)}}"
         // The tab bar's marks at the tab bar's desktop size: 1.15 of the
         // legend's 14 px is the 16 px the bar draws them at.
         ".help-tabs i svg{width:1.15em;height:1.15em}"
         ".tip-card{display:flex;flex-wrap:wrap;align-items:center;justify-content:space-between;gap:var(--space-4) var(--space-5);border-left:6px solid var(--lime)}.tip-card h2{margin:0 0 var(--space-1);font-size:var(--text-lg)}.tip-card p{margin:0}.tip-card>div{flex:1 1 12rem}"
         // The focus lock's mark (LockMark.h), wherever the app talks about the
         // lock. Its disc and shackle take --brand-disc, as .brand-mark's disc
         // does, so the padlock lifts off the dark ground instead of sinking.
         ".lock-mark{display:block;flex:none;width:48px;height:48px}.lock-mark .lock-body{fill:var(--brand-disc);stroke:var(--brand-disc)}.lock-mark .lock-body[fill=none]{fill:none}.page-intro>.lock-mark{width:64px;height:64px;margin-bottom:var(--space-4)}h2>.lock-mark{display:inline-block;width:1.3em;height:1.3em;margin-right:var(--space-2);vertical-align:-.3em}"
         // The battery, low (DESIGN.md 13a): the tip card in coral rather than
         // lime, a chip under the live timer, and the Device card's ring. The
         // danger register stays with critical and closed, which use .error.
         ".battery-tip{border-left-color:var(--coral)}"
         ".battery-row{display:flex;align-items:center;gap:var(--space-4);margin-top:var(--space-2)}"
         ".battery-row strong{display:block}"
         // The card carries a sentence, not a figure, so on a phone's two-up
         // grid it takes the whole row rather than wrapping a word a line, and
         // on a wider screen two columns: in one, its ring and three notes
         // stood a word a line and stretched the whole row of cards with them.
         "@media(max-width:719px){.grid .battery-card{grid-column:1/-1}}"
         "@media(min-width:720px){.grid .battery-card{grid-column:span 2}}"
         ".battery-card .rhythm-dial{--side-accent:var(--mint)}.battery-card.low .rhythm-dial{--side-accent:var(--coral)}"
         ".session-flag.warn{background:#ffe3df;color:#8d281e}"
         ".live-battery{position:relative;z-index:1;display:inline-flex;align-items:center;gap:var(--space-2);margin:var(--space-3) 0 0;padding:var(--space-1) var(--space-3);border-radius:var(--radius-pill);background:rgba(255,158,140,.14);box-shadow:inset 0 0 0 1px rgba(255,158,140,.35);color:#ff9e8c;font-size:var(--text-xs);font-weight:800}"
         ".live-battery[hidden]{display:none}"
         // D1: the timer's own Pause, Resume and End session, quiet glass pills
         // on the ink ground rather than the page's ink buttons, which would
         // vanish into it. The answer under them is the cube's sentence.
         ".live-actions{position:relative;z-index:1;display:flex;flex-wrap:wrap;gap:var(--space-2);margin:var(--space-4) 0 0;padding:0;border:0;border-radius:0;background:none;box-shadow:none}"
         ".live-actions button{width:auto;min-height:44px;margin:0;padding:var(--space-2) var(--space-4);font-size:var(--text-sm);background:rgba(255,255,255,.1);color:#fff;box-shadow:inset 0 0 0 1px rgba(255,255,255,.24)}"
         ".live-actions button[hidden]{display:none}.live-actions button:disabled{opacity:.6;cursor:progress}"
         ".live-answer{position:relative;z-index:1;margin:var(--space-3) 0 0;color:#fff;font-size:var(--text-xs);font-weight:700}.live-answer:empty{display:none}.live-answer.refused{color:#ff9e8c}"
         "@media(max-width:719px){.live-panel .live-actions{justify-content:center}}"
         // D4: Help's search and jump list. The links are pills of the page's
         // own line colour; a unit the search has set aside is gone, not dimmed.
         // The field is the lede's measure rather than the page's: a query is
         // a word or two, and across a desktop's full width it read as a row
         // of some form rather than a search.
         ".help-find{margin:0 0 var(--space-5)}.help-search{max-width:35rem;margin:0 0 var(--space-3)}.help-search[hidden]{display:none}"
         ".help-search label{margin:0}.help-search p{margin:var(--space-2) 0 0;font-size:var(--text-sm)}.help-search p:empty{display:none}"
         ".jump-list{display:flex;flex-wrap:wrap;gap:var(--space-2);margin:0;padding:0;list-style:none}"
         ".jump-list a{display:inline-block;padding:var(--space-1) var(--space-3);border:1px solid var(--line);border-radius:var(--radius-pill);color:var(--ink);font-size:var(--text-sm);font-weight:700;text-decoration:none}"
         ".jump-list a:hover{background:var(--field-bg)}"
         "main .help-off{display:none}"
         ".battery-glyph{position:relative;flex:none;width:20px;height:11px;border:2px solid currentColor;border-radius:3px}"
         ".battery-glyph:after{content:'';position:absolute;right:-5px;top:2px;width:2px;height:3px;background:currentColor}"
         ".battery-glyph i{position:absolute;left:1px;top:1px;bottom:1px;max-width:calc(100% - 2px);background:currentColor}"
         "@media(prefers-reduced-motion:no-preference){.live-battery.critical .battery-glyph i{animation:battery-pulse 2.4s ease-in-out infinite}}"
         "@keyframes battery-pulse{50%{opacity:.25}}"
         // The dashboard before its first record: the session strip, carded.
         ".first-run{border-left:6px solid var(--lime)}.first-run h2{margin:0 0 var(--space-1);font-size:var(--text-lg)}.first-run>p{margin:0}"
         ".lesson-list{margin:var(--space-2) 0 0;padding-left:var(--space-5)}.lesson-list li{margin:0 0 var(--space-1)}"
         ".secondary{box-shadow:none;background:var(--field-bg);color:var(--ink);border:1px solid var(--line)}"
         ".card-action{margin:var(--space-4) 0 0;padding:0;border:0;background:none;box-shadow:none}.card-action button{width:auto;min-height:44px;margin:0;padding:var(--space-2) var(--space-4);font-size:var(--text-sm)}"
         // The focus guides: steps beside their figure, the figure dropping
         // under the steps on a phone. A phone figure is held to phone width
         // and the browser one allowed wider, so neither is a thumbnail.
         ".focus-nav{display:flex;flex-wrap:wrap;gap:var(--space-2);margin:0 0 var(--stack)}.focus-nav a{padding:var(--space-2) var(--space-4);border-radius:999px;background:var(--chip-bg);color:var(--chip-ink);font-size:var(--text-sm);font-weight:700;text-decoration:none}.focus-nav a:hover{color:var(--ink)}"
         ".focus-guides section{scroll-margin-top:16px}.focus-guides section>h2,.focus-guides .guide h2{margin-top:0}.guide{display:grid;gap:var(--space-5);align-items:start}.guide+.guide{margin-top:var(--space-5);padding-top:var(--space-5);border-top:1px solid var(--line)}"
         ".guide ol{margin:0 0 var(--space-3);padding-left:var(--space-5)}.guide li{margin:0 0 var(--space-2)}.guide figure{margin:0;text-align:center}.guide img{display:block;width:100%;max-width:240px;height:auto;margin:auto}.guide figure.wide img{max-width:420px}.guide figcaption{margin-top:var(--space-2);color:var(--muted);font-size:var(--text-xs)}"
         ".prompt{margin:var(--space-3) 0;padding:var(--space-4) var(--space-4);border-radius:14px;background:var(--inset);font-size:var(--text-sm);overflow-wrap:anywhere}"
         "@media(min-width:720px){.guide{grid-template-columns:minmax(0,1fr) 240px}.guide:has(figure.wide){grid-template-columns:minmax(0,1fr) 380px}}"
         ".empty,.table-wrap,.session-list,.grid,.side-grid,.help-grid,.reminders,.chart-scroll{margin-bottom:var(--stack)}"
         ".actions{margin-top:var(--stack)}.actions:first-child{margin-top:0}"
         // ------------------------------------------------------------------
         // Daily rhythm
         // ------------------------------------------------------------------
         // The day's targets, told the way the cube tells them. These were
         // <progress> bars, which is the browser's idiom for the thing and
         // nobody else's on this product: the glass says progress with a ring,
         // the live face above borrows that ring, and then the four figures
         // directly underneath it reverted to bars. One mark, so they are rings
         // too - and the ring already carries the rule (DESIGN.md 6) that a
         // filling ring is progress towards a target and a solid one is the
         // target met, which is exactly what a daily target needs to say.
         //
         // Two stacked discs rather than one masked ring, for the same reason
         // .live-face stacks them: a browser without mask-image would paint a
         // filled circle straight over the percentage in the middle. The solid
         // track is declared before the conic gradient so a browser without
         // conic-gradient still gets a track rather than nothing at all.
         //
         // 9 px of ring on a 96 px dial rather than the cube's 10-on-240. Held
         // to the cube's proportion it would come out at 4 px, which at this
         // size reads as a hairline rather than as the ring it is quoting; 9 px
         // is the site's own progress-bar weight, which is where the cube got
         // its 10 from in the first place (Theme.h, T_RING_INNER).
         ".rhythm{display:grid;grid-template-columns:repeat(2,minmax(0,1fr));gap:var(--space-3)}"
         ".rhythm-card{display:grid;justify-items:center;margin:0;padding:var(--card-pad);text-align:center;background:var(--surface)}"
         ".rhythm-dial{--dial:6rem;position:relative;isolation:isolate;display:grid;place-items:center;width:var(--dial);height:var(--dial);margin-bottom:var(--space-4)}"
         ".rhythm-dial:before,.rhythm-dial:after{content:'';position:absolute;border-radius:50%}"
         ".rhythm-dial:before{inset:0;background:var(--track);background:conic-gradient(var(--side-accent,var(--mint)) 0 calc(var(--fill,0) * 1deg),var(--track) 0)}"
         ".rhythm-dial:after{inset:9px;background:var(--surface)}"
         ".rhythm-pct{position:relative;z-index:1;font-size:var(--text-xl);font-weight:800;letter-spacing:-.04em;font-variant-numeric:tabular-nums}"
         ".rhythm-pct small{font-size:.55em;letter-spacing:0;color:var(--muted);margin-left:0}"
         ".rhythm-card b{margin-bottom:var(--space-2)}"
         ".rhythm-name{display:block;max-width:100%;overflow:hidden;text-overflow:ellipsis;white-space:nowrap;font-size:var(--text-lg);font-weight:800;letter-spacing:-.03em}"
         ".rhythm-figure{display:block;margin-top:var(--space-1);color:var(--muted);font-size:var(--text-xs);font-weight:700;font-variant-numeric:tabular-nums}"
         // ------------------------------------------------------------------
         // Sessions, and the timers inside them
         // ------------------------------------------------------------------
         // A session is an article inside its day's "Show sessions": its
         // overview, then its timers, read whole. The day is the disclosure.
         ".session-card{padding:var(--space-4) 0}"
         ".session-kicker{margin:0;color:var(--muted);font-size:var(--text-xs);font-weight:800;letter-spacing:.08em;text-transform:uppercase}"
         ".session-shape{display:flex;flex-wrap:wrap;align-items:center;gap:var(--space-1) var(--space-3);margin:var(--space-3) 0 0;color:var(--muted);font-size:var(--text-xs);font-weight:750}"
         ".session-flag{padding:0 var(--space-2);border-radius:var(--radius-pill);background:var(--chip-bg);color:var(--ink);font-weight:800}"
         // The session's span, each timer where it ran in its side's colour and
         // the time between them as hatched track: idle time seen as an absence
         // rather than read as a number. A strip, not a ring - a ring is a
         // target filling (DESIGN.md 6), and a session has none. The pieces are
         // square and the strip rounds the whole, so timers that follow on meet
         // seamlessly; a timer of a few seconds still shows as a sliver.
         ".session-strip{position:relative;height:var(--space-3);margin:var(--space-3) 0 0;overflow:hidden;border-radius:var(--radius-pill);background:repeating-linear-gradient(135deg,var(--track) 0 4px,var(--inset) 4px 6px)}"
         ".session-strip i{position:absolute;top:0;bottom:0;left:var(--a,0);width:max(3px,var(--w,0))}"
         ".session-timers{margin:var(--space-4) 0 var(--space-2)}"
         // A session with under a minute of work keeps its place, slimmer.
         ".session-card.is-short{padding:var(--space-3) 0}.is-short .session-head :is(h3,h4){font-size:var(--text-base)}.is-short .session-lead strong{font-size:var(--text-lg)}.is-short .session-strip{height:var(--space-1);margin-top:var(--space-2)}.is-short .session-shape{margin-top:var(--space-2)}"
         // A day of the history list: one card, its heading the day's ring and
         // its words, then the day's figures, then its sessions behind one
         // disclosure. The ring is the glass's rim, slot for slot (DESIGN.md 13).
         ".day-head{display:flex;align-items:center;gap:var(--space-4);padding:0 0 var(--space-4)}"
         ".day-head h3{margin:0;font-size:var(--text-xl)}.day-head p{margin:0;color:var(--muted);font-size:var(--text-sm)}.day-head b{color:var(--ink)}"
         ".day-head-ring{flex:none;width:56px;height:56px}.day-head-ring circle{fill:none;stroke:var(--track);stroke-width:8;transform:rotate(-90deg);transform-origin:28px 28px}"
         ".day-head-ring .day-head-ring-1{stroke:var(--s1)}.day-head-ring .day-head-ring-2{stroke:var(--s2)}.day-head-ring .day-head-ring-3{stroke:var(--s3)}.day-head-ring .day-head-ring-4{stroke:var(--s4)}"
         // The day's figures: a term over a number, the dashboard's metric in
         // miniature, on the inset ground so they read as one row of facts.
         ".day-figures{display:grid;grid-template-columns:repeat(auto-fit,minmax(9rem,1fr));gap:var(--space-2);margin:0}"
         ".day-figures div{padding:var(--space-3) var(--space-4);border-radius:var(--radius-field);background:var(--inset)}"
         ".day-figures dt{color:var(--muted);font-size:var(--text-xs);font-weight:800;letter-spacing:.08em;text-transform:uppercase}"
         ".day-figures dd{margin:var(--space-1) 0 0;font-size:var(--text-xl);font-weight:800;font-variant-numeric:tabular-nums}"
         ".day-acts-title{margin:var(--space-4) 0 var(--space-2)}"
         ".day-acts{display:grid;grid-template-columns:repeat(auto-fit,minmax(14rem,1fr));gap:0 var(--space-5);margin:0;padding:0;list-style:none}"
         ".day-acts li{display:flex;align-items:center;gap:var(--space-2);padding:var(--space-2) 0;border-top:1px solid var(--line);font-size:var(--text-sm)}"
         ".day-acts span{flex:1;min-width:0;overflow:hidden;text-overflow:ellipsis;white-space:nowrap}.day-acts .side-dot{margin-right:0;flex:none}"
         ".day-acts b{font-variant-numeric:tabular-nums}.day-acts small{color:var(--muted);font-size:var(--text-xs)}"
         // The one disclosure: a full-width bar rather than a small link, as it
         // is the way into everything below it. list-style:none in both dialects
         // removes the native triangle, which arrives at a different size and
         // side in every browser; the chevron is drawn instead.
         ".day-sessions{margin-top:var(--space-4)}"
         ".day-sessions>summary{display:flex;align-items:center;justify-content:space-between;gap:var(--space-3);min-height:50px;padding:var(--space-3) var(--space-4);border:1px solid var(--line);border-radius:var(--radius-field);background:var(--inset);font-weight:800;cursor:pointer;list-style:none}"
         ".day-sessions>summary::-webkit-details-marker{display:none}"
         ".day-sessions>summary:after{content:'';flex:none;width:8px;height:8px;border-right:2px solid var(--muted);border-bottom:2px solid var(--muted);transform:translateY(-2px) rotate(45deg)}"
         ".day-sessions[open]>summary:after{transform:translateY(2px) rotate(-135deg)}"
         ".day-sessions-hide,.day-sessions[open] .day-sessions-show{display:none}.day-sessions[open] .day-sessions-hide{display:inline}"
         ".day-sessions>.session-list{margin-top:var(--space-2)}.day-sessions .session-card:last-child{padding-bottom:0}"
         ".timer-list{margin:0;padding:0;list-style:none}"
         // Four columns, because the four things a row answers are a fixed set:
         // when, what, what KIND of timer, and how long. The name is the only
         // one that flexes, and it is the only one that can be long.
         ".timer-row{display:grid;grid-template-columns:auto minmax(0,1fr) auto auto auto;align-items:center;gap:var(--space-2) var(--space-3);padding:var(--space-2) 0;border-top:1px solid var(--line);font-size:var(--text-sm)}"
         // Edit and Remove sit at the row's end on a wide screen and take a
         // line of their own on a phone, where five columns would squeeze the
         // name to nothing.
         ".timer-actions{display:flex;align-items:center;justify-content:flex-end;gap:var(--space-2)}"
         ".timer-actions form{margin:0;padding:0;border:0;border-radius:0;background:none;box-shadow:none}"
         ".timer-actions :is(button,.button){width:auto;min-height:44px;margin:0;padding:var(--space-2) var(--space-4);font-size:var(--text-sm)}"
         ".timer-removed{color:var(--muted);font-size:var(--text-xs);font-weight:750}"
         "@media(max-width:719px){.timer-row{grid-template-columns:auto minmax(0,1fr) auto auto}.timer-actions{grid-column:1/-1}}"
         // The time between two timers, as a row in their list: quieter than a
         // timer, because it is the absence of one.
         ".timer-gap{display:flex;flex-wrap:wrap;gap:var(--space-1) var(--space-3);padding:var(--space-2) 0;border-top:1px solid var(--line);color:var(--muted);font-size:var(--text-xs);font-style:italic}"
         ".timer-when{color:var(--muted);font-weight:750;font-variant-numeric:tabular-nums}"
         ".timer-what{display:flex;align-items:center;gap:var(--space-2);min-width:0;font-weight:750}"
         ".timer-what,.timer-row b{overflow:hidden;text-overflow:ellipsis;white-space:nowrap}"
         ".timer-row b{font-variant-numeric:tabular-nums}"
         // The badge is the row's answer to "what kind of timer was this", and
         // a duration alone cannot give it: a Pomodoro that ran its course and
         // one stopped at the same minute are the same number of minutes. Each
         // register keeps the colour it has everywhere else - mint recovery,
         // the danger fill for a timer cut short, lilac for an open timer.
         ".timer-badge{padding:var(--space-1) var(--space-2);border-radius:999px;background:var(--chip-bg);color:var(--chip-ink);font-size:var(--text-xs);font-weight:800;white-space:nowrap}"
         ".timer-badge.is-break{background:var(--mint);color:#1f5130}"
         ".timer-badge.is-open{background:var(--lilac);color:#302a5e}"
         ".timer-badge.is-cut{background:#ffe3df;color:#8d281e}"
         ".timer-overflow{margin:var(--space-3) 0 0;padding:0;font-size:var(--text-xs)}"
         // One colour per side, everywhere (DESIGN.md 4) - including a row in a
         // list the history store renders without ever seeing the configuration.
         // page() declares the four as custom properties so the store can name a
         // side and let the palette resolve it.
         ".side-dot-1{background:var(--s1)}.side-dot-2{background:var(--s2)}.side-dot-3{background:var(--s3)}.side-dot-4{background:var(--s4)}.side-dot-break{background:var(--mint)}"
         ".timer-what .side-dot{margin-right:0;flex:none}"
         // History editing (B11). The amend forms sit inside a timer row and a
         // card, so they shed the card look every bare form is given; the row's
         // own rule above is their frame. A button keeps a 44 px target (§7).
         ".timer-amend,.session-note-form{margin:0;padding:0;border:0;border-radius:0;background:none;box-shadow:none}"
         // Edit's form is the row's own target: hidden until its link is
         // followed, then across the whole row under it. No script, and the
         // Edit link stays where it was pressed.
         ".timer-amend{grid-column:1/-1;display:none;flex-wrap:wrap;align-items:flex-end;gap:var(--space-2);padding:var(--space-3) var(--space-4);border-radius:var(--radius-field);background:var(--inset)}"
         ".timer-amend:target{display:flex}"
         ".timer-amend .button{width:auto;min-height:44px;margin:0;padding:var(--space-2) var(--space-4);font-size:var(--text-sm);box-shadow:none}"
         ".timer-hint{flex-basis:100%;margin:0;color:var(--muted);font-size:var(--text-xs)}"
         ".timer-amend label{display:grid;gap:var(--space-1);margin:0;font-size:var(--text-xs)}"
         ".timer-amend input{width:auto;min-height:44px;margin-top:0;padding:var(--space-2) var(--space-3)}"
         ".timer-amend button,.session-note-form button{width:auto;min-height:44px;margin:0;padding:var(--space-2) var(--space-4);font-size:var(--text-sm)}"
         ".timer-row.is-excluded .timer-what,.timer-row.is-excluded b{color:var(--muted);text-decoration:line-through}"
         ".session-note{margin:var(--space-2) 0 0;font-size:var(--text-sm);overflow-wrap:anywhere}"
         ".session-note-form{margin-top:var(--space-4)}.session-note-form label{margin-top:0}"
         // ------------------------------------------------------------------
         // The history charts
         // ------------------------------------------------------------------
         // On ink, and that is a legibility requirement rather than a flourish.
         // The four side accents sit within a few percent of paper's luminance
         // (DESIGN.md 3) - lime measures 1.0:1 against it - so a bar of lime on
         // the paper ground has no edge at all. On ink every accent clears 3:1,
         // which is the floor a chart mark has to meet to be a mark. It is the
         // same move the hero card and the live panel already make, for the
         // same reason: the accent is a light value, so it needs a dark ground.
         ".chart-card{overflow:hidden;padding:var(--card-pad);border:0;background:var(--ink-ground);color:#fff;box-shadow:var(--shadow)}"
         ".chart-card .eyebrow{color:#aeb6af;margin-bottom:var(--space-1)}"
         // The marks' shelf, an ink card for the art's sake (DESIGN.md "Marks"),
         // with a faint light from the upper right - the art's own light, so the
         // card reads as a case the marks are lit in rather than a flat panel.
         // Closed, the summary is the card's introduction with the latest mark
         // on each ladder beside it, each on a disc ringed the way Today rings
         // progress; open, each ladder is a heading with its total, then a grid
         // of places that wraps at any width - a ladder to a row on a desktop,
         // three places to a row on a phone. The next mark is the earned drawing
         // dimmed, as the glass dims it, so it costs no second image, and it
         // wears Today's ring filling towards it; a later mark is the same again
         // at half strength, so the next stands out from the climb beyond it
         // without a word saying so.
         ".marks-card{background:radial-gradient(90% 140% at 100% 0,rgba(255,255,255,.07),transparent 60%),var(--ink-ground);box-shadow:inset 0 1px 0 rgba(255,255,255,.07),var(--shadow)}"
         ".marks-case>summary{display:grid;gap:var(--space-5);cursor:pointer;list-style:none}"
         ".marks-case>summary::-webkit-details-marker{display:none}"
         ".marks-case>summary:focus-visible{outline:2px solid #fff;outline-offset:var(--space-2);border-radius:var(--radius)}"
         "@media(min-width:900px){.marks-case>summary{grid-template-columns:minmax(0,1fr) auto;align-items:center}}"
         ".marks-latest{display:flex;flex-wrap:wrap;align-items:center;gap:var(--space-4) var(--space-5)}"
         ".medal{display:flex;align-items:center;gap:var(--space-3);min-width:0}"
         // Two stacked discs rather than a masked ring, as .rhythm-dial, so a
         // browser without mask-image still draws a ring rather than a blot.
         ".medal-disc,.shelf-art{position:relative;isolation:isolate;display:grid;place-items:center;border-radius:50%}"
         ".medal-disc{flex:none;width:72px;height:72px;transition:transform .4s cubic-bezier(.2,.8,.2,1),box-shadow .4s}"
         ".medal-disc:before,.medal-disc:after,.shelf-next .shelf-art:before,.shelf-next .shelf-art:after{content:'';position:absolute;z-index:-1;border-radius:50%}"
         ".medal-disc:before,.shelf-next .shelf-art:before{inset:0;background:rgba(255,255,255,.12);background:conic-gradient(rgba(255,255,255,.85) 0 calc(var(--fill,0) * 1deg),rgba(255,255,255,.12) 0)}"
         ".medal-disc:after{inset:3px;background:radial-gradient(circle at 35% 30%,#2b332d,var(--ink-ground) 72%)}"
         ".shelf-next .shelf-art:after{inset:2px;background:var(--ink-ground)}"
         ".medal:not(.medal-next) .medal-disc{box-shadow:0 0 32px -8px rgba(255,255,255,.4)}"
         ".medal-disc .mark-art{width:56px;height:56px}"
         ".medal-text{display:grid;min-width:0}"
         ".medal-text small,.medal-text span{color:var(--muted);font-size:var(--text-xs);font-weight:700}"
         ".marks-toggle{display:grid;place-items:center;flex:none;width:40px;height:40px;margin-left:auto;border:1px solid rgba(255,255,255,.18);border-radius:50%;transition:background-color .2s,border-color .2s,transform .4s cubic-bezier(.2,.8,.2,1)}"
         ".marks-toggle:after{content:'';width:8px;height:8px;border-right:2px solid #fff;border-bottom:2px solid #fff;transform:translateY(-2px) rotate(45deg)}"
         ".marks-case[open] .marks-toggle{transform:rotate(180deg)}"
         ".marks-case>summary:hover .marks-toggle{background-color:rgba(255,255,255,.08);border-color:rgba(255,255,255,.36)}"
         ".marks-case>summary:hover .medal-disc{transform:translateY(-2px) scale(1.05)}"
         ".marks-case>summary:hover .medal:not(.medal-next) .medal-disc{box-shadow:0 0 40px -6px rgba(255,255,255,.5)}"
         ".marks-body{margin-top:var(--space-2)}"
         ".shelf-title{display:flex;justify-content:space-between;align-items:baseline;gap:var(--space-4);margin:var(--space-5) 0 0;font-size:var(--text-base)}"
         ".shelf-title b{color:var(--muted);font-variant-numeric:tabular-nums}"
         ".shelf{display:grid;grid-template-columns:repeat(auto-fill,minmax(88px,1fr));gap:var(--space-2);margin:var(--space-3) 0 0;padding:0;list-style:none}"
         // Each place lifts under the pointer into a pool of light, the art
         // drawing forward inside it; an earned mark catches a glint across it,
         // blended so it lights the mineral and leaves the ink ground alone.
         ".shelf li{position:relative;isolation:isolate;display:grid;justify-items:center;align-content:start;min-width:0;padding:var(--space-3) var(--space-1);border-radius:var(--radius);text-align:center;transition:transform .4s cubic-bezier(.2,.8,.2,1)}"
         ".shelf li:before{content:'';position:absolute;inset:0;z-index:-1;border-radius:inherit;background:radial-gradient(60% 50% at 50% 35%,rgba(255,255,255,.1),transparent 70%);opacity:0;transition:opacity .3s}"
         ".shelf li:hover{transform:translateY(-4px)}.shelf li:hover:before{opacity:1}"
         ".shelf-art{width:min(96px,100%);aspect-ratio:1;margin-bottom:var(--space-2)}"
         ".shelf .mark-art{display:block;width:100%;height:auto;aspect-ratio:1;transition:transform .5s cubic-bezier(.2,.8,.2,1),filter .4s,opacity .3s}"
         ".shelf li:hover .mark-art{transform:scale(1.08)}"
         ".shelf-earned .mark-art{filter:drop-shadow(0 6px 12px rgba(0,0,0,.45))}"
         ".shelf-earned:hover .mark-art{filter:drop-shadow(0 0 16px rgba(255,255,255,.25))}"
         ".shelf-earned .shelf-art:after{content:'';position:absolute;inset:0;border-radius:50%;background:linear-gradient(115deg,transparent 40%,rgba(255,255,255,.7) 50%,transparent 60%) 150% 0/250% 100% no-repeat;mix-blend-mode:overlay;opacity:0;pointer-events:none}"
         ".shelf-earned:hover .shelf-art:after{animation:glint .9s ease-out}"
         "@keyframes glint{from{opacity:1;background-position:150% 0}to{opacity:1;background-position:-50% 0}}"
         ".shelf-next .mark-art{width:84%}"
         ".shelf b{font-size:var(--text-sm)}.shelf span{color:var(--muted);font-size:var(--text-xs)}"
         ".shelf-next b,.shelf-later b{color:var(--muted)}"
         ".shelf-later .mark-art{opacity:.5}.shelf-later:hover .mark-art{opacity:.8}"
         // Opening lays the places out left to right, each a beat after the last.
         "@keyframes placed{from{opacity:0;transform:translateY(8px)}}"
         ".marks-case[open] .shelf li{animation:placed .5s cubic-bezier(.2,.8,.2,1) backwards;animation-delay:calc(var(--i,0) * 40ms)}"
         ".marks-case[open] .shelf-title{animation:placed .4s ease-out backwards}"
         "@media(prefers-reduced-motion:reduce){.marks-case *{animation:none!important;transition:none!important}.shelf li:hover,.shelf li:hover .mark-art,.marks-case>summary:hover .medal-disc{transform:none}}"
         ".mark-next{filter:grayscale(1) brightness(.45) contrast(.7)}"
         // Today's next marks: the day's-target card and ring, with the ring in
         // the text colour - an accent would read as a fifth side - round the
         // mark on its own small ink disc, since the art needs the dark ground.
         ".mark-dial{--side-accent:var(--ink)}"
         ".mark-dial .mark-art{position:relative;z-index:1;width:64px;height:64px;border-radius:50%;background:var(--ink-ground)}"
         "@media(min-width:720px){.rhythm.marks-next{grid-template-columns:repeat(2,minmax(0,1fr))}}"
         ".chart-head{display:flex;flex-wrap:wrap;align-items:flex-start;justify-content:space-between;gap:var(--space-4)}"
         ".chart-head h2,.marks-intro h2{margin:0;font-size:var(--text-xl);letter-spacing:-.035em}"
         ".chart-sub{margin:var(--space-2) 0 0;color:#aeb6af;font-size:var(--text-xs);max-width:34rem}"
         ".chart-svg{display:block;width:100%;height:auto;margin-top:var(--space-5)}"
         // A 720-unit drawing scaled into a 290-px phone shrinks its axis type to
         // about five pixels and its bars to hairlines - the chart is still
         // there and can no longer be read. So below the breakpoint it holds
         // its size and scrolls, the way the site's wide tables already do.
         ".chart-scroll{margin-top:var(--space-5)}.chart-scroll .chart-svg{margin-top:0}"
         ".donut-wrap{display:grid;gap:var(--space-5);align-items:center;margin-top:var(--space-4)}"
         ".donut-wrap .chart-svg{width:100%;max-width:270px;margin:0 auto}"
         ".donut-wrap .chart-legend{margin:0}"
         ".chart-legend{display:flex;flex-wrap:wrap;gap:var(--space-2) var(--space-4);margin:var(--space-4) 0 0;padding:0;list-style:none}"
         ".chart-legend li{display:flex;align-items:center;gap:var(--space-2);font-size:var(--text-xs);font-weight:750;color:#e7e9e3}"
         // The swatch is the identity channel; the text beside it never wears
         // the data colour, because these four as TEXT on ink are a pastel on
         // near-black at weights the panel cannot hold.
         ".chart-legend i{flex:none;width:13px;height:13px;border-radius:5px;background:var(--side-accent,var(--mint))}"
         ".chart-legend b{color:#aeb6af;font-weight:750;font-variant-numeric:tabular-nums}"
         // Week or month. Links rather than a control, so the choice survives a
         // reload and can be bookmarked, and so the page needs no script to
         // change what it is showing.
         ".seg{display:inline-flex;flex:none;gap:var(--space-1);padding:var(--space-1);border-radius:999px;background:#2b322d}"
         ".seg a{padding:var(--space-2) var(--space-4);border-radius:999px;color:#aeb6af;font-size:var(--text-xs);font-weight:800;text-decoration:none}"
         ".seg a:hover{color:#fff}.seg a[aria-current=true]{background:#f3f1eb;color:#141916}"
         // Every figure the chart draws, in a table. Not a courtesy: the accents
         // are owner-configurable, so two sides CAN be set to colours no reader
         // can tell apart, and the marks carry a per-bar tooltip that a keyboard
         // or a printout never sees. The numbers are the channel that always
         // works, which is why they are one disclosure away rather than absent.
         ".chart-table{margin-top:var(--space-4)}.chart-table>summary{cursor:pointer;color:#aeb6af;font-size:var(--text-xs);font-weight:800;letter-spacing:.08em;text-transform:uppercase}"
         ".chart-table table{margin-top:var(--space-4);font-size:var(--text-xs)}.chart-table th,.chart-table td{padding:var(--space-2) var(--space-3);border-bottom:1px solid #2b322d}"
         ".chart-table th{color:#aeb6af}.chart-table td{font-variant-numeric:tabular-nums}"
         ".chart-empty{margin:var(--space-5) 0 0;padding:var(--space-5);border:1px dashed #39413a;border-radius:18px;color:#aeb6af;text-align:center}"
         // ------------------------------------------------------------------
         // The sides page
         // ------------------------------------------------------------------
         // Two across, three down. As one column these six cards ran to several
         // screens of scrolling for what is a set of six comparable things, and
         // the comparison is the point: the sides are read against each other.
         // Sides' and Settings' forms: each wraps a page of cards, so neither
         // draws a frame of its own.
         ".side-form{margin:0;padding:0;border:0;background:none;box-shadow:none}"
         ".side-grid{display:grid;grid-template-columns:minmax(0,1fr);gap:var(--space-4);margin:var(--space-4) 0}"
         ".side-grid>section{margin:0;min-width:0}"
".side-grid .side-5{grid-column:1/-1}"
         ".side-note{margin:var(--space-4) 0 0;color:var(--muted);font-size:var(--text-xs)}"
         // The daily target (schema 20): the day's ring above the cards, and
         // each card's minutes between two steps. On a Pomodoro side the steps
         // wear the brand mark - the ink disc and the lime ring - because a
         // step is one Pomodoro, and that ring is the product's own drawing of
         // one. On an open-ended side a step is just 15 minutes, so it says so
         // in words instead. The ring's sign is drawn as bars, not a glyph: a
         // font's minus and plus sit on its baseline, not in the ring's middle.
         ".day-target{display:grid;grid-template-columns:auto minmax(0,1fr);gap:var(--space-5);align-items:center;margin:var(--space-4) 0}"
         ".day-target h2{margin:0 0 var(--space-1)}.day-target p{margin:0}.day-target p+p{margin-top:var(--space-2);font-size:var(--text-xs)}"
         ".day-ring{position:relative;isolation:isolate;display:grid;place-items:center;width:7rem;height:7rem;border-radius:50%;background:var(--track)}"
         ".day-ring:after{content:'';position:absolute;inset:12px;z-index:-1;border-radius:50%;background:var(--surface)}"
         ".day-ring span{display:grid;justify-items:center;line-height:1.1}.day-ring b{font-size:var(--text-lg);font-weight:800;letter-spacing:-.03em;font-variant-numeric:tabular-nums}.day-ring small{color:var(--muted);font-size:var(--text-xs);font-weight:700}"
         ".side-target{margin-top:var(--space-5);padding-top:var(--space-4);border-top:1px solid var(--card-line)}"
         ".target-head{display:flex;align-items:center;justify-content:space-between;gap:var(--space-3)}"
         ".target-title{color:var(--label);font-size:var(--text-xs);font-weight:750;letter-spacing:.02em}"
         ".side-form .target-switch{display:flex;align-items:center;margin:0;color:var(--ink);font-size:var(--text-sm);font-weight:700}"
         ".target-row{display:grid;grid-template-columns:auto auto minmax(0,1fr) auto;gap:var(--space-3);align-items:center;margin-top:var(--space-2)}"
         ".side-form .target-step{display:grid;place-items:center;min-width:56px;height:48px;min-height:48px;padding:0 var(--space-3);border-radius:var(--radius-pill);box-shadow:none;background:var(--field-bg);color:var(--ink);border:1px solid var(--line);font-size:var(--text-sm);font-weight:800;font-variant-numeric:tabular-nums}"
         ".target-step .step-ring{display:none;position:relative;width:30px;height:30px;border:3px solid var(--lime);border-radius:50%}"
         ".target-step .step-ring:before,.target-step[data-dir='1'] .step-ring:after{content:'';position:absolute;left:50%;top:50%;width:12px;height:3px;border-radius:2px;background:var(--lime);transform:translate(-50%,-50%)}"
         ".target-step[data-dir='1'] .step-ring:after{width:3px;height:12px}"
         ".side-form .is-pomo .target-step{width:48px;min-width:48px;padding:0;border:0;border-radius:50%;background:var(--brand-disc);box-shadow:0 0 0 3px rgba(223,255,114,.5)}"
         ".is-pomo .target-step .step-ring{display:block}.is-pomo .target-step .step-word{display:none}"
         ".side-form .target-step:disabled{opacity:.4;cursor:default;transform:none;box-shadow:none}"
         ".target-field{position:relative;margin:0}.target-field input{margin:0;padding-right:var(--space-7);text-align:center;font-variant-numeric:tabular-nums}"
         ".target-field span{position:absolute;right:var(--space-4);top:50%;transform:translateY(-50%);color:var(--muted);font-size:var(--text-sm);font-weight:700}"
         ".target-note{margin:var(--space-2) 0 0;font-size:var(--text-xs)}"
         ".rhythm-dial.share-dial{--dial:3rem;margin:0;flex:none;cursor:help}.share-dial:after{inset:5px}.share-dial .rhythm-pct{font-size:var(--text-xs)}"
         ".side-target.is-off .target-row,.side-target.is-off .target-note{opacity:.55}"
         // Time and targets (1.7). The weekly target sits under the daily one
         // in the same block; the rest days are one row of seven days.
         ".week-target-head{margin-top:var(--space-4)}.week-target-head .target-title{cursor:help}.week-field{margin-top:var(--space-2)}.week-target.is-off .week-field{display:none}"
         ".rest-days{margin:0 0 var(--space-4);padding:var(--card-pad);border:1px solid var(--card-line);border-radius:var(--radius)}"
         ".rest-days legend{padding:0 var(--space-2);font-weight:800}.rest-days p{margin:var(--space-3) 0 0;font-size:var(--text-xs)}"
         // Each day is a circle, filled in mint when it is a rest day: mint is
         // the recovery register (DESIGN.md 3), and a rest day is recovery
         // by the week. The checkbox stays - posted, focusable, working with
         // no script - hidden as the switches hide theirs, its focus ring on
         // the circle. Mint is within a few percent of paper's luminance, so
         // a lit day also takes an ink edge and ink text, and is not told
         // from an unlit one by hue alone; forced colours draw it in the
         // system's highlight instead of a fill that mode would discard.
         //
         // Seven 44 px circles in a row. A week wrapped four and three stops
         // reading as a week, so on a phone they share the width instead and
         // the third letter goes (ConnectivitySides.cpp): at 320 px a circle
         // is about 31 px. The press is the label, not the circle, so there
         // the columns lose their gap and each label fills its own, 44 px
         // tall - about 35 by 44 to touch, edge to edge with its neighbours,
         // the space between circles drawn inside the labels. The circle is
         // a flex row, not a grid: a grid makes the third letter a cell of
         // its own, under the two.
         ".rest-day-row{display:grid;grid-template-columns:repeat(7,minmax(0,2.75rem));gap:var(--space-2)}"
         ".side-form .rest-day{position:relative;display:flex;align-items:center;justify-content:center;min-height:44px;margin:0;cursor:pointer}"
         ".side-form .rest-day input{position:absolute;width:1px;height:1px;min-height:0;margin:0;padding:0;border:0;opacity:0}"
         ".rest-day input:focus-visible{outline:0}.rest-day input:focus-visible+span{outline:3px solid #7769ef;outline-offset:2px}"
         ".rest-day>span{display:flex;flex:none;align-items:center;justify-content:center;width:100%;max-width:2.75rem;aspect-ratio:1;border:1px solid var(--line);border-radius:50%;color:var(--muted);font-size:var(--text-sm);font-weight:700;letter-spacing:0;transition:background-color .15s,border-color .15s,color .15s}"
         ".rest-day:hover>span{border-color:var(--muted);color:var(--ink)}"
         ".rest-day input:checked+span{border-color:#141916;background:var(--mint);color:#141916}"
         "@media(forced-colors:active){.rest-day input:checked+span{forced-color-adjust:none;border-color:Highlight;background:Highlight;color:HighlightText}}"
         "@media(prefers-reduced-motion:reduce){.rest-day>span{transition:none}}"
         "@media(max-width:719px){.rest-day-row{grid-template-columns:repeat(7,minmax(0,3rem));gap:0}.rest-day>span{width:calc(100% - var(--space-1))}.day-tail{display:none}}"
         // A small ring per side: the week tile's weekly targets and the
         // review's. The rhythm dial at the share dial's size.
         ".week-rings{display:flex;flex-wrap:wrap;gap:var(--space-3);margin-top:var(--space-3)}"
         ".week-ring{display:grid;justify-items:center;gap:var(--space-1);font-size:var(--text-xs);font-weight:700;color:var(--muted);text-align:center}"
         ".rhythm-dial.week-dial{--dial:3rem;margin:0}.week-dial:after{inset:5px}.week-dial .rhythm-pct{font-size:var(--text-xs)}"
         // The history table's weekly rings, on the ink card.
         ".mini-ring{width:18px;height:18px;margin-right:var(--space-1);vertical-align:middle}"
         ".mini-ring circle{fill:none;stroke:#2b322d;stroke-width:4;transform:rotate(-90deg);transform-origin:9px 9px}"
         ".mini-ring .mr-1{stroke:var(--s1)}.mini-ring .mr-2{stroke:var(--s2)}.mini-ring .mr-3{stroke:var(--s3)}.mini-ring .mr-4{stroke:var(--s4)}"
         ".week-target-cell{white-space:nowrap}"
         // The year at a glance: 53 weeks in columns, the owner's week start at
         // the top. A cell is a fill on the ink card (4b), in the colour of the
         // side that did the most work, in four steps towards the day's
         // targets; a rest day carries a ring of its own.
         ".year-scroll{overflow-x:auto;padding-bottom:var(--space-2)}"
         ".year-wrap{display:grid;grid-template-columns:auto max-content;gap:var(--space-1) var(--space-2);width:max-content}"
         ".year-months,.year-grid{display:grid;grid-auto-flow:column;grid-auto-columns:10px;gap:var(--space-1)}"
         ".year-months{grid-column:2;height:16px;color:#aeb6af;font-size:var(--text-xs);font-weight:700}"
         ".year-months span{white-space:nowrap}"
         ".year-days{display:grid;grid-template-rows:repeat(7,10px);gap:var(--space-1);color:#aeb6af;font-size:var(--text-xs);line-height:10px}"
         ".year-grid{grid-template-rows:repeat(7,10px)}"
         ".year-grid a,.year-grid i{display:block;width:10px;height:10px;border-radius:2px;background:#2b322d}"
         ".year-grid .c1{--c:var(--s1)}.year-grid .c2{--c:var(--s2)}.year-grid .c3{--c:var(--s3)}.year-grid .c4{--c:var(--s4)}"
         ".year-grid .l1{background:color-mix(in srgb,var(--c) 35%,#2b322d)}"
         ".year-grid .l2{background:color-mix(in srgb,var(--c) 60%,#2b322d)}"
         ".year-grid .l3{background:color-mix(in srgb,var(--c) 80%,#2b322d)}"
         ".year-grid .l4{background:var(--c)}"
         ".year-grid .r{box-shadow:inset 0 0 0 2px #6f786f}.year-grid .t{outline:2px solid #fff;outline-offset:1px}"
         ".year-grid .gone{visibility:hidden}"
         ".year-key{display:flex;flex-wrap:wrap;align-items:center;gap:var(--space-2) var(--space-4);margin-top:var(--space-3);color:#aeb6af;font-size:var(--text-xs)}"
         ".year-key i{display:inline-block;width:10px;height:10px;margin-right:var(--space-1);border-radius:2px;vertical-align:middle;background:#2b322d}"
         ".year-key .l4{background:#fff}.year-key .l2{background:#8a918b}.year-key .r{box-shadow:inset 0 0 0 2px #6f786f}"
         ".year-pick{display:flex;flex-wrap:wrap;align-items:flex-end;gap:var(--space-3);margin-top:var(--space-4)}"
         ".year-pick label{margin:0}"
         // The patterns card and the weekly review: paper cards of sentences,
         // the figures in a plain table beneath.
         ".pattern-lines{margin:0;padding-left:var(--space-5)}.pattern-lines li{margin:var(--space-2) 0}"
         ".review-sides{display:grid;gap:var(--space-3);margin:var(--space-4) 0;padding:0;list-style:none}"
         ".review-sides li{display:grid;grid-template-columns:auto minmax(0,1fr);gap:var(--space-3);align-items:center}"
         ".review-sides p{margin:0}.review-sides small{display:block;color:var(--muted);font-size:var(--text-xs)}"
         // ------------------------------------------------------------------
         // The help page
         // ------------------------------------------------------------------
         // Every figure on it is an ink card, for the reason the charts are
         // (DESIGN.md 4b) and one more: the glass being drawn IS ink, so a
         // diagram of it on paper would be a picture of a device the owner does
         // not own. The screens section is the exception and takes the page's
         // own cards, because each screen paints its own ground and two of them
         // follow the appearance setting.
         //
         // The art carries no width of its own - the column sizes it - so the
         // one number that decides how big a gesture reads lives in the grid
         // template rather than in seven inline attributes.
         ".sprite{position:absolute;width:0;height:0;overflow:hidden}"
         ".help-grid{display:grid;grid-template-columns:minmax(0,1fr);gap:var(--space-3);margin:var(--space-4) 0 0}"
         ".gesture{display:grid;grid-template-columns:104px minmax(0,1fr);align-items:center;gap:var(--space-4);margin:0;padding:var(--space-4) var(--space-4) var(--space-4) var(--space-3);border:0;background:var(--ink-ground);color:#fff;box-shadow:var(--shadow)}"
         ".gesture svg{width:104px;height:auto;display:block;font-family:inherit}"
         ".gesture .eyebrow{margin-bottom:var(--space-1);color:var(--lime)}"
         ".gesture h3{margin:0 0 var(--space-1);font-size:var(--text-lg);letter-spacing:-.035em}"
         ".gesture p{margin:0;color:#aeb6af;font-size:var(--text-xs);line-height:1.45}"
         // The condition, not decoration: three of these gestures exist only on
         // a running timer, and a card that taught one without saying so would
         // send the owner to press a screen that cannot answer.
         ".gesture-when{display:inline-block;margin:var(--space-2) 0 0;padding:var(--space-1) var(--space-3);border-radius:999px;background:#262d27;color:#c8cec8;font-size:var(--text-xs);font-weight:800;letter-spacing:.08em;text-transform:uppercase}"
         // The cube, in the reference pose the numbering is defined from.
         ".cube-card{padding:var(--card-pad);border:0;background:var(--ink-ground);color:#fff;box-shadow:var(--shadow)}"
         ".cube-card .eyebrow{color:#aeb6af;margin-bottom:var(--space-1)}"
         ".cube-wrap{display:grid;grid-template-columns:minmax(0,1fr);gap:var(--space-5);align-items:center;margin-top:var(--space-5)}"
         ".cube-wrap svg{width:100%;max-width:250px;height:auto;margin:0 auto;display:block;font-family:inherit}"
         ".cube-list{display:grid;gap:var(--space-2);margin:0;padding:0;list-style:none}"
         ".cube-list li{display:flex;align-items:center;gap:var(--space-3);padding:var(--space-3) var(--space-3);border-radius:15px;background:#1d231f;font-size:var(--text-sm);font-weight:750}"
         ".cube-list i{flex:none;display:grid;place-items:center;width:25px;height:25px;border-radius:9px;background:var(--side-accent,var(--mint));color:#141916;font-size:var(--text-xs);font-weight:850;font-style:normal}"
         ".cube-list em{min-width:0;font-style:normal;overflow:hidden;text-overflow:ellipsis;white-space:nowrap}"
         ".cube-list small{margin-left:auto;min-width:0;color:#aeb6af;font-size:var(--text-xs);font-weight:750;text-align:right}"
         // The Device page's signed-in browsers, one card each.
         ".browsers{display:grid;gap:var(--space-3);margin:0 0 var(--space-4);padding:0;list-style:none}.browsers li{padding:var(--space-3) var(--space-4);border:1px solid var(--line);border-radius:14px}.browsers span{display:block;font-size:var(--text-sm)}"
         // The screens, at the panel's own 240 square. A disc rather than a
         // rounded rectangle, because the corners of that square are the part
         // the hardware drops without a word (DESIGN.md 6) - drawing them would
         // promise a picture the cube cannot paint.
         // Each card is three rows of the grid's - figure, title, caption - as
         // a subgrid, so in any row of cards the titles share a line and so do
         // the captions, however many lines the title above one takes. The
         // caption is left-aligned body text under a centred figure and title,
         // and held to three lines in the copy: the longer explanations are the
         // FAQ's (DESIGN.md 21). A browser without subgrid gets each card on
         // its own rows, which is how they were before.
         ".screen-grid{display:grid;grid-template-columns:repeat(2,minmax(0,1fr));gap:var(--space-3);margin:var(--space-3) 0 0}"
         ".screen{display:grid;grid-row:span 3;grid-template-rows:subgrid;row-gap:0;align-content:start;margin:0;padding:var(--space-4) var(--space-3);text-align:center}"
         ".screen svg{width:100%;max-width:158px;height:auto;margin:0 auto var(--space-3);display:block;border-radius:50%;box-shadow:0 0 0 1px var(--line);font-family:inherit}"
         ".screen b{display:block;align-self:start;color:var(--ink);font-size:var(--text-base);font-weight:800;letter-spacing:-.025em;text-transform:none}"
         ".screen p{align-self:start;margin:var(--space-1) 0 0;color:var(--muted);font-size:var(--text-xs);line-height:1.4;text-align:left}"
         // A session, start to finish: sessionStrip()'s screens in order. A
         // numbered list, so a screen reader hears the order the eye follows.
         // On a phone it scrolls sideways one screen at a time rather than
         // stacking nine figures down the page; from 720 px it wraps into
         // rows of three. In setup's practice the stage reached is lit and the
         // ones behind it are ticked off.
         ".strip{display:grid;grid-auto-flow:column;grid-auto-columns:minmax(150px,44%);gap:var(--space-3);margin:var(--space-4) 0 0;padding:0 0 var(--space-2);list-style:none;overflow-x:auto;scroll-snap-type:x mandatory}"
         ".strip li{scroll-snap-align:start;margin:0;padding:var(--space-3);border:1px solid var(--card-line);border-radius:18px;background:var(--surface);transition:border-color .2s,opacity .2s}"
         ".strip svg{display:block;width:88px;height:88px;margin:0 auto var(--space-3);border-radius:50%;box-shadow:0 0 0 1px var(--line);font-family:inherit}"
         ".strip li>b{display:flex;align-items:center;gap:var(--space-2);color:var(--ink);font-size:var(--text-sm);font-weight:800}"
         ".strip i{flex:none;display:grid;place-items:center;width:22px;height:22px;border-radius:50%;background:var(--inset);color:var(--muted);font-size:var(--text-xs);font-style:normal}"
         ".strip p{margin:var(--space-1) 0 0;color:var(--muted);font-size:var(--text-xs);line-height:1.4}"
         ".strip .now{border-color:var(--ink);box-shadow:0 0 0 2px var(--lime)}.strip .now i{background:var(--lime);color:#141916}"
         ".strip .done i{background:var(--ink);color:var(--paper)}.strip .done{opacity:.7}"
         "@media(min-width:720px){.strip{grid-auto-flow:row;grid-template-columns:repeat(3,minmax(0,1fr));overflow:visible}}"
         "@media(prefers-reduced-motion:reduce){.strip li{transition:none}}"
         // Setup's practice: the five beats as a map the cube moves on, numbered
         // in the strip's own discs. The beat being done is outlined in lime as
         // the strip's current frame is; beats behind it fade.
         ".practice-beats{counter-reset:beat;display:grid;gap:var(--space-2);margin:var(--space-4) 0 0;padding:0;list-style:none}"
         ".practice-beats li{counter-increment:beat;display:grid;grid-template-columns:22px minmax(0,1fr);gap:0 var(--space-3);margin:0;padding:var(--space-3);border:1px solid var(--card-line);border-radius:18px;background:var(--surface);transition:border-color .2s,opacity .2s}"
         ".practice-beats li::before{content:counter(beat);grid-row:span 2;display:grid;place-items:center;width:22px;height:22px;border-radius:50%;background:var(--inset);color:var(--muted);font-size:var(--text-xs);font-weight:800}"
         ".practice-beats b{color:var(--ink);font-size:var(--text-sm)}.practice-beats .muted{font-size:var(--text-xs);line-height:1.4}"
         ".practice-beats .now{border-color:var(--ink);box-shadow:0 0 0 2px var(--lime)}.practice-beats .now::before{background:var(--lime);color:#141916}"
         ".practice-beats .done{opacity:.7}.practice-beats .done::before{background:var(--ink);color:var(--paper)}"
         "@media(prefers-reduced-motion:reduce){.practice-beats li{transition:none}}"
         ".show-on-cube{display:flex;flex-wrap:wrap;align-items:center;gap:var(--space-2);margin:var(--space-2) 0 0}.show-on-cube button{min-height:0;padding:var(--space-1) var(--space-3);font-size:var(--text-xs)}"
         // Practice's two ways to finish are forms (they post /setup/complete),
         // not cards: they stand in the page as the link and button they look like.
         ".practice-skip,.setup form.actions{margin:var(--space-3) 0;padding:0;border:0;border-radius:0;background:none;box-shadow:none}"
         ".practice-skip{color:var(--muted);font-size:var(--text-xs)}"
         ".setup form.actions>button{margin-top:0}"
         // Setup saved's address: the one line on that page worth keeping.
         ".setup-address{margin:var(--space-4) 0;padding:var(--card-pad);border:1px solid var(--card-line);border-radius:var(--radius);background:var(--card-bg);text-align:center}.setup-address b{display:block;font-size:var(--text-lg);overflow-wrap:anywhere}.setup-address .muted{display:block;font-size:var(--text-sm)}"
         ".practice-extra{display:flex;flex-wrap:wrap;align-items:center;gap:var(--space-2) var(--space-3);margin:var(--space-4) 0 0}"
         // Setup's two kinds of side. Two columns at every width, so the pair
         // reads as a comparison rather than as the first two of help's four.
         ".kinds-intro{margin:0}.screen-grid.kinds{grid-template-columns:repeat(2,minmax(0,1fr));gap:var(--space-3);max-width:480px;margin:var(--space-3) 0 var(--space-5)}.kinds .screen{padding:var(--space-3) var(--space-3) var(--space-4)}"
         // Setup's forms carry no card of their own. Their contents already
         // have one - side cards, choice rows, fields - and on a phone the
         // extra frame cost 40 px of every row, or boxed a lone button.
         // Scoped to setup: Settings keeps its cards and the corner chip.
         ".setup form{padding:0;border:0;background:none;box-shadow:none}.setup-sides .activity-card{padding:var(--space-6) var(--card-pad) var(--card-pad)}"
         ".side-head{display:flex;align-items:center;gap:var(--space-3);margin-bottom:var(--space-1)}"
         ".side-title{flex:1;min-width:0}.side-title h2{margin:0;font-size:var(--text-lg)}.side-title span{display:block;font-size:var(--text-xs);line-height:1.3}"
         ".side-switch{flex:none;margin:0;gap:var(--space-3);font-size:var(--text-sm)}"
         ".minutes-row{display:grid;grid-template-columns:repeat(2,minmax(0,1fr));gap:var(--space-3)}"
         // A timer has no minutes to set, so they give way to a line saying so.
         ".pomo-off{display:none;margin:var(--space-4) 0 0;font-size:var(--text-sm)}.activity-card:has(input[name^=pomo]:not(:checked)) .pomo-only{display:none}.activity-card:has(input[name^=pomo]:not(:checked)) .pomo-off{display:block}"
         // Setup's spacing, set once. Notes under a field or a group, the gap
         // above the step's button, and the boxes the steps stack, so no line
         // of text sits hard against the edge of the box above it.
         ".setup form p.muted,.setup .choice p.muted{margin:var(--space-3) 0 0}.setup form>button{margin-top:var(--space-6)}.setup form>button.link-button,.setup .cal-skip button,.setup .cal-step button,.setup .cal-redo button{margin-top:0}.setup .error{margin:0 0 var(--space-4)}"
         ".setup .grid{margin:var(--space-4) 0}.setup .actions{margin:var(--space-5) 0 0}.setup .cal-live{margin:0 0 var(--space-3)}.setup .cal-mirror{margin:var(--space-3) 0 var(--space-4)}"
         ".setup-h2{margin:var(--space-6) 0 var(--space-1);font-size:var(--text-lg)}.setup .choice{margin:var(--space-6) 0 0}.setup .choice legend{margin-bottom:var(--space-1);color:var(--ink);font-size:var(--text-lg);font-weight:800;letter-spacing:-.03em}"
         // Step 2's reminders. The figure and its caption share one card; the
         // reminders are the side cards' kin - a colour stripe, the switch top
         // right - standing upright, three across from 720 px. Switched off,
         // a card greys its icon and quietens its interval.
         ".rem-intro{display:grid;grid-template-columns:112px minmax(0,1fr);gap:var(--space-4);align-items:center;margin:var(--space-3) 0;padding:var(--card-pad)}"
         ".rem-intro svg{display:block;width:100%;height:auto;border-radius:50%;box-shadow:0 0 0 1px var(--line);font-family:inherit}.rem-intro p{margin:0;color:var(--muted);font-size:var(--text-sm);line-height:1.45}"
         ".reminders{display:grid;gap:var(--space-3)}.reminder-card{position:relative;margin:0;padding:var(--space-6) var(--card-pad) var(--card-pad);overflow:hidden}"
         ".reminder-card:before{content:'';position:absolute;left:0;right:0;top:0;height:7px;background:var(--side-accent,var(--mint))}"
         ".rem-icon{flex:none;width:38px;height:auto;transition:filter .2s,opacity .2s}"
         // A phone gets the side card's row - icon, name, switch - with the
         // interval under it; .rem-top dissolves into the grid to allow it.
         ".reminder-card{display:grid;grid-template-columns:38px minmax(0,1fr) auto;column-gap:var(--space-3);align-items:center}.rem-top{display:contents}"
         ".rem-icon{grid-column:1;grid-row:1/3}.reminder-card .side-switch{grid-column:3;grid-row:1/3}"
         ".reminder-card h2{grid-column:2;grid-row:1;align-self:end;margin:0 0 var(--space-1);font-size:var(--text-lg)}"
         ".setup form .reminder-card>p.muted{grid-column:2;grid-row:2;align-self:start;margin:0;font-size:var(--text-xs);line-height:1.35}"
         ".every{grid-column:1/-1;grid-row:3;display:flex;align-items:center;gap:var(--space-2);margin:0;padding-top:var(--space-4);color:var(--muted);font-size:var(--text-sm);font-weight:700;letter-spacing:0}.every input{flex:none;width:68px;min-height:42px;padding:var(--space-2);text-align:center;font-weight:800}"
         ".reminder-card:has(input[role=switch]:not(:checked)) .rem-icon{filter:grayscale(1);opacity:.45}.reminder-card:has(input[role=switch]:not(:checked)) .every{opacity:.55}"
         "@media(min-width:720px){.reminders{grid-template-columns:repeat(3,minmax(0,1fr))}.rem-intro{max-width:520px}"
         ".reminder-card{display:flex;flex-direction:column;align-items:stretch}.rem-top{display:flex;align-items:center;justify-content:space-between}"
         ".reminder-card h2{margin:var(--space-4) 0 var(--space-1)}.reminder-card h2,.setup form .reminder-card>p.muted{align-self:auto}.every{margin-top:auto;padding-top:var(--space-4)}}"
         "@media(prefers-reduced-motion:reduce){.rem-icon{transition:none}}.setup .cal-restart{margin:var(--space-4) 0 var(--space-2)}"
         // The setup sign-in page's cube: each wall lit in turn for two of
         // eight seconds, the glass naming its activity while it is. Negative
         // delays start the later walls mid-cycle, so the first frame already
         // has one lit.
         ".welcome{max-width:230px;margin:var(--space-1) auto var(--space-6)}.welcome svg{display:block;width:100%;height:auto;font-family:inherit}"
         // Smaller on the sign-in page, where it heads the PIN field rather
         // than a page of its own, so the field stays above a phone's fold.
         ".login .welcome{max-width:170px;margin-top:calc(-1 * var(--space-5));margin-bottom:var(--space-4)}"
         "@keyframes wl{0%,22%{opacity:1}28%,94%{opacity:.25}100%{opacity:1}}@keyframes wg{0%,22%{opacity:1}26%,96%{opacity:0}100%{opacity:1}}"
         ".wl{animation:wl 8s ease-in-out infinite both}.wg{opacity:0;animation:wg 8s ease-in-out infinite both}"
         ".wl1,.wg1{animation-delay:-6s}.wl2,.wg2{animation-delay:-4s}.wl3,.wg3{animation-delay:-2s}"
         "@media(prefers-reduced-motion:reduce){.wl,.wg{animation:none}.wg0{opacity:1}}"
         // Every setup step ends in one action, and on a phone it is the width
         // of the thumb's reach rather than of its label.
         "@media(max-width:719px){.setup form>button:not(.link-button),.setup .button{width:100%}}"
         // The four reminders, each on its own ground carrying its own icon -
         // the same pairing the glass shows, so the orange screen that arrives
         // mid-timer is one the owner has already seen here.
         ".life-row{display:grid;grid-template-columns:minmax(0,1fr);gap:var(--space-3);margin:var(--space-4) 0 0}"
         ".life-item{display:flex;align-items:center;gap:var(--space-4);margin:0;padding:var(--space-4) var(--space-4)}"
         ".life-item svg{flex:none;width:48px;height:auto}"
         ".life-item b{display:block;color:var(--ink);font-size:var(--text-base);font-weight:800;letter-spacing:-.02em;text-transform:none}"
         ".life-item span{color:var(--muted);font-size:var(--text-xs)}"
         ".help-tabs{display:grid;gap:var(--space-2);margin:var(--space-4) 0 0;padding:0;list-style:none}"
         ".help-tabs li{display:flex;align-items:center;gap:var(--space-3);padding:var(--space-3) var(--space-4);border:1px solid var(--card-line);border-radius:16px;background:var(--surface);font-size:var(--text-sm)}"
         ".help-tabs i{flex:none;display:grid;place-items:center;width:29px;height:29px;border-radius:50%;background:var(--inset);color:var(--muted);font-size:var(--text-sm);font-style:normal}"
         ".help-tabs b{flex:none;width:76px}"
         ".help-tabs span{color:var(--muted)}"
         // Work and break minutes are read only by the countdown. With Pomodoro
         // off they are inert, and two live-looking fields that nothing consults
         // are worse than no fields - so they leave rather than being explained
         // away. Hidden server-side from the stored setting, so the page is
         // right in its first paint and stays right with no script at all.
         "[hidden]{display:none!important}"
         // On a phone two screens across left 130 px for a caption, which no
         // three-line sentence fits. Each card becomes a row instead - the
         // figure beside its title and caption, as a gesture card is laid out.
         // Setup's pair of kinds keeps its side-by-side comparison.
         "@media(max-width:719px){.screen-grid:not(.kinds){grid-template-columns:minmax(0,1fr)}"
         ".screen-grid:not(.kinds) .screen{grid-row:auto;grid-template-rows:auto auto;grid-template-columns:96px minmax(0,1fr);column-gap:var(--space-4);align-items:center;text-align:left}"
         ".screen-grid:not(.kinds) .screen svg{grid-row:1/3;margin:0}"
         ".screen-grid:not(.kinds) .screen b{align-self:end}}"
         "@media(min-width:720px){main{padding:var(--space-7) var(--space-5) var(--space-7)}.live-focus main{padding-top:var(--space-5)}.grid{grid-template-columns:repeat(auto-fit,minmax(190px,1fr))}.metrics{grid-template-columns:repeat(4,minmax(0,1fr))}.hero-card .rhythm-dial{--dial:112px}.live-panel{--face:240px;gap:var(--space-6);min-height:322px}.donut-wrap{grid-template-columns:270px minmax(0,1fr);gap:var(--space-6)}.donut-wrap .chart-legend{display:grid;gap:var(--space-3)}.rhythm{grid-template-columns:repeat(4,minmax(0,1fr))}.side-grid{grid-template-columns:repeat(2,minmax(0,1fr))}.help-grid{grid-template-columns:repeat(2,minmax(0,1fr))}.gesture{grid-template-columns:118px minmax(0,1fr);padding:var(--space-4) var(--space-5) var(--space-4) var(--space-4);gap:var(--space-4)}.gesture svg{width:118px}.cube-wrap{grid-template-columns:250px minmax(0,1fr);gap:var(--space-6)}.life-row,.help-tabs,.reminders{grid-template-columns:repeat(2,minmax(0,1fr))}.side-grid .side-5 .preset-row{display:grid;grid-template-columns:repeat(4,minmax(0,1fr));gap:var(--space-4)}.side-grid .side-5 .preset-row label{margin-top:0}footer{padding:0 var(--space-5) var(--space-6)}}"
         // The side grid stays two across however wide the window. Four cards
         // in three columns left side 4 alone on a row of its own with side 5
         // spanning beneath it, so the four sides read as three plus a stray.
         // Four screens across only once a card is wide enough to hold its
         // caption in three lines; between 720 and 1100 they are two across.
         "@media(min-width:1100px){.screen-grid{grid-template-columns:repeat(4,minmax(0,1fr))}.help-grid{grid-template-columns:repeat(3,minmax(0,1fr))}}"
         // Between the phone bar and a window wide enough for six labelled
         // tabs beside the brand, the tabs tighten rather than wrap.
         "@media(min-width:720px) and (max-width:900px){.topbar nav a{padding:var(--space-2) var(--space-2);gap:var(--space-1)}}"
         // At 320 px, the width WCAG 1.4.10 reflows to, two tiles across leave
         // each 137 px: the labels take three lines and "155 / 15 m" puts its
         // unit on a line of its own. One across reads as a list instead.
         "@media(max-width:359px){.metrics{grid-template-columns:1fr}}"
         "@media(max-width:719px){.live-panel{--face:min(15rem,64vw);grid-template-columns:1fr;justify-items:center;gap:var(--space-5);text-align:center}.live-panel .live-say{order:2}.live-panel .live-face{order:1}.live-panel:after{right:-104px;top:-124px}.topbar{height:56px;padding:var(--space-3) var(--space-4)}"
         // Each column is its word and an equal share of what is left, not a
         // sixth of the bar. Six equal sixths of a 320 px bar are 45 px and
         // "Settings" is 52, so it broke to "Setting/s" and "Histor/y",
         // and at 390 the selected Settings tab sat tight on its word. The
         // six words need about 240 of the 290 px a 320 px bar holds, so
         // sharing the rest keeps every word whole with room in its pill.
         // No gap between tabs: only one pill is ever lit on a phone, and
         // the 20 px goes into the columns. The columns grow evenly toward
         // their words, so a word breaks only when the bar cannot hold all
         // six - under 300 px, or a much larger text size - and anywhere
         // stays for that: with break-word the label, a flex item, refuses
         // to shrink below its word and is drawn over its neighbour instead.
         ".topbar nav{position:fixed;z-index:20;left:10px;right:10px;bottom:calc(10px + env(safe-area-inset-bottom));display:grid;grid-template-columns:repeat(6,minmax(0,auto));gap:0;padding:var(--space-1);border-radius:20px;box-shadow:0 18px 50px rgba(0,0,0,.28);backdrop-filter:blur(14px)}.topbar nav a{min-width:0;flex-direction:column;gap:var(--space-1);padding:var(--space-2) 0;border-radius:15px;letter-spacing:-.01em;text-align:center;overflow-wrap:anywhere}"
         ".nav-icon{font-size:var(--text-lg)}.hero-card{min-height:190px}.hero-card .rhythm-dial{align-self:start}.table-wrap{border:0;background:transparent;overflow:visible}table,tbody{display:block}thead,th{display:none}tr{display:grid;margin:0 0 var(--space-3);padding:var(--space-4);border:1px solid var(--card-line);border-radius:18px;background:var(--surface)}td{display:flex;justify-content:space-between;gap:var(--space-4);padding:var(--space-2) 0;border:0;text-align:right;font-weight:700}td:before{content:attr(data-label);color:var(--muted);font-size:var(--text-xs);font-weight:700;letter-spacing:.08em;text-transform:uppercase;text-align:left}.chart-head{flex-direction:column}.chart-scroll{overflow-x:auto;-webkit-overflow-scrolling:touch}.chart-scroll .chart-svg{min-width:580px}.rhythm-dial{--dial:min(5.5rem,28vw)}.timer-row{grid-template-columns:auto minmax(0,1fr) auto;row-gap:var(--space-1)}.timer-when{grid-area:1/1}.timer-what{grid-area:1/2}.timer-row b{grid-area:1/3}.timer-badge{grid-area:2/2/auto/4;justify-self:start;white-space:normal}.chart-table table{display:table;width:100%}.chart-table tbody{display:table-row-group}.chart-table tfoot{display:table-footer-group}.chart-table thead{display:table-header-group}.chart-table tr{display:table-row;margin:0;padding:0;border:0;border-radius:0;background:transparent}.chart-table th,.chart-table td{display:table-cell;padding:var(--space-2) var(--space-2);text-align:right;border-bottom:1px solid #2b322d;font-weight:750}.chart-table td:before{content:none}.chart-table th:first-child,.chart-table td:first-child{text-align:left}.actions .button{flex:1}form button{width:100%}h2{margin:var(--space-6) 0 var(--space-3)}}"
         // Paper (A16). Whatever page is printed loses the bar, the footer and
         // its buttons; the printable week is built to need nothing else. A
         // card holding only a table turns to paper with a rule round it,
         // rather than a block of solid black. A chart stays an ink card on
         // paper too, for DESIGN.md 4b's reason - lime and mint bars have no
         // edge on white - so colours print as drawn, and no card is split
         // across a page.
         "@media print{.topbar,footer,.no-print,.screen-dim{display:none!important}"
         "html,body{background:#fff}main{padding:0;max-width:none}"
         ".chart-card{break-inside:avoid;box-shadow:none}"
         // Scoped under body so check_theme.py, which reads rules without
         // their media query, does not pair these with the screen's ink fill.
         "body .paper-table{background:#fff;color:#141916;border:1px solid #c9ccc5}"
         "body .paper-table th{color:inherit}body .paper-table td{border-bottom-color:#d9dbd5}"
         ".chart-table>div,.chart-table[style]{overflow:visible!important}"
         "*{-webkit-print-color-adjust:exact;print-color-adjust:exact}}"
    ;

// ---------------------------------------------------------------------------
// The page shell
// ---------------------------------------------------------------------------
// Split into a head and a foot so sendPage() can put the body on the wire
// between them without ever holding the finished document in memory.
String Connectivity::pageHead(const String& title, const String& bodyClass) {
  String html;
  // Without the stylesheet the shell is about 3.4 KB, two thirds of it the tab
  // bar and most of that its six drawn marks. Reserved with room for a long
  // title, so the assembly below does not realloc.
  html.reserve(4096);
  // lang is not decoration: without it a screen reader pronounces this British
  // English copy with whatever voice the reader defaults to, which turns
  // "Pomodoro", "minutes" and the activity names into noise.
  // The appearance is a stored setting, not a browser preference, so the page
  // arrives already in it: the attribute is on the element and the palette is
  // resolved before first paint. Nothing flashes and no script is needed.
  // Except the printable week (A16), which is drawn for paper.
  // The appearance the cube is in, which under Follow the time is the hour's
  // (AppController::updateAppearance()), so the web app follows the cube.
  const bool dark = config_ && themeIsDark() && bodyClass != "paper";
  html = "<!doctype html><html lang='en'";
  if (dark) html += " data-theme='dark'";
  html += "><head><meta charset='utf-8'>"
          // viewport-fit=cover, so the safe-area insets the sheet clears the
          // phone's tab bar by are real numbers rather than zero: a home-screen
          // app otherwise draws its fixed bar over the home indicator.
          "<meta name='viewport' content='width=device-width,initial-scale=1,viewport-fit=cover'>"
          "<meta name='theme-color' content='";
  // The browser's own chrome around the page - the address bar on a phone, the
  // tab strip on a desktop - reads this. Left at paper it framed a dark page in
  // a light band.
  html += dark ? "#141916" : "#f3f1eb";
  html += "'><title>";
  html += htmlEscape(title);
  html += " · Pomocube</title>";
  // The sheet's own hash is in the URL, so a firmware whose sheet has changed
  // asks for a different file and no browser can pair a new page with an old stylesheet.
  // Nothing else has to expire it, which is what lets the response be immutable
  // rather than revalidated - a revalidation is still a request, and requests
  // are the scarce thing on a server that accepts one connection at a time.
  html += "<link rel='stylesheet' href='/style.css?v=";
  html += stylesheetKey();
  html += "'>";
  // The mark, and the manifest that lets a phone keep the dashboard on its home
  // screen as an app rather than a blank tile (D2). All fixed and in flash.
  // The manifest and the PNG icons carry the firmware version in their URLs,
  // as the sheet carries its hash: they are cached for good, and an update
  // asks for new ones. iOS reads none of the manifest's icons, only the
  // apple-touch-icon, and opens the page without the browser's bar only when
  // asked to by the apple- meta.
  html += "<link rel='icon' href='/icon.svg' type='image/svg+xml'>"
          "<link rel='manifest' href='/app.webmanifest?v=";
  html += POMO_FIRMWARE_VERSION;
  html += "'><link rel='apple-touch-icon' href='/icon-180.png?v=";
  html += POMO_FIRMWARE_VERSION;
  html += "'><meta name='apple-mobile-web-app-capable' content='yes'>"
          "<meta name='mobile-web-app-capable' content='yes'>"
          "<meta name='apple-mobile-web-app-title' content='Pomocube'>";
  // One colour per side, everywhere (DESIGN.md 4) - declared here rather than
  // inlined at each use because HistoryStore renders the session rows and timer
  // lists without ever seeing the configuration. It names a side; the palette
  // the page carries resolves what that side is.
  //
  // These four stay on the page rather than moving into the sheet with the rest
  // of the palette: they are the owner's settings, they change without the
  // firmware changing, and an immutable file is precisely the wrong place for
  // anything that can move under it.
  // A cube that has never reached NTP - no home Wi-Fi yet, a campus network it
  // cannot join, a phone hotspot that was off - has no date, so it hides the
  // day's figures and stamps history with zero. Any browser that opens a page
  // has a clock, so it offers it once; the cube accepts only while it has none
  // of its own, and the page reloads into the figures it can now show.
  //
  // Offered again on every page while only browsers have set the clock, so a
  // later browser can correct the first one; the cube ignores a difference
  // under two minutes, and stops asking once a time server has answered.
  if (clockSource_ != ClockSource::Network) {
    html += "<script>fetch('/clock',{method:'POST',body:new URLSearchParams("
            "{t:Math.floor(Date.now()/1000)})}).then(function(r){"
            "if(r.status===204)location.reload();}).catch(function(){});</script>";
  }
  html += "<style>:root{--s1:";
  html += colourHex(config_->data().activities[0].colour);
  html += ";--s2:";
  html += colourHex(config_->data().activities[1].colour);
  html += ";--s3:";
  html += colourHex(config_->data().activities[2].colour);
  html += ";--s4:";
  html += colourHex(config_->data().activities[3].colour);
  html += "}</style></head><body";
  // Declared on the element rather than added by script, so a page that dims
  // itself is dimmed in its first paint rather than flashing at full strength.
  if (bodyClass.length()) {
    html += " class='";
    html += bodyClass;
    html += "'";
  }
  html += ">";
  if (authenticated() && config_->isSetupComplete()) html += navigation(server_.uri());
  return html;
}

String Connectivity::pageFoot() {
  String html;
  html.reserve(96);
  // The name and the version, and nothing else. It used to carry a privacy
  // line and a "read at" stamp; the first said on every page what setup
  // already says once, and the second was a timestamp in a footer nobody
  // reads - the live panel and the history's own dates are where staleness
  // shows.
  html = "<footer>Pomocube &nbsp;·&nbsp; v";
  html += POMO_FIRMWARE_VERSION;
  html += "</footer></body></html>";
  return html;
}

// Head, body and foot go out as three writes with the length declared up front,
// so the largest allocation a page makes is whatever its body already was. The
// export handlers have streamed this way from the start; this is the same
// method applied to the pages, which needed it more.
void Connectivity::sendPage(int code, const String& title, const String& body,
                            const String& bodyClass) {
  const String head = pageHead(title, bodyClass);
  const String foot = pageFoot();
  server_.setContentLength(head.length() + body.length() + foot.length());
  server_.send(code, "text/html", "");
  server_.sendContent(head);
  server_.sendContent(body);
  server_.sendContent(foot);
}

void Connectivity::sendSplitPage(int code, const String& title,
                                 const String& headBody,
                                 const String& tailBody) {
  const String head = pageHead(title);
  const String foot = pageFoot();
  server_.setContentLength(head.length() + headBody.length() +
                           tailBody.length() + foot.length());
  server_.send(code, "text/html", "");
  server_.sendContent(head);
  server_.sendContent(headBody);
  server_.sendContent(tailBody);
  server_.sendContent(foot);
}

void Connectivity::sendSplitPage(int code, const String& title,
                                 const String& first, const String& second,
                                 const String& third) {
  const String head = pageHead(title);
  const String foot = pageFoot();
  server_.setContentLength(head.length() + first.length() + second.length() +
                           third.length() + foot.length());
  server_.send(code, "text/html", "");
  server_.sendContent(head);
  server_.sendContent(first);
  server_.sendContent(second);
  server_.sendContent(third);
  server_.sendContent(foot);
}

void Connectivity::sendFlashTailPage(int code, const String& title,
                                     const String& body, PGM_P flashTail) {
  const String head = pageHead(title);
  const String foot = pageFoot();
  server_.setContentLength(head.length() + body.length() + strlen_P(flashTail) +
                           foot.length());
  server_.send(code, "text/html", "");
  server_.sendContent(head);
  server_.sendContent(body);
  server_.sendContent_P(flashTail);
  server_.sendContent(foot);
}

// The one mark (DESIGN.md: an ink disc carrying a lime ring open at the top,
// haloed in translucent lime), drawn rather than loaded.
static const char ICON_SVG[] PROGMEM =
    "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 64 64'>"
    "<circle cx='32' cy='32' r='31' fill='#dfff72' fill-opacity='.35'/>"
    "<circle cx='32' cy='32' r='27' fill='#141916'/>"
    "<path d='M24.5 14.6A19 19 0 1 0 39.5 14.6' fill='none' stroke='#dfff72' "
    "stroke-width='6' stroke-linecap='round'/></svg>";


// Both unauthenticated for the stylesheet's reason: they carry no owner data,
// and the sign-in page asks for them before there is a session.
void Connectivity::handleIcon() {
  server_.sendHeader("Cache-Control", "public, max-age=604800");
  server_.send_P(200, "image/svg+xml", ICON_SVG);
}

// A day rather than the icon's week: a figure redrawn in a new firmware should
// reach the owner soon, and these URLs carry no version to break the cache.
void Connectivity::sendFlashSvg(PGM_P svg) {
  server_.sendHeader("Cache-Control", "public, max-age=86400");
  server_.send_P(200, "image/svg+xml", svg);
}

// D2. Unauthenticated, for the icon's reason, and cached as the sheet is: the
// URL every page names carries the firmware version, so the copy a phone
// keeps can never outlive the firmware that served it. Built per request
// because the icons' URLs carry the version too; it is half a kilobyte.
// No service worker and no offline page: every page needs the cube.
void Connectivity::handleWebManifest() {
  if (versionedNotModified()) return;
  String json;
  json.reserve(640);
  json += "{\"id\":\"/\",\"name\":\"Pomocube\",\"short_name\":\"Pomocube\","
          "\"description\":\"Your focus, in view.\",\"start_url\":\"/\","
          "\"scope\":\"/\",\"display\":\"standalone\","
          "\"background_color\":\"#f3f1eb\",\"theme_color\":\"#141916\","
          "\"icons\":[{\"src\":\"/icon.svg\",\"sizes\":\"any\","
          "\"type\":\"image/svg+xml\",\"purpose\":\"any\"}";
  static const char* const PNGS[][2] = {{"192", "any"}, {"512", "any"}, {"512", "maskable"}};
  for (const auto& icon : PNGS) {
    json += ",{\"src\":\"/icon-";
    json += icon[0];
    json += ".png?v=";
    json += POMO_FIRMWARE_VERSION;
    json += "\",\"sizes\":\"";
    json += icon[0];
    json += 'x';
    json += icon[0];
    json += "\",\"type\":\"image/png\",\"purpose\":\"";
    json += icon[1];
    json += "\"}";
  }
  json += "]}";
  server_.send(200, "application/manifest+json", json);
}

// The ETag is the firmware version, so a browser revalidating a manifest or an
// icon after an update is sent the new one, and before it is told 304. Sets
// the caching headers on the way past when the full body is wanted.
bool Connectivity::versionedNotModified() {
  String tag = "\"";
  tag += POMO_FIRMWARE_VERSION;
  tag += '"';
  if (server_.header("If-None-Match") == tag) {
    server_.send(304);
    return true;
  }
  server_.sendHeader("Cache-Control", "public, max-age=31536000, immutable");
  server_.sendHeader("ETag", tag);
  return false;
}

// The home-screen icons (scripts/appicons.py), by pointer out of flash.
void Connectivity::handleAppIcon(uint16_t size) {
  const uint8_t* data = size == 180 ? APP_ICON_180 : size == 192 ? APP_ICON_192 : APP_ICON_512;
  const size_t length = size == 180   ? sizeof(APP_ICON_180)
                        : size == 192 ? sizeof(APP_ICON_192)
                                      : sizeof(APP_ICON_512);
  if (versionedNotModified()) return;
  server_.setContentLength(length);
  server_.send(200, "image/png", "");
  server_.sendContent(reinterpret_cast<const char*>(data), length);
}

// The sheet's key, from its own bytes rather than the firmware version: see
// fnv1a32(). Hashed once, on the first page, and kept - the sheet is in flash
// and cannot change under a running firmware.
const char* Connectivity::stylesheetKey() {
  static char key[9] = "";
  if (key[0] == 0) {
    snprintf(key, sizeof(key), "%08lx",
             static_cast<unsigned long>(fnv1a32(STYLESHEET, sizeof(STYLESHEET) - 1)));
  }
  return key;
}

void Connectivity::handleStylesheet() {
  // Deliberately unauthenticated. It carries no owner data - the side colours
  // are on the page, not in here - and the sign-in screen needs it before there
  // is a session to check.
  const String tag = String("\"") + stylesheetKey() + "\"";
  if (server_.header("If-None-Match") == tag) {
    server_.send(304, "text/css", "");
    return;
  }
  server_.sendHeader("Cache-Control", "public, max-age=31536000, immutable");
  server_.sendHeader("ETag", tag);
  server_.setContentLength(sizeof(STYLESHEET) - 1);
  server_.send(200, "text/css", "");
  // By pointer, out of flash. sendContent(const String&) would copy the whole
  // sheet onto the heap in order to send it, which is the allocation this
  // change exists to remove.
  server_.sendContent(STYLESHEET, sizeof(STYLESHEET) - 1);
}

// The marks' sprite, sent exactly as MarkSprite.h stores it: gzipped, with the
// encoding declared, so the cube never inflates 250 KB of SVG to send it and
// the browser does the work. Every browser this site supports accepts gzip, so
// Accept-Encoding is not consulted; an <img> that somehow could not would show
// the alt text, and every mark has its name beside it. Unauthenticated for the
// stylesheet's reason - fixed art, no owner data - and immutable for the same
// reason too: the key in the URL is the bytes' own hash, so a firmware with new
// drawings asks for a new file.
void Connectivity::handleMarkSprite() {
  const String tag = String("\"") + MARK_SPRITE_KEY + "\"";
  if (server_.header("If-None-Match") == tag) {
    server_.send(304, "image/svg+xml", "");
    return;
  }
  server_.sendHeader("Cache-Control", "public, max-age=31536000, immutable");
  server_.sendHeader("ETag", tag);
  server_.sendHeader("Content-Encoding", "gzip");
  server_.setContentLength(sizeof(MARK_SPRITE_GZ));
  server_.send(200, "image/svg+xml", "");
  // By pointer, out of flash, as the stylesheet is: no heap copy of 45 KB.
  server_.sendContent(reinterpret_cast<const char*>(MARK_SPRITE_GZ),
                      sizeof(MARK_SPRITE_GZ));
}

// One mark from the sprite, by its SVG <view>. Every <img> on a page names the
// same URL, so the sprite is fetched once however many marks are shown. alt is
// empty because the name is always written beside it (DESIGN.md "Marks": art
// never carries meaning alone). The next mark is the same drawing dimmed, as on
// the glass, by the class rather than a second image.
String Connectivity::markImage(uint8_t spriteIndex, bool next, uint16_t px) {
  String html;
  html.reserve(96);
  html += "<img class='mark-art";
  if (next) html += " mark-next";
  html += "' src='/marks.svg?v=";
  html += MARK_SPRITE_KEY;
  html += '#';
  html += MARK_SPRITE_IDS[spriteIndex < MARK_SPRITE_COUNT ? spriteIndex : 0];
  html += "' width='";
  html += px;
  html += "' height='";
  html += px;
  html += "' alt='' decoding='async'>";
  return html;
}

// What is left to the next mark, in words the web has room for
// (markDistanceWebText): the count grouped, and the Pomodoros given the noun
// the glass has to leave off. Empty once a ladder is complete.
String Connectivity::markDistance(bool hours, const MarkTally& marks) const {
  char text[40];
  if (!markDistanceWebText(hours, marks.workSeconds, marks.pomodoros, text,
                           sizeof(text))) {
    return String();
  }
  return String(text);
}

// The shelf: both ladders in full, on an ink card because the art is lit on
// dark (DESIGN.md 4b and "Marks"). Earned marks in colour with the day each was
// crossed; the next mark dimmed, with what is left; the marks after it dimmed
// further, with their names and thresholds, so the whole climb is in view. The
// glass stops at the next mark because it shows one at a time; a shelf is for
// seeing the ladder, and the owner chose to see all of it.
//
// It is a <details>, closed unless asked for (?marks=open, which Today's and
// Help's links carry), because the shelf is taller than every chart above it
// and most visits to History are for the charts. Closed, the summary still
// answers the question a glance asks - where each ladder stands - with the
// latest mark on each, or the next where none is earned yet. No script: the
// browser opens and closes it.
String Connectivity::marksShelfHtml(const HistoryStore::FocusSummary& summary,
                                    bool open) const {
  const MarkTally& m = summary.marks;
  String html;
  html.reserve(7168);
  html += "<section class='chart-card marks-card' id='marks'><details class='marks-case'";
  if (open) html += " open";
  html += "><summary><div class='marks-intro'>"
          "<p class='eyebrow'>What the hours have built</p><h2>Marks</h2>"
          "<p class='chart-sub'>Tracked work earns a crystal at each milestone, and "
          "completed Pomodoros build a cairn a stone at a time. They are read from "
          "your history, so a timer you remove is taken out of them too.</p>"
          "</div><div class='marks-latest'>";
  // Where each ladder stands. An earned mark wears a solid ring - the target
  // met, DESIGN.md 6 - and a ladder with nothing earned shows its first mark
  // dimmed inside a ring filling towards it, as Today does.
  for (uint8_t ladder = 0; ladder < 2; ++ladder) {
    const bool hours = ladder == 0;
    const uint8_t earned =
        hours ? hourMarksEarned(m.workSeconds) : pomodoroMarksEarned(m.pomodoros);
    const bool any = earned > 0;
    const uint8_t index = any ? static_cast<uint8_t>(earned - 1) : 0;
    const uint16_t fill =
        any ? 360u : markProgressPermille(hours, m.workSeconds, m.pomodoros) * 360u / 1000u;
    html += "<div class='medal";
    if (!any) html += " medal-next";
    html += "' style='--fill:";
    html += fill;
    html += "'><span class='medal-disc'>";
    html += markImage(static_cast<uint8_t>(hours ? index : HOUR_MARK_COUNT + index),
                      !any, 56);
    html += "</span><span class='medal-text'><small>";
    html += hours ? (any ? "Latest crystal" : "First crystal")
                  : (any ? "Latest cairn" : "First cairn");
    html += "</small><b>";
    html += hours ? HOUR_MARK_NAMES[index] : POMODORO_MARK_NAMES[index];
    html += "</b><span>";
    if (any) {
      const int64_t when = hours ? m.hourAt[index] : m.pomodoroAt[index];
      html += when > 0 ? dateTextAt(static_cast<time_t>(when), DateStyle::Long)
                       : String("Date unknown");
    } else {
      html += markDistance(hours, m);
    }
    html += "</span></span></div>";
  }
  html += "<span class='marks-toggle' aria-hidden='true'></span></div></summary>"
          "<div class='marks-body'>";
  for (uint8_t ladder = 0; ladder < 2; ++ladder) {
    const bool hours = ladder == 0;
    const uint8_t count = hours ? HOUR_MARK_COUNT : POMODORO_MARK_COUNT;
    const uint8_t earned =
        hours ? hourMarksEarned(m.workSeconds) : pomodoroMarksEarned(m.pomodoros);
    html += "<h3 class='shelf-title'>";
    html += hours ? "Hours of tracked work" : "Completed Pomodoros";
    html += "<b>";
    char total[24];
    groupThousands(hours ? m.workSeconds / 3600u : m.pomodoros, total, sizeof(total));
    html += total;
    if (hours) html += " h";
    html += "</b></h3><ol class='shelf'>";
    for (uint8_t i = 0; i < count; ++i) {
      const uint32_t threshold = hours ? HOUR_MARK_HOURS[i] : POMODORO_MARK_COUNTS[i];
      char grouped[16];
      groupThousands(threshold, grouped, sizeof(grouped));
      String at = grouped;
      at += hours ? " hours" : " Pomodoros";
      const uint8_t sprite = static_cast<uint8_t>(hours ? i : HOUR_MARK_COUNT + i);
      const char* name = hours ? HOUR_MARK_NAMES[i] : POMODORO_MARK_NAMES[i];
      // --i staggers the places in as the case opens, left to right.
      html += "<li style='--i:";
      html += i;
      if (i == earned) {
        html += ";--fill:";
        html += markProgressPermille(hours, m.workSeconds, m.pomodoros) * 360u / 1000u;
      }
      html += "'";
      if (i == earned) html += " class='shelf-next'";
      else if (i > earned) html += " class='shelf-later'";
      else html += " class='shelf-earned'";
      html += "><span class='shelf-art'>";
      html += markImage(sprite, i >= earned, 96);
      html += "</span><b>";
      html += name;
      html += "</b><span>";
      html += at;
      html += "</span>";
      if (i < earned) {
        const int64_t when = hours ? m.hourAt[i] : m.pomodoroAt[i];
        html += "<span>";
        // An undated mark was crossed before the clock was ever set, or in
        // history trimmed before totals were carried: earned, with no day to
        // name rather than an invented one - the glass's wording.
        html += when > 0 ? dateTextAt(static_cast<time_t>(when), DateStyle::Long)
                         : String("Date unknown");
        html += "</span>";
      } else if (i == earned) {
        html += "<span>";
        html += markDistance(hours, m);
        html += "</span>";
      }
      html += "</li>";
    }
    html += "</ol>";
  }
  if (summary.marksPartial) {
    html += "<p class='chart-sub'>The cube trimmed its oldest records before it "
            "began carrying totals forward, so these count from the oldest record "
            "it still holds.</p>";
  }
  html += "</div></details></section>";
  return html;
}

// Today's view of the marks: the next one on each ladder, inside a ring that
// fills across the step being climbed (markProgressPermille) - the ring the
// day's targets beside it already use for progress towards a target. In the
// text colour rather than an accent, because an accent there would read as a
// fifth side. A complete ladder shows its last mark in colour, full.
String Connectivity::marksNextHtml(const HistoryStore::FocusSummary& summary) const {
  const MarkTally& m = summary.marks;
  String html;
  html.reserve(1792);
  html += "<h2>Next marks</h2><div class='rhythm marks-next'>";
  for (uint8_t ladder = 0; ladder < 2; ++ladder) {
    const bool hours = ladder == 0;
    const uint8_t count = hours ? HOUR_MARK_COUNT : POMODORO_MARK_COUNT;
    const uint8_t earned =
        hours ? hourMarksEarned(m.workSeconds) : pomodoroMarksEarned(m.pomodoros);
    const bool complete = earned >= count;
    const uint8_t index = complete ? static_cast<uint8_t>(count - 1) : earned;
    const uint16_t permille = markProgressPermille(hours, m.workSeconds, m.pomodoros);
    const uint32_t percent = permille / 10u;
    const char* name = hours ? HOUR_MARK_NAMES[index] : POMODORO_MARK_NAMES[index];
    html += "<article class='rhythm-card'><div class='rhythm-dial mark-dial' style='--fill:";
    html += permille * 360u / 1000u;
    html += "' role='progressbar' aria-valuemin='0' aria-valuemax='100' aria-valuenow='";
    html += percent;
    html += "' aria-label='";
    html += hours ? "Towards the next hour mark" : "Towards the next Pomodoro mark";
    html += "'>";
    html += markImage(static_cast<uint8_t>(hours ? index : HOUR_MARK_COUNT + index),
                      !complete, 64);
    html += "</div><b>";
    html += hours ? "Hours" : "Pomodoros";
    html += "</b><span class='rhythm-name'>";
    html += name;
    html += "</span><span class='rhythm-figure'>";
    if (complete) {
      html += hours ? "Every hour mark earned" : "Every Pomodoro mark earned";
    } else {
      html += markDistance(hours, m);
    }
    html += "</span></article>";
  }
  html += "</div><p class='muted'><a href='/history?marks=open#marks'>All your marks &rarr;</a></p>";
  return html;
}

// The stored RGB565 as the 24-bit hex CSS and <input type=color> both expect.
// CoreLogic owns the conversion so the cube and the browser cannot disagree
// about what a colour is, and so the round trip is covered by the host tests.
String Connectivity::colourHex(uint16_t colour) {
  char output[8];
  snprintf(output, sizeof(output), "#%06lX",
           static_cast<unsigned long>(rgb565ToHex24(colour)));
  return String(output);
}

// A reminder's icon for the web: the scene the glass draws (LifeArt.h, from
// scripts/lifeart.py), as defs and shapes for a 100-unit box that the caller
// sets in its own <svg> at whatever transform it needs. The template's colours
// are shade-level tokens, filled through lifeArtShade() from the reminder's
// ground exactly as the glass fills them, so the browser shows the colours the
// glass shows - the owner's colour for the manual reminder included - and its
// ids carry an @ replaced by tag and the kind, so several icons on one page
// keep their gradients apart.
//
// Streamed into out a run at a time, the way pages are built (CLAUDE.md): the
// template sits in flash and only the finished fragment is ever in the heap.
void Connectivity::appendLifeArt(String& out, uint8_t kind, uint16_t ground,
                                 char tag) {
  if (kind >= LIFE_SUPPORT_ART_COUNT) return;
  char prefix[5] = {'l', tag, static_cast<char>('0' + kind), '-', '\0'};
  char run[65];
  size_t used = 0;
  auto flush = [&]() {
    run[used] = '\0';
    out += run;
    used = 0;
  };
  for (const char* s = LIFE_SUPPORT_ART[kind].svg;; ++s) {
    const char ch = static_cast<char>(pgm_read_byte(s));
    if (ch == '\0') break;
    if (ch == '~') {
      flush();
      const char level = static_cast<char>(pgm_read_byte(s + 1));
      if (level == '\0') break;
      ++s;
      out += colourHex(level == 'g' ? ground
                                    : lifeArtShade(static_cast<uint8_t>(level - '0'),
                                                   ground, T_PAPER));
    } else if (ch == '@') {
      flush();
      out += prefix;
    } else {
      run[used++] = ch;
      if (used == sizeof(run) - 1) flush();
    }
  }
  flush();
}

String Connectivity::htmlEscape(const String& text) {
  String output;
  output.reserve(text.length() + 8);
  for (size_t i = 0; i < text.length(); ++i) {
    switch (text[i]) {
      case '&': output += "&amp;"; break;
      case '<': output += "&lt;"; break;
      case '>': output += "&gt;"; break;
      case '"': output += "&quot;"; break;
      case '\'': output += "&#39;"; break;
      default: output += text[i];
    }
  }
  return output;
}

String Connectivity::timezoneField(const String& label, const char* current,
                                   bool suggest) {
  const String saved = current ? current : "";
  bool matched = false;
  String options;
  options.reserve(suggest ? 6400 : 3600);
  for (const TimezoneChoice& choice : TIMEZONE_CHOICES) {
    const bool selected = saved == choice.posix;
    matched = matched || selected;
    options += "<option value='";
    options += htmlEscape(choice.posix);
    options += "'";
    if (selected) options += " selected";
    // What the setup script matches the browser against: its zone name, and
    // failing that its January and July offsets against this entry's two.
    if (suggest) {
      const ZoneOffsets offsets = posixZoneOffsets(choice.posix);
      options += " data-iana='";
      options += choice.iana;
      options += "' data-o='";
      options += String(offsets.standardEast);
      options += ",";
      options += String(offsets.daylightEast);
      options += "'";
    }
    options += ">";
    options += htmlEscape(choice.label);
    options += "</option>";
  }
  options += "<option value='";
  options += CUSTOM_TIMEZONE_VALUE;
  options += "'";
  if (!matched) options += " selected";
  options += ">Custom POSIX time zone…</option>";

  // The custom input keeps whatever is stored, so a hand-written rule survives
  // a round trip through the form untouched.
  String field = "<label>";
  field += htmlEscape(label);
  field += "<select id='timezone-choice' name='timezone'>";
  field += options;
  field += "</select></label>";
  if (suggest) field += "<p class='muted' id='timezone-hint' hidden></p>";
  field += "<div id='timezone-custom'";
  if (matched) field += " hidden";
  field += "><label>POSIX time zone string<input id='timezone-posix' "
           "maxlength='64' name='customTimezone' autocomplete='off' value='";
  field += htmlEscape(saved);
  field += "'></label></div>"
           "<p class='muted'>The clock changes for daylight saving on its "
           "own.</p>"
           "<script>(function(){const list=document.getElementById('timezone-choice');"
           "const wrap=document.getElementById('timezone-custom');"
           "const posix=document.getElementById('timezone-posix');"
           "function sync(){const isCustom=list.value==='";
  field += CUSTOM_TIMEZONE_VALUE;
  field += "';wrap.hidden=!isCustom;posix.required=isCustom;}"
           "list.addEventListener('change',sync);";
  if (suggest) {
    // The cube cannot know where it is; the browser beside it usually can.
    // Its zone name first, then its offsets in January and July, since a zone
    // the table does not name may still keep the same clock as one it does.
    // Silent if neither matches: the factory choice stands and the hint says
    // nothing it cannot back up.
    field += "try{const zone=Intl.DateTimeFormat().resolvedOptions().timeZone||'';"
             "const y=new Date().getFullYear();"
             "const a=-new Date(y,0,1).getTimezoneOffset(),b=-new Date(y,6,1).getTimezoneOffset();"
             "const lo=Math.min(a,b),hi=Math.max(a,b);"
             "const opts=Array.from(list.options);"
             "let pick=opts.find(function(o){return o.dataset.iana&&o.dataset.iana.split(' ').indexOf(zone)>=0;});"
             "let how='this browser\u2019s time zone ('+zone+')';"
             "if(!pick){pick=opts.find(function(o){if(!o.dataset.o)return false;"
             "const p=o.dataset.o.split(',').map(Number);"
             "return Math.min(p[0],p[1])===lo&&Math.max(p[0],p[1])===hi;});"
             "how='this browser\u2019s clock';}"
             "if(pick){list.value=pick.value;const hint=document.getElementById('timezone-hint');"
             "hint.textContent='Chosen from '+how+'. Change it if the cube lives somewhere else.';"
             "hint.hidden=false;}}catch(e){}";
  }
  field += "sync();})();</script>";
  return field;
}

String Connectivity::timezoneFromForm(WebServer& server) {
  String timezone = server.arg("timezone");
  if (timezone == CUSTOM_TIMEZONE_VALUE) timezone = server.arg("customTimezone");
  timezone.trim();
  return timezone;
}

long Connectivity::boundedArg(WebServer& server, const String& name,
                              long fallback, long minimum, long maximum) {
  if (!server.hasArg(name)) return fallback;
  const String value = server.arg(name);
  if (value.length() == 0) return fallback;
  char* end = nullptr;
  const long parsed = strtol(value.c_str(), &end, 10);
  if (!end || *end != '\0') return fallback;
  return constrain(parsed, minimum, maximum);
}

// A side's colour as the browser will paint it. Side 5 is the break base and
// carries no activity colour of its own, so a break takes mint - the recovery
// register the whole product uses for one (DESIGN.md 3).
String Connectivity::sideAccent(uint8_t side) const {
  if (side >= 1 && side <= 4) return colourHex(config_->data().activities[side - 1].colour);
  return colourHex(T_ACCENT_BREAK);
}
