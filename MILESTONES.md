# KeyboardEDO milestones

## Tests
- core: ctest --test-dir build-core --output-on-failure
- all: ninja -C build && ctest --test-dir build --output-on-failure

## M1: Core library
- [x] Tuning, generator presets, three layouts with hit-testing
- [x] Performer (multitouch, gliss/fixed, glide, latch, velocity, expression)
- [x] UmpOutput (MIDI 2.0 and 1.0 fallback via uw-core downconvert)
- [x] Keys carry the note they play (Note on every Key, not inferred at send time)
- [x] Four test suites passing

## M2: App and MIDI output
- [x] SDL3 + Dear ImGui window: scrolls, zooms, plays by mouse and touchscreen
- [x] CoreMIDI output (Mac): send to destination, publish a virtual source
- [x] ALSA sequencer output (Linux): both MIDI 2.0 and 1.0 clients
- [x] App plays: KeyEDO-compatible JSON documents, group and channel routing
- [x] Toolbar, settings side panel, synopsis, MIDI monitor
- [x] Builds on Linux with no code changes (Ubuntu, GCC 15, Wayland and X11)

## M3: Richer layouts and documents
- [x] Octave columns layout (two octaves of degree columns, chromatic bottom row)
- [x] `.kedo` document bundles: several layouts, Play and Edit modes, safe save
- [x] Custom layout editor: convert any layout, drag/snap/add/delete/undo, inspector
- [x] Computer keyboard: per-key HID assignment, default mappings, hover expression

## M4: Arpeggiator
- [x] ArpeggiatorEngine as a NoteSink between Performer and output
- [x] Patterns, divisions, gate, octave span, velocity source, hold

## M5: MIDI identity and discovery
- [x] UMP endpoint and function blocks (CoreMIDI Objective-C API on Mac), discovery answered
- [x] UMP endpoint and function blocks on Linux (ALSA sequencer)
- [x] Product Instance ID per installation

## M6: Performance bar
- [x] Left-docked bar with a show/hide toolbar button; the canvas takes the rest
- [x] Pitch-bend fader (spring return) and mod wheel (CC 1)
- [x] Four assignable knobs (CC 74, pressure, CC 71, CC 7), saved per document
- [x] Arpeggiator controls moved from Settings into the bar

## M7: Identity and help
- [x] macOS app bundle with its icon (Icon Composer source, compiled by actool)
- [x] Linux icon PNGs and .desktop entry; window icon; `cmake --install`
- [x] Unlikelyware logo and two-colour wordmark (Karla) at the toolbar's left, as the plugins have
- [x] About box: version, Unlikelyware, MIT license, Ko-fi link, Product Instance ID
- [x] Bundled help.html, opened in the default browser (toolbar button, F1, Cmd-?); shortcuts in it
- [x] .kedo documents open from the Finder (document type and SDL's open-file event)

## M8: Look and feel
- [x] The plugins' glowing knobs, group boxes and value boxes, in KeyboardEDO's colours
- [x] A linear slider in that look (bend, mod, Settings' sliders)
- [x] Arpeggiator: knobs for tempo, gate, octaves; captioned dropdowns
- [x] DejaVu Sans in the bar and Settings
- [x] Checked by hand on the Mac, and typing a value (2026-11-07; Esc doesn't close the typing field, clicking away does)

## M9: Before 1.0 (after the 0.9 previews; left from M5)
- [x] Several fingers at once on a Mac touchscreen (ReleaseUMP R2-29, a known gap in 0.9): SDL 3.4.18's Cocoa backend skips `NSTouchTypeDirect`, and screen touches reach only an `NSGestureRecognizer` (`NSEventTypeDirectTouch`). Done 2026-11-17 without patching SDL: `src/app/MacTouch.mm` adds the recognizer to SDL's view and pushes SDL finger events; fingers macOS takes away are cancelled. Checked by hand on the touchscreen MacBook Pro: up to six fingers held. The bar's controls don't work by touch on the Mac (accepted)
- [ ] Three fingers landing together on a Mac touchscreen: macOS takes them after about 260 ms (cancelled cleanly, but the notes stop). Try `NSView.exclusiveGestureBehavior`, `NSApplicationPresentationDisableScreenCornerInteractions` or a system setting; check four and five fingers
- [ ] Stream Configuration: answer a Request with a Notification of the current protocol (MIDI 2.0, no JR timestamps), refusing a change (uw-core M8's first item)
- [ ] Timestamps (CoreMIDI host time, ALSA real-time events)
- [x] MPE output, an option (decisions.md, "MPE output"; uw-core's `MpeEncoder`) (2026-12-22)
- [x] MPE by hand: into an MPE synth in REAPER, in Bitwig, and through StageHand. 2026-12-23, on the Mac: works in all three (31-EDO in tune in REAPER and Bitwig with PlainOldSynth; in Bitwig as a Seaboard GRAND). On Linux, 2026-12-23: Bitwig with PlainOldSynth, a Seaboard GRAND on Virtual Raw MIDI/1; changing the synth or its MPE switch lost the setup, now sent again on a note into a silent zone, which puts it right moments later (checked by hand). On the Mac neither change loses it. REAPER and StageHand pass on Linux too. Another maker's synth: Surge XT works with MPE on Linux, but not in Bitwig, where PlainOldSynth does; not pursued (the author's decision)

## M10: Later
- [ ] Network MIDI 2.0 through uw-core M8 (netmidi2): send to a network peer; switch to MIDI 1.0 when a peer asks (end held notes, resend the bend-range setup; non-12 layouts round to the nearest note, and the status line says so)
- [x] Arpeggiator follows MIDI clock: Sync per layout, "KeyboardEDO Clock In" port and a chosen source; steps on clocks, Start/Stop/Continue/Song Position (docs/decisions.md, "Following MIDI clock"; with StageHand's clock out). Checked by hand on Linux and the Mac (2026-12-18), with Space starts and stops, Reset keys and the custom layout changes
- [x] Arpeggiator: Latched notes only, a checkbox per layout; other notes play straight through (docs/decisions.md, "Arpeggiator") (2026-12-26)
- [ ] Tuning as Property Exchange resource; arpeggiator tempo from Flex Data
- [ ] Continuous glide between keys
- [ ] Pressure from Force Touch and pen tablets
- [ ] iPad and Android
