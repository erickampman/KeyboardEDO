#include "KeyboardApp.h"

#include <algorithm>
#include <cfloat>
#include <cstdio>
#include <chrono>
#include <cctype>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <tuple>
#include <utility>

#include "Icons.h"
#include "MacTouch.h"
#include "Widgets.h"
#include "imgui_impl_sdlrenderer3.h"
#include "imgui.h"
#include "kedo/ComputerKeys.h"
#include "kedo/CustomLayout.h"
#include "kedo/Synopsis.h"
#include "uw/help/AboutPage.h"

extern const unsigned char kBrandLogo[];   // the toolbar's Unlikelyware logo (PNG)
extern const unsigned int kBrandLogoSize;

namespace kedo::app {

namespace {

// Seconds on the steady clock: the arpeggiator's and the slew's time.
double steadySeconds() {
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

constexpr float kMonitorHeight = 170;
constexpr size_t kMonitorLines = 1000;
constexpr double kWheelPoints = 30;   // scroll distance per wheel unit
constexpr double kTrackpadPoints = 10;   // per trackpad unit: SDL gives a tenth of its points
constexpr double kZoomStep = 1.25;    // the zoom buttons' and keys' factor

ImU32 color(const Rgb& c, float alpha = 1) { return ImGui::ColorConvertFloat4ToU32({c.r, c.g, c.b, alpha}); }
ImVec2 vec(Point p) { return {float(p.x), float(p.y)}; }

// A combo over a fixed list of names.
template <typename E, size_t N>
bool enumCombo(const char* label, E& value, const char* const (&names)[N], float width) {
    int i = int(value);
    ImGui::SetNextItemWidth(width);
    const bool changed = ImGui::Combo(label, &i, names, int(N));
    if (changed) value = E(i);
    return changed;
}

// Whether a key's outline (a convex polygon) and `r` overlap: they don't if
// some axis separates them, either of r's or a normal to one of the edges.
bool touches(const std::vector<Point>& outline, const Rect& r) {
    if (outline.empty()) return false;
    const Point box[4] = {{r.x, r.y}, {r.right(), r.y}, {r.right(), r.bottom()}, {r.x, r.bottom()}};
    auto separated = [&](Point axis) {
        double lo1 = 1e300, hi1 = -1e300, lo2 = 1e300, hi2 = -1e300;
        for (const Point& p : outline) {
            const double d = p.x * axis.x + p.y * axis.y;
            lo1 = std::min(lo1, d);
            hi1 = std::max(hi1, d);
        }
        for (const Point& p : box) {
            const double d = p.x * axis.x + p.y * axis.y;
            lo2 = std::min(lo2, d);
            hi2 = std::max(hi2, d);
        }
        return hi1 < lo2 || hi2 < lo1;
    };
    if (separated({1, 0}) || separated({0, 1})) return false;
    for (std::size_t i = 0; i < outline.size(); ++i) {
        const Point& a = outline[i];
        const Point& b = outline[(i + 1) % outline.size()];
        if (separated({b.y - a.y, a.x - b.x})) return false;
    }
    return true;
}

} // namespace

KeyboardApp::KeyboardApp(SDL_Window* window, ImFont* monoFont, ImFont* brandFont, ImFont* uiFont,
                         const Start& start)
    : window_(window),
      monoFont_(monoFont),
      brandFont_(brandFont),
      uiFont_(uiFont),
      doc_(start.document),
      saved_(start.document),
      settings_(start.document.layout()),
      applied_(settings_),
      appliedDestination_(start.document.destination),
      path_(start.path),
      targets_(settings_.output),
      arp_(targets_.sink(), steadySeconds),
      slew_(arp_, steadySeconds),
      unpark_(slew_, parked_),
      performer_(unpark_),
      controls_(targets_.sink()) {
    // Hover expression also drives what the arpeggiator's Hold keeps (or
    // will keep, once let go). Called under the play lock, as every
    // Performer call is.
    performer_.setHoverAlso([this] {
        std::vector<int> ids;
        if (!arp_.config().enabled) return ids;
        for (const auto& n : arp_.pool())
            if (n.kept || arp_.config().hold) ids.push_back(n.note.id);
        return ids;
    });
    if (start.ownPreferences) {
        // A check run (--snapshot): defaults, read from and saved to nowhere,
        // so it neither depends on nor changes the preferences of the
        // KeyboardEDO the author may be playing meanwhile.
    } else if (char* folder = SDL_GetPrefPath("unlikelyware", "KeyboardEDO")) {
        prefsPath_ = std::string(folder) + "preferences.json";
        prefs_ = loadPreferences(prefsPath_);
        sessionPath_ = std::string(folder) + "session.kedo";
        SDL_free(folder);
        if (start.restore) restoreSession();
    }
    // What the document holds is played in once the keys are built; while it
    // shows, what's held lives in the Performer and arpeggiator.
    restoreHeld_ = std::exchange(doc_.held, {});
    if (prefs_.productInstanceId.empty()) {
        // Made once per installation (a check run's is its own, unsaved).
        prefs_.productInstanceId = makeProductInstanceId();
        if (!prefsPath_.empty()) savePreferences(prefsPath_, prefs_);
    }
    rebuild(true);
    targets_.setConfig(settings_.output);
    targets_.setDestination(doc_.destination);
    targets_.setProductInstanceId(prefs_.productInstanceId);
    appliedSpan_ = groupSpan(doc_);
    targets_.setGroups(appliedSpan_.first, appliedSpan_.count);
    targets_.setPublish(prefs_.publish || start.publish);
    arp_.setStartsStopped(prefs_.spaceStopsArp);
    arp_.setConfig(settings_.arp);
    slew_.setTime(settings_.play.glideTime);
    controls_.setKnobs(doc_.knobs);
    restoreHeldNotes();
    updateTitle();
    arpThread_ = std::thread([this] { arpLoop(); });
}

void KeyboardApp::arpLoop() {
    std::unique_lock lock(playLock_);
    while (!quitting_) {
        // MIDI clock first: a clock that begins a step plays it now.
        for (ClockInput::Event e; clockIn_.take(e);) {
            switch (e.kind) {
            case ClockInput::Event::Kind::Tick: arp_.clockTick(e.at); break;
            case ClockInput::Event::Kind::Start: arp_.clockStart(); break;
            case ClockInput::Event::Kind::Continue: arp_.clockContinue(); break;
            case ClockInput::Event::Kind::Stop: arp_.clockStop(); break;
            case ClockInput::Event::Kind::Position: arp_.songPosition(e.value); break;
            }
        }
        slew_.advance();
        arp_.advance();
        flush();
        auto next = arp_.nextEvent();
        if (const auto slide = slew_.nextEvent()) next = next ? std::min(*next, *slide) : *slide;
        // Listening to a clock: a wake can slip in between the queue and the
        // wait (the MIDI thread can't take the lock), so look every 2 ms too.
        if (clockIn_.isOpen()) next = std::min(next.value_or(1e300), steadySeconds() + 0.002);
        if (next)
            arpWake_.wait_until(lock, std::chrono::steady_clock::time_point(
                                          std::chrono::duration_cast<std::chrono::steady_clock::duration>(
                                              std::chrono::duration<double>(*next))));
        else
            arpWake_.wait(lock);
    }
}

bool KeyboardApp::animating() const {
    std::lock_guard lock(playLock_);
    return !pointers_.empty() || mouseDown_ || dragging_ || lassoing_ || auditionId_.has_value() || arp_.running() ||
           slew_.running() || (arp_.config().enabled && arp_.config().sync == ArpSync::MidiClock);   // its tempo shown
}

void KeyboardApp::releaseAll() {
    performer_.releaseAll();
    arp_.stop();
    parked_.clear();
}

// The Performer's settings: the document's, except that with expression sent
// as MIDI 1.0, pitch bend and controllers can only be channel-wide (MIDI 1.0
// has no per-note forms), so the first finger drives them rather than every
// finger bending the one channel. Polyphonic pressure is MIDI 1.0 too. MPE
// gives each note a channel, so there every scope applies.
PlayConfig KeyboardApp::playConfig() const {
    PlayConfig p = settings_.play;
    if (settings_.output.midi1Expression && !settings_.output.mpe)
        p.bendScope = p.controllerScope = ExpressionScope::Channel;
    return p;
}

void KeyboardApp::setPublish(bool on) {
    // Released where they were, and struck again where they go now.
    const HeldCarry carry = takeHeld();
    releaseAll();
    targets_.setPublish(on);
    giveBackHeld(carry);
    prefs_.publish = on;
    if (!prefsPath_.empty()) savePreferences(prefsPath_, prefs_);
}

KeyboardApp::~KeyboardApp() {
    targets_.setEndpointSink(nullptr);   // clockIn_ goes first
    {
        std::lock_guard lock(playLock_);
        quitting_ = true;
    }
    arpWake_.notify_one();
    arpThread_.join();
    saveSession();   // before releasing: what Hold keeps is saved with it
    // Release what's held while the outputs still exist; their destructor
    // then sends All Notes Off.
    releaseAll();
    flush();
    if (logo_) SDL_DestroyTexture(logo_);
}

// The document as the app quit, saved or not, so the next launch picks up
// where this one left off: the working copy in the preferences folder, and
// which bundle (if any) it is a copy of. The bundle itself isn't touched;
// its unsaved edits stay unsaved, and show as edited.
void KeyboardApp::saveSession() {
    if (sessionPath_.empty()) return;
    std::string error;
    if (!saveDocument(sessionPath_, documentNow(), &error)) return;
    prefs_.documentPath = path_;
    savePreferences(prefsPath_, prefs_);
}

// What's held now, for the document, in the order played: the
// arpeggiator's pool has it, latched notes and Hold's together; latched
// notes that bypass it (it's off) after.
std::vector<Document::HeldNote> KeyboardApp::heldNow() const {
    std::vector<Document::HeldNote> held;
    std::map<int, std::uint16_t> latched;
    for (const auto& [id, velocity] : performer_.latchedNotes()) latched[id] = velocity;
    for (const auto& p : arp_.pool()) {
        if (p.kept) {
            held.push_back({p.note.id, p.velocity, false, p.rest});
        } else if (const auto it = latched.find(p.note.id); it != latched.end()) {
            held.push_back({it->first, it->second, true, p.rest});
            latched.erase(it);
        }
    }
    for (const auto& [id, velocity] : performer_.latchedNotes())
        if (latched.count(id)) held.push_back({id, velocity, true});
    held.insert(held.end(), parked_.begin(), parked_.end());
    return held;
}

// A document's held notes (opened, or the session's): back in the
// arpeggiator as Hold kept them (only with Hold), and latched again, so it
// plays on where it stopped (or keeps them, off, as it was). A note whose
// key is gone is skipped.
void KeyboardApp::restoreHeldNotes() {
    const auto held = std::exchange(restoreHeld_, {});
    if (held.empty()) return;
    const std::map<int, Note> notes = playableNotes();
    for (const auto& h : held) {
        const auto it = notes.find(h.id);
        if (it == notes.end()) continue;
        if (h.parked && !settings_.arp.enabled) {
            parked_.push_back(h);
        } else if (h.latched) {
            performer_.latch(it->second, h.velocity);
            arp_.setRest(h.id, h.rest);   // in its pool if it's on
        } else if (settings_.arp.hold) {
            arp_.keep(it->second, h.velocity, h.rest);
        }
    }
}

// The keys' notes, by Note::id.
std::map<int, Note> KeyboardApp::playableNotes() const {
    std::map<int, Note> notes;
    const Rect b = layout_->bounds();
    for (const Key& k : layout_->keysIn({b.x - 1, b.y - 1, b.w + 2, b.h + 2}))
        if (k.playable) notes.emplace(k.note.id, k.note);
    return notes;
}

// What's held (latched, and kept by Hold), before a change that would
// release it: latched notes are let go now, out of the arpeggiator's pool
// even with Hold, so the change finds nothing latched. What Hold kept stays
// where it is unless the change empties the pool.
KeyboardApp::HeldCarry KeyboardApp::takeHeld() {
    HeldCarry carry{heldNow(), {}, applied_.layout.kind, applied_.arp.enabled};
    parked_.clear();
    if (carry.held.empty()) return carry;
    carry.notes = playableNotes();
    performer_.releaseAllLatched(true);
    return carry;
}

// The notes takeHeld() took, on the keys as they are now: latched again
// (struck afresh, so at the new tuning or outputs), and what Hold kept put
// back in the pool if the change emptied it. With the arpeggiator off,
// what was latched through it is parked instead, silent, and latched into
// it once it's on again. Tuning-based layouts name a
// note by its step, so a step stays held as the tuning or layout changes;
// becoming custom (or the other way) renames them, so there a note is found
// by its group, channel and number. A note no key plays any more goes.
void KeyboardApp::giveBackHeld(const HeldCarry& carry) {
    if (carry.held.empty()) return;
    const std::map<int, Note> notes = playableNotes();
    const bool sameNames = (carry.kind == LayoutKind::Custom) == (settings_.layout.kind == LayoutKind::Custom);
    auto find = [&](int id) -> const Note* {
        if (sameNames) {
            const auto it = notes.find(id);
            return it != notes.end() ? &it->second : nullptr;
        }
        const auto old = carry.notes.find(id);
        if (old == carry.notes.end()) return nullptr;
        for (const auto& [newId, n] : notes)
            if (n.group == old->second.group && n.channel == old->second.channel && n.number == old->second.number)
                return &n;
        return nullptr;
    };
    for (const auto& h : carry.held) {
        const Note* note = find(h.id);
        if (!note) continue;
        if (h.latched && !settings_.arp.enabled && (h.parked || carry.arpOn)) {
            parked_.push_back({note->id, h.velocity, true, h.rest, true});
        } else if (h.latched) {
            performer_.latch(*note, h.velocity);
            arp_.setRest(note->id, h.rest);   // in its pool if it's on
        } else if (settings_.arp.hold && !arp_.inPool(note->id)) {
            arp_.keep(*note, h.velocity, h.rest);
        }
    }
}

bool KeyboardApp::isParked(int id) const {
    return std::any_of(parked_.begin(), parked_.end(), [&](const Document::HeldNote& h) { return h.id == id; });
}

void KeyboardApp::restoreSession() {
    const auto session = loadDocument(sessionPath_);
    if (!session) return;
    doc_ = *session;
    settings_ = applied_ = doc_.layout();
    appliedDestination_ = doc_.destination;
    // Compared with the bundle as saved, for the title's "edited"; one that
    // has gone (moved, deleted) leaves the session untitled.
    path_.clear();
    saved_ = Document{};
    if (!prefs_.documentPath.empty())
        if (const auto bundle = loadDocument(prefs_.documentPath)) {
            path_ = prefs_.documentPath;
            saved_ = *bundle;
        }
}

// --- Building the keyboard --------------------------------------------------------

int KeyboardApp::tiledRowsFor(double height) const {
    // As many rows as fit, as KeyEDO: rows are half a diamond apart, or three
    // quarters of a hexagon.
    const TileShape shape = settings_.layout.tileShape;
    const int rows = int((height / viewport_.zoom - 2 * TiledLayout::tileHalfHeight(shape)) /
                         TiledLayout::rowPitch(shape)) + 1;
    return std::clamp(rows, 1, 40);
}

void KeyboardApp::rebuild(bool resetView) {
    performer_.releaseAll();
    if (settings_.layout.kind == LayoutKind::Tiled)
        settings_.layout.tiledRows = tiledRowsFor(viewport_.screen.h > 0 ? viewport_.screen.h : 400);
    auto layout = makeLayout(settings_.layout, settings_.tuning);
    performer_.setLayout(layout.get());
    layout_ = std::move(layout);
    computerKeys_ = computerKeyMap(*layout_);

    // The arpeggiator's octave copies: the layout's own note at that pitch on
    // the same group and channel, so EDO numbering holds; else 12 up.
    using Place = std::tuple<int, int, long long>;
    auto place = [](const Note& n, double pitch) {
        return Place{n.group.value_or(255), n.channel.value_or(255), std::llround(pitch * 1e4)};
    };
    std::map<Place, Note> notes;
    const Rect b = layout_->bounds();
    for (const Key& k : layout_->keysIn({b.x - 1, b.y - 1, b.w + 2, b.h + 2}))
        if (k.playable) notes.emplace(place(k.note, k.note.pitch), k.note);
    arp_.setOctaveFinder([notes = std::move(notes), place](const Note& n, int octaves) {
        const auto it = notes.find(place(n, n.pitch + 12.0 * octaves));
        return it != notes.end() ? it->second : Arpeggiator::octaveAbove(n, octaves);
    });
    heldKeys_.clear();   // setLayout released them
    performer_.setConfig(playConfig());

    if (resetView) {
        // Start at zoom 1, the lowest keys at the left (Tiled: the origin).
        viewport_.zoom = 1;
        viewport_.scroll = {layout_->bounds().x, layout_->bounds().y};
        // Tiled and Octave columns: the lowest key (the origin note in octave
        // -1) at the left, and (frame(), originFrames_) its row, the bottom
        // one, at the bottom.
        if (settings_.layout.kind == LayoutKind::Tiled)
            if (const auto k = layout_->keyForStep(settings_.tuning.lowestStep())) {
                viewport_.scroll.x = k->center.x - 2 * kHalfDiag;
                originFrames_ = 2;
            }
        // Custom: the bottom left, where the lowest keys usually are.
        if (settings_.layout.kind == LayoutKind::Custom) originFrames_ = 2;
    }
}

// The playable key nearest the view's centre: its pitch and where it is.
std::optional<KeyboardApp::ViewAnchor> KeyboardApp::viewAnchor() const {
    if (!layout_ || viewport_.screen.w <= 0 || viewport_.screen.h <= 0) return std::nullopt;
    const Rect v = viewport_.visible();
    const Point c{v.x + v.w / 2, v.y + v.h / 2};
    std::optional<Key> best;
    double bestDist = 0;
    for (const Key& k : layout_->keysIn(v)) {
        if (!k.playable) continue;
        const double d = std::hypot(k.center.x - c.x, k.center.y - c.y);
        if (!best || d < bestDist) best = k, bestDist = d;
    }
    if (!best) return std::nullopt;
    const Rect b = layout_->bounds();
    const Point place{b.w > 0 ? (c.x - b.x) / b.w : 0.5, b.h > 0 ? (c.y - b.y) / b.h : 0.5};
    return ViewAnchor{best->note.pitch, viewport_.toScreen(best->center), place};
}

// Scrolls the new keys so the key nearest the anchor's pitch is where the
// anchor's key was, at the same zoom. Of keys equally near (Tiled repeats
// pitches), the one nearest the same place in the layout. False if there
// are no keys.
bool KeyboardApp::restoreView(const ViewAnchor& anchor) {
    const Rect b = layout_->bounds();
    const Point place{b.x + anchor.place.x * b.w, b.y + anchor.place.y * b.h};
    std::optional<Key> best;
    double bestPitch = 0, bestDist = 0;
    for (const Key& k : layout_->keysIn({b.x - 1, b.y - 1, b.w + 2, b.h + 2})) {
        if (!k.playable) continue;
        const double p = std::round(std::abs(k.note.pitch - anchor.pitch) * 1e4);
        const double d = std::hypot(k.center.x - place.x, k.center.y - place.y);
        if (!best || p < bestPitch || (p == bestPitch && d < bestDist)) best = k, bestPitch = p, bestDist = d;
    }
    if (!best) return false;
    viewport_.scroll = {best->center.x - (anchor.screen.x - viewport_.screen.x) / viewport_.zoom,
                        best->center.y - (anchor.screen.y - viewport_.screen.y) / viewport_.zoom};
    return true;
}

// Zoom about the keyboard's centre (buttons and keys; the wheel and pinch
// zoom about the pointer). Not while locked.
void KeyboardApp::zoomBy(double factor) {
    if (settings_.locked) return;
    const Rect& s = viewport_.screen;
    viewport_.zoomAbout({s.x + s.w / 2, s.y + s.h / 2}, factor);
}

Modifiers KeyboardApp::modifiers() const {
    return {.latch = shiftDown_ || (SDL_GetModState() & SDL_KMOD_SHIFT) != 0};
}

// A computer key (decisions.md, "Computer keyboard"), by its physical place:
// assigning it, or playing the note key it's on. True if it was used.
bool KeyboardApp::computerKey(const SDL_KeyboardEvent& key) {
    const ImGuiIO& io = ImGui::GetIO();
    const int code = int(key.scancode);
    if (key.down && assigning_) {
        if (key.key == SDLK_ESCAPE) {
            assigning_ = false;
            return true;
        }
        if (!isAssignableComputerKey(code) || !editingKeys() || selected_.size() != 1) return true;
        // One note key each: taken from any other.
        pushUndo();
        for (CustomKey& k : keys())
            if (k.computerKey == code) k.computerKey = 0;
        keys()[*selected_.begin()].computerKey = code;
        assigning_ = false;
        return true;
    }
    if (!key.down) {
        if (!heldKeys_.erase(code)) return false;
        performer_.keyUp(code, modifiers());
        return true;
    }
    // Not while typing, and Cmd/Ctrl with a key is a shortcut.
    if (io.WantTextInput || (key.mod & (SDL_KMOD_GUI | SDL_KMOD_CTRL))) return false;
    const auto it = computerKeys_.find(code);
    if (it == computerKeys_.end()) return false;
    // Alt (Option) with the key of a note the arpeggiator is stepping
    // through: a rest, or not, as right-clicking it.
    if ((key.mod & SDL_KMOD_ALT) && arp_.inPool(it->second.note.id)) {
        if (!key.repeat) arp_.toggleRest(it->second.note.id);
        return true;
    }
    if (!key.repeat && heldKeys_.insert(code).second) performer_.keyDown(code, it->second.note, modifiers());
    return true;
}

// What a computer key is called on this keyboard ("Q", or "A" on AZERTY).
std::string KeyboardApp::computerKeyLabel(int code) const {
    const SDL_Keycode key = SDL_GetKeyFromScancode(SDL_Scancode(code), SDL_KMOD_NONE, false);
    const char* name = key != SDLK_UNKNOWN ? SDL_GetKeyName(key) : "";
    return name && *name ? name : computerKeyName(code);
}

// --- Input ------------------------------------------------------------------------

Point KeyboardApp::dragPoint(Point screen) const {
    if (settings_.play.drag == DragBehavior::Gliss) {
        const Rect& s = viewport_.screen;
        screen.x = std::clamp(screen.x, s.x, std::max(s.x, s.right() - 1));
        screen.y = std::clamp(screen.y, s.y, std::max(s.y, s.bottom() - 1));
    }
    return viewport_.toLayout(screen);
}

// Takes the play lock, and wakes the arpeggiator's thread after, as what
// happened may have given it notes.
#define KEDO_PLAYING                                                        \
    std::lock_guard lock(playLock_);                                        \
    struct Wake {                                                           \
        std::condition_variable_any& cv;                                    \
        ~Wake() { cv.notify_one(); }                                        \
    } wake{arpWake_}

void KeyboardApp::handleEvent(const SDL_Event& e) {
    KEDO_PLAYING;
    const ImGuiIO& io = ImGui::GetIO();
    switch (e.type) {
    // A document opened from the Finder (or dropped on the window): a .kedo,
    // or a KeyEDO file, imported.
    case SDL_EVENT_DROP_FILE:
        if (e.drop.data) open(e.drop.data);
        break;
    case SDL_EVENT_MOUSE_BUTTON_DOWN: {
        const Point p{e.button.x, e.button.y};
        // Right-click a key the arpeggiator is stepping through: a rest, or
        // not (decisions.md, "Arpeggiator").
        if (e.button.button == SDL_BUTTON_RIGHT && !editingKeys() && inKeyboard(p) && !io.WantCaptureMouse) {
            if (const auto key = layout_->keyAt(viewport_.toLayout(p)); key && arp_.inPool(key->note.id))
                arp_.toggleRest(key->note.id);
            break;
        }
        if (e.button.button != SDL_BUTTON_LEFT) break;
        if (!inKeyboard(p) || io.WantCaptureMouse) break;
        // Editing a custom layout: the editor's, touches included (SDL's
        // mouse copies of them).
        if (editingKeys()) {
            editPress(p, shiftDown_ || (SDL_GetModState() & SDL_KMOD_SHIFT) != 0, e.button.clicks >= 2);
            break;
        }
        // Touches arrive as fingers below; SDL's mouse copies of them are ImGui's.
        if (e.button.which == SDL_TOUCH_MOUSEID) break;
        mouseDown_ = true;
        performer_.pointerDown(0, viewport_.toLayout(p), modifiers());
        break;
    }
    case SDL_EVENT_MOUSE_MOTION:
        if (e.motion.which != SDL_TOUCH_MOUSEID) {
            mouseAt_ = {e.motion.x, e.motion.y};
            if (performer_.hovering()) performer_.hoverMove(viewport_.toLayout(mouseAt_));
        }
        if (dragging_) editDrag({e.motion.x, e.motion.y});
        else if (lassoing_) lassoTo({e.motion.x, e.motion.y});
        else if (mouseDown_ && e.motion.which != SDL_TOUCH_MOUSEID)
            performer_.pointerMove(0, dragPoint({e.motion.x, e.motion.y}));
        break;
    case SDL_EVENT_MOUSE_BUTTON_UP:
        if ((dragging_ || lassoing_) && e.button.button == SDL_BUTTON_LEFT) dragging_ = lassoing_ = false;
        else if (mouseDown_ && e.button.which != SDL_TOUCH_MOUSEID && e.button.button == SDL_BUTTON_LEFT) {
            performer_.pointerUp(0, modifiers());
            mouseDown_ = false;
        }
        break;

    case SDL_EVENT_FINGER_DOWN: {
        // Only touchscreens: a trackpad's fingers have no place on the screen.
        // Editing keys, the editor has them as the mouse.
        if (editingKeys()) break;
        if (e.tfinger.touchID != mac::kTouchID && SDL_GetTouchDeviceType(e.tfinger.touchID) != SDL_TOUCH_DEVICE_DIRECT)
            break;
        int w = 0, h = 0;
        SDL_GetWindowSize(window_, &w, &h);
        const Point p{e.tfinger.x * w, e.tfinger.y * h};
        if (!inKeyboard(p)) break;
        const int id = nextPointer_++;
        // Down already, its release never seen: that touch's note ends.
        if (const auto old = pointers_.find(e.tfinger.fingerID); old != pointers_.end())
            performer_.pointerCancel(old->second);
        pointers_[e.tfinger.fingerID] = id;
        performer_.pointerDown(id, viewport_.toLayout(p), modifiers());
        break;
    }
    case SDL_EVENT_FINGER_MOTION: {
        const auto it = pointers_.find(e.tfinger.fingerID);
        if (it == pointers_.end()) break;
        int w = 0, h = 0;
        SDL_GetWindowSize(window_, &w, &h);
        performer_.pointerMove(it->second, dragPoint({e.tfinger.x * w, e.tfinger.y * h}));
        break;
    }
    case SDL_EVENT_FINGER_UP:
    case SDL_EVENT_FINGER_CANCELED: {
        const auto it = pointers_.find(e.tfinger.fingerID);
        if (it == pointers_.end()) break;
        if (e.type == SDL_EVENT_FINGER_UP) performer_.pointerUp(it->second, modifiers());
        else performer_.pointerCancel(it->second);
        pointers_.erase(it);
        break;
    }

    case SDL_EVENT_MOUSE_WHEEL: {
        if (settings_.locked || e.wheel.which == SDL_TOUCH_MOUSEID) break;
        const Point at{e.wheel.mouse_x, e.wheel.mouse_y};
        if (!inKeyboard(at) || io.WantCaptureMouse) break;
        if (SDL_GetModState() & (SDL_KMOD_CTRL | SDL_KMOD_GUI)) {
            viewport_.zoomAbout(at, std::pow(1.1, e.wheel.y));
            break;
        }
        // SDL's wheel values already follow the system's scroll direction
        // ("natural" on the Mac); moving the view by them makes the content
        // follow the fingers. (The author found the opposite sign backwards.)
        // A trackpad's are its points over 10 (SDL's Cocoa backend): the view
        // moves as far as the fingers, both ways at once, as they go.
        // Each gesture keeps to the axis it started on (ScrollAxis.h).
        if (mac::lastScrollPrecise()) {
            const bool across = scrollAxis_.axisFor(e.wheel.x, e.wheel.y, SDL_NS_TO_MS(e.wheel.timestamp)) ==
                                ScrollAxis::Axis::Horizontal;
            if (across) viewport_.scrollBy(e.wheel.x * kTrackpadPoints, 0);
            else viewport_.scrollBy(0, e.wheel.y * kTrackpadPoints);
            break;
        }
        double dx = e.wheel.x * kWheelPoints, dy = e.wheel.y * kWheelPoints;
        // A keyboard that fits vertically scrolls sideways with a plain wheel;
        // one that doesn't (Octave columns), with Shift held, as is usual.
        const bool fits = layout_->bounds().h * viewport_.zoom <= viewport_.screen.h;
        if ((fits || (SDL_GetModState() & SDL_KMOD_SHIFT)) && dx == 0) std::swap(dx, dy);
        viewport_.scrollBy(dx, dy);
        break;
    }
    case SDL_EVENT_PINCH_UPDATE: {
        if (settings_.locked) break;
        float x = 0, y = 0;
        SDL_GetMouseState(&x, &y);
        const Point at = inKeyboard({x, y}) ? Point{x, y}
                                            : Point{viewport_.screen.x + viewport_.screen.w / 2,
                                                    viewport_.screen.y + viewport_.screen.h / 2};
        viewport_.zoomAbout(at, e.pinch.scale);
        break;
    }

    case SDL_EVENT_KEY_UP:
        if (e.key.key == SDLK_LSHIFT || e.key.key == SDLK_RSHIFT) shiftDown_ = false;
        if (e.key.key == SDLK_LCTRL || e.key.key == SDLK_RCTRL) performer_.hoverEnd();
        computerKey(e.key);
        break;
    case SDL_EVENT_KEY_DOWN: {
        if (e.key.key == SDLK_LSHIFT || e.key.key == SDLK_RSHIFT) shiftDown_ = true;
        // Ctrl down: hover expression, from where the mouse is.
        if ((e.key.key == SDLK_LCTRL || e.key.key == SDLK_RCTRL) && !e.key.repeat)
            performer_.hoverBegin(viewport_.toLayout(mouseAt_));
        // The help window has the keys it's given (scrolling, Esc), not the keyboard.
        if ((help_.focused() || about_.focused()) && !(e.key.mod & (SDL_KMOD_GUI | SDL_KMOD_CTRL)) &&
            e.key.key != SDLK_F1)
            break;
        if (computerKey(e.key)) break;
        if (editingKeys() && !io.WantCaptureKeyboard && editKey(e.key)) break;
        if (e.key.key == SDLK_ESCAPE && !io.WantCaptureKeyboard) releaseAll();
        // Space stops and starts the arpeggiator, when it's on and the
        // preference allows (decisions.md, "Space stops and starts the
        // arpeggiator"). Not while typing, nor with Cmd or Ctrl.
        if (e.key.key == SDLK_SPACE && !e.key.repeat && !io.WantCaptureKeyboard && !io.WantTextInput &&
            !(e.key.mod & (SDL_KMOD_GUI | SDL_KMOD_CTRL)) && prefs_.spaceStopsArp && settings_.arp.enabled)
            arp_.setStopped(!arp_.stopped());
        if (e.key.key == SDLK_F1 && !e.key.repeat) openHelp();
        // Cmd (Mac) or Ctrl: O open, S save, Shift-S save as; = (or +) and -
        // zoom, and 0 back to zoom 1, about the keyboard's centre.
        const bool command = (e.key.mod & (SDL_KMOD_GUI | SDL_KMOD_CTRL)) != 0;
        if (command) {
            if (e.key.key == SDLK_EQUALS || e.key.key == SDLK_PLUS || e.key.key == SDLK_KP_PLUS) zoomBy(kZoomStep);
            if (e.key.key == SDLK_MINUS || e.key.key == SDLK_KP_MINUS) zoomBy(1 / kZoomStep);
            if (e.key.key == SDLK_0 || e.key.key == SDLK_KP_0) zoomBy(1 / viewport_.zoom);
        }
        if (command && !e.key.repeat) {
            if (e.key.key == SDLK_N) newDocument();
            if (e.key.key == SDLK_O) showDialog(Dialog::Open);
            if (e.key.key == SDLK_SLASH && (e.key.mod & SDL_KMOD_SHIFT)) openHelp();   // Cmd-?
            if (e.key.key == SDLK_S) {
                if ((e.key.mod & SDL_KMOD_SHIFT) || path_.empty()) showDialog(Dialog::SaveAs);
                else save(path_);
            }
        }
        break;
    }

    case SDL_EVENT_WINDOW_FOCUS_LOST:
        // A release we'll never see would leave a note stuck.
        if (mouseDown_) performer_.pointerCancel(0);
        mouseDown_ = false;
        performer_.hoverEnd();
        for (const int code : heldKeys_) performer_.keyUp(code);
        heldKeys_.clear();
        assigning_ = false;
        dragging_ = lassoing_ = false;
        shiftDown_ = false;   // its release goes elsewhere
        break;
    default:
        break;
    }
}

// --- Frame --------------------------------------------------------------------------

void KeyboardApp::frame() {
    KEDO_PLAYING;
    // MIDI clock in: opened the first time a layout follows it, then kept.
    if (settings_.arp.sync == ArpSync::MidiClock && !clockIn_.isOpen()) {
        clockIn_.open();
        std::lock_guard lock(playLock_);
        targets_.setEndpointSink(&clockIn_.endpoint());   // clock sent to "KeyboardEDO" too
    }
    if (clockIn_.isOpen()) {
        clockIn_.setSource(prefs_.clockSource);
        clockIn_.poll();
    }
    int w = 0, h = 0;
    SDL_GetWindowSize(window_, &w, &h);

    // The toolbar across the top, the performance bar down the left, the
    // settings panel down the right, the monitor under the keyboard; the
    // keyboard gets what's left.
    drawToolbar();
    const float barWidth = prefs_.barOpen ? drawBar() : 0.0f;
    const float panelWidth = prefs_.panelOpen ? drawPanel() : 0.0f;
    const float monitorHeight =
        prefs_.monitorOpen ? drawMonitor(barWidth, std::max(0.0f, float(w) - barWidth - panelWidth)) : 0.0f;
    viewport_.screen = {barWidth, barHeight_, std::max(0.0, double(w) - barWidth - panelWidth),
                        std::max(0.0, double(h) - barHeight_ - monitorHeight)};

    takeDialogResults();
    if (auditionId_ && SDL_GetTicks() >= auditionOff_) {
        targets_.sink().noteOff(*auditionId_);
        auditionId_.reset();
    }
    if (!editingKeys()) {
        selected_.clear();
        dragging_ = lassoing_ = false;
    }
    applySettings();
    {
        std::lock_guard lock(playLock_);
        targets_.poll();
    }

    // After a reset, Tiled's bottom row at the bottom: clampTo turns the
    // bottom of the layout into the lowest scroll that shows it, or centres
    // rows that fit. Kept for two frames, as ImGui sizes the toolbar a frame
    // late, so the first frame's keyboard area is too tall. Octave columns'
    // rows don't fit, and scroll.
    const bool resetting = originFrames_ > 0;
    if (originFrames_ > 0) {
        --originFrames_;
        viewport_.scroll.y = layout_->bounds().bottom();
    }
    // Editing keys, the view stays where it's put once it's set: centring or
    // clamping to the keys would move them out from under the pointer as they
    // move, and there's room needed to place new ones.
    if (!editingKeys() || resetting) viewport_.clampTo(layout_->bounds());
    drawKeyboard(ImGui::GetBackgroundDrawList());
    help_.draw("KeyboardEDO Help", uiFont_, ImTextureID(intptr_t(logo_)), logoAspect_);
    about_.draw("About KeyboardEDO", uiFont_, ImTextureID(intptr_t(logo_)), logoAspect_);
    flush();
    updateTitle();
}

void KeyboardApp::flush() {
    std::lock_guard lock(playLock_);
    targets_.flush(monitor_, kMonitorLines);
}

// Apply what the settings bar (or a document) changed.
void KeyboardApp::applySettings() {
    const bool keysChanged = !(settings_.tuning == applied_.tuning) || !(settings_.layout == applied_.layout);
    const bool rowsChanged = !keysChanged && settings_.layout.kind == LayoutKind::Tiled && !animating() &&
                             tiledRowsFor(viewport_.screen.h) != settings_.layout.tiledRows;
    // What's held carries over every change that releases it, struck again
    // after, but a new EDO: its steps are other notes.
    HeldCarry carry;
    if (settings_.tuning.edo != applied_.tuning.edo)
        parked_.clear();
    else if (doc_.destination != appliedDestination_ || !(settings_.output == applied_.output) ||
             settings_.arp.enabled != applied_.arp.enabled || keysChanged || rowsChanged)
        carry = takeHeld();

    // A new destination or publishing starts from silence: notes held now
    // would never get their note-off there.
    if (doc_.destination != appliedDestination_) {
        releaseAll();
        targets_.setDestination(doc_.destination);
        appliedDestination_ = doc_.destination;
    }
    if (!(settings_.output == applied_.output)) {
        releaseAll();
        targets_.setConfig(settings_.output);
    }
    // The published endpoint's function block spans the whole document's
    // groups, so switching layouts leaves it be (decisions.md, "Identity and
    // discovery"); opening a document or changing a group may move it.
    if (const GroupSpan span = groupSpan(doc_, &settings_); !(span == appliedSpan_)) {
        std::lock_guard lock(playLock_);
        targets_.setGroups(span.first, span.count);
        appliedSpan_ = span;
    }
    // The arpeggiator on or off: what's pressed is released the way it was
    // played (through it, or past it); what Hold kept stays, silent while
    // it's off, until Clear.
    if (!(settings_.arp == applied_.arp)) {
        if (settings_.arp.enabled != applied_.arp.enabled) performer_.releaseAll();
        arp_.setConfig(settings_.arp);
    }
    if (!(doc_.knobs == controls_.knobs())) controls_.setKnobs(doc_.knobs);
    if (!(settings_.play == applied_.play) || settings_.output.midi1Expression != applied_.output.midi1Expression ||
        settings_.output.mpe != applied_.output.mpe)
        performer_.setConfig(playConfig());
    if (settings_.play.glideTime != applied_.play.glideTime) slew_.setTime(settings_.play.glideTime);
    if (keysChanged) {
        // New keys (another layout, converting, another EDO or key shape,
        // Reset keys) keep the zoom and roughly the notes in view: the key
        // nearest the centre's pitch stays where it was on screen. Editing a
        // key's values doesn't move the view.
        const bool newKeys = anchorView_ || settings_.tuning.edo != applied_.tuning.edo ||
                             settings_.layout.tileShape != applied_.layout.tileShape ||
                             settings_.layout.kind != applied_.layout.kind;
        const auto anchor = newKeys ? viewAnchor() : std::nullopt;
        arp_.stop();   // what Hold kept was the old keys' notes
        rebuild(newKeys && !anchor);
        if (anchor && !restoreView(*anchor)) rebuild(true);
    } else if (rowsChanged) {
        rebuild(false);   // the window or zoom changed how many rows fit
    }
    anchorView_ = false;   // Reset keys to the keys there were changes nothing
    applied_ = settings_;
    giveBackHeld(carry);
}

// --- Documents ----------------------------------------------------------------------

// A .kedo bundle, or a KeyEDO file, imported: a document of one layout, not
// saved until Save As makes it a bundle.
void KeyboardApp::open(const std::string& path) {
    std::string error;
    const auto document = loadDocument(path, &error);
    if (!document) {
        status_ = error;
        return;
    }
    const bool imported = !isBundlePath(path);
    status_ = imported ? "Imported: Save makes it a .kedo document" : "";
    releaseAll();
    doc_ = *document;
    saved_ = *document;
    settings_ = doc_.layout();
    resetEditor();
    path_ = imported ? "" : path;
    restoreHeld_ = std::exchange(doc_.held, {});
    applySettings();
    rebuild(true);
    restoreHeldNotes();
}

// A new, untitled document: one layout, at its defaults, as on a first
// launch. What's held is let go, as on opening one.
void KeyboardApp::newDocument() {
    status_.clear();
    releaseAll();
    doc_ = Document{};
    saved_ = doc_;
    settings_ = doc_.layout();
    resetEditor();
    path_.clear();
    applySettings();
    rebuild(true);
}

bool KeyboardApp::save(const std::string& path) {
    storeLayout();
    const Document document = documentNow();
    std::string error;
    if (!saveDocument(path, document, &error)) {
        status_ = error;
        return false;
    }
    status_.clear();
    saved_ = document;
    path_ = path;
    return true;
}

// The document as it would be saved: the showing layout's settings stored,
// and the notes held.
Document KeyboardApp::documentNow() const {
    Document d = doc_;
    d.layout() = settings_;
    d.held = heldNow();
    return d;
}

// --- Layouts ----------------------------------------------------------------------------

// Switching releases what's held (the author's choice), then the new layout's
// settings apply as if chosen: a new output setup goes out, the keys rebuild,
// and the view starts afresh.
void KeyboardApp::selectLayout(int index) {
    if (index == doc_.current || index < 0 || index >= int(doc_.layouts.size())) return;
    storeLayout();
    releaseAll();
    doc_.current = index;
    settings_ = doc_.layout();
    resetEditor();
    applySettings();
    rebuild(true);
}

void KeyboardApp::addLayout(LayoutSetup layout) {
    storeLayout();
    doc_.layouts.insert(doc_.layouts.begin() + doc_.current + 1, std::move(layout));
    selectLayout(doc_.current + 1);
}

void KeyboardApp::removeLayout() {
    if (doc_.layouts.size() < 2) return;
    releaseAll();
    doc_.layouts.erase(doc_.layouts.begin() + doc_.current);
    doc_.current = std::min(doc_.current, int(doc_.layouts.size()) - 1);
    settings_ = doc_.layout();
    resetEditor();
    applySettings();
    rebuild(true);
}

void KeyboardApp::moveLayout(int by) {
    const int to = doc_.current + by;
    if (to < 0 || to >= int(doc_.layouts.size())) return;
    storeLayout();
    std::swap(doc_.layouts[doc_.current], doc_.layouts[to]);
    doc_.current = to;
}

void KeyboardApp::setEditing(bool on) {
    prefs_.editing = on;
    if (!prefsPath_.empty()) savePreferences(prefsPath_, prefs_);
}

// --- The custom layout editor -----------------------------------------------------------

// A layout shown afresh: nothing selected, nothing to undo.
void KeyboardApp::resetEditor() {
    selected_.clear();
    dragging_ = lassoing_ = false;
    undo_.clear();
    redo_.clear();
}

void KeyboardApp::pushUndo() { pushUndo({keys(), selected_}); }

void KeyboardApp::pushUndo(EditState state) {
    if (!undo_.empty() && undo_.back() == state) return;   // nothing changed since
    undo_.push_back(std::move(state));
    if (undo_.size() > 200) undo_.erase(undo_.begin());
    redo_.clear();
}

void KeyboardApp::undo() {
    if (undo_.empty()) return;
    redo_.push_back({keys(), selected_});
    keys() = undo_.back().keys;
    selected_ = undo_.back().selected;
    undo_.pop_back();
}

void KeyboardApp::redo() {
    if (redo_.empty()) return;
    undo_.push_back({keys(), selected_});
    keys() = redo_.back().keys;
    selected_ = redo_.back().selected;
    redo_.pop_back();
}

// The selected key's shape, else the last key's (the one added last), else a
// diamond's.
KeyShape KeyboardApp::editShape() const {
    const auto& all = settings_.layout.customKeys;
    if (!selected_.empty() && *selected_.begin() < int(all.size())) return all[*selected_.begin()].shape;
    return all.empty() ? KeyShape::Diamond : all.back().shape;
}

// Half a diamond's width both ways: the generated diamond layouts' key centres
// all lie on this grid, and neighbours on it share edges (decisions.md). For
// hexagons, half a hexagon's width across a row and a row's pitch between
// rows (pointy-top), or the same turned (flat-top): kHalfDiag one way,
// 1.5 * kHexRadius the other.
Point KeyboardApp::gridStep(KeyShape shape) const {
    const double other = 1.5 * kHexRadius;
    Point step{kHalfDiag, kHalfDiag};
    if (shape == KeyShape::HexPointy) step.y = other;
    if (shape == KeyShape::HexFlat) step.x = other;
    if (halfGrid_) step = {step.x / 2, step.y / 2};
    return step;
}

Point KeyboardApp::snapped(Point p, KeyShape shape) const {
    if (!snap_) return p;
    const Point step = gridStep(shape);
    return {std::round(p.x / step.x) * step.x, std::round(p.y / step.y) * step.y};
}

// A click selects (Shift adds or removes), sounds the key and starts a drag;
// a double click on empty space adds a key there; a click on empty space clears the selection.
void KeyboardApp::editPress(Point screen, bool shift, bool doubleClick) {
    const Point at = viewport_.toLayout(screen);
    // What's under the pointer as drawn: a selected key is on top.
    int index = -1;
    if (const auto* custom = dynamic_cast<const CustomLayout*>(layout_.get()))
        for (auto it = selected_.rbegin(); it != selected_.rend() && index < 0; ++it)
            if (*it < int(custom->keys().size()) && custom->keys()[*it].contains(at)) index = *it;
    if (index < 0)
        if (const auto key = layout_->keyAt(at)) index = key->row;   // CustomLayout: the key's index
    // Empty space: a double click adds a key; a drag lassos keys, adding
    // them to the selection with Shift.
    if (index < 0) {
        if (doubleClick) {
            addKeyAt(at);
            return;
        }
        if (!shift) selected_.clear();
        lassoing_ = true;
        lassoBase_ = selected_;
        lassoFrom_ = lassoTo_ = at;
        return;
    }
    if (shift) {
        if (!selected_.erase(index)) selected_.insert(index);
        if (!selected_.count(index)) return;   // deselected: nothing to drag
    } else if (!selected_.count(index)) {
        selected_ = {index};
    }
    audition(index);   // a click on a key sounds it, as a pitch change would
    dragging_ = true;
    dragMoved_ = false;
    dragFrom_ = at;
    dragAnchor_ = index;
    dragOrigins_.clear();
    for (const auto& k : keys()) dragOrigins_.push_back(k.center);
}

// The grabbed key follows the pointer, snapped; the rest of the selection
// keeps its place relative to it.
void KeyboardApp::editDrag(Point screen) {
    if (dragAnchor_ < 0 || dragAnchor_ >= int(keys().size())) return;
    const Point at = viewport_.toLayout(screen);
    const Point from = dragOrigins_[dragAnchor_];
    const Point to = snapped({from.x + at.x - dragFrom_.x, from.y + at.y - dragFrom_.y}, keys()[dragAnchor_].shape);
    const double dx = to.x - from.x, dy = to.y - from.y;
    if (!dragMoved_ && dx == 0 && dy == 0) return;
    if (!dragMoved_) pushUndo();
    dragMoved_ = true;
    for (const int i : selected_)
        if (i < int(keys().size())) keys()[i].center = {dragOrigins_[i].x + dx, dragOrigins_[i].y + dy};
}

bool KeyboardApp::editKey(const SDL_KeyboardEvent& key) {
    const bool command = (key.mod & (SDL_KMOD_GUI | SDL_KMOD_CTRL)) != 0;
    const bool shift = (key.mod & SDL_KMOD_SHIFT) != 0;
    const Point grid = gridStep(editShape());
    const double across = grid.x * (shift ? 4 : 1), up = grid.y * (shift ? 4 : 1);
    switch (key.key) {
    case SDLK_Z:
        if (!command) return false;
        if (shift) redo();
        else undo();
        return true;
    case SDLK_Y:
        if (!command) return false;
        redo();
        return true;
    case SDLK_A:
        if (!command) return false;
        selected_.clear();
        for (int i = 0; i < int(keys().size()); ++i) selected_.insert(i);
        return true;
    case SDLK_D:
        if (!command) return false;
        duplicateSelected();
        return true;
    case SDLK_DELETE:
    case SDLK_BACKSPACE: deleteSelected(); return true;
    case SDLK_ESCAPE: selected_.clear(); return false;   // Escape also releases notes
    case SDLK_LEFT: nudge(-across, 0); return true;
    case SDLK_RIGHT: nudge(across, 0); return true;
    case SDLK_UP: nudge(0, -up); return true;
    case SDLK_DOWN: nudge(0, up); return true;
    default: return false;
    }
}

// Everything the rectangle from where the lasso began to `screen` touches is
// selected, with what was selected before it if it began with Shift.
void KeyboardApp::lassoTo(Point screen) {
    lassoTo_ = viewport_.toLayout(screen);
    const Rect r{std::min(lassoFrom_.x, lassoTo_.x), std::min(lassoFrom_.y, lassoTo_.y),
                 std::abs(lassoTo_.x - lassoFrom_.x), std::abs(lassoTo_.y - lassoFrom_.y)};
    selected_ = lassoBase_;
    if (const auto* custom = dynamic_cast<const CustomLayout*>(layout_.get()))
        for (const Key& k : custom->keys())
            if (touches(k.outline(), r)) selected_.insert(k.row);   // CustomLayout: the key's index
}

// A new key at `at` (snapped): the selected key's pitch a step up, or the
// origin note in octave 4, in the layout's EDO; its note number suggested and
// its label its note's name and octave. Its shape is the selected key's, or
// the last key's (editShape), and its size the selected key's.
void KeyboardApp::addKeyAt(Point at) {
    pushUndo();
    CustomKey k;
    k.shape = editShape();
    k.center = snapped(at, k.shape);
    k.edo = settings_.tuning.edo;
    if (!selected_.empty() && *selected_.begin() < int(keys().size())) {
        const CustomKey& from = keys()[*selected_.begin()];
        k.edo = from.edo;
        k.octave = from.octave + (from.degree + 1) / from.edo;
        k.degree = (from.degree + 1) % from.edo;
        k.halfWidth = from.halfWidth;
        k.halfHeight = from.halfHeight;
    }
    keys().push_back(k);
    const int index = int(keys().size()) - 1;
    keys()[index].number = suggestNumber(keys(), index, settings_.tuning);
    keys()[index].labelStyle = LabelStyle::NameOctave;
    selected_ = {index};
    audition(index);
}

// The keys afresh as converting `from` (Piano or Tiled, with the layout's
// generator, shape and range, in the document's EDO) makes them: every key
// back in its place, at its default size, pitch, number and look. Undoable.
void KeyboardApp::resetKeys(LayoutKind from) {
    pushUndo();
    LayoutConfig config = settings_.layout;
    config.kind = from;
    config.tiledRows = tiledRowsFor(viewport_.screen.h > 0 ? viewport_.screen.h : 400);
    if (config.generatorIndex >= int(generatorPresets(settings_.tuning.edo).size())) config.generatorIndex = 0;
    keys() = convertToCustom(*makeLayout(config, settings_.tuning), settings_.tuning, from, settings_.tileColor);
    settings_.layout.customFrom = from;
    selected_.clear();
    anchorView_ = true;
}

void KeyboardApp::deleteSelected() {
    if (selected_.empty()) return;
    pushUndo();
    for (auto it = selected_.rbegin(); it != selected_.rend(); ++it)
        if (*it < int(keys().size())) keys().erase(keys().begin() + *it);
    selected_.clear();
}

// Copies a grid step right and down, the copies selected, each copy's number
// suggested afresh (the original keeps its own).
void KeyboardApp::duplicateSelected() {
    if (selected_.empty()) return;
    pushUndo();
    std::set<int> copies;
    for (const int i : selected_) {
        if (i >= int(keys().size())) continue;
        CustomKey copy = keys()[i];
        copy.center = {copy.center.x + 2 * gridStep(copy.shape).x, copy.center.y};
        copy.numberChosen = false;
        copy.computerKey = 0;   // one note key each
        keys().push_back(copy);
        copies.insert(int(keys().size()) - 1);
    }
    for (const int i : copies) keys()[i].number = suggestNumber(keys(), i, settings_.tuning);
    selected_ = copies;
}

void KeyboardApp::nudge(double dx, double dy) {
    if (selected_.empty()) return;
    pushUndo();
    for (const int i : selected_)
        if (i < int(keys().size())) keys()[i].center = {keys()[i].center.x + dx, keys()[i].center.y + dy};
}

// After a key's pitch changed: a suggested number follows it. (Labels from
// the pitch follow it by themselves.)
void KeyboardApp::pitchChanged(int index) {
    CustomKey& k = keys()[index];
    if (!k.numberChosen) k.number = suggestNumber(keys(), index, settings_.tuning);
}

// Sounds the key's note briefly through the outputs, as playing it would
// (decisions.md: auditioning edits).
void KeyboardApp::audition(int index) {
    if (index < 0 || index >= int(keys().size())) return;
    NoteSink& sink = targets_.sink();
    if (auditionId_) sink.noteOff(*auditionId_);
    const CustomLayout one({keys()[index]}, settings_.tuning);
    const Key& k = one.keys().front();
    if (!k.playable) {
        auditionId_.reset();
        return;
    }
    sink.noteOn(k.note, 0xC000);   // its id is the one the whole layout gives it
    auditionId_ = k.note.id;
    auditionOff_ = SDL_GetTicks() + 400;
}

void KeyboardApp::showDialog(Dialog dialog) {
    static const SDL_DialogFileFilter kBundles[] = {{"KeyboardEDO documents", "kedo"}};
    static const SDL_DialogFileFilter kKeyEdo[] = {{"KeyEDO documents (JSON)", "json"}};
    struct Request {
        KeyboardApp* app;
        Dialog dialog;
    };
    // SDL calls back once, perhaps on another thread; the request lives until then.
    auto* request = new Request{this, dialog};
    const auto callback = [](void* user, const char* const* files, int) {
        std::unique_ptr<Request> r(static_cast<Request*>(user));
        if (!files || !files[0]) return;   // cancelled, or failed
        std::lock_guard<std::mutex> g(r->app->dialogLock_);
        r->app->dialogResults_.emplace_back(r->dialog, files[0]);
    };
    // A bundle is a folder. On the Mac, Info.plist declares .kedo a
    // package, so it's chosen as one file; elsewhere it's a folder. No
    // filter on the Mac: SDL makes "kedo" a type of plain files, which a
    // package isn't, so it would show greyed out. (A folder that isn't a
    // package still opens to browse, not to choose.)
    if (dialog == Dialog::Open)
#ifdef __APPLE__
        SDL_ShowOpenFileDialog(callback, request, window_, nullptr, 0, nullptr, false);
#else
        SDL_ShowOpenFolderDialog(callback, request, window_, nullptr, false);
#endif
    else if (dialog == Dialog::Import)
        SDL_ShowOpenFileDialog(callback, request, window_, kKeyEdo, 1, nullptr, false);
    else
        SDL_ShowSaveFileDialog(callback, request, window_, kBundles, 1, path_.empty() ? nullptr : path_.c_str());
}

void KeyboardApp::takeDialogResults() {
    std::vector<std::pair<Dialog, std::string>> results;
    {
        std::lock_guard<std::mutex> g(dialogLock_);
        results.swap(dialogResults_);
    }
    for (auto& [dialog, path] : results) {
        if (dialog != Dialog::SaveAs) {
            open(path);
        } else {
            if (path.size() < 5 || path.compare(path.size() - 5, 5, ".kedo") != 0) path += ".kedo";
            save(path);
        }
    }
}

void KeyboardApp::updateTitle() {
    std::string name = "Untitled";
    if (!path_.empty()) {
        const auto slash = path_.find_last_of("/\\");
        name = slash == std::string::npos ? path_ : path_.substr(slash + 1);
    }
    // Tiled's row count follows the window, and which layout shows follows
    // playing, so neither is an edit.
    auto plain = [](Document d) {
        d.current = 0;
        for (auto& l : d.layouts) l.layout.tiledRows = 0;
        return d;
    };
    const bool edited = !(plain(documentNow()) == plain(saved_));
    std::string title = name + (edited ? " (edited)" : "") + " - KeyboardEDO";
    if (title != SDL_GetWindowTitle(window_)) SDL_SetWindowTitle(window_, title.c_str());
}

// --- Drawing --------------------------------------------------------------------------

void KeyboardApp::drawKeyboard(ImDrawList* list) {
    const Rect& s = viewport_.screen;
    if (s.w <= 0 || s.h <= 0) return;
    const ImVec2 lo{float(s.x), float(s.y)}, hi{float(s.right()), float(s.bottom())};
    list->AddRectFilled(lo, hi, color(keyboardBackground(settings_.layout.kind, settings_.tuning)));
    list->PushClipRect(lo, hi, true);

    ImFont* font = ImGui::GetFont();
    const float zoom = float(viewport_.zoom);
    // Editing keys, the selected ones on top, so what's being moved shows.
    std::vector<Key> keys = layout_->keysIn(viewport_.visible());
    const std::vector<ScaleMark> marks = scaleMarks(doc_.scale, settings_.tuning);
    if (editingKeys())
        std::stable_partition(keys.begin(), keys.end(), [&](const Key& k) { return !selected_.count(k.row); });
    // The arpeggiator's step marks its key with a dot, drawn after every
    // key so a later one (a black key over a white) doesn't cover it.
    struct Dot {
        ImVec2 at;
        float radius;
    };
    std::vector<Dot> dots;
    // A rest's key is slashed, orange edged dark, drawn with the dots.
    struct Slash {
        ImVec2 from, to;
        float width;
    };
    std::vector<Slash> slashes;
    for (const Key& k : keys) {
        // The arpeggiator's step, played or an octave copy, is a dot over the
        // key's own colour; what its Hold keeps, or is parked, shows latched.
        const bool held = arp_.heldByHold(k.note.id) || isParked(k.note.id);
        const bool stepping = arp_.sounding(k.note.id);
        const ScaleMark mark = marks.empty() ? ScaleMark::Off
                                             : marks[std::size_t(((k.step % int(marks.size())) + int(marks.size())) %
                                                                 int(marks.size()))];
        const KeyLook look = keyLook(k, settings_.tuning, settings_.layout.kind, settings_.tileColor,
                                     performer_.isSounding(k.note.id) || held,
                                     performer_.isLatched(k.note.id) || held, mark);
        const ImVec2 c = vec(viewport_.toScreen(k.center));
        const float hw = float(k.halfWidth) * zoom, hh = float(k.halfHeight) * zoom;
        const bool tile = k.shape != KeyShape::Rectangle;   // a diamond or a hexagon
        if (stepping) {
            // In the key's middle; on a white piano key, low, below the black
            // keys and above the C's name.
            const bool whiteRect = !tile && k.shade != KeyShade::Black && settings_.layout.kind == LayoutKind::Piano;
            const float across = k.shape == KeyShape::Diamond ? 0.4f : tile ? 0.6f : 0.7f;
            const float radius = std::max(2.5f, std::min({hw * across,
                                                          hh * 0.4f, 9 * zoom}));
            dots.push_back({{c.x, whiteRect ? c.y + hh * 0.45f : c.y}, radius});
        }
        if (arp_.resting(k.note.id)) {
            // Corner to corner; across a diamond, edge to edge, and across a
            // hexagon, most of the way; on a white piano key, across what the
            // black keys leave showing.
            const float width = std::max(3.0f, std::min(hw, hh) * 0.2f);
            if (k.shape == KeyShape::Diamond)
                slashes.push_back({{c.x - hw / 2, c.y + hh / 2}, {c.x + hw / 2, c.y - hh / 2}, width});
            else if (tile)
                slashes.push_back({{c.x - hw * 0.6f, c.y + hh / 2}, {c.x + hw * 0.6f, c.y - hh / 2}, width});
            else if (k.shade != KeyShade::Black && settings_.layout.kind == LayoutKind::Piano)
                slashes.push_back({{c.x - hw * 0.8f, c.y + hh * 0.9f}, {c.x + hw * 0.8f, c.y + hh * 0.05f}, width});
            else
                slashes.push_back({{c.x - hw * 0.8f, c.y + hh * 0.9f}, {c.x + hw * 0.8f, c.y - hh * 0.9f}, width});
        }

        float titleY;
        float titleSize = 13 * zoom, detailSize = 10 * zoom;
        if (tile) {
            ImVec2 corners[6];
            const auto outline = k.outline();
            const int n = int(outline.size());
            for (int i = 0; i < n; ++i) corners[i] = vec(viewport_.toScreen(outline[i]));
            list->AddConvexPolyFilled(corners, n, color(look.fill, look.opacity));
            list->AddPolyline(corners, n, color(look.outline, look.opacity), ImDrawFlags_Closed, 1.0f);
            if (editingKeys() && selected_.count(k.row))   // the editor's selection
                list->AddPolyline(corners, n, IM_COL32(40, 150, 255, 255), ImDrawFlags_Closed, 3.0f);
            titleY = c.y - (look.detail.empty() ? titleSize / 2 : titleSize * 0.8f);
        } else {
            const ImVec2 a{c.x - hw, c.y - hh}, b{c.x + hw, c.y + hh};
            const float round = 3 * zoom;
            list->AddRectFilled(a, b, color(look.fill, look.opacity), round, ImDrawFlags_RoundCornersBottom);
            list->AddRect(a, b, color(look.outline, look.opacity), round, ImDrawFlags_RoundCornersBottom, 1.0f);
            titleSize = 10 * zoom;
            titleY = b.y - titleSize - 6 * zoom;
        }

        if (titleSize < 6) continue;   // too small to read
        if (!look.title.empty()) {
            const ImVec2 size = font->CalcTextSizeA(titleSize, FLT_MAX, 0, look.title.c_str());
            list->AddText(font, titleSize, {c.x - size.x / 2, titleY}, color(look.ink, look.opacity), look.title.c_str());
        }
        if (!look.detail.empty()) {
            const ImVec2 size = font->CalcTextSizeA(detailSize, FLT_MAX, 0, look.detail.c_str());
            const Rgb detailInk = tile && settings_.layout.kind == LayoutKind::Piano
                                      ? Rgb{0.0f, 0.48f, 1.0f}   // KeyEDO's blue frequency
                                      : look.ink;
            list->AddText(font, detailSize, {c.x - size.x / 2, titleY + titleSize + 1},
                          color(detailInk, look.opacity), look.detail.c_str());
        }
        // Its computer key, small, near the bottom corner (piano: above the
        // C's name).
        if (k.computerKey && prefs_.showComputerKeys && detailSize >= 6) {
            const std::string name = computerKeyLabel(k.computerKey);
            const float size = detailSize;
            const ImVec2 extent = font->CalcTextSizeA(size, FLT_MAX, 0, name.c_str());
            const float y = tile ? c.y + hh * 0.62f - extent.y / 2
                                                         : c.y + hh - extent.y - (look.title.empty() ? 6 : 22) * zoom;
            const ImVec2 at{c.x - extent.x / 2, y};
            const Rgb& ink = look.ink;   // a little softer than the labels
            list->AddText(font, size, at, color(Rgb{ink.r * 0.6f + 0.2f, ink.g * 0.6f + 0.2f, ink.b * 0.6f + 0.2f}),
                          name.c_str());
        }
    }
    // Pink, edged dark so it shows on pink, orange and white keys alike.
    for (const Slash& sl : slashes) {
        // A deeper orange than a latched key's, so it shows on one.
        list->AddLine(sl.from, sl.to, IM_COL32(50, 20, 5, 255), sl.width + 3);
        list->AddLine(sl.from, sl.to, IM_COL32(230, 85, 0, 255), sl.width);
    }
    for (const Dot& d : dots) {
        list->AddCircleFilled(d.at, d.radius, ImGui::ColorConvertFloat4ToU32(ui::colour::kPink));
        list->AddCircle(d.at, d.radius, IM_COL32(60, 20, 40, 255), 0, std::max(1.0f, d.radius * 0.18f));
    }
    // The lasso, in the selection's blue.
    if (lassoing_ && editingKeys()) {
        const ImVec2 a = vec(viewport_.toScreen(lassoFrom_)), b = vec(viewport_.toScreen(lassoTo_));
        const ImVec2 lo{std::min(a.x, b.x), std::min(a.y, b.y)}, hi{std::max(a.x, b.x), std::max(a.y, b.y)};
        list->AddRectFilled(lo, hi, IM_COL32(40, 150, 255, 40));
        list->AddRect(lo, hi, IM_COL32(40, 150, 255, 220), 0, 0, 1.0f);
    }
    list->PopClipRect();
}

void KeyboardApp::setBarOpen(bool open) {
    prefs_.barOpen = open;
    if (!prefsPath_.empty()) savePreferences(prefsPath_, prefs_);
}

void KeyboardApp::setPanes(bool panel, bool monitor) {
    if (panel == prefs_.panelOpen && monitor == prefs_.monitorOpen) return;
    prefs_.panelOpen = panel;
    prefs_.monitorOpen = monitor;
    if (!prefsPath_.empty()) savePreferences(prefsPath_, prefs_);
}

// The toolbar: files on the left, the protocol badge in the middle, routing
// and the keyboard's modes on the right (KeyEDO's), and the synopsis under it.
// The help page (docs/decisions.md, "Identity and help"): help/help.md, which
// the build puts beside the app (in the bundle's Resources on the Mac, next to
// the executable elsewhere), shown in a window of the app's own (uw-core's
// HelpPanel, drawn by frame()): no browser and no server. Read on the first
// Help; a missing page is said in the synopsis line.
void KeyboardApp::openHelp() {
    if (!help_.loaded()) {
        const char*       base = SDL_GetBasePath();
        const std::string dir  = base ? base : "";
        for (const std::string& path : {dir + "help/help.md", dir + "../share/keyboardedo/help/help.md"}) {
            std::ifstream in(path, std::ios::binary);
            if (!in) continue;
            std::ostringstream page;
            page << in.rdbuf();
            help_.load(page.str());
            help_.openUrl = [](const std::string& url) { SDL_OpenURL(url.c_str()); };
            break;
        }
        if (!help_.loaded()) {
            status_ = "The help page isn't installed (help/help.md beside the app)";
            return;
        }
    }
    help_.open();
}

// About KeyboardEDO (uw-core's AboutPage, in a HelpPanel of its own): the
// version is KEDO_VERSION_DISPLAY, from CMakeLists.txt. The logo is the
// toolbar's, built in, so About needs nothing installed.
void KeyboardApp::openAbout() {
    if (!about_.loaded()) {
        about_.load(uw::help::aboutPage({"KeyboardEDO", KEDO_VERSION_DISPLAY,
                                         "On-screen MIDI 2.0 keyboard for any equal division of the octave.",
                                         "https://github.com/erickampman/KeyboardEDO"}));
        about_.openUrl = [](const std::string& url) { SDL_OpenURL(url.c_str()); };
        about_.setInitialSize(460, 340);
    }
    about_.open();
}

// The Unlikelyware logo and the two-colour "KeyboardEDO" wordmark, as the
// plugins' top strips have (IFSynth's "IFS" + "ynth"), but in the app's
// blues rather than the logo's tan and terracotta: the keyboards' slate
// backgrounds and ImGui's accent are blue, so the warm colours stood apart.
// "Keyboard" is a pale steel blue, "EDO" the accent. The font is Karla, a sans with some character: the plugins'
// Almendra looked out of place as the only serif in the app. The logo is
// loaded on first use, as the renderer exists by then.
void KeyboardApp::drawBrand(float height, float rowY) {
    if (!logoTried_) {
        logoTried_ = true;
        if (SDL_Surface* s = SDL_LoadPNG_IO(SDL_IOFromConstMem(kBrandLogo, kBrandLogoSize), true)) {
            logoAspect_ = float(s->w) / float(s->h);
            logo_ = SDL_CreateTextureFromSurface(SDL_GetRenderer(window_), s);
            if (logo_) SDL_SetTextureScaleMode(logo_, SDL_SCALEMODE_LINEAR);
            SDL_DestroySurface(s);
        }
        if (!logo_) std::fprintf(stderr, "the toolbar's logo didn't load: %s\n", SDL_GetError());
    }
    if (logo_) {
        ImGui::Image(ImTextureRef(ImTextureID(intptr_t(logo_))), {height * logoAspect_, height});
        // A click opens the website in the default browser, as the plugins'
        // logo does.
        if (ImGui::IsItemHovered()) {
            ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
            ImGui::SetTooltip("unlikelyware.com");
        }
        if (ImGui::IsItemClicked() && !SDL_OpenURL("https://www.unlikelyware.com"))
            std::fprintf(stderr, "couldn't open unlikelyware.com: %s\n", SDL_GetError());
        ImGui::SameLine();
    }
    // Both words drawn on one baseline, a letter at a time so the spacing can
    // be tightened (Karla's is generous and it has no narrow width), then the
    // space they take reserved.
    ImGui::PushFont(brandFont_, ImGui::GetStyle().FontSizeBase * 1.5f);
    ImGui::SetCursorPosY(rowY);
    const float size = ImGui::GetFontSize();
    const float tracking = -0.06f * size;
    const ImVec2 at = ImGui::GetCursorScreenPos();
    const float y = at.y + (height - size) / 2;
    ImDrawList* draw = ImGui::GetWindowDrawList();
    float x = at.x;
    auto word = [&](const char* text, ImU32 colour) {
        for (const char* c = text; *c; ++c) {
            draw->AddText(brandFont_, size, {x, y}, colour, c, c + 1);
            x += ImGui::CalcTextSize(c, c + 1).x + tracking;
        }
    };
    word("Keyboard", ImColor(159, 191, 224));
    word("EDO", ImColor(66, 150, 250));   // ImGui's dark-style accent
    ImGui::Dummy({x - tracking - at.x, height});
    // A click on the wordmark opens About (the version and the links).
    if (ImGui::IsItemHovered()) {
        ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        ImGui::SetTooltip("About KeyboardEDO");
    }
    if (ImGui::IsItemClicked()) openAbout();
    ImGui::PopFont();
    ImGui::SameLine(0, 2 * ImGui::GetStyle().ItemSpacing.x);
    ImGui::SetCursorPosY(rowY);
}

void KeyboardApp::drawToolbar() {
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(vp->Pos);
    ImGui::SetNextWindowSizeConstraints({vp->Size.x, 0}, {vp->Size.x, FLT_MAX});
    ImGui::Begin("Toolbar", nullptr,
                 ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize |
                     ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings |
                     ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoScrollbar);
    const float em = ImGui::GetFontSize();
    const float icon = 1.9f * em;
    const float gap = ImGui::GetStyle().ItemSpacing.x;

    const float rowY = ImGui::GetCursorPosY();
    drawBrand(icon, rowY);
    // The performance bar's button on the left, over it, as Settings' is on
    // the right.
    if (iconButton("performance", Icon::Performance, icon, "Performance bar: bend, mod wheel, knobs, arpeggiator",
                   prefs_.barOpen))
        setBarOpen(!prefs_.barOpen);
    ImGui::SameLine();
    if (iconButton("new", Icon::New, icon, "New document (Cmd/Ctrl-N)")) newDocument();
    ImGui::SameLine();
    if (iconButton("open", Icon::Open, icon, "Open... (Cmd/Ctrl-O)")) showDialog(Dialog::Open);
    ImGui::SameLine();
    if (iconButton("save", Icon::Save, icon, "Save (Cmd/Ctrl-S; Shift for Save As)")) {
        if (path_.empty()) showDialog(Dialog::SaveAs);
        else save(path_);
    }

    // The document's layouts, and the mode: Edit sets them up, Play only
    // chooses among them.
    // Centred on the icons' row (setting only y would start a new line).
    const float centredY = rowY + (icon - ImGui::GetFrameHeight()) / 2;
    ImGui::SameLine();
    ImGui::SetCursorPos({ImGui::GetCursorPosX(), centredY});
    drawLayoutMenu(12 * em);
    ImGui::SameLine();
    ImGui::SetCursorPos({ImGui::GetCursorPosX(), centredY});
    const bool editing = prefs_.editing;
    if (editing) ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));
    if (ImGui::Button(editing ? "Editing" : "Edit")) setEditing(!editing);
    if (editing) ImGui::PopStyleColor();
    ImGui::SetItemTooltip(editing ? "Edit mode: set up the document's layouts. Click to play"
                                  : "Play mode: choose among the layouts. Click to set them up");

