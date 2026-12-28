// AppKit's own controls in a Metal window, one per `View.native_*` node. Included by native_mac.inc.
//
// Blood says what a control shows and where it is, in each frame. AppKit draws it, takes the pointer over it and
// tells VoiceOver about it. What a person does comes back as UI_EV_CONTROL.
enum { UI_CONTROL_SEGMENTS, UI_CONTROL_SWITCH, UI_CONTROL_CHECKBOX, UI_CONTROL_RADIO, UI_CONTROL_SLIDER, UI_CONTROL_POPUP,
    UI_CONTROL_PULLDOWN, UI_CONTROL_PUSH, UI_CONTROL_STEPPER, UI_CONTROL_BAR, UI_CONTROL_SPINNER, UI_CONTROL_SEARCH, UI_CONTROL_DATE,
    UI_CONTROL_CALENDAR, UI_CONTROL_COLOR };
// A slider's and a bar's ends in the wire (`STEPS` in native.blood).
static const double UI_CONTROL_STEPS = 1000000.0;
// Bits of `NativePane.tint` for a control (`PaneInst.of`).
// One `AHEAD` is out of sight and may soon be in it.
enum { UI_CONTROL_FOCUSED = 1u, UI_CONTROL_BARRED = 2u, UI_CONTROL_AHEAD = 4u };

#include "toolbar_look_mac.inc"

// Holds the controls over the content (`panes.controls`), or the ones on glass (`panes.controls.glass`).
static void focus_content(NSWindow *win);
@interface UiControlHost : NSView
@property uint64_t shellHandle;
@property bool onGlass;
@property NSMutableDictionary<NSNumber *, NSView *> *controls;
@property NSMutableDictionary<NSNumber *, NSView *> *spares; // Hidden ones, by the slot they last had.
@property uint64_t turn;                 // Counts frames.
@end

// Cuts a control where it scrolls out of its room.
@interface UiControlBox : NSView
@property NSView *control;
@property NSView *glass;                // The piece of glass that `control` fills, if it brings its own.
@property NSInteger kind, how;          // What `control` was made as.
@property NSData *wanted, *shown;       // The last words of the app, and those that `control` shows, if it is known.
@property NSArray<NSString *> *texts;   // Its label and titles.
@property uint64_t shellHandle;
@property uint32_t slot;
@property bool seen;                    // It is in the frame being placed, or in the last one.
@property bool asked;                   // A person used it, and the app has yet to draw a frame.
@property bool barred;                  // Something around it is disabled.
@property bool focused;                 // It has the app's focus, and so the keyboard.
@property NSString *said;               // The text of a search field that the app knows.
@property bool claims;                  // It took the keyboard, and the app hasn't heard of it yet.
@property NSInteger lit;                // The parts whose symbol has the accent color.
@property NSView *quiet;                // The glass of no size that it is in, over a sidebar.
@property NSString *size;               // Its size and look, as the words have them.
@property CGFloat fitted;               // The width that its segments share, or 0.
@property uint64_t wantedAt;            // The last frame that had it, in sight or near.
@property int holds;                    // AppKit is inside it, so it must stay as it is.
- (void)used:(id)sender;
@end

static void pane_repaint(MacShell *s);
static void share_loop(void);
static void unshare_loop(void);
static void show_words(UiControlBox *box);
static void drop_control(UiControlBox *box);

static bool is_control_host(NSView *v) { return [v isKindOfClass:UiControlHost.class]; }

// The box that `v` is in.
static UiControlBox *control_box(NSView *v) {
    while (v && ![v isKindOfClass:UiControlBox.class]) v = v.superview;
    return (UiControlBox *)v;
}

// While a person holds a control with the mouse, AppKit is in a loop of its own. It `shares` its time, so that the
// window goes on. The app can take the control away meanwhile, or change it, which waits until AppKit is done.
// The app hears that the menu it gave to a control is closed.
static void asked_menu_closed(UiControlBox *box);

static void hold_control(NSView *control, bool shares, void (^act)(void)) {
    __attribute__((objc_precise_lifetime)) NSView *kept = control;
    __attribute__((objc_precise_lifetime)) UiControlBox *box = control_box(kept);
    box.holds++;
    if (shares) share_loop();
    act();
    if (shares) unshare_loop();
    asked_menu_closed(box);
    if (!box || --box.holds > 0) return;
    if (!box.seen) drop_control(box);
    else if (!box.asked && box.shown != box.wanted) show_words(box);
}

// What a key does in a control with the keyboard, or nil. All other keys are the app's: Tab goes on from it, Return and
// Escape are for a dialog, and shortcuts work. AppKit's controls leave their keys to the window, which gets none here.
static SEL control_command(NSView *v, NSEvent *e) {
    UiControlBox *box = control_box(v);
    if (!box || (e.modifierFlags & (NSEventModifierFlagCommand | NSEventModifierFlagControl | NSEventModifierFlagOption))) return nil;
    bool pulls = box.kind == UI_CONTROL_POPUP || box.kind == UI_CONTROL_PULLDOWN;
    SEL does = nil;
    switch (e.keyCode) {
    case kVK_Space: does = box.kind == UI_CONTROL_SLIDER || box.kind == UI_CONTROL_STEPPER ? nil : @selector(performClick:); break;
    case kVK_UpArrow: does = pulls ? @selector(performClick:) : @selector(moveUp:); break;
    case kVK_DownArrow: does = pulls ? @selector(performClick:) : @selector(moveDown:); break;
    case kVK_LeftArrow: does = @selector(moveLeft:); break;
    case kVK_RightArrow: does = @selector(moveRight:); break;
    }
    return does && [v respondsToSelector:does] ? does : nil;
}

// The text a person types in a search field, or nil. AppKit's own editor has the keyboard for it.
static NSTextView *control_editor(NSView *v) {
    return [v isKindOfClass:NSTextView.class] && ((NSTextView *)v).fieldEditor && control_box(v) ? (NSTextView *)v : nil;
}

// The editor has every key that writes, moves the caret or edits, and all of them while an input method composes. Tab
// and Return are the app's, and so are shortcuts.
static bool editor_takes_key(NSTextView *editor, NSEvent *e) {
    if (editor.hasMarkedText) return true;
    int32_t named = named_key_code(e.keyCode);
    if (named >= UI_KEY_F1 && named <= UI_KEY_F12) return false;
    switch (e.keyCode) { case kVK_Tab: case kVK_Return: case kVK_ANSI_KeypadEnter: return false; }
    return !(e.modifierFlags & NSEventModifierFlagCommand) || is_editing_chord(e) || e.keyCode == kVK_Delete
        || e.keyCode == kVK_LeftArrow || e.keyCode == kVK_RightArrow;
}

