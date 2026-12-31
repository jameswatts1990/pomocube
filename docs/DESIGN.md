# DESIGN.md

The design principles for the Pomocube. The cube, the on-device
dashboard, and the browser installer are one product; this file is the record of
what makes them agree, which is exactly what was missing when they drifted apart.

Tagline: **Make focus feel tangible.**

## The through-line

Focus is a physical act here. You turn the cube; the timer starts. Nothing on
screen should feel busier than that gesture. Every design decision is measured
against three things: is it calm, is it legible on a 240 px circle at arm's
length, and does it read the same on the glass as it does in the browser.

## Principles

### 1. One palette, declared once

`ESP32_S3_Pomodoro/Theme.h` holds the RGB565 conversion of the CSS custom
properties the two web surfaces declare. Neither surface introduces a colour the
other does not have. RGB565 cannot encode every 24-bit value, so each constant is
the nearest encodable colour and the hex comment beside it names the intent.

| Token | CSS | Role |
| --- | --- | --- |
| paper | `#f3f1eb` | ground of the calm screens |
| surface | `#fbfaf6` | raised card, hairline button |
| ink | `#141916` | text on paper; ground of the focused screens |
| muted / muted-ink | `#525952` / `#aeb6af` | secondary text |
| hairline / track | `#dedfd8` / `#e4e5df` | borders, unfilled ring |
| apricot, lilac, coral, lime | `#ffce94` `#d8d0ff` `#ff826d` `#dfff72` | side accents, the defaults for sides 1 to 4 |
| mint | `#c9efe1` | breaks: the recovery register, and no side's default |
| danger fill / danger ink | `#ffe3df` / `#8d281e` | the warning register: refusals, and any button whose consequence has to be read before it is pressed |
| life support | `#b54500` `#0055ff` `#007942` `#9400ff` | four deep grounds, and the only ones in the palette: a whole-glass fill carrying paper text, at the top of a reminder's pulse (§20) |

The dark appearance adds two values and reuses the rest. It needs no new
accents, no second danger fill and no light-on-dark variant of anything the ink
screens already had, because those screens were always in the palette:

| Token | CSS | Role |
| --- | --- | --- |
| ink surface | `#212821` | raised card on ink - the hairline pill's fill, the browser's cards and fields |
| danger ink on ink | `#ff9e8c` | a refusal set as TEXT on a dark ground. `#8d281e` is the danger register's text-on-fill value and measures 1.3:1 against ink; this is the light end of the same register at 8.9:1, rather than coral, which is a side accent and would say "activity" on the one line that means "that did not work" |

Both are exactly encodable in RGB565, so the panel and the browser receive the
same colour rather than the nearest one either way - which is what
`scripts/check_theme.py` measures.

Muted is the product's caption colour — every unit, footnote and helper line is
set in it — so it carries a contrast floor the accents do not: at least 4.5:1
against paper, against all four accent fills, and against the `#f0efe9` inset.
The original `#6f756f` cleared none of those (3.86:1 on paper, 4.37:1 on lilac),
which is why the token is darker than the rest of the palette's vintage.

The two halves of that row are not interchangeable. The ink panels — the hero
card, the live panel, the chart card, the gesture and cube cards on Help — are
ink in both appearances, so they restate `--muted` as `--muted-ink` for their
own subtree. Before they did, a caption class shared with the paper cards
carried light `--muted` onto ink at 2.5:1, which is how the line under
*Focused today* went faint in the light theme only. `scripts/check_theme.py`
now measures every text role on paper, surface, the accent fills and each ink
panel in both appearances, and fails anything under 4.5:1 for body text or
3:1 for large text; the table it prints is the record.

### 1a. One scale for space and type

Space, type and corners are chosen from a scale, not typed as values. The sheet
had drifted to 26 different margins, paddings and gaps, 25 font sizes and nine
radii, and the drift showed: two cards side by side started their text on
different lines because one was padded 18 px and the other 20, and nobody had
decided that. A scale makes the difference between two values a decision.

| Token | Steps |
| --- | --- |
| `--space-1` to `--space-7` | 4, 8, 12, 16, 24, 32, 48 px |
| `--text-xs`, `-sm`, `-base`, `-lg`, `-xl`, `-2xl`, `-3xl`, `-4xl` | 13, 14, 15, 17, 20, 24, 32, 48 px, written in rem |
| `--radius-sm`, `--radius-field`, `--radius`, `--radius-pill` | 8, 14, 24, 999 px |
| `--card-pad` | 24 px, and 20 px under 720 px |

Space runs on a 4 px base and stops being linear after 16, because past there a
4 px difference is not visible and two neighbouring steps would only read as a
mistake. 16 px is `--stack`, the gap below every box (§2d), which keeps its name
as an alias of `--space-4`.

Type is in rem so that a reader's browser text size still reaches it; padding
and radii stay in px, because they are geometry and should not grow with the
text inside them. 13 px is the floor. The small tracked uppercase labels — table
headers, eyebrows, status pills — were at 10 px, below every platform's minimum,
and uppercase at that size loses the word shapes that make it readable. Body
copy is 15 px, the body's own size, so `--text-base` changes nothing.

The radii are four roles rather than four sizes: a small mark, a field, a card,
and a pill. 14 px is already what a field and a tab in the bar (§2e) are drawn
at; the steps in between are the drift the scale removes.

The glass uses the same spacing steps as `T_SPACE_1` to `T_SPACE_7` in
`Theme.h`, for the gaps between a pill's edge and its label and between rows.
Its type is the five generated faces of §8 and is not on this scale: the panel's
sizes are chosen against a 240 px circle, not a reading distance.

`--card-pad` is the one inset of every boxed surface: a card, a fold's summary
and body, the hero card and the live panel, a question group, the sign-in form,
a rhythm dial, a session, a chart. They used to be padded 18, 20, 22, 26 and
40 px by kind, so two boxes side by side started their text on different lines
and nobody had chosen which. A card with a colour stripe across its top takes
`--space-6` above its text instead, so the text clears the stripe by about the
inset. The phone's 20 px is the one value off the spacing steps, and it is a
token for that reason: 16 left a card's text tight against its edge at 390 px,
and 24 cost a sixth of the line.

Both web surfaces declare the whole scale, and every margin, padding, gap and
font size in them is written as a step: `var(--space-*)` and `var(--text-*)`
rather than the pixels they stand for. Moving the sheets onto it took each value
to the nearest step, rounding a tie up, because the one complaint the old values
earned was that they were tight. Three kinds of value stay outside it on
purpose: clamp() display type, which is fluid with the window; sizes in `em`,
which follow a parent that is on the scale; and fractions of the live face,
which are part of a drawing (§2a). A chevron's nudge is a transform, not a
margin, since it is optical alignment, not space between things. Radii and the
sizes of drawn things are geometry and are not yet held to the scale.
`scripts/check_tokens.py` enforces this in CI.

### 2. Grounds follow the website's structure, never invert it

The site is a paper page carrying one ink hero card for the number that matters
most. On the cube, the running timer and the completion screen *are* that hero
card and sit on ink. Standby, onboarding, the menu, break selection, and
calibration are the page and sit on paper. Focus is the dark screen; everything
else is light.

The completion screen pulses (§11) with the backlight, not the paint: its ground
is exactly `T_INK` throughout. It is the same hero card, lit up, not a third
ground.

A **paused** timer is still that hero card, so both paused screens are ink and
both are drawn by `renderTimer()` — the tap pause and the movement pause alike.
They carry the activity name, the figure frozen where it stopped, and the ring
held at the point it reached; only the row under the digits differs, and it
differs by what can honestly be pressed:

| the cube is | the row says | the row offers |
|---|---|---|
| tap-paused on its own side | Paused | **Resume** · **End** |
| in the hand, or on its own side | Paused | **Keep** · **End** |
| tap-paused, resting on a side that can be started | *Start Writing?* | **Start** · **End** |
| in the hand, under *Only when I press Start*, on a side that can be started | *Start Writing?* | **Start** · **End** |
| resting on a side switched off | That side is off | **Keep** · **End** |
| back on its own side past the resume window | Away over 5 min | **New timer** |

A running timer turned to another side shows neither paused row (1.9). For
the first 1.5 s in the hand (`TURN_GRACE_MS`) the glass keeps the running
face, frozen and without its grabbers, and the landing goes straight to the
new side's count - the provisional screen in that side's name and colour,
*Starting*, *in 3*, *Tap to cancel* - so a turn is one screen between two
timers. The count's ring fills over the switch wait rather than the
provisional threshold when the owner has set a longer one.

Inside the ring a pair of pills has 156 px, which is why the danger answer is
**End** rather than **End timer**: the longer label fitted only by running into
its own end caps. The row sits at 134, 12 px under the digits (§6), and the
pills at 152, 32 px tall. Under larger text (§8) the pills drop to 158 and
28 px and each is as wide as its 12 pt label needs; **Resume** keeps its 9 pt
label there, because beside **End** the row has 152 px and the pair would need
166.

The away line gives the resume window in figures - *Away over 5 min*, *Away
over 45 sec*, whole minutes rounded down - and under larger text drops the
*over*. Written out, *Away over seven minutes* needed 201 px at 9 pt where the
row has 190, and every wording ran off the glass at 12 pt.

`renderMoving()` keeps the paper ground and is now only the empty face — the
cube with nothing to lose, waiting to be told what to track. A screen with a
timer on it is never paper.

The question is set in Meta rather than Body. An activity name is the owner's
own words and up to 24 characters of them; at Body, *Start Deep work?* is
already trimmed. The **Start** pill carries the emphasis instead, which is the
pairing the away prompt has always used. The name is fitted against what is left
after the fixed words, never the finished sentence — `fitted()` cuts from the
end, and trimming the sentence would eat the question mark that makes it one.

### 2a. A running timer is the same hero card in the browser

The dashboard's live element is not a status line. While a timer has digits on
it, the page leads with the cube's own face: the ink hero card again, at the
scale of the "Focused today" card, carrying a 240 px circle drawn to the
geometry in `Theme.h` — the activity-coloured ring from `T_RING_OUTER` and
`T_RING_INNER`, the name above the digits, the kind below them, starting at
twelve and running clockwise. Same ring, same colour, same `MM:SS` that steps
down a size past an hour. Glance at either surface and read the same thing.

Around it the screen dims: one veil across the window that both darkens and
blurs, with the panel and the navigation lifted through it. A veil rather than
opacity on the page — fading a section that holds an ink card on a paper ground
drags the two together until the card is a flat grey slab, while a veil darkens
both and leaves the relation between them intact.

**The veil is numbered above the content, not among it.** Several cards lift a
figure over their own decorative disc with `z-index: 1` — the headline "focused
today" number, its day ring, a rhythm percentage over its dial. A veil at `z-index: 1`
merely ties with those, and a tie goes to document order, which the veil loses:
the biggest number on the page stayed lit while everything around it dimmed.
So the veil sits at 30 and its two exceptions at 31, and a card that lifts
something internally gives itself `isolation: isolate` so that lift is settled
inside the card where it belongs rather than in the page's root. Nothing on this
page needs to sit between the history and the veil, so a figure a later card
introduces is behind glass by construction.

Most of the depth comes from the blur, and it has to. The darkness has a
ceiling this palette cannot pass: the panel's ground is `T_INK`, and it is a
hero card only because the page around it is paper (§2). Take the page far
enough down and it arrives at the panel's own value, both dark, nothing lifted
— at 66% on its own the panel had already stopped winning. The blur has no
such ceiling, because the panel is never blurred. So the veil sits at 60% ink
over a 12 px blur — 46% over 7 px left the history close enough to read past —
and the panel holds its place so near the ceiling by its edge rather than its
ground: while the page is dimmed it carries a brighter hairline and a wider
glow in the running side's colour, so it reads as lit from within rather than
as one more dark shape. The history is plainly there and plainly not the
subject.

**The figures behind the veil still count.** Each tile and ring under the
panel is its closed records plus the timer and session still open, stepped
once a second in the browser, so nothing on the page waits for a timer to end
before it moves. The Pomodoro tally is the one exception: a Pomodoro under way
is neither completed nor stopped early yet.

**Hover is not a way out of it.** It was, once, and it was wrong: a pointer
rests somewhere on the page nearly all the time, so the state existed and then
mostly did not, and crossing the window flickered the whole page. What replaces
it is intent. Scrolling ramps the veil away as the panel leaves the top of the
window — quantised to eighths, because re-rasterising a full-viewport blur every
frame is the one thing on this page that could stutter — and it comes back on
scrolling up, so it is a position and not a one-way switch. Keyboard focus
clears it outright. `prefers-contrast: more` and
`prefers-reduced-transparency: reduce` mean it is never drawn at all. And it
never traps anything: the veil takes no pointer events, so a link beneath it is
still a link.

The veil carries no transition, deliberately. Chrome will not recompute a
transitioned property whose value comes through `var()` on an unregistered
custom property, so declaring one freezes the veil at full strength while the
scroll ramp runs to zero underneath it — measured, and not something the page
shows you is wrong. Nothing is lost by its absence: the ramp follows a scroll
position, which wants to track the finger rather than ease behind it.

Three things keep the panel honest. It appears only when there are digits to
show — an idle cube, or a session whose timer has not started, keeps the
one-line strip, because a large empty circle asserting a timer is worse than a
sentence. Its digits step once a second locally, the way the glass steps its
own, so it is a clock and not a figure that lurches every poll. And if the cube
stops answering, the tick stops with it and the face greys: a clock still
counting on a dead connection is precisely the fiction the live element exists
to prevent.

The greying eases over 600 ms in opacity, so losing the cube reads as a
connection going away and not as a repaint gone wrong; the desaturation lands
as a step, because a transitioned filter is what stalls a phone. A poll that
finds the cube on another side swaps the panel whole, and the new panel arrives
over 200 ms. That fade is on the panel alone, never on `#dash-top`, which also
holds the veil: fading an ancestor of a backdrop filter breaks the blur.

The one thing the browser cannot match is the typeface. Nunito is a generated
GFXfont on the device and there is no webfont to load (§18), so the panel sets
the digits in the site's rounded stack at the ratio that puts them at the width
the 24 pt face occupies on the glass: `MM:SS` is four digits at 28 px and a
colon at 12 px on a 240 px circle, which is 52% of the diameter.

When the panel leads the page it sits up under the navigation, with `main`'s
top padding cut to `--space-5` (`--space-4` on a phone), and the page title
keeps `--space-6` below it. It used to be the other way round - about 120 px
above the panel and 20 px between it and the title - so the largest gap on the
page sat over its most important element and the title read as the panel's
caption. Throughout the site, the space above a heading is at least twice the
space below it.

**The panel's controls are the glass's, in the browser.** Under the battery
chip, **Pause** (or **Resume**, in its place while paused) and **End session**
are small pills on the ink: a translucent white fill with a hairline, white
text, 44 px tall to be touched (§7), never the accent pills of the forms,
which would outshout the timer they sit under. The cube's answer is one line
beneath them in white, or in the coral `#ff9e8c` that clears 4.5:1 on ink for
a refusal - never a banner, because the page has not changed, only the glass
(§16). On a phone they centre under the circle like everything else on the
panel. Start is not among them: on this product a side starts when it is set
down.

### 2b. Dark moves the calm ground and nothing else

The owner may set the cube and the dashboard to a dark appearance. It is one
setting, stored on the device (`DeviceConfig::ext.appearanceMode`), offered as
**Appearance** in the device menu and as **Dark appearance** in the browser's
settings. A new cube starts dark. The stored mode also has *Follow the time*,
which has no control yet and is drawn dark until it does.

It is also the one setting in this product that arrives with a convention
already attached, so it uses it: **a sun for light and a moon for dark**, on
both surfaces. In the browser the pair rides the knob of a switch — one mark at
a time, the one the cube is currently in, so the knob's position and its mark
say the same thing and neither has to be read against the other. On the glass
the same pair sits beside the word on the menu entry's value line.

Two rules keep that from becoming decoration. The mark is **the value, not the
control**: on the device it is a readout on a line that also carries the word
(§14), and a message standing in that row — *Not saved* — takes no mark, because
a sun beside it would be answering a question nobody asked. And the mark is
**drawn, not set**: the panel's faces are latin and digits, and an emoji sun
renders as a different picture on every platform, including colour ones that
ignore the ink they are meant to be in. So it is geometry on the glass and
inline SVG in the browser, both inheriting the ink around them.