    // The badge, centred: what the destination gets (KeyEDO's).
    const char* badge = !targets_.available()           ? "no MIDI output"
                        : settings_.output.mpe && (targets_.destinationOpen() || targets_.publishing()) ? "MPE"
                        : targets_.destinationOpen()    ? (targets_.destinationProtocol() == uw::MidiProtocol::Midi2
                                                               ? "MIDI 2.0" : "MIDI 1.0")
                        : targets_.publishing()         ? "MIDI 2.0"
                                                        : "not sending";
    const bool sending = targets_.destinationOpen() || targets_.publishing();
    const float badgeWidth = ImGui::CalcTextSize(badge).x + 2 * ImGui::GetStyle().FramePadding.x;
    ImGui::SameLine((vp->Size.x - badgeWidth) / 2);
    ImGui::BeginDisabled(!sending);
    ImGui::SmallButton(badge);
    ImGui::EndDisabled();
    ImGui::SetItemTooltip(sending ? "The protocol notes are sent in" : "Choose where notes go with the antenna button");

    // Routing and modes, from the right.
    const int buttons = 8;
    ImGui::SameLine(vp->Size.x - buttons * (icon + gap) - ImGui::GetStyle().WindowPadding.x + gap);
    if (iconButton("routing", Icon::Routing, icon, "Where notes go", sending)) ImGui::OpenPopup("routing");
    drawRoutingMenu();
    ImGui::SameLine();
    if (iconButton("lock", settings_.locked ? Icon::Locked : Icon::Unlocked, icon,
                   settings_.locked ? "Locked: scrolling and zooming are off (keys still play)"
                                    : "Lock the keyboard: no scrolling or zooming",
                   settings_.locked))
        settings_.locked = !settings_.locked;
    ImGui::SameLine();
    if (iconButton("latch", Icon::Latch, icon,
                   performer_.latchMode() ? "Latch: on. Released notes sustain; turn off to release them"
                                          : "Latch: released notes sustain (as holding Shift)",
                   performer_.latchMode()))
        performer_.setLatchMode(!performer_.latchMode());
    ImGui::SameLine();
    if (iconButton("arp", Icon::Arpeggiator, icon,
                   settings_.arp.enabled ? "Arpeggiator: on. Its settings are in the performance bar"
                                         : "Arpeggiator: step through the notes held",
                   settings_.arp.enabled))
        settings_.arp.enabled = !settings_.arp.enabled;
    ImGui::SameLine();
    if (iconButton("panic", Icon::Panic, icon, "All Notes Off")) {
        releaseAll();
        targets_.allNotesOff();
    }
    ImGui::SameLine();
    if (iconButton("monitor", Icon::Monitor, icon, "MIDI monitor", prefs_.monitorOpen))
        setPanes(prefs_.panelOpen, !prefs_.monitorOpen);
    ImGui::SameLine();
    if (iconButton("help", Icon::Help, icon, "Help (F1, or Cmd/Ctrl-?)")) openHelp();
    ImGui::SameLine();
    if (iconButton("configure", Icon::Configure, icon, "Settings", prefs_.panelOpen))
        setPanes(!prefs_.panelOpen, prefs_.monitorOpen);

