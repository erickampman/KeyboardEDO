#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <random>
#include <set>
#include <vector>

#include "kedo/NoteSink.h"

// KeyEDO's arpeggiator (ArpeggiatorEngine.swift) as a NoteSink between the
// Performer and the output (decisions.md, "Arpeggiator"). Off, it passes every
// call straight through. On, the notes played are a pool it steps through in
// time, sending one note at a time to the sink after it.
//
// It has no timer of its own: the caller says what time it is (the clock) and
// calls advance() at nextEvent(), so the app can run it on a thread and the
// tests can step time by hand.
namespace kedo {

enum class ArpPattern { Up, Down, UpDown, DownUp, AsPlayed, Random };

enum class ArpDivision {
    Whole, Half, Quarter, Eighth, Sixteenth, ThirtySecond,
    HalfTriplet, QuarterTriplet, EighthTriplet, SixteenthTriplet,
};

enum class ArpVelocity { AsPlayed, Fixed, Random };

// Where the steps' time comes from: the Tempo knob, or MIDI clock from another
// app or device (decisions.md, "Following MIDI clock"). KeyEDO's
// arpRateSource, whose only value was "Internal".
enum class ArpSync { Internal, MidiClock };

inline constexpr int kArpPatterns = 6;
inline constexpr int kArpDivisions = 10;
inline constexpr int kArpVelocities = 3;
inline constexpr int kArpSyncs = 2;

// KeyEDO's names, as its documents store them ("Up-Down", "1/8T", "As Played").
const char* arpPatternName(ArpPattern p);
const char* arpDivisionName(ArpDivision d);
const char* arpVelocityName(ArpVelocity v);
const char* arpSyncName(ArpSync s);   // "Internal", "MIDI Clock"

// A step's length in quarter notes.
double quarterNotes(ArpDivision d);
// And in MIDI clocks, 24 a quarter note: 1/16 is 6, 1/8T is 8.
int clocksPerStep(ArpDivision d);

struct ArpConfig {
    bool        enabled  = false;
    ArpPattern  pattern  = ArpPattern::Up;
    ArpDivision division = ArpDivision::Sixteenth;
    double      bpm      = 120;     // 1..999
    double      gate     = 0.5;     // how much of a step the note sounds, 0.01..1
    int         octaves  = 1;       // the pattern, then again an octave up each: 1..4
    ArpVelocity velocity = ArpVelocity::AsPlayed;
    int         fixedVelocity = 64; // 7-bit, for ArpVelocity::Fixed (KeyEDO's 0x7F00)
    bool        hold     = false;   // released notes stay in the pool
    // Our own, not KeyEDO's. Swing: how much of a pair of steps the first
    // takes, as a drum machine's (0.5 straight, 2/3 a triplet feel, 0.75 the
    // most), so every second step comes late. Slop: each step after the first
    // early or late by up to this many milliseconds, at random (0..50), never
    // more than a quarter of a step.
    double      swing    = 0.5;     // 0.5..0.75
    double      slop     = 0;       // ms, 0..50
    ArpSync     sync     = ArpSync::Internal;
    // Our own: only latched notes (Shift, or Latch) and those Hold already
    // keeps are stepped through; the others play straight through, as if it
    // were off, until they're latched.
    bool        latchedOnly = false;

    // Seconds between steps.
    double stepLength() const;

    bool operator==(const ArpConfig&) const = default;
};

class Arpeggiator final : public NoteSink {
public:
    // Seconds on a steady clock.
    using Clock = std::function<double()>;
    // The note `octaves` octaves (1200 cents each) above `note`: the layout's
    // key for that pitch, so EDO note numbers stay right. The default adds
    // 12 to the pitch and the number.
    using OctaveFinder = std::function<Note(const Note& note, int octaves)>;

    Arpeggiator(NoteSink& out, Clock clock);

    // Turning it off silences its note but keeps what Hold kept, to play
    // again when it's turned on; the caller releases what's pressed first.
    // Other changes apply from the next step, the tempo keeping its phase.
    void setConfig(const ArpConfig& config);
    const ArpConfig& config() const { return config_; }

    void setOctaveFinder(OctaveFinder finder) { octave_ = std::move(finder); }
    // The default: 12 added to the pitch and the number, and an id of its own.
    static Note octaveAbove(const Note& note, int octaves);
    void seed(unsigned s) { random_.seed(s); }   // Random pattern and velocity

    // MIDI clock, at `at` on the clock, as it arrives (any sync: the tempo is
    // measured either way). With ArpSync::MidiClock the steps start on the
    // clocks: a step every clocksPerStep(), counted from Start, so the
    // pattern lines up with the sender's bars. Start restarts the pattern,
    // Stop silences it (the notes stay), Continue carries on from where Song
    // Position put it. Start and Continue start it and Stop stops it as
    // Space does (stopped()), the last of them winning, so Space can play it
    // on the clocks while the sender is stopped. Clocks with no Start ever
    // seen (gear that sends only clocks) play too. No clock for
    // kClockTimeout: silent until it's back.
    void clockTick(double at);
    void clockStart();
    void clockContinue();
    void clockStop();
    void songPosition(int sixteenths);
    static constexpr double kClockTimeout = 0.5;   // seconds
    // The clock's tempo, measured, while clocks are arriving; else nullopt.
    std::optional<double> clockBpm() const;
    // Synced, notes to play, and no clock playing them (stopped, or none).
    bool waitingForClock() const;

    // Sends what's due by now: note-offs at the gate, the next step's note.
    void advance();
    // When advance() next has something to do; std::nullopt while idle.
    std::optional<double> nextEvent() const;
    bool running() const { return running_ || active_.has_value(); }

