// Performer: pointers and keys in, NoteSink calls out.

#include <cmath>
#include <map>
#include <random>
#include <set>
#include <string>
#include <vector>

#include "Check.h"
#include "kedo/Arpeggiator.h"
#include "kedo/Performer.h"

using namespace kedo;

namespace {

// Records each call as a line of text.
struct Recorder final : NoteSink {
    std::vector<std::string> log;
    std::vector<double> values;

    static std::string who(std::optional<int> n) { return n ? std::to_string(*n) : "ch"; }
    std::vector<Note> notes;   // every noteOn's Note
    void noteOn(const Note& n, std::uint16_t v) override {
        log.push_back("on " + std::to_string(n.id));
        values.push_back(v);
        notes.push_back(n);
    }
    void noteOff(int n) override { log.push_back("off " + std::to_string(n)); }
    std::vector<double> glides;   // every glide's pitch
    void glide(int n, double pitch) override {
        log.push_back("glide " + std::to_string(n));
        glides.push_back(pitch);
    }
    void pitchBend(std::optional<int> n, double v) override { log.push_back("bend " + who(n)); values.push_back(v); }
    void controller(std::optional<int> n, int c, double v) override {
        log.push_back("cc " + who(n) + " " + std::to_string(c));
        values.push_back(v);
    }
    void pressure(std::optional<int> n, double v) override { log.push_back("pressure " + who(n)); values.push_back(v); }

    std::vector<std::string> take() {
        auto l = log;
        log.clear();
        values.clear();
        return l;
    }
};

using Log = std::vector<std::string>;

struct Rig {
    Tuning tuning;
    std::unique_ptr<TiledLayout> layout;
    Recorder sink;
    Performer performer{sink};