The geometry is in `Theme.h` and was chosen at the panel's real pixel grid
rather than by proportion, because the panel does not anti-alias and the
arithmetic does not predict what survives that. Both candidates and both
arrangements were drawn at 240 px and judged before one was picked: at r=9 the
rays close up against the core and the sun reads as a fuzzy disc; with four rays
instead of eight it reads as a dot with nubs; and the mark hung off the left of
an independently centred word reads as a bullet adrift in the margin rather
than as a value with a mark on it. The ray endpoints are rounded rather than
truncated — the one place in this codebase that departs from `drawRing()` — as a
diagonal ray reaching 7.78 px on each axis truncates to 7 and pulls four of the
eight rays a whole pixel in, turning the sun into a plus.

What it moves is the CALM ground. The paper screens go to `T_INK` - the value
the timer has always used - and the focused screens are left exactly as they
were. Dark is therefore not an inversion of the product but the rest of the
cube arriving at the ground the timer already had, and the one screen an owner
looks at most is the one screen the setting cannot change.

What it must not move is anything dark by STRUCTURE rather than by preference.
By §2 the site is a paper page carrying one ink hero card, and the cube's
running timer is that card; take the page down to the card's own value and
nothing is lifted. So the hero card, the browser's live panel and the veil that
dims the page behind a running timer keep their fixed dark ground on both
appearances. In the CSS this is the difference between `--ink`, which is "text
on the current ground" and swaps, and `--ink-ground`, which does not. The veil
is the sharpest case: painted in `--ink` it would have become a *white* wash
over a dark page.

The accents do not move either, by §3 and §4 - an accent fill is a light value
carrying ink text on either ground, so the four side colours, the break presets
and the danger pill are the same on both. The consequence is that an
accent-filled element cannot inherit its text from a page that does move, which
is why the dashboard's accent metric cards restate the paper ink and muted
values on themselves.

None of this reaches the renderer as a case. Every style that needs to know
what it is drawing on already asks that of the painted ground rather than of the
state - `ground_ == T_INK` - so a calm ground of `T_INK` hands the pills, the
ring track and the pill borders their ink treatment with nothing further said.
The host test asserts that the dark calm ground and `T_GROUND_FOCUS` are the
same value, because the day they diverge is the day every pill on every calm
screen silently reverts to a white fill with white text.

### 2c. The bottom of a card is the card's own padding

A card's four sides are its own padding and nothing else contributes. Text never
finishes flush against the edge, and it never sits further off it than the
padding says — so two cards side by side end at the same place whatever they
happen to be made of.

What breaks this is not a missing padding but a surviving margin. Between
siblings a bottom margin is doing work and collapses to the larger of the pair;
at the tail of a card there is no sibling below it, only the padding, and the
margin pushes the card open past it. Left alone that margin is whatever the last
element happened to carry — the browser's own `1em` under a `<p>`, 7 px under a
`label`, 12 px on a nested form, 14 px on a grid, 18 px on a step — so cards
that were otherwise identical ended at 26, 27, 32, 34, 35 and 38 px against a
top of 20.

So the on-device sheet zeroes the bottom margin of a card's last child once,
rather than per card, and the browser installer holds the same line by giving
`.note` no bottom margin and trimming the step list's last row. Two cases need
saying: a page's own `<script>` is `display:none` and still a last child, so the
element the owner sees at the bottom is the one before it; and a margin inside a
grid cell does not collapse, so a card whose tail is a grid row has to lose the
margin on every cell rather than only the last. Both are handled in the sheet
and commented there.

The top follows the same rule. A card's first child loses its top margin, so a
section that opens on its heading starts at the padding rather than 32 px
further down, which is where every Settings card used to begin.

A bare text node at the bottom of a card is the one case a rule cannot reach,
which is why the card's padding has to be the whole of the space — the empty
states and the disclosure summaries are read that way and are correct as they
stand.

### 2d. One gap below every box, and room to use a wide window

Cards carry their own 12 px margin. The boxes that are not cards — an empty
state, a table, a list of sessions, a grid of tiles, Help's question groups —
used to carry none, so a button that followed one sat flush against it. Every
such box now keeps one `--stack` (16 px) beneath it and an action row keeps it
above, so nothing is spaced per element.

Content runs to 1320 px rather than 1040, which on a desktop browser had the
app filling half the window. The extra width goes to the grids, which reflow
to three columns above 1100 px - except the side cards and reminder cards,
which stay two across, because four cards in three columns left the fourth on
a row of its own. Prose standing on the page keeps a 75-character measure
however wide the window is; prose inside a card fills the card, since a note
held to 75 characters under a full-width field left half the card empty.

A page opens on its title. The small tracked label that used to sit above
every title restated the tab the reader had just pressed, so it went; setup
keeps its step counter, which is information, and sign-in keeps the name.

A side card's header is one row: the numbered chip, *Side N*, and where the
face sits. The chip used to float in the top corner over 54 px of padding held
open for it. Rare errands - History's export, import and delete, and Device's
Wi-Fi, automation, security and signed-in browsers - are folded cards
(`details.fold`) that open on their own when the owner has just used one, a
link names one by its id, or the storage banner is asking for an export.
Settings is folds throughout, Appearance first: each summary carries a second,
muted line saying how the group is set now (`foldStart()`), so a page of closed
folds still answers the question it is opened to ask. Inside a fold nothing is
a card: forms drop their frame, and Settings' reminders are rows ruled apart
with a dot of their colour rather than four accent-barred cards. A code sample
- a JSON body, an address - stands in its own `.prompt` block and may break
anywhere, because it is one unbroken token and ran off a phone's width inline. Help's question groups pack in
two CSS columns rather than a grid, so a short group does not leave a gap
beside a long one. Setup stays at 860 px, because a form read top to bottom does
not get easier for being wide.

On a phone the footer alone clears the fixed nav; main used to as well, and the
page ended in two nav-heights of nothing. The clearance is the bar's height and
offset, `--space-4` of air, and `env(safe-area-inset-bottom)`; the bar itself
sits above that inset, and the page is drawn with `viewport-fit=cover` so the
inset is measured at all. Without it, a home-screen app drew the bar over the
home indicator and the last line of the page under the bar.

### 2e. One navigation bar, on every width

The phone's floating tab bar is the desktop's too: the same ink bar in both
themes, beside the brand rather than fixed to the foot. The selected tab is a
rounded rectangle whose radius is the bar's less its padding and border, so it
nests inside the bar instead of meeting its edge as a circle. Because the bar is
always ink, the selected tab is always paper on ink — as a theme variable it
drew dark ink on the dark bar in the light theme.

On a phone each tab is as wide as its word plus an equal share of what is
left, with no gap between tabs. Six equal sixths of a 320 px bar are 45 px and
*Settings* needs 52, so it broke to *Setting / s* and *History* to *Histor / y*,
and at 390 the selected *Settings* sat tight against its pill. The six words
need about 240 of the 290 px a 320 px bar holds, so sharing the rest keeps every
word whole with room in its pill; a word breaks only when the bar truly cannot
hold all six, under about 300 px.

Every tab's mark is drawn, and the six are one set: a 24-unit grid, a
2.25-unit stroke with round caps and joins, in `currentColor`, the pen set once
in the sheet's `.glyph` rule. Each has a closed outline and holds one part back
at 45% - a track, a frame, the pins - with the cube's faces filled at 40% and
15%, so the marks have depth while staying the one colour the tab's ink sets.
Drawn a quarter larger than the label's em, the stroke lands at the bold
label's weight: 1.5 px on a desktop, 2 px on a phone.

- **Today** is the glass's ring with a run under way.
- **History** is a chart in a frame, because the page leads with one. The arrow
  it once had read as "opens elsewhere".
- **Sides** is the cube, its top face lit.
- **Device** is the board inside it. The cube front-on - a rounded square
  holding a round glass - is truer, but at this size it reads as a camera.
- **Settings** is a gear.
- **Help** is a question mark in a circle: the other five name a place, and
  this one a question.

They were typed glyphs - a hollow circle, a boxed square, a dot, a bare
question mark - beside two drawn ones, each in its own font's weight and on its
own baseline, so the bar read as six unrelated symbols. A typed glyph can also
be promoted to an emoji, as phones did with U+2699, drawing a shaded coloured
cog. Help's *This app* list draws the same six, so the legend shows the marks
the owner taps.

### 3. The accents are fills, not text on paper

Lime, lilac, coral, and mint sit within a few percent of paper's luminance, so as
text on `#f3f1eb` they are close to invisible on this panel and no weight rescues
them. On paper an accent may fill a pill, a chip, or the ring while text stays
ink or muted. On ink the same accent may carry text, because there it is the
light value. Break is always mint — the site's recovery register — and no side
ships in it (§4).

The one switch that fills with an accent is setup's Pomodoro switch on the side
cards: a lime track with the ink knob on it, because a side being a Pomodoro is
the brand's own idea. Every other switch marks its state with the knob alone.

### 4. One colour per side, everywhere

A side's configured colour drives the ring on the glass, its card accent in the
configuration form, and its row on the dashboard. Side 3 is the same colour in
your hand and in your browser. The four accents are the shipped defaults; a
colour the owner chose is never overwritten.

Side 1 once shipped mint, which made a default cube's first side and its
breaks one colour (A8). It ships apricot, the fifth light value: ΔE 40 or more
from each of the others, 12:1 under ink, exactly encodable. `scripts/check_theme.py` holds each side
accent's CSS value to its Theme.h constant, so a default changed on one surface
and not the other fails there.

A side colour has a floor: `ConfigStore::validate()` lifts it towards paper
until ink clears 4.5:1 on it (`readableAccentRgb565()`), because it is the
running name's colour on ink and the fill under ink text everywhere else. The
four shipped accents already clear it, which Theme.h asserts.

### 4a. Identity is never carried by colour alone

The standby status mark is the glass's case of this rule: the Wi-Fi fan - a dot
and two arcs, 15 by 11 px on row 26 - in the text colour online, with the arcs
the signal does not earn in the track colour; offline, both arcs in the track
colour and a small cross in the danger text where the dot was (A1; a dot and an
open ring before 1.2.1). A stroke through the whole fan was tried and, at this
size, merged with the arcs. The lit
arcs follow `wifiSignalBars()` in `CoreLogic.h`: -60 dBm and better lights all
three, -72 two, anything weaker one, with 4 dB of hysteresis so the calm face
does not flicker between two levels. Boot errors take the danger text too, not coral, which measured
2.2:1 on paper (A10).

The four accents are chosen for their place on a paper page, not for telling
four marks apart in one figure: they sit within a few percent of each other's
luminance, mint and lilac separate by ΔE 10 to normal vision, and the owner may
set any two sides to colours closer still. So wherever sides are compared —
the history charts above all — the colour is the *second* channel. Every series
is named in a legend with its figure, every mark carries a native SVG tooltip,
and every chart is backed by a table of the numbers it drew. Adjacent marks are
separated by a 2 px gap in the ground rather than by a stroke, which would add
ink that is not data.

A series is a side under one name. When a side has been renamed, its earlier
name is its own series in the same accent at half opacity, labelled "(earlier
name)" in the legend, the tooltip and the table - so the side still reads as one
family, the rename as a change within it, and the lightness is never the only
cue.

Break is mint, and an owner may give a side mint or something close to it, so
the break segment is hatched — which survives greyscale, print, and a reader who
cannot separate the two hues at all. No side ships in mint any more (§4), but
the hatch does not rely on that.

### 4b. A chart mark needs a dark ground

An accent as a chart mark measures 1.0:1 against paper for lime and 1.1:1 for
mint — a bar with no edge. On ink all four clear 3:1. So the history charts are
ink cards, which is the move the hero card and the live panel already make for
the same reason: an accent is a light value and needs a dark ground (§3). The
type on them stays in the text tokens; a mark beside a word carries the
identity, never the word itself.

Paper does not change this. In print, a card that holds only a table turns
white with a hairline rule, so a page is not a block of toner. A chart card
stays ink and prints its colours exactly (`print-color-adjust: exact`), because
the bars still need the ground.

### 5. One mark

An ink disc carrying a lime ring whose top segment is open, haloed by translucent
lime. Installer hero, login, dashboard topbar — the same shape at three sizes.
There is no second mark.

The focus lock wears the same mark as a padlock, and it is the one place that
does: the disc and its open ring are the lock's body, read as the dial of a
combination lock, with an ink shackle over the top inside the same halo
(`scripts/focuslockicons.py`). The shackle is the lock's state - seated while
sites are held back, lifted with one leg out while the lock only watches - so
the toolbar button says whether at a glance and its badge says how long. The
halo goes round the shackle a third thinner than round the disc, or at 16 px
it fills the opening under the arch and the lock closes into a blob; and it
stays at the web mark's .5 rather than the app icon's .35, because a toolbar
may be dark and the halo is what keeps an ink shackle visible there.

The web app shows the padlock, shut, wherever it talks about the focus lock
and nowhere else: heading the Focus link page, on the focus link tip cards on
Today and Device, beside Help's Focus link heading, and in the /focus figure
of the browser's add-on list. Seeing it there first, the owner recognises the
toolbar button once the add-on is installed. Its disc and shackle take
`--brand-disc`, as the topbar mark's disc does, so it lifts off the dark
ground. The same generator writes it into `LockMark.h`, so the pages and the
toolbar cannot drift apart.

### 6. Designed for a circle, not cropped to one

Only the inscribed circle of the 240x240 panel is visible, and the hardware drops
whatever falls outside it without warning. So:

- An outer progress ring, the activity name near the top, the large timer dead
  centre, minimal controls inside the safe radius.
- Safe radii are `T_SAFE_R_PLAIN` (112) plain, `T_SAFE_R_RING` (100) when the
  ring is drawn. `safeHalfWidth()` gives the chord available at a row.
- No rectangular layouts reaching into the corners.
- `python scripts/check_layout.py` after moving anything on screen.

Fitting is the floor, not the rule. A line that fits with a pixel to spare
still reads as clipped when it runs against the ring, and a caption pressed
against the digits reads as part of them. So `check_layout.py` holds two
minimum gaps as well, both `T_SPACE_3` (12 px):

| gap | measured from | to |
|---|---|---|
| text to ring | the farthest corner of the line's ink | `T_RING_INNER` (106) |
| anything to the digits | the edge of any line or pill | the timer or clock digits on the same screen |

The running face's rows moved to meet them: the kind eyebrow, *Tap to pause*
and *hold for menu* went from 148, 172 and 188 to 136, 156 and 172 - at the
old rows the gesture hint came within 7 px of the ring - and the paused face's
line, which carries the hand-over count (*Writing in 3*), went from 128 to 134,
6 px under the digits to 12. The timer-ended face, the face view's figure and
two eyebrows moved for the same rule. The gap to the digits is checked within
one render function, which is one screen; the script reads both of a
ternary's rows, so the countdown's step-down to the title face is measured too.

A filling ring means progress towards a target, and a solid one means the target
was reached — so a timer with no target may not draw one. This is why the
dashboard's daily targets are rings rather than bars: the rule already exists,
the glass already draws it, and a `<progress>` element directly under the live
face was the one place the site said progress in the browser's idiom instead of
the product's. The hero card's ring is the same dial on ink: today's work
against the sum of the enabled sides' targets. It replaced a lime-to-mint orb
that measured nothing, on the page where every other ring is a target filling,
and goes when there is no clock or no target for it to fill. An open-ended timer
orbits a short arc instead, one turn a minute. The ring it used to fill swept a
full circle every hour, which at 59 minutes was indistinguishable from the solid
ring the completion and ended screens use to say "finished": the same mark for
"still running" and "done".

### 7. Touch targets come from what was drawn

`drawPill()` records the rectangle it painted and hit testing runs against those
rectangles. There are no separate coordinate thresholds to drift out of step with
a layout change. A rectangle answers at least `HIT_SLOP_PX` (12 px) beyond what
it draws, and on a short axis as far as it takes to make `MIN_TARGET_PX` (68 px,
9 mm at 7.5 px/mm): `targetSlop()` and `inTarget()` in CoreLogic.h, host-tested.
So the shallowest pill (28 px) is a 68 px target, not 52, without being drawn
any larger - the circle has no rows to give a taller pill. 9 mm is where touch
guidance settles for a target pressed without looking; the 52 px it replaces was
about 7 mm, a fingertip with no room for a tremor (A6). Grown targets overlap,
and where they do the press goes to the nearer drawn rectangle.

