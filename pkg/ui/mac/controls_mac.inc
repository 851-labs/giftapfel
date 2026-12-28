// AppKit's own controls in a Metal window, one per `View.native_*` node. Included by native_mac.inc.
//
// Blood says what a control shows and where it is, in each frame. AppKit draws it, takes the pointer over it and
// tells VoiceOver about it. What a person does comes back as UI_EV_CONTROL.
enum { UI_CONTROL_SEGMENTS, UI_CONTROL_SWITCH, UI_CONTROL_CHECKBOX, UI_CONTROL_RADIO, UI_CONTROL_SLIDER, UI_CONTROL_POPUP,
    UI_CONTROL_PULLDOWN, UI_CONTROL_PUSH, UI_CONTROL_STEPPER, UI_CONTROL_BAR, UI_CONTROL_SPINNER };
// A slider's and a bar's ends in the wire (`STEPS` in native.blood).
static const double UI_CONTROL_STEPS = 1000000.0;

// Holds the controls over the content (`panes.controls`), or the ones on glass (`panes.controls.glass`).
@interface UiControlHost : NSView
@property uint64_t shellHandle;
@property bool onGlass;
@property NSMutableDictionary<NSNumber *, NSView *> *controls;
@end

// Cuts a control where it scrolls out of its room.
@interface UiControlBox : NSView
@property NSView *control;
@property NSString *words;
@property uint64_t shellHandle;
@property uint32_t slot;
@property bool seen;
@property bool held;
- (void)used:(id)sender;
@end

static void share_loop(void);
static void unshare_loop(void);

static bool is_control_host(NSView *v) { return [v isKindOfClass:UiControlHost.class]; }

// While a person holds a control, AppKit is in a loop of its own. It shares its time, so that the window goes on.
#define UI_TRACKING_CONTROL(Name, Super) \
    @interface Name : Super @end \
    @implementation Name \
    - (BOOL)mouseDownCanMoveWindow { return NO; } \
    - (void)mouseDown:(NSEvent *)e { \
        UiControlBox *box = (UiControlBox *)self.superview; \
        if ([box isKindOfClass:UiControlBox.class]) box.held = true; \
        share_loop(); \
        [super mouseDown:e]; \
        unshare_loop(); \
        if ([box isKindOfClass:UiControlBox.class]) box.held = false; \
    } \
    @end
UI_TRACKING_CONTROL(UiSegments, NSSegmentedControl)
UI_TRACKING_CONTROL(UiSwitch, NSSwitch)
UI_TRACKING_CONTROL(UiPush, NSButton)
UI_TRACKING_CONTROL(UiSlider, NSSlider)
UI_TRACKING_CONTROL(UiPopup, NSPopUpButton)
UI_TRACKING_CONTROL(UiStepper, NSStepper)

@implementation UiControlBox
- (BOOL)isFlipped { return YES; }
- (BOOL)mouseDownCanMoveWindow { return NO; }
- (NSView *)hitTest:(NSPoint)p {
    NSView *v = [super hitTest:p];
    return v == self ? nil : v;
}
- (void)used:(id)sender {
    int64_t value = 0;
    if ([sender isKindOfClass:NSSegmentedControl.class]) value = ((NSSegmentedControl *)sender).selectedSegment;
    else if ([sender isKindOfClass:NSSwitch.class]) value = ((NSSwitch *)sender).state == NSControlStateValueOn;
    else if ([sender isKindOfClass:NSPopUpButton.class]) {
        NSPopUpButton *b = sender;
        value = b.pullsDown ? b.indexOfSelectedItem - 1 : b.indexOfSelectedItem;
    } else if ([sender isKindOfClass:NSButton.class]) value = ((NSButton *)sender).state == NSControlStateValueOn;
    else if ([sender isKindOfClass:NSStepper.class]) {
        NSStepper *s = sender;
        value = s.doubleValue > 0.0 ? 1 : -1;
        s.doubleValue = 0.0;
    } else if ([sender isKindOfClass:NSSlider.class]) value = llround(((NSSlider *)sender).doubleValue * UI_CONTROL_STEPS);
    // What it showed before is no longer known here, so the next frame sets it, also when the app said no.
    self.words = nil;
    bool wake = false;
    {
        BORROW_SHELL(s, self.shellHandle);
        if (!s) return;
        wake = inbox_push(s, (HostEvent){ .kind = UI_EV_CONTROL, .a = (int32_t)self.slot, .b = (int32_t)value, .t_ns = shell_now_ns(s) });
    }
    if (wake) post_wakeup_event();
}
@end

