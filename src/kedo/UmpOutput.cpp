#include "kedo/UmpOutput.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <set>
#include <utility>

#include "kedo/Tuning.h"
#include "uw/ump/Ump.h"

namespace kedo {

namespace {

using uw::ump::Status;

constexpr std::uint8_t st(Status s) { return std::uint8_t(s); }

// MIDI 2.0 bipolar 32-bit value: 0x80000000 is centre.
std::uint32_t bipolar32(double v) {
    v = std::clamp(v, -1.0, 1.0);
    const double span = v >= 0 ? double(0x7FFFFFFF) : double(0x80000000u);
    return std::uint32_t(std::llround(double(0x80000000u) + v * span));
}

std::uint32_t unipolar32(double v) {
    return std::uint32_t(std::llround(std::clamp(v, 0.0, 1.0) * double(0xFFFFFFFFu)));
}

// Registered controller 0 (and 7) data: semitones in bits 31-25, cents in
// 24-18, as the MIDI 2.0 translation of CC 6 and CC 38.
std::uint32_t bendRangeValue(double semitones) {
    semitones = std::clamp(semitones, 0.0, 127.0);
    const int whole = int(semitones);
    const int cents = std::clamp(int(std::lround((semitones - whole) * 100)), 0, 99);
    return (std::uint32_t(whole) << 25) | (std::uint32_t(cents) << 18);
}

constexpr std::uint8_t kPitch7_9Attribute = std::uint8_t(uw::ump::NoteAttribute::Pitch7_9);
constexpr std::uint8_t kPitch7_25Controller = 3;   // registered per-note controller
constexpr std::uint8_t kResetFlag = 0x01;          // Per-Note Management "S"

std::uint8_t unipolar7(double v) { return std::uint8_t(uw::ump::scaleDown(unipolar32(v), 32, 7)); }

} // namespace

UmpOutput::UmpOutput(const OutputConfig& config, Clock clock) : config_(config), clock_(std::move(clock)) {
    if (!clock_)
        clock_ = [] {
            return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
        };
}

void UmpOutput::emit2(std::uint8_t group, std::uint8_t channel, std::uint8_t status, std::uint8_t index1,
                      std::uint8_t index2, std::uint32_t data, bool asMidi2) {
    uw::MidiMessage m;
    m.words[0] = (0x4u << 28) | (std::uint32_t(group & 0xF) << 24) | (std::uint32_t(status & 0xF) << 20) |
                 (std::uint32_t(channel & 0xF) << 16) | (std::uint32_t(index1) << 8) | index2;
    m.words[1] = data;
    m.wordCount = 2;
    if (asMidi2) {
        out_.push_back(m);
        return;
    }
    uw::MidiMessage converted[uw::ump::kMaxTranslatedMessages];
    const auto n = uw::ump::downconvert(m, converted, uw::ump::kMaxTranslatedMessages);
    out_.insert(out_.end(), converted, converted + n);
}

// Channel-wide messages are all expression or setup.
void UmpOutput::emitChannel(std::uint8_t status, std::uint8_t index1, std::uint8_t index2, std::uint32_t data) {
    if (config_.mpe) {   // the master channel's
        zone(config_.group);
        emit2(config_.group, 0, status, index1, index2, data, false);
        return;
    }
    emit2(config_.group, config_.channel, status, index1, index2, data, midi2Expression());
}

const UmpOutput::Sounding* UmpOutput::sounding(int id) const {
    const auto it = sounding_.find(id);
    return it == sounding_.end() ? nullptr : &it->second;
}

void UmpOutput::registeredController(std::uint8_t bank, std::uint8_t index, std::uint32_t value) {
    emitChannel(st(Status::RegisteredController), bank, index, value);
}

uw::ump::MpeEncoder& UmpOutput::zone(std::uint8_t group) {
    const auto [it, added] = zones_.try_emplace(group, group);
    if (added) setupZone(group, it->second);
    return it->second;
}

void UmpOutput::setupZone(std::uint8_t group, uw::ump::MpeEncoder& zone) {
    uw::MidiMessage m[uw::ump::MpeEncoder::kMaxSetup];
    const std::size_t n = zone.setup(config_.bendRange, m);
    out_.insert(out_.end(), m, m + n);
    setupAt_[group] = clock_();
}

// The setup is sent once, but a receiver can lose it: Bitwig on Linux plays
// the nearest keys unbent after the track's synth, or its MPE switch,
// changes. A note struck into a silent zone is a safe moment to send it
// again (it ends nothing), and once a second keeps an arpeggio's steps from
// each carrying 52 messages.
void UmpOutput::repeatSetup(std::uint8_t group) {
    const auto it = zones_.find(group);
    if (it == zones_.end()) return;   // zone() sets up a new one
    for (const auto& [id, s] : sounding_)
        if (s.group == group) return;
    if (clock_() - setupAt_[group] >= kSetupRepeat) setupZone(group, it->second);
}

void UmpOutput::setup() {
    if (config_.mpe) {
        zones_.try_emplace(config_.group, config_.group);
        for (auto& [group, zone] : zones_) setupZone(group, zone);
        return;
    }
    registeredController(0, 0, bendRangeValue(config_.bendRange));
    if (midi2Expression()) registeredController(0, 7, bendRangeValue(config_.perNoteBendRange));
}

void UmpOutput::noteOn(const Note& note, std::uint16_t velocity) {
    velocity = std::max<std::uint16_t>(velocity, 1);   // MIDI 2.0: velocity 0 isn't a note-off
    Sounding s;
    s.group = note.group.value_or(config_.group);
    s.channel = note.channel.value_or(config_.channel);
    s.number = midi2() ? note.number : note.nearestMidi1Note();
    s.velocity = velocity;
    if (config_.mpe) {
        // Struck again in another group: ended in the one it was in.
        if (const Sounding* old = sounding(note.id); old && old->group != s.group) noteOff(note.id);
        repeatSetup(s.group);
        sounding_[note.id] = s;
        emitMpe(s.group, [&](auto& z, auto* m) { return z.noteOn(note.id, note.pitch, velocity, m); });
        return;
    }
    sounding_[note.id] = s;

    if (!midi2()) {
        emit2(s.group, s.channel, st(Status::NoteOn), s.number, 0, std::uint32_t(velocity) << 16);
        return;
    }
    if (config_.perNoteManagement)
        emit2(s.group, s.channel, st(Status::PerNoteManagement), s.number, kResetFlag, 0);
    // A note whose number is its pitch (12-EDO) needs no attribute.
    if (note.needsPitchAttribute())
        emit2(s.group, s.channel, st(Status::NoteOn), s.number, kPitch7_9Attribute,
              (std::uint32_t(velocity) << 16) | encodePitch7_9(note.pitch));
    else
        emit2(s.group, s.channel, st(Status::NoteOn), s.number, 0, std::uint32_t(velocity) << 16);
}

void UmpOutput::noteOff(int id) {
    const Sounding* s = sounding(id);
    if (!s) return;
    if (config_.mpe) emitMpe(s->group, [&](auto& z, auto* m) { return z.noteOff(id, m); });
    else emit2(s->group, s->channel, st(Status::NoteOff), s->number, 0, 0);
    sounding_.erase(id);
}

void UmpOutput::glide(int id, double pitch) {
    const auto it = sounding_.find(id);
    if (it == sounding_.end()) return;
    Sounding& s = it->second;
    if (config_.mpe) {
        emitMpe(s.group, [&](auto& z, auto* m) { return z.glide(id, pitch, m); });
        return;
    }
    if (midi2()) {
        emit2(s.group, s.channel, st(Status::RegisteredPerNoteController), s.number, kPitch7_25Controller,
              encodePitch7_25(pitch));
        return;
    }
    // MIDI 1.0 has no way to move one note's pitch: strike the new one, as
    // KeyEDO's Gliss mode, but keep the note's id.
    const auto nn = std::uint8_t(std::clamp(std::lround(pitch), 0L, 127L));
    if (nn == s.number) return;
    emit2(s.group, s.channel, st(Status::NoteOff), s.number, 0, 0);
    emit2(s.group, s.channel, st(Status::NoteOn), nn, 0, std::uint32_t(s.velocity) << 16);
    s.number = nn;
}

void UmpOutput::pitchBend(std::optional<int> id, double value) {
    if (id && config_.mpe) {
        const double semitones = std::clamp(value, -1.0, 1.0) * config_.perNoteBendRange;
        if (const Sounding* s = sounding(*id))
            emitMpe(s->group, [&](auto& z, auto* m) { return z.bend(*id, semitones, m); });
        return;
    }
    if (id && midi2Expression()) {
        if (const Sounding* s = sounding(*id))
            emit2(s->group, s->channel, st(Status::PerNotePitchBend), s->number, 0, bipolar32(value));
        return;
    }
    emitChannel(st(Status::PitchBend), 0, 0, bipolar32(value));
}

void UmpOutput::controller(std::optional<int> id, int number, double value) {
    if (id && config_.mpe) {
        const auto cc = std::uint8_t(std::clamp(number, 0, 127));
        if (const Sounding* s = sounding(*id))
            emitMpe(s->group, [&](auto& z, auto* m) { return z.controller(*id, cc, unipolar7(value), m); });
        return;
    }
    if (id && midi2Expression()) {
        if (const Sounding* s = sounding(*id))
            emit2(s->group, s->channel, st(Status::RegisteredPerNoteController), s->number,
                  std::uint8_t(std::clamp(number, 0, 255)), unipolar32(value));
        return;
    }
    emitChannel(st(Status::ControlChange), std::uint8_t(std::clamp(number, 0, 127)), 0, unipolar32(value));
}

void UmpOutput::pressure(std::optional<int> id, double value) {
    if (id && config_.mpe) {
        // The channel's pressure: MPE has no polyphonic pressure on members.
        if (const Sounding* s = sounding(*id))
            emitMpe(s->group, [&](auto& z, auto* m) { return z.pressure(*id, unipolar7(value), m); });
        return;
    }
    if (id) {
        // Polyphonic pressure exists in both protocols.
        if (const Sounding* s = sounding(*id))
            emit2(s->group, s->channel, st(Status::PolyPressure), s->number, 0, unipolar32(value),
                  midi2Expression());
        return;
    }
    emitChannel(st(Status::ChannelPressure), 0, 0, unipolar32(value));
}

void UmpOutput::allNotesOff() {
    if (config_.mpe) {
        while (!sounding_.empty()) noteOff(sounding_.begin()->first);
        for (const auto& [group, zone] : zones_) emit2(group, 0, st(Status::ControlChange), 123, 0, 0, false);
        return;
    }
    std::set<std::pair<std::uint8_t, std::uint8_t>> channels{{config_.group, config_.channel}};
    for (const auto& [id, s] : sounding_) channels.insert({s.group, s.channel});
    while (!sounding_.empty()) noteOff(sounding_.begin()->first);
    for (const auto& [group, channel] : channels)
        emit2(group, channel, st(Status::ControlChange), 123, 0, 0, midi2Expression());   // a controller
}

std::vector<uw::MidiMessage> UmpOutput::take() {
    std::vector<uw::MidiMessage> taken;
    taken.swap(out_);
    return taken;
}

} // namespace kedo
