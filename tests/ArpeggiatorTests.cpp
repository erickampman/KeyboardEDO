// Arpeggiator: KeyEDO's patterns, divisions, gate, octave span, velocity
// source and hold, as a NoteSink between the Performer and the output, with
// time stepped by hand.

#include <algorithm>
#include <set>
#include <string>
#include <vector>

#include "Check.h"
#include "kedo/Arpeggiator.h"
#include "kedo/Performer.h"

using namespace kedo;
using test::near;

namespace {

// Records each call, with the time it was made.
struct Recorder final : NoteSink {
    double* clock = nullptr;
    struct Call {
        std::string what;
        int id = 0;
        double at = 0, value = 0;
        Note note;
    };
    std::vector<Call> calls;

    void add(std::string what, int id, double value = 0, Note n = {}) {
        calls.push_back({std::move(what), id, *clock, value, n});
    }
    void noteOn(const Note& n, std::uint16_t v) override { add("on", n.id, v, n); }
    void noteOff(int id) override { add("off", id); }
    void glide(int id, double p) override { add("glide", id, p); }
    void pitchBend(std::optional<int> id, double v) override { add(id ? "bend" : "bend ch", id.value_or(-1), v); }
    void controller(std::optional<int> id, int c, double v) override {
        add((id ? "cc " : "cc ch ") + std::to_string(c), id.value_or(-1), v);
    }
    void pressure(std::optional<int> id, double v) override { add(id ? "pressure" : "pressure ch", id.value_or(-1), v); }

