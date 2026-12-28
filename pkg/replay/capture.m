// The window of a capture. It stays behind all others, but looks like the active one.
#import <AppKit/AppKit.h>
#include <stdlib.h>
#include <string.h>

// Made by name in ui's shell_mac.m. AppKit asks these private methods how to draw the title bar.
@interface UiCaptureWindow : NSWindow
@end
// GIFTAPFEL_LOOK=inactive shows it as it is behind another app, glass and buttons too.
static BOOL looks_active(void) {
    const char *look = getenv("GIFTAPFEL_LOOK");
    return !look || !strstr(look, "inactive");
}
@implementation UiCaptureWindow
- (BOOL)hasKeyAppearance { return looks_active(); }
- (BOOL)hasMainAppearance { return looks_active(); }
- (BOOL)_hasActiveAppearance { return looks_active(); }
// A script (acts.m) uses it as a person does the window in front, where every click counts.
- (BOOL)isKeyWindow { return getenv("GIFTAPFEL_ACTS") ? YES : super.isKeyWindow; }
@end
