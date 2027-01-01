# Changelog

All notable changes to KeyboardEDO. Versions follow the git tags; the format is
[Keep a Changelog](https://keepachangelog.com/).

## [Unreleased]

## [0.9.6] - 2027-01-01

### Added

- **Latched notes only**, in the arpeggiator's settings: it steps through only the notes you latch
  (Shift, or Latch), and the others play as usual, so you can play over a latched pattern. Saved with
  each layout.

### Fixed

- **Notes stuck on, and keys that didn't sound,** when playing with several fingers and Glide on. A
  key whose note had been dragged to another key made no sound under a second finger, and kept the
  dragged note on after the first finger lifted. It now plays, and each finger's note ends with it.
- With Glide, a note latched after a drag is let go by the key it shows on, not the one it was
  struck on.
- **Notes stuck on when a finger was held still on a Mac touchscreen.** macOS took it for a
  press-and-hold and stopped sending touches, lifts included, until the window lost focus.
- On a Mac touchscreen, fingers are tracked the way macOS asks, so that a finger's lift isn't missed.

## [0.9.5] - 2026-12-24

No changes; released with the other products at 0.9.5.

## [0.9.4] - 2026-12-24

### Added

- **MPE** (Settings, under MIDI; off at first): plays every layout at its exact pitch on synths and in
  hosts that take only MIDI 1.0. Each note has a channel of its own, bent to pitch, up to 15 at once,
  with glides and per-note expression. The synth's MPE needs to be on too, with a bend range of 48.
- **About KeyboardEDO**, from the name in the toolbar (and the Mac's KeyboardEDO menu): the version,
  with links to the source, the downloads and Ko-fi. `keyboardedo --version` prints it. A build off a
  release's tag adds its commit.

### Changed

- Settings: the **MIDI** section is now directly below Tuning.

## [0.9.3] - 2026-12-19

### Added

- The arpeggiator follows MIDI clock: **Sync** (Internal or MIDI Clock) in its section. Steps
  start on the clock, from the sender's Start, so the pattern stays locked to StageHand, a DAW or
  a drum machine; Stop silences it, keeping the notes. Clock comes to a new **KeyboardEDO Clock
  In** port, to the published **KeyboardEDO** port, or from a source chosen under **Clock from**
  (StageHand's "StageHand Clock"). The Tempo knob shows the clock's tempo. Saved per layout as
  `arpRateSource`. The performance bar is wider (20 em), and Clock from has a row of its own.
- **Space starts and stops the arpeggiator**, with **Space starts and stops** ticked (in the
  Arpeggiator section; off at first). The arpeggiator then waits for Space when turned on, and
  the synopsis says "stopped"; started, the pattern begins at its first step. Stopped, it keeps its
  notes and takes new ones in silence. Following MIDI clock, Space and the sender's Start and
  Stop take turns, so Space can start it while StageHand is stopped, if StageHand keeps sending
  clock then (its **MIDI clock while stopped**).
- **Reset keys** (Layout, in Edit mode): puts a custom layout's keys back as converting made them,
  in the current EDO, at their default sizes; Undo brings the edits back. The document remembers
  which layout it was converted from.

### Fixed

- Converting the 12-EDO piano to custom left the view where no keys were.
- Switching layout (Piano, Tiled, Custom), converting, or changing the EDO or key shape keeps the
  zoom and roughly the same notes in view, instead of going back to 100% at the lowest keys.

### Changed

- Custom layout editor: clicking a key to select it sounds its note briefly, as a pitch change does.

## [0.9.2] - 2026-12-08

### Added

- Hexagonal keys: **Key shape** (Layout, in Edit mode) draws the tiled layouts and the diamond
  piano with hexagons instead of diamonds. The notes stay where they were. On a tiled layout
  each key then touches its neighbours to the right and left too. Saved in the document.
- Custom layouts keep the shape of the layout they were converted from, and each key's
  **Shape** can be changed in the inspector. New keys take the selected key's shape.
- Lasso selection in the custom layout editor: drag across empty space to select every key
  the rectangle touches. Shift-drag adds them to the selection.

### Changed

- Changing a setting no longer ends the notes held (latched, or kept by the arpeggiator's
  Hold): they carry over tuning, layout, key shape, MIDI output, destination and publishing
  changes, and turning the arpeggiator on, struck again at the new pitch or output.
  Turning the arpeggiator off sets aside the notes latched through it: silent, shown
  latched, and played again when it's turned back on. Clear lets them go.
  Changing **EDO steps** still releases them, as do switching layouts and opening a
  document. A window resize no longer releases latched notes on a tiled layout.

### Fixed

- Two-finger scrolling on a Mac trackpad follows the fingers, keeping to the direction each
  swipe starts in: it moved the view three times as far, and stuttered when a keyboard that
  fits the window's height turned some of a swipe sideways and not the rest.
- A custom diamond key wider than it is tall (or taller than wide) now responds over the
  whole of its drawn shape.

## [0.9.1] - 2026-11-26

### Added

- Several fingers at once on a Mac touchscreen, each its own note. The bar's controls still
  need the trackpad or mouse there.
- Arpeggiator rests: right-click a note the arpeggiator is playing, or press Alt (Option on
  the Mac) with its computer key, and its steps keep their time but play nothing. An orange
  slash crosses its key. Rests are saved with the held notes.
- Glide slew: with Glide on, the Slew setting (Playing) slides a glide from key to key
  instead of jumping, taking the seconds it shows for an octave (up to 10). Off at the
  slider's left, slower to the right. Off by default; saved in the document.

### Changed

- Help opens the help page in a window of the app's own, not in the web browser. Nothing is
  written to the temp folder, and on Linux no web server runs in the host any more.

## [0.9.0] - 2026-11-14

First public preview.

### Added

- On-screen MIDI 2.0 keyboard for any equal division of the octave from 5 to 72 steps.
- Exact pitch on every note as MIDI 2.0 Pitch 7.9, not pitch-bend tricks.
- A standard piano at 12-EDO, a diamond piano at other EDOs, and tiled layouts.
- Several layouts in one `.kedo` document, each with its own tuning; play with a mouse, trackpad,
  touchscreen or the computer keyboard.
- App for Linux (x86-64) and macOS 26 or later (Apple Silicon).

### Known gaps

- See the README's Known gaps section.