    // The synopsis, centred under it.
    LiveState live;
    live.latch = performer_.latchMode();
    live.publishing = targets_.publishing();
    live.arpStopped = settings_.arp.enabled && arp_.stopped();
    if (!doc_.destination.empty()) {
        live.destination = doc_.destination;
        live.destinationFound = false;
        for (const auto& d : targets_.destinations())
            if (d.id == doc_.destination || d.name == doc_.destination) {
                live.destination = d.name;
                live.destinationFound = true;
            }
    }
    const std::string line = synopsis(settings_, live);
    // Its row is set apart from the controls above by a faint band, full
    // width, with a hairline on top (drawn first, so behind the text). The
    // window sizes itself to its content, so the band ends at its bottom.
    {
        const ImGuiStyle& style = ImGui::GetStyle();
        // A little room on both sides of the hairline, so neither the logo
        // above nor the synopsis below sits tight against it.
        const float room = 3.0f * style.FontScaleDpi;
        ImGui::SetCursorPosY(ImGui::GetCursorPosY() + room);
        const ImVec2 win = ImGui::GetWindowPos();
        const float top = ImGui::GetCursorScreenPos().y - style.ItemSpacing.y / 2;
        ImGui::SetCursorPosY(ImGui::GetCursorPosY() + room);
        const float bottom = ImGui::GetCursorScreenPos().y + ImGui::GetTextLineHeight() + style.WindowPadding.y;
        const float right = win.x + ImGui::GetWindowWidth();
        ImDrawList* draw = ImGui::GetWindowDrawList();
        draw->AddRectFilled({win.x, top}, {right, bottom}, IM_COL32(255, 255, 255, 10));
        draw->AddLine({win.x, top}, {right, top}, IM_COL32(255, 255, 255, 40), 1.0f);
    }
    ImGui::SetCursorPosX(std::max(0.0f, (vp->Size.x - ImGui::CalcTextSize(line.c_str()).x) / 2));
    ImGui::TextDisabled("%s", line.c_str());
    if (!status_.empty()) {
        ImGui::SameLine();
        ImGui::TextColored({1.0f, 0.45f, 0.4f, 1.0f}, "  %s", status_.c_str());
    }

