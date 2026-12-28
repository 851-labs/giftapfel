// The window of a capture. It stays behind all others, but looks like the active one.
#import <AppKit/AppKit.h>
#include <stdlib.h>

// Made by name in ui's shell_mac.m. AppKit asks these private methods how to draw the title bar.
@interface UiCaptureWindow : NSWindow
@end
@implementation UiCaptureWindow
- (BOOL)hasKeyAppearance { return YES; }
- (BOOL)hasMainAppearance { return YES; }
- (BOOL)_hasActiveAppearance { return YES; }
// A script (acts.m) uses it as a person does the window in front, where every click counts.
- (BOOL)isKeyWindow { return getenv("GIFTAPFEL_ACTS") ? YES : super.isKeyWindow; }
@end
