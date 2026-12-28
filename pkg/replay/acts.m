// Plays a script of what a person would do, for checking a real window without a person, a mouse or the front of the
// screen. Only with GIFTAPFEL_BACKGROUND=1 and GIFTAPFEL_ACTS="…". shell_mac.m begins it when it is linked in.
//
// Steps are separated by spaces. Places are points from the window's top left.
//   move:X,Y  down:X,Y  drag:X,Y  up:X,Y  scroll:DY  swipe:DX,DY  type:WORDS  key:NAME  wait:MS  shot:FILE  where  light
//   dark  size:W,H  quit
// `type` writes with _ for a space, and `key` presses return, delete, escape or tab. Only this window gets them.
// `swipe` is one of two fingers on a trackpad, in eight steps with a beginning and an end.
// The events go through the app's own queue, so AppKit's controls get them as they get real ones. `shot` has everything
// that macOS draws in the window, and `where` prints the window's frame.
#import <AppKit/AppKit.h>
#include <dlfcn.h>
#include <stdbool.h>

@interface UiActor : NSObject
@property NSArray<NSString *> *acts;
@property NSUInteger at;
/// How far a swipe is.
@property int step;
@property NSPoint spot;
@property bool down;
@end

@implementation UiActor
- (NSWindow *)window {
    for (NSWindow *w in NSApp.windows) if (w.visible && (w.styleMask & NSWindowStyleMaskTitled)) return w;
    return nil;
}
- (void)send:(NSEventType)type in:(NSWindow *)w {
    NSPoint p = NSMakePoint(self.spot.x, w.frame.size.height - self.spot.y);
    NSEvent *e = [NSEvent mouseEventWithType:type location:p modifierFlags:0 timestamp:NSProcessInfo.processInfo.systemUptime
        windowNumber:w.windowNumber context:nil eventNumber:0 clickCount:type == NSEventTypeMouseMoved ? 0 : 1
        pressure:self.down ? 1.0f : 0.0f];
    [NSApp postEvent:e atStart:NO];
}
/// `phase` is one of CGScrollPhase, or 0 for a wheel.
- (void)scroll:(int)down across:(int)across phase:(int)phase in:(NSWindow *)w {
    CGEventRef cg = CGEventCreateScrollWheelEvent2(NULL, kCGScrollEventUnitPixel, 2, down, across, 0);
    // An event for a window has its place in that window, which only this call of the system sets.
    void (*set_place)(CGEventRef, CGPoint) = (void (*)(CGEventRef, CGPoint))dlsym(RTLD_DEFAULT, "CGEventSetWindowLocation");
    if (set_place) set_place(cg, CGPointMake(self.spot.x, self.spot.y));
    CGEventSetIntegerValueField(cg, (CGEventField)51, w.windowNumber);
    CGEventSetIntegerValueField(cg, kCGScrollWheelEventScrollPhase, phase);
    [NSApp postEvent:[NSEvent eventWithCGEvent:cg] atStart:NO];
    CFRelease(cg);
}
- (void)press:(NSString *)text code:(unsigned short)code in:(NSWindow *)w {
    for (int up = 0; up < 2; up++) {
        [NSApp postEvent:[NSEvent keyEventWithType:up ? NSEventTypeKeyUp : NSEventTypeKeyDown location:NSZeroPoint modifierFlags:0
            timestamp:NSProcessInfo.processInfo.systemUptime windowNumber:w.windowNumber context:nil characters:text
            charactersIgnoringModifiers:text isARepeat:NO keyCode:code] atStart:NO];
    }
}
- (void)next {
    if (self.at >= self.acts.count) return;
    NSArray<NSString *> *act = [self.acts[self.at++] componentsSeparatedByString:@":"];
    NSString *does = act[0], *with = act.count > 1 ? act[1] : @"";
    NSArray<NSString *> *xy = [with componentsSeparatedByString:@","];
    NSWindow *w = [self window];
    double pause = 0.017;
    if (!w) { self.at--; pause = 0.1; }
    else if ([does isEqualToString:@"wait"]) pause = with.doubleValue / 1000.0;
    else if ([does isEqualToString:@"quit"]) exit(0);
    else if ([does isEqualToString:@"light"] || [does isEqualToString:@"dark"]) {
        NSApp.appearance = [NSAppearance appearanceNamed:[does isEqualToString:@"light"] ? NSAppearanceNameAqua : NSAppearanceNameDarkAqua];
        pause = 0.3;
    } else if ([does isEqualToString:@"size"] && xy.count == 2) {
        NSRect f = w.frame;
        [w setFrame:NSMakeRect(f.origin.x, NSMaxY(f) - xy[1].doubleValue, xy[0].doubleValue, xy[1].doubleValue) display:YES];
        pause = 0.3;
    }
    else if ([does isEqualToString:@"where"]) { printf("%s\n", NSStringFromRect(w.frame).UTF8String); fflush(stdout); }
    else if ([does isEqualToString:@"shot"]) {
        NSTask *t = [[NSTask alloc] init];
        t.launchPath = @"/usr/sbin/screencapture";
        t.arguments = @[@"-x", @"-o", [NSString stringWithFormat:@"-l%ld", (long)w.windowNumber], with];
        // The window goes on meanwhile: a held control or a fade is what the picture is of.
        [t launch];
        pause = 0.25;
    } else if ([does isEqualToString:@"scroll"]) {
        [self scroll:with.intValue across:0 phase:0 in:w];
    } else if ([does isEqualToString:@"swipe"] && xy.count == 2) {
        if (self.step == 0) [self scroll:0 across:0 phase:1 in:w];
        else if (self.step <= 8) [self scroll:xy[1].intValue / 8 across:xy[0].intValue / 8 phase:2 in:w];
        else [self scroll:0 across:0 phase:4 in:w];
        self.step = (self.step + 1) % 10;
        if (self.step) self.at--;
        pause = 0.012;
    } else if ([does isEqualToString:@"type"]) {
        // What a keyboard and its input method have at the end.
        if ([w.firstResponder conformsToProtocol:@protocol(NSTextInputClient)]) {
            [(id<NSTextInputClient>)w.firstResponder insertText:[with stringByReplacingOccurrencesOfString:@"_" withString:@" "]
                                              replacementRange:NSMakeRange(NSNotFound, 0)];
        }
    } else if ([does isEqualToString:@"key"]) {
        NSDictionary<NSString *, NSArray *> *keys = @{ @"return": @[@"\r", @36], @"delete": @[@"\x7f", @51], @"escape": @[@"\x1b", @53], @"tab": @[@"\t", @48] };
        if (keys[with]) [self press:keys[with][0] code:[keys[with][1] unsignedShortValue] in:w];
    } else if (xy.count == 2) {
        self.spot = NSMakePoint(xy[0].doubleValue, xy[1].doubleValue);
        if ([does isEqualToString:@"move"]) [self send:NSEventTypeMouseMoved in:w];
        if ([does isEqualToString:@"down"]) { self.down = true; [self send:NSEventTypeLeftMouseDown in:w]; }
        if ([does isEqualToString:@"drag"]) [self send:NSEventTypeLeftMouseDragged in:w];
        if ([does isEqualToString:@"up"]) { self.down = false; [self send:NSEventTypeLeftMouseUp in:w]; }
    }
    NSTimer *t = [NSTimer timerWithTimeInterval:pause target:self selector:@selector(next) userInfo:nil repeats:NO];
    [NSRunLoop.mainRunLoop addTimer:t forMode:NSRunLoopCommonModes];
}
+ (void)begin {
    static UiActor *actor;
    const char *acts = getenv("GIFTAPFEL_ACTS");
    if (actor || !acts || !getenv("GIFTAPFEL_BACKGROUND")) return;
    actor = [[UiActor alloc] init];
    actor.acts = [@(acts) componentsSeparatedByString:@" "];
    NSTimer *t = [NSTimer timerWithTimeInterval:0.5 target:actor selector:@selector(next) userInfo:nil repeats:NO];
    [NSRunLoop.mainRunLoop addTimer:t forMode:NSRunLoopCommonModes];
}
@end