    // The note-ons' ids, in order.
    std::vector<int> ons() const {
        std::vector<int> out;
        for (const auto& c : calls)
            if (c.what == "on") out.push_back(c.id);
        return out;
    }
    int count(const std::string& what) const {
        return int(std::count_if(calls.begin(), calls.end(), [&](const Call& c) { return c.what == what; }));
    }
};

struct Rig {
    double now = 100;   // seconds
    Recorder out;
    Arpeggiator arp{out, [this] { return now; }};
    Rig(ArpConfig c = {.enabled = true}) {
        out.clock = &now;
        arp.setConfig(c);
    }
    // Moves time on in small ticks, as the app's thread would wake.
    void run(double seconds) {
        const double end = now + seconds;
        while (now < end - 1e-9) {
            const auto next = arp.nextEvent();
            now = next && *next < end ? std::max(now, *next) : end;
            arp.advance();
        }
    }
};

// A note with pitch `pitch`, numbered as given (default: the pitch).
Note note(int id, double pitch, int number = -1) {
    return {.id = id, .number = std::uint8_t(number < 0 ? int(pitch) : number), .pitch = pitch};
}

void off() {
    Rig r({.enabled = false});
    r.arp.noteOn(note(1, 60), 1000);
    r.arp.glide(1, 61);
    r.arp.pitchBend(1, 0.5);
    r.arp.controller(std::nullopt, 74, 0.25);
    r.arp.pressure(1, 0.75);
    r.arp.noteOff(1);
    CHECK(r.out.calls.size() == 6);
    CHECK(r.out.calls[0].what == "on" && r.out.calls[0].value == 1000);
    CHECK(r.out.calls[1].what == "glide" && r.out.calls[1].value == 61);
    CHECK(r.out.calls[2].what == "bend" && r.out.calls[2].id == 1);
    CHECK(r.out.calls[3].what == "cc ch 74");
    CHECK(r.out.calls[5].what == "off");
    CHECK(!r.arp.running() && !r.arp.nextEvent());
}

// 120 bpm sixteenths: a step every 0.125 s, the first at once, each note
// sounding half of its step.
void timing() {
    Rig r;
    r.arp.noteOn(note(1, 60), 1000);
    CHECK(r.out.calls.size() == 1 && r.out.calls[0].what == "on" && r.out.calls[0].at == 100);
    CHECK(r.arp.nextEvent() && near(*r.arp.nextEvent(), 100.0625));
    r.run(0.49);
    // On at 0, .125, .25, .375; off half a step after each.
    std::vector<double> on, offs;
    for (const auto& c : r.out.calls) (c.what == "on" ? on : offs).push_back(c.at - 100);
    CHECK(on.size() == 4 && offs.size() == 4);
    for (size_t i = 0; i < on.size() && i < offs.size(); ++i) {
        CHECK(near(on[i], 0.125 * i));
        CHECK(near(offs[i], 0.125 * i + 0.0625));
    }
    CHECK(near(ArpConfig{.division = ArpDivision::EighthTriplet}.stepLength(), 0.5 / 3));
    CHECK(near(ArpConfig{.division = ArpDivision::Quarter, .bpm = 90}.stepLength(), 60.0 / 90));
    CHECK(near(ArpConfig{.division = ArpDivision::Whole, .bpm = 60}.stepLength(), 4.0));
}

// Gate 100%: each note ends as the next begins, never overlapping.
void fullGate() {
    Rig r({.enabled = true, .gate = 1.0});
    r.arp.noteOn(note(1, 60), 1000);
    r.arp.noteOn(note(2, 64), 1000);
    r.run(0.3);
    std::vector<std::string> seq;
    for (const auto& c : r.out.calls) seq.push_back(c.what);
    CHECK((seq == std::vector<std::string>{"on", "off", "on", "off", "on"}));
    CHECK(near(r.out.calls[1].at, r.out.calls[2].at));
}

// The note-ons' times, from 100.
std::vector<double> onsets(const Rig& r) {
    std::vector<double> on;
    for (const auto& c : r.out.calls)
        if (c.what == "on") on.push_back(c.at - 100);
    return on;
}

// Swing: every second step late, the first of a pair taking the swing's share
// of it; each gate a share of the time until the next step.
void swing() {
    Rig r({.enabled = true, .gate = 0.5, .swing = 0.75});
    r.arp.noteOn(note(1, 60), 1000);
    r.run(0.49);
    const std::vector<double> on = onsets(r);
    CHECK(on.size() == 4 && near(on[0], 0) && near(on[1], 0.1875) && near(on[2], 0.25) && near(on[3], 0.4375));
    std::vector<double> offs;
    for (const auto& c : r.out.calls)
        if (c.what == "off") offs.push_back(c.at - 100);
    CHECK(offs.size() >= 2 && near(offs[0], 0.09375) && near(offs[1], 0.1875 + 0.03125));

    // Out of range: clamped. A change applies from the next step.
    Rig c({.enabled = true, .swing = 2});
    CHECK(c.arp.config().swing == 0.75);
    c.arp.setConfig({.enabled = true, .swing = 0});
    CHECK(c.arp.config().swing == 0.5);
    c.arp.noteOn(note(1, 60), 1000);
    c.run(0.01);
    c.arp.setConfig({.enabled = true, .swing = 2.0 / 3});
    c.run(0.3);
    const std::vector<double> later = onsets(c);
    CHECK(later.size() == 3 && near(later[1], 0.25 * 2 / 3) && near(later[2], 0.25));
}

// Slop: each step after the first early or late at random, by no more than
// the slop or a quarter of a step; the steps keep their order.
void slop() {
    Rig r({.enabled = true, .slop = 20});
    r.arp.seed(3);
    r.arp.noteOn(note(1, 60), 1000);
    r.run(2.0);
    const std::vector<double> on = onsets(r);
    CHECK(on.size() == 16 && on[0] == 0);
    bool moved = false;
    for (size_t i = 0; i < on.size(); ++i) {
        CHECK(std::abs(on[i] - 0.125 * i) <= 0.020 + 1e-9);
        moved = moved || std::abs(on[i] - 0.125 * i) > 1e-6;
    }
    CHECK(moved);

    // Fast, swung and sloppy: never more than a quarter step, never out of order.
    Rig f({.enabled = true, .division = ArpDivision::ThirtySecond, .bpm = 999, .swing = 0.75, .slop = 50});
    f.arp.seed(5);
    f.arp.noteOn(note(1, 60), 1000);
    f.run(0.5);
    const std::vector<double> fast = onsets(f);
    const double step = f.arp.config().stepLength();
    CHECK(fast.size() > 50);
    for (size_t i = 0; i < fast.size(); ++i) {
        const double grid = step * i + (i % 2 ? step / 2 : 0);
        CHECK(std::abs(fast[i] - grid) <= step / 4 + 1e-9);
        if (i) CHECK(fast[i] >= fast[i - 1]);
    }
    CHECK(f.out.count("on") - f.out.count("off") <= 1);
}

std::vector<int> pattern(ArpPattern p, int octaves = 1, int steps = 0) {
    Rig r({.enabled = true, .pattern = p, .octaves = octaves});
    r.arp.seed(7);
    // Played out of pitch order, and numbered unlike their pitches (a custom
    // layout's might be): the patterns go by pitch.
    r.arp.noteOn(note(3, 67, 1), 1000);
    r.arp.noteOn(note(1, 60, 3), 1000);
    r.arp.noteOn(note(4, 72, 0), 1000);
    r.arp.noteOn(note(2, 64, 2), 1000);
    r.out.calls.clear();
    r.run(0.125 * (steps ? steps : 8) + 0.01);
    return r.out.ons();
}

void patterns() {
    // The first note plays at once; then the pool has all four.
    using V = std::vector<int>;
    // Note 3 (67) played first, at once; the steps after it carry on from
    // it in the pattern of all four, rather than starting it again.
    CHECK((pattern(ArpPattern::Up) == V{4, 1, 2, 3, 4, 1, 2, 3}));
    CHECK((pattern(ArpPattern::Down) == V{2, 1, 4, 3, 2, 1, 4, 3}));
    CHECK((pattern(ArpPattern::UpDown, 1, 12) == V{4, 3, 2, 1, 2, 3, 4, 3, 2, 1, 2, 3}));
    CHECK((pattern(ArpPattern::DownUp, 1, 12) == V{2, 1, 2, 3, 4, 3, 2, 1, 2, 3, 4, 3}));
    CHECK((pattern(ArpPattern::AsPlayed) == V{1, 4, 2, 3, 1, 4, 2, 3}));
    // Random: shuffled afresh each round, so each note comes round, and not
    // in one fixed order.
    const V random = pattern(ArpPattern::Random, 1, 16);
    CHECK(random.size() == 16);
    for (const int id : {1, 2, 3, 4}) CHECK(std::count(random.begin(), random.end(), id) >= 3);
    CHECK(!std::equal(random.begin(), random.begin() + 4, random.begin() + 4) ||
          !std::equal(random.begin() + 4, random.begin() + 8, random.begin() + 8));
    // Two notes going up and down don't repeat their ends.
    Rig r({.enabled = true, .pattern = ArpPattern::UpDown});
    r.arp.noteOn(note(1, 60), 1000);
    r.arp.noteOn(note(2, 64), 1000);
    r.run(0.5 - 0.01);
    CHECK((r.out.ons() == V{1, 2, 1, 2}));
}

// KeyEDO's octave span: the pattern, then the pattern an octave higher.
void octaves() {
    Rig r({.enabled = true, .pattern = ArpPattern::UpDown, .octaves = 2});
    r.arp.noteOn(note(1, 60), 1000);
    r.arp.noteOn(note(2, 64), 1000);
    r.arp.noteOn(note(3, 67), 1000);
    r.out.calls.clear();
    r.run(0.125 * 8 + 0.01);
    std::vector<double> pitches;
    for (const auto& c : r.out.calls)
        if (c.what == "on") pitches.push_back(c.note.pitch);
    // After the first note (60) the pool has all three: 64 67 64 | 72 76 79 76 | 60 ...
    CHECK((pitches == std::vector<double>{64, 67, 64, 72, 76, 79, 76, 60}));
    // Without a layout, an octave up is 12 more in pitch and number, with an
    // id of its own; each step ends before the next.
    for (const auto& c : r.out.calls)
        if (c.what == "on" && c.note.pitch >= 72) {
            CHECK(c.note.number == int(c.note.pitch));
            CHECK(c.note.id != 1 && c.note.id != 2 && c.note.id != 3);
        }
    // (The first note's on was cleared; its off is here, the last note's not yet.)
    CHECK(r.out.count("on") == r.out.count("off"));

    // The layout's own note for the octave: a 31-EDO step 31 above.
    Rig e({.enabled = true, .octaves = 3});
    e.arp.setOctaveFinder([](const Note& n, int octaves) {
        Note up = n;
        up.id = n.id + 31 * octaves;
        up.number = std::uint8_t(n.number + 31 * octaves);
        up.pitch = n.pitch + 12 * octaves;
        return up;
    });
    e.arp.noteOn(note(10, 57, 10), 1000);
    e.run(0.3);   // the third step in its gate
    CHECK(e.out.ons() == (std::vector<int>{10, 41, 72}));
    CHECK(e.out.calls[2].note.number == 41 && near(e.out.calls[2].note.pitch, 69));
    CHECK(e.arp.sounding(72) && !e.arp.sounding(10));
}

// Releasing: a note leaves the pool; the last one up silences at once.
void release() {
    Rig r;
    r.arp.noteOn(note(1, 60), 1000);
    r.arp.noteOn(note(2, 64), 1000);
    r.run(0.25 - 0.01);   // 1, 2
    r.arp.noteOff(1);
    r.run(0.25);          // 2, 2
    CHECK((r.out.ons() == std::vector<int>{1, 2, 2, 2}));
    r.run(0.03);          // into the last one's gate
    CHECK(r.out.calls.back().what == "on");
    r.arp.noteOff(2);
    CHECK(r.out.calls.back().what == "off" && r.out.calls.back().at == r.now);
    CHECK(!r.arp.running() && !r.arp.nextEvent());
    // A new note starts again at once.
    r.now += 3.3;
    r.arp.noteOn(note(5, 70), 1000);
    CHECK(r.out.calls.back().what == "on" && r.out.calls.back().id == 5);
}

// Hold (KeyEDO's): released notes stay, new ones add to them, and only
// stopping (or turning Hold off) clears them.
void hold() {
    Rig r({.enabled = true, .hold = true});
    r.arp.noteOn(note(1, 60), 1000);
    r.arp.noteOff(1);
    CHECK(r.arp.inPool(1) && r.arp.heldByHold(1));
    r.arp.noteOn(note(2, 64), 1000);
    CHECK(r.arp.inPool(2) && !r.arp.heldByHold(2));
    r.arp.noteOff(2);
    r.run(0.51);
    CHECK((r.out.ons() == std::vector<int>{1, 2, 1, 2, 1}));
    // What Hold keeps, for the session: in the order played.
    const auto held = r.arp.heldNotes();
    CHECK(held.size() == 2 && held[0].first.id == 1 && held[1].first.id == 2 && held[0].second == 1000);
    // Struck again, it's let go, as a latched note is; its key's release
    // then does nothing.
    r.arp.noteOn(note(1, 60), 1000);
    CHECK(!r.arp.inPool(1) && r.arp.running());
    r.arp.noteOff(1);
    CHECK(!r.arp.inPool(1));
    CHECK(r.arp.heldNotes().size() == 1 && r.arp.heldNotes()[0].first.id == 2);
    // letGo (a latched note struck again) ends a pressed note, Hold or not.
    r.arp.noteOn(note(1, 60), 1000);
    r.arp.letGo(1);
    CHECK(!r.arp.inPool(1));
    // Hold off: what only Hold kept goes.
    r.arp.noteOn(note(1, 60), 1000);
    r.arp.setConfig({.enabled = true, .hold = false});
    CHECK(r.arp.inPool(1) && !r.arp.inPool(2) && r.arp.running());
    r.arp.setConfig({.enabled = true, .hold = true});
    r.arp.stop();
    CHECK(!r.arp.inPool(1) && !r.arp.running());
    CHECK(r.out.count("on") == r.out.count("off"));
}

// A rest keeps its note's steps, and its octave copies', in silence; it goes
// with the note, and comes back with keep().
void rests() {
    Rig r({.enabled = true, .octaves = 2, .hold = true});
    r.arp.noteOn(note(1, 60), 1000);
    r.arp.noteOn(note(2, 64), 1000);
    r.arp.noteOff(1);
    r.arp.noteOff(2);
    r.arp.setRest(2, true);
    CHECK(r.arp.resting(2) && !r.arp.resting(1) && r.arp.pool()[1].rest);
    r.run(0.99);   // eight 1/16 steps at 120: 1 2 1+12 2+12, twice
    const int up = Arpeggiator::octaveAbove(note(1, 60), 1).id;
    CHECK((r.out.ons() == std::vector<int>{1, up, 1, up}));
    // The steps keep their times: the second 1 at the fifth step.
    std::vector<double> at;
    for (const auto& c : r.out.calls)
        if (c.what == "on") at.push_back(c.at);
    CHECK(near(at[1] - at[0], 0.25) && near(at[2] - at[0], 0.5));
    r.arp.toggleRest(2);
    CHECK(!r.arp.resting(2));
    r.arp.toggleRest(1);
    r.run(0.5);
    CHECK((r.out.ons() == std::vector<int>{1, up, 1, up, 2, Arpeggiator::octaveAbove(note(2, 64), 1).id}));
    // Struck again it's let go, rest and all; played once more, it sounds.
    r.arp.noteOn(note(1, 60), 1000);
    CHECK(!r.arp.inPool(1) && !r.arp.resting(1));
    r.arp.keep(note(1, 60), 1000, true);
    CHECK(r.arp.resting(1) && r.arp.heldByHold(1));
    r.arp.stop();
    CHECK(r.out.count("on") == r.out.count("off"));
}

// Off, it keeps what Hold kept, silent, and plays it when on again; keep()
// fills it as a session restores it, on or off.
void holdKeptWhileOff() {
    Rig r({.enabled = true, .hold = true});
    r.arp.noteOn(note(1, 60), 1000);
    r.arp.noteOff(1);
    r.arp.setConfig({.enabled = false, .hold = true});
    CHECK(r.arp.heldByHold(1) && !r.arp.running() && !r.arp.nextEvent());
    CHECK(r.out.count("on") == r.out.count("off"));
    r.arp.keep(note(2, 64), 900);
    CHECK(r.arp.heldNotes().size() == 2 && !r.arp.running());
    const auto before = r.out.count("on");
    r.arp.setConfig({.enabled = true, .hold = true});
    CHECK(r.arp.running() && r.out.count("on") == before + 1 && r.out.calls.back().id == 1);
    r.run(0.13);   // a 1/16 step at 120
    CHECK(r.out.ons().back() == 2);
    // Hold off while off: they go.
    r.arp.setConfig({.enabled = false, .hold = true});
    r.arp.setConfig({.enabled = false, .hold = false});
    CHECK(r.arp.heldNotes().empty());
}

void velocity() {
    {
        Rig r;
        r.arp.noteOn(note(1, 60), 1234);
        CHECK(r.out.calls[0].value == 1234);
    }
    {
        Rig r({.enabled = true, .velocity = ArpVelocity::Fixed, .fixedVelocity = 127});
        r.arp.noteOn(note(1, 60), 1234);
        CHECK(r.out.calls[0].value == 0xFFFF);
        r.arp.setConfig({.enabled = true, .velocity = ArpVelocity::Fixed, .fixedVelocity = 64});
        r.run(0.125);
        CHECK(r.out.calls.back().what == "on" && near(r.out.calls.back().value, 64 * 0xFFFF / 127));
    }
    {
        Rig r({.enabled = true, .velocity = ArpVelocity::Random});
        r.arp.seed(1);
        r.arp.noteOn(note(1, 60), 1234);
        r.run(4);
        std::set<double> seen;
        for (const auto& c : r.out.calls)
            if (c.what == "on") {
                CHECK(c.value >= 0x3F00 && c.value <= 0xFFFF);
                seen.insert(c.value);
            }
        CHECK(seen.size() > 20);
    }
}

// A tempo change keeps the phase: the next step is the new length after the
// last one.
void tempo() {
    Rig r;
    r.arp.noteOn(note(1, 60), 1000);
    r.run(0.1);
    r.arp.setConfig({.enabled = true, .bpm = 60});   // a step of 0.25 s
    r.run(0.5);
    std::vector<double> on;
    for (const auto& c : r.out.calls)
        if (c.what == "on") on.push_back(c.at - 100);
    CHECK(on.size() == 3 && near(on[1], 0.25) && near(on[2], 0.5));
    // A gate shortened applies from the next note.
    r.arp.setConfig({.enabled = true, .bpm = 60, .gate = 0.1});
    r.run(0.26);
    CHECK(near(r.out.calls.back().at - r.out.calls[r.out.calls.size() - 2].at, 0.025));

    // A stall of seconds plays one step, not the ones missed.
    Rig s;
    s.arp.noteOn(note(1, 60), 1000);
    s.now += 5;
    s.arp.advance();
    CHECK(s.out.count("on") == 2);
    CHECK(near(*s.arp.nextEvent(), s.now + 0.0625));
}

// Turning it on or off empties the pool and silences it; changes to the
// pattern apply from the next step.
void toggling() {
    Rig r({.enabled = true, .hold = true});
    r.arp.noteOn(note(1, 60), 1000);
    r.arp.setConfig({.enabled = false, .hold = true});
    CHECK(r.out.calls.back().what == "off" && !r.arp.inPool(1) && !r.arp.running());
    r.arp.setConfig({.enabled = true, .hold = true});
    CHECK(!r.arp.running());
    r.arp.noteOn(note(1, 60), 1000);
    r.arp.noteOn(note(2, 64), 1000);
    r.arp.noteOn(note(3, 67), 1000);
    r.arp.setConfig({.enabled = true, .pattern = ArpPattern::Down, .hold = true});
    r.out.calls.clear();
    r.run(0.375 + 0.01);
    // Down, carrying on from note 1, which played last.
    CHECK((r.out.ons() == std::vector<int>{3, 2, 1}));
}

// A note's own expression goes to its steps, and again after each one's
// note-on; the channel's passes through. A glide moves the note's pitch.
void expression() {
    Rig r({.enabled = true, .octaves = 2});
    r.arp.noteOn(note(1, 60), 1000);   // on 1
    r.arp.pitchBend(1, 0.5);
    r.arp.controller(1, 74, 0.25);
    r.arp.pressure(std::nullopt, 0.75);
    CHECK(r.out.calls[1].what == "bend" && r.out.calls[1].id == 1 && r.out.calls[1].value == 0.5);
    CHECK(r.out.calls[2].what == "cc 74" && r.out.calls[2].id == 1);
    CHECK(r.out.calls[3].what == "pressure ch");
    r.out.calls.clear();
    r.run(0.125);   // off 1, on the octave copy, its bend and controller
    CHECK(r.out.calls.size() == 4);
    const int up = r.out.calls[1].id;
    CHECK(r.out.calls[1].what == "on" && up != 1);
    CHECK(r.out.calls[2].what == "bend" && r.out.calls[2].id == up && r.out.calls[2].value == 0.5);
    CHECK(r.out.calls[3].what == "cc 74" && r.out.calls[3].id == up);
    // Expression on a note in the pool that isn't sounding is kept for later.
    r.arp.noteOn(note(2, 64), 1000);
    r.out.calls.clear();
    r.arp.pressure(2, 0.5);
    CHECK(r.out.calls.empty());
    // Glide: the sounding octave copy follows, an octave up.
    r.arp.glide(1, 61);
    CHECK(r.out.calls.size() == 1 && r.out.calls[0].what == "glide" && r.out.calls[0].id == up &&
          r.out.calls[0].value == 73);
}

// Between a Performer and the output: keys pressed join the pool; the
// Performer's latch holds them there too.
void withPerformer() {
    const Tuning t;
    const PianoLayout piano(t, 21, 108);
    Rig r;
    Performer p(r.arp);
    p.setLayout(&piano);
    const Note a = t.note(36), cs = t.note(40);
    p.keyDown(1, a);
    p.keyDown(2, cs, {.latch = true});
    p.keyUp(2, {.latch = true});
    CHECK(r.arp.inPool(a.id) && r.arp.inPool(cs.id) && !r.arp.heldByHold(cs.id));
    r.run(0.25 - 0.01);
    CHECK(r.out.ons().size() == 2);
    p.releaseAll();
    CHECK(!r.arp.running());
    CHECK(r.out.count("on") == r.out.count("off"));
}

// Hover expression reaches a note Hold keeps once the key is let go, as
// the app wires it: the step playing it bends (ReleaseUMP R2-30).
void hoverThroughHold() {
    const Tuning t;
    const PianoLayout piano(t, 21, 108);
    Rig r({.enabled = true, .hold = true});
    Performer p(r.arp);
    p.setLayout(&piano);
    p.setHoverAlso([&] {
        std::vector<int> ids;
        for (const auto& n : r.arp.pool()) ids.push_back(n.note.id);
        return ids;
    });
    PlayConfig c;
    c.horizontal = HorizontalControl::PitchBend;
    p.setConfig(c);
    const Note a = t.note(36);
    p.keyDown(1, a);
    p.keyUp(1);
    CHECK(r.arp.heldByHold(a.id));
    r.run(0.01);
    const int before = r.out.count("bend");
    p.hoverBegin({0, 0});
    p.hoverMove({75, 0});   // half the default 150
    CHECK(r.out.count("bend") == before + 1 && near(r.out.calls.back().value, 0.5));
    p.hoverEnd();
    CHECK(near(r.out.calls.back().value, 0));
}

} // namespace

