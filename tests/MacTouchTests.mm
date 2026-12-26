// MacTouch: AppKit's touches in, SDL finger events out. The recognizer is given
// events of our own making, and SDL's few functions are stood in for here.

#import <AppKit/AppKit.h>
#import <objc/runtime.h>

#include <map>
#include <vector>

#include "Check.h"
#include "MacTouch.h"

namespace {
std::vector<SDL_Event> gPushed;
void* gWindowPointer = nullptr;   // the NSWindow attach() is given
}

extern "C" {
bool SDL_PushEvent(SDL_Event* e) { gPushed.push_back(*e); return true; }
Uint64 SDL_GetTicksNS(void) { return 0; }
SDL_WindowID SDL_GetWindowID(SDL_Window*) { return 1; }
SDL_PropertiesID SDL_GetWindowProperties(SDL_Window*) { return 0; }
void* SDL_GetPointerProperty(SDL_PropertiesID, const char*, void* fallback) { return gWindowPointer ? gWindowPointer : fallback; }
}

// An identity equal to another of the same number, but not the same object, as
// NSTouch.h allows: "Use isEqual: to compare two touch identities."
@interface FakeIdentity : NSObject <NSCopying>
@property int number;
@end
@implementation FakeIdentity
- (BOOL)isEqual:(id)other { return [other isKindOfClass:FakeIdentity.class] && ((FakeIdentity*)other).number == self.number; }
- (NSUInteger)hash { return NSUInteger(self.number); }
- (id)copyWithZone:(NSZone*)zone {
    FakeIdentity* copy = [FakeIdentity new];
    copy.number = self.number;
    return copy;
}
@end

@interface FakeTouch : NSObject
@property int number;
@end
@implementation FakeTouch
- (NSTouchType)type { return NSTouchTypeDirect; }
- (id)identity {
    FakeIdentity* made = [FakeIdentity new];
    made.number = self.number;
    return made;
}
- (NSPoint)locationInView:(NSView*)view { return NSMakePoint(10, 10); }
@end

@interface FakeEvent : NSObject
@property NSSet* touches;
@end
@implementation FakeEvent
- (NSSet*)touchesMatchingPhase:(NSTouchPhase)phase inView:(NSView*)view { return self.touches; }
@end

namespace {

NSEvent* touching(std::initializer_list<int> numbers) {
    NSMutableSet* set = [NSMutableSet set];
    for (int n : numbers) {
        FakeTouch* t = [FakeTouch new];
        t.number = n;
        [set addObject:t];
    }
    FakeEvent* e = [FakeEvent new];
    e.touches = set;
    return (NSEvent*)e;
}

std::vector<SDL_Event> take() {
    std::vector<SDL_Event> pushed;
    pushed.swap(gPushed);
    return pushed;
}

NSGestureRecognizer* recognizer(NSView* view) {
    NSGestureRecognizer* r = [[NSClassFromString(@"KedoTouchRecognizer") alloc] initWithTarget:nil action:nil];
    [view addGestureRecognizer:r];
    return r;
}

// Each phase has new identity objects, equal to the last ones.
void testFollowsEqualIdentities() {
    NSView* view = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 100, 100)];
    NSGestureRecognizer* r = recognizer(view);
    [r touchesBeganWithEvent:touching({1})];
    [r touchesBeganWithEvent:touching({2})];
    const auto down = take();
    CHECK(down.size() == 2 && down[0].tfinger.fingerID != down[1].tfinger.fingerID);
    [r touchesMovedWithEvent:touching({1})];
    [r touchesEndedWithEvent:touching({1})];
    [r touchesEndedWithEvent:touching({2})];
    const auto rest = take();
    CHECK(rest.size() == 3);
    if (down.size() != 2 || rest.size() != 3) return;
    CHECK(rest[0].type == SDL_EVENT_FINGER_MOTION && rest[0].tfinger.fingerID == down[0].tfinger.fingerID);
    CHECK(rest[1].type == SDL_EVENT_FINGER_UP && rest[1].tfinger.fingerID == down[0].tfinger.fingerID);
    CHECK(rest[2].type == SDL_EVENT_FINGER_UP && rest[2].tfinger.fingerID == down[1].tfinger.fingerID);
}

