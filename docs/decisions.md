# Decisions

Decisions about KeyboardEDO, made 2026-10-09 unless dated otherwise. The
roadmap is [roadmap.md](roadmap.md).

## What it is

A cross-platform MIDI keyboard controller for equal divisions of the octave,
after KeyEDO (Unlikelyware's earlier app, Swift/SwiftUI, macOS and iPadOS; not public). UMP is
its only internal format, and MIDI 2.0 its primary protocol: it uses MIDI
2.0-only features where they help, and makes MIDI 1.0 from them for MIDI 1.0
destinations. KeyEDO's `docs/controller-roadmap.md` lists those features;
this repo implements them.

KeyEDO is the guide for behaviour: what the layouts look like, how touches
play, what the settings are. Its code is not ported line by line.

## Language, build and shared code

- **C++20 and CMake**, as StageHand, Umpire and uw-core, so code can move
  between them.
- **[uw-core](https://github.com/erickampman/uw-core)** is a git submodule at
  `external/uw-core`, pinned to a commit, as Umpire's decisions.md describes.
  The core uses only `uw::ump` (built with `UW_CORE_UMP_ONLY`): `MidiMessage`,
  the status and attribute enums, `scaleUp`, and `downconvert` for the MIDI
  1.0 fallback.
- **uw-core has no UI code.** It is UMP, the CLAP host, and the MIDI and audio
  backends. Umpire's UI is DGL and Dear ImGui from the DPF fork, a separate
  repo (Umpire's decisions.md, "DPF fork"). This app's UI is its own choice
  ("UI", below), and uw-core's part is the MIDI side.
- **uw-core needs an output side.** `uw::midi` has only `MidiInput`. This app
  needs a `MidiOutput` seam: send UMP to a chosen destination, and publish a
  UMP endpoint of its own with a function block (ALSA sequencer:
  `snd_seq_create_ump_endpoint` / `snd_seq_create_ump_block`; CoreMIDI:
  `MIDIUMPMutableEndpoint`, macOS 15). It belongs in uw-core, where StageHand
  and Umpire can use it too (roadmap, milestone 3).

## The core is toolkit-free

`kedo::core` (`src/kedo/`) holds the tuning, the layouts as geometry, the
playing logic and UMP output, with no toolkit types: Umpire's view-model rule.
The UI draws `Key`s and passes pointer events in layout coordinates; the
transport sends what `UmpOutput::take()` returns.

- `Tuning`: EDO, origin, frequencies, note numbers, labels, Pitch 7.9 and
  7.25 encodings.
- `Layout` and its three kinds (below), with `keyAt()` hit-testing.
- `Performer`: KeyEDO's touch handling, once for all layouts. Each pointer is
  tracked by id, so multitouch is the normal case, not an iOS special case.
- `NoteSink`: what is played, before it's MIDI (note on/off, glide,
  expression with or without a note). The `Arpeggiator` is a NoteSink
  between the Performer and the output.
- `UmpOutput`: a NoteSink that makes UMP.

## Layouts

The three KeyEDO keyboards stay:

- **Piano at 12-EDO**: a standard piano (`PianoLayout`), KeyEDO's key sizes.
- **Piano at any other EDO**: KeyEDO's diamond hybrid (`DiamondLayout`). One
  column per 12-EDO semitone holds the steps that fall in it, stacked; black
  columns sit half a diamond up so columns interlock like piano keys; E-F and
  B-C are a white key apart. Semitones with no step (EDOs under 12) keep their
  place. Steps are assigned to semitones arithmetically
  (`floor(12 * step / edo)`), which fixes KeyEDO's grouping under 12-EDO,
  where a skipped semitone shifted the columns after it.
- **Tiled at any EDO**: an isomorphic lattice of diamonds (`TiledLayout`).

### Tiled lattice

KeyEDO's tiling shifted odd rows half a tile right and even rows not at all,
with `step = col * g1 + row * g2`. Then up-right from an even row adds `g2`
but from an odd row `g1 + g2`, so a chord's shape depends on the row it
starts in: not isomorphic. (Visible in KeyEDO's 17-EDO Wicki-Hayden screen:
F2 is +10 up-right of A#1, but D#3 is +13 up-right of F2.)

Here each row is shifted half a tile further than the one below, so tile
`(col, row)` plays `col * right + row * upRight` and every direction has one
interval everywhere: right `right`, up-right `upRight`, up-left
`upRight - right`. The playable keys form a band leaning to one side, with
unplayable tiles drawn grey in the corners, as KeyEDO's.

The presets keep KeyEDO's names, re-expressed for the new lattice:
- Wicki-Hayden: right a whole tone, up-right a fifth, so up-left a fourth (the
  standard hex layout).
- Harmonic Table: up-right a major third, up-left a minor third, so two rows
  up is a fifth (the standard one). KeyEDO's `g1 = maj3, g2 = min3` gave
  up-left a descending semitone.
- Janko: whole tones along a row, each row a step higher.
- Bosanquet and Guitar (fourths): KeyEDO's numbers (right 1 / up-right a
  fifth; right a whole tone / up-right a fourth). **To check** against the
  layouts the author intends.

## Two layouts KeyEDO doesn't have (decided 2026-10-09)

### Octave columns

Each column holds one scale degree in every octave, stacked corner to corner
as the diamond piano's columns: above A-1 is A0. The column up and to the
right holds the next degree (at 12-EDO, A#), and so on.

The first plan (2026-10-09) made it a Tiled generator, up-right 1 and right
2 - EDO, which keeps it isomorphic. Built that way, each column started half
a tile above the one before, so the tile right of A6 was B5. **The author's
layout (2026-10-13) can't be isomorphic**, and is its own `OctaveLayout`:
- Two octaves of columns, one per degree: at 12-EDO A, A#, ... G#, A, ... G#.
  Every other column sits half a tile higher, as the diamond piano's black
  keys, so the zigzag along the bottom is chromatic: A-1, A#-1, ... G#0, A0,
  ... G#1. Column c at level o plays the step c + EDO * o above the lowest.
- So right of A6 is B6 (+2), up-right of A6 is A#6 (+1), straight up an
  octave, and after G#1 comes A1 (down and right of it, in the second octave
  of columns); but up-right of A#6 is B7 (+EDO + 1).
- Levels enough for the first column to reach the last note; tiles without
  a note number are grey.
- It's still the last preset in the Tiled generator list
  (`Generator::octaveColumns`), so documents store it as KeyEDO's do, by
  `selectedPresetIndex`, and KeyEDO's own presets keep their indexes.

### The lowest key, and the default origin (decided 2026-10-13)

- **Every tile layout (Tiled and Octave columns) starts at the origin note
  in octave -1** (`Tuning::lowestStep()`): A-1 with an A origin, C-1 with a C
  one, whatever the origin octave. It's the bottom left key, and the view
  opens on it. At 12-EDO the notes below it (C-1 to G#-1 for A) are no
  longer shown; at other EDOs the keys from it up to the origin are shown
  grey, as they have no note number.
- Not the piano: the standard keyboard keeps its own range, and the diamond
  piano starts at the origin.
- **Note numbers are as before:** at EDOs other than 12, the origin note and
  octave get note 0, and keys past note 127 are grey; 12-EDO keeps standard
  MIDI numbers.
- **The default origin is A0** (27.5 Hz), in the piano's lowest octave,
  instead of A1. A document that names its origin octave keeps it.

### Custom layout

Keys the player places and edits, in the app's Edit mode (not a separate
editor app: decided 2026-10-13, "Documents with several layouts"):
- **Editing:** drag keys to move them (snapping to a grid optional), add,
  delete and duplicate them, and an inspector (ImGui) for the selected key's
  label, colour, shape and size. Start blank or from any layout ("convert to
  custom"). Saved as one layout file in the document's bundle.
- **What a key sends:** a note number, group and channel, and for a Pitch
  7.9 key, its pitch as **EDO / octave / degree** (e.g. 17-EDO, octave 3,
  degree 5), independent of the current tuning, so one layout can mix EDOs.
  Degree 0 is the current tuning's origin note (decided 2026-10-09): with
  the origin at A, 17-EDO / octave 3 / degree 5 is five 17-EDO steps above
  A3. Since each layout now has its own tuning, "the current tuning" is the
  custom layout's own. Kept (the author, 2026-10-13): changing a custom
  layout's origin note or octave transposes every key, as is easy to undo.
- **Note number:** the editor suggests one and the player can override it.
  The suggestion (decided 2026-10-13): the **nearest free** number, the
  nearest 12-EDO note unless another key on the same group and channel has
  it, then the closest unused one. So a receiver that ignores Pitch 7.9
  still plays close to the right pitch, and keys finer than 12-EDO don't
  share a number (MIDI 2.0 would treat them as one note for per-note
  messages).
- **Duplicates** a player makes by overriding a number are left for later:
  the editor will need to warn.
- **Mixed EDOs** (confirmed 2026-10-13): each key keeps its own EDO, octave
  and degree, so changing the layout's EDO never invalidates the keys; the
  layout's EDO is only the default for keys added.
- **Shapes** (2026-10-13): diamond or rectangle, chosen per key; rectangles
  are what a converted 12-EDO piano is made of. No hexagons. (Superseded:
  no rectangles, below, and hexagons since 2026-12-01, "Hexagons".)
- **Selecting:** in Edit mode a click on a custom layout's key selects it
  (Shift adds to the selection) rather than playing it, and auditions it
  (the 400 ms note below; 2026-12-12); holding and gliding are Play mode's. A generated layout's keys still
  play in Edit mode.
- **Snapping:** key centres to a square grid of half a diamond's width (the
  generated diamond layouts' centres lie on it, and their neighbours share
  edges), with a finer half-step grid. Space between keys comes from making
  them smaller, not from spacing the grid.
- **Converting** keeps every playable key's place, shape, colour, pitch and
  note number, so a converted layout plays exactly what it did. In the file
  the layout says it's Tiled (`keyLayoutViewType` 1), with its keys in
  `customKeys`, so KeyEDO opens it as something rather than failing.
- **Reset keys** (the author, 2026-12-12): in Edit mode, under Layout, a
  custom layout's keys can go back to what converting made them: the
  generated layout's places and default sizes, pitches, numbers and looks,
  in the document's EDO now, with its generator, shape and range. Keys
  added are gone; Undo brings the edits back. The layout remembers what it
  was converted from (`customFrom` in the file, "piano" or "tiled", ours);
  keys from scratch, or a file from before, ask which.
- **As built** (session 1, 2026-10-13): `CustomKey` in `LayoutConfig`, so
  editing keys rebuilds the keyboard as any setting does; `CustomLayout`
  (`src/kedo/CustomLayout.*`). Keys of one note number, group and channel
  are one note to the Performer. A key carries its look: a colour (a
  converted Tiled layout's tile colours) or a shade (a converted piano's
  black and white), and two labels, the converted layout's name and
  degree or frequency. Its label ink is dark or light by the fill. A
  converted layout's grey, unplayable tiles aren't kept. Converting keeps
  the view; the Layout menu's "Custom" starts from whatever keys the layout
  had (none at first).
- **New keys keep the view** (the author, 2026-12-12): switching layout,
  converting, a new EDO or key shape, and Reset keys keep the zoom, and the
  key nearest the view's centre is replaced by the new key of the nearest
  pitch at the same place on screen (of several, the one nearest the same
  place in the layout), so roughly the same notes stay in view. It was a
  reset to zoom 1 at the lowest keys, and converting the 12-EDO piano,
  whose diamonds lie elsewhere, left the view on nothing. Keys a different
  size (the piano's 36-point white keys, a diamond's 85) show more or fewer
  notes at the same zoom. Editing a key's values doesn't move the view.
- **No rectangles** (the author, 2026-10-13): custom keys are all diamonds
  (or hexagons, since 2026-12-01: "Hexagons");
  converting the 12-EDO piano gives the diamond piano's arrangement of its
  keys (one each, black half a diamond up), keeping its range and its black
  and white.
- **Labels follow pitch** (the author, 2026-10-13; built in milestone 9):
  a key's label and the line under it each have a *style*: typed text, the
  note's name and octave, the name alone, the degree (1-based) or the
  frequency. All but text are worked out from the key's pitch when it's
  drawn, so they follow any change of it. Converting gives each key the
  styles of the layout it came from ("A" over "110.0" is name over
  frequency); a new key's label is its name and octave; typing a label makes
  it text. The file stores the style (`labelStyle`, `sublabelStyle`) and the
  text only for text.
- **The editor, as built** (session 2, 2026-10-13), in the panel's Keys
  section and on the keyboard:
  - Click selects, Shift-click adds or removes, drag moves (the grabbed key
    snaps, the rest keep their places relative to it), double-click on
    empty space adds a key, a click there clears the selection. Selected
    keys draw on top, and a click finds them first.
  - Keys: Del or Backspace deletes, Cmd/Ctrl-D duplicates (a key to the
    right, numbers suggested afresh), Cmd/Ctrl-A selects all, arrows nudge a
    grid step (Shift: four), Escape clears the selection, Cmd/Ctrl-Z undoes
    and Cmd/Ctrl-Shift-Z (or -Y) redoes. Undo covers keys and selection,
    up to 200 steps, per layout shown (switching layouts clears it).
  - A new key: the selected key's pitch a step up (or the origin note in
    octave 4), in the layout's EDO; its note number suggested; its label its
    note's name.
  - The inspector: one key's EDO / octave / degree (the degree wraps into
    the octave), with its note name, cents and frequency; several keys'
    pitches move together by "- step / + step / - octave / + octave", each in
    its own EDO. Note number (one key's): suggested until typed, "Suggest"
    to go back, and a warning when it's shared with a key of another pitch.
    Group and channel: the layout's or a key's own. Shade, own colour,
    width and height (menus of 50%, 100%, 150% and 200% of the standard
    diamond, 100% the default: the author, 2026-10-13), label and the line
    under it, "Label from pitch". A suggested number and a label that was
    the old note's name follow a pitch change.
  - Auditioning: a pitch, number or route change, or a click selecting the
    key, sounds the key's note for 400 ms through the outputs.
  - While editing keys the view isn't clamped to them (it would slide keys
    from under the pointer, and leave no room to add); Reset View still
    finds them. Snapping is to the grid of half a diamond's width, or half
    that ("Half steps"); off, keys go where they're put.