// Space: stopped, the note ends and the steps wait, the pool keeping its
// notes and taking new ones in silence; started, the pattern begins at its
// first step, at once. Clear keeps it stopped; turning it off and on starts it,
// unless it starts stopped ("Space starts and stops"), when it waits for Space.
void stopping() {
    Rig r({.enabled = true, .hold = true});
    r.arp.noteOn(note(1, 60), 1000);
    r.arp.noteOn(note(2, 64), 1000);
    r.run(0.13);   // 1/16 at 120 bpm: 0.125 s a step
    CHECK((r.out.ons() == std::vector<int>{1, 2}));
    r.arp.setStopped(true);
    CHECK(r.arp.stopped() && !r.arp.running() && !r.arp.nextEvent());
    CHECK(r.out.calls.back().what == "off" && r.out.calls.back().id == 2);
    // Played while stopped: into the pool, silent.
    r.arp.noteOn(note(3, 67), 1000);
    r.arp.noteOff(3);
    r.run(1);
    CHECK(r.out.count("on") == 2 && r.arp.inPool(1) && r.arp.inPool(3));
    // Started: from the first step, now.
    r.arp.setStopped(false);
    CHECK(r.out.calls.back().what == "on" && r.out.calls.back().id == 1 && r.out.calls.back().at == r.now);
    r.run(0.26);
    CHECK((r.out.ons() == std::vector<int>{1, 2, 1, 2, 3}));
    // Stopped through Clear: what's played after waits.
    r.arp.setStopped(true);
    r.arp.stop();
    r.arp.noteOn(note(4, 62), 1000);
    r.arp.noteOff(4);   // Hold keeps it
    r.run(0.5);
    CHECK(r.out.count("on") == 5 && r.arp.stopped());
    // Off and on again: running, playing what Hold kept.
    r.arp.setConfig({.enabled = false, .hold = true});
    r.arp.setConfig({.enabled = true, .hold = true});
    CHECK(!r.arp.stopped() && r.arp.running() && r.out.ons().back() == 4);

    // Starting stopped: turned on, it waits, silent, for Space.
    Rig s;
    s.arp.setConfig({.enabled = false, .hold = true});
    s.arp.setStartsStopped(true);
    s.arp.keep(note(1, 60), 1000);
    s.arp.setConfig({.enabled = true, .hold = true});
    s.arp.noteOn(note(2, 64), 1000);
    s.run(1);
    CHECK(s.arp.stopped() && s.out.count("on") == 0);
    s.arp.setStopped(false);
    s.run(0.13);
    CHECK((s.out.ons() == std::vector<int>{1, 2}));
    // Set while it plays: it plays on.
    Rig t;
    t.arp.setStartsStopped(true);
    t.arp.noteOn(note(1, 60), 1000);
    CHECK(!t.arp.stopped() && t.out.count("on") == 1);
}