// A date has the arrows, and what a person can type in its field.
static bool date_takes_key(NSEvent *e) {
    if (e.modifierFlags & (NSEventModifierFlagCommand | NSEventModifierFlagControl)) return false;
    if (e.keyCode == kVK_Delete) return true;
    if (e.keyCode >= kVK_LeftArrow && e.keyCode <= kVK_UpArrow) return true;
    uint32_t c = first_scalar(e.characters);
    return c > 32u && c != 127u && c < 0xF700u;
}

static bool control_takes_key(NSView *v, NSEvent *e) {
    NSTextView *editor = control_editor(v);
    if (!editor && [v isKindOfClass:NSDatePicker.class]) return date_takes_key(e);
    return editor ? editor_takes_key(editor, e) : control_command(v, e) != nil;
}

// It has the keyboard only when the app's focus is on it, so a click leaves a text field its caret, as in any Mac app.
#define UI_CONTROL_MANNERS \
    - (BOOL)mouseDownCanMoveWindow { return NO; } \
    - (BOOL)acceptsFirstResponder { return control_box(self).focused && self.enabled; } \
    - (void)keyDown:(NSEvent *)e { \
        SEL does = control_command(self, e); \
        if (!does) { [super keyDown:e]; return; } \
        hold_control(self, false, ^{ [NSApp sendAction:does to:self from:nil]; }); \
    } \
    - (BOOL)accessibilityPerformPress { \
        __block BOOL did = NO; \
        hold_control(self, false, ^{ did = [super accessibilityPerformPress]; }); \
        return did; \
    } \
    - (BOOL)accessibilityPerformShowMenu { \
        __block BOOL did = NO; \
        hold_control(self, false, ^{ did = [super accessibilityPerformShowMenu]; }); \
        return did; \
    }
#define UI_TRACKING_CONTROL(Name, Super) \
    @interface Name : Super @end \
    @implementation Name \
    UI_CONTROL_MANNERS \
    - (void)mouseDown:(NSEvent *)e { hold_control(self, true, ^{ [super mouseDown:e]; }); } \
    @end
// The part of segments at a point of a mouse event, or -1.
static NSInteger part_at(NSSegmentedControl *s, NSEvent *e) {
    NSPoint at = [s.window convertPointToScreen:e.locationInWindow];
    NSArray *parts = s.cell.accessibilityChildren;
    if (parts.count != (NSUInteger)s.segmentCount) return s.segmentCount == 1 ? 0 : -1;
    for (NSUInteger i = 0; i < parts.count; i++) {
        NSRect r = [parts[i] accessibilityFrame];
        if (at.x >= NSMinX(r) && at.x < NSMaxX(r)) return (NSInteger)i;
    }
    return -1;
}

@interface UiSegments : NSSegmentedControl @end
@implementation UiSegments
UI_CONTROL_MANNERS
- (void)mouseDown:(NSEvent *)e {
    // AppKit opens the menu of a part on the press only if the control does nothing else.
    NSInteger part = part_at(self, e);
    SEL act = self.action;
    bool opens = part >= 0 && [self menuForSegment:part] != nil;
    hold_control(self, true, ^{
        if (opens) self.action = NULL;
        [super mouseDown:e];
        if (opens) self.action = act;
    });
}
@end
UI_TRACKING_CONTROL(UiSwitch, NSSwitch)
UI_TRACKING_CONTROL(UiPush, NSButton)
UI_TRACKING_CONTROL(UiSlider, NSSlider)
UI_TRACKING_CONTROL(UiPopup, NSPopUpButton)
UI_TRACKING_CONTROL(UiStepper, NSStepper)
UI_TRACKING_CONTROL(UiWell, NSColorWell)

// Like a text field, it takes the keyboard on a click: a person types in it.
@interface UiDate : NSDatePicker @end

// A date goes to Blood as minutes since 2001 by the clock on the wall, so no time zone changes what a person chose.
static NSCalendar *wall_calendar(bool utc) {
    NSCalendar *c = [NSCalendar calendarWithIdentifier:NSCalendarIdentifierGregorian];
    c.timeZone = utc ? [NSTimeZone timeZoneForSecondsFromGMT:0] : NSTimeZone.localTimeZone;
    return c;
}
static NSDate *same_on_wall(NSDate *d, bool from_utc) {
    NSCalendarUnit all = NSCalendarUnitEra | NSCalendarUnitYear | NSCalendarUnitMonth | NSCalendarUnitDay | NSCalendarUnitHour | NSCalendarUnitMinute;
    NSDateComponents *parts = [wall_calendar(from_utc) components:all fromDate:d];
    return [wall_calendar(!from_utc) dateFromComponents:parts] ?: d;
}
static int64_t minutes_of(NSDate *d) { return (int64_t)floor(same_on_wall(d, false).timeIntervalSinceReferenceDate / 60.0); }
static NSDate *date_of(int64_t minutes) { return same_on_wall([NSDate dateWithTimeIntervalSinceReferenceDate:(double)minutes * 60.0], true); }

// 0xRRGGBBAA in sRGB.
static uint32_t bits_of(NSColor *color) {
    NSColor *c = [color colorUsingColorSpace:NSColorSpace.sRGBColorSpace];
    if (!c) return 0xFFu;
    CGFloat all[4] = { c.redComponent, c.greenComponent, c.blueComponent, c.alphaComponent };
    uint32_t bits = 0u;
    for (int i = 0; i < 4; i++) bits = bits << 8 | (uint32_t)lround(MIN(MAX(all[i], 0.0), 1.0) * 255.0);
    return bits;
}

// Its editor is AppKit's, so input methods, accents, dictation and the menu of a click on the right work in it.
@interface UiSearch : NSSearchField <NSSearchFieldDelegate>
@end

// Asks the app for the items of a menu that is about to open (menu_mac.inc).
static void ask_for_menu(NSMenu *menu, UiControlBox *box, NSInteger part);
static void asked_menu_lights(NSMenu *menu, NSMenuItem *item);

