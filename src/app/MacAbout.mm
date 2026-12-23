#include "MacAbout.h"

#import <AppKit/AppKit.h>
#include <SDL3/SDL.h>

#include <utility>

@interface KedoAboutTarget : NSObject
@end

@implementation KedoAboutTarget {
@public
    std::function<void()> open;
}

- (void)openAbout:(id)sender {
    (void)sender;
    if (open) open();
    SDL_Event wake{};
    wake.type = SDL_EVENT_USER;
    SDL_PushEvent(&wake);
}

@end

namespace kedo::app::mac {

void onAbout(std::function<void()> open) {
    static KedoAboutTarget* target = nil;   // a menu item's target is weak: kept here
    if (target == nil) target = [[KedoAboutTarget alloc] init];
    target->open = std::move(open);
    NSMenu* appMenu = [[[NSApp mainMenu] itemAtIndex:0] submenu];
    for (NSMenuItem* item in appMenu.itemArray) {
        if (item.action == @selector(orderFrontStandardAboutPanel:)) {
            item.target = target;
            item.action = @selector(openAbout:);
        }
    }
}

}   // namespace kedo::app::mac