// --- MIDI clock -------------------------------------------------------------------

// Clocks at `bpm`, `count` of them, each at its time, time running on between.
void clocks(Rig& r, int count, double bpm = 120) {
    const double period = 60.0 / (24 * bpm);
    for (int i = 0; i < count; ++i) {
        r.run(period);
        r.arp.clockTick(r.now);
        r.arp.advance();
    }
}

std::vector<double> onTimes(const Recorder& out) {
    std::vector<double> t;
    for (const auto& c : out.calls)
        if (c.what == "on") t.push_back(c.at);
    return t;
}

// Synced, the steps start on the clocks: 1/16 is every 6, from Start. A note
// waits for the clock that begins the next step.
void clockSteps() {
    Rig r({.enabled = true, .sync = ArpSync::MidiClock});
    r.arp.noteOn(note(1, 60), 1000);
    r.arp.noteOn(note(2, 64), 1000);
    CHECK(r.out.calls.empty() && r.arp.waitingForClock());
    r.run(1.0);
    CHECK(r.out.calls.empty());   // no clock: nothing
    r.arp.clockStart();
    clocks(r, 1);   // clock 0 begins a step
    CHECK((r.out.ons() == std::vector<int>{1}) && !r.arp.waitingForClock());
    const double first = r.now;
    clocks(r, 24);   // clocks 1..24: steps at 6, 12, 18, 24
    CHECK((r.out.ons() == std::vector<int>{1, 2, 1, 2, 1}));
    const auto t = onTimes(r.out);
    for (std::size_t i = 1; i < t.size(); ++i) CHECK(near(t[i] - t[i - 1], 0.125));
    CHECK(near(t[0], first));
    // Each note ends at its gate (half a step), before the next.
    CHECK(r.out.count("off") >= 4);
    CHECK(r.arp.clockBpm() && near(*r.arp.clockBpm(), 120, 0.01));
}