    Rig() {
        tuning.edo = 17;
        tuning.originOctave = -1;   // the lowest key the origin, so tile (0, 0) is step 0
        layout = std::make_unique<TiledLayout>(tuning, Generator{"Wicki-Hayden", 3, 10}, 8);
        performer.setLayout(layout.get());
    }
    Point at(int col, int row) const { return layout->keyAtLattice(col, row).center; }
};

void testTapAndGliss() {
    Rig r;
    r.performer.pointerDown(1, r.at(0, 0));
    r.performer.pointerMove(1, r.at(1, 0));
    r.performer.pointerMove(1, {r.at(1, 0).x + 3, r.at(1, 0).y});   // same key: nothing
    r.performer.pointerUp(1);
    CHECK((r.sink.take() == Log{"on 0", "off 0", "on 3", "off 3"}));
}

void testMultitouchAndSharedSteps() {
    Rig r;
    // Two fingers, two notes.
    r.performer.pointerDown(1, r.at(0, 0));
    r.performer.pointerDown(2, r.at(0, 1));
    CHECK(r.performer.isSounding(0) && r.performer.isSounding(10));
    r.performer.pointerUp(1);
    r.performer.pointerUp(2);
    CHECK((r.sink.take() == Log{"on 0", "on 10", "off 0", "off 10"}));

    // Tiled repeats steps: (10, 0) and (0, 3) both play 30. Two fingers on
    // them hold one note.
    CHECK(r.layout->keyAtLattice(10, 0).step == 30 && r.layout->keyAtLattice(0, 3).step == 30);
    r.performer.pointerDown(1, r.at(10, 0));
    r.performer.pointerDown(2, r.at(0, 3));
    r.performer.pointerUp(1);   // still held by the other finger
    CHECK((r.sink.take() == Log{"on 30"}));
    r.performer.pointerUp(2);
    CHECK((r.sink.take() == Log{"off 30"}));
}

// Through the arpeggiator with Hold: a latched note struck again is let go
// (NoteSink::letGo), not kept by Hold as a release would be.
void testLatchThroughHold() {
    Rig r;
    double now = 0;
    Arpeggiator arp(r.sink, [&] { return now; });
    arp.setConfig({.enabled = true, .hold = true});
    Performer performer(arp);
    performer.setLayout(r.layout.get());
    performer.pointerDown(1, r.at(0, 0));
    performer.pointerUp(1, {.latch = true});
    performer.pointerDown(1, r.at(1, 0));
    performer.pointerUp(1);
    CHECK(arp.inPool(0) && arp.heldByHold(3));
    performer.pointerDown(1, r.at(0, 0));   // the latched one: let go
    performer.pointerUp(1);
    CHECK(!arp.inPool(0) && !performer.isLatched(0));
    performer.pointerDown(1, r.at(1, 0));   // the one Hold keeps: let go
    performer.pointerUp(1);
    CHECK(!arp.inPool(3) && !arp.running());
}

// What a session saves, and latching again as it restores.
// Latched notes let go together (as the app does before a change it carries
// them over): out of the arpeggiator's pool, Hold or not.
void testLetGoLatched() {
    Rig r;
    double now = 0;
    Arpeggiator arp(r.sink, [&] { return now; });
    arp.setConfig({.enabled = true, .hold = true});
    Performer performer(arp);
    performer.setLayout(r.layout.get());
    performer.latch(r.tuning.note(0), 0xFFFF);
    performer.latch(r.tuning.note(3), 0xFFFF);
    performer.releaseAllLatched(true);
    CHECK(!performer.hasLatched() && !arp.inPool(0) && !arp.inPool(3) && !arp.running());
    // Released the usual way, Hold keeps them.
    performer.latch(r.tuning.note(0), 0xFFFF);
    performer.releaseAllLatched();
    CHECK(arp.heldByHold(0));
}

void testLatchedNotes() {
    Rig r;
    r.performer.setConfig({.velocity = 1234});
    r.performer.pointerDown(1, r.at(1, 0));
    r.performer.pointerUp(1, {.latch = true});
    r.performer.pointerDown(1, r.at(0, 0));
    r.performer.pointerUp(1, {.latch = true});
    // In the order latched, not by id.
    CHECK((r.performer.latchedNotes() == std::vector<std::pair<int, std::uint16_t>>{{3, 1234}, {0, 1234}}));
    r.sink.take();
    Rig back;
    back.performer.latch(r.layout->keyAtLattice(1, 0).note, 1234);
    back.performer.latch(r.layout->keyAtLattice(0, 0).note, 1234);
    CHECK(back.performer.isLatched(3) && back.performer.latchedNotes() == r.performer.latchedNotes());
    CHECK((back.sink.take() == Log{"on 3", "on 0"}));
    back.performer.pointerDown(1, back.at(1, 0));   // struck: let go
    CHECK((back.sink.take() == Log{"off 3"}));
    CHECK((back.performer.latchedNotes() == std::vector<std::pair<int, std::uint16_t>>{{0, 1234}}));
}

void testLatch() {
    Rig r;
    r.performer.pointerDown(1, r.at(0, 0));
    r.performer.pointerUp(1, {.latch = true});
    CHECK(r.performer.isLatched(0));
    CHECK((r.sink.take() == Log{"on 0"}));
    // Striking a latched note releases it, and the pointer plays nothing.
    r.performer.pointerDown(1, r.at(0, 0));
    r.performer.pointerUp(1);
    CHECK((r.sink.take() == Log{"off 0"}));

    // Latch mode: every release latches; turning it off releases them all.
    r.performer.setLatchMode(true);
    r.performer.pointerDown(1, r.at(0, 0));
    r.performer.pointerUp(1);
    r.performer.pointerDown(1, r.at(1, 0));
    r.performer.pointerUp(1);
    CHECK((r.sink.take() == Log{"on 0", "on 3"}));
    r.performer.setLatchMode(false);
    CHECK((r.sink.take() == Log{"off 0", "off 3"}));
}

void testGlide() {
    Rig r;
    PlayConfig c;
    c.glide = true;
    r.performer.setConfig(c);
    r.performer.pointerDown(1, r.at(0, 0));
    r.performer.pointerMove(1, r.at(1, 0));
    r.performer.pointerMove(1, r.at(1, 1));
    CHECK(r.performer.isSounding(13) && !r.performer.isSounding(0));
    r.performer.pointerUp(1);
    CHECK((r.sink.log == Log{"on 0", "glide 0", "glide 0", "off 0"}));
    // Each glide goes to the exact pitch of the key reached.
    CHECK(r.sink.glides.size() == 2);
    CHECK(kedo::test::near(r.sink.glides[0], r.tuning.semitones(3)));
    CHECK(kedo::test::near(r.sink.glides[1], r.tuning.semitones(13)));
    r.sink.take();
    r.sink.glides.clear();
}

// A glided note is still named by the key it was struck on. That key pressed
// by another finger plays, and lifting the first finger ends what it sounded.
void testGlideThenStruckKeyAgain() {
    Rig r;
    PlayConfig c;
    c.glide = true;
    r.performer.setConfig(c);
    r.performer.pointerDown(1, r.at(0, 0));
    r.performer.pointerMove(1, r.at(1, 0));   // step 0's note, now at step 3
    r.sink.take();
    r.performer.pointerDown(2, r.at(0, 0));
    CHECK((r.sink.take() == Log{"off 0", "on 3", "on 0"}));
    CHECK(r.performer.isSounding(0) && r.performer.isSounding(3));
    r.performer.pointerUp(1);
    CHECK((r.sink.take() == Log{"off 3"}));
    CHECK(r.performer.isSounding(0) && !r.performer.isSounding(3));
    r.performer.pointerUp(2);
    CHECK((r.sink.take() == Log{"off 0"}));
}

// Latched after a glide, the key shown lit is the one that lets it go, and the
// key it was struck on plays.
void testLatchedGlide() {
    Rig r;
    PlayConfig c;
    c.glide = true;
    r.performer.setConfig(c);
    auto glideAndLatch = [&] {
        r.performer.pointerDown(1, r.at(0, 0));
        r.performer.pointerMove(1, r.at(1, 0));
        r.performer.pointerUp(1, {.latch = true});
        r.sink.take();
    };
    glideAndLatch();
    CHECK(r.performer.isLatched(3) && !r.performer.isLatched(0));
    r.performer.pointerDown(1, r.at(1, 0));
    r.performer.pointerUp(1);
    CHECK((r.sink.take() == Log{"off 0"}));
    CHECK(!r.performer.hasLatched());

    glideAndLatch();
    r.performer.pointerDown(1, r.at(0, 0));
    CHECK((r.sink.take() == Log{"off 0", "on 3", "on 0"}));
    CHECK(r.performer.isLatched(3) && r.performer.isSounding(0));
    r.performer.pointerUp(1);
    CHECK((r.sink.take() == Log{"off 0"}));
    r.performer.releaseAllLatched();
    CHECK((r.sink.take() == Log{"off 3"}));
}

// Fingers at random, pressing, dragging and lifting, latching or not: what
// sounds is always just the keys shown as sounding, and in the end nothing.
void testRandomFingers() {
    struct Sounding final : NoteSink {
        std::map<int, double> on;   // by Note::id, the pitch
        bool bad = false;
        void noteOn(const Note& n, std::uint16_t) override { bad |= !on.emplace(n.id, n.pitch).second; }
        void noteOff(int id) override { bad |= on.erase(id) != 1; }
        void glide(int id, double pitch) override {
            bad |= !on.count(id);
            on[id] = pitch;
        }
        void pitchBend(std::optional<int>, double) override {}
        void controller(std::optional<int>, int, double) override {}
        void pressure(std::optional<int>, double) override {}
    };
    Rig keys;
    std::mt19937 random(12);
    auto pick = [&](int n) { return int(random() % unsigned(n)); };
    int wrong = 0;
    for (int run = 0; run < 400; ++run) {
        Sounding sink;
        Performer p(sink);
        p.setLayout(keys.layout.get());
        PlayConfig c;
        c.glide = run % 2 == 0;
        p.setConfig(c);
        const bool latching = run % 4 >= 2;
        auto check = [&] {
            std::set<long> sounding, shown;
            for (const auto& [id, pitch] : sink.on) sounding.insert(std::lround(pitch * 1000));
            for (int step = 0; step < 100; ++step)
                if (p.isSounding(step)) shown.insert(std::lround(keys.tuning.semitones(step) * 1000));
            if (sink.bad || sounding != shown) ++wrong;
        };
        for (int i = 0; i < 200; ++i) {
            const int finger = 1 + pick(5);
            const Point at = keys.at(pick(4), 0);
            switch (pick(4)) {
            case 0: p.pointerDown(finger, at); break;
            case 1: p.pointerUp(finger, {.latch = latching && pick(3) == 0}); break;
            default: p.pointerMove(finger, at); break;
            }
            check();
        }
        for (int finger = 1; finger <= 5; ++finger) p.pointerUp(finger);
        p.releaseAllLatched();
        if (!sink.on.empty()) ++wrong;
    }
    CHECK(wrong == 0);
}

void testFixedPerNote() {
    Rig r;
    PlayConfig c;
    c.drag = DragBehavior::Fixed;
    c.horizontal = HorizontalControl::PitchBend;
    c.vertical = VerticalControl::Controller;
    c.verticalController = 74;
    c.expressionDistance = 100;
    r.performer.setConfig(c);

    const Point a = r.at(0, 0), b = r.at(0, 2);
    r.performer.pointerDown(1, a);
    r.performer.pointerDown(2, b);
    r.sink.take();
    // Each finger bends its own note; the note doesn't change.
    r.performer.pointerMove(1, {a.x + 50, a.y - 100});
    CHECK((r.sink.log == Log{"bend 0", "cc 0 74"}));
    CHECK(kedo::test::near(r.sink.values[0], 0.5));
    CHECK(kedo::test::near(r.sink.values[1], 1.0));
    r.sink.take();
    r.performer.pointerMove(2, {b.x - 200, b.y});
    CHECK((r.sink.log == Log{"bend 20", "cc 20 74"}));
    CHECK(kedo::test::near(r.sink.values[0], -1.0));   // clamped
    r.sink.take();
    // Release resets that note's expression, then ends it.
    r.performer.pointerUp(1);
    CHECK((r.sink.take() == Log{"bend 0", "cc 0 74", "off 0"}));
}

void testFixedChannel() {
    Rig r;
    PlayConfig c;
    c.drag = DragBehavior::Fixed;
    c.horizontal = HorizontalControl::PitchBend;
    c.bendScope = ExpressionScope::Channel;
    r.performer.setConfig(c);
    r.performer.pointerDown(1, r.at(0, 0));
    r.performer.pointerDown(2, r.at(1, 0));
    r.sink.take();
    // Only the first pointer drives the channel, as KeyEDO.
    r.performer.pointerMove(2, {r.at(1, 0).x + 20, r.at(1, 0).y});
    CHECK(r.sink.take().empty());
    r.performer.pointerMove(1, {r.at(0, 0).x + 20, r.at(0, 0).y});
    CHECK((r.sink.take() == Log{"bend ch"}));
}

// Each message's scope is its own: here the bend goes to the channel, from
// the first finger only, while pressure stays on each finger's note.
void testMixedScopes() {
    Rig r;
    PlayConfig c;
    c.drag = DragBehavior::Fixed;
    c.horizontal = HorizontalControl::PitchBend;
    c.vertical = VerticalControl::Pressure;
    c.bendScope = ExpressionScope::Channel;
    c.pressureScope = ExpressionScope::Note;
    c.expressionDistance = 100;
    r.performer.setConfig(c);
    const Point a = r.at(0, 0), b = r.at(0, 2);
    r.performer.pointerDown(1, a);
    r.performer.pointerDown(2, b);
    r.sink.take();
    r.performer.pointerMove(2, {b.x + 50, b.y - 50});   // not the first finger: no bend
    CHECK((r.sink.take() == Log{"pressure 20"}));
    r.performer.pointerMove(1, {a.x + 50, a.y - 50});
    CHECK((r.sink.take() == Log{"bend ch", "pressure 0"}));
    // The first finger lifts; the channel isn't handed on mid-gesture.
    r.performer.pointerUp(1);
    CHECK((r.sink.take() == Log{"bend ch", "pressure 0", "off 0"}));
    r.performer.pointerMove(2, {b.x + 60, b.y - 60});
    CHECK((r.sink.take() == Log{"pressure 20"}));
}

void testStrikeVelocity() {
    Rig r;
    PlayConfig c;
    c.strikeVelocity = true;
    c.strikeVelocityMin = 1;
    r.performer.setConfig(c);
    const Key k = r.layout->keyAtLattice(0, 0);
    r.performer.pointerDown(1, {k.center.x, k.center.y - k.halfHeight + 1});   // near the top
    r.performer.pointerDown(2, r.at(1, 0));                                      // the middle
    CHECK(r.sink.values.size() == 2);
    CHECK(r.sink.values[0] == 0xFFFF);
    CHECK(r.sink.values[1] < 0xFFFF && r.sink.values[1] > 0x7000);
}

void testKeysAndRelease() {
    Rig r;
    r.performer.keyDown('z', r.tuning.note(0));
    r.performer.keyDown('z', r.tuning.note(0));   // auto-repeat
    r.performer.pointerDown(1, r.at(1, 0));
    CHECK((r.sink.take() == Log{"on 0", "on 3"}));
    r.performer.releaseAll();
    const auto log = r.sink.take();
    CHECK(log.size() == 2);
    CHECK(!r.performer.isSounding(0) && !r.performer.isSounding(3));
    // A new layout releases everything too.
    r.performer.pointerDown(1, r.at(0, 0));
    r.sink.take();
    TiledLayout other(r.tuning, Generator{"Bosanquet", 1, 10}, 4);
    r.performer.setLayout(&other);
    CHECK((r.sink.take() == Log{"off 0"}));
}

// The Performer passes each key's Note through as it is: number, pitch,
// group and channel, whatever made them.
void testNotesPassThrough() {
    Rig r;
    r.performer.pointerDown(1, r.at(2, 1));   // step 16
    CHECK(r.sink.notes.size() == 1);
    CHECK(r.sink.notes[0] == r.tuning.note(16));
    r.performer.pointerUp(1);

    Note custom;
    custom.id = 500;
    custom.number = 61;
    custom.pitch = 61.3;
    custom.channel = 4;
    r.sink.notes.clear();
    r.performer.keyDown('q', custom);
    CHECK(r.sink.notes.size() == 1 && r.sink.notes[0] == custom);
    CHECK(r.performer.isSounding(500));
    r.performer.keyUp('q');
    CHECK((r.sink.take() == Log{"on 16", "off 16", "on 500", "off 500"}));
}

void testDiamondGaps() {
    // Gliss holds the note across the Diamond layout's gaps.
    Tuning t;
    t.originOctave = 1;   // A1: these numbers assume it
    t.edo = 19;
    DiamondLayout d(t);
    Recorder sink;
    Performer p(sink);
    p.setLayout(&d);
    const Key k = *d.keyForStep(0);
    p.pointerDown(1, k.center);
    p.pointerMove(1, {k.center.x, k.center.y + k.halfHeight + 5});   // below the keys
    CHECK((sink.take() == Log{"on 0"}));
    CHECK(p.isSounding(0));
}

// Hover expression: with Ctrl held, the mouse drives the computer keys'
// notes as a Fixed drag would, in Gliss mode too; releasing resets.
void testHoverExpression() {
    Rig r;
    PlayConfig c;   // Gliss
    c.horizontal = HorizontalControl::PitchBend;
    c.vertical = VerticalControl::Controller;
    c.verticalController = 74;
    c.controllerScope = ExpressionScope::Channel;
    c.expressionDistance = 100;
    r.performer.setConfig(c);

    // Nothing held: nothing sent.
    r.performer.hoverBegin({10, 10});
    r.performer.hoverMove({60, 10});
    CHECK(r.sink.take().empty());

    r.performer.keyDown(20, r.tuning.note(0));
    r.performer.keyDown(21, r.tuning.note(3));
    r.sink.take();
    r.performer.hoverMove({60, -40});   // from where Ctrl went down
    CHECK((r.sink.log == Log{"bend 0", "cc ch 74", "bend 3"}));
    CHECK(kedo::test::near(r.sink.values[0], 0.5) && kedo::test::near(r.sink.values[1], 0.5));
    r.sink.take();
    // A key let go resets its own note; the channel stays with the other.
    r.performer.keyUp(20);
    CHECK((r.sink.take() == Log{"bend 0", "off 0"}));
    // Ctrl released: the rest reset, then nothing more.
    r.performer.hoverEnd();
    CHECK((r.sink.take() == Log{"bend 3", "cc ch 74"}));
    CHECK(!r.performer.hovering());
    r.performer.hoverMove({0, 0});
    CHECK(r.sink.take().empty());

    // The last key let go while hovering resets the channel too.
    r.performer.hoverBegin({0, 0});
    r.performer.hoverMove({0, -50});
    r.sink.take();
    r.performer.keyUp(21);
    CHECK((r.sink.take() == Log{"bend 3", "cc ch 74", "off 3"}));

    // A pointer driving the channel keeps it.
    PlayConfig fixed = c;
    fixed.drag = DragBehavior::Fixed;
    r.performer.setConfig(fixed);
    r.performer.pointerDown(1, r.at(1, 1));
    r.performer.keyDown(20, r.tuning.note(0));
    r.sink.take();
    r.performer.hoverMove({0, -50});
    CHECK((r.sink.take() == Log{"bend 0"}));
}

// Hover expression drives latched notes too (Shift-click, or a key let go
// with Shift), and what the app adds (the arpeggiator's Hold), each once;
// a note a pointer holds is the pointer's (ReleaseUMP R2-30).
void testHoverLatchedAndAlso() {
    Rig r;
    PlayConfig c;   // Gliss
    c.horizontal = HorizontalControl::PitchBend;
    c.vertical = VerticalControl::Controller;
    c.verticalController = 74;
    c.controllerScope = ExpressionScope::Channel;
    c.expressionDistance = 100;
    r.performer.setConfig(c);

    r.performer.pointerDown(1, r.at(0, 0));          // Shift-click: 0 latched
    r.performer.pointerUp(1, {.latch = true});
    r.performer.pointerDown(2, r.at(1, 0));          // 3, under the mouse
    r.sink.take();
    r.performer.hoverBegin({0, 0});
    r.performer.hoverMove({50, 0});
    CHECK((r.sink.take() == Log{"bend 0", "cc ch 74"}));
    r.performer.pointerUp(2);
    r.sink.take();

    std::vector<int> also{7, 0};
    r.performer.setHoverAlso([&] { return also; });
    r.performer.hoverMove({0, -50});
    CHECK((r.sink.take() == Log{"bend 0", "cc ch 74", "bend 7"}));

    // A key let go with Shift latches, and stays driven: no reset.
    r.performer.keyDown(20, r.tuning.note(10));
    r.sink.take();
    r.performer.keyUp(20, {.latch = true});
    CHECK(r.sink.take().empty());
    r.performer.hoverMove({0, -50});
    CHECK((r.sink.take() == Log{"bend 0", "cc ch 74", "bend 10", "bend 7"}));
    // A key on a note Hold keeps: let go, it isn't reset.
    r.performer.keyDown(21, r.tuning.note(7));
    r.sink.take();
    r.performer.keyUp(21);
    CHECK((r.sink.take() == Log{"off 7"}));

    // Ctrl released: every note reset.
    r.performer.hoverEnd();
    CHECK((r.sink.take() == Log{"bend 0", "cc ch 74", "bend 10", "bend 7"}));

    // Every note gone while hovering: Ctrl released resets the channel alone.
    also.clear();
    r.performer.releaseAllLatched();
    r.performer.latch(r.tuning.note(0), 0xFFFF);
    r.performer.hoverBegin({0, 0});
    r.performer.hoverMove({0, -50});
    r.sink.take();
    r.performer.releaseAllLatched();
    CHECK((r.sink.take() == Log{"off 0"}));
    r.performer.hoverEnd();
    CHECK((r.sink.take() == Log{"cc ch 74"}));
}

} // namespace

int main() {
    testTapAndGliss();
    testMultitouchAndSharedSteps();
    testLatch();
    testLatchThroughHold();
    testLetGoLatched();
    testLatchedNotes();
    testGlide();
    testGlideThenStruckKeyAgain();
    testLatchedGlide();
    testRandomFingers();
    testFixedPerNote();
    testFixedChannel();
    testMixedScopes();
    testStrikeVelocity();
    testKeysAndRelease();
    testNotesPassThrough();
    testDiamondGaps();
    testHoverExpression();
    testHoverLatchedAndAlso();
    return kedo::test::finish("Performer");
}