    barHeight_ = ImGui::GetWindowHeight();
    ImGui::End();
}

// The layout menu on the toolbar: the document's layouts, the showing one
// chosen.
void KeyboardApp::drawLayoutMenu(float width) {
    ImGui::SetNextItemWidth(width);
    const std::string shown = settings_.name.empty() ? "(unnamed)" : settings_.name;
    int chosen = -1;
    if (ImGui::BeginCombo("##layout", shown.c_str())) {
        for (int i = 0; i < int(doc_.layouts.size()); ++i) {
            const std::string& name = i == doc_.current ? settings_.name : doc_.layouts[i].name;
            const std::string label = (name.empty() ? "(unnamed)" : name) + "##" + std::to_string(i);
            if (ImGui::Selectable(label.c_str(), i == doc_.current)) chosen = i;
        }
        ImGui::EndCombo();
    }
    ImGui::SetItemTooltip("The document's layouts (switching releases held notes)");
    if (chosen >= 0) selectLayout(chosen);
}

// The panel's Layouts: the list to choose from, and in Edit mode, managing them.
void KeyboardApp::drawLayoutsSection() {
    int chosen = -1;
    for (int i = 0; i < int(doc_.layouts.size()); ++i) {
        const std::string& name = i == doc_.current ? settings_.name : doc_.layouts[i].name;
        const std::string label = (name.empty() ? "(unnamed)" : name) + "##layout" + std::to_string(i);
        if (ImGui::Selectable(label.c_str(), i == doc_.current)) chosen = i;
    }
    if (chosen >= 0) selectLayout(chosen);
    if (!prefs_.editing) {
        ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
        ImGui::TextWrapped("Play mode: choose a layout here or in the toolbar's menu. To add, "
                           "rename or change layouts, click Edit in the toolbar.");
        ImGui::PopStyleColor();
        return;
    }

    char name[128] = {};
    settings_.name.copy(name, sizeof name - 1);
    if (ImGui::InputText("Name", name, sizeof name)) settings_.name = name;
    if (ImGui::Button("Add##layout")) {
        LayoutSetup fresh;
        for (int n = int(doc_.layouts.size()) + 1;; ++n) {
            fresh.name = "Layout " + std::to_string(n);
            if (std::none_of(doc_.layouts.begin(), doc_.layouts.end(),
                             [&](const LayoutSetup& l) { return l.name == fresh.name; }))
                break;
        }
        addLayout(fresh);
    }
    ImGui::SetItemTooltip("A new layout, after this one");
    ImGui::SameLine();
    if (ImGui::Button("Duplicate##layout")) {
        LayoutSetup copy = settings_;
        copy.name += " copy";
        addLayout(copy);
    }
    ImGui::SameLine();
    ImGui::BeginDisabled(doc_.layouts.size() < 2);
    if (ImGui::Button("Remove")) removeLayout();
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::BeginDisabled(doc_.current == 0);
    if (ImGui::ArrowButton("##earlier", ImGuiDir_Up)) moveLayout(-1);
    ImGui::EndDisabled();
    ImGui::SetItemTooltip("Earlier in the list");
    ImGui::SameLine();
    ImGui::BeginDisabled(doc_.current + 1 >= int(doc_.layouts.size()));
    if (ImGui::ArrowButton("##later", ImGuiDir_Down)) moveLayout(1);
    ImGui::EndDisabled();
    ImGui::SetItemTooltip("Later in the list");
}

