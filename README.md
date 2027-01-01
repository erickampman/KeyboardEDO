# KeyboardEDO

An on-screen MIDI 2.0 keyboard from Unlikelyware for any equal division of the octave: 12-EDO, 17,
19, 22, 31, 53 or any other from 5 to 72 steps. Play it with a mouse, a trackpad, a touchscreen
or your computer's keyboard, and it sends MIDI to a synth, a host or another app.

![KeyboardEDO's window](docs/screenshot.png)

| | |
|---|---|
| Kind | App: a MIDI controller (CoreMIDI on macOS, the ALSA sequencer on Linux) |
| Platforms | Linux x86-64, macOS 26 or later on Apple Silicon. No Windows |
| Version | 0.9.6 (preview) |
| License | MIT |

**Downloads:** ready-built apps are in the
[Unlikelyware downloads](https://github.com/erickampman/unlikelyware). This repo
has the source only.

## What makes it different

- **Exact pitch, not pitch-bend tricks.** Each note carries its pitch as MIDI 2.0 Pitch 7.9, so a
  31-EDO step sounds as a 31-EDO step on any receiver that honours it, with per-note pitch bend,
  per-note controllers and per-note pressure, and Pitch 7.25 glides. MIDI 1.0 receivers get MIDI 1.0
  automatically, or MPE, with every note at its exact pitch, if you turn it on.
- **Keyboards made for EDOs.** A standard piano at 12-EDO, a diamond piano at other EDOs, tiled
  layouts of diamond or hexagonal keys at any EDO (most of them isomorphic), and custom layouts built key by key.
- **Several layouts in one document.** A `.kedo` document holds layouts, each with its own tuning,
  switched between while you play. An arpeggiator (which can follow MIDI clock, from StageHand, a DAW or a drum machine,
  and can step through latched notes only while you play over them) and a scale
  highlight are built in. Documents from
  KeyEDO, its macOS and iPadOS predecessor, import as one layout.

The Unlikelyware synths play its notes at their exact pitch, and through
[StageHand](https://github.com/erickampman/StageHand) any CLAP instrument that takes MIDI 2.0. The
help page (Help in the app, or [resources/help/help.md](resources/help/help.md)) covers it all.
[docs/decisions.md](docs/decisions.md) says why it's built this way, and
[docs/roadmap.md](docs/roadmap.md) what comes next.

## Known gaps

- **A Mac touchscreen plays only the keys.** Several fingers play at once, but the bar's buttons
  and menus need the trackpad or mouse. Three fingers landing together at the same moment are
  taken by macOS for a gesture of its own after about a quarter of a second, and their notes stop;
  put them down one after another. On Linux, SDL passes every finger on, so several keys should
  play at once; that hasn't been checked by hand on a touchscreen yet.

## Installing

**macOS:** drag `KeyboardEDO.app` into Applications. The first time you open it, macOS asks whether to
open an app downloaded from the internet: click Open.

**Linux:** the download is an install tree (`bin/`, `share/`). Unpack it into `~/.local`; that puts
`keyboardedo` on your `PATH` and KeyboardEDO, with its icon, in your desktop's app list:

```bash
tar -xzf KeyboardEDO-0.9.6-linux-x86_64.tar.gz -C ~/.local --strip-components=1
```

For every user, unpack into `/usr/local` with `sudo` instead. If `~/.local/bin` didn't exist before,
log out and back in once so it's on your `PATH`.

What each platform needs, and how to uninstall, is in the downloads repo's
[install notes](https://github.com/erickampman/unlikelyware#installing).

### Playing a DAW on Linux

Some Linux DAWs don't see KeyboardEDO's own MIDI port, so send it to a port they do see, with
**Send to** in the routing menu:

- **REAPER** (its audio system set to JACK, run through PipeWire): REAPER lists only hardware
  ports. Send to **Midi Through Port-0** and enable `Midi Through` in REAPER's MIDI inputs.
- **Bitwig**: Bitwig sees only raw MIDI devices. Load the virtual MIDI module, send to
  **VirMIDI 1-0**, and pick `VirtualRawMIDI/1` as the track's input:

  ```bash
  sudo modprobe snd-virmidi
  ```

  To load it at every boot:

  ```bash
  echo snd-virmidi | sudo tee /etc/modules-load.d/virmidi.conf
  ```

Both take MIDI 1.0, so KeyboardEDO sends each note as the nearest 12-EDO note. For microtones, turn
on **MPE** (Settings, under MIDI) and play a synth with its MPE on; Bitwig also needs KeyboardEDO's
port added as an MPE controller, as the help says under MIDI Output. On Linux, in Settings >
Controllers, add **Roli > Seaboard GRAND** with **Virtual Raw MIDI/1** as its input and **None** as
its output, and set the track's input to **Seaboard GRAND**. Or,
in Bitwig, play a 12-EDO layout into a note effect that makes them, such as
[EDOSpread12](https://github.com/erickampman/EDOSpread12), in front of the synth. In REAPER
that needs EDOSpread12's own **MPE output** on (from 0.9.4), and the synth's MPE.
(On the Mac, Logic Pro takes MIDI 2.0 and plays every layout exactly, and EDOSpread12's AUv2 keeps
its microtones there too.)
[StageHand](https://github.com/erickampman/StageHand) takes MIDI 2.0 and plays every layout exactly.

## Building from source

```bash
git clone https://github.com/erickampman/KeyboardEDO.git
cd KeyboardEDO
tools/fetch_deps.sh
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

[BUILDING.md](BUILDING.md) has what to install first on Linux and macOS, the tests, and how to run
it and its tools.

## Help and bugs

Questions and bug reports go to [GitHub Issues](https://github.com/erickampman/KeyboardEDO/issues).

## License

MIT. See [LICENSE](LICENSE) and [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

## Trademarks

VST® is a registered trademark of Steinberg Media Technologies GmbH. Audio Units, Logic, Mac and
macOS are trademarks of Apple Inc., registered in the U.S. and other countries. Linux is the
registered trademark of Linus Torvalds in the U.S. and other countries. Other product names are
trademarks of their owners, named here only to say what works with what.
