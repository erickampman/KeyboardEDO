#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "uw/base/SpscQueue.h"
#include "uw/midi/MidiInput.h"

namespace kedo::app {

// MIDI clock in, for the arpeggiator (decisions.md, "Following MIDI clock"):
// a port of KeyboardEDO's own that other apps send clock to ("KeyboardEDO
// Clock In"), the published "KeyboardEDO" endpoint too while publishing
// (endpoint(), given to MidiTargets), and a source to listen to, chosen by
// name (StageHand's "StageHand Clock", a DAW's, a drum machine). Only clock, Start, Continue,
// Stop and Song Position are taken; everything else is ignored, so a loop
// back from KeyboardEDO's own output does nothing.
//
// Messages arrive on the MIDI thread, timestamped on the steady clock the
// arpeggiator uses, and wait in a queue for its thread (take()). Everything
// else is the main thread's.
class ClockInput final : public uw::MidiSink {
public:
    struct Event {
        enum class Kind : std::uint8_t { Tick, Start, Continue, Stop, Position };
        Kind   kind = Kind::Tick;
        double at = 0;      // seconds on the steady clock
        int    value = 0;   // Position: sixteenths
    };

    // `wake` is called on the MIDI thread after each message (it wakes the
    // arpeggiator's thread): it mustn't block.
    explicit ClockInput(std::function<void()> wake);
    ~ClockInput() override;

    static constexpr const char* kPortName = "KeyboardEDO Clock In";

    // Opens the port, and the source, the first time it's needed.
    void open();
    bool isOpen() const { return opened_; }
    bool portOpen() const { return port_ != uw::kInvalidMidiSource; }

    // The sources to choose from, not KeyboardEDO's own.
    std::vector<std::string> sources();
    // Listen to `name` ("" = only the port). Opened when it appears (poll()).
    void setSource(const std::string& name);
    const std::string& source() const { return sourceName_; }
    bool sourceConnected() const { return source_ != uw::kInvalidMidiSource; }
    // Main thread, each frame: a source plugged in or out.
    void poll();

    // The arpeggiator's thread: the next message, the port's and source's
    // first, then the endpoint's.
    bool take(Event& event) { return queue_.pop(event) || endpoint_.queue.pop(event); }

    // For MidiTargets::setEndpointSink: what's sent to the published endpoint,
    // which arrives on a thread of its own, so it has a queue of its own.
    uw::MidiSink& endpoint() { return endpoint_; }

    void onMidi(uw::MidiSourceHandle source, const uw::TimedMidiMessage& message) noexcept override;

private:
    struct Endpoint final : uw::MidiSink {
        ClockInput&                owner;
        uw::SpscQueue<Event, 1024> queue;
        explicit Endpoint(ClockInput& o) : owner(o) {}
        void onMidi(uw::MidiSourceHandle, const uw::TimedMidiMessage& message) noexcept override;
    };

    // `message` as an Event, if it's clock, Start, Continue, Stop or Song
    // Position.
    static bool parse(const uw::TimedMidiMessage& message, Event& event);
    void openSource();

    std::function<void()>              wake_;
    std::unique_ptr<uw::MidiInput>     input_;
    uw::SpscQueue<Event, 1024>         queue_;
    Endpoint                           endpoint_{*this};
    bool                               opened_ = false;
    uw::MidiSourceHandle               port_ = uw::kInvalidMidiSource;
    uw::MidiSourceHandle               source_ = uw::kInvalidMidiSource;
    std::string                        sourceName_;
    std::uint64_t                      changes_ = 0;
};

} // namespace kedo::app
