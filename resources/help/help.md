<div style="display: flex; align-items: center; gap: 0.75rem; margin: 1.5rem 0 0.5rem;">
  <a href="https://www.unlikelyware.com" target="_blank" rel="noopener noreferrer">
    <img src="Unlikelyware.png" alt="Unlikelyware" style="width: 56px; height: auto; border-radius: 10px; margin: 0; display: block;">
  </a>
  <h1 style="margin: 0;">KeyboardEDO</h1>
</div>

<p>
  <em>KeyboardEDO runs on macOS and Linux. Shortcuts are written with Cmd, as on the Mac; on Linux, use Ctrl.</em>
</p>

::: {.callout .callout-note .card}
## On This Page
[Overview](#overview) · [Getting Started](#getting-started) · [The Window](#window) · [Edit and Play](#modes) · [Documents](#documents)

**Keyboards —** [Tuning](#tuning) · [Layouts](#layouts) · [Piano and Diamond Piano](#piano) · [Tiled](#tiled) · [Custom](#custom) · [Computer Keys](#computer-keys)

**Playing —** [Playing](#playing) · [Expression](#expression) · [Performance Bar](#performance) · [Arpeggiator](#arpeggiator) · [Scale](#scale) · [MIDI Output](#midi) · [Shortcuts](#shortcuts) · [Troubleshooting](#troubleshooting)
:::

::: {.callout .callout-note .card}
## Overview {#overview}
KeyboardEDO is an on-screen MIDI keyboard controller for **equal divisions of the octave** (EDOs): 12-EDO, 17, 19, 22, 31, 53, or any other from 5 to 72 steps. You play it with a mouse, a trackpad, a touchscreen (several fingers at once; on a Mac, the keys only), or your computer's keyboard, and it sends MIDI to a synth, a DAW, or another app.

It's built on **MIDI 2.0** first. Each note carries its exact pitch (MIDI 2.0's Pitch 7.9), so a 31-EDO step sounds as a 31-EDO step on any receiver that honors it, with per-note pitch bend, per-note controllers and per-note pressure. For MIDI 1.0 receivers it falls back to MIDI 1.0 automatically.

Its keyboards are a standard piano at 12-EDO, a **diamond piano** at other EDOs, **tiled** layouts of diamond or hexagonal keys at any EDO, most of them isomorphic, and **custom** layouts you build key by key. A document holds several layouts, each with its own tuning, so you can switch between them while you play.
:::

::: {.callout .callout-note .card}
## Getting Started {#getting-started}
1. **Choose where notes go.** Click the antenna button at the right of the toolbar, then either pick a destination under **Send to** (a synth, a DAW's input, or a hardware port), or turn on **Publish as "KeyboardEDO"** so other apps can select KeyboardEDO as an input.
2. **Check the badge** in the middle of the toolbar. It shows **MIDI 2.0** or **MIDI 1.0** once notes are going somewhere, and **not sending** until then.
3. **Pick a tuning and layout.** Click **Edit** in the toolbar, open Settings (the sliders button at the far right), set **EDO steps** under Tuning, and choose a **Layout**.
4. **Play.** Click or touch the keys, or turn on **Computer keys** under View and play from your keyboard.

The line under the toolbar sums up what's playing: the EDO, the origin note, the layout, the drag mode and its expression, what's on (strike velocity, the arpeggiator, Latch, Lock), and where notes go. A file error shows at its end, in red.
:::

::: {.callout .callout-note .card}
## The Window {#window}
**The toolbar, left to right:**
- **Unlikelyware logo**: opens unlikelyware.com.
- **KeyboardEDO**, the name: **About KeyboardEDO**, the version (a build off a release's tag adds its commit, as in 0.9.3+4-gabc1234) and links to the source, the downloads and Ko-fi. On the Mac it's also in the KeyboardEDO menu; `keyboardedo --version` prints it.
- **Performance bar**: shows or hides the bar on the left (wheels, knobs, arpeggiator, scale).
- **New**, **Open** and **Save**: documents (Cmd-N, Cmd-O, Cmd-S; Shift-Cmd-S saves as).
- **Layout menu**: the document's layouts. Switching releases any notes held.
- **Edit**: the mode; it reads **Editing** while it's on (see [Edit and Play](#modes)).
- **Badge**: the protocol notes are sent in.
- **Antenna**: where notes go ([MIDI Output](#midi)).
- **Lock**: turns off scrolling and zooming, so a stray swipe can't move the keyboard. Keys still play.
- **Latch**: released notes keep sounding until you turn Latch off or strike them again. Holding Shift while you play latches too. With the arpeggiator on, latched notes stay in its pattern; it can play [those alone](#arpeggiator), leaving the rest of the keyboard to play over them.
- **Arpeggiator**: on or off ([Arpeggiator](#arpeggiator)).
- **Panic**: All Notes Off.
- **Monitor**: the MIDI monitor under the keyboard, a list of every MIDI message sent, as UMP. **Clear** empties it; **Follow** keeps the newest in view.
- **Help**: this page, in a window of its own (F1, or Cmd-?).
- **Settings**: the settings panel on the right.

**The settings panel** has sections that fold by their titles: **Layouts**, **Tuning**, **MIDI**, **Layout**, **Keys** (custom layouts), **View**, **Playing** and **File**. In Play mode it shows only Layouts, View and File.

**Moving around the keyboard:** the scroll wheel scrolls (sideways, when the whole keyboard fits top to bottom), Shift-wheel scrolls sideways, two fingers on a trackpad scroll the way a swipe starts, and Cmd- or Ctrl-wheel or a pinch zooms. Cmd-= and Cmd-- zoom too, and Cmd-0 goes back to 100%. Under **View** in Settings, **Reset View** puts it back, and **−** and **+** zoom. While the keyboard is locked, none of these move it.
:::

::: {.callout .callout-note .card}
## Edit and Play {#modes}
KeyboardEDO has two modes, switched with the button beside the layout menu. It reads **Edit** in Play mode and **Editing** in Edit mode, and KeyboardEDO remembers which you were in.
- **Edit** shows everything: Tuning, MIDI, Layout and Playing settings, managing the document's layouts, and the layout editor for custom layouts. A knob's name in the performance bar becomes a button that chooses what it sends. Use it to set up a document's layouts.
- **Play** hides the setup, leaving the layouts to choose from, the view, the file buttons, and the performance bar (the arpeggiator and scale included). Use it when performing, so nothing gets changed by accident.

In both modes you choose which layout is showing from the toolbar's layout menu, or the list under **Layouts** in Settings.
:::

::: {.callout .callout-note .card}
## Documents {#documents}
A KeyboardEDO document (`.kedo`) holds **several layouts**, each with its own tuning, layout, playing settings, MIDI settings and arpeggiator. It also remembers where notes go, the performance bar's knob assignments and scale, and the notes held when it was saved (latched, or kept by the arpeggiator's Hold), in the order played.
- **Layouts** in Settings (Edit mode): **Add** a new layout after the current one, **Duplicate** it, **Remove** it, rename it (**Name**), or move it **earlier** or **later** in the list with the arrows.
- **File** in Settings: **New**, **Open...**, **Save**, and **Save As...**. Below them is where the document is saved, or "Not saved yet."
- On the Mac a `.kedo` document is one file. On Linux it's a folder, and Open chooses it as a folder.
- Dropping a document on the window opens it.
- The window's title shows the document's name, and **(edited)** when it has unsaved changes.
- KeyboardEDO starts where it left off: the document you had when you quit, saved or not, with the notes you were holding. **New** starts an untitled one.
:::

::: {.callout .callout-note .card}
## Tuning {#tuning}
Under **Tuning** in Settings (Edit mode):
- **EDO steps**: how many equal steps divide the octave, from 5 to 72.
- **Origin note** and **Origin octave** (−1 to 7): the note the tuning is built from, A0 to start with. Its frequency is shown below, from A4 = 440 Hz: A0 is 27.50 Hz.
- **Columns**: for the diamond piano only, which piano key's column each step goes in: **Semitone below** (the 12-EDO note at or below it) or **Nearest semitone**.

Every key's pitch is a number of EDO steps from the origin. At 12-EDO every MIDI note plays. At any other EDO, keys play from the origin up to C8, at most 128 steps, each with its own MIDI 2.0 note number; keys outside that range are drawn grey and don't sound. A lower origin gives a wider range.
:::

::: {.callout .callout-note .card}
## Layouts {#layouts}
Under **Layout** in Settings (Edit mode), choose **Piano**, **Tiled** or **Custom**.
- **Piano** is a piano keyboard at 12-EDO, and the **diamond piano** at any other EDO.
- **Tiled** is a grid of diamond or hexagonal keys. With every generator but Octave columns it's isomorphic: every interval has the same shape wherever you play it.
- **Custom** is a layout of keys placed one by one, made by converting another layout or by adding keys yourself.

**Key shape** draws the diamond piano and tiled layouts with **Diamonds** or **Hexagons**. Every key plays the same note either way; only the shapes change. Hexagons are taller, so fewer rows fit; zoom out to see more. The 12-EDO piano keeps its usual keys.

**Convert to custom** turns the current layout into a custom one, with every key keeping its place, shape, look, pitch, note number and computer key, so it plays just as it did and you can start from a layout that's nearly right. On a custom layout, **Reset keys** puts its keys back as converting made them, in the current EDO: every key in its place at its default size, with its pitch, number and look, and keys you added removed. Undo brings your edits back. (Keys made from scratch ask whether to start from the piano or Tiled.)
:::

::: {.callout .callout-note .card}
## Piano and Diamond Piano {#piano}
At **12-EDO**, the Piano layout is a standard piano keyboard.

At any **other EDO** it becomes the **diamond piano**: each piano key's steps are stacked as diamonds (or hexagons: **Key shape**), so the white and black keys keep their familiar places, and the extra steps of the EDO sit between them. **Columns** under Tuning chooses which piano key each step goes with.

Both can show a scale on their keys ([Scale](#scale)).
:::

::: {.callout .callout-note .card}
## Tiled Layouts {#tiled}
A tiled layout is a grid of diamond or hexagonal keys. With every generator but Octave columns, moving one key **right**, **up-right**, or **up-left** always moves by the same number of EDO steps, so a chord or scale has the same shape everywhere. Its lowest key, the origin note in octave −1, is at the bottom left, and it has as many rows as fit the window.

**Generator** chooses those steps. Each is worked out for the current EDO, and only those that work there are offered:
- **Wicki-Hayden**: right is a whole tone, up-right a fifth.
- **Bosanquet**: right is one step, up-right a fifth.
- **Janko**: right is a whole tone, up-right one step.
- **Harmonic Table**: up-right is a major third and up-left a minor third, so two rows up is a fifth.
- **Guitar (fourths)**: right is a whole tone, up-right a fourth.
- **Default**: right is one step, up-right roughly a fifth. Offered only when none of the above work.
- **Octave columns**: each column holds one note in every octave, two octaves across, with a chromatic zigzag along the bottom. It isn't isomorphic: a chord's shape changes from one column to the next.

As **hexagons** (Key shape), each key also touches its neighbours to the right and left, so dragging across a row glides by the right step.

The steps for the chosen generator are shown under it. **Tile colour** colours the keys by **Note** (one colour per note name), by **Octave**, or not at all (**Off**).
:::

::: {.callout .callout-note .card}
## Custom Layouts {#custom}
A custom layout is a set of diamond or hexagonal keys, each with its own place, pitch, note number and look. Edit one in **Edit** mode, under **Keys** in Settings. While you edit, a click selects a key instead of playing it, sounding it briefly; each change sounds the key briefly too.
- **Select**: click a key; Shift-click to add or remove one; drag across empty space to select every key the rectangle touches (Shift-drag adds them to the selection); click empty space to select none; Cmd-A selects all.
- **Move**: drag the selected keys, or use the arrow keys (Shift moves four times as far). **Snap to grid** keeps keys aligned; **Half steps** snaps to half the grid, between keys.
- **Add key**: adds a key in the middle of the view, or double-click empty space. It's a step above the selected key, if there is one, and the same shape.
- **Snap to grid** follows the shape of the key you move, so hexagons line up as they do in a tiled layout.
- **Duplicate** (Cmd-D) and **Delete** (Delete or Backspace) the selected keys.
- **Undo** (Cmd-Z) and **Redo** (Shift-Cmd-Z or Cmd-Y).

The inspector edits the selected keys:
- **Pitch**: one key's **EDO**, **Octave**, and **Degree** (steps above the origin note), shown as a note name, cents and Hz. With several keys selected, **− step**, **+ step**, **− octave** and **+ octave** transpose them all. Each key keeps its own EDO, so changing **EDO steps** under Tuning doesn't change the keys; it's the EDO new keys get.
- **Note number**: suggested (the nearest free number for the key's pitch) until you type one; **Suggest** goes back to that. A number shared with a key of another pitch is warned of, as they'd sound as one note.
- **Computer key**: click **Assign...**, then press a letter, digit or punctuation key (Escape cancels); **Clear** removes it. Each computer key plays one key.
- **Group** and **Channel**: the layout's (under MIDI), or the key's own.
- **Look**: **Shade** (white or black), **Own colour**, **Shape** (a diamond, or a hexagon with a point or a flat side at the top), **Width** and **Height** (50% to 200% of the shape's usual size), and what its **Label** and the line **Under it** show: text you type, **Name and octave**, **Name**, **Degree**, or **Frequency**.
:::

::: {.callout .callout-note .card}
## Computer Keys {#computer-keys}
Turn on **Computer keys** under View to play from your computer's keyboard. Each key shows the computer key that plays it, named as your keyboard layout names it. Piano and tiled layouts come with a mapping, and converting to custom keeps it; in a custom layout you assign each key yourself.
- **Shift** latches the notes you play, as the Latch button does.
- **Alt** (Option on the Mac) with a key the arpeggiator is playing makes it a rest, or plays it again ([Arpeggiator](#arpeggiator)).
- **Ctrl** with the mouse sends expression for the notes your computer keys are holding, and for latched notes and those the arpeggiator's Hold keeps: move the mouse as you would drag a key ([Expression](#expression)).
- **Escape** releases every note.
- **Space** starts and stops the arpeggiator, if you've ticked **Space starts and stops** ([Arpeggiator](#arpeggiator)).
- With Cmd or Ctrl held, a key is a shortcut, not a note.
:::

::: {.callout .callout-note .card}
## Playing {#playing}
Under **Playing** in Settings (Edit mode):
- **Drag** sets what happens when you drag across keys:
  - **Gliss**: each key you pass over plays, as a glissando. The drag stops at the keyboard's edges, so keys hidden under the side bars don't sound.
  - **Fixed**: the note you struck stays; dragging sends **expression** instead.
- **Glide (Pitch 7.25)**, with Gliss: instead of striking each key, one note's pitch moves from key to key (MIDI 2.0). It lands on each key's exact pitch rather than sliding between them.
- **Horizontal** and **Vertical**: the expression a Fixed drag sends ([Expression](#expression)). A Gliss drag sends none; with Gliss they show under **Ctrl + mouse**, as they're still what moving the mouse with Ctrl held sends (below).
- **Strike velocity**: a key plays louder toward its top and softer toward its bottom, down to the **Minimum** you set (1 to 126). Off, every note plays at full velocity.

Two fingers on two keys that play the same pitch hold one note, which ends when the last finger lets go.
:::

::: {.callout .callout-note .card}
## Expression {#expression}
With **Fixed** drag, moving a finger or the mouse after striking a key sends expression for that note. In either drag mode, so does moving the mouse with Ctrl held, for every note held without a finger or the mouse on it: notes your computer keys hold, latched notes (Shift-click, or Latch), and notes the arpeggiator's Hold keeps, whose expression goes to each step that plays them. It's measured from where the mouse was when Ctrl went down; letting go of Ctrl sets it back to centre, as does letting go of a key, unless the note stays latched or held. **Horizontal** and **Vertical** choose what each direction sends:
- **Horizontal**: Off or **Pitch Bend**.
- **Vertical**: Off, **Controller** (choose its number), **Pressure**, or **Pitch Bend**.

Each has a **scope**:
- **Bend scope** and **Controller scope**: **Per note** bends or changes only the finger's own note (MIDI 2.0 per-note pitch bend and per-note controllers); **Channel** uses ordinary channel messages, driven by the first finger down.
- **Pressure scope**: **Poly** is each finger's own note (polyphonic key pressure); **Channel** is channel pressure from the first finger.

When **Expression as MIDI 1.0** is on (under MIDI), pitch bend and controllers are channel-wide, as MIDI 1.0 has no per-note form for them, and their scopes are set to Channel. Poly pressure is MIDI 1.0 too, so its scope still applies. With **MPE** on, every scope applies: each note has a channel of its own.
:::

::: {.callout .callout-note .card}
## Performance Bar {#performance}
The bar on the left, shown and hidden with the toolbar's Performance bar button, works in both modes. Its sections, **Wheels**, **Knobs**, **Arpeggiator** and **Scale**, fold by their titles, and stay as you leave them.

The wheels and knobs act on the whole channel, like a keyboard's, and are the same for every layout:
- **Bend**: a pitch-bend fader over the bend range set under MIDI. It springs back to the centre when you let go.
- **Mod**: the mod wheel (CC 1).
- **Four knobs**, by default **Timbre** (CC 74), **Pressure** (channel pressure), **CC 71** and **CC 7**. Drag up or down to turn one (Cmd or Ctrl for finer); double-click to set it back. To choose what one sends, right-click it, or in Edit mode click its name: **Sends** a controller (with its **CC** number) or channel pressure, with your own **Label**; **Default** puts it back.

Click the value under Mod or a knob to type one (0 to 127).

The knob assignments are saved with the document. Their positions aren't: nothing is sent until you move a knob, so opening a document never changes your synth's settings.
:::

::: {.callout .callout-note .card}
## Arpeggiator {#arpeggiator}
The arpeggiator steps through the notes you hold (or only those you latch), one at a time, and puts a pink dot on the key it's playing. Its controls are in the performance bar, in both modes; **On**, or the toolbar's Arpeggiator button, turns it on and off.
- **Pattern**: Up, Down, Up-Down, Down-Up, As Played, or Random.
- **Division**: a step's length, from a whole note (1/1) to 1/32, with triplets (1/2T to 1/16T).
- **Tempo**: 1 to 999 beats per minute. Following MIDI clock, it shows the clock's tempo instead.
- **Sync**: **Internal** steps at the Tempo knob's rate; **MIDI Clock** steps on another app's or device's clock (StageHand, a DAW, a drum machine), so the pattern stays locked to it. See [Following MIDI clock](#clock).
- **Gate**: how much of its step each note sounds, 1% to 100%.
- **Octaves**: plays the pattern, then again an octave higher for each octave more (1 to 4).
- **Swing**: every second step comes late; how much of a pair of steps the first takes, from 50% (straight) to 75%. 67% is a triplet feel.
- **Slop**: each step early or late at random, by up to 0 to 50 ms (never more than a quarter of a step).
- **Velocity**: **As played**, **Fixed** at a velocity you set with the knob beside it, or **Random**.
- **Hold**: released notes keep playing, and new ones add to them; click one again to let it go. Turning the arpeggiator off keeps them, silent, to play again when it's back on, and they're still there the next time KeyboardEDO starts. **Clear** lets go of them, and of notes latched with Shift or Latch; so do All Notes Off, Escape, and turning Hold off.
- **Latched notes only** (off at first): the arpeggiator steps through only the notes you latch, with Shift or the toolbar's Latch, and any Hold already keeps. Everything else plays as usual, so you can play a melody over a latched pattern. A note sounds normally while you hold it, and joins the pattern when you let go of it with Shift held or Latch on; click it again to let it go. Hold keeps only notes from the pattern. To try it: turn on **On** and **Latched notes only**, Shift-click a chord, then play over it. The line under the toolbar says "latched only".
- **Space starts and stops** (off at first): tick it to make Space the arpeggiator's start button. Turned on, the arpeggiator then waits, silent, until you press Space, and the line across the top says "stopped"; notes you play meanwhile join it without sounding, so you can set up a chord with Hold. Space starts the pattern from its first step, at once, so you can start it on the beat, and Space again stops it, keeping its notes. This setting is KeyboardEDO's, not the layout's.
- **Rests**: right-click a note the arpeggiator is playing, or press Alt (Option on the Mac) with its computer key, and it becomes a rest: its steps keep their time but play nothing, and an orange slash crosses its key. Do it again to hear it once more. Letting go of the note ends its rest.

As with the knobs, double-click a knob to set it back, and click its value to type one. Each layout has its own arpeggiator settings.

### Following MIDI clock {#clock}
With **Sync** on **MIDI Clock**, steps start on the clock: a 1/16 step every sixth clock, counted from the sender's Start, so the pattern lines up with its bars. A note you play waits for the next step's clock. The sender's **Stop** silences the arpeggiator (the notes you hold or Hold keeps stay), and its **Start** plays the pattern from the beginning. If the clock stops coming, the arpeggiator falls silent until it's back, and the Tempo knob says "waiting" (or "no clock" while there are no notes to play). With **Space starts and stops** ticked, Space and the sender's Start and Stop take turns: Space stops it while the sender plays, and starts it while the sender is stopped, if the sender keeps sending clock then (in StageHand, tick **MIDI clock while stopped** in the beat lights' ⋮ menu, under **MIDI clock ▸**; most DAWs send none, and the arpeggiator waits for it); the sender's next Start or Stop takes over again. Started by Space, the pattern begins at its first step on the next step's clock. Turned on while the sender is stopped, the arpeggiator waits for its Start (or Space); while it plays, it plays at once.

Clock arrives these ways:
- **KeyboardEDO Clock In**: a MIDI port other apps can send clock to. In a DAW, send MIDI clock to it.
- **KeyboardEDO**: while KeyboardEDO publishes (the toolbar's Publish), clock sent to it plays the arpeggiator too.
- **Clock from**: **Clock In port** (the first choice) listens to that port alone; or choose a source to listen to as well, such as StageHand's **StageHand Clock**, a DAW's output port, or a device. Your choice is remembered for this computer, not saved in the document.

From StageHand, open the beat lights' ⋮ menu and its **MIDI clock ▸**: either choose **MIDI clock to: KeyboardEDO Clock In** (or **KeyboardEDO**), or tick **MIDI clock for other apps** there and pick **StageHand Clock** under Clock from. Not both: each clock would come twice, and the arpeggiator would run at double speed.
:::

::: {.callout .callout-note .card}
## Scale {#scale}
The **Scale** section of the performance bar tints the keys of a familiar scale, its key note stronger. The scale's key is the tuning's origin note, so with an A origin, **Dorian** is A Dorian.
- **Scale**: **None**, or one of the modes of the major, melodic minor, harmonic minor and harmonic major scales, the major and minor pentatonics, the whole-tone scale, the three diminished scales (whole-half, half-whole, and from the 2nd, which leaves out the key note, so no key shows stronger), or the blues scale.
- **Map**: how the scale's notes find steps of the EDO: **By fifths** (stacking the EDO's own fifth) or **Nearest** (the step nearest each 12-EDO note). At 12-EDO both give the familiar scale.

It shows on the Piano layout (the standard piano and the diamond piano) only. The scale is saved with the document.
:::

::: {.callout .callout-note .card}
## MIDI Output {#midi}
**Where notes go** is set from the antenna button:
- **Send to**: **None**, or a destination (a synth, a DAW's input, or a hardware port). The menu shows whether each takes MIDI 2.0 or 1.0, and KeyboardEDO sends what it takes. The destination is saved with the document; one that isn't there now shows as **(not found)**, and is opened when it appears.
- **Publish as "KeyboardEDO"**: offers a MIDI source other apps can choose as an input. It keeps the same identity from one launch to the next, and the setting is remembered. On macOS 15 and later it's a MIDI 2.0 (UMP) endpoint that identifies itself to apps that ask; on Linux it's an ALSA sequencer port.

Send to and Publish can both be on: notes go to each.

Under **MIDI** in Settings (Edit mode):
- **Group** and **Channel** (1 to 16): where this layout's notes are sent. A custom layout's keys can have their own.
- **Bend range**: the channel pitch-bend range in semitones (0 to 96, 2 to start with), sent to the receiver when notes start going to it.
- **Per-note bend**: the range of per-note pitch bend (MIDI 2.0), likewise.
- **MPE**: sends MPE, for microtones on synths and in hosts that take only MIDI 1.0 (see below). Off to start with. While it's on, Channel, Expression as MIDI 1.0 and Per-Note Management don't apply.
- **Expression as MIDI 1.0**: sends pitch bend, controllers and pressure as MIDI 1.0 messages, even to a MIDI 2.0 receiver; notes stay MIDI 2.0, with exact pitch. Logic Pro and some other DAWs mishandle MIDI 2.0 bend and controllers, so this is on by default. Turn it off for receivers that handle MIDI 2.0 fully, such as StageHand and Umpire, to get 32-bit and per-note expression.
- **Per-Note Management**: resets a note's per-note bend and controllers when it's struck again (MIDI 2.0). On by default.
:::

<details class="disclosure">
<summary class="disclosure-title subtle">MIDI 2.0, MIDI 1.0, and microtonal pitch</summary>

::: disclosure-content
KeyboardEDO sends each note's exact pitch with MIDI 2.0's **Pitch 7.9** note attribute, so a receiver that honours it plays every EDO step exactly, with nothing else to set up.

**MIDI 1.0 has no way to give one note its own exact pitch.** For microtonal playing, use a MIDI 2.0 receiver, such as StageHand, or turn on **MPE**. Without either, what you hear depends on how the notes get there:

- **Send to** a MIDI 1.0 destination: notes go to the nearest 12-EDO note, a glide strikes each key instead, and per-note expression becomes channel-wide.
- **Publish**, to an app that takes MIDI 1.0 (REAPER, Bitwig): at EDOs other than 12 the notes are wrong, often octaves too high. The published port is MIDI 2.0, where a key's note number only counts steps from the origin and the pitch is sent beside it; the system passes on the number and drops the pitch. Turn on MPE.

**In a DAW**, notes arrive as MIDI 1.0 (REAPER and Bitwig both take MIDI 1.0 from KeyboardEDO). In Bitwig, a note effect such as EDOSpread12, in front of the synth, can make the microtones again from a 12-EDO layout. In REAPER that needs EDOSpread12's own **MPE output** on (from 0.9.4), and MPE in the synth. Logic Pro takes MIDI 2.0, so every layout plays exactly there, and EDOSpread12's AUv2 in a MIDI FX slot keeps its microtones too.

**MPE** (under MIDI in Settings, Edit mode) is the way round that, for a synth that supports MPE. Each note goes out on a channel of its own, 2 to 16, bent to its exact pitch (within 0.3 cents), and glides and per-note expression work too. The badge reads **MPE**. To use it:

- Turn on MPE in the synth as well, as a **lower zone** with a per-note (member) bend range of **48 semitones**, the usual setting. KeyboardEDO sends both when notes start going to the synth, but some synths, Unlikelyware's among them, need their MPE switch turned on by hand. With that switch off, Unlikelyware's synths may still play in tune, as they follow the bend range KeyboardEDO sends, but the **Bend** wheel, and pressure and timbre meant for every note, do nothing.
- Let every channel through: in a DAW, set the track's input to all channels; in StageHand, leave the row's channels at all.
- **In Bitwig**, add KeyboardEDO as an MPE controller, since its Generic ones lose the bends and play the nearest 12-EDO notes. In Settings > Controllers, remove any Generic controller that uses KeyboardEDO, add **Roli > Seaboard GRAND**, and choose **KeyboardEDO** as both its input and its output. On Linux, where Bitwig lists only raw MIDI devices, send KeyboardEDO to **VirMIDI** (see the README's "Playing a DAW on Linux") and choose that port's **Virtual Raw MIDI/1** as the input, and **None** as the output. Set the track's input to **Seaboard GRAND**, and arm the track (its record button, red) or turn its monitoring on. After you change the track's synth, or its MPE switch, the next note played with no others held puts the pitches right; until then notes may play as the nearest semitones.
- Up to 15 notes sound at once. A 16th ends the oldest.

Where the receiver takes MIDI 2.0, leave MPE off: MIDI 2.0 does the same directly, with finer pitch and no limit of 15 notes. Unlikelyware's synths take both.
:::

</details>

::: {.callout .callout-note .card}
## Shortcuts {#shortcuts}

| Key | Action |
|---|---|
| Cmd-N | New document |
| Cmd-O | Open a document |
| Cmd-S | Save (Shift-Cmd-S: Save As) |
| Cmd-= and Cmd-- | Zoom in and out |
| Cmd-0 | Zoom back to 100% |
| F1 or Cmd-? | This help page |
| Escape | Release every note, and what the arpeggiator holds |
| Space | Start or stop the arpeggiator (if **Space starts and stops** is ticked) |
| Shift (while playing) | Latch the notes played |
| Ctrl (with the mouse) | Expression for notes held by computer keys, latched, or kept by Hold |

**Editing a custom layout:**

| Key | Action |
|---|---|
| Cmd-A | Select all keys |
| Cmd-D | Duplicate the selected keys |
| Delete or Backspace | Delete the selected keys |
| Arrow keys | Move the selected keys (Shift: four times as far) |
| Cmd-Z | Undo |
| Shift-Cmd-Z or Cmd-Y | Redo |
| Escape | Clear the selection (and release every note) |
:::

::: {.callout .callout-note .card}
## Troubleshooting {#troubleshooting}
- **Notes are far too high in a DAW.** The DAW takes MIDI 1.0 from the published port, and the layout isn't 12-EDO. Turn on **MPE** under MIDI, so the badge reads **MPE**, and in the synth; see the MIDI 2.0 note under [MIDI Output](#midi).
- **With MPE on, notes are out of tune.** The synth's MPE is off, or its per-note bend range isn't 48 semitones.
- **With MPE on, Bitwig still plays 12-EDO notes.** Add KeyboardEDO there as a Seaboard GRAND, not a Generic controller; see the MIDI 2.0 note under [MIDI Output](#midi).
- **No sound.** Check the badge: **not sending** means no destination is chosen and Publish is off (the antenna button). If you publish, make sure the receiving app has KeyboardEDO selected as an input, and in a DAW that the track is armed or monitoring. If the line under the toolbar says the arpeggiator is **stopped**, press Space, or turn the arpeggiator off.
- **The destination shows "(not found)".** Its device is unplugged or its app isn't running. KeyboardEDO opens it as soon as it appears.
- **An app doesn't see "KeyboardEDO".** An app that was already running when KeyboardEDO started publishing may need to rescan its MIDI devices. In REAPER: Preferences > MIDI Inputs > Reset all MIDI devices.
- **The badge reads "no MIDI output".** The system's MIDI couldn't be reached (on Linux: no `/dev/snd/seq`, or a kernel or alsa-lib without MIDI 2.0 support). The monitor still shows what would be sent.
- **Pitch bend or controllers misbehave in a DAW.** Turn on **Expression as MIDI 1.0** under MIDI.
- **Notes stuck on.** Press **Panic**, or Escape.
- **Microtones play as 12-EDO notes.** The receiver is getting MIDI 1.0. If the synth supports MPE, turn on **MPE** under MIDI; see the MIDI 2.0 note under [MIDI Output](#midi).
- **Keys are grey and don't sound.** They're outside the tuning's range: at EDOs other than 12, keys play from the origin up to C8 ([Tuning](#tuning)).
:::