// The tempo is the clock's, whatever the knob says, and follows it.
void clockTempo() {
    Rig r({.enabled = true, .division = ArpDivision::Eighth, .bpm = 200, .sync = ArpSync::MidiClock});
    r.arp.noteOn(note(1, 60), 1000);
    r.arp.clockStart();
    clocks(r, 25, 60);   // 1/8 at 60 bpm: clocks 0, 12, 24, half a second apart
    auto t = onTimes(r.out);
    CHECK(t.size() == 3 && near(t[1] - t[0], 0.5) && near(t[2] - t[1], 0.5));
    clocks(r, 24, 120);   // faster: a quarter of a second
    t = onTimes(r.out);
    CHECK(t.size() == 5 && near(t[4] - t[3], 0.25));
    CHECK(r.arp.clockBpm() && *r.arp.clockBpm() > 105);   // measured, smoothed: on its way
}

// Stop silences it and keeps the notes; Start plays the pattern from its start.
void clockStartStop() {
    Rig r({.enabled = true, .sync = ArpSync::MidiClock});
    r.arp.noteOn(note(1, 60), 1000);
    r.arp.noteOn(note(2, 64), 1000);
    r.arp.clockStart();
    clocks(r, 7);   // steps at 0 and 6: 1, 2
    CHECK((r.out.ons() == std::vector<int>{1, 2}));
    r.arp.clockStop();
    CHECK(r.out.calls.back().what == "off" && r.arp.inPool(1) && r.arp.inPool(2) && r.arp.stopped());
    clocks(r, 12);   // clocks after Stop (a sender that keeps clocking): nothing
    CHECK(r.out.ons().size() == 2);
    r.arp.clockStart();
    clocks(r, 1);
    CHECK((r.out.ons() == std::vector<int>{1, 2, 1}));   // from the start again
}