    // Stopped (Space; decisions.md, "Space stops and starts the arpeggiator"):
    // its note ends and the steps wait, while the pool keeps its notes and
    // takes new ones in silence. Started again, the pattern begins at its
    // first step, at once (synced, at the next step's clock). It stays
    // stopped through Clear and Escape. Synced, the sender's Stop stops it
    // and its Start or Continue starts it.
    void setStopped(bool stopped);
    bool stopped() const { return stopped_; }
    // Whether turning it on leaves it stopped, to be started by Space (the
    // "Space starts and stops" preference); otherwise it starts at once.
    void setStartsStopped(bool s) { startsStopped_ = s; }

    // Silences its note and empties the pool, Hold or not (the Clear button,
    // All Notes Off, Escape, a new layout).
    void stop();

    // For drawing, by Note::id: in the pool (played or held), held only by
    // Hold, and the note the step is sounding now.
    bool inPool(int id) const;
    bool heldByHold(int id) const;
    bool sounding(int id) const { return active_ && active_->out.id == id; }

    // A rest: the note stays in the pool and keeps its steps, but they sound
    // nothing (right-click, or Alt with its computer key). It goes with the
    // note, so playing it again after it's let go plays it.
    bool resting(int id) const;
    void setRest(int id, bool rest);
    void toggleRest(int id) { setRest(id, !resting(id)); }

    // The notes Hold keeps (not those still pressed), in the order played,
    // with their velocities: the app's session saves them, and keep()s them
    // when it's restored.
    std::vector<std::pair<Note, std::uint16_t>> heldNotes() const;
    // The whole pool, in the order played: `kept` if only Hold keeps it.
    struct PoolNote {
        Note          note;
        std::uint16_t velocity;
        bool          kept;
        bool          rest;
    };
    std::vector<PoolNote> pool() const;
    // A note into the pool as Hold keeps it, without its being played: on or
    // off, as it was when the session was saved.
    void keep(const Note& note, std::uint16_t velocity, bool rest = false);

    // NoteSink
    void noteOn(const Note& note, std::uint16_t velocity) override;
    void noteOff(int id) override;
    void letGo(int id) override;   // out of the pool, Hold or not
    void latched(int id, bool on) override;   // latchedOnly: into the pool, or out to play straight
    void glide(int id, double pitch) override;
    void pitchBend(std::optional<int> id, double value) override;
    void controller(std::optional<int> id, int number, double value) override;
    void pressure(std::optional<int> id, double value) override;

private:
    // A note in the pool, and the per-note expression played on it, sent
    // again after each of its steps' note-ons (Per-Note Management resets it).
    struct Slot {
        Note          note;
        std::uint16_t velocity = 0;
        bool          pressed = true;   // false: Hold keeps it
        bool          rest = false;     // its steps sound nothing
        std::optional<double> bend, pressure;
        std::map<int, double> controllers;
    };
    struct Step {
        int id;        // the slot's Note::id
        int octave;    // above it
    };
    struct Active {
        int  from;     // the slot's Note::id
        int  octave;
        Note out;      // what was sent
    };

    bool on() const { return config_.enabled; }
    bool synced() const { return config_.sync == ArpSync::MidiClock; }
    bool clockAlive(double now) const { return lastTick_ >= 0 && now - lastTick_ < kClockTimeout; }
    double stepLength() const;   // seconds: the tempo's, or the clock's
    Slot* slot(int id);
    void rebuild();
    void start();
    void remove(int id);
    // latchedOnly: the notes playing straight through.
    Slot* direct(int id);
    void playDirect(Slot s);     // sounds it, and keeps track of it
    void endDirect(int id);
    void regroup();              // latchedOnly changed: each note to where it belongs now
    void fire(double at, double grid);
    void schedule();
    void silence();
    void idle();
    std::uint16_t velocityFor(const Slot& s);
    void reapply(const Slot& s, int id);

    NoteSink& out_;
    Clock clock_;
    OctaveFinder octave_;
    ArpConfig config_;
    std::mt19937 random_;

    std::vector<Slot> pool_;        // in the order played
    std::vector<Slot> direct_;      // latchedOnly: held but not latched, sounding past the pool
    std::set<int> latched_;         // Note::ids latched, whatever the mode
    std::vector<Step> sequence_;    // the pattern, octaves included
    std::size_t index_ = 0;         // the next step
    std::optional<Step> played_;    // the last one
    bool running_ = false;
    bool stopped_ = false;          // by Space, or synced the sender's Stop: the steps wait
    bool startsStopped_ = false;    // turned on, it waits for Space
    // The steps' grid, straight, and where swing and slop move them from it.
    double last_ = 0;               // where the last step was on the grid
    double grid_ = 0;               // where the next one is
    long   count_ = 0;              // steps played since the first: odd ones swing
    double jitter_ = 0;             // the next one's slop, seconds
    double next_ = 0;               // when the next one begins
    std::optional<Active> active_;  // the note the arpeggiator is sounding
    double offAt_ = 0;              // when its gate ends
    // MIDI clock.
    long   ticks_ = 0;              // the next clock's place, from Start (or Song Position)
    bool   playing_ = false;        // after Start or Continue, until Stop
    bool   transport_ = false;      // a Start, Stop or Continue seen
    double lastTick_ = -1;          // when the last clock came (< 0: none)
    double tickPeriod_ = 0;         // seconds between clocks, smoothed (0: unknown)
    bool   due_ = false;            // synced: a clock began a step, at next_
};

} // namespace kedo