@implementation UiControlHost
- (BOOL)isFlipped { return YES; }
- (BOOL)mouseDownCanMoveWindow { return NO; }
- (NSView *)hitTest:(NSPoint)p {
    NSView *v = [super hitTest:p];
    if (v == self || !v) return nil;
    // A toolbar over the content takes what is on it.
    if (!self.onGlass) {
        for (NSView *h in self.superview.subviews) {
            if (!is_pane_host(h) || ![h.identifier isEqualToString:@"panes.over"]) continue;
            for (UiNativePane *pane in ((UiPaneHost *)h).panes.allValues) {
                if ((pane.slot >> 24) == UI_PANE_BAR && NSPointInRect([h convertPoint:p fromView:self.superview], pane.frame)) return nil;
            }
        }
    }
    return v;
}
@end

static UiControlHost *control_host(MacShell *s, uint64_t host, bool on_glass, bool make) {
    NSView *root = s->window.contentView;
    for (NSView *v in root.subviews) if (is_control_host(v) && ((UiControlHost *)v).onGlass == on_glass) return (UiControlHost *)v;
    if (!make) return nil;
    UiControlHost *h = [[UiControlHost alloc] initWithFrame:root.bounds];
    h.onGlass = on_glass;
    h.shellHandle = host;
    h.wantsLayer = YES;
    h.autoresizingMask = NSViewWidthSizable | NSViewHeightSizable;
    h.controls = [NSMutableDictionary dictionary];
    // Metal view, controls, blur and glass, controls on glass, then what Metal draws on glass.
    UiPaneHost *over = pane_host(s, true, on_glass);
    [root addSubview:h positioned:NSWindowAbove relativeTo:on_glass ? over : s->metal_view];
    return h;
}

static NSView *make_control(NSInteger kind, NSInteger how, id target) {
    NSControl *c = nil;
    SEL act = @selector(used:);
    switch (kind) {
    case UI_CONTROL_SEGMENTS: {
        UiSegments *s = [[UiSegments alloc] init];
        s.trackingMode = how == 1 ? NSSegmentSwitchTrackingMomentary : NSSegmentSwitchTrackingSelectOne;
        c = s;
        break;
    }
    case UI_CONTROL_SWITCH: c = [[UiSwitch alloc] init]; break;
    case UI_CONTROL_CHECKBOX: c = [UiPush checkboxWithTitle:@"" target:nil action:NULL]; break;
    case UI_CONTROL_RADIO: c = [UiPush radioButtonWithTitle:@"" target:nil action:NULL]; break;
    case UI_CONTROL_SLIDER: {
        UiSlider *s = [[UiSlider alloc] init];
        s.minValue = 0.0;
        s.maxValue = 1.0;
        s.continuous = YES;
        c = s;
        break;
    }
    case UI_CONTROL_POPUP: case UI_CONTROL_PULLDOWN:
        c = [[UiPopup alloc] initWithFrame:NSZeroRect pullsDown:kind == UI_CONTROL_PULLDOWN];
        break;
    case UI_CONTROL_PUSH: {
        UiPush *b = [UiPush buttonWithTitle:@"" target:nil action:NULL];
        if (how >= 3) { if (@available(macOS 26.0, *)) b.bezelStyle = NSBezelStyleGlass; }
        // AppKit gives the accent color to the button that has Return, but the key itself is the app's.
        if (how == 1 || how == 4) b.bezelColor = NSColor.controlAccentColor;
        if (how == 2) b.hasDestructiveAction = YES;
        c = b;
        break;
    }
    case UI_CONTROL_STEPPER: {
        UiStepper *s = [[UiStepper alloc] init];
        s.minValue = -1.0;
        s.maxValue = 1.0;
        s.valueWraps = NO;
        c = s;
        break;
    }
    case UI_CONTROL_BAR: case UI_CONTROL_SPINNER: {
        NSProgressIndicator *p = [[NSProgressIndicator alloc] init];
        p.style = kind == UI_CONTROL_BAR ? NSProgressIndicatorStyleBar : NSProgressIndicatorStyleSpinning;
        p.minValue = 0.0;
        p.maxValue = UI_CONTROL_STEPS;
        return p;
    }
    default: return nil;
    }
    c.target = target;
    c.action = act;
    return c;
}