@implementation UiControlBox
- (void)tell:(HostEvent)event {
    BORROW_SHELL(s, self.shellHandle);
    if (!s) return;
    if (event.kind == UI_EV_CONTROL) event.a = (int32_t)self.slot;
    event.t_ns = shell_now_ns(s);
    (void)inbox_push(s, event);
    pane_repaint(s);
}
// A click brought the caret, and the app's focus follows it.
- (BOOL)took_keys {
    if (self.focused || self.claims) return YES;
    self.claims = true;
    [self tell:(HostEvent){ .kind = UI_EV_CONTROL, .mods = UI_CONTROL_TOOK_KEYS }];
    return YES;
}
// Sends the text of a search field, if the app doesn't have it yet. Nothing is sent while an input method composes.
- (void)typed:(NSSearchField *)field {
    if (((NSTextView *)field.currentEditor).hasMarkedText || [field.stringValue isEqualToString:self.said]) return;
    self.said = [field.stringValue copy];
    self.shown = nil;
    self.asked = true;
    NSData *text = [self.said dataUsingEncoding:NSUTF8StringEncoding];
    BORROW_SHELL(s, self.shellHandle);
    if (!s) return;
    pthread_mutex_lock(&s->mu);
    uint32_t n = ui_ime_commit_queue_push(&s->ime_commits, text.bytes, text.length);
    // A full queue means that the app has much older texts to read, and the next letter brings this one too.
    bool full = n == 0u && text.length > 0u;
    HostEvent event = { .kind = UI_EV_CONTROL_TEXT, .mods = n, .a = (int32_t)self.slot, .t_ns = shell_now_ns(s) };
    if (full) self.said = nil;
    else if (!inbox_push_locked(s, event) && n > 0u) ui_ime_commit_queue_unpush(&s->ime_commits);
    pthread_mutex_unlock(&s->mu);
    pane_repaint(s);
}
- (BOOL)isFlipped { return YES; }
- (BOOL)mouseDownCanMoveWindow { return NO; }
- (NSView *)hitTest:(NSPoint)p {
    NSView *v = [super hitTest:p];
    // What is in glass of no size is outside of it.
    if (self.quiet && !self.hidden && NSPointInRect(p, self.frame)) v = [self.control hitTest:[self.control.superview convertPoint:p fromView:self.superview]];
    // Progress takes no clicks, so they are for what it lies on.
    return v == self || [self.control isKindOfClass:NSProgressIndicator.class] ? nil : v;
}
- (void)used:(id)sender {
    int64_t value = 0;
    if ([sender isKindOfClass:NSSegmentedControl.class]) {
        NSSegmentedControl *c = sender;
        if (c.trackingMode == NSSegmentSwitchTrackingSelectAny) {
            for (NSInteger i = 0; i < MIN(c.segmentCount, 31); i++) if ([c isSelectedForSegment:i]) value |= (int64_t)1 << i;
        } else value = c.selectedSegment;
    }
    else if ([sender isKindOfClass:NSSwitch.class]) value = ((NSSwitch *)sender).state == NSControlStateValueOn;
    else if ([sender isKindOfClass:NSPopUpButton.class]) {
        NSPopUpButton *b = sender;
        value = b.pullsDown ? b.indexOfSelectedItem - 1 : b.indexOfSelectedItem;
    } else if (self.kind == UI_CONTROL_PUSH) {
        // It has nothing to say but that it was pressed. AppKit turns its state over with each press all the same.
        ((NSButton *)sender).state = NSControlStateValueOff;
    } else if ([sender isKindOfClass:NSButton.class]) value = ((NSButton *)sender).state == NSControlStateValueOn;
    else if ([sender isKindOfClass:NSStepper.class]) {
        NSStepper *s = sender;
        value = s.doubleValue > 0.0 ? 1 : -1;
        s.doubleValue = 0.0;
    } else if ([sender isKindOfClass:NSDatePicker.class]) value = minutes_of(((NSDatePicker *)sender).dateValue);
    else if ([sender isKindOfClass:NSColorWell.class]) value = (int32_t)bits_of(((NSColorWell *)sender).color);
    else if ([sender isKindOfClass:NSSlider.class]) value = llround(((NSSlider *)sender).doubleValue * UI_CONTROL_STEPS);
    // It may show something else now than the app says, so the next frame sets it, also when the app said no.
    self.shown = nil;
    self.asked = true;
    [self tell:(HostEvent){ .kind = UI_EV_CONTROL, .b = (int32_t)value }];
}
@end

// The menu of a button or a part of segments. The app makes it anew each time it opens.
@interface UiAskedMenu : NSMenu <NSMenuDelegate>
@property (weak) UiControlBox *box;
@property NSInteger part;
@end
@implementation UiAskedMenu
// A pull-down button has itself as the first item.
- (NSInteger)own { return self.box.kind == UI_CONTROL_PULLDOWN ? 1 : 0; }
- (void)menuNeedsUpdate:(NSMenu *)menu {
    UiControlBox *box = self.box;
    if (menu != self || box.holds == 0) return;
    while (self.numberOfItems > self.own) [self removeItemAtIndex:self.own];
    ask_for_menu(self, box, self.part);
}
- (void)menuWillOpen:(NSMenu *)menu { if (menu == self && self.numberOfItems <= self.own) [self cancelTrackingWithoutAnimation]; }
- (void)menu:(NSMenu *)menu willHighlightItem:(NSMenuItem *)item { asked_menu_lights(menu, item); }
@end

@implementation UiDate
- (BOOL)mouseDownCanMoveWindow { return NO; }
// AppKit gives it no click that only brings its window to the front. A window of a script or a test is never in front.
- (BOOL)acceptsFirstMouse:(NSEvent *)e { return getenv("GIFTAPFEL_BACKGROUND") != NULL || [super acceptsFirstMouse:e]; }
- (void)mouseDown:(NSEvent *)e { hold_control(self, true, ^{ [super mouseDown:e]; }); }
- (BOOL)becomeFirstResponder {
    if (![super becomeFirstResponder]) return NO;
    UiControlBox *box = control_box(self);
    return box ? [box took_keys] : YES;
}
@end

@implementation UiSearch
- (BOOL)mouseDownCanMoveWindow { return NO; }
- (void)mouseDown:(NSEvent *)e { hold_control(self, true, ^{ [super mouseDown:e]; }); }
- (BOOL)becomeFirstResponder { return [super becomeFirstResponder] && [control_box(self) took_keys]; }
- (void)controlTextDidChange:(NSNotification *)n { (void)n; [control_box(self) typed:self]; }
- (void)changed:(id)sender { (void)sender; [control_box(self) typed:self]; }
- (BOOL)control:(NSControl *)c textView:(NSTextView *)editor doCommandBySelector:(SEL)command {
    (void)c;
    if (command != @selector(cancelOperation:)) return NO;
    // Escape empties it and gives the keyboard back. In between the app hears the key itself, while its focus is still here:
    // an empty text can also be the last letter deleted, and an empty field has no text to send.
    UiControlBox *box = control_box(self);
    editor.string = @"";
    self.stringValue = @"";
    [box typed:self];
    [box tell:(HostEvent){ .kind = 7u, .a = UI_KEY_ESCAPE }];
    box.focused = false;
    box.claims = false;
    [box tell:(HostEvent){ .kind = UI_EV_CONTROL, .mods = UI_CONTROL_LEFT_KEYS }];
    focus_content(self.window);
    return YES;
}
@end