The menu's Close pill is the exception, and only downwards. It sits inside the
ring's middle, above the entry's name, and the middle gives way to it; it
reaches up into the wedges' undershoot short of the drawn band, where a press
meant for it would otherwise only select End session. Downwards it reaches only
`HIT_SLOP_PX`, stopping short of the name, because the name is part of the
middle and a finger may aim at it meaning to press the entry. The help figures
draw the pills, never the targets, so they still match the glass rectangle for
rectangle.

A press is acknowledged at once: the pill under it is redrawn in its opposite
register (filled to hairline, hairline or accent to filled) and blitted before
the lift. The cube has no sound and no vibration, so without it a press looked
exactly like a press that missed.

Larger text (§8) moves pills, and the targets move with them: the rectangle a
press is tested against is the one `drawPill()` painted, in whichever size, so
no threshold has to be kept in step with the setting.

Every pill keeps a third of its height clear on each side of its label.
`check_layout.py` fails a pill that does not. The old rule allowed 4 px, which
put the first and last letters on the curve of the end caps: every pixel was
inside the pill and the label still read as overflowing it. Rotation lives in the panel's MADCTL, so hit testing applies the
*inverse* rotation — verified by a host test that composes both directions to the
identity.

A tap is dispatched only against a frame that has reached the glass. Turning the
panel changes where a touch lands immediately, but the picture already drawn
keeps its old angle until the next flush, so a turn or a state change requests a
repaint and the tap sampled before it lands is dropped. A control can never be
activated from a picture the owner did not see. A screen must also offer a
control only on the condition it acts on: one drawn under a weaker test than the
handler applies is painted and inert, which reads exactly like broken hardware.

### 8. One rounded voice in type

The device is set in Nunito, the closest open equivalent to the `ui-rounded`
stack the web surfaces request. Five generated faces, roughly 12 KB of flash:

| Face | Role |
| --- | --- |
| 24 pt bold, digits and colon only | the clock and timers |
| 18 pt bold | state titles |
| 12 pt bold | headings, primary actions |
| 9 pt bold | eyebrows and pill labels |
| 9 pt regular | metadata and status |

A 12-hour clock is the one time those two roles meet on a line. The digits stay
in the 24 pt face and *am* or *pm* is set beside them in the 9 pt bold face, on
the same baseline, 4 px after the last digit (`T_CLOCK_SUFFIX_GAP`), the pair
centred as one group. The marker stays out of the 24 pt face because adding
four letters to that face would cost flash on every glyph for something read
once a glance and never needing size: the hour is what is read across the desk,
and whether it is morning is rarely in doubt. Lowercase, without stops, as the
help page and the CSV write it. The hour is not padded on a 12-hour clock
(*9:05 am*) and always is on a 24-hour one (*09:05*), so the line narrows by a
digit at one o'clock and widens again at ten; that is once an hour, not the
once a second section 9 is about. `scripts/check_layout.py` measures *12:59 pm*
on every row a clock is drawn. A date in either order uses the same
characters, so *Wed 30 Sep* and *Wed Sep 30* fit the same rows.

Headers are generated with `scripts/fontconvert.py` and checked with
`scripts/verify_gfxfont.py`; a generated header is never hand-edited.

**Larger text** (Settings, off by default) moves metadata and pill labels from
the 9 pt faces to the 12 pt one, and sets the running timer's name in the body
face at 54, fitted to 130 px, above the digits - the setting *Large names* was
on its own, and it folds into this one. Eyebrows keep their face: they trim
themselves to the row and only label what is already visible. There is no
12 pt regular, so metadata takes the bold face; a fifth face for one setting
would cost flash for a difference the panel barely shows at that size.

Nothing shrinks to make room. A screen that cannot hold its rows at 12 pt gives
up its secondary row - *hold for menu*, *or tap to go again*, the day's figure
above the clock - and a primary line too wide for the circle at 12 pt takes a
shorter wording: *Turn to a side* for *Turn to another side*, *Pull for clock*
for *Pull down for clock*, *Unknown network* for *No known network here*,
*Setup network* for *Setup network on*, *Setup only* for *Setup network only*,
*00:00:00 saved* for *will be saved*, *Away 5 min* for *Away over 5 min*, and
in calibration *above the glass* for *the wall above the glass*
(`sideDescriptionShort()`). Rows that meet at 12 pt move rather than overlap:
the larger layout's rows are its own, given with `sized()`, never the standard
rows with a taller face dropped in. One line does not grow at all: the setup
network's name under the menu's **WiFi status**, which needs 228 px at 12 pt
where the ring leaves 166, and which can be neither given up nor reworded
because it is typed into a phone (`Text::MetaStandard`). Pills are
re-sized where the circle has room; a label whose pill still cannot hold the
12 pt face with a third of its height clear each side keeps the 9 pt one
(`pillFont()`), and `check_layout.py` lists every such label - today only
**Resume** beside **End** on the paused face and **Keep +Nm** beside **+5** on
the completion face.

The menu's value row is the other place the 9 pt face stays. Under larger text
it wraps at 158 px into rows 24 px apart; a value that cannot go whole into
those rows - an address such as *192.168.100.200*, a MAC address, the battery
estimate - is set at 9 pt in the standard rows instead (`wrapsWhole()`), since
an address cut to *192.168.10.1..* cannot be typed into a browser. Activity
names are the one thing still fitted with *..*: they are the owner's own and
the eyebrow and title rows have a width.

In code a layout says how it differs between the sizes at the call site:
`sized(standard, larger)` for a row, a rectangle or a wording, and
`centredSecondary()` / `centredLarger()` for a row drawn in only one of them.
`check_layout.py` reads both layouts out of the same lines and checks every
screen in both sizes. It reads one call at a time, so `tests/glass_render_test.py`
also draws every screen through the real `AppController.cpp` on the host, in
both sizes, and fails a frame with ink past the glass, two lines touching with
no clear pixel between them, text touching a pill it does not label, a value
cut with *..*, or a `[ui]` clipping warning from the firmware itself. The eyebrow's
`letter-spacing:.14em` is applied per character, since GFXfont rendering has no
tracking control.

### 9. Numbers that change in place must not move

Digits are centred on their advance width, not their ink bounding box, and take
their baseline from a fixed reference glyph — the device equivalent of the site's
`font-variant-numeric: tabular-nums`. Without it the clock visibly jitters as it
counts.

### 10. Quantise animation; never interpolate colour continuously

`Arduino_Canvas_Indexed` assigns each distinct RGB565 value a slot in a 256-entry
palette that is never reset, so a smooth fade degrades colour fidelity across the
whole device once it overflows. Use a small fixed number of steps. Reduce
full-screen redraws generally — flicker reads as a fault.

Where an animation only needs to say "look", prefer the backlight to paint. A
duty change costs no palette slots and no frames; the finished screens (§11)
hold a still picture and move the backlight instead.

The same goes for the one fade that has to be smooth: the brand mark at boot.
The onboarding page is drawn whole with the backlight off and then rises out of
the dark over 1.4 s (`BOOT_REVEAL_MS`), eased in time and cubed into duty so the
rise is even in *lightness* rather than in PWM counts - a linear ramp looks
like a jump out of black and a long plateau. The backlight runs at 12 bits
rather than 8 for it, since the bottom of that curve lives below 1/255. It plays
on every boot, because a set-up cube shows the same page on its way to the
clock, and that page now stands for 2.4 s rather than 1.8 s so the mark is seen
lit before it goes.

**The ground dip.** The one cut the backlight had not yet softened was the
harshest: a paper screen handing over to an ink one, or back, at full duty -
the whole disc jumping between `#f3f1eb` and `#141916` while the flush scans
the new frame down the panel. Now the duty drops to about 72% *lightness*
(roughly 37% duty) just before that flush, and rises back to the owner's level
over 180 ms along the same eased-and-cubed curve as the reveal
(`groundDipDuty()`, `GROUND_DIP_*`). It is judged on the tone each frame
fills, so two paper screens or two ink ones never dip, and the dark
appearance - whose calm screens are ink - mostly does not either. It is skipped
below level 64, which covers every dim preset: a third of a dim glass reads as
failing, and a dim glass is not bright enough for the cut to be harsh. It
never rises above the level it started from, draws nothing, and takes no
palette slot.

### 10a. A dimmed timer is the same face in less light

A running timer falls to the timer level after a minute untouched
(*Balanced*), and for most of a Pomodoro that is the face on the desk. It
stays the full timer face: the seconds, the ring, the kind, the hints and the
view dots, exactly as the bright face draws them, so the time can be read at
any moment without touching the cube. How dim it goes is the owner's choice -
*A running timer, once untouched*, or *Keep the timer readable* at setup.

An earlier release swapped in a quieter face here - whole minutes, a thin ring
and no hints, repainted once a minute. It was taken out: the timer is the one
screen someone wants to read continually, and a face that hid the seconds
until it was touched worked against that.

A touch on it only wakes it, as a touch on dim standby only wakes the clock:
the finger that lands is spent on the wake, its drag and its hold included,
and the backlight is back before it lifts. It used to pause the timer, through
a *Tap to pause* that is hard to read at the timer level. That rule is the
timer's own view only; the face view and the marks answer a touch as they are.
The rim bounce (21c) and cameos wait for a lit glass.

### 11. Quiet notification

Visual only. No sound, no vibration. A cube that beeps is a cube that gets put
in a drawer.

The finished screens - Pomodoro complete and Break over - are the ones waiting
to be answered, so they are the ones that ask, and they ask with the
**backlight**, and on the bell with a **flood** - the ground swapping. Between bells the picture holds
still. An earlier version breathed the ink ground 18% towards a pale tint of the
activity colour; on the glass that read as the screen washing out and going dark
again, never as light, and the eye takes only a change of duty as *brighter*.
The backlight alone then proved too quiet for the bell: Pomodoro complete is
nearly all ink, and ink under a full backlight is still ink.

Three phases, all `COMPLETION_*` in `CoreLogic.h` and under host test:

- **The bell.** For the first five seconds, ten flashes: 250 ms lit, then
  250 ms of the face at the low level, twice a second. On each lit beat the
  backlight goes to full and the face is drawn again on the opposite ground -
  paper under Pomodoro complete's ink, and Break over in the other
  appearance's palette (`finishFloodShown()`). The ring keeps its colour and
  every word stays in place; what sat on ink in the accent (the activity's
  name, the eyebrow, the cycle dots, the mark line) turns ink on paper, since
  an accent is never text on paper (1). The glass never goes blank: an earlier
  build flooded it plain white and lost the face. This is the finish itself,
  meant for the corner of an eye. Break over rings two long flashes in its
  place (11a). Two a second keeps clear of the photosensitivity bound of three
  (WCAG 2.3.1), and a host test holds it there.
- **The breath.** Until two minutes pass unanswered, a 3 s swing between the low
  level and the owner's own active brightness - never above it, since that level
  was set for the room. 1.2 s high, 1.8 s low.
- **The reminder.** After that it rests at the active level and rings the bell
  again once a minute, flood and all - light, still not sound - until a press
  answers it.

The flood leaves a ring alone once someone has touched or lifted the cube
during it, so the choices they came for hold still. The pills are drawn on
both grounds and stay pressable throughout. It skips the ground dip (10) on
every beat, which would otherwise swallow the swing. Quiet hours ring the
opening bell with the backlight only - a glass swinging to paper at night is
what they exist to prevent.

The low level is a quarter of the active one, floored at 6 so a dark room's cube
does not pulse to black, and never above active. The firmware hands over only
targets; `BoardHardware` fades up in 250 ms and down in 900 ms from full, so a
square wave arrives on the glass as a quick rise and a slower fall. The bell is
phased from the moment the timer ended, and the calm period from the last press
that left the screen standing, so **Keep** restarts the two minutes without
ringing the bell at the person who just pressed it.

The Pomodoro face carries two additions. When long breaks are on, the cycle
dots take the eyebrow's row: 5 px dots centred on y 58, 16 px apart, filled for
the Pomodoros done and outlined two pixels thick for the rest, in the activity
colour (`CYCLE_DOT_*`). They used to sit at 3 px in the gap above the break pill,
on a ground breathing towards their own colour, and the outlined ones vanished;
the eyebrow *Pomodoro* was only repeating what the ring and *Complete* already
said. With long breaks off there are no dots and the eyebrow stays. On the
Pomodoro that owes a long break the pill reads **Long break** in place of
**Start break**, so the face keeps its shape. And a minute after the bell the
quieter pill underneath changes job, from **+5 minutes** to **Keep +Nm**,
counting up - someone who wanted five more asks at once, and someone still there
a minute later has either kept working or left. The label is capped at
*Keep +99m* so it always fits the 118 px pill. Because the face is otherwise
still, that label is what asks for a repaint, once a minute.

The idle-guard prompt follows §20's notice rather than this one: it stands in
front of an open-ended timer, an eyebrow *Still on* over the activity's name at
y 84 and *Last seen HH:MM* at 124 (*End keeps* and the kept figure when there
is no clock), with **Yes** and **End** as a pair of pills at
y 152. It does not breathe or flash; it is a question for someone who may have
gone, and it answers itself after ten minutes.

### 11a. Each finish has its own light

The Watch gives each kind of event its own tap pattern, so the wrist knows what
happened before the eyes do. The cube's only voice is the backlight, and both
finished screens used to ring the same bell. Now they ring differently
(`completionBellBacklight()`, `FinishKind`):

- **Work done** (Pomodoro complete) rings fast: ten 250 ms flashes, two a
  second.
- **Break over** rings slow: two long flashes, each lit for 1.25 s of its
  2.5 s beat (`COMPLETION_SWELL_*`).

They differ in speed and in count. Speed alone was once ruled out, because
`BoardHardware` fades up over 250 ms and down over 900 ms and blurred anything
quick; the ground swap is paint and lands on the next frame, so a fast pattern now
arrives crisp, and the count is kept as well so the two read apart from the
corner of an eye. Both bells are five seconds long, so the breath, the
once-a-minute ring (which repeats the same shape), insistent finish and quiet
hours are phased from the same point.

### 11b. Short look, then long look

A Watch notification is a short look first - what happened, and from whom -
and becomes the long look, with its buttons, only if the wrist stays up. The
completion face is first seen from across a room, where its pills are only
clutter, so Pomodoro complete now opens on a short look
(`completionShowsChoices()`):

- **Short look.** The ring and the cycle dots (or the eyebrow) as before;
  "Complete" lower, at 78; the activity's name in its colour in the 12 pt face
  at 114; "Tap or lift for choices" in muted meta at 140 ("Tap for choices"
  under larger text); the earned-mark line at 180 as on the long look. No pill
  and no hit rectangle.
- **Long look.** The face as it was (§11), every pill in its old rectangle.
- **What opens it.** A pickup and a tap mean the same thing. The cube
  moving opens it, and so does a tap anywhere - which only opens it, and
  chooses nothing. A press that began before the pills were up is dropped
  (`pressPredates()`), so a finger already down as the cube was lifted cannot
  land on a pill it never saw.
- Returning to a finished screen left on the way out, and Show on the cube from
  Help, go straight to the long look. A cube without a working sensor has no
  pickup to wait for and skips the short look.

Break over keeps its one face: it has no pills to hide, and a tap on it is
already an answer.

### 12. Calm copy

Sentence case, British English, plain words. Uppercase is reserved for the small
tracked eyebrow label. Prompts state the choice and offer two ways out —
"Ready to start a session?" with Start and Cancel. A session's two bookends ask
in the same shape: "End this session?" with Continue and End, on the same face
and the same rows, so the second is recognised before it is read. Continue,
not Cancel: the timer runs behind the question, and declining carries on with
it rather than undoing anything. Its label needs a wider pill than Cancel's,
so the end face's pair is 96 and 74 px where the start face's is two of 80.
Start answered leads to *Session open* / **Pick a side** / *Set it down to begin*
(*Set it down* under larger text) on the calm ground, in the empty movement
pause's rows, with one hairline **Cancel** centred at 152 - where the question's
own Cancel was, so the way back is under the finger that came. In setup's
practice that face's line gives the practice's instruction, *Turn side 1 down*,
in the text colour instead.
Nothing exclaims, nothing congratulates.