// The custom layout editor's panel: snapping, the edits, and the inspector for
// the selected keys (decisions.md, "Custom layout").
void KeyboardApp::drawKeyInspector() {
    for (auto it = selected_.begin(); it != selected_.end();)   // after undo, deletion
        it = *it < int(keys().size()) ? std::next(it) : selected_.erase(it);
    // Each edit's widget saves the keys for undo as it's first touched: as
    // they were before this frame, as the widget may already have changed
    // them in the frame it was touched.
    const EditState before{keys(), selected_};
    auto undoable = [&] {
        if (ImGui::IsItemActivated()) pushUndo(before);
    };

    ImGui::Checkbox("Snap to grid", &snap_);
    ImGui::SameLine();
    ImGui::BeginDisabled(!snap_);
    ImGui::Checkbox("Half steps", &halfGrid_);
    ImGui::EndDisabled();
    ImGui::SetItemTooltip("Snap to half the grid, between keys");

    // Labels of their own: the Layouts section above has Add and Duplicate,
    // and ImGui takes a widget's label as its identity.
    ImGui::BeginDisabled(undo_.empty());
    if (ImGui::Button("Undo")) undo();
    ImGui::EndDisabled();
    ImGui::SetItemTooltip("Cmd/Ctrl-Z");
    ImGui::SameLine();
    ImGui::BeginDisabled(redo_.empty());
    if (ImGui::Button("Redo")) redo();
    ImGui::EndDisabled();
    ImGui::SetItemTooltip("Cmd/Ctrl-Shift-Z");
    if (ImGui::Button("Add key")) {
        const Rect v = viewport_.visible();
        addKeyAt({v.x + v.w / 2, v.y + v.h / 2});
    }
    ImGui::SetItemTooltip("A key in the middle of the view (or double-click empty space)");
    ImGui::SameLine();
    ImGui::BeginDisabled(selected_.empty());
    if (ImGui::Button("Duplicate##keys")) duplicateSelected();
    ImGui::SetItemTooltip("The selected keys (Cmd/Ctrl-D)");
    ImGui::SameLine();
    if (ImGui::Button("Delete##keys")) deleteSelected();
    ImGui::SetItemTooltip("The selected keys (Del)");
    ImGui::EndDisabled();

    if (selected_.empty()) {
        ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
        ImGui::TextWrapped("Click a key to select it, Shift-click for more, and drag to move them; "
                           "arrows nudge (Shift: further). Del deletes, Cmd/Ctrl-A selects all.");
        ImGui::PopStyleColor();
        return;
    }
    const Tuning& tuning = settings_.tuning;
    const int primary = *selected_.begin();
    const bool several = selected_.size() > 1;
    auto each = [&](auto&& change) {
        for (const int i : selected_) change(keys()[i]);
    };

    // Pitch: one key's EDO, octave and degree; several keys, transposed.
    ImGui::SeparatorText(several ? "Pitch (each key)" : "Pitch");
    if (!several) {
        CustomKey& k = keys()[primary];
        int edo = k.edo, octave = k.octave, degree = k.degree;
        bool changed = false;
        changed |= ImGui::InputInt("EDO##key", &edo);
        undoable();
        changed |= ImGui::InputInt("Octave##key", &octave);
        undoable();
        changed |= ImGui::InputInt("Degree##key", &degree);
        undoable();
        ImGui::SetItemTooltip("Steps of the EDO above the origin note (%s) in the octave",
                              pitchClassName(tuning.originPitchClass));
        if (changed) {
            edo = std::clamp(edo, 1, Tuning::kMaxEdo);
            while (degree >= edo) degree -= edo, ++octave;
            while (degree < 0) degree += edo, --octave;
            k.edo = edo;
            k.octave = std::clamp(octave, -1, 9);
            k.degree = degree;
            pitchChanged(primary);
            audition(primary);
        }
    } else {
        auto transpose = [&](int steps, int octaves) {
            pushUndo();
            for (const int i : selected_) {
                CustomKey& k = keys()[i];
                k.octave += octaves;
                k.degree += steps;
                while (k.degree >= k.edo) k.degree -= k.edo, ++k.octave;
                while (k.degree < 0) k.degree += k.edo, --k.octave;
                pitchChanged(i);
            }
            audition(primary);
        };
        if (ImGui::Button("- step")) transpose(-1, 0);
        ImGui::SameLine();
        if (ImGui::Button("+ step")) transpose(1, 0);
        ImGui::SameLine();
        if (ImGui::Button("- octave")) transpose(0, -1);
        ImGui::SameLine();
        if (ImGui::Button("+ octave")) transpose(0, 1);
    }
    {
        const CustomKey& k = keys()[primary];
        const double pitch = customPitch(k, tuning);
        const StepLabel l = labelOfPitch(pitch);
        ImGui::TextDisabled("%s%s %+.0f cents, %.2f Hz", several ? "First: " : "", noteNameOf(pitch).c_str(),
                            l.cents, 440.0 * std::pow(2.0, (pitch - 69) / 12.0));
    }

    // The note number: suggested (nearest free) unless chosen; one key's.
    ImGui::SeparatorText("MIDI");
    if (!several) {
        CustomKey& k = keys()[primary];
        int number = k.number;
        if (ImGui::InputInt("Note number", &number)) {
            k.number = std::clamp(number, 0, 127);
            k.numberChosen = true;
            audition(primary);
        }
        undoable();
        if (k.numberChosen) {
            if (ImGui::Button("Suggest")) {
                pushUndo();
                k.numberChosen = false;
                k.number = suggestNumber(keys(), primary, tuning);
                audition(primary);
            }
            ImGui::SetItemTooltip("The nearest free number to the key's pitch");
        } else {
            ImGui::TextDisabled("Suggested: the nearest free number");
        }
        // Another key's note on this number, at another pitch: the receiver
        // hears one note (decisions.md: duplicates warn).
        const double pitch = customPitch(k, tuning);
        for (int i = 0; i < int(keys().size()); ++i) {
            const CustomKey& o = keys()[i];
            if (i != primary && o.number == k.number && o.group == k.group && o.channel == k.channel &&
                std::abs(customPitch(o, tuning) - pitch) > 1e-9) {
                ImGui::TextColored({1.0f, 0.6f, 0.3f, 1.0f}, "Shared with a key of another pitch:");
                ImGui::TextColored({1.0f, 0.6f, 0.3f, 1.0f}, "they'll sound as one note.");
                break;
            }
        }
    }
    // Its computer key: pressed to assign (taken from any other key).
    if (!several) {
        CustomKey& k = keys()[primary];
        const std::string shown = k.computerKey ? computerKeyLabel(k.computerKey) : "none";
        ImGui::AlignTextToFramePadding();
        ImGui::Text("Computer key: %s", assigning_ ? "press one..." : shown.c_str());
        ImGui::SameLine();
        if (ImGui::Button(assigning_ ? "Cancel##ck" : "Assign...")) assigning_ = !assigning_;
        ImGui::SetItemTooltip("Then press a letter, digit or punctuation key (Escape cancels).\n"
                              "A key already on another note key moves here");
        if (k.computerKey) {
            ImGui::SameLine();
            if (ImGui::Button("Clear##ck")) {
                pushUndo();
                k.computerKey = 0;
            }
        }
    } else {
        assigning_ = false;
    }
    // Group and channel: the layout's (the MIDI section), or the key's own.
    auto route = [&](const char* label, std::optional<std::uint8_t> CustomKey::*field) {
        const auto& first = keys()[primary].*field;
        const std::string shown = first ? std::to_string(*first + 1) : "Layout's";
        if (ImGui::BeginCombo(label, shown.c_str())) {
            std::optional<std::optional<std::uint8_t>> chosen;
            if (ImGui::Selectable("Layout's", !first)) chosen = std::optional<std::uint8_t>{};
            for (int n = 0; n < 16; ++n)
                if (ImGui::Selectable(std::to_string(n + 1).c_str(), first && *first == n))
                    chosen = std::optional<std::uint8_t>{std::uint8_t(n)};
            ImGui::EndCombo();
            if (chosen) {
                pushUndo();
                each([&](CustomKey& k) { k.*field = *chosen; });
                for (const int i : selected_)   // a new route: free numbers there
                    if (!keys()[i].numberChosen) keys()[i].number = suggestNumber(keys(), i, tuning);
                audition(primary);
            }
        }
    };
    route("Group##key", &CustomKey::group);
    route("Channel##key", &CustomKey::channel);

    // The look.
    ImGui::SeparatorText("Look");
    {
        CustomKey& k = keys()[primary];
        static const char* const kShades[] = {"White", "Black"};
        int shade = int(k.shade);
        if (ImGui::Combo("Shade", &shade, kShades, 2)) each([&](CustomKey& o) { o.shade = KeyShade(shade); });
        undoable();
        bool own = k.color.has_value();
        if (ImGui::Checkbox("Own colour", &own))
            each([&](CustomKey& o) { o.color = own ? std::optional<std::uint32_t>(k.color.value_or(0xb0d0ff)) : std::nullopt; });
        undoable();
        if (k.color) {
            ImGui::SameLine();
            float rgb[3] = {((*k.color >> 16) & 0xFF) / 255.0f, ((*k.color >> 8) & 0xFF) / 255.0f,
                            (*k.color & 0xFF) / 255.0f};
            if (ImGui::ColorEdit3("##colour", rgb, ImGuiColorEditFlags_NoInputs)) {
                auto byte = [](float v) { return std::uint32_t(std::lround(std::clamp(v, 0.0f, 1.0f) * 255)); };
                const std::uint32_t packed = byte(rgb[0]) << 16 | byte(rgb[1]) << 8 | byte(rgb[2]);
                each([&](CustomKey& o) { o.color = packed; });
            }
            undoable();
        }
        // Its shape; a key given another keeps its size in percent.
        static const char* const kShapes[] = {"Diamond", "Hexagon, pointy top", "Hexagon, flat top"};
        int shape = std::clamp(int(k.shape) - int(KeyShape::Diamond), 0, 2);
        if (ImGui::Combo("Shape", &shape, kShapes, 3)) {
            pushUndo(before);
            const KeyShape to = KeyShape(shape + int(KeyShape::Diamond));
            each([&](CustomKey& o) {
                if (o.halfWidth > 0) o.halfWidth *= standardHalfWidth(to) / standardHalfWidth(o.shape);
                if (o.halfHeight > 0) o.halfHeight *= standardHalfHeight(to) / standardHalfHeight(o.shape);
                o.shape = to;
            });
        }
        // Width and height: 50, 100 (the shape's standard, the default), 150
        // or 200%. A size from elsewhere shows as the nearest.
        static const char* const kSizes[] = {"50%", "100%", "150%", "200%"};
        auto sizeIndex = [](double half, double standard) {
            const double percent = 100 * (half > 0 ? half : standard) / standard;
            return std::clamp(int(std::lround(percent / 50)) - 1, 0, 3);
        };
        int width = sizeIndex(k.halfWidth, standardHalfWidth(k.shape));
        int height = sizeIndex(k.halfHeight, standardHalfHeight(k.shape));
        if (ImGui::Combo("Width", &width, kSizes, 4)) {
            pushUndo(before);
            each([&](CustomKey& o) { o.halfWidth = (width + 1) * 0.5 * standardHalfWidth(o.shape); });
        }
        if (ImGui::Combo("Height", &height, kSizes, 4)) {
            pushUndo(before);
            each([&](CustomKey& o) { o.halfHeight = (height + 1) * 0.5 * standardHalfHeight(o.shape); });
        }
        // The label and the line under it: typed, or from the pitch (and
        // following it). Typing over one from the pitch makes it typed.
        static const char* const kStyles[] = {"Text", "Name and octave", "Name", "Degree", "Frequency"};
        auto labelLine = [&](const char* name, std::string CustomKey::*text, LabelStyle CustomKey::*style) {
            ImGui::PushID(name);
            int chosen = int(k.*style);
            if (ImGui::Combo(name, &chosen, kStyles, 5)) {
                pushUndo(before);
                each([&](CustomKey& o) {
                    if (LabelStyle(chosen) == LabelStyle::Text && o.*style != LabelStyle::Text)
                        o.*text = labelText(o, o.*style, o.*text, tuning);   // keep what it showed
                    o.*style = LabelStyle(chosen);
                });
            }
            char buf[64] = {};
            labelText(k, k.*style, k.*text, tuning).copy(buf, sizeof buf - 1);
            if (ImGui::InputText("##text", buf, sizeof buf))
                each([&](CustomKey& o) {
                    o.*text = buf;
                    o.*style = LabelStyle::Text;
                });
            undoable();
            ImGui::PopID();
        };
        labelLine("Label", &CustomKey::label, &CustomKey::labelStyle);
        labelLine("Under it", &CustomKey::sublabel, &CustomKey::sublabelStyle);
    }
}

