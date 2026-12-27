#pragma once

#include <condition_variable>
#include <deque>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <thread>
#include <vector>

#include <SDL3/SDL.h>

#include "ClockInput.h"
#include "MidiTargets.h"
#include "uw/imgui/HelpPanel.h"
#include "kedo/Arpeggiator.h"
#include "kedo/Controls.h"
#include "kedo/Document.h"
#include "kedo/ScrollAxis.h"
#include "kedo/Preferences.h"
#include "kedo/KeyStyle.h"
#include "kedo/Layout.h"
#include "kedo/Performer.h"
#include "kedo/Slew.h"
#include "kedo/Viewport.h"

struct ImDrawList;
struct ImFont;
struct ImVec4;

// The app's one window: a settings bar, the keyboard, and a MIDI monitor.
// This file and its .cpp are the only code that knows SDL and ImGui; the
// keyboard itself is kedo::core, and where it plays is MidiTargets.
namespace kedo::app {

class KeyboardApp {
public:
    // How to start: from the command line (main.cpp). `path` is the .kedo
    // bundle `document` was loaded from, if any (a KeyEDO file is imported:
    // no path).
    struct Start {
        Document    document;
        std::string path;
        bool        publish = false;   // --publish: on for this run, whatever the preference
        bool        ownPreferences = false;   // --snapshot: the defaults, the person's left alone
        bool        restore = false;   // no document or settings given: the last session, as the app quit
    };

    // `monoFont`: the MIDI monitor's font. `brandFont`: the toolbar's
    // wordmark (Karla). `uiFont`: the performance bar's and Settings'
    // (DejaVu Sans, as the plugins').
    KeyboardApp(SDL_Window* window, ImFont* monoFont, ImFont* brandFont, ImFont* uiFont, const Start& start);
    ~KeyboardApp();

    KeyboardApp(const KeyboardApp&) = delete;
    KeyboardApp& operator=(const KeyboardApp&) = delete;

    // These three take the play lock, which the arpeggiator's thread also
    // takes (decisions.md, "Arpeggiator").
    // Called for every SDL event, after ImGui has seen it.
    void handleEvent(const SDL_Event& e);

    // Sends what the keyboard played. Called after each batch of events, before
    // drawing, so a note doesn't wait for the frame.
    void flush();

    // Builds the frame's ImGui windows and keyboard drawing.
    void frame();

    // True while something is moving (a pointer is down, a key is dragged, an
    // audition is to end), so the loop keeps drawing at the display's rate
    // instead of waiting for events.
    // The arpeggiator playing counts, so the key it's on is drawn.
    bool animating() const;

    // About KeyboardEDO: the name, the version (with its commit, off a
    // release's tag) and the links, in a window of the app's own. A click on
    // the toolbar's wordmark opens it, and on the Mac the app menu's About.
    void openAbout();

private:
    enum class Dialog { Open, Import, SaveAs };

    void rebuild(bool resetView);
    // Keeping the view across new keys (another layout, EDO or key shape):
    // the pitch of the key nearest the view's centre, and where it was.
    struct ViewAnchor {
        double pitch;
        Point  screen;   // its centre on screen
        Point  place;    // the view's centre, as a fraction of the layout's bounds
    };
    std::optional<ViewAnchor> viewAnchor() const;
    bool restoreView(const ViewAnchor& anchor);
    bool anchorView_ = false;   // the next keys change keeps the view by pitch (Reset keys)
    // Releases what's held and stops the arpeggiator, Hold or not.
    void releaseAll();
    // The arpeggiator's thread: steps it on time, and sends what it plays.
    void arpLoop();
    void applySettings();
    // The document's layouts: the one showing is settings_ while it shows.
    void storeLayout() { doc_.layout() = settings_; }
    Document documentNow() const;
    void selectLayout(int index);
    void addLayout(LayoutSetup layout);   // after the current one, and shows it
    void removeLayout();
    void moveLayout(int by);
    void setEditing(bool on);
    void drawLayoutMenu(float width);
    void drawLayoutsSection();

