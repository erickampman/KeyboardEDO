// Fingers on a Mac's touchscreen, pushed as SDL finger events (MacTouch.h).

#include "MacTouch.h"

#import <AppKit/AppKit.h>
#import <objc/runtime.h>

#include <cstdio>
#include <cstdlib>
#include <initializer_list>

namespace {

// Fingers pushed down and not yet up, by touch identity. NSTouch.h: identities
// are compared with isEqual: (as the dictionary does), not by address, and may
// be used again, so each touch down gets an id of our own.
NSMutableDictionary<id<NSCopying>, NSNumber*>* gDown = [NSMutableDictionary dictionary];
SDL_FingerID gNextFinger = 1;
bool gLog = false;              // KEDO_TOUCH_LOG=1: what arrives, on stderr

const char* phaseName(SDL_EventType type) {
    return type == SDL_EVENT_FINGER_DOWN     ? "down"
           : type == SDL_EVENT_FINGER_UP     ? "up"
           : type == SDL_EVENT_FINGER_MOTION ? "move"
                                             : "cancel";
}

SDL_WindowID gWindow = 0;
NSGestureRecognizer* gRecognizer = nil;   // attach()'s
bool gPrecise = false;          // the last scroll's deltas were precise

void pushFinger(SDL_EventType type, SDL_FingerID finger, float x, float y) {
    SDL_Event e{};
    e.type              = type;
    e.tfinger.timestamp = SDL_GetTicksNS();
    e.tfinger.touchID   = kedo::app::mac::kTouchID;
    e.tfinger.fingerID  = finger;
    e.tfinger.x         = x;
    e.tfinger.y         = y;
    e.tfinger.pressure  = 1.0f;
    e.tfinger.windowID  = gWindow;
    if (gLog)
        std::fprintf(stderr, "%.3f touch %s finger %llu at %.3f %.3f\n", double(e.tfinger.timestamp) / 1e9,
                     phaseName(type), (unsigned long long)finger, x, y);
    SDL_PushEvent(&e);
}

// Every finger still down, cancelled: macOS has taken the touches (a gesture
// of its own) or the app has lost the screen, and no ends will come.
void cancelAll(const char* why) {
    if (gLog)
        std::fprintf(stderr, "%.3f touch %s: %lu down cancelled\n", double(SDL_GetTicksNS()) / 1e9, why,
                     (unsigned long)gDown.count);
    for (NSNumber* f in gDown.allValues) pushFinger(SDL_EVENT_FINGER_CANCELED, f.unsignedLongLongValue, 0, 0);
    [gDown removeAllObjects];
}

}   // namespace

@interface KedoTouchRecognizer : NSGestureRecognizer
@end

@implementation KedoTouchRecognizer

- (void)push:(NSEvent*)event phase:(NSTouchPhase)phase type:(SDL_EventType)type {
    NSView* view = self.view;
    const NSSize size = view.bounds.size;
    if (size.width <= 0 || size.height <= 0) return;
    for (NSTouch* touch in [event touchesMatchingPhase:phase inView:view]) {
        if (touch.type != NSTouchTypeDirect) continue;
        const id<NSCopying> identity = touch.identity;
        NSNumber* known = gDown[identity];
        if (type == SDL_EVENT_FINGER_DOWN) {
            // Used again, and its last touch's end never came.
            if (known) pushFinger(SDL_EVENT_FINGER_CANCELED, known.unsignedLongLongValue, 0, 0);
            known = @(gNextFinger++);
            gDown[identity] = known;
            if (gLog)
                std::fprintf(stderr, "touch finger %llu is identity %p hash %lx\n", known.unsignedLongLongValue,
                             (__bridge void*)touch.identity, (unsigned long)touch.identity.hash);
        } else if (!known) {
            // Cancelled already, or never seen down.
            if (gLog && type != SDL_EVENT_FINGER_MOTION)
                std::fprintf(stderr, "touch %s of no finger down: identity %p hash %lx\n", phaseName(type),
                             (__bridge void*)touch.identity, (unsigned long)touch.identity.hash);
            continue;
        } else if (type != SDL_EVENT_FINGER_MOTION) {
            [gDown removeObjectForKey:identity];
        }
        const SDL_FingerID finger = known.unsignedLongLongValue;
        const NSPoint p = [touch locationInView:view];
        pushFinger(type, finger, float(p.x / size.width),
                   float(view.isFlipped ? p.y / size.height : 1.0 - p.y / size.height));
    }
}