// KeyEDO's routing menu: Send to a destination, and Publish our own source.
void KeyboardApp::drawRoutingMenu() {
    if (!ImGui::BeginPopup("routing")) return;
    if (!targets_.available()) {
        ImGui::TextDisabled("No MIDI output (the system's MIDI couldn't be reached):");
        ImGui::TextDisabled("the monitor shows what would be sent.");
        ImGui::EndPopup();
        return;
    }
    ImGui::SeparatorText("Send to");
    if (ImGui::MenuItem("None", nullptr, doc_.destination.empty())) doc_.destination.clear();
    bool found = doc_.destination.empty();
    for (const auto& d : targets_.destinations()) {
        const bool chosen = d.id == doc_.destination || d.name == doc_.destination;
        found = found || chosen;
        const std::string label = d.name + "##" + d.id;
        if (ImGui::MenuItem(label.c_str(), d.protocol == uw::MidiProtocol::Midi2 ? "2.0" : "1.0", chosen))
            doc_.destination = d.id;
    }
    if (!found) {
        const std::string missing = doc_.destination + " (not found)";
        ImGui::MenuItem(missing.c_str(), nullptr, true, false);
    }

    ImGui::SeparatorText("Publish");
    bool publish = targets_.publishing();
    if (ImGui::MenuItem("Publish as \"KeyboardEDO\"", nullptr, &publish)) setPublish(publish);
    ImGui::SetItemTooltip(
        "Offers a MIDI source named \"%s\" that other apps can receive from: in\n"
        "REAPER, it's a MIDI input device. It keeps the same identity from one\n"
        "launch to the next, and this setting is remembered. An app that was\n"
        "already running when it appeared may need to rescan its MIDI devices\n"
        "(REAPER: Preferences > MIDI Inputs > Reset all MIDI devices).",
        MidiTargets::kPublishedName);
    ImGui::EndPopup();
}