Words that only made sense to whoever designed the device are replaced by the
plain ones: the provisional screen says **Starting** and *in 3*, not *Settling*
and *3s*, with *Tap to cancel* in muted meta under the count (170, or 158 with
*in 3* at 128 under larger text) - a line rather than a pill, because the whole
glass is the target; a cancel lands on *Cancelled* / **Not started** / *Lift or
turn to start*; the movement pause's pill says **Keep**, not *Hold*, because the
running face already uses "hold" for the menu; the away prompt offers **New
timer**, not *Close and start*; and a cube resting on a side it is still reading
says **Detecting side** rather than telling the owner to place it on one. Every
finished screen answers the same way and says so in the same shape - *Turn to
another side / or tap to go again* after a timer, *Turn to an activity / or tap
to rest again* after a break.

### 13. The standby face shows only what you'd want from across the desk

Time, date, a Wi-Fi mark, Start Session, and the day's two figures: work
tracked today and the streak behind it. The streak row is named as a streak
only from three days; below that, or after a gap, it reports the week -
*5 of last 7 days* - and with nothing this week, *No focus this week*. That
last is the widest of the three wordings and is what `check_layout.py`
measures. The row should never read as a reproach for a missed day. Battery percentages and network detail
belong in the device menu and the web app, and so does the device PIN — a
credential printed permanently on the one surface that faces the room is not
something the face is for. It is on the onboarding page, where it is needed and
where it stays whether or not a browser has signed in, and in the menu. Signed
in, that page names the browser's step above the PIN - the eyebrow *Step N of
5*, the step's name in the 12 pt face, and a muted line under it that larger
text gives up - so the cube reads as the thing being set up rather than as a
card holding a credential.

One exception, and it ends by itself: the hand-over. Setup finishes on the
setup network's captive page, and the phone has to find the cube again on
home Wi-Fi, where not every phone resolves `pomocube.local`. So until the
dashboard has been opened from home Wi-Fi, the clock standby wears the menu's
Device PIN face instead - the web app's address as a code, the PIN as its
caption, nothing else - and a tap puts it away until the next restart. It is
the same face, not a second design of it, so the owner who later looks for
the code in the menu finds the one they first scanned. The views, the glance
and the dim face are untouched, and so is every standby after the first
opening.

The clock is the hero and holds the middle of the glass. The two figures flank
it, one above and one below, in the meta face - the quietest weight on the
scale. That is the hierarchy the face depends on: the time reads first from
across the desk, and the figures are there for the glance that follows.

Start Session is a primary pill on the row below the streak, 120 x 28 at
(60, 174) - the glance chip's own rows and height, so the row it gives up while
a timer stands behind this face is the same row to the pixel - and it is the
only thing on this face a touch answers. It used to be
a **Tap to start** line over a glass where every pixel started a session, which
made the face the one screen whose instruction contradicted another: the driver
reports a tap on first contact and a hold on a later report of the same finger,
so a long press reaching for the menu raised the start question on the way and
the menu had to withdraw it. A named target and inert space around it is how a
screen carries both a tap and a hold without either standing in for the other.
Under larger text the face keeps one figure. *24h 59m focused today* needs
256 px at 12 pt, wider than any row of the circle, so the figure above the
clock is the row given up; the day's work moves below the clock in a shorter
wording, *2h 15m today*, in place of the streak. **Start session** becomes
**Start**, in the glance chip's larger 120 px rectangle.

The rows the two figures keep are unchanged; the caution mark below moved from
204 to clear a control 28 px deep, which stops the glance chip painting over
the top third of it. It is a 20 by 16 triangle centred on 211, one clear row
under the button. The four view dots (see Marks) sit below it at 224, one
clear row under the mark and 7 px above the day rim, which is why standby's
dots are not on the timers' row.