    // The custom layout editor: Edit mode on a custom layout (decisions.md,
    // "Custom layout"). A click selects keys instead of playing them.
    bool editingKeys() const { return prefs_.editing && settings_.layout.kind == LayoutKind::Custom; }
    std::vector<CustomKey>& keys() { return settings_.layout.customKeys; }
    void resetEditor();
    void editPress(Point screen, bool shift, bool doubleClick);
    void editDrag(Point screen);
    void lassoTo(Point screen);   // the lasso's far corner: selects what it touches
    bool editKey(const SDL_KeyboardEvent& key);   // true if it was the editor's
    void pushUndo();
    void undo();
    void redo();
    KeyShape editShape() const;             // the shape new keys and the grid follow
    Point gridStep(KeyShape shape) const;   // across and up
    Point snapped(Point p, KeyShape shape) const;
    void addKeyAt(Point at);
    void deleteSelected();
    void resetKeys(LayoutKind from);
    void duplicateSelected();
    void nudge(double dx, double dy);
    void pitchChanged(int index);   // re-suggest the number
    void audition(int index);
    void drawKeyInspector();
    void open(const std::string& path);
    void newDocument();
    bool save(const std::string& path);
    // The last session: saved on quit, opened again on a plain launch.
    void saveSession();
    void restoreSession();
    void restoreHeldNotes();
    std::vector<Document::HeldNote> heldNow() const;
    // Held notes carried over a change that would release them: taken
    // (latched notes let go) before it, given back to the keys after it.
    struct HeldCarry {
        std::vector<Document::HeldNote> held;   // parked_ among them
        std::map<int, Note> notes;   // the old keys' notes, by Note::id
        LayoutKind kind = LayoutKind::Tiled;
        bool arpOn = false;          // latched notes went through the arpeggiator
    };
    bool isParked(int id) const;
    HeldCarry takeHeld();
    void giveBackHeld(const HeldCarry& carry);
    std::map<int, Note> playableNotes() const;
    void showDialog(Dialog dialog);
    void takeDialogResults();
    void updateTitle();
    void setPublish(bool on);
    PlayConfig playConfig() const;
    int  tiledRowsFor(double height) const;
    void drawToolbar();
    void openHelp();   // help/help.md beside the app, in a window of the app's own
    void drawBrand(float height, float rowY);   // the logo and wordmark, the toolbar's start
    void drawRoutingMenu();
    float drawPanel();                 // returns its width
    float drawBar();                   // the performance bar; returns its width
    // A section of the performance bar, opened and closed by its title, and
    // remembered in the preferences.
    bool barSection(const char* title, const ImVec4& accent, bool& open);
    void drawArpeggiator();
    void drawScale();
    void drawKnobAssignment(int index);
    float drawMonitor(float x, float width);   // returns its height
    void setPanes(bool panel, bool monitor);
    void setBarOpen(bool open);
    void drawKeyboard(ImDrawList* list);

    bool inKeyboard(Point p) const { return viewport_.screen.contains(p); }
    // Where a pointer's drag plays, in layout units: a Gliss drag stops at
    // the keyboard's edges, so keys hidden under the bars don't sound.
    Point dragPoint(Point screen) const;
    Modifiers modifiers() const;
    bool computerKey(const SDL_KeyboardEvent& key);   // true if it was used
    std::string computerKeyLabel(int code) const;
    void zoomBy(double factor);

    SDL_Window* window_;
    ImFont* monoFont_;
    ImFont* brandFont_;
    ImFont* uiFont_;
    SDL_Texture* logo_ = nullptr;   // the Unlikelyware logo; null if it didn't load
    bool logoTried_ = false;
    float logoAspect_ = 1.0f;       // its width over its height
    Document doc_;            // the document; its current layout is settings_ while it shows
    Document saved_;          // as last opened or saved, for the title's "edited"
    LayoutSetup settings_;    // the layout showing, as the controls set it
    LayoutSetup applied_;     // what the keyboard and outputs were last set from
    std::string appliedDestination_;
    GroupSpan appliedSpan_;   // the published function block's groups
    std::string path_;        // the document's .kedo bundle; empty until saved
    Preferences prefs_;       // app-level, remembered (publishing)
    std::string prefsPath_;   // in SDL's per-user preferences folder; empty if none
    std::string sessionPath_; // the document as the app last quit, beside prefsPath_
    std::vector<Document::HeldNote> restoreHeld_;   // the session's, until the keys are built
    // Latched through the arpeggiator when it was turned off: silent, kept
    // to latch into it again when it's turned on (decisions.md, "Held notes
    // across changes"). Clear, All Notes Off and Escape empty it.
    std::vector<Document::HeldNote> parked_;
    // Between the Performer and the Slew: a parked note struck while the
    // arpeggiator is off is played, and no longer parked.
    struct Unpark final : NoteSink {
        NoteSink& out;
        std::vector<Document::HeldNote>& parked;
        Unpark(NoteSink& o, std::vector<Document::HeldNote>& p) : out(o), parked(p) {}
        void noteOn(const Note& note, std::uint16_t velocity) override {
            std::erase_if(parked, [&](const Document::HeldNote& h) { return h.id == note.id; });
            out.noteOn(note, velocity);
        }
        void noteOff(int id) override { out.noteOff(id); }
        void letGo(int id) override { out.letGo(id); }
        void latched(int id, bool on) override { out.latched(id, on); }
        void glide(int id, double pitch) override { out.glide(id, pitch); }
        void pitchBend(std::optional<int> id, double v) override { out.pitchBend(id, v); }
        void controller(std::optional<int> id, int n, double v) override { out.controller(id, n, v); }
        void pressure(std::optional<int> id, double v) override { out.pressure(id, v); }
    };

