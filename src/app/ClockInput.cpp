#include "ClockInput.h"

#include <chrono>

#include "MidiTargets.h"
#include "uw/base/Clock.h"
#include "uw/midi/PlatformMidiInput.h"

namespace kedo::app {

namespace {

double steadySeconds() {
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

} // namespace

ClockInput::ClockInput(std::function<void()> wake) : wake_(std::move(wake)) {}

ClockInput::~ClockInput() {
    if (!input_) return;
    if (source_ != uw::kInvalidMidiSource) input_->close(source_);
    if (port_ != uw::kInvalidMidiSource) input_->close(port_);
}

void ClockInput::open() {
    if (opened_) return;
    opened_ = true;
    input_ = uw::PlatformMidiInput::create("KeyboardEDO Clock");
    if (!input_) return;
    input_->setSink(this);
    changes_ = input_->changes();
    // MIDI 1.0: clock is the same in both, and every sender can reach it.
    port_ = input_->openVirtual(kPortName, uw::MidiProtocol::Midi1);
    openSource();
}

std::vector<std::string> ClockInput::sources() {
    std::vector<std::string> names;
    if (!input_) return names;
    for (const uw::MidiSourceInfo& s : input_->enumerate())
        if (s.name != MidiTargets::kPublishedName) names.push_back(s.name);   // not our own notes
    return names;
}

void ClockInput::setSource(const std::string& name) {
    if (name == sourceName_) return;
    if (input_ && source_ != uw::kInvalidMidiSource) input_->close(source_);
    source_ = uw::kInvalidMidiSource;
    sourceName_ = name;
    openSource();
}

void ClockInput::openSource() {
    if (!input_ || sourceName_.empty() || source_ != uw::kInvalidMidiSource) return;
    for (const uw::MidiSourceInfo& s : input_->enumerate())
        if (s.name == sourceName_ && s.name != MidiTargets::kPublishedName) {
            source_ = input_->open(s.id);
            return;
        }
}

void ClockInput::poll() {
    if (!input_) return;
    const std::uint64_t now = input_->changes();
    if (now == changes_) return;
    changes_ = now;
    if (source_ != uw::kInvalidMidiSource) input_->sync(source_);   // it comes back under the same handle
    else openSource();
}

// System messages (MT 0x1), from MIDI 1.0 and 2.0 sources alike.
bool ClockInput::parse(const uw::TimedMidiMessage& m, Event& e) {
    const std::uint32_t w = m.message.words[0];
    if ((w >> 28) != 0x1) return false;
    switch ((w >> 16) & 0xFF) {
    case 0xF8: e.kind = Event::Kind::Tick; break;
    case 0xFA: e.kind = Event::Kind::Start; break;
    case 0xFB: e.kind = Event::Kind::Continue; break;
    case 0xFC: e.kind = Event::Kind::Stop; break;
    case 0xF2:
        e.kind = Event::Kind::Position;
        e.value = int((w >> 8) & 0x7F) | int(w & 0x7F) << 7;
        break;
    default: return false;
    }
    // When it was captured, on the arpeggiator's clock.
    const uw::Nanoseconds now = uw::nowNanoseconds();
    const double ago = m.captureTime > 0 && m.captureTime <= now ? double(now - m.captureTime) / 1e9 : 0.0;
    e.at = steadySeconds() - ago;
    return true;
}

void ClockInput::onMidi(uw::MidiSourceHandle, const uw::TimedMidiMessage& m) noexcept {
    Event e;
    if (parse(m, e) && queue_.push(e) && wake_) wake_();
}

void ClockInput::Endpoint::onMidi(uw::MidiSourceHandle, const uw::TimedMidiMessage& m) noexcept {
    Event e;
    if (parse(m, e) && queue.push(e) && owner.wake_) owner.wake_();
}

} // namespace kedo::app