// An identity used again with no end seen for its last touch: that one is
// cancelled, and the new one is another finger.
void testReusedIdentity() {
    NSView* view = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 100, 100)];
    NSGestureRecognizer* r = recognizer(view);
    [r touchesBeganWithEvent:touching({1})];
    [r touchesBeganWithEvent:touching({1})];
    const auto e = take();
    CHECK(e.size() == 3);
    if (e.size() == 3) {
        CHECK(e[1].type == SDL_EVENT_FINGER_CANCELED && e[1].tfinger.fingerID == e[0].tfinger.fingerID);
        CHECK(e[2].type == SDL_EVENT_FINGER_DOWN && e[2].tfinger.fingerID != e[0].tfinger.fingerID);
    }
    [r reset];
    const auto ended = take();
    CHECK(ended.size() == 1 && ended[0].type == SDL_EVENT_FINGER_CANCELED);
}

// Failed, the recognizer hears no more of a finger down: it's cancelled then.
void testFailedRecognizer() {
    NSView* view = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 100, 100)];
    NSGestureRecognizer* r = recognizer(view);
    [r touchesBeganWithEvent:touching({1, 2})];
    take();
    [r setValue:@(NSGestureRecognizerStateFailed) forKey:@"state"];
    const auto e = take();
    CHECK(e.size() == 2 && e[0].type == SDL_EVENT_FINGER_CANCELED && e[1].type == SDL_EVENT_FINGER_CANCELED);
}

// Stopped by macOS without its setState: being called (as its press-and-hold
// did): the check each time round the loop finds it.
void testStoppedUnannounced() {
    NSWindow* window = [[NSWindow alloc] initWithContentRect:NSMakeRect(0, 0, 100, 100)
                                                   styleMask:NSWindowStyleMaskBorderless
                                                     backing:NSBackingStoreBuffered
                                                       defer:YES];
    window.releasedWhenClosed = NO;
    gWindowPointer = (__bridge void*)window;
    kedo::app::mac::attach(nullptr);
    NSGestureRecognizer* r = window.contentView.gestureRecognizers.lastObject;
    [r touchesBeganWithEvent:touching({1, 2})];
    CHECK(take().size() == 2);
    kedo::app::mac::checkTouches();
    CHECK(take().empty());   // still listening: the fingers stay down
    // With no real touches AppKit resets a failed recognizer at once, so the
    // state it stays in while fingers are down is reported for it here.
    class_addMethod(object_getClass(r), @selector(state),
                    imp_implementationWithBlock(^NSGestureRecognizerState(id) { return NSGestureRecognizerStateFailed; }),
                    "q@:");
    CHECK(r.state == NSGestureRecognizerStateFailed);
    CHECK(take().empty());
    kedo::app::mac::checkTouches();
    const auto e = take();
    CHECK(e.size() == 2 && e[0].type == SDL_EVENT_FINGER_CANCELED && e[1].type == SDL_EVENT_FINGER_CANCELED);
    CHECK(r.enabled);
    kedo::app::mac::checkTouches();
    CHECK(take().empty());
}

// macOS's press-and-hold waits for ours; its other recognizers (the window's
// resizing, say) don't.
void testPressWaits() {
    NSView* view = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 100, 100)];
    NSGestureRecognizer* r = recognizer(view);
    CHECK([r shouldBeRequiredToFailByGestureRecognizer:[NSPressGestureRecognizer new]]);
    CHECK(![r shouldBeRequiredToFailByGestureRecognizer:[NSPanGestureRecognizer new]]);
}

}   // namespace

int main() {
    @autoreleasepool {
        testFollowsEqualIdentities();
        testReusedIdentity();
        testFailedRecognizer();
        testPressWaits();
        testStoppedUnannounced();
    }
    return kedo::test::finish("MacTouch");
}
