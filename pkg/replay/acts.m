// Plays a script of what a person would do, for checking a real window without a person, a mouse or the front of the
// screen. Only with GIFTAPFEL_BACKGROUND=1 and GIFTAPFEL_ACTS="…". shell_mac.m begins it when it is linked in.
//
// Steps are separated by spaces. Places are points from the window's top left.
//   move:X,Y  down:X,Y  drag:X,Y  up:X,Y  scroll:DY  swipe:DX,DY  wait:MS  shot:FILE  where  light  dark  size:W,H  desk  quit
//   click:X,Y  click:X,Y,2  click:X,Y,cmd  key:down  key:cmd+shift+n  type:WORDS
//   window:N
// While an alert or another sheet is open, keys and the pointer go to it, and places are from its top left.
// `window:2` is for the second oldest window of the app from then on. `where` says how large it is.
// A `click` can be a double one, or have keys held. In `type`, `_` is a space.
// `swipe` is one of two fingers on a trackpad, in eight steps with a beginning and an end.
// The events go through the app's own queue, so AppKit's controls get them as they get real ones. `shot` has everything
// that macOS draws in the window, and `where` prints the window's frame. `desk` puts a colorful window of ours right behind
// it, in place of a desktop: from then on `shot` takes both, so that the blur of a sidebar has something to blur.
#import <AppKit/AppKit.h>
#import <QuartzCore/QuartzCore.h>
#include <dlfcn.h>
#include <stdbool.h>

@interface UiActor : NSObject
/// The picture that is being taken, and how often it was taken again.
@property NSTask *taking;
@property int retakes;
@property NSArray<NSString *> *acts;
@property NSUInteger at;
/// How far a swipe is.
@property int step;
@property NSPoint spot;
@property bool down;
@property NSWindow *desk;
/// Which window the steps are for, from the oldest on.
@property NSUInteger which;
@end

// The two windows as the window server draws them together, with the sheet of the first, and nothing else of the screen.
static bool shoot_both(NSWindow *front, NSWindow *back, NSString *file) {
    CGImageRef (*take)(CGRect, CFArrayRef, uint32_t) = (CGImageRef (*)(CGRect, CFArrayRef, uint32_t))dlsym(RTLD_DEFAULT, "CGWindowListCreateImageFromArray");
    if (!take) return false;
    // From the front to the back. A sheet has a second window for its glass.
    NSMutableArray<NSWindow *> *all = [NSMutableArray arrayWithObjects:front, back, nil];
    for (NSNumber *n in [NSWindow windowNumbersWithOptions:0].reverseObjectEnumerator) {
        NSWindow *w = [NSApp windowWithWindowNumber:n.integerValue];
        // Another window of the app would stand in front of it.
        bool other = w.sheetParent != front && (w.styleMask & NSWindowStyleMaskTitled);
        if (w && front.attachedSheet && !other && w != front && w != back) [all insertObject:w atIndex:0];
    }
    const void *ids[16];
    CFIndex n = 0;
    for (NSWindow *w in all) if (n < 16) ids[n++] = (void *)(uintptr_t)w.windowNumber;
    CFArrayRef list = CFArrayCreate(NULL, ids, n, NULL);
    CGImageRef image = take(CGRectNull, list, 0u);
    CFRelease(list);
    if (!image) return false;
    NSData *png = [[[NSBitmapImageRep alloc] initWithCGImage:image] representationUsingType:NSBitmapImageFileTypePNG properties:@{}];
    CGImageRelease(image);
    return [png writeToFile:file atomically:YES];
}