// The settings panel down the right: KeyEDO's Configure sheet, showing only
// what the current layout uses. Returns its width.
float KeyboardApp::drawPanel() {
    static const char* const kNotes[] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    static const char* const kLayouts[] = {"Piano", "Tiled", "Custom"};
    static const char* const kTileColors[] = {"Off", "Note", "Octave"};
    static const char* const kDrags[] = {"Gliss", "Fixed"};
    static const char* const kHorizontal[] = {"Off", "Pitch Bend"};
    static const char* const kVertical[] = {"Off", "Controller", "Pressure", "Pitch Bend"};
    static const char* const kScopes[] = {"Per note", "Channel"};
    static const char* const kPressureScopes[] = {"Poly", "Channel"};

    const ImGuiViewport* vp = ImGui::GetMainViewport();
    const float em = ImGui::GetFontSize();
    const float width = 22 * em;
    ImGui::SetNextWindowPos({vp->Pos.x + vp->Size.x - width, vp->Pos.y + barHeight_});
    ImGui::SetNextWindowSize({width, vp->Size.y - barHeight_});
    bool open = true;
    ImGui::PushFont(uiFont_, 0.0f);   // its title too
    ImGui::Begin("Settings", &open,
                 ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse |
                     ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus);
    if (!open) setPanes(false, prefs_.monitorOpen);
    // Each section a box with its title in the accent (decisions.md, "Look
    // and feel"), collapsible; its items leave room for their labels.
    auto section = [&](const char* title) {
        const bool shown = ui::beginSection(title, ui::colour::kAccent, true);
        ImGui::PushItemWidth(-9 * em);
        return shown;
    };
    auto endSection = [] {
        ImGui::PopItemWidth();
        ui::endSection();
    };

    auto& t = settings_.tuning;
    auto& l = settings_.layout;
    auto& p = settings_.play;
    auto& o = settings_.output;

    if (section("Layouts")) drawLayoutsSection();
    endSection();

    // The showing layout's settings: Edit mode only, so nothing changes by
    // accident while playing.
    if (prefs_.editing && section("Tuning")) {
        if (ImGui::InputInt("EDO steps", &t.edo)) t.edo = std::clamp(t.edo, Tuning::kMinEdo, Tuning::kMaxEdo);
        ImGui::Combo("Origin note", &t.originPitchClass, kNotes, 12);
        if (ImGui::InputInt("Origin octave", &t.originOctave)) t.originOctave = std::clamp(t.originOctave, -1, 7);
        ImGui::TextDisabled("Origin: %s%d, %.2f Hz", kNotes[t.originPitchClass], t.originOctave, t.originFrequency());
        // Which piano column a step goes in: the diamond piano's only.
        static const char* const kColumns[] = {"Semitone below", "Nearest semitone"};
        ImGui::BeginDisabled(l.kind != LayoutKind::Piano || t.edo == 12);
        enumCombo("Columns", l.diamondColumns, kColumns, ImGui::CalcItemWidth());
        ImGui::EndDisabled();
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip | ImGuiHoveredFlags_AllowWhenDisabled))
            ImGui::SetTooltip("%s", l.kind != LayoutKind::Piano || t.edo == 12
                                        ? "The diamond piano's only (Piano, any EDO but 12)"
                                        : "Which piano key's column each step goes in:\n"
                                          "Semitone below: the 12-EDO note at or below it (KeyEDO's)\n"
                                          "Nearest semitone: the 12-EDO note nearest it");
    }
    if (prefs_.editing) endSection();

    if (prefs_.editing && section("MIDI")) {
        int group = o.group + 1, channel = o.channel + 1;
        if (ImGui::InputInt("Group", &group)) o.group = std::uint8_t(std::clamp(group, 1, 16) - 1);
        ImGui::BeginDisabled(o.mpe);   // MPE uses them all
        if (ImGui::InputInt("Channel", &channel)) o.channel = std::uint8_t(std::clamp(channel, 1, 16) - 1);
        ImGui::EndDisabled();
        float bend = float(o.bendRange), perNoteBend = float(o.perNoteBendRange);
        if (ImGui::InputFloat("Bend range", &bend, 1, 12, "%.0f st")) o.bendRange = std::clamp(double(bend), 0.0, 96.0);
        if (ImGui::InputFloat("Per-note bend", &perNoteBend, 1, 12, "%.0f st"))
            o.perNoteBendRange = std::clamp(double(perNoteBend), 0.0, 96.0);
        ImGui::Checkbox("MPE", &o.mpe);
        ImGui::SetItemTooltip(
            "Send MPE (MIDI 1.0), for microtones on synths and in hosts that don't take\n"
            "MIDI 2.0: each note has a channel of its own, 2 to 16, bent to its exact\n"
            "pitch, so up to 15 notes sound at once. Turn on MPE in the synth too, with a\n"
            "per-note bend range of 48. Leave this off for MIDI 2.0 receivers\n"
            "(StageHand, Logic Pro), unless the synth there needs MPE.");
        ImGui::BeginDisabled(o.mpe);
        ImGui::Checkbox("Expression as MIDI 1.0", &o.midi1Expression);
        ImGui::SetItemTooltip(
            "Send pitch bend, controllers and pressure as MIDI 1.0 messages, even to\n"
            "a MIDI 2.0 receiver, as KeyEDO did: Logic Pro and other DAWs mishandle\n"
            "MIDI 2.0 bend and controllers. Notes stay MIDI 2.0, with exact pitch.\n"
            "Turn off for receivers that handle MIDI 2.0 fully (StageHand, Umpire),\n"
            "to get 32-bit and per-note expression.");
        ImGui::Checkbox("Per-Note Management", &o.perNoteManagement);
        ImGui::SetItemTooltip("Reset a note's per-note bend and controllers when it's struck again (MIDI 2.0)");
        ImGui::EndDisabled();
        ImGui::TextDisabled("Where notes go: the antenna button.");
    }
    if (prefs_.editing) endSection();

    // The combo inside has the same label: "##kind" gives it its own ID.
    if (prefs_.editing && section("Layout")) {
        enumCombo("Layout##kind", l.kind, kLayouts, ImGui::CalcItemWidth());
        if (l.kind == LayoutKind::Piano) {
            ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
            ImGui::TextWrapped("%s", t.edo == 12 ? "A standard piano." : "Diamonds: each piano key's steps, stacked.");
            ImGui::PopStyleColor();
        }
        if (l.kind == LayoutKind::Tiled) {
            const auto presets = generatorPresets(t.edo);
            if (l.generatorIndex >= int(presets.size())) l.generatorIndex = 0;
            if (ImGui::BeginCombo("Generator", presets[l.generatorIndex].name.c_str())) {
                for (int i = 0; i < int(presets.size()); ++i) {
                    const auto& g = presets[i];
                    if (ImGui::Selectable(g.name.c_str(), i == l.generatorIndex)) l.generatorIndex = i;
                    if (g.octaveColumns)
                        ImGui::SetItemTooltip("each column one note in every octave, two octaves across");
                    else
                        ImGui::SetItemTooltip("right %+d, up-right %+d, up-left %+d steps", g.right, g.upRight, g.upLeft());
                }
                ImGui::EndCombo();
            }
            const auto& g = presets[l.generatorIndex];
            ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
            if (g.octaveColumns)
                ImGui::TextWrapped("Each column one note in every octave; right +2, up-right +1.");
            else
                ImGui::TextWrapped("Steps: right %+d, up-right %+d, up-left %+d", g.right, g.upRight, g.upLeft());
            ImGui::PopStyleColor();
            enumCombo("Tile colour", settings_.tileColor, kTileColors, ImGui::CalcItemWidth());
        }
        // Diamonds or hexagons: Tiled's, and the diamond piano's (the 12-EDO
        // piano keeps its rectangles).
        if (l.kind == LayoutKind::Tiled || (l.kind == LayoutKind::Piano && t.edo != 12)) {
            static const char* const kTileShapes[] = {"Diamonds", "Hexagons"};
            enumCombo("Key shape", l.tileShape, kTileShapes, ImGui::CalcItemWidth());
        }
        if (l.kind == LayoutKind::Custom) {
            ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
            ImGui::TextWrapped("Keys placed one by one, each with its own pitch (EDO, octave, degree "
                               "from the origin note) and note number. The EDO above is for keys added.");
            ImGui::PopStyleColor();
            // Back to the generated layout's keys, or (keys from scratch, or
            // a document from before it was remembered) a choice of which.
            const auto fromName = [&](LayoutKind kind) {
                if (kind == LayoutKind::Piano) return std::string(t.edo == 12 ? "Piano" : "Diamond piano");
                const auto presets = generatorPresets(t.edo);
                return "Tiled (" + presets[l.generatorIndex < int(presets.size()) ? l.generatorIndex : 0].name + ")";
            };
            if (ImGui::Button("Reset keys")) {
                if (l.customFrom) resetKeys(*l.customFrom);
                else ImGui::OpenPopup("resetKeysFrom");
            }
            if (l.customFrom)
                ImGui::SetItemTooltip("Put every key back as converting %s made it, in %d-EDO: its place,\n"
                                      "default size, pitch, number and look. Keys added are removed.\n"
                                      "Undo brings the edits back.", fromName(*l.customFrom).c_str(), t.edo);
            else
                ImGui::SetItemTooltip("Replace the keys with a generated layout's, in %d-EDO, at their\n"
                                      "default sizes. Undo brings the edits back.", t.edo);
            if (ImGui::BeginPopup("resetKeysFrom")) {
                for (const LayoutKind kind : {LayoutKind::Piano, LayoutKind::Tiled}) {
                    if (ImGui::Selectable(fromName(kind).c_str())) resetKeys(kind);
                }
                ImGui::EndPopup();
            }
        } else {
            if (ImGui::Button("Convert to custom")) {
                l.customFrom = l.kind;
                l.customKeys = convertToCustom(*layout_, t, l.kind, settings_.tileColor);
                l.kind = LayoutKind::Custom;
            }
            ImGui::SetItemTooltip("Make this layout's keys editable: each keeps its place, look,\n"
                                  "pitch and note number, so it plays just as it does now");
        }
    }
    if (prefs_.editing) endSection();

    if (editingKeys()) {
        if (section("Keys")) drawKeyInspector();
        endSection();
    }

    if (section("View")) {
        if (ImGui::Button("Reset View")) rebuild(true);
        ImGui::SameLine();
        ImGui::BeginDisabled(settings_.locked);
        if (ImGui::Button("-##zoom")) zoomBy(1 / kZoomStep);
        ImGui::SetItemTooltip("Zoom out (Cmd/Ctrl -)");
        ImGui::SameLine();
        if (ImGui::Button("+##zoom")) zoomBy(kZoomStep);
        ImGui::SetItemTooltip("Zoom in (Cmd/Ctrl =)");
        ImGui::SameLine();
        ImGui::Text("%d%%", int(std::lround(viewport_.zoom * 100)));
        ImGui::EndDisabled();
        ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
        ImGui::TextWrapped("Wheel scrolls, Shift-wheel sideways; Ctrl-wheel or pinch zooms.");
        ImGui::PopStyleColor();
        if (ImGui::Checkbox("Computer keys", &prefs_.showComputerKeys) && !prefsPath_.empty())
            savePreferences(prefsPath_, prefs_);
        ImGui::SetItemTooltip("Show each key's computer key. Shift latches; Ctrl with the mouse\n"
                              "sends expression (Playing) for the notes they hold, latched notes\n"
                              "and those the arpeggiator's Hold keeps");
    }
    endSection();

    if (prefs_.editing && section("Playing")) {
        enumCombo("Drag", p.drag, kDrags, ImGui::CalcItemWidth());
        if (p.drag == DragBehavior::Gliss) {
            ImGui::Checkbox(o.mpe ? "Glide" : "Glide (Pitch 7.25)", &p.glide);
            ImGui::SetItemTooltip("Slide one note's pitch from key to key instead of striking each (MIDI 2.0 or MPE)");
            if (p.glide) {
                // Off at the left, slower to the right. Logarithmic: the quick
                // slides (well under a second an octave) want room.
                const double lo = 0, hi = Slew::kMaxTime;
                ImGui::SliderScalar("Slew", ImGuiDataType_Double, &p.glideTime, &lo, &hi,
                                    p.glideTime == 0 ? "Off" : "%.2f s/octave", ImGuiSliderFlags_Logarithmic);
                ImGui::SetItemTooltip("How long a glide takes to slide an octave between keys, in seconds:\n"
                                      "the further right, the slower. Off: it jumps to each key's pitch.");
            }
        }
        // What a Fixed drag sends, and in either mode, moving the mouse with
        // Ctrl held while notes are held without a pointer: computer keys',
        // latched notes, Hold's (hover expression). A
        // Gliss drag plays from key to key and sends none of it, so in Gliss
        // they're headed as hover expression's alone (ReleaseUMP R2-28).
        const bool gliss = p.drag == DragBehavior::Gliss;
        {
            if (gliss) {
                ImGui::SeparatorText("Ctrl + mouse");
                ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
                ImGui::TextWrapped("A Gliss drag sends none of these: they're what moving the mouse "
                                   "with Ctrl held sends, to notes held by computer keys, latched "
                                   "(Shift or Latch), or kept by the arpeggiator's Hold.");
                ImGui::PopStyleColor();
            }
            enumCombo("Horizontal", p.horizontal, kHorizontal, ImGui::CalcItemWidth());
            ImGui::SetItemTooltip("%s", gliss ? "What moving the mouse with Ctrl held sends, to notes held by\n"
                                                "computer keys, latched, or kept by Hold (a Gliss drag sends\n"
                                                "none of it)"
                                              : "What dragging sends, and moving the mouse with Ctrl held, to\n"
                                                "notes held by computer keys, latched, or kept by Hold");
            enumCombo("Vertical", p.vertical, kVertical, ImGui::CalcItemWidth());
            if (p.vertical == VerticalControl::Controller &&
                ImGui::InputInt("Controller", &p.verticalController))
                p.verticalController = std::clamp(p.verticalController, 0, 127);
            // Each message in use: per note or for the channel.
            const bool bends = p.horizontal == HorizontalControl::PitchBend || p.vertical == VerticalControl::PitchBend;
            const char* const midi1Only = "Channel only while expression is sent as MIDI 1.0 (MIDI section):\n"
                                          "MIDI 1.0 has no per-note form, so the first finger down drives it";
            const bool channelOnly = o.midi1Expression && !o.mpe;
            if (bends) {
                ExpressionScope shown = channelOnly ? ExpressionScope::Channel : p.bendScope;
                ImGui::BeginDisabled(channelOnly);
                if (enumCombo("Bend scope", shown, kScopes, ImGui::CalcItemWidth())) p.bendScope = shown;
                ImGui::EndDisabled();
                ImGui::SetItemTooltip("%s", channelOnly ? midi1Only
                                                              : "Per note: each finger bends only its own note (MIDI 2.0\n"
                                                                "per-note pitch bend, or MPE). Channel: the first finger bends all");
            }
            if (p.vertical == VerticalControl::Controller) {
                ExpressionScope shown = channelOnly ? ExpressionScope::Channel : p.controllerScope;
                ImGui::BeginDisabled(channelOnly);
                if (enumCombo("Controller scope", shown, kScopes, ImGui::CalcItemWidth())) p.controllerScope = shown;
                ImGui::EndDisabled();
                ImGui::SetItemTooltip("%s", channelOnly ? midi1Only
                                                              : "Per note: a registered per-note controller (MIDI 2.0),\n"
                                                                "or a CC on the note's own channel (MPE).\n"
                                                                "Channel: a CC, from the first finger");
            }
            if (p.vertical == VerticalControl::Pressure) {
                enumCombo("Pressure scope", p.pressureScope, kPressureScopes, ImGui::CalcItemWidth());
                ImGui::SetItemTooltip("Poly: each finger's own note (polyphonic key pressure; with MPE,\n"
                                      "its channel's pressure).\n"
                                      "Channel: channel pressure, from the first finger");
            }
        }
        if (gliss) ImGui::Separator();   // the rest is every drag's
        ImGui::Checkbox("Strike velocity", &p.strikeVelocity);
        ImGui::SetItemTooltip("Louder toward the top of a key");
        if (p.strikeVelocity) ui::sliderRow("Minimum", p.strikeVelocityMin, 1, 126, ui::colour::kAccent);
    }
    if (prefs_.editing) endSection();

    if (section("File")) {
        if (ImGui::Button("New")) newDocument();
        ImGui::SameLine();
        if (ImGui::Button("Open...")) showDialog(Dialog::Open);
        ImGui::SameLine();
        if (ImGui::Button("Save")) {
            if (path_.empty()) showDialog(Dialog::SaveAs);
            else save(path_);
        }
        ImGui::SameLine();
        if (ImGui::Button("Save As...")) showDialog(Dialog::SaveAs);
        if (ImGui::Button("Import KeyEDO...")) showDialog(Dialog::Import);
        ImGui::SetItemTooltip("A KeyEDO document, as a new document of one layout");
        ImGui::TextWrapped("%s", path_.empty() ? "Not saved yet." : path_.c_str());
    }
    endSection();

    ImGui::End();
    ImGui::PopFont();
    return width;
}

// --- The performance bar ----------------------------------------------------------------

namespace {

// A value box that, clicked, opens a field to type `value` in (lo..hi).
// Returns true when a value was typed.
bool typedValue(const char* id, const std::string& text, float width, double& value, double lo, double hi) {
    static double typing = 0;   // one field is open at a time
    bool typed = false;
    ImGui::PushID(id);
    if (ui::valueBox("##box", text, width)) {
        typing = value;
        ImGui::OpenPopup("type");
    }
    ImGui::SetItemTooltip("Click to type a value");
    if (ImGui::BeginPopup("type")) {
        if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
        ImGui::SetNextItemWidth(6 * ImGui::GetFontSize());
        if (ImGui::InputDouble("##value", &typing, 0, 0, "%g", ImGuiInputTextFlags_EnterReturnsTrue)) {
            value = std::clamp(typing, lo, hi);
            typed = true;
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
    ImGui::PopID();
    return typed;
}

// A knob in a cell `width` wide, from the cursor: its caption above, `diameter`
// across, and the value box under it. `start` and `steps` as ui::knob's.
// Returns true when it was turned.
struct KnobCell {
    float x, top, width, diameter;
    ImVec4 accent;

    void caption(const char* text) const {
        ImGui::SetCursorPos({x, top});
        ui::caption(text, width, accent);
    }
    bool knob(const char* id, float& value, float start, int steps = 0) const {
        ImGui::SetCursorPos({x + (width - diameter) / 2, top + ImGui::GetTextLineHeightWithSpacing()});
        return ui::knob(id, value, start, diameter, accent, steps);
    }
    void atValue() const {
        ImGui::SetCursorPos({x, top + ImGui::GetTextLineHeightWithSpacing() + diameter + ImGui::GetStyle().ItemSpacing.y});
    }
    float bottom() const {
        return top + ImGui::GetTextLineHeightWithSpacing() + diameter + ImGui::GetStyle().ItemSpacing.y +
               ImGui::GetFrameHeightWithSpacing();
    }
};

// A combo with its caption above it, as the plugins' dropdowns, `width` wide
// from x.
template <typename E, size_t N>
bool captionedCombo(const char* caption, const char* id, E& value, const char* const (&names)[N], float x, float width,
                    const ImVec4& accent) {
    ImGui::SetCursorPosX(x);
    ui::caption(caption, width, accent);
    ImGui::SetCursorPosX(x);
    return enumCombo(id, value, names, width);
}

} // namespace

// The performance bar down the left (decisions.md, "Performance bar"): the
// bend and mod wheels, four knobs in two columns, the arpeggiator and the
// scale, each a section in the plugins' look ("Look and feel") that its title
// opens and closes. The same in every layout and in both modes; knobs are
// assigned in Edit mode. Returns its width.
float KeyboardApp::drawBar() {
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    const float em = ImGui::GetFontSize();
    const float width = 20 * em;
    ImGui::SetNextWindowPos({vp->Pos.x, vp->Pos.y + barHeight_});
    ImGui::SetNextWindowSize({width, vp->Size.y - barHeight_});
    bool open = true;
    ImGui::PushFont(uiFont_, 0.0f);   // its title too
    ImGui::Begin("Performance", &open,
                 ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse |
                     ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus);
    if (!open) setBarOpen(false);
    const ImVec4& steel = ui::colour::kSteel;
    const float gap = ImGui::GetStyle().ItemSpacing.x;

    // Bend and mod wheel side by side, each centred in its half: caption,
    // slider, value.
    if (barSection("Wheels", steel, prefs_.wheelsOpen)) {
        const float left = ImGui::GetCursorPosX();
        const float column = (ImGui::GetContentRegionAvail().x - gap) / 2;
        const ImVec2 size{1.9f * em, 7.5f * em};
        const float top = ImGui::GetCursorPosY();
        const float sliderTop = top + ImGui::GetTextLineHeightWithSpacing();
        const float valueTop = sliderTop + size.y + ImGui::GetStyle().ItemSpacing.y;
        ImGui::SetCursorPos({left, top});
        ui::caption("Bend", column, steel);
        ImGui::SetCursorPos({left + column + gap, top});
        ui::caption("Mod", column, steel);

        ImGui::SetCursorPos({left + (column - size.x) / 2, sliderTop});
        float bend = float(controls_.bend());
        if (ui::slider("##bend", bend, -1, 1, 0, size, steel, true)) controls_.setBend(bend);
        ImGui::SetItemTooltip("Pitch bend, over the bend range (%g semitones); springs back", settings_.output.bendRange);
        ImGui::SetCursorPos({left + column + gap + (column - size.x) / 2, sliderTop});
        float wheel = float(controls_.wheel());
        if (ui::slider("##wheel", wheel, 0, 1, 0, size, steel)) controls_.setWheel(wheel);
        ImGui::SetItemTooltip("Mod wheel (CC 1)");

        char text[32];
        std::snprintf(text, sizeof text, "%+.2f st", bend * settings_.output.bendRange);
        ImGui::SetCursorPos({left, valueTop});
        ui::valueBox("##bendValue", text, column);
        ImGui::SetCursorPos({left + column + gap, valueTop});
        double mod = std::lround(wheel * 127);
        if (typedValue("wheelValue", std::to_string(int(mod)), column, mod, 0, 127)) controls_.setWheel(mod / 127);
    }
    ui::endSection();

    // The knobs, two by two: a click on a name assigns it, in Edit mode.
    if (barSection("Knobs", steel, prefs_.knobsOpen)) {
        const float left = ImGui::GetCursorPosX();
        const float column = (ImGui::GetContentRegionAvail().x - gap) / 2;
        const float diameter = std::min(column, 3.5f * em);
        for (int row = 0; row < kKnobCount / 2; ++row) {
            const float rowTop = ImGui::GetCursorPosY();
            float rowBottom = rowTop;
            for (int col = 0; col < 2; ++col) {
                const int i = row * 2 + col;
                const KnobAssignment& k = controls_.knobs()[i];
                const KnobCell cell{left + col * (column + gap), rowTop, column, diameter, steel};
                ImGui::PushID(i);
                const std::string name = knobName(k);
                if (prefs_.editing) {
                    // The name is a button that opens the assignment.
                    ImGui::SetCursorPos({cell.x, rowTop});
                    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4{0, 0, 0, 0});
                    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(ImGui::GetColorU32(steel)));
                    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, {0, 0});
                    ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 0.0f);
                    if (ImGui::Button(name.c_str(), {column, 0})) ImGui::OpenPopup("assign");
                    ImGui::PopStyleVar(2);
                    ImGui::PopStyleColor(2);
                    ImGui::SetItemTooltip("Click to choose what this knob sends");
                } else {
                    cell.caption(name.c_str());
                }
                float value = float(controls_.knob(i));
                if (cell.knob("##knob", value, float(knobStart(k)))) controls_.setKnob(i, value);
                // A right-click assigns it, in either mode: it can't happen by
                // accident while playing.
                if (ImGui::IsItemClicked(ImGuiMouseButton_Right)) ImGui::OpenPopup("assign");
                const std::string what = k.pressure ? "channel pressure" : "CC " + std::to_string(k.controller);
                ImGui::SetItemTooltip("%s: %s\nDrag up or down (Ctrl or Cmd: finer); double-click: back to %d\n"
                                      "Right-click: choose what it sends",
                                      name.c_str(), what.c_str(), int(std::lround(knobStart(k) * 127)));
                drawKnobAssignment(i);
                cell.atValue();
                double n = std::lround(value * 127);
                if (typedValue("value", std::to_string(int(n)), column, n, 0, 127)) controls_.setKnob(i, n / 127);
                rowBottom = std::max(rowBottom, cell.bottom());
                ImGui::PopID();
            }
            ImGui::SetCursorPos({left, rowBottom});
        }
        ImGui::Dummy({0, 0});
    }
    ui::endSection();

    drawArpeggiator();
    drawScale();
    ImGui::End();
    ImGui::PopFont();
    return width;
}