static NSImage *control_symbol(NSString *title, CGFloat points) {
    if (![title hasPrefix:@"sf:"]) return nil;
    NSImage *image = [NSImage imageWithSystemSymbolName:[title substringFromIndex:3] accessibilityDescription:nil];
    return [image imageWithSymbolConfiguration:[NSImageSymbolConfiguration configurationWithPointSize:points weight:NSFontWeightRegular]];
}

// Makes a control show `words`: kind, way, value, size, enabled, label and titles, as `View.native` wrote them.
static void show_words(UiControlBox *box, NSString *words) {
    if ([box.words isEqualToString:words]) return;
    NSArray<NSString *> *w = [words componentsSeparatedByString:@"\x1f"];
    if (w.count < 6) return;
    NSArray<NSString *> *was = [box.words componentsSeparatedByString:@"\x1f"];
    NSInteger kind = w[0].integerValue, how = w[1].integerValue;
    if (!box.control || (was.count > 1 && (![was[0] isEqualToString:w[0]] || ![was[1] isEqualToString:w[1]]))) {
        [box.control removeFromSuperview];
        box.control = make_control(kind, how, box);
        if (!box.control) return;
        [box addSubview:box.control];
        was = nil;
    }
    static const NSControlSize sizes[5] = { NSControlSizeMini, NSControlSizeSmall, NSControlSizeRegular, NSControlSizeLarge, 4 };
    NSControlSize size = sizes[MIN(MAX(w[3].integerValue, 0), 4)];
    CGFloat points = size == NSControlSizeMini ? 9 : size == NSControlSizeSmall ? 11 : 13;
    NSArray<NSString *> *titles = [w subarrayWithRange:NSMakeRange(6, w.count - 6)];
    bool retitled = was.count < 6 || ![[was subarrayWithRange:NSMakeRange(5, was.count - 5)] isEqualToArray:[w subarrayWithRange:NSMakeRange(5, w.count - 5)]];
    box.words = words;
    double value = w[2].doubleValue;
    if ([box.control isKindOfClass:NSProgressIndicator.class]) {
        NSProgressIndicator *p = (NSProgressIndicator *)box.control;
        p.controlSize = size;
        p.accessibilityLabel = w[5];
        bool runs = kind == UI_CONTROL_SPINNER || value < 0;
        if (p.indeterminate != runs || !was) { p.indeterminate = runs; if (runs) [p startAnimation:nil]; else [p stopAnimation:nil]; }
        if (!runs) p.doubleValue = value;
        return;
    }
    NSControl *c = (NSControl *)box.control;
    if (c.controlSize != size) c.controlSize = size;
    if (kind != UI_CONTROL_SWITCH && kind != UI_CONTROL_SLIDER && kind != UI_CONTROL_STEPPER) c.font = [NSFont systemFontOfSize:points];
    bool enabled = w[4].integerValue != 0;
    if (c.enabled != enabled) c.enabled = enabled;
    if (kind != UI_CONTROL_CHECKBOX && kind != UI_CONTROL_RADIO && kind != UI_CONTROL_PUSH) c.accessibilityLabel = w[5];
    switch (kind) {
    case UI_CONTROL_SEGMENTS: {
        NSSegmentedControl *s = (NSSegmentedControl *)c;
        if (retitled) {
            s.segmentCount = (NSInteger)titles.count;
            s.segmentDistribution = NSSegmentDistributionFit;
            for (NSUInteger i = 0; i < titles.count; i++) {
                NSImage *image = control_symbol(titles[i], points);
                [s setLabel:image ? @"" : titles[i] forSegment:(NSInteger)i];
                [s setImage:image forSegment:(NSInteger)i];
            }
        }
        if (how != 1 && s.selectedSegment != (NSInteger)value) s.selectedSegment = (NSInteger)value;
        break;
    }
    case UI_CONTROL_SWITCH: {
        NSSwitch *s = (NSSwitch *)c;
        NSControlStateValue on = value != 0 ? NSControlStateValueOn : NSControlStateValueOff;
        if (s.state != on) s.state = on;
        break;
    }
    case UI_CONTROL_CHECKBOX: case UI_CONTROL_RADIO: {
        NSButton *b = (NSButton *)c;
        if (retitled) b.title = w[5];
        b.state = value != 0 ? NSControlStateValueOn : NSControlStateValueOff;
        break;
    }
    case UI_CONTROL_SLIDER:
        if (!box.held) c.doubleValue = value / UI_CONTROL_STEPS;
        break;
    case UI_CONTROL_POPUP: case UI_CONTROL_PULLDOWN: {
        NSPopUpButton *b = (NSPopUpButton *)c;
        if (retitled && !box.held) {
            [b removeAllItems];
            // Items by hand: addItemWithTitle: takes out another one with the same title.
            if (kind == UI_CONTROL_PULLDOWN) [b.menu addItemWithTitle:w[5] action:NULL keyEquivalent:@""];
            for (NSString *t in titles) [b.menu addItemWithTitle:t action:NULL keyEquivalent:@""];
        }
        if (kind == UI_CONTROL_POPUP && !box.held && value < b.numberOfItems) [b selectItemAtIndex:(NSInteger)value];
        break;
    }
    case UI_CONTROL_PUSH:
        if (retitled) {
            NSButton *b = (NSButton *)c;
            NSImage *image = control_symbol(w[5], points);
            b.title = image ? @"" : w[5];
            b.image = image;
            if (image) b.imagePosition = NSImageOnly;
        }
        break;
    default: break;
    }
}

