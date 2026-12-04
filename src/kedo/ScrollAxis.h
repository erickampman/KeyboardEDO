#pragma once

#include <cmath>
#include <cstdint>

// Which way a trackpad's two-finger scroll moves the keyboard: one axis a
// gesture (decisions.md, "UI: SDL3 and Dear ImGui"), as Umpire's grid
// (UmpireDAW's Ui/ScrollAxis.h, from which this is taken).
//
// A two-finger drag is never quite straight: a vertical one carries a little
// sideways delta in most of its events, and scrolling by both made the view
// wander. So a gesture keeps the axis its first event chose (the larger delta;
// vertical on a tie) for as long as its events keep coming, momentum
// included, and the other axis's delta is dropped. A gap of kGestureGapMs
// starts a new gesture.
//
// A sideways swipe that comes right after a vertical one sends whole units on
// the other axis and nothing on the locked one: that switches the lock, since
// a stray sideways delta is a fraction of a unit (SDL gives a trackpad's
// points over 10).
namespace kedo {

class ScrollAxis {
public:
    enum class Axis { Vertical, Horizontal };
    static constexpr std::uint64_t kGestureGapMs = 250;

    // The axis this event scrolls; its delta on the other is to be dropped.
    Axis axisFor(double dx, double dy, std::uint64_t timeMs) {
        const bool fresh = !started_ || timeMs < lastMs_ || timeMs - lastMs_ > kGestureGapMs;
        started_ = true;
        lastMs_ = timeMs;
        const double ax = std::abs(dx), ay = std::abs(dy);
        if (fresh) {
            locked_ = ax > ay ? Axis::Horizontal : Axis::Vertical;
        } else {
            const double on = locked_ == Axis::Vertical ? ay : ax, off = locked_ == Axis::Vertical ? ax : ay;
            if (on == 0 && off >= 1) locked_ = locked_ == Axis::Vertical ? Axis::Horizontal : Axis::Vertical;
        }
        return locked_;
    }

private:
    Axis locked_ = Axis::Vertical;
    std::uint64_t lastMs_ = 0;
    bool started_ = false;
};

} // namespace kedo