    std::unique_ptr<Layout> layout_;
    std::map<int, Key> computerKeys_;   // the layout's, by computer key
    std::set<int> heldKeys_;            // computer keys down, playing
    bool assigning_ = false;            // the inspector's Assign: the next key pressed
    MidiTargets targets_;     // before arp_ and performer_, which play into it
    Arpeggiator arp_;         // between the Performer and the outputs
    Slew slew_;               // between the Performer and the arpeggiator: glides slide
    Unpark unpark_;           // between the Performer and the Slew
    Performer performer_;
    PerformanceControls controls_;   // the performance bar's: channel-wide, past the arpeggiator
    // The arpeggiator steps on a thread of its own, as the frame loop waits
    // for vsync. The lock guards everything both threads touch: the
    // Performer, arpeggiator, outputs and monitor (recursive: frame() flushes).
    mutable std::recursive_mutex playLock_;
    std::condition_variable_any arpWake_;
    bool quitting_ = false;
    // MIDI clock for the arpeggiator, opened once a layout follows it; it
    // wakes the arpeggiator's thread, so it's made after arpWake_.
    ClockInput clockIn_{[this] { arpWake_.notify_all(); }};
    std::thread arpThread_;
    Viewport viewport_;
    int originFrames_ = 0;    // frames left to keep Tiled's bottom row in view (frame())

    // Pointer ids for the Performer: 0 is the mouse, fingers count from 1.
    std::map<SDL_FingerID, int> pointers_;
    int nextPointer_ = 1;
    bool mouseDown_ = false;
    Point mouseAt_;           // where the mouse last moved, in the window (hover expression)

    // File dialogs answer on SDL's terms (maybe another thread): queued here
    // and taken in frame().
    std::mutex dialogLock_;
    std::vector<std::pair<Dialog, std::string>> dialogResults_;
    std::string status_;      // the last file error, shown in the bar
    uw::help::HelpPanel help_;   // openHelp()'s window, drawn by frame()
    uw::help::HelpPanel about_;  // openAbout()'s, drawn by frame() too

    // The editor's state. Undo keeps the keys and the selection.
    struct EditState {
        std::vector<CustomKey> keys;
        std::set<int> selected;
        bool operator==(const EditState&) const = default;
    };
    void pushUndo(EditState state);
    std::set<int> selected_;          // indices into keys()
    bool dragging_ = false;
    bool dragMoved_ = false;
    Point dragFrom_;                  // where the drag began, in layout units
    int dragAnchor_ = -1;             // the key grabbed: it snaps, the others follow
    std::vector<Point> dragOrigins_;  // the selected keys' centres when it began
    bool lassoing_ = false;           // a drag from empty space: a rectangle selects
    Point lassoFrom_, lassoTo_;       // its corners, in layout units
    std::set<int> lassoBase_;         // the selection it adds to (Shift), else none
    ScrollAxis scrollAxis_;           // a trackpad gesture's axis
    bool shiftDown_ = false;          // from Shift's own key events, beside SDL's modifier state
    bool snap_ = true;
    bool halfGrid_ = false;           // snap to half the grid step
    std::vector<EditState> undo_, redo_;
    std::optional<int> auditionId_;   // the note an inspector change is sounding
    Uint64 auditionOff_ = 0;          // when it stops (SDL ticks)

    std::deque<std::string> monitor_;
    bool monitorFollow_ = true;
    float barHeight_ = 0;
};

} // namespace kedo::app