The rim is the day's targets, not decoration. Between `T_DAY_RIM_INNER` (114)
and `T_DAY_RIM_OUTER` (118) - outside the text area, which ends at 112, and
inside the panel's edge - each side with its target switched on owns the
quarter of the circle beside its own wall, over the track colour: the wall
above the glass as drawn is centred on twelve, and the rest follow it round
(`sideAtGlassTop()` reads that wall from the panel's turn). The quarter fills
clockwise in the side's own colour as its work against its own target comes in
and stops at its end: a side past its target does not eat into its neighbour,
so a closed quarter means that target met and nothing else. Quarters by the
walls rather than slots in proportion to the targets, because the colour then
sits beside the face that earns it - the proportions are the Sides page's
ring to show; side colours rather than the accent, because the colours are how
the cube already names a side. Nothing is written
on the rim and nothing on it answers a touch; the figures stay in words above
and below the clock, and the Today menu entry gives the sum. With no target
switched on, on a rest day (1.7: no target applies on one), or before the
clock is set, the rim is the old 1 px hairline at 117. `dayRing()` in `CoreLogic.h` lays the slots out, host-tested; the pale
sides on paper (lilac above all) are a bench check.

The menu's last entry, **Today**, is the rim in words: *3h 10m of 5h 30m*, with
*2 of 3 targets met* on the muted row below - dropped under larger text and
whenever the value takes both rows. Its icon is the rim in miniature, a thin
ring with its first quarter thick and a centre dot, fixed rather than live:
a 20 px drawing that changed with the day would be noise. Restart gave up the
segment; a restart is rare, loses nothing the browser cannot redo, and the
two-press guard it needed sat on the one entry that read nothing.

The one thing that may take a place on this face is the timer standing behind it.
When the clock is revealed over a running timer, the **Start session** button -
which would be a false offer while one runs - gives up its row to a small
chip in the activity colour carrying the timer's own digits. Nothing else moves:
the same date, the same clock, the same two figures in the same rows. The face
still reads as standby from across the desk, and the count is a footnote to it
rather than a second hero.

A battery mark joins the status mark once the cell is below 20% (A50). It is
drawn the way the status mark is - a small shape in the danger register, 2 px
of stroke and 10 px tall, its meaning carried by its outline - and it sits
beside the status mark in the row at 26, the pair centred together, so the
face gains no row. Strictly below 20 rather than at it: a mark that appeared at
exactly 20% would arrive with the first reading under a fresh charge's long
plateau, hours before it mattered. It stays on the dim face, because a cube
left overnight on 1% is the one most likely to be flat by morning, and the
words are in the menu, whose **Battery** entry leads with the time left once
there is an estimate (*About 3 hours / 64%*) and with the percentage when there
is none (*64% / Charging*).

One mark may join them below, and it is the only other thing on this face
drawn in the danger register: a 22 px caution triangle below the button, opposite the
status dot at the top. It appears once the store has reached its limit, where
the oldest sessions start being deleted to make room for new ones, and it stays
- because that state is permanent once reached. That is exactly why it is a
symbol and not a sentence. A line of text saying the same thing would occupy a
row of a three-row face forever and would ask to be re-read every time the
clock is glanced at; a mark states it once and then simply persists, the way the
status dot does. The words live one press away, in the device menu's **Storage**
readout, which is also the only place the glass distinguishes a store that is
merely full from one that has begun forgetting. And it does not wait for a
synchronised clock the way the two figures do, since a cube that has never
reached a network is exactly the one whose owner has not seen the dashboard.

One line may take the streak's row for a while, and it is muted rather than in
the danger register: **No known network here**, while the setup network is up
because every saved network answered "not found". Nothing has gone wrong - the
cube has been carried somewhere new - and the open status mark above already
says it is offline; the line says why, and is gone when a network is joined or
the setup window closes. It used to be that the setup network simply appeared,
and an owner at a new desk had no way to tell it from a fault without opening
the menu. The menu's **WiFi status** entry carries the same verdict, shortened
to *No known network* to fit inside the ring, above the setup network's name.

The same row says **Setup network on** while the setup network stands by
itself, raised with three taps on **WiFi status**, and for the same reason:
the owner who put the menu away should still be able to see why the cube is
offline. The entry itself reads *Setup network only* above the network's name.

### 13a. The battery, in the browser

The browser warns when the glass does, and nowhere else: the same two
predicates, `batteryLow()` and `batteryCritical()`, pass through
`batteryLevelFor()` to both. For a long time the web app had no low state at
all. A cube at 14% looked the same on the Device page as one at 80%, and the
dashboard said nothing while the glass read *Battery low*.

- **Low, below 20% and not charging, is coral, not danger.** It arrives hours
  before it matters, and a warning that shouts that early is one the owner
  learns to scroll past (the same reason the standby mark waits for 19%). On
  the live panel it is a chip under the hint, in the place the glass puts
  *Battery low* under its timer: a small battery glyph filled to the charge,
  and *Battery 14% · about 2 hours*. On **Today** it is the tip card, coral
  where the focus card is lime, with the remedy and a link to the battery card.
- **Critical and closed are the danger register**, `.error`, as on the glass.
  At the cut-off the chip reads *closing soon* and its glyph pulses gently,
  unless the reader has asked for less motion. The closed notice says when the
  battery ended the session, that it was saved, and links to History. Both
  clear on charge.
- **The Device card leads with time left**, as the menu does, beside the
  dashboard's own rhythm dial filled to the charge: mint when fine, coral when
  low. Under it is what the figure rests on (*Measured over 34 minutes* or
  *From earlier charges*), because an owner can weigh the two differently, and
  then the last timed charge, the one figure on the card that was measured
  rather than extrapolated. On a phone the card takes the whole row of the
  two-up grid, since it carries sentences rather than a figure.
- **Every warning carries its remedy**: plug it in, and when. This is the rule
  the storage banner already follows.

The Screen and battery choices still quote no hours (14b). The learned drain
per preset would now let them quote this cube's own figures rather than a
model's, but that is a change to that rule, not a consequence of this one.

### 14. Readouts are not buttons

In the on-device menu, each entry shows its current value as you select it. Only
entries that perform an action take a press.

The ring is where this rule is under the most strain, and it is worth saying why
it stands. Twelve segments look alike, so three of them - WiFi password,
Battery status and Storage - fill and light an icon exactly as the nine that
take a press do, and answer a press with nothing. The
alternative — a quieter segment for a readout — was rejected twice over: it
would say "unavailable" about the entries an owner comes to the menu to read,
and the ring would then carry two visual weights for a distinction that the
value line already makes in words. The band selects; the middle acts; a readout
is finished being useful the moment it is selected.

Two entries that were readouts are now actions, and each says so in the line
under its value. **WiFi status** turns offline mode on with two presses
(*Tap twice: offline*, then *Tap again: offline*, armed in the danger fill as
End session is) and off with one (*Tap to change*), or, while the cube is backing
off from a lost network, retries now (*Tap to try now*). Offline, its value is
the reason in a few words - *Network not found*, *Password refused*,
*Password or signal* - over the MAC address as twelve hex digits. The reason
has to leave the MAC its row: *Password or weak signal* said more and pushed
the MAC onto a line of its own, cut short, so the Device page carries the
rest. The MAC goes without separators because the colon form is wider than the second row
allows at the circle's edge, and a MAC cut short by an ellipsis is worse than
one without separators. Online, its value is the address, and the row beneath
holds a fixed muted line, *Can't open? See Help* - 167 px, which the row
holds and the longer wordings did not, which is why they were set aside. It is
not a
verdict on this network: the cube cannot see client isolation from the inside,
so the line stands whenever the address does and Help carries the answer.

**About** became an action later, and says *Tap for help code*. The code
covers the whole menu, dark modules on the paper colour in both appearances -
a reader expects a light quiet zone, and an inverted code is one some readers
refuse - with *Scan for help* under it (*For help* under larger text, whose
row there is narrower) and nothing to press: any tap puts the menu back. A
version 3 code is 29 modules, drawn at 5 px (`T_QR_*` in Theme.h), about
20 mm across, on a glass turned wholly paper, which is its quiet zone. It was
4 px in a paper square on the calm ground, about 16 mm, and an iPhone would
not take it: so small a code has to be read from closer than the phone's main
camera focuses. A square round the larger code and a caption under it do not
both fit the circle, so the whole glass turns paper instead; the code sits as
high as its corners allow, and where they come nearest the rim the paper still
runs on two modules before the glass ends. While a code is on the glass the
backlight is at full, over the owner's level and the night scale - a camera
wants the contrast, and a low PWM duty can band its picture - until the
screen dims as any other in its context does. Two taps restart the cube, and the hint does not offer that:
a hint is the first thing a curious owner tries.
**WiFi password** and **Device PIN** show their values as the ring reaches
them: turning to the entry is the asking, and a second tap to see it was one
step more than the owner wanted. **Device PIN** later took a press as well, and
says *Tap for QR code* under the PIN - *QR* because the PIN is itself a code: the code for the web app's address, drawn as About's
is, at the same version 3 and the same size - the address, a version 2 text at
its longest, is padded up rather than given a second geometry - with *PIN* and
the PIN as its caption where About's says where its code goes. The caption is
the PIN rather than an instruction because the code is self-evident and the
page it opens asks for the PIN next. Offline the hint stays, and a press puts
*Not on a network* in the hint row, so the PIN is never taken off the glass
by a refusal; under larger text, which gives the hint row up, it takes the
value row as other entries' messages do.

**Today** pages rather than acts. A press steps to a side: the name row takes
the side's name, fitted to 170 px and in the text colour - an accent may not
be text on paper - while the filled segment keeps saying which entry this is;
the value and met rows keep their places and say the same things of one side.
Its hint names where the next tap goes - *Tap for each side*, *Tap for next
side*, *Tap for the day* - since a press that only turns a page has nothing
else to promise.

### 14b. A named choice, and Custom as its readout

Six of the settings the cube stores cannot be reasoned about one at a time. A
brighter glass with the same dim delay spends the cost twice; a settling time
means nothing without the hold that qualifies it; a reminder interval is a
rhythm rather than a figure. The browser offers each such group as a short list
of named points — *Longest battery*, *Balanced*, *Brightest* — with the numbers
themselves one `<details>` below. Three points, in every such list: the middle
is the shipped default, and one either side is a direction. A fourth between
two of them (1.0.0 had *Brighter screen*) reads as one more thing to decide
rather than as a choice.

Each point is described by what the owner will see before what it costs:
*the timer fades to a faint glow after 20 seconds … Lasts longest on battery*,
not *dimmest* or a number of hours. The battery half gives a direction only,
since the cube's own estimate is a slope that takes twenty minutes to notice a
change. Setup and Settings print the same sentence, from `POWER_PRESETS` in
`CoreLogic.h`, so a choice made in setup is recognisable when the owner finds
it again.

Three rules hold this together.

**The choice is a control; Custom is a readout.** A group whose stored values
match no named point reads *Custom*, and it is rendered as a sentence rather
than as a row you can pick — by §14, a row that did nothing when pressed is
exactly the control that rule exists to refuse. Picking a named point again is
how an owner leaves Custom.

**The numbers are moved, not taken away.** Every value keeps its field, its
range and its own explanatory line, one disclosure down. The disclosure arrives
open whenever the group reads Custom, because a collapsed block would then be
hiding the reason for the word above it.

**Nothing is stored for any of this.** A preset is a point in the space the
existing fields already describe, matched on the way out and expanded on the way
in — so there is no schema field, no migration, and an owner's hand-set value is
not a state the configuration has to remember. It simply stops matching.

The cube names them too. Its **Screen** menu entry cycles the same three points
and reads back the same word, because it answers the same question the browser's
row does — the reason Appearance already sits beside it (§14a). An entry that
stepped one value by an amount no named point used would leave the browser
reading Custom after every press.

The labels say what a choice does on the desk, never what it yields. The
backlight is a small share of a budget the radio dominates, and the cube's own
time-remaining figure is a measured slope that takes twenty minutes to notice a
change — so an hours figure printed beside a choice would be quoting the load it
had just replaced.

### 14a. The menu ring

The menu draws its entries as segments of the annulus between r 94 and
`T_RING_OUTER`, one per entry, 30° each less a 1.6° parting, running clockwise
from twelve with entry zero centred on twelve. The band is the same annulus a
running timer fills with progress, so the cube has one rim and one card rather
than a second geometry for its one list.

The order is **End session** at twelve, then Sleep now, Screen, Appearance,
Reminders, WiFi status, WiFi password, Battery status, Storage, Device PIN,
About and Today. End session has the top because it is the entry reached for
most while a session runs; Sleep sits one clockwise of it. The hold-to-sleep
timer fills the whole ring from twelve, so it needs no particular entry there.
The two network entries are
neighbours. On the glass they are written **WiFi** without the hyphen - a
deliberate exception to the product's *Wi-Fi*, made because "Wi-Fi password"
took 171 of the 174 px the name row has inside the ring. The order and the
labels are `MenuEntry` and `menuLabel()` in `CoreLogic.h`, pinned entry by
entry by a host test, and every switch in the firmware reads them by name.

Twelve segments, not the fourteen the list started with. Regenerating the PIN
and syncing the clock went to the browser, and the two entries were worth more
to the ring as width than they were as shortcuts: a segment is now 55 px of arc
at the icon's radius rather than 47. A menu entry earns its segment by being
something you would reach for with the cube in your hand.

**The ring is closed at twelve.** A new feature joins an existing entry - a
line on its card, a choice inside it, or a setting in the web app - and never
adds a segment. Twelve is what keeps each segment wide enough to hit with a
thumb on a round glass, and a thirteenth would narrow every one of them. If a
feature seems to need an entry of its own, it goes to the browser, or it
replaces an entry the owner reaches for less.

Touch and paint are not the same ring, and the difference is the point. Each
entry answers a wedge in line with the segment the owner can see, running from
`T_RING_OUTER` all the way in to r 72 — so the ring that is *touched* is 44 px
deep against the 22 px that is *drawn*, and the middle begins where those wedges
stop.

The extra reach is the error it has to absorb: a finger aiming at a band 3 mm
deep can fall 3 mm short of it. What matters is where that undershoot now goes.
Two errors are left, and the asymmetry between them is the design:

| the finger lands | what happens | cost |
|---|---|---|
| short of a segment | that segment is selected | none — usually what was meant |
| past the middle, on a wedge | the selection moves instead of the press landing | none — selecting never acts, and the name changes where the eye already is |

Neither can change a setting nobody chose, which is the error the arrangement
exists to prevent; reaching the middle from a segment now takes a deliberate
3 mm move inwards. Selecting the wrong entry costs one more tap. Acting on the
wrong one does not come back that cheaply, so the two are not weighted equally.

This replaced a dead ring in the same place — 6 px of it first, then a full
band — and the wedges are better than either in the way that matters: a near
miss does the *right* thing rather than nothing. A dead zone protects by
throwing the tap away, which also reads as an unresponsive device. The visible
partings between segments stay live for the same reason: a tap on one is
answered by the nearer entry, because "nothing happened" and "the neighbour was
selected" cost the same second tap and only one of them looks broken.

What it costs is small and worth stating: the ends of the longest names are
drawn out at r 89, inside the wedges, so a tap on the last few pixels of
**WiFi password** selects a neighbour rather than pressing. The name is a label
and not a button, and 136 px of it still presses.

Icons stay upright, never rotated to follow the band: a mark turned with its
segment is upside down at six o'clock. They are drawn from primitives in a
20 px box, and they are held to a lower bar than a life-support icon
deliberately — a reminder fills the glass with one mark and must be read across
the room, while a menu icon is read with its own name in the middle of the same
face. It has only to be told apart from the other thirteen.

Nothing closes the band's inner edge. A hairline was drawn there first, on the
assumption that the track is too faint against paper to read as a band; at r 93
it was invisible on both appearances, and the fourteen fills carry the ring on
their own.

The three rows inside are the layout the menu has always had — the name at 96,
its value at 124 — with one change forced by the band: *Hold to exit* moves from
196 to 184, because inside r 92 the old row is 52 px wide and the line needs 90.
Wrapped values drop from a 200 px budget to 168, which is what the second line
at y 142 can hold with a descender. *Hold to exit* has since become a **Close** pill, 64 by 28
at (88, 176), hairline: a press for anyone who cannot hold.

The rows were then lifted 4 px (name 92, value 120, second line 138, hint
158) to keep the hint's descenders off the Close pill at 176 - which left Close
2 px under the hint, and the gaps between the rows at 7, 2, 4 and 2 px, each
row having been tuned on its own. There was no spacing of four rows and a
28 px pill between 92 and the rim that did better than about 4 px a gap: the
name cannot rise above 92, since the ring leaves the 174 px **WiFi password**
needs only from y 90 down.

So **Close moved above the name**, to (88, 45), into the top of the middle -
the one part of it the name's width already leaves empty. It sits 18 px below
the ring and 19 px above the name, a control of its own rather than a fifth
line. Below the name every row is now one rhythm: each line box (capital top
to descender bottom) 5 px from the next - name 92, value 118, second line 139,
hint 160 (`T_MENU_NAME_Y` and the rest in `Theme.h`, which the help figures
draw from too). A wrapped value keeps its own 18 px pitch, because its two
lines are one value. The rows are fixed: an entry with no second line leaves
that row empty, so the name and the hint never move as the selection goes
round. `check_layout.py` also fails any menu row whose box overlaps a pill
drawn on the same screen.

**The deal.** When the long press opens the menu, the ring deals itself in,
segment by segment, clockwise from twelve over 180 ms (`MENU_DEAL_MS`) - the
direction the sleep timer is about to fill it if the hold carries on. Every
wedge answers a touch from the first frame and the three rows are there from it
too; only the paint of the segments arrives in order. Opening the menu any
other way, or returning to it, draws it whole.

**The sleep timer** is the same ring doing a different job. Every segment drops
its icon and goes back to the track, then fills with ink clockwise from the
segment at twelve, a third of a segment at a time (36 steps over three
seconds), so the full ring is the whole hold. Inside: *Sleep
now* at 49 in the body face, the seconds left at 82 in the hero digits - 12 px
of air on each side of them, the digits rule - *Let go to cancel* at 128 in
muted meta, and - only with a session running - *Ends the session* at 146 in
the danger text colour, the cost stated for as long as it can be declined.
Under larger text that line reads *Ends session*: the full wording needs 177 px
at 12 pt and the row leaves 162, and a cost cannot be the row that is given up.
Full, the digits give way to the standby mark at icon scale
and the line reads *Let go to sleep*; *Let go to end and sleep* was 182 px
against the 178 that row allows, so the cost keeps its own line instead.

The completion face moved up (the cycle dots in the eyebrow's row at
`CYCLE_DOT_Y` 58, or the eyebrow at 50 with long breaks off, *Complete* 68,
primary 106 at 32 px, lower row 144 at 30 px) so the lower row, ending 54 px
below the centre, holds **+5** (44 px) and **Keep +Nm** (114 px) side by side
once Keep is offered. Gentle start's face leads with **+10 minutes** (126 px)
and puts the break in the lower row. Larger text (§8) sets the running name in
the body face at 54, fitted to 130 px.

Under larger text the menu keeps its three rows but changes what the lower two
carry. The value takes the 12 pt face and wraps to a second line at 142, 158 px
wide, which is what the ring leaves there; the hint row at 160 is given up,
because no hint fits it at 12 pt. The one hint that cannot go unsaid is the
armed state of a double-tap entry - the first tap otherwise changes nothing
visible - so under larger text *Tap again to sleep*, *Tap again to end* and
*Tap again: offline* take the value row while the entry is armed. **Close**
widens to 78 px for its 12 pt label. No entry is added for the gestures: they
are taught on `/help` and the printed card, not in the ring.

### 15. Never interrupt a running timer

The device does not sleep while a timer runs, and never starts work
automatically after a break — it asks. The product's job is to hold the count,
not to push.

It does *dim* while a timer runs, and that is not an interruption. A minute
untouched takes the glass to 30/255 — about an eighth — where the digits still
read at a glance across a desk and the ring still turns. Any touch brings it back
in 250 ms, and so does anything the cube raises to be seen. The count is never
what fades; only the light behind it is.

Two things to hold on to about that number. It is set by legibility, not by
what draws least, so it is measured on the desk it lives on rather than derived:
12/255 was derived, and on the owner's bench 30 was the level that read at a
glance (`HARDWARE_TEST_PLAN.md` 5.8). The other presets step either side of
it, at 20 on Longest battery (whose whole glass is 30), then 40 and 50, so the
list still rises from one end to the other.
And **on this panel the backlight costs its PWM duty and nothing else** — a
darker screen is not a cheaper one. Every gram of power the dim saves comes from
the duty cycle, so painting the timer face in a darker register would cost the
same and only make it harder to read. Do not confuse this panel with an OLED.

The same holds for going dark. **Screen off** draws nothing: the backlight fades
to zero over its usual 900 ms, so the glass never flashes on the way out, and a
wake fades the screen back in over 250 ms. The panel itself stays running
underneath: putting it to sleep turned the near-black ground red on waking. A paused timer and
an unanswered finish dim *in place*, at the timer level, on their own faces;
only the idle clock has a dim screen of its own. In the help page the dark
glass is drawn as a plain black disc with no rim, because that is what it is.

It does not end one by itself either. Turning the cube to another face used to
close the timer that was running and open a new one, on the reading that the
face on the desk is the activity — which is true when the cube is being used and
false every time it is moved out of the way. A closed timer is written to flash
and cannot be taken back, so the cube now holds the pause and asks by name. The
only automatic transition left is the one that costs nothing: returning to the
timer's *own* side inside the resume window carries it on.

There is one deliberate exception to the heading, and it is bounded by what the
heading is protecting. A life-support reminder (§20) does take the glass from a
running timer — but it takes only the glass: the count runs on, the tracked time
accrues, nothing is written to flash, and the face is handed back after one
pulse without being asked. It is also off until the owner switches it on. What
may never be interrupted is the *count*, and no reminder interrupts one.

### 16. Every action says what it did

Calm is not the same as silent. A save, an erase, a confirmation that did not
match, a sync with no network — each is answered on the page the owner is
standing on, in the same register as the rest of the copy. A control that acts
and looks unchanged is indistinguishable from a control that is broken, and the
owner's next move is to press it again.

Refusals return to the step they refused, carrying the reason. A bare error page
is a dead end out of a sequence, and first-time setup is a sequence throughout.

Two surfaces in one sequence hand over together. First-time setup runs on the
glass and in a browser at once, and the two must never be asking for different
things: the cube keeps the setup password up until the browser puts the PIN
prompt on screen, and shows the PIN from that moment. Association is not
arrival - a phone can be on the network with its captive window still closed, or
with the passphrase typed wrong - so the join is answered in place, on the page
that carries the password, rather than by moving off it. Later in setup the
glass answers the browser in the other direction: a timing chosen on step 2,
or a side being named on step 3, runs on the glass as it is chosen, labelled
*Preview*, so the owner judges a side by the object it will be on rather
than by a drawing of it. Step 5, the practice, hands the glass over entirely:
the cube runs a real session in five beats, and the glass gives the next
instruction in the row the gesture hints borrow - *Lift the cube*, *Pull down
for clock*, *Rest on break* - in the text colour rather than muted, since it
is the line the owner is reading the glass for. The clock carries it in the
streak's row and the empty session face under *Place on a side*. The page is
the map: the five beats, the current one outlined in lime. The eyebrow under
the figure reads *Practice 2 of 5* where it would name the kind, because a
rehearsal that writes nothing must never pass for a timer that is being kept,
and the end question's line reads *Practice: nothing saved* for the same
reason.

A correction to the history is answered the same way. Remove, Edit, Undo,
Restore recorded times and a saved note each return to the history page with
a sentence that says what changed - "Timer changed to 4:02 pm – 4:30 pm" in
the owner's clock format - and the day the change was made on arrives with its
sessions shown, so the sentence and the row it describes are on one screen. A
refusal says that nothing was changed and why: a time outside the timer, a
page that has gone stale. A removed timer stays on the page, because a row
that vanishes is a mis-tap with no way back; it stays struck through, with the
word *removed* in its badge for anyone who cannot see the strike (§4a), and
Undo where Remove was. Every amend button names its row in its accessible
name (§17).

The sentence arrives rather than appears - six pixels of drop over 180 ms -
because the page it lands on has otherwise reloaded looking the same. After a
history correction the card it describes is the redirect's `#session-`
fragment as well as open, and on a success it carries the sentence's own green
for a moment, mixed into the card's surface so it is a tint in both
appearances. Reduced motion keeps a static outline instead. Buttons ease their
hover lift over 120 ms and sink a pixel while pressed: the page answers the
finger before the cube's reply, which is what the pressed pill does on the
glass.

A session ended is answered the same way, on the glass. The end confirmation
says what will be saved; the summary that follows says what was: the focused
figure, and the wall time it came out of. Its eyebrow sits at 52, near the top
of the start and end questions, which carry no eyebrow - "Focus session" over a
question that already says "session" cost the end face the clear row under its
question - so the three faces that bracket a session still read as one family, and it takes itself away after 15
seconds (§20's rule for a notice the cube raises).

### 17. Reachable without a mouse and without sight

Every focusable control carries a visible focus ring — not a box-shadow that
forced-colours mode discards. The tab you are on is marked by fill rather than
by colour alone. Ornamental glyphs are hidden from assistive technology; a line
that rewrites itself is a live region; controls that repeat once per side carry
the side in their accessible name. Muted text clears 4.5:1 on every ground it
is set on (§1).

### 18. Nothing loaded from a CDN

The on-device site is entirely local, including fonts and styles. It has to work
on the setup access point with no route to the internet.

**The home-screen icon is the mark (§5) on paper.** The halo, the ink disc and
the lime ring open at the top, drawn full-bleed on the paper ground so the
phone's own mask cuts the corners, with the halo inside the central 80% the
maskable rule keeps. The PNGs are generated by `scripts/appicons.py` into
`AppIcons.h` at 180, 192 and 512 px, never hand-edited. The manifest's theme
is the navigation's ink and its background the paper, so the splash a phone
draws before Today is the page's own ground.

### 19. A revealed face borrows the glass, not the count

A face reached over a running timer changes what is on the glass and nothing
else. The count keeps running, the tracked time keeps accruing, and the timer's
own screen is one touch away — the promise §15 makes, held on a screen the timer
is no longer on.

Such a face carries the timer at the smallest weight that still identifies it:
the activity colour as a fill, and the digits the timer face is already showing,
in the row the face's own instruction line occupied. The fill is what reads from
across the desk and the digits are for the glance that follows, which is the same
ordering §13 gives the clock and the day's figures.

It does not borrow the timer's ring. A ring costs the whole face
`T_SAFE_R_RING`, which leaves the date 120 px for a line that needs 134 and the
day's focus figure 172 px for one that needs 188 — so the calm face would lose
two of the things §13 says it is for in order to quote a mark that belongs to the
ink one. The ring stays where the target is.

Every touch on a revealed face does the one thing there is to do: hand the glass
back. That forgiveness is what lets it carry no instruction line and no button,
on a row that has space for neither — the only screen behind it is the one the
owner just came from, so there is no wrong press to warn about and no inert space
to press. Nothing on such a face may act on the timer beyond returning to it; a
control that pauses, extends, or ends one belongs on the timer's own screen,
where its consequence is in front of the owner.

That rule is about faces *revealed* over a timer — reached to look at something
else, and therefore the wrong place to act on the thing they are standing in
front of. A face *raised to ask about* the timer is not one of them, and the
end-session confirmation is the only one: its whole subject is the consequence,
so the consequence is not somewhere else. What it owes in exchange is to say what
that consequence costs. It carries the figure that ending would write to history
— the timer's **tracked** time, never the figure on the timer face, which counts
a Pomodoro down and would offer to save the four minutes remaining out of
twenty-one worked. A raised face that asked without saying would be worse than
the revealed face that may not ask at all.

The timer keeps running behind such a question, exactly as it does behind a
revealed face, so declining costs nothing and the tracked time is never a
casualty of thinking about it. And because two answers are on the glass and one
of them writes history, a press on empty space does nothing here, where a press
anywhere on a revealed face hands the glass back: forgiveness is right when there
is one possible outcome and wrong when there are two.

A gesture that shares a starting point with a tap does not get to fire the tap
first and take it back. Every tap is delivered on the lift, so there is never a
tap to take back: a drag past the slop is a swipe or nothing, and a hold is a
long press or nothing.

### 20. A notice the cube raises, and takes away itself

The life-support reminders are the one face on the device that is neither a
state of the timer nor a place the owner went. The cube raises it, holds the
glass for a few pulses of colour, and hands it back — and the timer behind it never
notices. Three faces already stand in front of a running timer (§19); this is
the fourth, and it is the only one with no way in and no way out that the owner
has to operate.

It is built to be seen by someone who is not looking at it. That is the whole
design brief, and it settles every question on the face:

**The ground pulses the whole way to the colour.** This notice is
addressing someone looking at their work. It had one 2.4 s pulse, which an
owner glancing up from a dimmed glass mostly missed; it now repeats for the
owner's display time (10 s by default, whole pulses only), while the finished
screens (§11) hold the glass until answered and ask with the backlight
instead. Each pulse goes from ink to the reminder's colour and back — four
quantised steps of 300 ms up and four down — and the last lands on ink, which is the ground the timer behind it uses, so there is no
cut from a lit screen to a dark one. Four steps rather than six because 300 ms
is the floor the 250 ms animation cadence sets and eight slots of it make a
pulse slow enough to read as breathing; four steps across four reminders is also
sixteen palette slots, once, on a canvas that never reclaims one (§10).

**The name is the message, so it is never cut while a bigger layout fits.**
It is drawn in the 18 pt title face on one row at y 152 when the chord there
holds it (192 px). Otherwise it takes two title rows at 128 and 158, broken at
a space, with the icon lifted from 88 to 76 to make room; then one body row;
then two; and only then an ellipsis. The rows and their budgets are `LIFE_*` in
`Theme.h`. It was once fitted to a flat 184 px, and all three built-in names
are wider than that in 18 pt — the glass read *Screen..* — so
`scripts/check_layout.py` now holds every built-in name to a title layout.

**The register is four deep grounds, and it is the only part of the palette that
is.** The four accents are light values that fill a pill or a ring and may carry
text only on ink (§3). These are chosen the other way round: dark enough that
the name — always paper — clears 4.5:1 on them, and the lit half of the icon
3:1, light enough that
the step up from ink reads as a flash across a desk. That puts all four within a
few percent of one luminance.

| Reminder | Value | Mark |
| --- | --- | --- |
| Stretch | `#b54500` burnt orange | a figure reaching up, its limbs tapering to the wrist |
| Hydration | `#0055ff` water blue | a drop of water, lit like glass |
| Screen | `#007942` jade | an eye, its pupil the pulse showing through |
| Manual | `#9400ff` violet, and the owner's to change | a bell |

These three are the one part of the palette the browser does **not** declare as
a custom property, and deliberately: the fourth is the owner's, all four are
served to the page from `Theme.h` through `lifeSupportColour()`, and a CSS copy
would be a second source for a colour the device already sends. Drift is
impossible where there is nothing to drift from — which is the end
`scripts/check_theme.py` exists for, reached by a different road.

**A colour the owner picks is darkened until the notice can be read on it.** The
manual reminder takes any of the 65 536 colours the panel holds, and paper text
on a pale one is not text. The alternative was switching the text colour partway
up the pulse, which is a face changing its mind in front of the owner. So the
*colour* is moved instead, on the way into storage, in `ConfigStore::validate()`
— the same bargain the side colours already make with RGB565 quantisation, and
the reason the browser shows back the colour the cube will actually pulse in
rather than the one that was picked. `readableGroundRgb565()` mixes towards ink
in quarter steps until the ground clears the floor; four steps is the most any
colour needs, it is idempotent, and the host test brute-forces every one of the
65 536 against every step of the pulse it would produce. Two consequences worth
stating: two thirds of the colour space is too light to be left alone, and a
colour picked at near-black produces a notice that is legible and barely pulses,
which is the honest outcome of asking for a black flash.

**The icons are lit art, drawn the way the marks are.** `scripts/lifeart.py`
draws each as a small scene of filled shapes under the marks' one light, from
the upper left, using `markart.py`'s own renderer. One scene becomes both the
glass's bitmap (`LifeArt.h`) and the web's SVG, so the notice, the setup cards,
the reminders in Settings and `/help` show one drawing. Each is 64 px square,
centred where the 56 px flat icons were.

The ground is what made them harder than the marks. A mark sits on ink; a
reminder's icon sits on a ground that pulses, and the manual reminder's ground
is the owner's colour. So the art is stored as a *shade map* - a level per
pixel, no colours - and coloured at the moment it is drawn, through
`lifeArtShade()` in `CoreLogic.h`:

- **The ramp** runs from the reminder's own colour pulled most of the way to
  paper, through paper at four fifths, to white at the glint. The shadows carry
  the hue, which keeps the four apart at a glance and follows whatever colour
  the owner picks; the lit side is the paper the flat icons were. The lit half
  holds 3:1 against every tone of the pulse on all four built-in grounds, and a
  host test measures it.
- **Edges** about half covered are stored as a light or a dark edge and halved
  with the tone the pulse is painting that frame, so an edge is soft at every
  step without an alpha channel. Index 0 is never painted, so the pulse shows
  round the figure and through the eye's pupil.
- **What it costs.** About 3 KB of flash for the four on the glass. On the
  indexed canvas (§10), nine shades per reminder and two edges per pulse tone:
  59 slots for the four built-in reminders, spent once, and about nine more
  each time the owner settles on a new colour for their own. Storing the icons
  as full RGB565 was rejected for this reason more than for flash: one shaded
  icon holds hundreds of colours and would spend the table on its own.
- **The web** gets a template rather than an image: every colour in the SVG is
  a level token, filled by `Connectivity::appendLifeArt()` through the same
  ramp, so the browser shows the colours the glass shows.

The stretch mark is a figure rather than the flexed arm it started as, and the
reason is worth recording: the arm does not survive the size. Three geometries
of it were rendered at 56 px and read as a thumb, a chess pawn and a comma. A
mark that has to be decoded is not a mark, and the figure says the same thing —
get up, open out — in a silhouette that is legible at arm's length. Lit, the
first version of the figure read oddly: limbs of one weight melting into the
torso, ball hands that looked like knobs, the head sunk between the arms. The
limbs now taper from shoulder to a soft point at the wrist, the torso is wider
at the shoulders than the hips, a dark seam parts it from each limb where they
cross, and the head sits clear above the shoulders. A pictogram with gaps
between the parts, arms straight up, and a side bend were tried beside it; the
side bend knots at this size, as it did as flat shapes.

**What the face does not carry is as decided as what it does.** No ring: there
is no target, and a filled ring means one was reached (§6). No chip of the
timer's digits, although §19 requires one of a *revealed* face — because this
face was not reached in order to look at something, and a second reading on it
would compete with the one thing it is asking for. No control and no instruction
line: it retires itself, and a touch anywhere retires it early. That touch is
explicitly *not* a pause, though the running screen it covers spends its whole
life teaching that a tap is one — a notice that arrived unbidden under the
owner's finger may not turn their press into an action they did not choose.

And it is off until it is asked for.
§15 is "never interrupt a running timer"; this feature is the one deliberate
exception to it, so it is the owner's to switch on rather than the product's to
assume. The master switch is on the glass, under **Reminders** in the menu,
because "not for the next hour" is a thing you want to say without opening a
browser.

### 21. The help page draws the device; it does not describe it

The gestures are not on the glass by design — a running face's rows carry the
timer, and a third instruction line would crowd the figure they exist for — so
the browser is where the cube is taught. Prose is the wrong instrument for that:
a paragraph about a swipe drifts from the firmware in silence, and the reader has
to build the picture the author already had.

So `/help` is figures with a sentence beside each, and each figure is built from
the constant it is about rather than drawn to resemble it. The swipe bands are
`SWIPE_BAND_ROWS` scaled to the drawn glass; the face is the `FACE_*` geometry;
the screens are the pill rectangles and text rows the render functions pass, at
the panel's own 240 square. The one thing that cannot cross over is type — the
device sets five generated faces at 141 DPI and a browser has neither — so the
cap heights are matched instead of the point sizes, and a row given as *y* on
the glass is a baseline at *y* plus its cap height here.

The figures obey the same palette rules as everything else. A gesture is drawn
on the ink glass because the glass *is* ink, and an accent needs a dark ground
(§4b). A screen that follows the appearance setting is drawn in the appearance
the cube is currently in, and one that is ink by structure is drawn ink in both
(§2b) — which is why the ring's track is chosen from the ground the screen
cleared to rather than from the setting.

A hand is a hand, and it is placed by its fingertip: one translation to the
contact point and one rotation about it, which is how a finger meets a screen.
Where the gesture travels is drawn under the hand rather than beside it, so the
finger sits on the line it is following.

The page carries the owner's own cube — their side names and colours, their
break presets, their reminder names, their thresholds. A help page showing the
shipped defaults is describing somebody else's device.

A screen card's caption is three lines at most: it says what the screen is, not
everything it does. The rest goes into the question it answers under *Worth
knowing*. Captions used to run to eleven centred lines ("Pomodoro complete"),
and centred text past two lines makes the reader hunt for the start of every
line. The figure and title stay centred and the caption is left-aligned. Each
card takes three rows of the grid as a subgrid, so the titles in a row share a
line, and so do the captions. Cards sit four across from 1100 px, two between
720 and 1100 px, and on a phone each card is a row, with the figure beside the
words, because two across left a caption 130 px wide.

**A session is drawn as a strip.** The screens section draws each screen on
its own, which answers *what is this screen* and never *how did I get here*.
The strip above it (`sessionStrip()`) is the same frames, smaller, in the
order a session meets them, each captioned with the single action that leads
on. It is a numbered list, so it reads in order without sight. A phone
scrolls it sideways a frame at a time rather than stacking nine figures;
from 720 px it wraps three across. Setup's practice draws its five beats as a
plain numbered list in the same discs, lighting the beat reached (lime ring,
the number on a lime disc) and fading the ones behind it: lime as a fill and an
outline, never as text on paper (§3).

**A drawing can be checked against the object.** Three screen cards -
Pomodoro complete, the break selector and Session ended - carry a small
secondary **Show on the cube** button under their caption, which puts the
real screen on the glass for ten seconds. It sits inside the caption because
the cards share a three-row subgrid. Its answer is one sentence beside it in
the caption's muted size, never a banner: the page has not changed, only the
glass. Only screens that stand without a timer behind them are offered.

**The page can be searched, and still read without script.** It opens with a
jump list of its sections: plain links in pills drawn in the page's own line
colour, wrapping, a row of them on a desk and a few on a phone. With script a
search box sits above, labelled, with the count of what it found in a live
region (§17). The box is the lede's measure, not the page's: a query is a word
or two. The list is a `<nav>`, which is why the tab bar's rules all name
`.topbar nav` - written against a bare `nav`, they drew this block as a second
ink bar with the box and the pills forced side by side. It narrows rather than highlights: a card or answer that does
not match is taken away, not dimmed, a heading goes with the last thing under
it, and a matching answer opens so the words that matched are on the screen.

### 21a. The focus guides draw other people's screens

`/focus` teaches set-up on a browser and an iPhone, which the firmware owns no
constants for, so its figures (`FocusGuide.h`) are drawn the other way round:
as the screen the owner will see, not as this product. They keep the iOS and
Chrome look in fixed light colours, as a screenshot would, whatever this site's
appearance. Only the callouts are ours: a lime disc with an ink ring and the
step number, so a figure and its list share numbering. Change a step and its
callout changes with it.

The copy follows ISO 24495-1 plain language: one action per step, the control's
own name in bold, the time it takes in the eyebrow, and nothing the owner does
not need to finish. A figure is an illustration, so its caption says where the
real screen may differ.

### 21b. The session list reads as the day it was

The history page's sessions were cards that led with the least useful number -
wall time, idle minutes included - under the title *Focus session* on every
one, with three equal tiles for work, break and idle whatever their size, a
grey *Ended* pill on every card, and no colour until a card was opened. Now:

- **Days, each one card, under the day's ring.** The heading is *Today*,
  *Yesterday* or the date, then the day's work against its targets in the
  Today entry's words (`dayTargetsText()`), beside a 56 px ring from
  `dayRing()` - the glass's rim, slot for slot, so a closed ring means every
  target met here too. No target counted, no ring, and the line gives the
  day's work alone. The ring is `aria-hidden`; the line is what it says.
- **The day's overview comes first.** Under the heading, six figures on the
  inset ground - Work, Sessions, Pomodoros, Open timers, Breaks, Paused or
  idle - each an eyebrow term over an `--text-xl` number, then **By activity**:
  each side's work with its target in muted beside it. A side with no work and
  no counted target is left out.
- **One disclosure per day.** *Show 3 sessions* is a full-width bar on the
  inset ground with a drawn chevron, reading *Hide sessions* when open. It is
  the only disclosure: a session inside it is read whole, because a second one
  per session hid the very rows the owner opened the day to correct. The
  headings step down with the drill-down - `h2` *Recent sessions*, `h3` the
  day, `h4` each session - so the outline is the path.
- **A session is an article, and its heading is its span**, *15:57 – 16:43*,
  under an eyebrow that numbers it through the day, *Session 2*. Work leads on
  the right at `--text-2xl`, *work, of 46 min* under it in muted. Then the
  strip, the shape line, and **Timers**: one row per timer, its span, activity,
  kind and duration, with **Edit** and **Remove** at the row's end on a wide
  screen and on a line of their own on a phone. Edit is a link to the row's
  own form, which `:target` opens across the full row beneath - no script, and
  Edit does not move. A pause of a minute or more between two timers is a
  quieter italic row of its own.
- **A session gets a strip, not a ring.** A ring is a target filling (§6) and
  a session has no target; a ring that closed at every session's end would
  say *finished* about all of them. The strip is the session's span: each
  timer where it ran, in its side's colour (§4), breaks in mint, and the time
  between as hatched track - idle seen as an absence, not read as a number.
  Placement is `stripSpan()` and the sixteen-segment cap `addStripSegment()`,
  both host-tested. The pieces are square and the strip rounds the whole, and
  timers less than a minute apart are drawn meeting, so a run of timers reads
  as one seamless bar; a gap shows only where the list says there was a pause.
  A sliver keeps 3 px so a short timer is still there.
- **Only news is flagged.** *Ended automatically* sits in a neutral chip on
  the cards the idle guard or a recovery closed; an ordinary ending says
  nothing.
- **Small sessions stay, smaller.** Under a minute of work is a slimmer row
  with a thinner strip: still listed and editable, no longer level with the
  sessions that hold the work.

The dashboard's Today uses the same list as History, grouped the same way:
today's heading with its ring, its figures, and its sessions behind *Show
sessions*, folded as History's are. It is read-only - Edit, Remove and notes
are History's.

### 21c. An edge that pulls is marked

watchOS 10 moved Control Center off a swipe from the edge because people never
found it there. The cube's two rim pulls - down for the clock, up to end - had
the same problem: the running face carries the timer, not a third instruction,
and the text hints retire after two uses each. So the edges say it in a mark:

- **The grabbers.** A 28 x 4 px bar in each rim band of every timer face whose
  rims are armed (running and tap-paused), in the muted text colour
  (`T_GRABBER_*`, `drawGrabbers()`). The bottom one sits at 198, above the view
  dots, because below them the ring leaves 4 px; the top one mirrors it about
  the centre at 38. They stay for good: a mark costs the face no row and needs
  no reading.
- **The way back.** The two faces a pull brings in carry one grabber each, on
  the edge that sends them back, in the calm ground's muted colour: the end
  question at the top (38, the timer's own row), the glance at the foot, on the
  view dots' row (222), since its chip fills the button row down to 201 and it
  draws no dots. Push the glance up, or pull the question down, and it slides
  back the way it came, as it arrived.
- **The bounce.** Until both rim lessons are learned, a running timer's bright
  face bounces once each way a moment after it arrives - 14 px down, showing a
  sliver of the clock that a pull would bring, then 14 px up, showing a sliver
  of the end question, and the same again (`peekHintDue()`, `PEEK_HINT_*`). It
  is the slide itself, settling out and back without committing, so what peeks
  in is exactly what the pull brings. At most every two minutes, never under a
  finger, and any touch ends it where it stands. A unit without a back buffer
  cannot slide and keeps the text hints alone.

### 21d. Time and targets on the web

Release 1.7 adds four pieces to the web app and nothing to the glass but the
rest day's bare rim. Each reuses a mark the site already has rather than
inventing one.

- **Rest days** are seven circles in one row under the day's target on Sides,
  in the owner's week order, with the weekday's three letters visible and its
  full name spoken. A rest day's circle fills in mint, because mint is the
  recovery register (§3) and a rest day is recovery by the week; a working day
  is a hairline ring with muted letters. They are chips, not switches, so the
  fill is §3's accent filling a chip and setup's Pomodoro switch stays the one
  switch with an accent track. Mint sits within a few percent of paper's
  luminance, so on paper a lit day also takes an ink edge and ink letters, and
  lit from unlit is never hue alone; forced colours draw it in the system's
  highlight. Each is still a checkbox - posted, focusable, working with no
  script - hidden as the switches hide theirs, its focus ring drawn on the
  circle. On a desktop they are 44 px; on a phone the seven share the width
  rather than wrap four and three, which stops reading as a week, and drop to
  two letters (*Mo Tu We*), about 31 px a circle at 320 px. The press is the
  label, which there fills its column edge to edge and stands 44 px tall.
  The copy says what a rest day does in one sentence each - no target;
  nothing done does not break the streak; anything done still counts.
- **Weekly targets** sit in each side's target block, under the daily one, as a
  second switch and a minutes field, the field folded away while the switch is
  off (off is the default). What a weekly target is for is the title's
  tooltip, not a line beneath. No step buttons: a week is set once. On Today's week tile each is a
  small rhythm dial (3rem) in the side's colour - the target mark (§5) - named
  and with its figure, so the colour is never the only channel (§4a). In
  History's weekly table, on the ink card, it is an 18 px ring per side with
  the side's name and *4h 10m of 5h* beside it.
- **The year at a glance** is an ink card (§4b): 53 columns of 10 px squares
  with 4 px gaps, the owner's week start at the top, months named over the
  column holding their first day, every other weekday in the margin. A square
  is a fill, never text: the track colour for no work, then the side that did
  the most at 35%, 60% and 80% mixed into the track, and the full colour for
  every target met. Work on a day with no target is the middle step. A rest
  day carries a 2 px inset ring in the muted ink grey, today and the chosen
  day a 2 px white outline. A legend in words beneath, the table of minutes a
  month a row behind *Show the numbers*, and a date field for the keyboard.
- **Patterns** is a paper card: sentences first, in the owner's clock format
  (*You focus most between 10:00 and 11:00*; *Half your Writing is done by
  11:00, and a stretch of it lasts 34m on average*), then the figures in a
  table. It says why it is empty rather than vanishing.
- **The weekly review** is a paper card that opens Today on the first day of
  the week: eyebrow *Last week*, heading *Week of 21 Dec 2026.*, one
  paragraph of the week in sentences, then a row per side with a small dial -
  the weekly target where there is one, otherwise the share of days whose daily
  target was met - and the figure in words under the name. *Change your
  targets* is the secondary button; **Done** is the primary, and appears only
  where the script that keeps it can run. The printed week carries the same
  card without the buttons.

### 21e. The focus lock wears the web app

The browser focus lock is a fourth surface, and it reads as the cube's web app
rather than as a browser extension with a palette borrowed: `lock.css` declares
the web app's tokens and scale, its rounded type, cards, fields, pill buttons,
choice cards marked by fill, folds, the ink top bar on every width and the ink
hero panel. It is dark by default, as a new cube's web app is (§2b); the lock
has no way to ask the cube which appearance it is set to, so its own
**Appearance** control in the top bar keeps the owner's choice in that browser.
The mark on it is the value, as on the cube: a moon while dark, a sun while
light.

Its settings open in a tab on a computer, so the page uses the width: the steps
on the left, numbered on lime discs, and on the right the **Now** panel - the
hero card again, ink in both appearances, carrying the lock's mark shut or open,
the state in a pill and the minutes left in large figures - held in view while
the lists scroll. The toolbar's popup is that panel alone with its three ways
on. The pause page is the hero card filling the window. Help sits below the
steps and draws rather than describes (§21): the flow from cube to lock to
browser, the two modes as two lists, the toolbar's badges on the real icons,
the pause page in miniature, and the cube's Focus link page as the owner will
see it, with a lime callout on **Copy link** as the focus guides number theirs
(§21a).

A group of sites shows its first six as their own logos, in their own colours,
on round chips - other people's marks drawn as they draw them, for §21a's
reason - with a hairline ring so a black mark holds on the dark ground.
**Show all** opens the card's whole list in place and widens the card to the
row, so the domains read as lines; it is a button beside the card's label
rather than inside it, so opening a list never ticks a group. The guide to
finding the link is setting-up material: once the link in the field has had
an answer from the cube it is hidden, and stays hidden while the cube sleeps. A site
whose owner keeps its mark out of Simple Icons shows its initial on the plain
chip instead; a hand-drawn stand-in would be a guess at somebody else's brand.

## Marks

The art for the marks is drawn by `scripts/markart.py` - in code, as scenes of
filled shapes - and nowhere else. One scene becomes both the web's SVG and the
glass's bitmap, so the two surfaces show one drawing rather than two drawings
of the same idea.

- **Why crystals and cairns.** The cube is the product's one object, and the
  minerals on the hour ladder are the ones that grow as cubes or in the same
  crystal system - halite and pyrite as cubes, galena as cubes with cut
  corners, spinel, diamond and gold as octahedra, garnet as the rhombic
  dodecahedron. Pomodoros are a cairn: the walker's mark that each passer adds
  a stone to. Stone n is the same stone in every cairn, so each mark is the
  last with one stone laid on top. Nothing is a jewel for its own sake.
- **One light.** Every mark is lit from the upper left and in front, the
  direction the face's glow already implies. Crystals are true polyhedra -
  projected, back-face culled, shaded per facet - with a gradient across each
  facet towards the light, a fine light edge on every visible edge, and a
  single glint. Glassy minerals show their far faces faintly through the near
  ones; metals keep their colour into the highlight. Stones are domed slabs
  seen from a little above: a lit upper surface, a flank falling into shadow,
  a contact shadow where the next stone presses, a small sheen.
- **Art colour is illustration, not interface.** The minerals and stones carry
  their own material colours, kept near the palette (pyrite and gold from
  apricot, fluorite from lilac, spinel and garnet from coral) so no mark looks
  like a fifth side. Art never carries text, and never carries meaning by colour
  alone: the name is always beside it. `check_theme.py` does not police the art.
- **Two stone families.** The cairns alternate cool slate and warm sandstone
  under a chalk cap. At 112 px it is the alternation that separates one stone
  from the next, and 16 colours can shade two families well where nine
  unrelated stone colours would band every one of them.
- **On the glass**, a mark is 112 px square on ink, anti-aliased against ink and
  cut to 16 colours with a light ordered dither - regular, so it reads as
  texture rather than the crawl error diffusion leaves at this size. The view
  is ink in both appearances, like the face, because the art is lit on dark.
- **The next mark is the same art dimmed** into four tones of the ground, each
  colour taking the tone its lightness falls in (`markSilhouetteColour()`), so a
  mark not yet earned costs no second image and the silhouette reads as form
  rather than material.
- **One pool of colours for every mark.** The glass draws through an indexed
  canvas that never gives a colour slot back (§10), so fifteen marks choosing
  their own sixteen would spend almost the whole table. The marks choose from a
  pool instead - 32 colours for the crystals and 15 for the cairns, merged by
  Ward's criterion in Lab so a lone saturated colour survives rather than being
  averaged into grey - and the silhouettes spend four more. `verify_markart.py`
  fails if the pool grows past `MARK_COLOUR_POOL`, and a host test holds the
  silhouettes to their four tones.
- **Inside the circle.** Every mark is fitted inside radius 45 of its 100-unit
  box, so it can sit in a round tile on the web or on the glass without touching
  the edge; `verify_markart.py` checks the packed bitmaps against it.

### The shelf on the web

The marks on the web are the same drawings, from the same scenes, at whatever
size the page wants, so nothing on the web is a second rendering of the glass's
bitmaps.

- **On ink.** The shelf is an ink card in both appearances, for the reason the
  charts are (§4b): the art is lit on dark. On Today, where the cards are
  paper, each mark sits on a small ink disc of its own.
- **Places, not slots.** Each ladder is a row of places that wraps: a ladder to
  a row on a desktop, three to a row on a phone. Under each, the name in the
  body weight, then the threshold and the day in muted extra-small type.
- **The next mark is dimmed, not hidden**, as the glass dims it: a CSS filter
  on the same image (greyscale, darker, flatter), so it costs no second
  drawing. Its name is muted. Later marks are the same again at half opacity,
  with their names and thresholds, so the next stands out from the climb beyond
  it by strength alone, and its distance line is the only extra word.
- **Thousands are grouped on the web** (*1,000 hours*), where there is room;
  the glass's rows are measured for *1500* and stay bare
  (`groupThousands()` in CoreLogic.h).
- **The ring on Today is in the text colour.** It is the day's-target ring,
  because it is progress towards a target, but an accent there would read as a
  fifth side, and apricot is side 1's default. The art's own colour is the only
  colour in it.
- **A case that opens.** The shelf is a fold, closed by default. Its summary
  is the card's introduction with the latest mark on each ladder to its right,
  on a 72 px disc: a solid ring in white for a mark earned (the target met,
  §6), or a ring filling towards the first mark where none is earned yet, with
  its name and the date or distance beside it. A round chevron button closes
  the row. Opened, the places are laid in left to right, a beat apart. The
  next mark on the shelf wears the same filling ring.
- **Light, not colour, for the finish.** The card carries a faint light from
  the upper right, the art's own light, and a hairline at its top edge. Under
  the pointer a place lifts into a pool of light and its art draws forward; an
  earned mark catches a glint, blended in overlay so it lights the mineral and
  leaves the ink alone; a later mark brightens a little. No accent colour is
  used, so nothing reads as a fifth side. All of it stops under reduced motion.
- **No congratulation.** A new mark appears on the shelf in colour with its
  date, and that is all.

### The views around the face

Every screen that offers the face offers four views in a line: the timer or the
clock, the face, the hour marks, the Pomodoro marks. Four dots at the foot of
the glass say which is up - the current one filled in the ground's text colour
at 3 px, the others 2 px in the ring's track colour, 10 px apart. They sit at
212 on a timer, inside the ring and below the face's elapsed line, and at 224 on
standby, below the storage mark, so swiping never moves them. A ladder with a
mark not yet seen lights its dot in apricot at the larger size. Apricot carries
no text there and needs no contrast of its own on ink; on standby's paper ground
it would be a smudge, so there it is ringed in the text colour as well.

A Marks view is ink in both appearances, with the ring filling round it on a
timer as it does round the face:

- **The art** at 112 px, its box from row 28, so its drawn circle sits high and
  clear of the ring.
- **Its name** at 142 in the body face - *Cairn of seven* is the widest at
  153 px - in the text colour, or muted for the next mark.
- **One line** at 166 in the meta face: the date earned in the owner's date
  order with its year, or for the next mark the distance to go. Larger text takes
  the short forms - the date without its year, *h left* for *hours to go* -
  because *1500 h to go* is 4 px wider than the row.
- **A track** of one dot per entry, a column at x 196 centred on the art, 7 px
  apart, newest at the top as the ladder climbs: the entry showing filled, the
  rest muted, the next mark a ring.
- **No eyebrow.** Inside the ring the row above the art holds 98 px, and
  POMODOROS in tracked capitals needs 134. The art, and the dot's place in the
  row of four, say which ladder this is. The Pomodoro distance is a bare count,
  *19 to go*, for the same want of room.

When the record a finished timer writes crosses a mark, the screen it finishes
on says so in one line - *New mark*, or *New marks* for two - and goes no
further. It names nothing: *New mark: Cairn of seven* needs 199 px and the
widest row free there holds 141.

- **Pomodoro complete** puts it at 180 in the meta face, below the pills that
  end at 174, in apricot - the colour of the dot that has just lit. The row
  holds 120 px, or 110 under larger text, which is *New mark* exactly; so larger
  text keeps the singular.
- **Saved** puts it at 182, under *or tap to go again*; larger text gives that
  line up, and the mark takes its row at 174 in the 12 pt face, under that line. Saved's ground
  is the calm one, paper in the light appearance, where an accent may not carry
  text, so there the line is in the text colour; on ink it is apricot.

`check_layout.py` measures the name and both forms of the line against every
mark's name and the widest date and distance each ladder can show; static
assertions in `Theme.h` hold the dots, the track and the art's circle inside
the ring.
The installer follows the same rule for the two screens it does not own: the
browser's list of serial ports and the ESP Web Tools dialog. Neither can be
captured - the port list is the browser's own window, and the dialog only
appears with a board on the cable - so each step that meets one carries an
inline SVG of it, with the step's callout on the control to press. The dialog's
wording is copied from the esp-web-tools version the page pins, which is why
the pin is exact; a bump means checking the five dialog figures against the new
version. The publish step copies a fixed list of files, so the page stays one
self-contained file and the figures are inline rather than files of their own.

## The buddy

> **Status: in firmware.** Pip's drawing, finish, moods (working,
> resting, standby), gaze, blinks, breath and frame pacing are in the firmware
> (milestone 2 of the buddy plan), and so are the tap reactions (milestone 3)
> and the remembered view (milestone 4) and cameos (milestone 5):
> `facePoseAt()`, `faceReact()`, `faceCameoPose()`, `viewMemory*` and the
> `FACE_*` geometry in `CoreLogic.h`, drawn by `AppController::drawPip()`. The
> moods are in too (milestone 6), and so are the external-power boosts and the
> Plugged in cameo (milestone 7), and the tilt (milestone 8). Where a number
> here and the firmware
> disagree, the firmware is what owners have and this is what it is moving to.

The running timer's second view, and standby's, is a buddy: a small character
who lives in the cube. It used to be drawn as "a machine showing a face on
purpose, not a character", and that register is retired. A face that held still
for half a minute at a time, never noticed a touch and wore the same three
expressions all day read as a portrait, not as company, and company is what the
view is for. The ring and the name still carry the state and the figure below
still carries the count; the middle of the circle is the buddy's, and what it
does there is no longer limited to what a timer needs.

The buddy is one character, everywhere it appears. Its working name is **Pip**.
It may have as many moods, reactions and short appearances as make it feel
alive, provided each one keeps the rules below. Those rules are about the glass,
the palette and the owner's attention, not about how expressive Pip may be.

### What Pip is drawn from

Chosen drawing (candidate A of the plan), with the finish chosen below.

- **Eyes**: two capsules 54 wide and 62 tall, 88 px apart, centred on row 117.
  Taller than wide reads as attentive; large reads as warm, which is the one
  finding on faces that is about the size of the eyes alone.
- **Pupils**: ink discs of radius 15 with a soft 2 px edge, inside each eye
  and kept 3 px clear of its rim. The pupils do most of the looking - up to
  ±9 px sideways and ±6 up or down - while the eye itself takes a share of
  each look (a third while timing, half on standby), so a full look moves the
  pupil 12-13 px across the glass. A whole glowing eye moving 2 px is a
  quarter of a millimetre on this glass; a dark disc moving 10 px inside a light
  one is a look anyone can read from across a desk.
- **Glint**: a paper disc of radius 5, up and left on each pupil, with a 2 px
  second glint low and right. It slides against the pupil by a sixth of the
  pupil's travel, which is the whole of the depth cue and costs one circle.
- **Lids**: drawn last in the ground colour. A top lid whose edge can tilt -
  inner corner lower for effort or crossness, outer corner lower for sleepy or
  sad - made of two triangles; and a bottom lid, a circle rising from below and
  kept to the eye's own box, for the smiling squint. Lids carry most of Pip's
  feeling, which is what lets the mouth stay small.
- **Mouth**: small, 18 px wide on row 160 at rest. It widens into a smile,
  flattens while waiting, opens into an oval for surprise, a yawn or a
  celebration, and may turn down a little for a tired cube.
- **Blush**: two soft ovals below the eyes' outer halves, in the inner-glow
  shade, only in happy moods.
- **Eyebrows** are not part of Pip.

### Finish

The first Pip carried the old face's glow: two hard rings, 7 px at 20 %
towards the accent and 3 px at 45 %. Round a character it reads as a cut-out
outline rather than light, makes every shape look half as big again and turns
the small mouth into a blob; and ink pupils, the ground's own colour, read as
holes. Each of the three is now a choice, all drawn from grown rounded
rectangles and circles, since the panel has no blur:

- **Glow**: stepped (the old one), soft (eight 1 px rings fading out), faint
  (four rings at half strength) or none.
- **Surface**: flat, shaded (a darker crescent along each shape's bottom edge,
  so the eyes read as beads) or rimmed (a 2 px darker edge).
- **Pupils**: ink, tinted (the eye's colour three-quarters of the way to ink),
  iris (a small ink centre in a ring of the 45 % glow shade) or ink with a soft
  2 px edge.

The choice is **faint, shaded, soft edge**: four glow rings 2 px apart reaching
8 px, at 5, 10, 16 and 24 % towards the accent; a shade 32 % towards ink, with
the core drawn 4 px narrower, 8 px shorter and lifted 2 px so the shade shows
as a crescent beneath; and ink pupils with a 2 px edge 55 % of the way from
the accent to ink. It keeps the sense of light that suits the ink glass without
drawing an outline, and costs six palette slots per accent on ink, counted by a
host test. It needs checking on the board at the timer's dim level, where the
outer rings may vanish; if they do, the fallback is no glow with the same
surface and pupils.

On paper there is no glow, since an accent may be a fill there but never a
light: the eyes take a 2 px ink outline over the same shade and core, the mouth
is ink as text on that ground is, and a lowered lid's cut carries the outline
too. That costs three slots per accent. On standby, with no activity to wear,
Pip is the ground's text value on ink and a grey a quarter of the way to ink on
paper.

### The rules that stay

- **Inside the safe circle.** Every mood at its gaze extremes, mid-blink and
  mid-squash, halo included, stays inside `T_SAFE_R_RING` (100 px) on a timer
  and `T_SAFE_R_PLAIN` on standby. Pip at full gaze reaches 88, glow included. The geometry
  lives in `CoreLogic.h` so a host test can prove it, as the face's always did.
- **Few new colours.** The panel's canvas is indexed. Pip is drawn from the
  ground, the accent (or the ground's text value on standby), its glow and
  surface mixes - at most a handful per accent, counted by a host test - and
  paper for the glint. Motion is geometry: lids are ground-coloured
  shapes and nothing fades through intermediate colours, so a mood, a blink or a
  cameo spends no palette slot.
- **It follows the appearance.** Dark: lit on ink, the shapes in the accent with
  its chosen glow (every ring runs over the whole face before the next, so a
  later halo cannot paint over an earlier core). Light: ink on paper, rimmed in the accent softened on its
  outer pass, because an accent sits within a few percent of paper's luminance
  and may be a fill there but never a glow (§3); the pupils are then paper and
  the glint is the accent.
- **The accent belongs to the activity.** On a timer Pip wears the activity's
  colour; on standby, with no activity, Pip is the ground's own text value with
  a grey rim on paper (`FACE_RIM_STANDBY_MIX`). The cube still wears a colour
  only while keeping that colour's time.
- **Rows shared with the timer.** The name stays at `y = 58` (54 in the body face
  under larger text) and the figure at 184, so the slide between the views
  still moves only what is inside the ring.

### How Pip moves

Everything below is a pure function of the time since the view opened and the
times of recent events (a tap, a turn, a mood change), so a slide's frames and
Pip's own frames always agree, and a host test can replay any moment.

- **Never still for long.** While timing, Pip is never visibly still for more
  than 4 s; idle, 6 s. "Visibly" means a move of more than 2 px or a blink, and
  the limit is a host test over a day of simulated time.
- **Looks ease and overshoot.** A gaze move takes about 120 ms, eased out with a
  slight overshoot, rather than arriving in one frame. During it the eyes
  stretch up to 9 % along the move and narrow across it, and settle back.
- **Breath never stops.** A slow sine, 4-7.5 s depending on mood, moves the eye
  height by a pixel or two and the whole face by one. It is snapped to whole
  pixels, so it costs a frame only when a pixel changes - two or three a second.
- **Blinks have three phases.** Close in about a third of the blink, hold, open
  over the second half; the eye widens 6 % as it closes. One blink in five is
  doubled. A view opens on its eyes opening, not on a fixed stare.
- **Anticipation before a big move.** A hop dips 2 px for 80 ms first; a
  celebration bounces; a giggle is a small sideways wiggle that dies away.
- **A tap is answered.** `faceReact()` lays a reaction over whatever Pip was
  doing, blended in over 120 ms and out over 220: the pupils and eyes come to
  the middle to look at the owner, the lids lift, the mouth widens into a
  smile, the blush comes up and Pip hops - 2 px down, then 4-5 up over 300 ms.
  A second tap within 4 s smiles wider and a third giggles (1.3 s, the giggle
  1.5 s). More than six taps in 10 s earn the mock-cross squint instead: lids
  down 30 % and tilted in, the smile gone, the mouth turned down, a short shake
  of the head, 1.4 s. Each ends on a blink. The top of the hop is the highest
  Pip ever reaches, three rows above a resting Pip and well clear of the name,
  and the host test holds every reaction inside the safe circle.
- **Moods blend.** A change of mood interpolates every shape over 300 ms. A
  change of colour does not interpolate - it switches at the halfway point - so
  the blend spends no palette slots.

### Moods

The mood is chosen by one function from what the cube already knows: the state,
how long the timer has run on this side, the time since the last touch, the
battery, whether external power is present and the hour. It adds no flag to the
state machine (CLAUDE.md, *Explicit states*). Each mood is a shape
(`faceShapeFor()`: eye size, lids and their tilt, smile, mouth, blush) and a
motion profile (`faceMotionFor()`: fixation step, how often Pip comes back to
the owner, the eyes' share of a look, blink spacing and length, breath):

| Mood | Shape | Motion |
| --- | --- | --- |
| Working | 54×62, lids 10 %, inner corners a touch low | 1.0 s steps, blinks 5-15 s |
| Deep focus | 54×60, lids 18 %, mouth small and flat | 1.25 s steps, eyes follow less, blinks 6-18 s |
| Final minute | 56×64, lids up, a small smile | 0.8 s steps, rarely back to the owner |
| On a break | the smiling squint and blush | 1.2 s steps, blinks 2.5-8.5 s |
| Low battery | 54×58, lids 28 %, outer corners low, a flat mouth | 1.2 s steps, slower blinks and breath |
| Standby | 52×58, lids up | 1.1 s steps, eyes follow half, blinks 2.5-8.5 s |
| Drowsy | 52×58, lids 38 %, outer corners lower | 1.9 s steps, 420 ms blinks, a deep slow breath |
| Asleep | shut | no gaze and no blinks: the breath only |

Every mood keeps a double blink inside its slot, no two blinks closer than
2.5 s and its longest fixation inside its screen's stillness cap - a
compile-time assertion over the whole list - and the host test holds every
mood, and every blend between two, inside the safe circle. Low battery's eyes
keep the full width: at 52 the outer gaze column clamps a pixel in, and a look
between it and its neighbour falls under what reads as a move. Noticed you,
Celebrating, Surprised and Too many taps are the tap reactions and cameos;
Plugged in is a cameo, and on external power the rest of the moods gain the
resting drift (*Frames*); Waiting has no Pip to draw. The set may
grow; a new mood needs its shapes inside the safe circle and a drawing or a
line on `/help`.

### Cameos

Pip may appear outside its own view for a moment - a finished Pomodoro, a
pick-up, a turn to another side, power arriving (see `PRODUCT_GUIDELINES.md`,
*Cameos*). A cameo is drawn as Pip's view of the screen it stands in front of:
the same ring, name and figure that screen would draw, so the hand-over is a
change of the middle of the circle only. It never lasts longer than 1.5 s, and
the screen behind it is already live.

`AppController::renderCameo()` draws that frame on the calm ground: the ring
(full, for a completion) and the name where the screen has a timer, Pip in the
timer's colour; with no timer under it - standby, the summary - Pip alone in
its standby colour. Tired adds *Battery low* on the figure's row in the 9 pt
face in both text sizes, since the larger face needs 126 px where the row has
108. No dots: a cameo is not a view. Each cameo is a set of target shapes
blended in over 90 ms and out over 150 ms (`faceCameoPose()`), taken from a
Pip already awake rather than one opening its eyes:

- **Celebrating**: the widest smile and the blush, two bounces of 5 and 3 px.
- **Picked up, turned, moved**: eyes 4 px wider and 6 taller, an open mouth
  16 by 17, a 3 px start. Moved is the same start, played 0.8 s into handling
  a cube that has Pip on the glass, at most once every 10 s; a timer lifted from Pip holds Pip through
  the turn's grace for it rather than the frozen digits.
- **Nod**: a small smile and a 4 px dip.
- **Yawn**: eyes shut and an open mouth 20 by 22 while Pip stretches up 2 px,
  then open again.
- **Glance**: the pupils down and aside at the card, and back.
- **Tired**: lids at 45 %, outer corners lower, a flat mouth and one long slow
  blink.
- **Proud**: a content smile, lids at 15 %, the blush and the chin 2 px up.
- **Plugged in**: a contented squint - lids at 42 %, a smile and the blush -
  settling 2 px down and back, when external power arrives on a lit glass that
  is not showing the menu or a calibration. Not at boot: a cube that starts on
  its cable has not just been plugged in.

The open mouth is an oval of `mouthOpen` px by twice `mouthHalf`, drawn in the
mouth's layers and colours, so it spends no colour the stroke does not. The
host test holds every cameo inside the safe circle and clear of the name in
every mood.

### Frames

The face used to cost a frame only when its packed key changed, which made an
idle hour almost free and is also why it looked frozen. Pip keeps the principle
- no frame without a changed pixel - and widens the key: `facePoseKey()` hashes
every field of the pose, so a frame is drawn whenever a look, a blink or a
breath moves a pixel, at most every 33 ms (`FACE_FRAME_MS`) on battery, and
every 20 ms (`FACE_FRAME_PLUGGED_MS`) on external power. On power Pip also
drifts at rest: the pupils move a pixel every 700 ms (`faceWithDrift()`), the
flicker a living eye never stops making, which on battery would be a frame each
and so waits for the cable. Never asleep or with the lids shut. A host test
holds the drift to a pixel, inside the eye, and the plugged-in frame count
under half a steady fifty a second. A host test holds ten minutes of
any mood between 1,500 and 9,000 frames - around two thousand in practice,
against the eighteen thousand a steady thirty a second would cost.
Drowsy and Asleep move less and so draw less, which is what brings a long idle
back towards the old cost.

### Tilt

The pupils lean towards the side of the glass that is low, as a marble rolls,
and the eyes a third as far (`faceWithTilt()`). Gravity is read from the
filtered accelerometer and turned into the drawn picture through the rotation
the panel actually has (`glassGravity()`), so the lean is towards what is low
as the owner sees it, on every wall. Standing on a wall the picture's floor is
always the low edge, so only a roll leans; the up-and-down lean fades in only
once the glass is within about 37° of facing the ceiling, and is whole by 18°,
so a cube held laid back in a hand does not look at its feet.

Nothing leans within 5° of level, so a desk a little out does not leave Pip
looking sideways; the whole 7 px by 30°. The lean eases over about a quarter
of a second and is drawn in whole pixels held with three quarters of a pixel's
hysteresis, so a still cube costs no frames for it and a knock is not a
twitch. The pupils stay inside the eye, clamped to the pose's own size rather
than the mood's, since a breath out makes the eye a pixel shorter. Asleep
nothing leans. A host test builds the picture's right and down in the board's
frame forwards, through the panel's clockwise turn, and checks the inverse on
all four walls and lying flat; another holds every mood, leaning the whole way
in every direction, inside the safe circle and clear of the name.

### The slide

A swipe used to arrive as a cut the moment it was recognised, so the gesture
taught nothing about where the other view was - and the running faces do not
advertise their swipes. Now the picture follows the finger once it is past the
slop, at two pixels per pixel of travel, and the lift decides (`SLIDE_*`,
`swipeCommitsAtLift()` in `CoreLogic.h`):

- **Middle**: the other view comes in from the side the finger is moving
  towards; drag back across the start and it comes from the other side.
- **Top**: the glance's clock face drops in from above and pushes the timer
  down ahead of it.
- **Bottom**: *End this session?* rises from below and pushes the timer up -
  or, on the break selector, the selector, whole, with its ring.

A slow drag commits only past a full fingertip of travel, where the two views
share the glass exactly; short of that it settles back, so a peek is free. A
flick keeps the half-fingertip rule it had. Release eases out over up to
240 ms, cubic, so a let-go reads as the view being released rather than thrown.
A flick or a double tap the loop could not follow still slides, from nothing.

It costs no palette slot - it moves pixels, never mixes them - and nothing while
idle. Each frame is two ordinary renders into the one back buffer, each shifted
underneath by `SlideCanvas`, and one blit; the offset comes from the finger or
the clock rather than a frame count, so a slower board shows a coarser slide,
never a late one. The ring is skipped inside the moving layers and drawn once,
because a partial ring is up to 721 lines. The landing frame is not also dipped
(§10): the eye has already watched the new ground arrive.

### The swing

The panel turns the picture by whole quarters in its own hardware, between one
frame and the next. Roll the cube onto its next wall and the old screen, now
lying on its side, used to be replaced by an upright one in a single frame -
the cube had visibly moved and the picture had jumped to catch up. Now the
picture swings round with it ("The swing" in `CoreLogic.h`):

- **It starts where the eye left it.** The panel takes its new quarter at once
  and the buffer is sent turned back by exactly that quarter, so the first
  frame - already the new screen - stands at the angle the last one did. The
  host test walks every pixel of every pair of turns to hold this.
- **It eases upright** over 280 ms for a quarter and 420 ms for a half turn,
  on the slide's own cubic release, so both motions on the glass land alike. A
  second wall reached mid-swing carries on from the angle the picture is at,
  and a swing never goes the long way round.
- **Only the round glass makes it free of clipping.** A turn about the centre
  keeps the inscribed circle on itself, so a screen that passes the layout
  check at rest passes it at every angle. The corners are not sent at all.

It costs no palette slot - each pixel takes the index of its nearest source
pixel, never a blend (§10) - so the in-between frames are a little rough at the
edges of type, which a quarter of a second forgives. It costs no buffer either:
`SlideCanvas::flushTurned()` samples the finished frame one row at a time on its
way out, in place of the ordinary blit, so the renderers draw upright exactly
as before. Nothing swings in the dark, and the frame sent before deep sleep
always goes out upright, because it is the one the glass keeps.

## Where the tokens live

- Device: `ESP32_S3_Pomodoro/Theme.h` (colour, spacing steps, radii, ring
  geometry, tracking).
  The roles that move between appearances are the `ThemePalette` there, resolved
  through `theme()`; everything else is a constant.
- On-device site: CSS custom properties in the `STYLESHEET` literal in
  `ConnectivityShell.cpp` - `:root` for light and `html[data-theme=dark]` for the
  overrides. The sheet is served from `/style.css` rather than inlined in each
  page, and cached against the firmware version; `scripts/check_theme.py` reads
  it there. The four side accents are the exception and stay on the page, in
  `pageHead()`: they are the owner's settings rather than the product's palette,
  they change without the firmware changing, and an immutable cached file is the
  wrong place for anything that can move under it.
- Installer: CSS custom properties in `web/flash/index.html`. It is a
  pre-setup page with no device to ask, so it has no appearance setting and
  stays on the light palette; the tokens it shares are unaffected by §2b. It
  declares only the colours it uses, so a value there that has drifted from
  `ConnectivityShell.cpp` is a difference and not a leftover. The scale of §1a is
  the exception and is declared whole on both, so either page can reach any
  step.

  Two states are the installer's own. A **refusal** — a browser with no Web
  Serial, a page opened off `https://`, an installer script that never arrived
  — is set in the danger register of §1, which is what that register is for:
  the owner has to read the sentence before they can go on. And the install
  control is a custom element from a CDN, so until the module lands it is
  undefined and its children are plain HTML: a dead button and every refusal at
  once. Both are hidden while `:not(:defined)` holds, the wait is named, and a
  script that has not arrived after six seconds says so — a first-run page that
  answers a press with nothing is the one failure it cannot afford.

- Focus lock: CSS custom properties in `web/focus-extension/lock.css`, light
  in `:root` and dark in `html[data-theme=dark]` as on the device's sheet, and
  the pause page's few in `blocked.html`. It declares only what it uses, like
  the installer, plus the scale whole (§21e).

Change all of them, or it is a regression. A colour added to the on-device site
needs a value in both of its blocks - `scripts/check_theme.py` refuses one that
has only the light half, because CSS drops the other without a word.