bool KeyboardApp::barSection(const char* title, const ImVec4& accent, bool& open) {
    const bool was = open;
    ui::beginSection(title, accent, true, &open);
    if (open != was && !prefsPath_.empty()) savePreferences(prefsPath_, prefs_);
    return open;
}

// What knob `index` sends: a CC or channel pressure, and its label. Saved
// with the document. Opened by a right-click on the knob, or in Edit mode a
// click on its name.
void KeyboardApp::drawKnobAssignment(int index) {
    if (!ImGui::BeginPopup("assign")) return;
    const float em = ImGui::GetFontSize();
    KnobAssignment& k = doc_.knobs[index];
    ImGui::PushItemWidth(12 * em);
    static const char* const kKinds[] = {"Controller (CC)", "Channel pressure"};
    int kind = k.pressure ? 1 : 0;
    if (ImGui::Combo("Sends", &kind, kKinds, 2)) k.pressure = kind == 1;
    if (!k.pressure && ImGui::InputInt("CC", &k.controller)) k.controller = std::clamp(k.controller, 0, 127);
    char label[64];
    std::snprintf(label, sizeof label, "%s", k.label.c_str());
    if (ImGui::InputTextWithHint("Label", knobName({.pressure = k.pressure, .controller = k.controller}).c_str(), label,
                                 sizeof label))
        k.label = label;
    ImGui::PopItemWidth();
    if (ImGui::Button("Default")) k = defaultKnobs()[index];
    ImGui::SetItemTooltip("Back to %s", knobName(defaultKnobs()[index]).c_str());
    ImGui::EndPopup();
}

// The arpeggiator's settings, in Play mode too: pattern, division and tempo
// are changed while playing (decisions.md, "Arpeggiator"). A section in a
// pressed key's pink: on, hold and latched only, two dropdowns, knobs for tempo, gate and
// octaves, swing and slop, and the velocity.
void KeyboardApp::drawArpeggiator() {
    static const char* const kPatterns[] = {"Up", "Down", "Up-Down", "Down-Up", "As Played", "Random"};
    static const char* const kDivisions[] = {"1/1", "1/2", "1/4", "1/8", "1/16", "1/32",
                                             "1/2T", "1/4T", "1/8T", "1/16T"};
    static const char* const kVelocities[] = {"As played", "Fixed", "Random"};
    const ImVec4& pink = ui::colour::kPink;
    const float em = ImGui::GetFontSize();
    const float gap = ImGui::GetStyle().ItemSpacing.x;
    ArpConfig& a = settings_.arp;
    if (!barSection("Arpeggiator", pink, prefs_.arpOpen)) return ui::endSection();
    ImGui::PushStyleColor(ImGuiCol_CheckMark, pink);
    const float left = ImGui::GetCursorPosX();
    const float half = (ImGui::GetContentRegionAvail().x - gap) / 2;

    // On, Hold and Clear, three across.
    const float col = (ImGui::GetContentRegionAvail().x - 2 * gap) / 3;
    ImGui::Checkbox("On##arp", &a.enabled);
    ImGui::SetItemTooltip("Step through the notes held, one at a time (also the toolbar button)");
    ImGui::SameLine(left + col + gap);
    ImGui::Checkbox("Hold", &a.hold);
    ImGui::SetItemTooltip("Released notes keep playing, and new ones add to them, kept while it's off.\n"
                          "Click one again to let it go. Clear, All Notes Off or Escape clears them;\n"
                          "so does turning Hold off");
    ImGui::SameLine(left + 2 * (col + gap));
    // Clear lets go of what's latched (Shift, or the toolbar's Latch) too:
    // the latches let go first, so Hold keeps them, then it all goes.
    ImGui::BeginDisabled(arp_.heldNotes().empty() && !performer_.hasLatched() && parked_.empty());
    if (ImGui::Button("Clear##arp", {col, 0})) {
        performer_.releaseAllLatched();
        arp_.stop();
        parked_.clear();
    }
    ImGui::EndDisabled();
    ImGui::SetItemTooltip("Let go of the notes Hold keeps, those latched, and those set aside while it's off");
    ImGui::Checkbox("Latched notes only", &a.latchedOnly);
    ImGui::SetItemTooltip("Step through latched notes only (Shift, or the toolbar's Latch), and those Hold\n"
                          "already keeps; play others over them as usual");
    if (ImGui::Checkbox("Space starts and stops", &prefs_.spaceStopsArp)) {
        // From the next time it's turned on; it plays on now, and a stopped
        // one starts when the box is cleared, as nothing else could start it.
        arp_.setStartsStopped(prefs_.spaceStopsArp);
        if (!prefs_.spaceStopsArp) arp_.setStopped(false);
        if (!prefsPath_.empty()) savePreferences(prefsPath_, prefs_);
    }
    ImGui::SetItemTooltip("Turned on, the arpeggiator waits for Space. Space stops the steps, keeping the notes;\n"
                          "Space again starts the pattern from its first step. Following MIDI clock, Space and\n"
                          "the sender's Start and Stop take turns");

    const float combosTop = ImGui::GetCursorPosY();
    captionedCombo("Pattern", "##pattern", a.pattern, kPatterns, left, half, pink);
    ImGui::SetCursorPosY(combosTop);
    captionedCombo("Division", "##division", a.division, kDivisions, left + half + gap, half, pink);
    ImGui::SetItemTooltip("A step's length; T: triplets");

    // Sync: the Tempo knob's time, or MIDI clock from another app or device
    // (decisions.md, "Following MIDI clock"), and where that comes from.
    static const char* const kSyncs[] = {"Internal", "MIDI Clock"};
    captionedCombo("Sync", "##sync", a.sync, kSyncs, left, half, pink);
    ImGui::SetItemTooltip("Internal: the Tempo knob. MIDI Clock: steps on another app's or device's clock\n"
                          "(StageHand, a DAW, a drum machine), from its Start to its Stop");
    if (a.sync == ArpSync::MidiClock) {
        // Its own row, the whole width: source names run long.
        ImGui::SetCursorPosX(left);
        ui::caption("Clock from", 2 * half + gap, pink);
        ImGui::SetCursorPosX(left);
        ImGui::SetNextItemWidth(2 * half + gap);
        const std::string shown = prefs_.clockSource.empty() ? std::string("Clock In port") : prefs_.clockSource;
        if (ImGui::BeginCombo("##clockfrom", shown.c_str())) {
            if (ImGui::Selectable("Clock In port", prefs_.clockSource.empty())) prefs_.clockSource.clear();
            ImGui::SetItemTooltip("Only what apps send to \"%s\"", ClockInput::kPortName);
            for (const std::string& name : clockIn_.sources())
                if (ImGui::Selectable(name.c_str(), name == prefs_.clockSource)) prefs_.clockSource = name;
            ImGui::EndCombo();
        }
        ImGui::SetItemTooltip("A source to listen to (\"StageHand Clock\", a DAW's port, a device), as well as\n"
                              "\"%s\", which apps can send clock to.%s",
                              ClockInput::kPortName,
                              !prefs_.clockSource.empty() && !clockIn_.sourceConnected() ? "\nNot there now: listened to when it appears" : "");
    }

    // Tempo (1 to 999 bpm, turning evenly through the ratios), gate and
    // octaves, three across.
    const float third = (ImGui::GetContentRegionAvail().x - 2 * gap) / 3;
    const float diameter = std::min(third, 3.0f * em);
    const float knobsTop = ImGui::GetCursorPosY() + ImGui::GetStyle().ItemSpacing.y;
    char text[32];
    {
        const KnobCell cell{left, knobsTop, third, diameter, pink};
        if (a.sync == ArpSync::MidiClock) {
            // The clock's, measured: the knob shows it, greyed, and can't be
            // turned or typed.
            const std::optional<double> clock = arp_.clockBpm();
            float t = float(std::log(clock.value_or(a.bpm)) / std::log(999.0));
            ImGui::BeginDisabled();
            cell.caption("Tempo");
            cell.knob("##tempo", t, float(std::log(120.0) / std::log(999.0)));
            ImGui::EndDisabled();   // the tooltip's text not greyed
            ImGui::SetItemTooltip(clock ? "The MIDI clock's tempo" : "No MIDI clock coming in");
            ImGui::BeginDisabled();
            cell.atValue();
            if (clock) std::snprintf(text, sizeof text, "%.1f", *clock);
            else std::snprintf(text, sizeof text, "%s", arp_.waitingForClock() ? "waiting" : "no clock");
            ui::caption(text, third, pink);
            ImGui::EndDisabled();
        } else {
            cell.caption("Tempo");
            float t = float(std::log(a.bpm) / std::log(999.0));
            if (cell.knob("##tempo", t, float(std::log(120.0) / std::log(999.0))))
                a.bpm = std::round(std::pow(999.0, double(t)) * 10) / 10;
            ImGui::SetItemTooltip("Beats per minute (Ctrl or Cmd: finer); double-click: 120");
            cell.atValue();
            std::snprintf(text, sizeof text, "%g", a.bpm);
            typedValue("tempo", text, third, a.bpm, 1, 999);
        }
    }
    {
        const KnobCell cell{left + third + gap, knobsTop, third, diameter, pink};
        cell.caption("Gate");
        float g = float((a.gate - 0.01) / 0.99);
        if (cell.knob("##gate", g, float((0.5 - 0.01) / 0.99), 100)) a.gate = 0.01 + 0.99 * double(g);
        ImGui::SetItemTooltip("How much of its step each note sounds");
        cell.atValue();
        double percent = std::lround(a.gate * 100);
        std::snprintf(text, sizeof text, "%d%%", int(percent));
        if (typedValue("gate", text, third, percent, 1, 100)) a.gate = percent / 100;
    }
    {
        const KnobCell cell{left + 2 * (third + gap), knobsTop, third, diameter, pink};
        cell.caption("Octaves");
        float o = float(a.octaves - 1) / 3;
        if (cell.knob("##octaves", o, 0, 4)) a.octaves = 1 + int(std::lround(o * 3));
        ImGui::SetItemTooltip("The pattern, then again an octave higher for each octave more");
        cell.atValue();
        double octaves = a.octaves;
        if (typedValue("octaves", std::to_string(a.octaves), third, octaves, 1, 4)) a.octaves = int(octaves);
        ImGui::SetCursorPos({left, cell.bottom()});
    }

    // Swing and slop, the same size, two across.
    const float feelTop = ImGui::GetCursorPosY();
    {
        const KnobCell cell{left, feelTop, half, diameter, pink};
        cell.caption("Swing");
        float w = float((a.swing - 0.5) / 0.25);
        if (cell.knob("##swing", w, 0, 26)) a.swing = 0.5 + 0.25 * double(w);
        ImGui::SetItemTooltip("Every second step late: how much of a pair the first takes.\n"
                              "50%%: straight; 67%%: a triplet feel; double-click: 50%%");
        cell.atValue();
        double percent = std::lround(a.swing * 100);
        std::snprintf(text, sizeof text, "%d%%", int(percent));
        if (typedValue("swing", text, half, percent, 50, 75)) a.swing = percent / 100;
    }
    {
        const KnobCell cell{left + half + gap, feelTop, half, diameter, pink};
        cell.caption("Slop");
        float t = float(a.slop / 50);
        if (cell.knob("##slop", t, 0, 51)) a.slop = std::round(50 * double(t));
        ImGui::SetItemTooltip("Each step early or late at random, by up to this much\n"
                              "(never more than a quarter of a step); double-click: none");
        cell.atValue();
        std::snprintf(text, sizeof text, "%g ms", a.slop);
        typedValue("slop", text, half, a.slop, 0, 50);
        ImGui::SetCursorPos({left, cell.bottom()});
    }

    // The velocity, and a knob for the fixed one beside it.
    const float velocityTop = ImGui::GetCursorPosY();
    captionedCombo("Velocity", "##velocity", a.velocity, kVelocities, left, half, pink);
    float bottom = ImGui::GetCursorPosY();
    if (a.velocity == ArpVelocity::Fixed) {
        const KnobCell cell{left + half + gap, velocityTop, half, std::min(half, 2.4f * em), pink};
        cell.caption("Fixed");
        float v = float(a.fixedVelocity - 1) / 126;
        if (cell.knob("##fixed", v, float(64 - 1) / 126, 127)) a.fixedVelocity = 1 + int(std::lround(v * 126));
        ImGui::SetItemTooltip("The velocity every step plays at");
        cell.atValue();
        double fixed = a.fixedVelocity;
        if (typedValue("fixed", std::to_string(a.fixedVelocity), half, fixed, 1, 127)) a.fixedVelocity = int(fixed);
        bottom = std::max(bottom, cell.bottom());
    }
    ImGui::SetCursorPosY(bottom);
    ImGui::Dummy({0, 0});
    ImGui::PopStyleColor();
    ui::endSection();
}

// The MIDI monitor, under the keyboard, from `x`. Returns its height.
float KeyboardApp::drawMonitor(float x, float width) {
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos({vp->Pos.x + x, vp->Pos.y + vp->Size.y - kMonitorHeight});
    ImGui::SetNextWindowSize({width, kMonitorHeight});
    bool open = true;
    ImGui::Begin("MIDI Monitor", &open,
                 ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse |
                     ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus);
    if (!open) setPanes(prefs_.panelOpen, false);
    if (ImGui::SmallButton("Clear")) monitor_.clear();
    ImGui::SameLine();
    ImGui::Checkbox("Follow", &monitorFollow_);
    ImGui::BeginChild("lines", {0, 0}, ImGuiChildFlags_Borders);
    ImGui::PushFont(monoFont_, 0.0f);
    ImGuiListClipper clipper;
    clipper.Begin(int(monitor_.size()));
    while (clipper.Step())
        for (int i = clipper.DisplayStart; i < clipper.DisplayEnd; ++i)
            ImGui::TextUnformatted(monitor_[i].c_str());
    if (monitorFollow_) ImGui::SetScrollHereY(1.0f);
    ImGui::PopFont();
    ImGui::EndChild();
    ImGui::End();
    return kMonitorHeight;
}

// The scale shown on the keys (decisions.md, "Scale highlight"): a scale
// ("None": no highlight) on the origin note, and how it maps into the EDO, as
// NoteGran Chords'. Only the piano (rectangles or diamonds) shows it, for now;
// elsewhere it's disabled.
void KeyboardApp::drawScale() {
    static const char* const kMaps[] = {"By fifths", "Nearest"};
    const ImVec4& teal = ui::colour::kTeal;
    const float gap = ImGui::GetStyle().ItemSpacing.x;
    ScaleChoice& c = doc_.scale;
    const bool shown = settings_.layout.kind == LayoutKind::Piano;
    if (!barSection("Scale", teal, prefs_.scaleOpen)) return ui::endSection();
    const float left = ImGui::GetCursorPosX();
    const float whole = ImGui::GetContentRegionAvail().x;
    const float half = (whole - gap) / 2;
    ImGui::BeginDisabled(!shown);

    ImGui::SetNextItemWidth(whole);
    // Named with its key, the origin note: "A Dorian".
    const char* key = pitchClassName(settings_.tuning.originPitchClass);
    const std::string named = c.scale.empty() ? "None" : std::string(key) + " " + c.scale;
    // Tall enough for None and every scale (30), unscrolled where the screen allows.
    {
        const float rows = float(familiarScales().size() + 1);
        const float tall = rows * ImGui::GetTextLineHeightWithSpacing() + 2 * ImGui::GetStyle().WindowPadding.y;
        ImGui::SetNextWindowSizeConstraints({0, 0}, {FLT_MAX, tall});
    }
    if (ImGui::BeginCombo("##scale", named.c_str())) {
        if (ImGui::Selectable("None", c.scale.empty())) c.scale.clear();
        for (const FamiliarScale& s : familiarScales()) {
            const bool chosen = c.scale == s.name;
            if (ImGui::Selectable(s.name, chosen)) c.scale = s.name;
            if (chosen) ImGui::SetItemDefaultFocus();
        }
        ImGui::EndCombo();
    }
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip | ImGuiHoveredFlags_AllowWhenDisabled))
        ImGui::SetTooltip("%s", shown ? ("Tint the keys in this scale, its key (the origin note, " + std::string(key) +
                                         ") stronger").c_str()
                                      : "Shown on the Piano layout only");

    // At 12-EDO both maps give the familiar scale.
    ImGui::BeginDisabled(settings_.tuning.edo == 12);
    captionedCombo("Map", "##scaleMap", c.map, kMaps, left, half, teal);
    ImGui::EndDisabled();
    if (shown && ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip | ImGuiHoveredFlags_AllowWhenDisabled))
        ImGui::SetTooltip(settings_.tuning.edo == 12 ? "At 12-EDO both maps give the familiar scale"
                                                     : "How the scale's notes find steps of the EDO:\n"
                                                       "By fifths: stacked fifths of the EDO's own fifth\n"
                                                       "Nearest: the step nearest each 12-EDO note");
    ImGui::EndDisabled();
    ui::endSection();
}

} // namespace kedo::app