// Begins a frame's controls: whatever `place_control` doesn't see until `end_controls` goes.
static void begin_controls(MacShell *s, uint64_t host) {
    for (int glass = 0; glass < 2; glass++) {
        for (UiControlBox *b in control_host(s, host, glass == 1, false).controls.allValues) b.seen = false;
    }
}

static void place_control(MacShell *s, uint64_t host, const NativePane *p, const uint8_t *words, uint64_t words_n, CGFloat sc) {
    bool on_glass = (p->slot >> 24) == UI_PANE_CONTROL_ON_GLASS;
    uint32_t slot = (UI_PANE_CONTROL << 24) | (p->slot & 0xFFFFFFu);
    UiControlHost *h = control_host(s, host, on_glass, true);
    UiControlBox *box = (UiControlBox *)h.controls[@(slot)];
    if (!box) {
        if (p->words_len == 0u) return;
        box = [[UiControlBox alloc] initWithFrame:NSZeroRect];
        box.wantsLayer = YES;
        box.shellHandle = host;
        box.slot = slot;
        h.controls[@(slot)] = box;
        [h addSubview:box];
    }
    box.seen = true;
    if (p->words_len > 0u && (uint64_t)p->words_at + p->words_len <= words_n) {
        NSString *w = [[NSString alloc] initWithBytes:words + p->words_at length:p->words_len encoding:NSUTF8StringEncoding];
        if (w) show_words(box, w);
    }
    NSRect f = NSMakeRect(p->x * sc, p->y * sc, p->w * sc, p->h * sc), shown = f;
    bool clipped = false;
    if (p->clip_w > 0.0f && p->clip_h > 0.0f) {
        NSRect clip = NSMakeRect(p->clip_x * sc, p->clip_y * sc, p->clip_w * sc, p->clip_h * sc);
        if (!NSContainsRect(clip, f)) { shown = NSIntersectionRect(clip, f); clipped = true; }
    }
    if (box.clipsToBounds != clipped) box.clipsToBounds = clipped;
    if (!NSEqualRects(box.frame, shown)) box.frame = shown;
    NSRect inside = [box.control frameForAlignmentRect:NSMakeRect(f.origin.x - shown.origin.x, f.origin.y - shown.origin.y, f.size.width, f.size.height)];
    if (!NSEqualRects(box.control.frame, inside)) box.control.frame = inside;
    CGFloat alpha = clamp01(p->alpha);
    if (box.alphaValue != alpha) box.alphaValue = alpha;
}

static void end_controls(MacShell *s, uint64_t host) {
    for (int glass = 0; glass < 2; glass++) {
        UiControlHost *h = control_host(s, host, glass == 1, false);
        for (UiControlBox *b in h.controls.allValues) {
            // One that a person holds stays until its loop is over, or AppKit would send to what is gone.
            if (b.seen || b.held) continue;
            [h.controls removeObjectForKey:@(b.slot)];
            [b removeFromSuperview];
        }
        [h layoutSubtreeIfNeeded];
    }
}