// Song Position then Continue: counting from there, so a step begins only on
// its clock (1/8: every 12).
void clockSongPosition() {
    Rig r({.enabled = true, .division = ArpDivision::Eighth, .sync = ArpSync::MidiClock});
    r.arp.noteOn(note(1, 60), 1000);
    r.arp.songPosition(1);   // a sixteenth in: clock 6
    r.arp.clockContinue();
    clocks(r, 6);            // clocks 6..11: none begins an eighth
    CHECK(r.out.ons().empty());
    clocks(r, 1);            // clock 12
    CHECK(r.out.ons().size() == 1);
}

// Gear that sends only clocks (no Start ever): they play. And a clock that
// goes quiet silences it until it's back.
void clockAloneAndLost() {
    Rig r({.enabled = true, .sync = ArpSync::MidiClock});
    r.arp.noteOn(note(1, 60), 1000);
    clocks(r, 7);
    CHECK(r.out.ons().size() == 2);
    r.arp.noteOn(note(2, 64), 1000);
    r.run(Arpeggiator::kClockTimeout + 0.1);
    CHECK(!r.arp.running() && r.arp.waitingForClock() && !r.arp.clockBpm());
    CHECK(r.out.calls.back().what == "off");
    clocks(r, 12);   // back: clocks 7..18, steps at 12 and 18
    CHECK(r.out.ons().size() == 4);
}