// Never stopped by another recognizer, the system's or the window's.
- (BOOL)canBePreventedByGestureRecognizer:(NSGestureRecognizer*)other {
    return NO;
}

// macOS puts a press-and-hold recognizer of its own on touches. Once a finger
// has been still for 0.7 s or so it took them all, and this one heard no more:
// no lifts, no cancel, no reset, so the notes stayed on. It must wait for this
// one to fail, which it doesn't while a finger is down.
- (BOOL)shouldBeRequiredToFailByGestureRecognizer:(NSGestureRecognizer*)other {
    const BOOL press = [other isKindOfClass:NSPressGestureRecognizer.class];
    if (gLog && press) std::fprintf(stderr, "touch: %s waits for ours\n", object_getClassName(other));
    return press;
}

// Called when the recognizer is made to start over: its touches are gone.
- (void)reset {
    [super reset];
    cancelAll("reset");
}

// Failed or cancelled, it hears no more of the fingers down: their ends won't
// come, and reset may not until they've all lifted.
- (void)setState:(NSGestureRecognizerState)state {
    [super setState:state];
    if (gLog) std::fprintf(stderr, "touch recognizer state %ld\n", long(state));
    if (state == NSGestureRecognizerStateFailed || state == NSGestureRecognizerStateCancelled)
        cancelAll("recognizer stopped");
}

- (void)touchesBeganWithEvent:(NSEvent*)event {
    [self push:event phase:NSTouchPhaseBegan type:SDL_EVENT_FINGER_DOWN];
}
- (void)touchesMovedWithEvent:(NSEvent*)event {
    [self push:event phase:NSTouchPhaseMoved type:SDL_EVENT_FINGER_MOTION];
}
- (void)touchesEndedWithEvent:(NSEvent*)event {
    [self push:event phase:NSTouchPhaseEnded type:SDL_EVENT_FINGER_UP];
}
- (void)touchesCancelledWithEvent:(NSEvent*)event {
    [self push:event phase:NSTouchPhaseCancelled type:SDL_EVENT_FINGER_CANCELED];
}

@end

namespace kedo::app::mac {

void attach(SDL_Window* window) {
    gLog = std::getenv("KEDO_TOUCH_LOG") != nullptr;
    NSWindow* win = (__bridge NSWindow*)SDL_GetPointerProperty(SDL_GetWindowProperties(window),
                                                               SDL_PROP_WINDOW_COCOA_WINDOW_POINTER, nullptr);
    NSView* view = win.contentView;
    if (!view) return;

    gWindow = SDL_GetWindowID(window);
    KedoTouchRecognizer* recognizer = [[KedoTouchRecognizer alloc] initWithTarget:nil action:nil];
    recognizer.allowedTouchTypes = NSTouchTypeMaskDirect;
    [view addGestureRecognizer:recognizer];
    gRecognizer = recognizer;

    // Each scroll, before SDL's view has it: SDL turns it into a wheel event
    // there, read after this has noted whether it was a trackpad's.
    [NSEvent addLocalMonitorForEventsMatchingMask:NSEventMaskScrollWheel
                                          handler:^NSEvent*(NSEvent* event) {
                                              gPrecise = event.hasPreciseScrollingDeltas;
                                              return event;
                                          }];

    // Switching away mid-touch: those touches end elsewhere.
    for (NSNotificationName n : {NSApplicationDidResignActiveNotification, NSWindowDidResignKeyNotification})
        [[NSNotificationCenter defaultCenter] addObserverForName:n
                                                          object:nil
                                                           queue:nil
                                                      usingBlock:^(NSNotification*) { cancelAll("focus lost"); }];
}

void checkTouches() {
    if (gDown.count == 0 || !gRecognizer) return;
    const NSGestureRecognizerState state = gRecognizer.state;
    if (state != NSGestureRecognizerStateFailed && state != NSGestureRecognizerStateCancelled) return;
    cancelAll("recognizer stopped, unannounced");
    // Disabled and enabled, it starts over, and hears the next touch.
    gRecognizer.enabled = NO;
    gRecognizer.enabled = YES;
}

bool lastScrollPrecise() { return gPrecise; }

}   // namespace kedo::app::mac
