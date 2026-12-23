#pragma once

// The Mac's "About KeyboardEDO" (the app menu SDL's Cocoa backend makes):
// SDL points it at AppKit's standard About panel, which shows only the
// bundle's plain version. This points it at the app's own About window
// instead (KeyboardApp::openAbout: the version with its commit, and the
// links), as a click on the toolbar's wordmark opens on every platform.
//
// Elsewhere there's no such menu, and onAbout() does nothing.

#include <functional>

namespace kedo::app::mac {

#ifdef __APPLE__
// After SDL_Init (which makes the menu). `open` runs on the main thread, from
// SDL's event pump; an SDL event is pushed after it, so the loop draws.
void onAbout(std::function<void()> open);
#else
inline void onAbout(std::function<void()>) {}
#endif

}   // namespace kedo::app::mac