- **Auditioning** (decided 2026-10-09): changing a key's values in the
  inspector sends that key's note through the configured output, as playing
  it would, so a DAW or synth listening there hears the change and can use
  it. With no output, nothing is sent.

### Keys carry the note they play (done 2026-10-09, roadmap milestone 4)

Both, and the custom layout above all, need keys that aren't steps of one
Tuning. So every `Key` carries a `Note` (`src/kedo/Note.h`):
- `id`: names the note while it sounds. The Performer holds notes by it, and
  NoteSink calls after `noteOn` refer to it. Keys that play the same note
  share it (Tiled's repeated steps); tuning-based layouts use the step.
- `number`, and `group` and `channel` (unset: the output's).
- `pitch`: 12-EDO semitones above MIDI note 0, for Pitch 7.9 and 7.25.

Tuning-based layouts fill it in with `Tuning::note(step)`; the custom layout
will store what the player set. `Key::step` stays, for labels and colours.
`UmpOutput` no longer knows the tuning: everything it sends comes from the
Note. The 12-EDO rule became general: **a note-on carries Pitch 7.9 unless
its pitch equals its number**, so at 12-EDO, and for any custom key set that
way, it's a plain note-on. A MIDI 1.0 destination gets the nearest 12-EDO
note to the pitch. All Notes Off now reaches every group and channel a note
used, as well as the output's.

### The settings follow the layout

Some settings don't apply to every layout: a custom layout can mix EDOs, so
the global EDO, Generator and Tile Color don't apply to it, though the
origin does (it's degree 0). The settings panel shows only what the current
layout uses (done in milestone 6; the custom layout's in milestone 8).

## Note numbers and pitch

As KeyEDO: at 12-EDO, standard MIDI note numbers; at other EDOs, steps are
numbered from 0 at the origin (at most 128), and each note-on carries a Pitch
7.9 attribute with the real pitch. A MIDI 1.0 destination gets the nearest
12-EDO note instead.

## MIDI 2.0 use

What `UmpOutput` sends to a MIDI 2.0 destination (KeyEDO's controller roadmap
items in brackets):
- Note-on with 16-bit velocity and Pitch 7.9 (none at 12-EDO, where the note
  number is the pitch). Velocity is at least 1: a MIDI 2.0 note-on with
  velocity 0 isn't a note-off (KeyEDO's "To check").
- Per-Note Management with Reset before each note-on, on by default, so a
  retriggered note has no per-note bend or controllers left over [5].
- Fixed drag: **per-note** pitch bend, registered per-note controllers (the
  vertical controller number, e.g. 74 Brightness), and polyphonic pressure,
  each finger on its own note [1, 4]. **Each message's scope is chosen
  separately** (decided 2026-10-09): pitch bend per note or channel,
  controller per note (registered per-note controller) or channel (CC),
  pressure poly or channel. Channel-scope messages come from the first
  finger down, as KeyEDO; per-note ones from each finger. Per-note bend and
  controllers need "Expression as MIDI 1.0" off (below); poly pressure
  doesn't, since MIDI 1.0 has it. Documents store `bendScope`,
  `controllerScope` and `pressureScope` ("note" / "channel"), and read the
  earlier single `perNoteExpression` switch. Channel-wide expression, as KeyEDO,
  remains a setting (`perNoteExpression = false`): then the first pointer
  down drives the channel.
- 32-bit channel pitch bend and controllers [6].
- Bend ranges with `setup()`: registered controller 0 and, for per-note bend,
  7 [2].
- Gliss with **glide** (a setting): the struck note keeps its number and its
  pitch moves to each key passed over, with registered per-note controller 3
  (Pitch 7.25), instead of a new note per key [3]. It lands on each key's
  exact pitch; with **Slew** it slides there. The key a glided note was struck
  on, pressed by another finger, plays (2026-12-25): the glided note is first
  struck again under the id of the key it's on. Before, the second finger only
  joined it, silently, and kept it on after the first lifted.
- **Glide slew** (2026-11-23, the `Slew` setting, `glideTime` in the file):
  a glide slides from the note's pitch to the key reached at a steady rate,
  set as the seconds an octave takes (0, the default, is Off: it jumps, as
  before; up to 10). The slider runs from Off at the left to slower at the
  right. It was cents a second at first, which put the slow rates at the
  left, next to Off, and the fast ones at the right: backwards to the
  author, who expected the left end to be nearly Off (changed 2026-11-24;
  a document saved with `glideRate` opens with Slew Off). A
  NoteSink of its own (`Slew`) between the Performer and the arpeggiator
  sends the pitch every 5 ms on the way, timed as the arpeggiator is, on its
  thread. A glide that comes before the last got there goes on from where
  the note is, so a drag across several keys is one slide at the one rate.
  Octaves rather than EDO steps, so a setting sounds the same in every EDO. For
  a MIDI 1.0 destination, each nearest-note change on the way is restruck.
- All Notes Off: a note-off for each sounding note, then CC 123, as KeyEDO.

For a MIDI 1.0 destination it makes MT 0x2 messages: notes at the nearest
12-EDO note with 7-bit velocity, per-note expression moved to the channel
(polyphonic pressure stays per note), registered controllers as CC
101/100/6/38 (uw-core's `downconvert`), and a glide restruck as note-off and
note-on at the nearest note.

The rest of KeyEDO's controller roadmap (endpoint and function blocks,
Product Instance ID, stream configuration, timestamps, Property Exchange,
Flex Data tempo) needs the transport, so it's in the roadmap. Its MPE fallback
(controller roadmap 13) was rejected, then built: see "MPE output".

## The window (decided 2026-10-09, roadmap milestone 6)

- **Toolbar** across the top, as KeyEDO's: Open and Save on the left; the
  protocol badge in the middle (what the destination gets, or MIDI 2.0 when
  only publishing); on the right, routing (a popup: Send to, Publish),
  Lock, Latch, All Notes Off, the monitor and the settings panel.
- **Icon buttons**, drawn with ImGui's draw list (`src/app/Icons.*`) after
  KeyEDO's SF Symbols, rather than an icon font: no new dependency, sharp at
  any scale. Each has a tooltip.
- **Synopsis** under the toolbar: KeyEDO's one line (`Synopsis.*`), with the
  routing added.
- **Settings in a side panel** on the right (the author's choice over a
  modal sheet), so changes can be heard while it's open: Tuning, Layout,
  Playing, MIDI, File, each section showing only what the current layout
  uses ("The settings follow the layout", above).
- **The MIDI monitor is toggleable**, under the keyboard. Whether the panel
  and the monitor are open are preferences, remembered.
- **Scrolling follows the fingers:** SDL's wheel values already carry the
  system's direction ("natural" on the Mac), so the view moves by them, not
  against them.

## Sending MIDI (decided 2026-10-09, roadmap milestone 5)

As KeyEDO's routing menu, through uw-core's `MidiOutput` (`src/app/MidiTargets.*`):
- **Send to** one destination. Its own protocol decides what it gets: a MIDI
  2.0 destination gets MIDI 2.0, a MIDI 1.0 one the fallback. The protocol
  is no longer a setting; the bar shows it as KeyEDO's badge does.
- **Publish** a "KeyboardEDO" source other apps receive from, always MIDI
  2.0 (CoreMIDI converts for MIDI 1.0 receivers such as REAPER). As KeyEDO
  (decided 2026-10-09, after it worked only sometimes with REAPER):
  - it has a fixed CoreMIDI unique ID, "KBED" (KeyEDO's is "KEDO"), through
    uw-core's `openVirtual(name, protocol, persistentId)`, so a host sees the
    same device on every launch instead of a new one;
  - whether to publish is an **app preference**, remembered across launches
    in SDL's per-user preferences folder (`Preferences.h`), not part of the
    document; so once on, the source is there whenever the app runs;
  - an app already running when the source appears may still need to rescan
    (REAPER: Reset all MIDI devices); the Publish tooltip says so.
- Each has its own `UmpOutput`, fed by one Performer through a tee; with
  neither, a preview output keeps the monitor working.
- A destination is remembered by id or name (KeyEDO documents name it):
  if it's missing, it stays chosen, shown "(not found)", and opens when it
  appears. One that disappears is reopened when it comes back.
- Notes go out right after each batch of input events, before drawing.
- Changing the destination, publishing, or the MIDI settings releases what's
  held first, where it was sounding; what's latched or kept by Hold is then
  struck again where it goes now ("Held notes across changes"). Quitting
  sends note-offs and All Notes Off.
- Known gap: the bend-range setup goes out when a target opens, so a
  receiver that connects to the published source later misses it (as with
  KeyEDO). Since milestone 11a a peer that sends UMP discovery to the
  published endpoint gets it again; a plain receiver still doesn't, as
  CoreMIDI says nothing when one connects ("Identity and discovery").
- **On Linux** (2026-10-12, milestone 3b) it's uw-core's `AlsaSeqOutput`, on
  two UMP sequencer clients: "KeyboardEDO" (MIDI 1.0) and "KeyboardEDO MIDI
  2.0". The published source is the port "KeyboardEDO" on the MIDI 2.0
  client, so its id is "KeyboardEDO MIDI 2.0:KeyboardEDO"; ALSA has no
  persistent id, so hosts find it again by that name. Destinations include
  legacy (pre-UMP) clients such as FluidSynth's and `aseqdump`, which count
  as MIDI 1.0 and get ordinary sequencer events from the kernel.
- A MIDI 1.0 receiver of the **published** source, on either platform, gets
  the system's conversion: the note number as sent, without Pitch 7.9 (on
  Linux, `aseqdump` subscribed to it showed note 69 for a 31-EDO C4).
  "Send to" a MIDI 1.0 synth instead, for the nearest note and pitch bend.
- Where the system's MIDI can't be reached (on Linux, no `/dev/snd/seq` or no
  UMP support), the bar says "no MIDI output" and the monitor still shows
  what would be sent.

## Expression as MIDI 1.0 (decided 2026-10-09)

The author had DAWs, Logic Pro first, mishandle MIDI 2.0 pitch bend and
controllers from KeyEDO. KeyEDO's code shows the workaround it settled on
(`sendPitchBend`, `sendCC`, `sendChannelPressure` in KeyboardMIDIManager.swift,
commits "Vertical and horizontal MIDI messages" and "Updates from Polygraph
Modular"): bend and CC always went out as MIDI 1.0 (MT 0x2 in a MIDI 1.0 event
list), even to MIDI 2.0 destinations, "matching what Logic Pro does when
forwarding to an AU plugin"; channel pressure even as raw MIDI 1.0 bytes,
because Polygraph Modular's dispatcher dropped the UMP form. Notes stayed
MIDI 2.0 with Pitch 7.9.

So `OutputConfig::midi1Expression` (the panel's "Expression as MIDI 1.0"):
- **On by default**, so Logic and REAPER work as with KeyEDO. **Off** for
  receivers that handle MIDI 2.0 fully: StageHand and Umpire, where the
  author means to make it work properly. Saved in the document.
- On: pitch bend, controllers, pressure, the bend-range setup (CC
  101/100/6/38) and All Notes Off's CC 123 go out as MIDI 1.0; pitch bend and
  controllers are channel scope (their scope controls are greyed out), driven
  by the first finger. Pressure keeps its own scope: poly or channel. Notes, Pitch 7.25 glides and Per-Note
  Management stay MIDI 2.0.
- CoreMIDI converts the MIDI 1.0 messages for a MIDI 2.0 receiver, so such a
  receiver still sees MT 0x4, converted as from a hardware keyboard (checked:
  the bend-range CCs arrive as a MIDI 2.0 RPN). A MIDI 1.0 receiver (REAPER)
  gets the bytes.
- Not copied: KeyEDO's raw-bytes channel pressure (MIDISend), which existed
  for Polygraph Modular. uw-core's output is UMP only; revisit if a receiver
  drops MIDI 1.0 UMP pressure.

## What the synths do with it (2026-10-12)

The author's CLAP synths (PlainOldSynth, StruckSynth, IFSynth) were brought up to
date with what `UmpOutput` sends, so they are the receivers to test against:
- Pitch 7.9 notes; notes matched on note number, channel and group.
- Registered controllers 0 and 7 set the channel and per-note bend ranges, per channel, and survive a
  host's `reset()`. With no registered controller 7 the per-note range is the channel's (M2-104
  §4.2.12), so at KeyboardEDO's defaults (±2 and ±2) the "known gap" above is harmless: a synth that
  connects after the setup still bends the right amount.
- Per-note pitch bend, after the synth's glide, and Pitch 7.25 (registered per-note controller 3) as
  an absolute pitch for the sounding note, which both bends offset. Per-Note Management Reset clears
  both, as the reset before each note-on intends.
- A MIDI 2.0 note-on with velocity 0 is a note-on in all three now. Keep the velocity floor of 1
  anyway: with velocity → loudness on, a velocity of 0 is silent.
- Polyphonic pressure and per-note controller 74: PlainOldSynth routes them as modulation sources and
  StruckSynth to its Expression panel; IFSynth doesn't use them yet.

## MPE output (decided 2026-12-22)

KeyboardEDO can send MPE: the **MPE** switch under MIDI (`OutputConfig::mpe`,
`mpe` in the file, per layout), off by default. This reverses "No MPE" (below)
for KeyboardEDO, on a user's request: many synths and hosts take only MIDI
1.0, and there no EDO layout but 12 played in tune: rounded to 12-EDO through
"Send to", and from the published source at the wrong notes altogether (below).

- **MIDI 2.0 stays the main path.** MPE is never chosen automatically, and
  MIDI 1.0 receivers still get the plain fallback without it.
- **A DAW that takes MIDI 1.0 from the published source needs it** at any EDO
  but 12: the system's conversion keeps the note number, which counts steps
  from the origin, and drops Pitch 7.9 ("Sending MIDI", above). At
  31-EDO from C0, middle C arrives as note 124. Found in REAPER by the author
  (2026-12-23), and measured over CoreMIDI: with MPE on, the same keys arrive
  within 0.3 cents. The help said "the nearest 12-EDO note" for both; now it
  tells them apart.
- **Bitwig needs an MPE controller entry** (found 2026-12-23, 6.1.4 on the
  Mac): its Generic controllers don't turn on MPE, so the nearest keys play
  without their bends. Its Roli Seaboard GRAND script fits what KeyboardEDO
  sends (master channel 1, +/-48 semitones), and a track then plays 31-EDO in
  tune. A Bitwig controller script of KeyboardEDO's own would save the user
  that; not written. On Linux (2026-12-23) the same entry works with
  VirMIDI's Virtual Raw MIDI/1 as its input and None as its output.
- **The setup goes out again** on a note struck while nothing sounds in its
  zone, at most once a second (`UmpOutput::kSetupRepeat`). Bitwig on Linux
  (6.1.4, 2026-12-23) loses it: after the track's synth changes, or the
  synth's MPE switch does, notes play as the nearest keys unbent until the
  setup arrives again. Found by the author with PlainOldSynth and
  StruckGaussian; playing only the setup into VirMIDI put it right, twice.
  The synths default to +/-48 on member channels anyway, so it's likely
  Bitwig's. The Mac doesn't show it: there, switching synths keeps MPE
  working, and the synths' MPE switch makes no difference in Bitwig, as it
  sends them CLAP note expressions. On Linux the switch mattered, so Bitwig
  there seems to send the synth MIDI instead, or to lose the zone with VirMIDI
  between. A silent
  zone is the safe moment, as the setup's MPE Configuration Message resets a
  receiver's zone; held notes keep the old setup until they're released. Once
  a second, because an arpeggio's steps would otherwise each carry the 52
  messages, more than a DIN cable carries at speed.
- **The encoder is uw-core's `MpeEncoder`**, so EDOSpread12 (its "Later" list)
  can use it: a lower zone, master channel 1, members 2-16; the nearest key
  and a bend at +/-48 semitones (0.6-cent steps), sent before the note on.
- **All MT 0x2, whatever the destination's protocol**, so it works through
  StageHand (MIDI 2.0) to an MPE synth.
- **A 16th note ends the oldest** rather than sharing a channel, which would
  put both notes out of tune.
- **Glides are bends**; one that goes past 48 semitones from its key is struck
  again there. Per-note bend, controllers and pressure go on the note's
  channel, channel-wide ones on the master, so all three scopes apply.
- **A note's own channel is ignored** (custom layouts), its group isn't: each
  group in use is a zone.
- MIDI Tuning Standard SysEx is still rejected.

## No MPE (decided 2026-10-11; reversed for KeyboardEDO 2026-12-22, above)

KeyboardEDO doesn't send MPE, in any mode. It mainly drives the author's own
MIDI 2.0 stack (PlainOldSynth and the other synths, StageHand, Umpire), and
two aims set the line: push toward MIDI 2.0, and keep support for transitional
MIDI 1.0 schemes small. The policy across the projects is to support no MPE
feature that MIDI 2.0 duplicates: the synths accept MPE as a compatibility
input, StageHand passes it through, Umpire converts it to MIDI 2.0 on input,
and nothing originates it.

- **The MIDI 1.0 fallback stays minimal**, as described under "MIDI 2.0 use":
  notes at the nearest 12-EDO note, expression on the channel. A MIDI-1.0-only
  synth therefore plays EDO layouts rounded to 12-EDO (by "Send to"; not from
  the published source). That's accepted.
- **Rejected: the MPE fallback** (KeyEDO's controller roadmap 13): rotating
  notes across channels with a bend each, so microtonal playing works on
  MIDI 1.0 synths. It's the scheme MIDI 2.0's Pitch 7.9 and per-note pitch bend
  replace.
- **Rejected: MIDI Tuning Standard SysEx** (per-key retuning for MIDI 1.0
  synths). Not MPE, but another MIDI 1.0 workaround for what Pitch 7.9 does,
  with the same support cost.
- **Unaffected: "Expression as MIDI 1.0"** (above). It works around DAWs that
  mishandle MIDI 2.0 bend and controllers; it doesn't spread notes across
  channels.

## Documents (decided 2026-10-09, roadmap milestone 5)

(Superseded in part by "Documents with several layouts", 2026-10-13: a
document becomes a `.kedo` bundle of layouts. What follows is the single-file
KeyEDO format, which becomes one layout's file and what KeyEDO imports read.)

- **KeyEDO's JSON, KeyEDO's field names** (`src/kedo/Document.*`, with
  nlohmann/json as a shallow submodule pinned to v3.12.0). All 25 of the
  author's KeyEDO documents open.
- Missing fields keep defaults and bad ones are clamped, so any KeyEDO file
  opens. Fields this version doesn't use (hover expression, the
  arpeggiator's rate source) are kept and written back unchanged.
- Every key KeyEDO reads is written, with KeyEDO's defaults where we have no
  value, so KeyEDO can open our files. Our own fields (`glide`, `glideTime`,
  `perNoteExpression`, `perNoteManagement`, `bendRange`, `perNoteBendRange`,
  `locked`, `pianoLowest`, `pianoHighest`) are extra keys, which KeyEDO
  ignores.
- Open, Save and Save As use SDL3's native file dialogs, also on Cmd/Ctrl-O,
  S and Shift-S. The window title shows the file and "(edited)". There's no
  "save changes?" on quit yet.

## Documents with several layouts (decided 2026-10-13, roadmap milestone 8a)

A document is a **set of layouts chosen in advance**, switched between while
playing, rather than one layout reconfigured on the fly. The author's
reasons: a player wants several keyboards in one document, and a document
mixing "fixed" and custom layouts is only odd if they're different kinds of
thing. They aren't: a fixed layout's keys are generated from a few settings
(EDO, generator, origin), a custom one's are stored, and both are a set of
keys that carry their notes (milestone 4).

- **A `.kedo` document is a folder** (a bundle), as StageHand's `.rack`:

  ```
  Set A.kedo/
    document.json      format, version, the layouts in order, which one is
                       showing, the MIDI destination
    layouts/
      wicki-31.json    one file per layout
      my-hex.json
  ```

  `document.json` has `"format": "keyboardedo-document"` and a `version`; a
  newer version is refused, not guessed at. Each layout is its own file, so
  a layout can be copied between documents by copying the file, and diffs
  stay readable. On macOS the app's `Info.plist` will declare `.kedo` a
  package, so Finder and the file dialogs treat it as one file (once the Mac
  app has a bundle); on Linux it's a folder.
- **Each layout has its own tuning**, layout settings (kind and generator,
  or a custom layout's keys) and playing and MIDI settings (drag,
  expression, velocity, group, channel, bend ranges): a document can hold a
  12-EDO piano and a 31-EDO Wicki-Hayden. A layout file uses KeyEDO's field
  names, so it is shaped like a KeyEDO document.
- **Per document:** the MIDI destination. Publish stays an app preference.
- **Saving is safe**, as StageHand's: a complete new bundle is written next
  to the old (`X.kedo.tmp`), then swapped into place.
- **KeyEDO documents still open:** a `.json` file opens as an untitled
  document with one layout. Saving it writes a `.kedo` bundle; the `.json`
  is never written back. (Today's single-file documents, milestone 5, are
  KeyEDO's format, so they open the same way.)
- **Play and Edit modes.**
  - Play: the keyboard and a selector for the document's layouts. The
    tuning and layout settings are hidden, so nothing changes by accident
    mid-performance. Switching layouts releases held notes (the author's
    choice), then sends the new layout's setup (bend ranges) as a target
    change does.
  - Edit: add, remove, rename, duplicate and reorder layouts; change a
    layout's settings; "convert to custom"; and (milestone 8b) edit a custom
    layout's keys.
  - The Lock button stays what it is: no scrolling or zooming, in either mode.
- **Not a separate editor app** (the author, 2026-10-13): editing needs the
  same drawing, Performer and output as playing, and belongs in the same
  window as a mode.
- Later: switching layouts by computer key or MIDI program change.
- As built (2026-10-13): Edit or Play is an app preference, remembered,
  Edit at first. A layout's name is its file's `name` key (KeyEDO ignores
  it); a file without one is named after the file. Layout files are named
  from their layouts' names ("Wicki 31" -> `wicki-31.json`, a second of the
  same name `-2`), rewritten in full on every save. Which layout shows is
  saved, but switching isn't an edit (no "(edited)" in the title).

## Computer keyboard (decided 2026-10-13, roadmap milestone 9)

- **No QWERTY region.** KeyEDO's outlined region moved with the arrow keys
  is too confusing (the author). Instead the player **assigns a computer
  key to a note key**. On a custom layout there's no region and no border.
- The arrow keys stay the custom layout editor's (nudging keys).
- **Converting keeps them** (the author, 2026-10-13): a note key's computer
  key before Convert to custom is still assigned after it, and can be
  changed. So generated layouts have assignments of their own (a default
  mapping), which converting copies onto the custom keys.

Settled at the start of milestone 9 (the author, 2026-10-13, taking each
recommendation):
1. **Assigning:** in the inspector, "Computer key: [Q] Assign... Clear".
   Assign waits for the next key pressed; Escape cancels. A computer key
   belongs to one note key, so assigning one that's taken moves it. Only a
   custom layout's keys are assigned; a generated layout's mapping is fixed,
   and changing it means converting to custom.
2. **Default mappings**, from the origin note in octave 3 unless said:
   - 12-EDO piano: the trackers' two rows. Z X C V B N M are white keys from
     C3, S D G H J the black; Q W E R T Y U I O P [ ] white from C4, 2 3 5 6
     7 9 0 = the black. A note key holds one computer key, so the rows can't
     overlap as FL Studio's do: the Z row stops at B3, and , . / L ; are
     unused.
   - Diamond piano and Octave columns: consecutive steps zigzag across a
     pair of rows, Z S X D C F ... / ' (20 steps), then on across Q 2 W 3
     ... ] (23 steps): any EDO, and Octave columns' bottom zigzag is already
     in step order (each pair is one level of its columns, the next pair
     two levels up).
   - Tiled: the computer keyboard's staggered rows as the lattice. Z is on
     the tile of the origin note in octave 3 (the leftmost one with the
     other three rows above it, so the mapping is in view when the layout
     opens), A up-left of Z, S up-right, and so on up the Q and digit rows,
     so a chord has one shape anywhere.
3. **Octave shifting** the mapping: later.
4. **Hover expression:** while computer keys hold notes, holding Ctrl
   (Control on the Mac) and moving the mouse drives their expression as
   Fixed drag would (horizontal and vertical controls, per note or channel
   by their scopes), measured from where the mouse was when Ctrl went
   down. Releasing Ctrl or the key resets it, as lifting a finger does.
5. **Edit mode:** computer keys play there too, also on a custom layout
   whose keys a click selects, to hear a layout while editing it.

How it's built: a computer key is its **physical position** (the USB HID
usage, which SDL's scancodes are), so a mapping is the same shape on QWERTY,
AZERTY or Dvorak; the key shows the character the system's keyboard layout
gives it. Files name it as the W3C `code` does ("KeyQ", "Digit2",
"BracketLeft"). Letters, digits and the punctuation in the four rows can be
assigned. Nothing plays while a text field has focus, and Cmd/Ctrl
shortcuts aren't notes.

As built (2026-10-13):
- Each key shows its computer key, small, at the bottom of the key (on the
  piano above the C's name), as the system's keyboard layout names it. A
  View checkbox, "Computer keys", hides them; it's an app preference.
- Duplicating a custom key doesn't copy its computer key (one note key
  each). A file that puts one computer key on two keys keeps it on the
  first.
- On the diamond piano the zigzag plays consecutive steps, but as steps
  stack in columns there, it doesn't look like a zigzag on the screen.
- Hover expression uses the Playing section's Horizontal and Vertical
  controls, now shown in Gliss mode too. Releasing a key resets its own
  note's expression, and the channel's if it was the last one held.
- In Gliss mode those controls sit under a "Ctrl + mouse" heading with a
  line saying a Gliss drag sends none of them (the author, 2026-11-10), so
  they don't look like they should change a drag. Left enabled, not
  disabled, as hover expression needs them in either mode.
- Hover expression drives every note held without a pointer (the author,
  2026-11-10): computer keys' notes, latched notes (Shift-click, Shift on
  a key's release, or Latch), and, while the arpeggiator is on with Hold,
  its pool, through the app's `Performer::setHoverAlso`. The arpeggiator
  already keeps per-note expression per pool note and gives it to each
  step. Each note gets it once; a note under a finger or the mouse is left
  to the pointer. Releasing Ctrl resets them all; a key let go resets its
  note only if nothing else (another key, a latch, Hold) still holds it.
  With every note gone, releasing Ctrl resets the channel alone.
## Arpeggiator (decided 2026-10-15, roadmap milestone 10)

KeyEDO's `ArpeggiatorEngine`, as `Arpeggiator` (`src/kedo/Arpeggiator.*`), a
NoteSink between the Performer and the outputs. Off, it passes every call
through. On, the notes played are a pool it steps through, one note at a
time. Settled with the author at the start:
- **Hold is KeyEDO's:** released notes stay in the pool and new ones add to
  it; it empties only when the arpeggiator is turned off, by All Notes Off
  or Escape, on a new layout or tuning, or (our addition) when Hold is
  turned off, which drops the notes only Hold was keeping, as a pedal would.
- **Octave span is KeyEDO's:** the pattern, then the pattern again an octave
  up for each octave more (Up-Down at 2 octaves is up-down, then up-down an
  octave higher).
- **Controls:** an Arp button in the toolbar, and an Arpeggiator section in
  the panel, shown in Play mode too: pattern, division and tempo are played
  with.
- **Per layout:** each layout file has its own, under KeyEDO's field names
  and values (`arpIsEnabled`, `arpPattern` "Up-Down", `arpDivision` "1/8T",
  `arpBpm`, `arpGate`, `arpOctaveSpan`, `arpVelocitySource`, `arpHold`), plus
  our `arpFixedVelocity`. `arpRateSource` stays an extra (only "Internal").
  So the toolbar button, as Lock, edits the layout.

As built (2026-10-15):
- KeyEDO's six patterns, ten divisions, gate (1-100% of a step, a hard end so
  notes never overlap), octaves 1-4, velocity as played, fixed (a 7-bit
  setting, 64 by default, near KeyEDO's 0x7F00) or random (KeyEDO's range),
  tempo 1-999 bpm.
- **Patterns go by pitch**, not note number, so a custom layout's numbering
  doesn't reorder them. Up-Down and Down-Up don't repeat their ends. Random
  is shuffled afresh each round.
- **The first note plays at once**, and the steps count from it. As the rest
  of a chord arrives, the pattern carries on after the step played last,
  rather than playing the first note again.
- **A tempo change keeps the phase:** the next step comes a new step's length
  after the last. A stall of more than a step (the computer busy) carries on
  from now rather than playing the missed steps at once.
- **Octave copies are the layout's own notes:** the key with that pitch +1200
  cents on the same group and channel, so 31-EDO's copy of n93 is n124
  (checked in the monitor). Past the layout's keys, 12 is added to the
  pitch and number.
- **Expression:** the channel's passes through. A note's own (Fixed drag
  per-note bend, controllers, poly pressure) goes to its step while that
  sounds, and is sent again after each of its later note-ons, as Per-Note
  Management resets it. A glide moves the held note's pitch, and its
  sounding step's.
- **Turning it on or off** releases what's held first, through the path it
  was played on, so nothing is left stuck (KeyEDO's reason for its All
  Notes Off there). Turned on, the notes latched straight out are latched
  again into the pool. Turned off, those latched through it are **parked**:
  silent, drawn latched as what Hold keeps is, and latched into it again
  when it's turned on, so a pattern needn't be pressed again. Striking a
  parked key plays it, and it's no longer parked. Clear, All Notes Off and
  Escape let them go; documents save them.
- Auditioning in the custom layout editor goes straight to the outputs, not
  through the arpeggiator.
- **Drawing:** the key the step is playing, a played note or an octave
  copy, gets a pink dot, edged dark, over the key's own colour, drawn after
  every key so it shows on latched (yellow) and black keys too; notes only
  Hold keeps show latched (2026-10-27; at first only octave copies had the
  dot, and a played note under Hold, already latched, showed nothing).
- **Swing and slop (2026-10-27, our own):** swing as a drum machine's, the
  share of a pair of steps the first takes (50% straight to 75%; 67% a
  triplet feel), so every second step, counted from the first note, comes
  late. Slop moves each step after the first early or late at random, by up
  to 0-50 ms, held to a quarter of a step so fast tempos keep the steps in
  order; timing only, not velocity (Random velocity covers that). Both work
  from a straight grid, so a tempo change still keeps the phase, and a gate
  is a share of the time until the next step, so a swung step's shorter
  gap shortens its note. Saved per layout as `arpSwing` (0.5-0.75) and
  `arpSlop` (ms); KeyEDO ignores them.
- **Timing: a thread of its own.** The frame loop waits for vsync, so
  stepping from it would put up to a frame (~16 ms) of jitter in every step.
  The arpeggiator has no timer: it's given a clock and says when it next has
  something to do (`nextEvent()`); the app's thread waits until then on a
  condition variable, calls `advance()` and sends. One recursive lock guards
  what both threads touch (the Performer, arpeggiator, outputs and monitor):
  the main thread holds it while handling events and building a frame, not
  while rendering or presenting, so a step can wait at most for one frame's
  build. MIDI timestamps (milestone 11) would let steps be sent ahead and
  land exactly.
- **Rests (2026-11-17, our own):** a note in the pool can be made a rest:
  its steps, and its octave copies', keep their time and play nothing.
  Right-click its key toggles it, or Alt (Option) with its computer key,
  as both were free (Shift latches, Ctrl is hover expression, Cmd/Ctrl
  shortcuts). Its key gets an orange slash, edged dark: corner to corner,
  edge to edge on a diamond, and across the part of a white piano key the
  black keys leave. The rest goes with the note: letting it go (striking it
  again, Clear, Hold off) ends it. Saved with the held notes, as a fourth
  element (`[id, velocity, latched, true]`).
- **Latched only (2026-12-26, our own):** `ArpConfig::latchedOnly`, the
  "Latched notes only" checkbox, saved per layout as `arpLatchedOnly` (off
  by default). Only latched notes are in the pool; others pass straight
  through, tracked in a list of their own (`direct_`). The Performer says
  what's latched (`NoteSink::latched`), as a latch taking over a finger's
  hold sends no note message. A note sounds straight while held, then ends
  and joins the pool as it's latched; one restored latched never sounds
  straight first. Hold keeps only what's in the pool: notes it already
  kept stay, and latched ones stay when Latch is turned off. A step landing
  on a note being played straight (an octave copy) is silent, so its
  note-off can't cut the finger's note. Switched while playing, held notes
  move to where they belong. Space stops only the steps. Tests:
  ArpeggiatorTests (`latchedOnly*`).
- Not done: Flex Data tempo, and latching a new chord on a fresh press.
  MIDI clock: below, "Following MIDI clock".

## Following MIDI clock (decided 2026-12-18)

The arpeggiator can take its time from MIDI clock, so it plays with
StageHand (whose clock out was built the same day), a DAW or a drum machine.
KeyboardEDO follows; it doesn't send clock.

- **Per layout, `arpRateSource`:** KeyEDO's field, whose only value was
  "Internal", now "Internal" or "MIDI Clock" (`ArpConfig::sync`). KeyEDO
  can't read "MIDI Clock"; compatibility isn't a goal.
- **Steps start on clocks:** a step every `clocksPerStep()` clocks (24 a
  quarter: 1/16 is 6, 1/8T is 8), counted from Start, so the pattern lines
  up with the sender's bars, and nothing drifts: no tempo is estimated to
  place a step. A note played waits for the clock that begins the next step
  (Internal plays the first at once). Each clock's capture time, carried onto
  the steady clock, is its step's time.
- **The measured tempo** (clock intervals, smoothed over about ten) is used
  only for what falls between clocks: the gate's length, swing (odd steps of
  the clock's grid come late by the swing's share) and slop. The Tempo knob
  shows it, greyed.
- **Transport:** Start restarts the pattern at the next clock; Stop silences
  it, keeping the pool (pressed, Hold's, rests); Continue carries on from
  where Song Position put it. A source that never sends Start, Stop or
  Continue plays on its clocks alone. No clock for half a second (the sender
  quit, a cable out): silent until clocks come back. Space shares the
  transport's switch: below, "Space and the sender's transport".
- **Input:** `ClockInput` (src/app), its own uw-core MidiInput: a virtual
  destination, "KeyboardEDO Clock In" (MIDI 1.0: clock is the same in both),
  and a source chosen by name in the bar ("Clock from"), kept in the
  preferences as `clockSource`, the machine's wiring, not the document's.
  Opened the first time a layout chooses MIDI Clock, then kept, so ports
  don't come and go under a DAW. KeyboardEDO's own published source isn't
  offered (StageHand once offered its own inputs as clock destinations).
  Only system messages are taken: a loop back from our own output is harmless.
- **The published endpoint too (2026-12-18):** on macOS a UMP endpoint is a
  source and a destination of the same name, and the destination
  "KeyboardEDO" sat in StageHand's clock menu doing nothing (it only
  answered discovery). uw-core's `MidiOutput::setEndpointSink` now passes
  whatever else comes to an endpoint (CoreMIDI's callback; on ALSA, port 0)
  to a MidiSink; MidiTargets hands it ClockInput's, with a queue of its own
  as it's another thread. "KeyboardEDO Clock In" stays, for when
  KeyboardEDO doesn't publish. Two KeyboardEDOs publishing share the name,
  and a sender picks one.
- **Threads:** messages arrive on the MIDI thread into a lock-free queue,
  which wakes the arpeggiator's thread; it drains the queue before stepping.
  The MIDI thread can't take the play lock, so a wake can slip between the
  drain and the wait: while the input is open, the thread also looks every
  2 ms.
- Tests: ArpeggiatorTests (`clock*`: steps on clocks, tempo, Start/Stop,
  Song Position, clocks alone and lost, swing, Internal ignoring them),
  DocumentTests, ViewTests (the synopsis says "MIDI clock").

## Space stops and starts the arpeggiator (decided 2026-12-17)

Asked for while testing 0.9.3 with StageHand: Space did nothing. It wasn't a
shortcut nor an assignable computer key, and the arpeggiator could only be
turned on and off. It runs on its own Tempo; no host or StageHand transport
reaches it (MIDI clock and Flex Data tempo are on the roadmap). Settled with
the author:
- **Space stops and starts the steps**, not the On switch: turning the
  arpeggiator on or off releases what's pressed, and Space is pressed while
  keys are held. Stopped, its note ends and the steps wait; the pool keeps
  its notes (pressed, and kept by Hold) and takes new ones in silence, so a
  chord can be set up with Hold and launched. Started, the pattern begins at
  its first step, at once (as the first note does), so it can be started on
  the beat by ear.
- **Only while the arpeggiator is on**; otherwise Space does nothing. Not
  while typing, nor with Cmd or Ctrl.
- **Turned on, it waits for Space** (the author's, 2026-12-17): Space is
  then its start button, so the On switch, the toolbar button, a layout or
  document with it on (restored Hold notes too) leave it stopped, and
  Space starts it on the beat without a stop first. Ticking the box while
  it plays leaves it playing.
- **It stays stopped** through Clear, Escape, All Notes Off and the changes
  that carry held notes over. The stopped state isn't saved.
- **Shown** by "stopped" at the end of the synopsis's Arp part, and by the
  pink dot going (nothing is sounding); the pool's keys stay drawn as held.
- **A checkbox, "Space starts and stops"**, in the Arpeggiator section under
  On, Hold and Clear. An app preference (`spaceStopsArp`), not per layout,
  as it's about the computer's keyboard. **Off at first** (the author's):
  ticked, the arpeggiator is silent until Space, which would puzzle anyone
  who didn't know. Clearing it starts a stopped arpeggiator, as nothing
  else could, and turning the arpeggiator on starts it at once again.
- With an external clock later, its own start and stop would drive the
  arpeggiator; Space stays the way to do it by hand. (Settled the next day:
  "Space and the sender's transport".)

## Space and the sender's transport (decided 2026-12-18)

Found testing MIDI clock with StageHand: with StageHand stopped, Space
couldn't start the arpeggiator, and while it played Space only muted it. Space and the transport were two gates in series, both
needed. Settled with the author (option 2 of three; the others were
documenting the two gates, or ignoring Space when synced):
- **One switch, the last command winning.** Synced, the sender's Start and
  Continue start the arpeggiator, its Stop stops it, and Space toggles it:
  all set `stopped()`. So Space starts it on the clocks while the sender is
  stopped, and the sender's next Start (from the top) or Stop takes over.
  Stopped by the sender, the synopsis says "stopped", as for Space.
- **On the grid:** started by Space, the first step waits for the clock
  that begins a step, counted from the sender's last Start or Song
  Position (the count runs on through Stop), so it stays on the sender's
  steps, if not its bars.
- **Turning it on, or choosing MIDI Clock,** with a sender whose transport
  has been seen: stopped if it's stopped, playing if it plays, whatever
  "Space starts and stops" says, so its Start alone is enough. Gear that
  sends only clocks: as the preference says.
- **Back to Internal,** a stop the sender gave goes, unless "Space starts
  and stops" is ticked (Space can start it then). Internal, the transport
  changes nothing.
- **No clock, no steps:** started by Space with no clock coming in, it
  waits for one, as the Tempo knob says. StageHand, as most DAWs, sends
  none while stopped, so this needed a sender that keeps clocking. Playing
  on its own tempo meanwhile was considered and turned down (the author's,
  2026-12-18): KeyboardEDO stays a follower, and StageHand got an option,
  "MIDI clock while stopped" (off at first, saved in its rig), that keeps
  the clock going after Stop.
- **Clearing "Space starts and stops"** starts a stopped arpeggiator, as
  before, even while the sender is stopped: it plays on the clocks until
  the sender's next Stop.
- Tests: ArpeggiatorTests (`clockSpaceAndTransport`,
  `clockTransportOnTurningOn`; `clockStartStop` now expects `stopped()`).

`Arpeggiator::setStopped`, `stopped()` and `setStartsStopped`; tested in `ArpeggiatorTests`
(`stopping`) and the synopsis in `ViewTests`.

## Identity and discovery (decided 2026-10-15, roadmap milestone 11)

Settled with the author before the milestone:
- **The Product Instance ID is per installation:** made once and kept in
  the app's preferences, beside Publish. A host (Umpire, StageHand, a DAW)
  that saved a route to KeyboardEDO finds it again whichever document is
  open, and opening a document never changes the device a host sees. The
  cost: another machine is another installation, so a project moved
  between the Mac and the Linux PC finds KeyboardEDO by name, or is
  reconnected by hand. A per-document ID, overriding it, can come later if
  several documents are to be routed separately.
- **The function block follows the document:** one output block,
  "Keyboard", spanning the groups the document's layouts use (each layout's
  group, and a custom key's own), so hosts are offered only groups that
  carry notes. A block is one contiguous range, so groups 1 and 5 declare
  1-5. It's the whole document's span, not the showing layout's, so
  switching layouts in Play mode doesn't change the device; it's updated
  when a document opens or a layout's group changes, and so is not marked
  static. Channels aren't part of a function block. To check: how Umpire,
  StageHand and Logic take a block changing.
- **CoreMIDI's endpoint API goes in uw-core as Objective-C++:**
  `MIDIUMPMutableEndpoint` and `MIDIUMPMutableFunctionBlock` exist only for
  Objective-C (`__OBJC2__`, checked in the macOS 26.2 SDK), so uw-core gets
  its first `.mm` file, built on Apple only, behind the C++ `MidiOutput`
  seam, where StageHand and Umpire can use it too. To check: the endpoint
  makes its own source and destination, so publishing moves from
  `MIDISourceCreateWithProtocol` to the endpoint's source; whether its
  unique ID can still be the fixed "KBED"; and using its destination for
  stream configuration.

Done on the Mac 2026-10-15 (roadmap milestone 11a; uw-core `5cf9aad`):
- **Publish is a UMP endpoint.** `MidiTargets` publishes through uw-core's
  `MidiOutput::openEndpoint`: name "KeyboardEDO", the installation's
  Product Instance ID (16 random hex digits, `productInstanceId` in the
  preferences file, made on first launch; a `--snapshot` run makes its own
  and saves none), MIDI 2.0 only, and the block "Keyboard" (output, UI hint
  sender) over `groupSpan(document)`. No SysEx manufacturer ID of our own,
  so device identity is zero but for the version (0, 1, 0, 0).
- **The fixed unique ID stays.** The endpoint's source takes "KBED" as
  `MIDISourceCreateWithProtocol`'s did, and keeps it when the endpoint is
  remade. A MIDI 1.0 receiver of it still gets CoreMIDI's conversion.
- **A block change remakes the endpoint.** On macOS 26.6 other apps never
  see a change to an enabled `MIDIUMPMutableEndpoint`'s blocks:
  `reconfigureWithFirstGroup`, renaming, and `registerFunctionBlocks`
  between `setEnabled:NO` and `YES` all change only our own process's
  copy, and other processes get "updated" notifications with the old
  values. Stream messages sent on its source don't help either (CoreMIDI
  takes them in only as the endpoint goes). Only a new endpoint shows the
  new span, so `setFunctionBlocks` makes one, same name and unique ID;
  apps connected to the old one connect again, as after a relaunch (a host
  that remembers the unique ID). Rare, as the span is the whole document's:
  only opening a document or changing a group moves it, and then held notes
  are ended first and the setup sent again.
- **CoreMIDI doesn't answer discovery for an app's endpoint**, and doesn't
  itself discover it: a peer's Endpoint Discovery reaches our destination
  callback and nothing goes back. So uw-core answers (`ump::answerDiscovery`:
  endpoint info, device identity, name, Product Instance ID, a stream
  configuration of MIDI 2.0 without timestamps, block info and name) on the
  endpoint's source, which every receiver of it hears.
- **Block numbers differ.** CoreMIDI's API numbers the registered block 1
  (`functionBlockID`); in-band, UMP's first block is 0, and that's what the
  answers use, so a raw-UMP peer and a CoreMIDI host each see it the way
  they expect.
- **The bend-range gap, half fixed.** Each answered discovery counts
  (`MidiOutput::inquiries`), and `MidiTargets::poll` sends the setup again
  when the count moves: a UMP-aware peer that asks gets it. A receiver that
  only connects (REAPER, kedo-midi-listen) still misses it: CoreMIDI has no
  notification of a connection to a source. 11b's Stream Configuration
  doesn't change that; on Linux the sequencer announces subscriptions, and
  there it's fixed (below).
- **A process started after the endpoint may not list it.** A fresh
  process's `MIDIUMPEndpointManager` showed no endpoints at all (none of the
  Network MIDI 2.0 session's either) within 3 seconds, while one already
  running got "added" at once. To look at with a real host (Logic,
  Umpire), and whether hosts take the remade endpoint well.
- **On Linux (2026-10-19, uw-core `5325edd`), the gap is closed.**
  `AlsaSeqOutput::openEndpoint` makes the endpoint a sequencer client of
  its own (`AlsaSeqEndpoint`): the kernel keeps one endpoint per client, on
  port 0, and the output's two clients have ports already. So `aconnect -l`
  shows a third "KeyboardEDO" client, type UMP-MIDI2, with "MIDI 2.0"
  (port 0) and "Group 1 (Keyboard)"; the other groups' ports are there but
  can't be connected. The kernel holds the endpoint and block info, which
  `/proc/asound/seq/clients` shows. uw-core counts each receiver
  subscribing in `inquiries()`, so `MidiTargets::poll` sends the setup
  again with no ALSA code here: `aseqdump -u 2` subscribed to Group 1 got
  the bend-range RPN at once, before any note. A block change is made in
  place (uw-core sets the kernel's info itself; alsa-lib's helpers can't
  change a block), so receivers stay subscribed, unlike CoreMIDI; uw-core's
  test checks that, not yet by hand. It needs alsa-lib 1.2.13 (Ubuntu
  24.04 has 1.2.11: there it's `openVirtual` as before).

## Performance bar (decided 2026-10-17, roadmap milestone 12)

Controller knobs, and the arpeggiator moved out of the Settings panel, in a
**performance bar docked on the left of the window**, like a keyboard's
wheels. Settled with the author:
- **Outside the canvas, the same in every layout.** A tiled grid fills the
  view and scrolls every way, so there is no fixed spot beside the keys, and
  anything floating over the grid would hide tiles and catch Gliss drags.
  The canvas gets the width that's left. A toolbar button shows and hides
  the bar.
- **Contents, top to bottom:** a spring-return pitch-bend fader and a mod
  wheel (CC 1) side by side; four assignable knobs in two columns; then the
  arpeggiator, its whole section as it was in Settings. The Arp toolbar
  button still turns it on and off, and the Settings panel loses its
  Arpeggiator section. Shown in Play and Edit modes, as the arpeggiator's
  controls already were.
- **Default assignments:** CC 74 (Timbre), channel pressure, CC 71
  (resonance) and CC 7 (volume). The first two drive the Timbre and
  Pressure sources in IFSynth and PlainOldSynth. Each knob can be set to
  another CC (0-127, with a label) or to channel pressure. The last two
  are named by their numbers, "CC 71" and "CC 7" (the author: resonance
  and volume aren't what every synth does with them); the first two are
  "Timbre" and "Pressure".
- **Assignments are saved per document**, not per layout: switching layouts
  doesn't change what the knobs send. (The arpeggiator stays per layout, as
  before.)
- **Positions aren't restored.** Knobs keep their place while the app runs,
  but nothing is sent until one moves, so opening a document never changes
  the synth.
- **Channel-wide, never MPE** ("No MPE"): knobs send channel CCs and
  channel pressure, MIDI 2.0 at 32 bits, or downconverted for a MIDI 1.0
  receiver as everything else is. The bend fader sends channel pitch bend
  over the output's bend range.

Settled when it was built (2026-10-17, milestone 12):
- **Group and channel:** the showing layout's, where its notes go. The bar
  sends to the outputs directly, past the arpeggiator: its messages are
  channel-wide, not notes.
- **A drag and a knob on the same message:** the last one to move wins, as
  two hardware controllers on one CC would. Nothing arbitrates.
- **20 em wide** (15 until 2026-12-18, when the arpeggiator's Sync and Clock from combos crowded it), with a title bar and close box as the Settings panel has.
  It scrolls when the window is short. The monitor sits under the keyboard,
  between the bar and the panel.
- **Sections open and close by their titles** (2026-10-27), as Settings'
  do, so a short window has room for the ones played with (the
  arpeggiator's swing and slop made the bar taller). Which are open is a
  preference, not part of the document: it's about the screen, not the
  music.
- **The bend fader and mod wheel are dragged, not clicked to a place:** a
  drag moves them by as much as the pointer moves, wherever they're
  grabbed, so a click doesn't jump the pitch. Knobs turn by dragging up or
  down (160 points end to end); a double click puts one back where it
  starts. Where a knob starts (it sends nothing until moved): volume at
  100, pressure at 0, other CCs at 64. A knob whose assignment changes goes
  back to its start, sending nothing.
- **Assigning a knob:** a right-click on the knob opens its assignment (CC
  or channel pressure, a label, Default), in Play mode too: a right-click
  can't happen by accident while playing, and the author looked for it
  there. In Edit mode a click on the knob's name opens it as well. Saved in `document.json` as `knobs`; a
  document without them, or a KeyEDO file, gets the defaults. The format
  version stays 1, since older readers ignore the key.
- **A Gliss drag stops at the keyboard's edges**, so keys scrolled under the
  bar (or the panel or monitor) don't sound; the note stays on the edge
  key. A Fixed drag's expression isn't limited this way.
- The toolbar's bar button is at the far left, over the bar, as Settings'
  is at the far right. The bar is open at first (`barOpen` in the
  preferences).

## Identity and help (decided 2026-10-18, roadmap milestone 13)

KeyboardEDO has run as a bare binary with no icon, no About box and no help
beyond README and `--help`. Settled with the author:
- **Help is a bundled `help.html` opened in the default browser**
  (`SDL_OpenURL`), as the synths' help pages are HTML: the same on both
  platforms, and no WebView in an SDL/ImGui app. A keyboard-shortcuts page
  with it; tooltips stay for quick lookups. *Changed 2026-11-17:* the bundled
  page is `help.md`, shown in an ImGui window of the app's own (uw-core's
  HelpPanel), as every Unlikelyware product now shows its help: no browser,
  and no web server in the process (Linux's snap browsers needed one, uw-core's
  HelpServer, which is gone). The help window stays inside the app's, not a
  second OS window: its title bar is kept on screen (uw-core `0fdfb18`), so
  it can't be dragged where it can't be dragged back (2026-11-17).
- **The icon is KeyEDO's** (three diamond keys and a wave) **in an "Ember"
  palette**: pink, orange and yellow keys on a plum background, chosen to sit
  with Unlikelyware's warm colours and to tell it apart from KeyEDO's blues.
  (First decided as a drawing of the diamond tiles; the author chose KeyEDO's
  design instead, 2026-10-18.) Its source is `resources/KeyboardEDO.icon`, an
  Icon Composer document, which the Mac build compiles with Xcode's `actool`
  into `Assets.car` (the macOS 26 icon, with its dark and tinted variants)
  and an `.icns` for older macOS. On Linux it's flat PNGs from 16 to 512 px
  (`resources/linux/icons`, made from the same art by
  `tools/make-linux-icons.sh` and committed, so the build needs no
  ImageMagick): the art in a rounded square (corners 18% of its side) with a
  6% margin, as GNOME and KDE icons are, and no shadow. The `.desktop` entry
  and icon are named `com.unlikelyware.keyboardedo`, the app ID SDL gives the
  window (`SDL_SetAppMetadata`), so Wayland docks match the window to the
  entry; on X11 the window also carries the 256 px icon itself
  (`SDL_SetWindowIcon`).
- **The toolbar starts with the Unlikelyware logo and a two-colour wordmark**,
  as the plugins' top strips do, sized to the toolbar's icon row (asked for
  2026-10-18). The two colours are blues, "Keyboard" a pale steel blue and
  "EDO" ImGui's accent, not the plugins' tan and terracotta: the keyboards'
  backgrounds and most controls are blue, and the warm colours stood apart
  (the author's call). The logo keeps its own colours.
  The font is Karla, a sans with some character, not the plugins' Almendra:
  as the only serif in the app it looked out of place (the author's call).
  The logo is a 144 px copy of the plugins' PNG, loaded with SDL's own PNG
  loader; the font ships with its OFL text.
- **An About box**: name, version, Unlikelyware (its logo, as in the synths),
  the MIT license, a Ko-fi link, and the installation's Product Instance ID.
- **Packaging**: a macOS `.app` bundle declaring the `.kedo` document type,
  with SDL's open-file event handled; a `.desktop` entry and PNG icon on
  Linux. Signing and notarization wait for the release work.

## Look and feel (decided 2026-10-18, roadmap milestone 14)

The performance bar and Settings were ImGui's stock controls, unlike the
plugins' panels (PlainOldSynth's especially). Settled with the author:
- **The plugins' shapes and shading, in KeyboardEDO's colours** (the
  author's call: the colours are the app's own, not the plugins'). The knob
  is PlainOldSynth's (`src/UI/Knob.hpp`): a sphere glowing in its section's
  colour, bright at the centre and fading at the rim, a brighter core, a
  faint rim, a soft glint at the top left, and a white dot for its place; a
  caption above, tinted toward the colour, and the value in a dark box
  below. Sections are the plugins' group boxes: a rounded box a shade
  lighter than the panel, its title in the section's colour.
- **The colours** are the app's: panels in Custom's dark slate, sections a
  step toward the piano's slate, value boxes and slots darker still (the
  keys' outline slate), borders in the diamonds' slate, faint. The bar's
  wheels and knobs glow in the wordmark's pale steel blue; the arpeggiator
  in a pressed key's pink; Settings' titles, ticks and what's on or active
  in the accent blue of "EDO". (The arpeggiator was first to be the icon's
  Ember orange; the pink is the app's own warm colour.)
- **A linear slider**, which the plugins didn't have in this look
  (IFSynth's `Slider.hpp` is a plain track and handle): a recessed slot,
  lit in the colour from its rest to its value with a faint glow either
  side; the rest marked across the slot when it's not at an end (bend's
  centre); the thumb a small sphere, the knob's body, with a white dot. It
  is vertical when taller than wide. A drag moves it as far as the pointer
  moves, so a click never jumps it. Bend and Mod are sliders (bend still
  springs back); Settings' Strike velocity minimum is a horizontal one.
  Written down here so the plugins can take it up.
- **The arpeggiator's tempo, gate and octaves are knobs**, three across,
  like the four above them; Pattern, Division and Velocity are dropdowns
  with their captions above, the plugins' way. A Fixed velocity is a knob
  beside Velocity. Tempo turns evenly through ratios (1 to 999 bpm, 120 at
  a double click); octaves stop at 1 to 4.
- **Values**: the knobs' boxes show 0 to 127, the arpeggiator's in their
  units, Bend's in semitones over the bend range. Clicking a box types a
  value (Tempo especially). Ctrl or Cmd while dragging is ten times finer,
  as in the plugins.
- **The font is DejaVu Sans**, the plugins', in the bar and Settings
  (their titles too); the toolbar, keys and monitor keep theirs. It's a
  Latin subset (`resources/fonts/DejaVuSans-Latin.ttf`, 56 KB, with the
  flat, natural and sharp signs), under DejaVu's licence
  (`resources/fonts/DejaVu-LICENSE.txt`, which ships with it).
- Settings' sections stay collapsible, as they were; the bar's don't
  collapse.
- The widgets are `src/app/Widgets.{h,cpp}` (`kedo::app::ui`), ImGui only:
  the plugins draw with NanoVG, so the design is shared, not the code.
- **It's the house look** (the author, 2026-10-18): StageHand and Umpire
  should have it too, wherever they can, each in its own colours. Each has
  a todo (StageHand's MILESTONES M4; Umpire's roadmap,
  milestone 4, and MILESTONES M2).

## KeyEDO compatibility is not a goal (decided 2026-10-13)

The author: there's no need to support KeyEDO in any way. Matching KeyEDO's
Tiled presets, layouts or behaviour isn't a reason for a choice any more,
and later work needn't keep KeyEDO able to read KeyboardEDO's files. What
was built for it (KeyEDO's field names in layout files, importing its
`.json` documents, the presets' order) stays until there's a reason to
change it; whether to drop any of it is the author's call.

## Behaviour kept from KeyEDO

Gliss and Fixed drag; latch with Shift, and the Latch toggle (turning it off
releases the latched notes); striking a latched note releases it; strike
velocity (top 12% of a key loudest, falling to a minimum at the bottom);
expression over 150 points of drag; gliss holds the note across the diamond
layout's gaps (KeyEDO on the Mac). Two pointers on two tiles that play the
same step hold one note, which ends when the last lets go.

### Background colours (2026-10-16)

KeyEDO's backgrounds were dark grey behind the piano and near-white behind
the diamonds; the first was dull and the second too bright. The diamonds now
sit on a slate blue between their black and white keys, outlined in dark
slate so the white keys keep an edge; the piano on a darker slate of the same
hue; Custom on a darker slate still, light enough that its black keys show.
The tiles share the diamonds' slate. Keys with no note (Tiled's grey tiles,
Custom's unplayable keys) are drawn partly transparent, so the background
shows through them.

## UI: SDL3 and Dear ImGui (decided 2026-10-09)

The author chose SDL3 with Dear ImGui over DGL, NanoVG and ImGui (Umpire's
stack):
- SDL3 gives multitouch on Linux (X11 and Wayland), Windows and iOS/Android
  touchscreens, trackpad pinch on the Mac, and pen pressure, all of which a
  keyboard controller needs. pugl has no touch events and no iOS.
- This app hosts no plugins, so it doesn't need DGL's plugin-editor
  embedding, the reason Umpire uses it.

How it's set up:
- **SDL 3.4.18 and ImGui 1.92.9b are git submodules** (`external/SDL`,
  `external/imgui`), pinned to releases like uw-core, and built by our CMake
  (SDL statically, without audio or camera). `KEDO_SYSTEM_SDL=ON` uses an
  installed SDL3 instead. `KEDO_APP=OFF` builds only the core and its tests.
- **Rendering: SDL_Renderer** through ImGui's `sdlrenderer3` backend. The
  keyboard is drawn into ImGui's background draw list, so there is one
  renderer and one draw pass.
- **Only `src/app/` knows SDL and ImGui.** The core supplies the geometry
  (`Layout`), the view transform (`Viewport`), colours and labels
  (`KeyStyle`), and monitor text (`UmpText`).
- **Input:** touchscreen fingers go to the Performer by finger id; the mouse
  is pointer 0. SDL's mouse copies of touches (`SDL_TOUCH_MOUSEID`) are left
  to ImGui, so panels still work by touch and no note is played twice.
  On the Mac, SDL 3.4's Cocoa backend skips direct (screen) touches, and
  macOS gives them only to a gesture recognizer, so `src/app/MacTouch.mm`
  adds one to SDL's view and pushes each touch as an SDL finger event
  (device `mac::kTouchID`), not patching SDL. With the recognizer there,
  macOS makes no mouse clicks from the touches, so nothing is played twice,
  but ImGui gets nothing from them either: the panels need the trackpad or
  mouse (accepted 2026-11-17). Fingers macOS takes for a gesture of its own
  (three landing together, after about 260 ms) and fingers down when the
  window loses focus are cancelled, so no key stays held.
  Touches are told apart by identity with `isEqual:`, as NSTouch.h says, and
  each gets an id of our own; one whose recognizer fails is cancelled then
  (2026-12-25). macOS also has a press-and-hold recognizer of its own, for context
  menus (`_NSContextMenuPressGestureRecognizer`): a finger still for about 0.7 s set it off, and ours then heard nothing more, lifts
  included, so notes stuck on until the window lost focus. It now has to wait
  for ours to fail, and `checkTouches()`, each time round the event loop,
  cancels the fingers down if ours has been stopped anyway (2026-12-26).
  `KEDO_TOUCH_LOG=1` prints every touch on stderr, with resets
  and ends that match no finger down.
  Trackpad fingers (indirect touch devices) are ignored: they have no place
  on the screen. Wheel scrolls, Ctrl or Cmd with the wheel zooms, and a
  trackpad pinch zooms (SDL 3.4's pinch events). Lock stops both. A
  keyboard that fits the window's height scrolls sideways with a plain
  wheel; a taller one (Octave columns) scrolls vertically, and sideways with
  Shift held. Zoom buttons by Reset View, Cmd/Ctrl = and -, and Cmd/Ctrl 0
  for zoom 1 zoom about the keyboard's centre (2026-10-13: the author found
  no way to scroll Octave columns sideways or zoom with a plain mouse; the
  panel now says how).
  A trackpad's two-finger scroll (2026-12-03: the author found it poor) moves
  the view as far as the fingers, with no turning to sideways: the wheel's
  30 points a unit made it race at three times the fingers, and turning only
  the events with no sideways part made it stutter. Each gesture keeps to
  the axis it started on (`ScrollAxis.h`, taken from Umpire's grid, at the
  author's suggestion: scrolling both ways at once still felt odd). SDL doesn't say which device scrolled, so on the Mac
  `MacTouch.mm` notes macOS's `hasPreciseScrollingDeltas` for each scroll
  (a trackpad or Magic Mouse); elsewhere every scroll is a wheel's.
- **Fonts:** ImGui's built-in vector font, and Cousine (from ImGui's
  `misc/fonts`, embedded at configure time) for the MIDI monitor.
- **Redraw on demand:** the loop waits for events, draws a few frames after
  each, and draws every frame while a pointer is down.
- **Linux** (first built 2026-10-12, Ubuntu with GCC 15): SDL is built with
  both X11 (XInput2 multitouch) and Wayland (libdecor for window
  decorations), and picks Wayland when the session has it;
  `SDL_VIDEO_DRIVER=x11` forces X11. The app code needed no changes. The
  packages SDL needs beyond a desktop's usual X11 ones are in the README.

## Working method

As uw-core and Umpire: one milestone per session, about a day each. Each
starts by reading this file and the roadmap. Tests are silent. The author
commits to `main`; ask before pushing, and push uw-core before a pin that
points at it (`git push --recurse-submodules=check`).

**uw-core changes are made in a clone of uw-core itself, never in
`external/uw-core`** (decided 2026-10-09). Each clone is its own repository,
so a commit made in the submodule doesn't show in the other clone until it
goes through GitHub; one working clone avoids that. Commit, test and push
there, then move the pin here:

```bash
git -C external/uw-core pull
git add external/uw-core
git commit
```

The submodule is only ever a checkout of a pushed commit.

## Scale highlight (decided 2026-10-25)

An optional scale tints the keys it holds, chosen from a **Scale section at
the bottom of the performance bar**: a scale ("None" for no highlight) and how
it maps into the EDO. Settled with the author:
- **Its key is the origin note**, not a menu of its own: the menu reads
  "A Dorian" for an A origin.
- **NoteGran Chords' scales and mapping** (its core/Scales), so a scale looks
  the same in both: familiar scales stored spelled on the chain of fifths,
  mapped By fifths (the EDO's own fifth) or Nearest (the step nearest each
  12-EDO note). At 12-EDO both give every scale its familiar notes, so Map is
  disabled there.
- **Nearest is the default** (and what a saved scale without a map reads as):
  a highlight is mostly for finding a familiar scale on an unfamiliar
  keyboard, and with Nearest semitone columns every scale note lands in its
  own named column. By fifths is there for the EDO's own version of the
  scale. NoteGran Chords should default to Nearest too, so the two agree; it
  is still By fifths there (noted in its docs/design.md, "Map").
- **The Piano layout only, for now**: the 12-EDO piano and the diamond piano.
  On Tiled and Custom the section is disabled.
- **A fill**: teal, pale on white keys and deep on black, stronger on the key
  note; pressed and latched still show over it. (A border was tried and the
  fill read better.)
- **Per document**, as the knobs, saved in document.json by the scale's name,
  so adding a scale to the menu moves no saved choice.
- **29 scales** (decided 2026-11-04): NoteGran Chords' 25, then the three
  diminished scales and Blues, as EDOSpread12 has them, so all three products
  share one list: Diminished (whole-half) C D Eb F Gb Ab A B, Diminished
  (half-whole) C Db Eb E F# G A Bb, Diminished (from the 2nd) Db D E F G Ab
  Bb B, and Blues C Eb F Gb G Bb. All three diminished sets are there because
  the origin isn't always in the scale: **from the 2nd leaves out the key**,
  so its origin is unmarked and no key is the stronger Tonic. (A scale holds
  up to 8 degrees.) The menu is tall enough for all 30 entries unscrolled.

## Diamond piano columns (decided 2026-10-25)

Which 12-EDO semitone's column a diamond piano step goes in is a setting of
the layout, **Columns, in the Tuning section** (the diamond piano's only):
- **Semitone below** (the default, KeyEDO's): the semitone at or below the
  step, so 19-EDO's D (189 cents) sits in C#'s column.
- **Nearest semitone**: the nearest, so that D sits in D's column and a scale
  highlight lands on the keys a pianist expects. A step exactly halfway
  (24-EDO's quarter tones) goes in the lower column, as with Semitone below.

Saved in the layout file as `diamondColumns` ("below" or "nearest"), a key
KeyEDO doesn't read and ignores.

## Hexagons (decided 2026-12-01)

The generated diamond layouts can be drawn as hexagons instead: a layout
setting, **Key shape** (Diamonds or Hexagons, in the Layout section), for
Tiled (Octave columns included) and the Piano at any EDO but 12. The 12-EDO
piano keeps its rectangles. Saved as `tileShape` ("diamond" or "hexagon");
a file without it is diamonds.

- **Same notes, same lattice.** Only the geometry changes: every key plays
  what it did, and the computer-key mapping is the same.
- **Tiled: pointy-top hexagons.** The lattice was already a hex lattice in
  axial coordinates (each row shifted half a tile). A hexagon is as wide
  across its flats as a diamond is across (the author: keep the spacing),
  so x is unchanged and rows are 1.5 R apart instead of kHalfDiag (R, the
  radius, = 2 kHalfDiag / sqrt 3, about 49). Fewer rows fit; zoom out for
  more. Each tile now shares an edge with its right and left neighbours as
  well, so a horizontal gliss steps along `right`. `keyAt` rounds in cube
  coordinates.
- **Diamond piano and Octave columns: flat-top hexagons.** Their columns,
  every other one half a key up, are a flat-top hex grid. Heights are the
  diamonds' (a key 2 kHalfDiag tall); columns 1.5 R apart. On the diamond
  piano E-F and B-C are 2 R apart (the author: the white hexagons simply side
  by side), touching corner to corner as the diamonds do, with a notch above
  and below.
- **Custom keys keep their shape** (the author, 2026-12-01). `CustomKey` has
  a shape, diamond or either hexagon, saved as `shape` ("pointyHexagon",
  "flatHexagon"; left out for a diamond). Converting keeps each key's shape;
  the 12-EDO piano still converts to diamonds. In the editor a new key takes
  the selected key's shape, else the last key's; the inspector's Shape
  changes it, keeping its size in percent; 100% is the shape's standard
  size. The snap grid follows the shape of the key moved: kHalfDiag both
  ways for a diamond, and kHalfDiag one way and 1.5 R the other for a
  hexagon (the generated hexagon layouts' centres lie on it, but for the
  diamond piano's after an E-F or B-C).
- A diamond's hit test now uses its half height as well as its half width,
  as it's drawn (custom keys of unequal width and height).

## Held notes across changes

Changing a setting doesn't end what's held: latched notes, and what the
arpeggiator's Hold keeps, carry over a change of tuning (but EDO steps),
layout, key shape, output, destination, publishing, the arpeggiator on or
off, and a resize that changes Tiled's rows. Each is released as it was
sounding and struck again after the change, so it sounds at the new tuning
and goes to the new outputs; with Hold, the pool keeps its order and rests.
Keys under a finger or computer key are released, as before.

- **EDO steps** is the exception: the steps are other notes, so what's held
  is released, parked notes too.
- **The arpeggiator off** doesn't strike what was latched through it out
  as a chord: it's parked ("Arpeggiator", turning it on or off).
- A held note is its step on the tuning-based layouts (Piano, Tiled), so
  changing the origin note or octave transposes what's held with it.
  Converting to custom keeps a note by its group, channel and number, as
  custom keys name notes by those. A note no key plays any more goes.
- Switching, opening or adding a layout, or a new document, still releases
  what's held (the author's choice); Clear, All Notes Off, Escape, turning
  Latch off and Hold off do as they did.
