#include "kedo/Synopsis.h"

#include <cmath>
#include <cstdio>
#include <vector>

namespace kedo {

std::string synopsis(const LayoutSetup& d, const LiveState& live) {
    std::vector<std::string> parts;
    const Tuning& t = d.tuning;
    parts.push_back(std::to_string(t.edo) + "-EDO");

    // The origin matters to every layout but the 12-EDO piano, where the
    // keys are the standard ones (KeyEDO leaves it out there too).
    const bool standardPiano = d.layout.kind == LayoutKind::Piano && t.edo == 12;
    if (!standardPiano) parts.push_back(std::string(pitchClassName(t.originPitchClass)) + std::to_string(t.originOctave));

    if (d.layout.kind == LayoutKind::Custom) {
        const auto n = d.layout.customKeys.size();
        parts.push_back("Custom: " + std::to_string(n) + (n == 1 ? " key" : " keys"));
    } else if (d.layout.kind == LayoutKind::Tiled) {
        const auto presets = generatorPresets(t.edo);
        const int i = d.layout.generatorIndex;
        parts.push_back("Tiled: " + presets[i >= 0 && i < int(presets.size()) ? i : 0].name);
    } else {
        parts.push_back(standardPiano ? "Piano" : "Diamond piano");
    }

    const PlayConfig& p = d.play;
    if (p.drag == DragBehavior::Gliss) {
        parts.push_back(p.glide ? "Gliss with glide" : "Gliss");
    } else {
        std::string fixed = "Fixed";
        // Each axis, and whether its message is per note or for the channel.
        const bool noteBend = p.bendScope == ExpressionScope::Note;
        std::vector<std::string> axes;
        if (p.horizontal == HorizontalControl::PitchBend) axes.push_back(noteBend ? "H note bend" : "H bend");
        if (p.vertical == VerticalControl::PitchBend) axes.push_back(noteBend ? "V note bend" : "V bend");
        if (p.vertical == VerticalControl::Controller)
            axes.push_back((p.controllerScope == ExpressionScope::Note ? "V note controller " : "V CC ") +
                           std::to_string(p.verticalController));
        if (p.vertical == VerticalControl::Pressure)
            axes.push_back(p.pressureScope == ExpressionScope::Note ? "V poly pressure" : "V channel pressure");
        if (!axes.empty()) {
            fixed += " (";
            for (size_t i = 0; i < axes.size(); ++i) fixed += (i ? ", " : "") + axes[i];
            fixed += ")";
        }
        parts.push_back(fixed);
    }
    if (p.strikeVelocity) parts.push_back("Strike Vel");
    // KeyEDO's "Arp Up 1/16 120bpm".
    if (const ArpConfig& a = d.arp; a.enabled) {
        char bpm[16];
        std::snprintf(bpm, sizeof bpm, "%g", std::round(a.bpm * 10) / 10);
        std::string arp = std::string("Arp ") + arpPatternName(a.pattern) + " " + arpDivisionName(a.division) + " " +
                          (a.sync == ArpSync::MidiClock ? std::string("MIDI clock") : std::string(bpm) + " bpm");
        if (a.octaves > 1) arp += " " + std::to_string(a.octaves) + " oct";
        if (a.hold) arp += " hold";
        if (a.latchedOnly) arp += " latched only";
        if (live.arpStopped) arp += " stopped";
        parts.push_back(arp);
    }
    if (live.latch) parts.push_back("Latch");
    if (d.locked) parts.push_back("Locked");

    if (!live.destination.empty())
        parts.push_back("to " + live.destination + (live.destinationFound ? "" : " (not found)"));
    if (live.publishing) parts.push_back("Published");

    std::string out;
    for (size_t i = 0; i < parts.size(); ++i) out += (i ? "  ·  " : "") + parts[i];
    return out;
}

} // namespace kedo
