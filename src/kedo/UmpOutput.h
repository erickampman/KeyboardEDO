#pragma once

#include <functional>
#include <map>
#include <vector>

#include "kedo/NoteSink.h"
#include "uw/ump/MidiMessage.h"
#include "uw/ump/MpeEncoder.h"

// Turns NoteSink calls into UMP. MIDI 2.0 is the primary form; a MIDI 1.0
// destination gets MT 0x2 messages made from it. Everything it sends comes
// from the Notes it's given, so it doesn't know the tuning or the layout.
namespace kedo {

struct OutputConfig {
    // Where a note goes unless it names its own group or channel, and where
    // channel-wide messages go.
    std::uint8_t group   = 0;    // 0..15
    std::uint8_t channel = 0;    // 0..15

    // The destination's protocol. Midi2: everything at full resolution, notes
    // with Pitch 7.9 when their pitch isn't their number. Midi1: notes at the
    // nearest 12-EDO note, 7-bit values, and per-note expression moves to
    // the channel.
    uw::MidiProtocol protocol = uw::MidiProtocol::Midi2;

    // Pitch bend range in semitones, sent with setup(): registered controller
    // 0 (channel) and, for MIDI 2.0, 7 (per-note).
    double bendRange        = 2.0;
    double perNoteBendRange = 2.0;

    // MIDI 2.0: Per-Note Management with Reset before each note-on, so a
    // retriggered note starts with no per-note bend or controllers left over.
    bool perNoteManagement = true;

    // Send expression (pitch bend, controllers, pressure, and the bend-range
    // setup) as MIDI 1.0 messages even to a MIDI 2.0 receiver, as KeyEDO always
    // did: Logic Pro (forwarding to an AU) and other DAWs mishandle MIDI 2.0
    // bend and controllers. Per-note expression goes to the channel, as for a
    // MIDI 1.0 receiver. Notes, glides and Per-Note Management stay MIDI 2.0.
    // On by default; off for UMP-native receivers (StageHand, Umpire).
    // decisions.md, "Expression as MIDI 1.0".
    bool midi1Expression = true;

    // Send MPE instead, whatever the destination's protocol: MIDI 1.0 with
    // each note on a channel of its own (2-16), bent to its exact pitch, and
    // per-note expression on that channel; channel-wide expression goes to
    // the master, channel 1. For synths and hosts that take only MIDI 1.0.
    // The channel above, notes' own channels, Per-Note Management and
    // midi1Expression don't apply. decisions.md, "MPE output".
    bool mpe = false;

    bool operator==(const OutputConfig&) const = default;
};

class UmpOutput final : public NoteSink {
public:
    // Seconds, from any start; the steady clock unless a test gives its own.
    using Clock = std::function<double()>;

    explicit UmpOutput(const OutputConfig& config, Clock clock = {});

    // MPE: a zone's setup goes out again on a note struck while nothing
    // sounds in the zone, at most this often. Bitwig on Linux loses it when
    // the track's synth changes, or its MPE switch does. decisions.md, "MPE
    // output".
    static constexpr double kSetupRepeat = 1.0;   // seconds

    // End what's sounding first (allNotesOff()).
    void setConfig(const OutputConfig& config) {
        config_ = config;
        zones_.clear();
        setupAt_.clear();
    }
    const OutputConfig& config() const { return config_; }

    // Messages a receiver needs before playing: the bend ranges, and for MPE
    // the zone.
    void setup();

    // Note-off for every sounding note, then All Notes Off (CC 123) on each
    // group and channel used, as KeyEDO; for MPE, on the master channel.
    void allNotesOff();

    // NoteSink
    void noteOn(const Note& note, std::uint16_t velocity) override;
    void noteOff(int id) override;
    void glide(int id, double pitch) override;
    void pitchBend(std::optional<int> id, double value) override;
    void controller(std::optional<int> id, int number, double value) override;
    void pressure(std::optional<int> id, double value) override;

    // The UMP made since the last call. The app sends them, in order.
    std::vector<uw::MidiMessage> take();

private:
    struct Sounding {
        std::uint8_t  group;
        std::uint8_t  channel;
        std::uint8_t  number;     // the note number sent
        std::uint16_t velocity;   // for a MIDI 1.0 glide's restrike
    };

    bool midi2() const { return config_.protocol == uw::MidiProtocol::Midi2; }
    // Whether expression goes out as MIDI 2.0.
    bool midi2Expression() const { return midi2() && !config_.midi1Expression; }
    // Made as MIDI 2.0, and sent as that or downconverted to MIDI 1.0: for
    // notes, as the receiver's protocol says; for expression, as
    // midi2Expression() says.
    void emit2(std::uint8_t group, std::uint8_t channel, std::uint8_t status, std::uint8_t index1,
               std::uint8_t index2, std::uint32_t data, bool asMidi2);
    void emit2(std::uint8_t group, std::uint8_t channel, std::uint8_t status, std::uint8_t index1,
               std::uint8_t index2, std::uint32_t data) {
        emit2(group, channel, status, index1, index2, data, midi2());
    }
    void emitChannel(std::uint8_t status, std::uint8_t index1, std::uint8_t index2, std::uint32_t data);
    void registeredController(std::uint8_t bank, std::uint8_t index, std::uint32_t value);
    const Sounding* sounding(int id) const;

    // MPE: a zone per group in use (a note can name its own), set up when it's
    // first played. `call` writes one MpeEncoder call's messages.
    uw::ump::MpeEncoder& zone(std::uint8_t group);
    void setupZone(std::uint8_t group, uw::ump::MpeEncoder& zone);
    // Before a note in `group`: its setup again if the zone is silent and
    // the last one is kSetupRepeat old.
    void repeatSetup(std::uint8_t group);
    template <typename F> void emitMpe(std::uint8_t group, F call) {
        uw::ump::MpeEncoder& z = zone(group);   // may write its setup
        uw::MidiMessage m[uw::ump::MpeEncoder::kMaxOut];
        const std::size_t n = call(z, m);
        out_.insert(out_.end(), m, m + n);
    }

    OutputConfig config_;
    std::map<int, Sounding> sounding_;   // by Note::id
    std::map<std::uint8_t, uw::ump::MpeEncoder> zones_;   // MPE's, by group
    std::map<std::uint8_t, double> setupAt_;               // when each zone's setup went out
    Clock clock_;
    std::vector<uw::MidiMessage> out_;
};

} // namespace kedo