@implementation UiControlHost
- (BOOL)isFlipped { return YES; }
- (BOOL)mouseDownCanMoveWindow { return NO; }
- (NSView *)hitTest:(NSPoint)p {
    NSView *v = [super hitTest:p];
    if (v == self || !v) return nil;
    // A toolbar over the content and glass take what is on them.
    if (!self.onGlass) {
        for (NSView *h in self.superview.subviews) {
            if (!is_pane_host(h) || ![h.identifier isEqualToString:@"panes.over"]) continue;
            for (UiNativePane *pane in ((UiPaneHost *)h).panes.allValues) {
                if (NSPointInRect([h convertPoint:p fromView:self.superview], pane.frame)) return nil;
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
    h.spares = [NSMutableDictionary dictionary];
    // Metal view, controls, blur and glass, controls on glass, then what Metal draws on glass.
    UiPaneHost *over = pane_host(s, true, on_glass);
    [root addSubview:h positioned:NSWindowAbove relativeTo:on_glass ? over : s->metal_view];
    return h;
}

static NSColor *pane_tint(uint32_t c);
// A button that shows only its symbol or title, until the pointer is over it.
static void make_flat(NSButton *b) {
    b.bezelStyle = NSBezelStyleAccessoryBar;
    b.showsBorderOnlyWhileMouseInside = YES;
}
static NSView *make_control(NSInteger kind, NSInteger how, id target) {
    NSControl *c = nil;
    SEL act = @selector(used:);
    switch (kind) {
    case UI_CONTROL_SEGMENTS: {
        UiSegments *s = [[UiSegments alloc] init];
        s.trackingMode = how == 1 ? NSSegmentSwitchTrackingMomentary
            : how == 2 ? NSSegmentSwitchTrackingSelectAny : NSSegmentSwitchTrackingSelectOne;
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
    case UI_CONTROL_POPUP: case UI_CONTROL_PULLDOWN: {
        UiPopup *b = [[UiPopup alloc] initWithFrame:NSZeroRect pullsDown:kind == UI_CONTROL_PULLDOWN];
        if (how >= 2) {
            // Its menu is the app's, and it shows a symbol: the first item. Odd ones have no arrow, 4 and 5 are flat, and 6
            // and 7 of glass.
            UiAskedMenu *m = [[UiAskedMenu alloc] initWithTitle:@""];
            m.box = target;
            m.delegate = m;
            [m addItemWithTitle:@"" action:NULL keyEquivalent:@""];
            b.menu = m;
            b.altersStateOfSelectedItem = NO;
            if (how == 4 || how == 5) make_flat(b);
            if (how & 1) ((NSPopUpButtonCell *)b.cell).arrowPosition = NSPopUpNoArrow;
        }
        if (how == 1) {
            // As in a row of a form: only the words, at the end of their room.
            b.bordered = NO;
            b.contentTintColor = NSColor.secondaryLabelColor;
        }
        c = b;
        break;
    }
    case UI_CONTROL_PUSH: {
        UiPush *b = [UiPush buttonWithTitle:@"" target:nil action:NULL];
        if (how == 3 || how == 4) { if (@available(macOS 26.0, *)) b.bezelStyle = NSBezelStyleGlass; }
        if (how == 5) make_flat(b);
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
    case UI_CONTROL_DATE: case UI_CONTROL_CALENDAR: {
        UiDate *d = [[UiDate alloc] init];
        bool month = kind == UI_CONTROL_CALENDAR;
        d.datePickerStyle = month ? NSDatePickerStyleClockAndCalendar : NSDatePickerStyleTextFieldAndStepper;
        d.datePickerElements = (month || how != 1 ? NSDatePickerElementFlagYearMonthDay : 0) | (!month && how >= 1 ? NSDatePickerElementFlagHourMinute : 0);
        if (month) { d.bordered = NO; d.drawsBackground = NO; }
        c = d;
        break;
    }
    case UI_CONTROL_COLOR: {
        UiWell *w = [[UiWell alloc] init];
        w.colorWellStyle = (how & 3) == 1 ? NSColorWellStyleMinimal : (how & 3) == 2 ? NSColorWellStyleExpanded : NSColorWellStyleDefault;
        if (@available(macOS 14.0, *)) w.supportsAlpha = (how & 4) != 0;
        c = w;
        break;
    }
    case UI_CONTROL_SEARCH: {
        UiSearch *f = [[UiSearch alloc] init];
        f.delegate = f;
        // The button that empties it sends this, and no notification.
        f.target = f;
        f.action = @selector(changed:);
        f.sendsSearchStringImmediately = YES;
        return f;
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

// The symbol in a title such as "sf:chevron.left Back". What comes after its name is for VoiceOver.
static NSString *symbol_name(NSString *title) {
    return [[title substringFromIndex:3] componentsSeparatedByString:@" "].firstObject;
}

// What VoiceOver says for a title: a symbol's own words, else its name in the person's language, where macOS has one.
static NSString *spoken_title(NSString *title) {
    if (![title hasPrefix:@"sf:"]) return title;
    NSString *name = symbol_name(title);
    if (title.length > name.length + 4) return [title substringFromIndex:name.length + 4];
    NSString *known = [NSImage imageWithSystemSymbolName:name accessibilityDescription:nil].accessibilityDescription;
    return known.length > 0 ? known : [name stringByReplacingOccurrencesOfString:@"." withString:@" "];
}

// Whether a control on a toolbar is a piece of glass, as NSToolbar makes them. Without the look of a toolbar only
// segments are: a button would lie on the glass with its own gray.
static bool wants_glass(NSInteger kind, NSInteger how) {
    if (glass_fallback_forced()) return false;
    if (kind == UI_CONTROL_SEGMENTS) return true;
    return has_toolbar_look() && (kind == UI_CONTROL_SEARCH || ((kind == UI_CONTROL_POPUP || kind == UI_CONTROL_PULLDOWN) && (how == 0 || how >= 6)) || (kind == UI_CONTROL_PUSH && how == 3));
}

// Without the look of a toolbar, segments have the role of tabs: AppKit then draws them with plain light instead of the
// accent color. Before macOS 27 no role says so.
static NSView *glass_around(NSControl *c) {
    if (@available(macOS 26.0, *)) {
        bool exact = has_toolbar_look();
        UiBarGlass *g = [[UiBarGlass alloc] initWithFrame:NSMakeRect(0, 0, 36, 36)];
        if ([c isKindOfClass:NSSegmentedControl.class]) ((NSSegmentedControl *)c).segmentDistribution = NSSegmentDistributionFill;
        else if ([c isKindOfClass:UiPush.class]) ((NSButton *)c).bezelStyle = NSBezelStylePush;
#if __MAC_OS_X_VERSION_MAX_ALLOWED >= 270000
        if (@available(macOS 27.0, *)) {
            if (!exact) ((NSSegmentedControl *)c).role = NSSegmentedControlRoleTabs;
            g.effectIsInteractive = YES;
        }
#endif
        g.contentView = c;
        return g;
    }
    return nil;
}

// The symbol of a title, or nil. With `points` 0 the control gives it its size.
static NSImage *control_symbol(NSString *title, CGFloat points) {
    if (![title hasPrefix:@"sf:"]) return nil;
    NSImage *image = [NSImage imageWithSystemSymbolName:symbol_name(title) accessibilityDescription:spoken_title(title)];
    if (points <= 0) return image;
    return [image imageWithSymbolConfiguration:[NSImageSymbolConfiguration configurationWithPointSize:points weight:NSFontWeightRegular]];
}

// Makes a control show what the app wants: kind, way, value, size, flags (1 enabled, 2 right to left), label and
// titles, as `View.native` wrote them. The flags from 4 on are parts of segments that are off, and those from bit 33 on
// parts whose symbol has the accent color.
static bool lit_part(NSInteger flags, NSUInteger i) { return i < 24 && (flags >> (33 + i)) & 1; }
static NSImage *colored_symbol(NSImage *image, NSColor *color) {
    if (!color || !image) return image;
    // A palette of one color would apply its alpha twice, and this alone would make some layers of a symbol fainter.
    NSImageSymbolConfiguration *paint = [[NSImageSymbolConfiguration configurationWithHierarchicalColor:color]
        configurationByApplyingConfiguration:[NSImageSymbolConfiguration configurationPreferringMonochrome]];
    // A configuration replaces the one before, which has the size.
    NSImageSymbolConfiguration *was = image.symbolConfiguration;
    return [image imageWithSymbolConfiguration:was ? [was configurationByApplyingConfiguration:paint] : paint];
}

// The size of a control may have more after it: the points of its symbol, its color, and whether the words of a symbol
// stand beside it.
typedef struct { CGFloat points; uint32_t color; bool titled; } UiButtonLook;
static UiButtonLook button_look(NSString *size) {
    NSArray<NSString *> *all = [size componentsSeparatedByString:@","];
    if (all.count < 4) return (UiButtonLook){ 0 };
    return (UiButtonLook){ .points = all[1].doubleValue, .color = (uint32_t)all[2].longLongValue, .titled = all[3].boolValue };
}

// Gives a button its symbol and title. `item` is the one that a pull-down button shows.
static void dress_button(NSButton *b, NSMenuItem *item, NSString *title, UiButtonLook look, NSColor *color, CGFloat points, bool round) {
    b.imageHugsTitle = YES;
    NSImage *image = control_symbol(title, look.points > 0 ? look.points : points);
    NSString *words = !image ? title : look.titled ? spoken_title(title) : @"";
    // A color by itself doesn't get faint when the button is off.
    if (color && !b.enabled) color = [color colorWithAlphaComponent:0.35 * color.alphaComponent];
    image = colored_symbol(image, color);
    if (item) { item.title = words; item.image = image; } else { b.title = words; b.image = image; }
    if (color && words.length > 0) {
        NSAttributedString *colored = [[NSAttributedString alloc] initWithString:words attributes:@{ NSForegroundColorAttributeName: color, NSFontAttributeName: b.font }];
        if (item) item.attributedTitle = colored; else b.attributedTitle = colored;
    }
    b.imagePosition = !image ? NSNoImage : words.length > 0 ? NSImageLeading : NSImageOnly;
    b.toolTip = image && words.length == 0 ? spoken_title(title) : nil;
    if (@available(macOS 26.0, *)) b.borderShape = !round ? NSControlBorderShapeAutomatic : image && words.length == 0 ? NSControlBorderShapeCircle : NSControlBorderShapeCapsule;
}
static void show_words(UiControlBox *box) {
    NSArray<NSString *> *w = [[[NSString alloc] initWithData:box.wanted encoding:NSUTF8StringEncoding] componentsSeparatedByString:@"\x1f"];
    if (w.count < 6) return;
    // Of segments, `how` says from bit 8 on which parts open a menu, and from bit 32 on which of them have an arrow.
    NSInteger kind = w[0].integerValue, all = w[1].integerValue, how = all & 0xFF, flags = w[4].integerValue;
    // The size of what stands on a toolbar.
    bool in_bar = w[3].integerValue == 4 && ((UiControlHost *)box.superview).onGlass && wants_glass(kind, how);
    // A pull-down button has no glass of its own anywhere.
    in_bar = in_bar || (kind == UI_CONTROL_PULLDOWN && how >= 6 && wants_glass(kind, how));
    bool fresh = !box.control || box.kind != kind || box.how != all || in_bar != (box.glass != nil);
    if (fresh) {
        if (box.holds > 0) return;
        [box.glass ?: box.control removeFromSuperview];
        box.glass = nil;
        [box.quiet removeFromSuperview];
        box.quiet = nil;
        box.control = make_control(kind, how, box);
        box.kind = kind;
        box.how = all;
        box.texts = nil;
        if (!box.control) return;
        if (in_bar) box.glass = glass_around((NSControl *)box.control);
        [box addSubview:box.glass ?: box.control];
    }
    static const NSControlSize sizes[5] = { NSControlSizeMini, NSControlSizeSmall, NSControlSizeRegular, NSControlSizeLarge, 4 };
    NSControlSize size = sizes[MIN(MAX(w[3].integerValue, 0), 4)];
    CGFloat points = size == NSControlSizeMini ? 9 : size == NSControlSizeSmall ? 11 : 13;
    NSArray<NSString *> *texts = [w subarrayWithRange:NSMakeRange(5, w.count - 5)];
    NSArray<NSString *> *titles = [texts subarrayWithRange:NSMakeRange(1, texts.count - 1)];
    double value = w[2].doubleValue;
    // An open menu and a slider's thumb are the person's until they let go.
    bool pulls = kind == UI_CONTROL_POPUP || kind == UI_CONTROL_PULLDOWN;
    bool waits = box.holds > 0 && (pulls || kind == UI_CONTROL_SLIDER);
    box.shown = waits ? nil : box.wanted;
    NSUserInterfaceLayoutDirection way = flags & 2 ? NSUserInterfaceLayoutDirectionRightToLeft : NSUserInterfaceLayoutDirectionLeftToRight;
    if (box.control.userInterfaceLayoutDirection != way) box.control.userInterfaceLayoutDirection = way;
    if ([box.control isKindOfClass:NSProgressIndicator.class]) {
        NSProgressIndicator *p = (NSProgressIndicator *)box.control;
        if (p.controlSize != size) p.controlSize = size;
        p.accessibilityLabel = w[5];
        bool runs = kind == UI_CONTROL_SPINNER || value < 0;
        if (p.indeterminate != runs || fresh) { p.indeterminate = runs; if (runs) [p startAnimation:nil]; else [p stopAnimation:nil]; }
        if (!runs) p.doubleValue = value;
        return;
    }
    NSControl *c = (NSControl *)box.control;
    bool enabled = (flags & 1) && !box.barred, turned = c.enabled != enabled;
    if (turned) c.enabled = enabled;
    UiButtonLook look = button_look(w[3]);
    NSColor *color = pane_tint(look.color) ?: (lit_part(flags, 0) && kind != UI_CONTROL_SEGMENTS ? NSColor.controlAccentColor : nil);
    CGFloat symbol_points = !in_bar ? points : has_toolbar_look() ? 0 : 17;
    bool resized = fresh || c.controlSize != size;
    bool retitled = !waits && (resized || ![box.texts isEqualToArray:texts] || box.lit != flags >> 33 || ![box.size isEqualToString:w[3]] || (turned && color));
    if (c.controlSize != size) c.controlSize = size;
    if (resized && kind != UI_CONTROL_SWITCH && kind != UI_CONTROL_SLIDER && kind != UI_CONTROL_STEPPER && kind != UI_CONTROL_COLOR && kind != UI_CONTROL_CALENDAR) c.font = [NSFont systemFontOfSize:points];
    if (retitled) { box.texts = texts; box.lit = flags >> 33; box.size = w[3]; }
    if (retitled) c.accessibilityLabel = spoken_title(w[5]);
    switch (kind) {
    case UI_CONTROL_SEGMENTS: {
        NSSegmentedControl *s = (NSSegmentedControl *)c;
        if (retitled) {
            box.fitted = 0;
            s.segmentCount = (NSInteger)titles.count;
            if (!box.glass) s.segmentDistribution = NSSegmentDistributionFit;
            for (NSUInteger i = 0; i < titles.count; i++) {
                NSImage *image = control_symbol(titles[i], !in_bar ? points : has_toolbar_look() ? 0 : 17);
                bool symbol = [titles[i] hasPrefix:@"sf:"], menu = i < 24 && (all >> (i + 8)) & 1;
                if (lit_part(flags, i)) image = colored_symbol(image, NSColor.controlAccentColor);
                [s setLabel:symbol ? @"" : titles[i] forSegment:(NSInteger)i];
                [s setImage:image forSegment:(NSInteger)i];
                [s setToolTip:symbol ? spoken_title(titles[i]) : nil forSegment:(NSInteger)i];
                if (menu && ![s menuForSegment:(NSInteger)i]) {
                    UiAskedMenu *m = [[UiAskedMenu alloc] initWithTitle:@""];
                    m.box = box;
                    m.part = (NSInteger)i;
                    m.delegate = m;
                    [s setMenu:m forSegment:(NSInteger)i];
                }
                [s setShowsMenuIndicator:menu && (all >> (i + 32)) & 1 forSegment:(NSInteger)i];
            }
        }
        for (NSInteger i = 0; i < MIN(s.segmentCount, 31); i++) {
            BOOL on = !((flags >> (i + 2)) & 1);
            if ([s isEnabledForSegment:i] != on) [s setEnabled:on forSegment:i];
        }
        if (how == 2) {
            for (NSInteger i = 0; i < MIN(s.segmentCount, 31); i++) {
                BOOL on = ((int64_t)value >> i) & 1;
                if ([s isSelectedForSegment:i] != on) [s setSelected:on forSegment:i];
            }
        } else if (how != 1 && s.selectedSegment != (NSInteger)value) s.selectedSegment = (NSInteger)value;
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
        if (!waits) c.doubleValue = value / UI_CONTROL_STEPS;
        if (retitled) ((NSSlider *)c).trackFillColor = color;
        break;
    case UI_CONTROL_POPUP: case UI_CONTROL_PULLDOWN: {
        NSPopUpButton *b = (NSPopUpButton *)c;
        if (how >= 2) {
            if (retitled) dress_button(b, [b.menu itemAtIndex:0], w[5], look, color, symbol_points, !in_bar && how >= 4 && (how & 1));
            break;
        }
        if (retitled) {
            [b removeAllItems];
            b.menu.userInterfaceLayoutDirection = way;
            if (how == 1) b.alignment = flags & 2 ? NSTextAlignmentLeft : NSTextAlignmentRight;
            // Items by hand: addItemWithTitle: takes out another one with the same title.
            if (kind == UI_CONTROL_PULLDOWN) [b.menu addItemWithTitle:w[5] action:NULL keyEquivalent:@""];
            for (NSString *t in titles) [b.menu addItemWithTitle:t action:NULL keyEquivalent:@""];
        }
        if (kind == UI_CONTROL_POPUP && !waits && value < b.numberOfItems) [b selectItemAtIndex:(NSInteger)value];
        break;
    }
    case UI_CONTROL_DATE: case UI_CONTROL_CALENDAR: {
        NSDatePicker *d = (NSDatePicker *)c;
        if (box.holds == 0 && minutes_of(d.dateValue) != (int64_t)value) d.dateValue = date_of((int64_t)value);
        break;
    }
    case UI_CONTROL_COLOR: {
        NSColorWell *well = (NSColorWell *)c;
        uint32_t bits = (uint32_t)value;
        // The Colors window has finer colors than these, which stay as long as they are the same here.
        if (bits_of(well.color) != bits) well.color = pane_tint(bits) ?: [pane_tint(bits | 0xFFu) colorWithAlphaComponent:0];
        break;
    }
    case UI_CONTROL_SEARCH: {
        NSSearchField *f = (NSSearchField *)c;
        NSString *text = titles.count > 0 ? titles[0] : @"", *hint = titles.count > 1 ? titles[1] : @"";
        if (![f.placeholderString isEqualToString:hint]) f.placeholderString = hint;
        box.said = text;
        if (((NSTextView *)f.currentEditor).hasMarkedText || [f.stringValue isEqualToString:text]) break;
        f.stringValue = text;
        f.currentEditor.selectedRange = NSMakeRange(text.length, 0);
        break;
    }
    case UI_CONTROL_PUSH:
        if (retitled) {
            NSButton *b = (NSButton *)c;
            // The color of the default button is around its title.
            bool filled = how == 1 || how == 4;
            if (filled) b.bezelColor = color ?: NSColor.controlAccentColor;
            dress_button(b, nil, w[5], look, filled ? nil : color, symbol_points, !in_bar && how >= 3);
        }
        break;
    default: break;
    }
}

// The keyboard goes back to the app's content.
static void focus_content(NSWindow *win) {
    for (NSView *v in win.contentView.subviews) if ([v isKindOfClass:UiMetalView.class]) [win makeFirstResponder:v];
}

static UiControlBox *box_with_keys(NSWindow *win) {
    NSResponder *r = win.firstResponder;
    return [r isKindOfClass:NSView.class] ? control_box((NSView *)r) : nil;
}

// AppKit takes milliseconds to make a control and to take it down, which a page that scrolls has no time for. So one
// that leaves is only hidden, and comes back for its own node or for one that looks like it.
enum { UI_CONTROL_SPARES = 600 };
static void turn_spinner(UiControlBox *box, bool on) {
    if (![box.control isKindOfClass:NSProgressIndicator.class] || !((NSProgressIndicator *)box.control).indeterminate) return;
    if (on) [(NSProgressIndicator *)box.control startAnimation:nil]; else [(NSProgressIndicator *)box.control stopAnimation:nil];
}

// How many of the bytes say what a control is and shows, apart from its label and titles.
static uint64_t look_length(const uint8_t *words, uint64_t n) {
    int parts = 0;
    for (uint64_t i = 0; i < n; i++) if (words[i] == 0x1fu && ++parts == 5) return i;
    return n;
}
static UiControlBox *spare_control(UiControlHost *h, uint32_t slot, const uint8_t *words, uint64_t n) {
    UiControlBox *box = (UiControlBox *)h.spares[@(slot)];
    uint64_t look = look_length(words, n);
    if (!box && look < n) {
        for (UiControlBox *b in h.spares.allValues) {
            // One that is near is for its own node.
            if (b.wantedAt + 1u >= h.turn || b.wanted.length <= look || memcmp(b.wanted.bytes, words, look + 1u) != 0) continue;
            box = b;
            break;
        }
    }
    if (!box) return nil;
    [h.spares removeObjectForKey:@(box.slot)];
    box.slot = slot;
    box.hidden = NO;
    turn_spinner(box, true);
    return box;
}

// Hides a control that left, and lets go of the one that nobody wanted for longest if there are too many.
static void spare(UiControlHost *h, UiControlBox *box) {
    // The Colors window no longer has anything to do with it.
    if ([box.control isKindOfClass:NSColorWell.class]) [(NSColorWell *)box.control deactivate];
    turn_spinner(box, false);
    box.hidden = YES;
    h.spares[@(box.slot)] = box;
    if (h.spares.count <= UI_CONTROL_SPARES) return;
    UiControlBox *oldest = nil;
    for (UiControlBox *b in h.spares.allValues) if (!oldest || b.wantedAt < oldest.wantedAt) oldest = b;
    if (oldest.wantedAt == h.turn) return;
    [h.spares removeObjectForKey:@(oldest.slot)];
    [oldest removeFromSuperview];
}

static void drop_control(UiControlBox *box) {
    NSWindow *win = box.window;
    bool had_keys = win && box_with_keys(win) == box;
    UiControlHost *h = (UiControlHost *)box.superview;
    if (is_control_host(h) && h.controls[@(box.slot)] == box) [h.controls removeObjectForKey:@(box.slot)];
    if (had_keys) focus_content(win);
    if (is_control_host(h) && box.control) spare(h, box); else [box removeFromSuperview];
}

// Begins a frame's controls: whatever `place_control` doesn't see until `end_controls` goes.
static void begin_controls(MacShell *s, uint64_t host) {
    for (int glass = 0; glass < 2; glass++) {
        UiControlHost *h = control_host(s, host, glass == 1, false);
        h.turn++;
        for (UiControlBox *b in h.controls.allValues) { b.seen = false; b.focused = false; }
    }
}

static UiControlBox *place_control(MacShell *s, uint64_t host, const NativePane *p, const uint8_t *words, uint64_t words_n, CGFloat sc) {
    bool on_glass = (p->slot >> 24) == UI_PANE_CONTROL_ON_GLASS;
    uint32_t slot = (UI_PANE_CONTROL << 24) | (p->slot & 0xFFFFFFu);
    UiControlHost *h = control_host(s, host, on_glass, true);
    UiControlBox *box = (UiControlBox *)h.controls[@(slot)];
    if (!box) {
        if (p->words_len == 0u || (uint64_t)p->words_at + p->words_len > words_n) return nil;
        box = spare_control(h, slot, words + p->words_at, p->words_len);
        if (!box) {
            box = [[UiControlBox alloc] initWithFrame:NSZeroRect];
            box.wantsLayer = YES;
            box.shellHandle = host;
            box.slot = slot;
            [h addSubview:box];
        }
        h.controls[@(slot)] = box;
    }
    box.seen = true;
    box.wantedAt = h.turn;
    box.asked = false;
    box.focused = (p->tint & UI_CONTROL_FOCUSED) != 0u;
    bool barred = (p->tint & UI_CONTROL_BARRED) != 0u;
    if (box.barred != barred) { box.barred = barred; box.shown = nil; }
    // Most frames change nothing in a control, so its words are compared before anything is made of them.
    if (p->words_len > 0u && (uint64_t)p->words_at + p->words_len <= words_n
        && (box.wanted.length != p->words_len || memcmp(box.wanted.bytes, words + p->words_at, p->words_len) != 0)) {
        box.wanted = [NSData dataWithBytes:words + p->words_at length:p->words_len];
    }
    if (box.shown != box.wanted) show_words(box);
    NSRect f = NSMakeRect(p->x * sc, p->y * sc, p->w * sc, p->h * sc), shown = f;
    bool clipped = false;
    if (p->clip_w > 0.0f && p->clip_h > 0.0f) {
        NSRect clip = NSMakeRect(p->clip_x * sc, p->clip_y * sc, p->clip_w * sc, p->clip_h * sc);
        if (!NSContainsRect(clip, f)) { shown = NSIntersectionRect(clip, f); clipped = true; }
    }
    if (box.clipsToBounds != clipped) box.clipsToBounds = clipped;
    if (!NSEqualRects(box.frame, shown)) box.frame = shown;
    if ([box.control isKindOfClass:UiSegments.class] && box.fitted != f.size.width) {
        // Parts with symbols alone don't grow with the control, so they are told to share its width.
        box.fitted = f.size.width;
        NSSegmentedControl *c = (NSSegmentedControl *)box.control;
        NSInteger n = c.segmentCount;
        bool symbols = n > 0;
        // Those with an arrow are wider than others, so they keep AppKit's widths.
        for (NSInteger i = 0; i < n; i++) { symbols = symbols && [c imageForSegment:i] && ![c showsMenuIndicatorForSegment:i]; [c setWidth:0 forSegment:i]; }
        if (symbols && fabs(c.intrinsicContentSize.width - f.size.width) >= 1) {
            CGFloat each = f.size.width / n;
            // On a toolbar, and as tabs, parts have room of their own between them and at both ends.
            if (box.glass && (has_toolbar_look() || box.how == 0)) { if (@available(macOS 27.0, *)) each = (f.size.width - 3) / n - 5; }
            for (NSInteger i = 0; i < n; i++) [c setWidth:floor(each) forSegment:i];
        }
    }
    NSView *all = box.glass ?: box.control;
    NSRect inside = [all frameForAlignmentRect:NSMakeRect(f.origin.x - shown.origin.x, f.origin.y - shown.origin.y, f.size.width, f.size.height)];
    if (!NSEqualRects(all.frame, inside)) all.frame = inside;
    if (box.glass) {
        if (@available(macOS 26.0, *)) {
            NSGlassEffectView *g = (NSGlassEffectView *)box.glass;
            if (g.cornerRadius != NSHeight(inside) / 2) g.cornerRadius = NSHeight(inside) / 2;
        }
    }
    CGFloat alpha = clamp01(p->alpha);
    if (box.alphaValue != alpha) box.alphaValue = alpha;
    return box;
}

// How far out of sight a control is.
static CGFloat control_distance(const NativePane *p) {
    CGFloat y = MAX(p->clip_y - (p->y + p->h), p->y - (p->clip_y + p->clip_h)), x = MAX(p->clip_x - (p->x + p->w), p->x - (p->clip_x + p->clip_w));
    return MAX(x, y);
}

// Makes the nearest control that isn't there yet, one in a frame, so that a page that scrolls has no frame with a row of
// new ones in it.
static void prepare_control(MacShell *s, uint64_t host, const NativePane *panes, uint64_t count, const uint8_t *words, uint64_t words_n, CGFloat sc) {
    const NativePane *next = NULL;
    for (uint64_t i = 0; i < count; i++) {
        const NativePane *p = &panes[i];
        uint32_t kind = p->slot >> 24;
        if ((kind != UI_PANE_CONTROL && kind != UI_PANE_CONTROL_ON_GLASS) || !(p->tint & UI_CONTROL_AHEAD)) continue;
        UiControlHost *h = control_host(s, host, kind == UI_PANE_CONTROL_ON_GLASS, false);
        NSNumber *slot = @((UI_PANE_CONTROL << 24) | (p->slot & 0xFFFFFFu));
        UiControlBox *there = (UiControlBox *)h.spares[slot];
        if (there) there.wantedAt = h.turn;
        else if (!h.controls[slot] && p->words_len > 0u && (!next || control_distance(p) < control_distance(next))) next = p;
    }
    UiControlBox *box = next ? place_control(s, host, next, words, words_n, sc) : nil;
    if (!box) return;
    [box layoutSubtreeIfNeeded];
    box.seen = false;
    drop_control(box);
}

// AppKit's controls have fills in a clear gray instead of white or black when they are in glass, as in a sidebar. Ours
// lie over the sidebar's glass and not in it, so they come into glass of their own that has no size and isn't seen.
@interface UiPlain : NSView @end
@implementation UiPlain
- (BOOL)isFlipped { return YES; }
@end
static bool over_glass(MacShell *s, UiControlBox *box) {
    NSPoint at = [box.superview convertPoint:NSMakePoint(NSMidX(box.frame), NSMidY(box.frame)) toView:nil];
    for (int over = 0; over < 2; over++) {
        UiPaneHost *h = pane_host(s, over == 1, false);
        for (UiNativePane *pane in h.panes.allValues) {
            uint32_t kind = pane.slot >> 24;
            bool glass = kind == UI_PANE_SIDEBAR || kind == UI_PANE_GLASS || kind == UI_PANE_GLASS_CLEAR || (kind == UI_PANE_MATERIAL && pane_group_of(pane.slot) == 0u);
            if (glass && !pane.hidden && NSPointInRect([pane.superview convertPoint:at fromView:nil], pane.frame)) return true;
        }
    }
    return false;
}
static void settle_in_glass(MacShell *s, UiControlBox *box) {
    if (@available(macOS 26.0, *)) {
        if (!box.control || box.glass || box.holds > 0 || glass_fallback_forced()) return;
        bool wants = over_glass(s, box);
        // One that a person types in would lose the keyboard on its way.
        if (wants == (box.quiet != nil) || box_with_keys(s->window) == box) return;
        NSView *to = box;
        if (wants) {
            NSGlassEffectView *g = [[NSGlassEffectView alloc] initWithFrame:NSZeroRect];
            g.cornerRadius = 0;
            g.contentView = to = [[UiPlain alloc] initWithFrame:NSZeroRect];
            [box addSubview:g];
            box.quiet = g;
        }
        [to addSubview:box.control];
        if (!wants) { [box.quiet removeFromSuperview]; box.quiet = nil; }
    }
}

static void end_controls(MacShell *s, uint64_t host) {
    UiControlBox *focus = nil;
    for (int glass = 0; glass < 2; glass++) {
        UiControlHost *h = control_host(s, host, glass == 1, false);
        for (UiControlBox *b in h.controls.allValues) {
            if (b.seen && b.focused) focus = b;
            if (b.seen) { settle_in_glass(s, b); continue; }
            // One that a person holds goes when its loop is over, or AppKit would send to what is gone.
            if (b.holds > 0) b.alphaValue = 0;
            else drop_control(b);
        }
        [h layoutSubtreeIfNeeded];
    }
    // The keyboard follows the app's focus onto a control and off it again.
    UiControlBox *has = box_with_keys(s->window);
    if (has == focus) has.claims = false;
    if (has == focus || has.holds > 0 || (has.claims && !focus)) return;
    if (!focus || ![s->window makeFirstResponder:focus.control]) focus_content(s->window);
}