@implementation UiActor
/// The window that `window` chose, or the oldest one when that is gone.
- (NSWindow *)window {
    NSMutableArray<NSWindow *> *all = [NSMutableArray array];
    for (NSWindow *w in NSApp.windows) if (w.visible && !w.sheetParent && (w.styleMask & NSWindowStyleMaskTitled)) [all addObject:w];
    [all sortUsingComparator:^NSComparisonResult(NSWindow *a, NSWindow *b) { return a.windowNumber < b.windowNumber ? NSOrderedAscending : NSOrderedDescending; }];
    return self.which < all.count ? all[self.which] : all.firstObject;
}
- (void)send:(NSEventType)type in:(NSWindow *)w { [self send:type in:w flags:0 clicks:1]; }
- (void)send:(NSEventType)type in:(NSWindow *)w flags:(NSEventModifierFlags)flags clicks:(NSInteger)clicks {
    w = w.attachedSheet ?: w;
    NSPoint p = NSMakePoint(self.spot.x, w.frame.size.height - self.spot.y);
    NSEvent *e = [NSEvent mouseEventWithType:type location:p modifierFlags:flags timestamp:NSProcessInfo.processInfo.systemUptime
        windowNumber:w.windowNumber context:nil eventNumber:0 clickCount:type == NSEventTypeMouseMoved ? 0 : clicks
        pressure:self.down ? 1.0f : 0.0f];
    [NSApp postEvent:e atStart:NO];
}
static NSEventModifierFlags flags_of(NSString *names) {
    return ([names containsString:@"cmd"] ? NSEventModifierFlagCommand : 0) | ([names containsString:@"shift"] ? NSEventModifierFlagShift : 0)
        | ([names containsString:@"opt"] ? NSEventModifierFlagOption : 0) | ([names containsString:@"ctrl"] ? NSEventModifierFlagControl : 0);
}
/// Presses a key by its name, or one letter.
- (void)key:(NSString *)name flags:(NSEventModifierFlags)flags in:(NSWindow *)w {
    w = w.attachedSheet ?: w;
    static NSDictionary<NSString *, NSArray *> *named;
    if (!named) named = @{ @"up": @[@126, @"\uF700"], @"down": @[@125, @"\uF701"], @"left": @[@123, @"\uF702"], @"right": @[@124, @"\uF703"],
        @"home": @[@115, @"\uF729"], @"end": @[@119, @"\uF72B"], @"return": @[@36, @"\r"], @"escape": @[@53, @"\x1b"],
        @"delete": @[@51, @"\x7f"], @"tab": @[@48, @"\t"], @"space": @[@49, @" "] };
    // Where the letters and digits are on the keyboard.
    static NSString *const places = @"asdfhgzxcv\0bqweryt123465=97-80]ou[ip\0lj'k;\\,/nm.";
    NSArray *key = named[name];
    NSString *text = key ? key[1] : name;
    NSUInteger at = key || !name.length ? NSNotFound : [places rangeOfString:name.lowercaseString].location;
    unsigned short code = key ? [key[0] unsignedShortValue] : at == NSNotFound ? 0 : (unsigned short)at;
    for (int up = 0; up < 2; up++) {
        NSEvent *e = [NSEvent keyEventWithType:up ? NSEventTypeKeyUp : NSEventTypeKeyDown location:NSZeroPoint modifierFlags:flags
            timestamp:NSProcessInfo.processInfo.systemUptime windowNumber:w.windowNumber context:nil characters:text
            charactersIgnoringModifiers:text isARepeat:NO keyCode:code];
        [NSApp postEvent:e atStart:NO];
    }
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
- (void)putDeskBehind:(NSWindow *)w {
    NSWindow *d = self.desk ?: [[NSWindow alloc] initWithContentRect:w.frame styleMask:NSWindowStyleMaskBorderless backing:NSBackingStoreBuffered defer:NO];
    d.releasedWhenClosed = NO;
    d.ignoresMouseEvents = YES;
    [d setFrame:NSInsetRect(w.frame, -40, -40) display:NO];
    NSView *v = [[NSView alloc] init];
    CAGradientLayer *g = [CAGradientLayer layer];
    g.colors = @[(id)NSColor.systemOrangeColor.CGColor, (id)NSColor.systemPinkColor.CGColor, (id)NSColor.systemBlueColor.CGColor, (id)NSColor.systemGreenColor.CGColor];
    v.layer = g;
    v.wantsLayer = YES;
    d.contentView = v;
    [d orderWindow:NSWindowBelow relativeTo:w.windowNumber];
    self.desk = d;
}
/// The window goes on meanwhile: a held control or a fade is what the picture is of.
- (void)take:(NSString *)file of:(NSWindow *)w {
    NSTask *t = [[NSTask alloc] init];
    t.launchPath = @"/usr/sbin/screencapture";
    t.arguments = @[@"-x", @"-o", [NSString stringWithFormat:@"-l%ld", (long)w.windowNumber], file];
    [t launch];
    self.taking = t;
}
/// Whether the last picture is done. One that is smaller than the window is taken again: macOS shrinks all windows for
/// a moment, as in Mission Control, and a picture shows them as they are then.
- (bool)tookOf:(NSWindow *)w {
    if (!self.taking) return true;
    if (self.taking.isRunning) return false;
    NSString *file = self.taking.arguments.lastObject;
    self.taking = nil;
    NSImageRep *got = [NSImageRep imageRepWithContentsOfFile:file];
    if (!w || (got && got.pixelsWide >= w.frame.size.width * w.backingScaleFactor - 2)) return true;
    if (++self.retakes > 10) {
        fprintf(stderr, "%s is %ld pixels wide, less than the window\n", file.UTF8String, (long)got.pixelsWide);
        return true;
    }
    [self take:file of:w];
    return false;
}
- (void)after:(double)pause {
    NSTimer *t = [NSTimer timerWithTimeInterval:pause target:self selector:@selector(next) userInfo:nil repeats:NO];
    [NSRunLoop.mainRunLoop addTimer:t forMode:NSRunLoopCommonModes];
}
- (void)next {
    if (![self tookOf:[self window]]) { [self after:0.05]; return; }
    if (self.at >= self.acts.count) return;
    NSArray<NSString *> *act = [self.acts[self.at++] componentsSeparatedByString:@":"];
    NSString *does = act[0], *with = act.count > 1 ? act[1] : @"";
    NSArray<NSString *> *xy = [with componentsSeparatedByString:@","];
    NSWindow *w = [self window];
    double pause = 0.017;
    if (!w) { self.at--; pause = 0.1; }
    else if ([does isEqualToString:@"wait"]) pause = with.doubleValue / 1000.0;
    else if ([does isEqualToString:@"quit"]) exit(0);
    else if ([does isEqualToString:@"window"]) self.which = (NSUInteger)MAX(1, with.integerValue) - 1;
    else if ([does isEqualToString:@"light"] || [does isEqualToString:@"dark"]) {
        NSApp.appearance = [NSAppearance appearanceNamed:[does isEqualToString:@"light"] ? NSAppearanceNameAqua : NSAppearanceNameDarkAqua];
        pause = 0.3;
    } else if ([does isEqualToString:@"size"] && xy.count == 2) {
        NSRect f = w.frame;
        [w setFrame:NSMakeRect(f.origin.x, NSMaxY(f) - xy[1].doubleValue, xy[0].doubleValue, xy[1].doubleValue) display:YES];
        pause = 0.3;
    }
    else if ([does isEqualToString:@"where"]) { printf("%s\n", NSStringFromRect(w.frame).UTF8String); fflush(stdout); }
    else if ([does isEqualToString:@"desk"]) { [self putDeskBehind:w]; pause = 0.3; }
    else if ([does isEqualToString:@"shot"] && self.desk) {
        if (!shoot_both(w, self.desk, with)) fprintf(stderr, "no picture of the window with its desk\n");
    } else if ([does isEqualToString:@"shot"]) {
        self.retakes = 0;
        [self take:with of:w];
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
    } else if ([does isEqualToString:@"key"]) {
        [self key:[with componentsSeparatedByString:@"+"].lastObject flags:flags_of(with) in:w];
    } else if ([does isEqualToString:@"type"]) {
        // What a keyboard and its input method have at the end.
        if ([w.firstResponder conformsToProtocol:@protocol(NSTextInputClient)]) {
            [(id<NSTextInputClient>)w.firstResponder insertText:[with stringByReplacingOccurrencesOfString:@"_" withString:@" "]
                                              replacementRange:NSMakeRange(NSNotFound, 0)];
        }
    } else if ([does isEqualToString:@"click"] && xy.count >= 2) {
        self.spot = NSMakePoint(xy[0].doubleValue, xy[1].doubleValue);
        NSString *how = xy.count > 2 ? xy[2] : @"";
        for (NSInteger i = 1; i <= MAX(1, how.integerValue); i++) {
            self.down = true;
            [self send:NSEventTypeLeftMouseDown in:w flags:flags_of(how) clicks:i];
            self.down = false;
            [self send:NSEventTypeLeftMouseUp in:w flags:flags_of(how) clicks:i];
        }
    } else if (xy.count == 2) {
        self.spot = NSMakePoint(xy[0].doubleValue, xy[1].doubleValue);
        if ([does isEqualToString:@"move"]) [self send:NSEventTypeMouseMoved in:w];
        if ([does isEqualToString:@"down"]) { self.down = true; [self send:NSEventTypeLeftMouseDown in:w]; }
        if ([does isEqualToString:@"drag"]) [self send:NSEventTypeLeftMouseDragged in:w];
        if ([does isEqualToString:@"up"]) { self.down = false; [self send:NSEventTypeLeftMouseUp in:w]; }
    }
    [self after:pause];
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