// Swing on the clock's grid: the second step of each pair comes late.
void clockSwing() {
    Rig r({.enabled = true, .swing = 0.75, .sync = ArpSync::MidiClock});
    r.arp.noteOn(note(1, 60), 1000);
    r.arp.clockStart();
    clocks(r, 13);   // steps begun by clocks 0, 6 (late by half a step) and 12
    const auto t = onTimes(r.out);
    CHECK(t.size() == 3 && near(t[1] - t[0], 0.1875) && near(t[2] - t[0], 0.25));
}

// Stopped by Space, the clocks play nothing; started, the pattern begins at
// its first step on the next step's clock.
void clockStoppedBySpace() {
    Rig r({.enabled = true, .sync = ArpSync::MidiClock});
    r.arp.noteOn(note(1, 60), 1000);
    r.arp.noteOn(note(2, 64), 1000);
    r.arp.clockStart();
    clocks(r, 7);   // steps at 0 and 6: 1, 2
    r.arp.setStopped(true);
    CHECK(!r.arp.waitingForClock());
    clocks(r, 12);   // clocks 7..18
    CHECK(r.out.ons().size() == 2);
    r.arp.setStopped(false);
    CHECK(r.arp.waitingForClock() && r.out.ons().size() == 2);   // not at once: on the clock
    clocks(r, 5);   // 19..23: none begins a step
    CHECK(r.out.ons().size() == 2);
    clocks(r, 1);   // 24
    CHECK((r.out.ons() == std::vector<int>{1, 2, 1}));
}

// Space and the sender's transport are one switch, the last winning: Space
// plays it on the clocks while the sender is stopped, on the grid counted
// from its Start; Start restarts it; Space stops it while the sender plays.
void clockSpaceAndTransport() {
    Rig r({.enabled = true, .sync = ArpSync::MidiClock});
    r.arp.noteOn(note(1, 60), 1000);
    r.arp.noteOn(note(2, 64), 1000);
    r.arp.clockStart();
    clocks(r, 7);   // clocks 0..6: steps at 0 and 6
    r.arp.clockStop();
    clocks(r, 6);   // 7..12, the sender stopped but clocking: nothing
    CHECK(r.out.ons().size() == 2 && r.arp.stopped());
    r.arp.setStopped(false);   // Space
    CHECK(r.arp.waitingForClock());
    clocks(r, 5);   // 13..17: none begins a step
    CHECK(r.out.ons().size() == 2);
    clocks(r, 1);   // 18: the pattern from its first step
    CHECK((r.out.ons() == std::vector<int>{1, 2, 1}));
    r.arp.clockStart();   // the sender's Start: from the top, at its first clock
    clocks(r, 1);
    CHECK((r.out.ons() == std::vector<int>{1, 2, 1, 1}));
    r.arp.setStopped(true);   // Space while the sender plays
    clocks(r, 12);
    CHECK(r.out.ons().size() == 4);
    r.arp.clockContinue();   // and the sender's Continue starts it again
    CHECK(!r.arp.stopped());
    clocks(r, 6);   // 13..18: a step at 18
    CHECK(r.out.ons().size() == 5);
}

// Turned on, or switched to the clock, while the sender is stopped: stopped,
// whatever the preference; while it plays, playing, even waiting for Space.
// Back to Internal, the sender's stop goes.
void clockTransportOnTurningOn() {
    Rig r({.sync = ArpSync::MidiClock});
    r.arp.noteOn(note(1, 60), 1000);   // off: straight through
    r.arp.clockStop();
    r.arp.setConfig({.enabled = true, .sync = ArpSync::MidiClock});
    CHECK(r.arp.stopped());
    r.arp.setConfig({.enabled = true});
    CHECK(!r.arp.stopped());
    r.arp.setConfig({.enabled = true, .sync = ArpSync::MidiClock});
    CHECK(r.arp.stopped());

    Rig s({.sync = ArpSync::MidiClock});
    s.arp.setStartsStopped(true);
    s.arp.clockStart();
    s.arp.setConfig({.enabled = true, .sync = ArpSync::MidiClock});
    CHECK(!s.arp.stopped());
    s.arp.noteOn(note(1, 60), 1000);
    clocks(s, 1);   // clock 0 begins a step
    CHECK(s.out.ons().size() == 1);
}

// Internal, clocks change nothing, but their tempo is measured.
void clockIgnoredInternal() {
    Rig r;
    r.arp.noteOn(note(1, 60), 1000);
    const std::size_t before = r.out.calls.size();
    r.arp.clockStart();
    clocks(r, 3);   // 3 clocks: 62.5 ms, within the first 125 ms step
    CHECK(r.out.ons().size() == 1 && r.out.calls.size() >= before);
    CHECK(r.arp.clockBpm() && near(*r.arp.clockBpm(), 120, 0.01));
    // Switching to the clock waits for it.
    r.arp.setConfig({.enabled = true, .sync = ArpSync::MidiClock});
    CHECK(!r.arp.running() && r.arp.waitingForClock());
}

// Latched only, played through the Performer with computer keys.
struct LatchedRig : Rig {
    Performer p{arp};
    LatchedRig(ArpConfig c = {.enabled = true, .latchedOnly = true}) : Rig(c) {}
    std::vector<std::string> take() {
        std::vector<std::string> l;
        for (const auto& c : out.calls) l.push_back(c.what + " " + std::to_string(c.id));
        out.calls.clear();
        return l;
    }
};
using Log = std::vector<std::string>;

void latchedOnly() {
    LatchedRig r;
    // Not latched: straight through, with no steps, Hold or not.
    r.p.keyDown(1, note(1, 60));
    r.run(0.5);
    CHECK((r.take() == Log{"on 1"}) && !r.arp.inPool(1) && !r.arp.running());
    r.p.keyUp(1);
    CHECK((r.take() == Log{"off 1"}));
    // Let go with Shift: it ends, and is stepped through.
    r.p.keyDown(1, note(1, 60));
    r.p.keyUp(1, {.latch = true});
    CHECK((r.take() == Log{"on 1", "off 1", "on 1"}) && r.arp.inPool(1));
    // Another over it plays through, its expression too, and joins no pattern.
    r.p.keyDown(2, note(2, 64));
    r.arp.pitchBend(2, 0.5);
    CHECK((r.take() == Log{"on 2", "bend 2"}));
    r.run(0.25);
    CHECK((r.take() == Log{"off 1", "on 1", "off 1", "on 1"}));
    r.p.keyUp(2);
    CHECK((r.take() == Log{"off 2"}));
    // Striking the latched one lets it go.
    r.p.keyDown(1, note(1, 60));
    CHECK((r.take() == Log{"off 1"}) && !r.arp.running());
    r.p.keyUp(1);
    // Latched as a session restores it: no sound of its own first.
    r.p.latch(note(3, 67), 0xFFFF);
    CHECK((r.take() == Log{"on 3"}) && r.arp.inPool(3));
}

// Hold keeps latched notes, not those played over them.
void latchedOnlyHold() {
    LatchedRig r({.enabled = true, .hold = true, .latchedOnly = true});
    r.p.latch(note(1, 60), 0xFFFF);
    r.p.keyDown(2, note(2, 64));
    r.p.keyUp(2);
    CHECK(!r.arp.inPool(2));
    r.p.releaseAllLatched();
    CHECK(r.arp.heldByHold(1) && r.arp.running());
}

// A latched note another key still holds: once unlatched it plays on straight.
void latchedOnlyStillHeld() {
    LatchedRig r;
    r.p.keyDown(1, note(1, 60));
    r.p.keyDown(2, note(1, 60));
    r.p.keyUp(1, {.latch = true});
    CHECK(r.arp.inPool(1));
    r.take();
    r.p.releaseAllLatched();
    CHECK((r.take() == Log{"off 1", "on 1"}) && !r.arp.inPool(1));
    r.p.keyUp(2);
    CHECK((r.take() == Log{"off 1"}));
}

// Steps on a note being played (an octave copy) leave it to the finger.
void latchedOnlySameNote() {
    LatchedRig r({.enabled = true, .octaves = 2, .latchedOnly = true});
    r.arp.setOctaveFinder([](const Note& n, int octaves) { return note(n.id + 12 * octaves, n.pitch + 12 * octaves); });
    r.p.latch(note(1, 60), 0xFFFF);
    r.run(0.13);   // the copy sounds
    CHECK(r.arp.sounding(13));
    r.take();
    r.p.keyDown(1, note(13, 72));
    CHECK((r.take() == Log{"off 13", "on 13"}));
    r.run(1);
    for (const auto& c : r.out.calls) CHECK(c.id == 1);
    CHECK(r.out.count("on") == 4);
    r.take();
    r.p.keyUp(1);
    CHECK(r.take().front() == "off 13");
}

// Changed while playing, on or off: what's held goes where it belongs.
void latchedOnlySwitched() {
    LatchedRig r({.enabled = true});
    r.p.latch(note(1, 60), 0xFFFF);
    r.p.keyDown(2, note(2, 64));
    CHECK(r.arp.inPool(1) && r.arp.inPool(2));
    r.run(0.1);
    r.take();
    r.arp.setConfig({.enabled = true, .latchedOnly = true});
    CHECK(r.arp.inPool(1) && !r.arp.inPool(2) && (r.take() == Log{"on 2"}));
    r.arp.setConfig({.enabled = true});
    CHECK(r.arp.inPool(1) && r.arp.inPool(2) && (r.take() == Log{"off 2"}));
    // Turned off, nothing is left on.
    r.arp.setConfig({.enabled = true, .latchedOnly = true});
    r.take();
    r.arp.setConfig({.enabled = false, .latchedOnly = true});
    CHECK((r.take() == Log{"off 2"}));
}

// Stopped (Space), notes that aren't latched still play.
void latchedOnlyStopped() {
    LatchedRig r;
    r.p.latch(note(1, 60), 0xFFFF);
    r.arp.setStopped(true);
    r.take();
    r.p.keyDown(2, note(2, 64));
    r.p.keyUp(2);
    CHECK((r.take() == Log{"on 2", "off 2"}));
}

int main() {
    off();
    timing();
    fullGate();
    swing();
    slop();
    patterns();
    octaves();
    release();
    hold();
    rests();
    holdKeptWhileOff();
    velocity();
    tempo();
    toggling();
    stopping();
    expression();
    withPerformer();
    hoverThroughHold();
    clockSteps();
    clockStoppedBySpace();
    clockTempo();
    clockStartStop();
    clockSongPosition();
    clockAloneAndLost();
    clockSwing();
    clockIgnoredInternal();
    clockSpaceAndTransport();
    clockTransportOnTurningOn();
    latchedOnly();
    latchedOnlyHold();
    latchedOnlyStillHeld();
    latchedOnlySameNote();
    latchedOnlySwitched();
    latchedOnlyStopped();
    return test::finish("Arpeggiator");
}
