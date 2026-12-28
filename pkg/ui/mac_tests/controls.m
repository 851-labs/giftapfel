// AppKit's controls in the window: what they show, what lies over them, and what happens to one that the app takes away
// or that a person holds.
#pragma clang diagnostic ignored "-Wnullability-completeness"
#include "shell_mac.m"
#include <objc/runtime.h>
#include "harness.h"
#include <objc/message.h>

enum { CONTROL = 7u << 24, ON_GLASS = 8u << 24, BAR = 6u << 24 | 1u, GLASS = 3u << 24 | 1u, SIDEBAR = 1u << 24 | 1u };

// ---- A frame of the app

static NativePane g_frame[8];
static uint8_t g_words[1024];
static uint32_t g_n, g_used;

static NativePane *pane(uint32_t slot, float x, float y, float w, float h) {
    g_frame[g_n] = (NativePane){ .slot = slot, .x = x, .y = y, .w = w, .h = h, .alpha = 1.0f };
    return &g_frame[g_n++];
}
// `words` has "|" in place of the character between its parts.
static NativePane *control(uint32_t slot, float x, float y, float w, float h, const char *words) {
    NativePane *p = pane(slot, x, y, w, h);
    p->words_at = g_used;
    p->words_len = (uint32_t)strlen(words);
    for (const char *c = words; *c; c++) g_words[g_used++] = *c == '|' ? 0x1fu : (uint8_t)*c;
    return p;
}
static void show(void) {
    CHECK(blood_ui_place_panes(g_host, g_frame, g_n, g_words, g_used) == 1u);
    g_n = 0u;
    g_used = 0u;
}

// ---- What is in the window

static UiControlBox *box(uint32_t id) {
    for (NSView *h in g_window.contentView.subviews) {
        if (is_control_host(h) && ((UiControlHost *)h).controls[@(CONTROL | id)]) return (UiControlBox *)((UiControlHost *)h).controls[@(CONTROL | id)];
    }
    return nil;
}
static NSView *what(uint32_t id) { return box(id).control; }
static NSUInteger place(Class kind, bool on_glass) {
    NSArray<NSView *> *all = g_window.contentView.subviews;
    NSUInteger found = NSNotFound;
    for (NSUInteger i = 0; i < all.count; i++) {
        if (![all[i] isKindOfClass:kind] || (kind == UiControlHost.class && ((UiControlHost *)all[i]).onGlass != on_glass)) continue;
        found = i;
    }
    return found;
}
static void mouse(NSEventType type, CGFloat x, CGFloat y) {
    NSPoint at = [g_window.contentView convertPoint:NSMakePoint(x, g_window.contentView.isFlipped ? y : g_window.contentView.bounds.size.height - y) toView:nil];
    [NSApp postEvent:[NSEvent mouseEventWithType:type location:at modifierFlags:0 timestamp:NSProcessInfo.processInfo.systemUptime
                                    windowNumber:g_window.windowNumber context:nil eventNumber:1 clickCount:1 pressure:1.0f] atStart:NO];
}
// The view that a click there goes to.
static NSView *under(CGFloat x, CGFloat y) {
    NSView *c = g_window.contentView;
    NSPoint p = NSMakePoint(x, c.isFlipped ? y : c.bounds.size.height - y);
    return [c hitTest:[c convertPoint:p toView:c.superview]];
}

// ---- The tests

static void test_words(void) {
    control(CONTROL | 1u, 20, 100, 200, 24, "0|0|1|2|1|View|List|sf:star|Grid");
    control(CONTROL | 2u, 20, 140, 54, 24, "1|0|1|2|1|Wi-Fi");
    control(CONTROL | 3u, 20, 170, 200, 16, "4|0|250000|2|1|Volume");
    control(CONTROL | 4u, 20, 200, 120, 24, "7|1|0|2|0|sf:trash");
    control(CONTROL | 5u, 20, 230, 120, 24, "5|0|1|1|3|Sort|Name|Name");
    show();
    NSSegmentedControl *s = (NSSegmentedControl *)what(1);
    CHECK([s isKindOfClass:NSSegmentedControl.class] && s.segmentCount == 3 && s.selectedSegment == 1);
    CHECK([[s labelForSegment:0] isEqualToString:@"List"] && [s imageForSegment:1] != nil && [s.accessibilityLabel isEqualToString:@"View"]);
    CHECK([s imageForSegment:1].accessibilityDescription.length > 0);
    CHECK(((NSSwitch *)what(2)).state == NSControlStateValueOn);
    CHECK(fabs(((NSSlider *)what(3)).doubleValue - 0.25) < 0.001);
    NSButton *b = (NSButton *)what(4);
    CHECK(!b.enabled && b.image != nil && b.accessibilityLabel.length > 0 && ![b.accessibilityLabel containsString:@"sf:"]);
    NSPopUpButton *p = (NSPopUpButton *)what(5);
    CHECK(p.numberOfItems == 2 && p.indexOfSelectedItem == 1 && p.controlSize == NSControlSizeSmall, "two items may have one name");
    CHECK(p.userInterfaceLayoutDirection == NSUserInterfaceLayoutDirectionRightToLeft);
    // Without a button around it, in a row of a form.
    control(CONTROL | 5u, 20, 230, 120, 24, "5|1|1|2|1|Sort|Name|Date");
    show();
    p = (NSPopUpButton *)what(5);
    CHECK(!p.bordered && p.alignment == NSTextAlignmentRight && p.indexOfSelectedItem == 1);
    control(CONTROL | 2u, 20, 140, 54, 24, "1|0|1|2|1|Wi-Fi");
    show();
    // Another kind in the same place is another control, also right after a use.
    [box(2) used:what(2)];
    take(UI_EV_CONTROL);
    control(CONTROL | 2u, 20, 140, 100, 16, "2|0|0|2|1|Wi-Fi");
    show();
    CHECK([what(2) isKindOfClass:NSButton.class] && box(1) == nil);
    // Something around it was disabled, and its words are the same.
    control(CONTROL | 2u, 20, 140, 100, 16, "2|0|0|2|1|Wi-Fi")->tint = 2u;
    show();
    CHECK(!((NSButton *)what(2)).enabled);
    show();
    CHECK(box(2) == nil);
}

// Each press says the same. A group of one part is a push button, and 1 would be its second part.
static void test_presses(void) {
    control(CONTROL | 1u, 20, 100, 60, 36, "7|3|0|4|1|Add");
    show();
    for (int press = 0; press < 3; press++) {
        [(NSButton *)what(1) performClick:nil];
        take(UI_EV_CONTROL);
        CHECK(g_count == 1u && (uint32_t)g_got[0].a == (CONTROL | 1u) && g_got[0].b == 0u, "a press sent something else");
        control(CONTROL | 1u, 20, 100, 60, 36, "7|3|0|4|1|Add");
        show();
    }
    show();
}

static void test_spares(void) {
    const char *wifi = "1|0|1|2|1|Wi-Fi", *off = "1|0|0|2|1|Bluetooth", *on = "1|0|1|2|1|AirDrop";
    control(CONTROL | 2u, 20, 140, 54, 24, wifi);
    control(CONTROL | 3u, 20, 180, 16, 16, "10|0|-1|2|1|Busy");
    show();
    NSView *first = box(2), *busy = box(3);
    show();
    CHECK(first.hidden && busy.hidden && box(2) == nil, "what left is hidden");
    CHECK(![under(40, 150) isDescendantOf:first], "a control that left took a click");
    // It is the same one that comes back, and one that looks otherwise is not taken for another node.
    control(CONTROL | 2u, 20, 140, 54, 24, wifi);
    control(CONTROL | 9u, 20, 220, 54, 24, off);
    show();
    CHECK(box(2) == first && !first.hidden && box(9) != first);
    show();
    // One that looks the same is, and says who it is now.
    control(CONTROL | 12u, 20, 140, 54, 24, on);
    show();
    CHECK(box(12) == first && box(12).slot == (CONTROL | 12u) && [what(12).accessibilityLabel isEqualToString:@"AirDrop"]);
    [box(12) used:what(12)];
    take(UI_EV_CONTROL);
    CHECK(g_count == 1u && (uint32_t)g_got[0].a == (CONTROL | 12u));
    show();
    // What a scroll will bring is made before it is in sight, the nearest first and one in a frame.
    for (int frame = 0; frame < 2; frame++) {
        for (uint32_t i = 0; i < 2; i++) {
            NativePane *p = control(CONTROL | (21u - i), 20, 900 - 100 * (float)i, 100, 24, "7|0|0|2|1|Later");
            p->tint = 4u;
            p->clip_w = 600; p->clip_h = 400;
        }
        show();
        UiControlHost *h = (UiControlHost *)first.superview;
        CHECK(h.spares[@(CONTROL | 20u)].hidden && (h.spares[@(CONTROL | 21u)] != nil) == (frame == 1) && box(20) == nil);
    }
}

static void test_use(void) {
    control(CONTROL | 2u, 20, 140, 54, 24, "1|0|0|2|1|Wi-Fi");
    show();
    NSSwitch *s = (NSSwitch *)what(2);
    s.state = NSControlStateValueOn;
    [box(2) used:s];
    take(UI_EV_CONTROL);
    CHECK(g_count == 1u && (uint32_t)g_got[0].a == (CONTROL | 2u) && g_got[0].b == 1);
    // The app says no: the same words again put it back.
    control(CONTROL | 2u, 20, 140, 54, 24, "1|0|0|2|1|Wi-Fi");
    show();
    CHECK(s == what(2) && s.state == NSControlStateValueOff);
}

static void test_order(void) {
    // The controls come first, then the glass and the toolbar's blur.
    control(CONTROL | 1u, 20, 60, 100, 24, "7|0|0|2|1|Under");
    control(ON_GLASS | 2u, 260, 14, 80, 24, "7|0|0|2|1|Over");
    control(CONTROL | 3u, 20, 14, 100, 24, "7|0|0|2|1|Bar");
    control(CONTROL | 4u, 260, 14, 80, 24, "7|0|0|2|1|Glass");
    show();
    pane(GLASS, 250, 8, 100, 36);
    control(CONTROL | 1u, 20, 60, 100, 24, "7|0|0|2|1|Under");
    control(CONTROL | 3u, 20, 14, 100, 24, "7|0|0|2|1|Bar");
    control(CONTROL | 4u, 150, 14, 120, 24, "7|0|0|2|1|Glass");
    pane(BAR, 0, 0, 240, 52);
    control(ON_GLASS | 2u, 290, 14, 50, 24, "7|0|0|2|1|Over");
    show();
    NSUInteger metal = NSNotFound;
    NSArray<NSView *> *all = g_window.contentView.subviews;
    for (NSUInteger i = 0; i < all.count; i++) if ([all[i] isKindOfClass:UiMetalView.class]) metal = i;
    NSUInteger content = place(UiControlHost.class, false), panes = place(UiPaneHost.class, false), glass = place(UiControlHost.class, true);
    CHECK(metal < content && content < panes && panes < glass && glass != NSNotFound, "%lu %lu %lu %lu", metal, content, panes, glass);
    NSUInteger bar_at = NSNotFound, glass_at = NSNotFound;
    NSArray<NSView *> *over = all[panes].subviews;
    for (NSUInteger i = 0; i < over.count; i++) {
        if (![over[i] isKindOfClass:UiNativePane.class] || over[i].hidden) continue;
        if (((UiNativePane *)over[i]).slot == BAR) bar_at = i;
        if (((UiNativePane *)over[i]).slot == GLASS) glass_at = i;
    }
    CHECK(bar_at < glass_at && glass_at != NSNotFound, "%lu %lu", bar_at, glass_at);
    CHECK([under(60, 72) isDescendantOf:what(1)] && [under(310, 26) isDescendantOf:what(2)]);
    CHECK(![under(60, 26) isDescendantOf:what(3)], "a control under the toolbar took its click");
    CHECK(![under(260, 26) isDescendantOf:what(4)], "a control under glass took its click");
    // Progress lets a click through.
    control(CONTROL | 5u, 20, 200, 100, 20, "9|0|500000|2|1|Copying");
    show();
    CHECK([what(5) isKindOfClass:NSProgressIndicator.class] && ![under(60, 210) isDescendantOf:box(5)]);
}

static void scrolled(float y) {
    NativePane *p = control(CONTROL | 1u, 20, y, 100, 24, "7|0|0|2|1|Row");
    p->clip_y = 60; p->clip_w = 400; p->clip_h = 200;
}
static void test_scroll(void) {
    __weak UiControlBox *was;
    @autoreleasepool {
        scrolled(100); show();
        CHECK(NSHeight(box(1).frame) == 24 && !box(1).clipsToBounds);
        scrolled(50); show();
        CHECK(NSMinY(box(1).frame) == 60 && NSHeight(box(1).frame) == 14 && box(1).clipsToBounds);
        was = box(1);
        show();
    }
    CHECK(box(1) == nil);
    take(UI_EV_CONTROL);
    CHECK(was.hidden, "the control that went is still in sight");
    scrolled(100); show();
    CHECK([((NSButton *)what(1)).title isEqualToString:@"Row"] && NSHeight(box(1).frame) == 24 && !box(1).clipsToBounds);
}

static void slider(int value) {
    char words[64];
    snprintf(words, sizeof words, "4|0|%d|2|1|Volume", value);
    control(CONTROL | 3u, 20, 170, 200, 16, words);
    show();
}
static void test_held(void) {
    slider(100000);
    mouse(NSEventTypeLeftMouseDown, 120, 178);
    take(UI_EV_CONTROL);
    UiControlBox *b = box(3);
    CHECK(b.holds == 1, "%d", b.holds);
    double at = ((NSSlider *)b.control).doubleValue;
    CHECK(at > 0.4 && at < 0.6, "%g", at);
    // The app answers with a value of its own. The thumb stays under the pointer until it is let go.
    slider(300000);
    CHECK(fabs(((NSSlider *)b.control).doubleValue - at) < 0.001);
    mouse(NSEventTypeLeftMouseUp, 120, 178);
    take(UI_EV_CONTROL);
    CHECK(b.holds == 0);
    slider(300000);
    CHECK(fabs(((NSSlider *)b.control).doubleValue - 0.3) < 0.001, "%g", ((NSSlider *)b.control).doubleValue);
    // Then the app takes it away under the pointer.
    mouse(NSEventTypeLeftMouseDown, 120, 178);
    take(UI_EV_CONTROL);
    CHECK(b.holds == 1);
    show();
    CHECK(box(3) == b && b.window != nil, "AppKit is still in it");
    mouse(NSEventTypeLeftMouseUp, 120, 178);
    take(UI_EV_CONTROL);
    CHECK(b.holds == 0 && box(3) == nil && b.hidden);
}

static void focus(uint32_t id) {
    control(CONTROL | 1u, 20, 100, 54, 24, "1|0|0|2|1|One")->tint = id == 1u ? 1u : 0u;
    control(CONTROL | 2u, 20, 140, 54, 24, "1|0|0|2|1|Two")->tint = id == 2u ? 1u : 0u;
    show();
}
static void key(unichar c, uint16_t code) {
    NSString *text = [NSString stringWithCharacters:&c length:1];
    [NSApp postEvent:key_event(NSEventTypeKeyDown, text, code, 0) atStart:NO];
    [NSApp postEvent:key_event(NSEventTypeKeyUp, text, code, 0) atStart:NO];
    take(UI_EV_CONTROL);
}
static bool in_content(void) { return [g_window.firstResponder isKindOfClass:UiMetalView.class]; }
static void test_focus(void) {
    focus(0);
    CHECK(in_content());
    CHECK(!what(1).acceptsFirstResponder, "a click would take the caret from a field");
    focus(1);
    CHECK(g_window.firstResponder == what(1));
    // Tab is the app's, which moves its focus. Space is the control's.
    press(@"\t", kVK_Tab, 0);
    CHECK(g_count == 1u, "%llu", g_count);
    press(@"\r", kVK_Return, 0);
    CHECK(g_count == 1u, "%llu", g_count);
    key(' ', kVK_Space);
    CHECK(g_count == 1u && (uint32_t)g_got[0].a == (CONTROL | 1u) && g_got[0].b == 1, "%llu", g_count);
    focus(2);
    CHECK(g_window.firstResponder == what(2));
    // An arrow goes on to the next part, and Space chooses it.
    control(CONTROL | 3u, 20, 180, 200, 24, "0|0|0|2|1|View|A|B|C")->tint = 1u;
    show();
    key(NSRightArrowFunctionKey, kVK_RightArrow);
    key(' ', kVK_Space);
    CHECK(((NSSegmentedControl *)what(3)).selectedSegment == 1 && g_got[0].b == 1, "%ld", ((NSSegmentedControl *)what(3)).selectedSegment);
    control(CONTROL | 4u, 20, 220, 200, 16, "4|0|500000|2|1|Volume")->tint = 1u;
    show();
    key(NSRightArrowFunctionKey, kVK_RightArrow);
    CHECK(g_count == 1u && g_got[0].b > 500000, "%llu", g_count);
    show();
    CHECK(in_content(), "the keyboard went with the control");
    focus(1);
    focus(0);
    CHECK(in_content());
}

// ---- A search field

static void search(const char *text, bool focused) {
    char words[128];
    snprintf(words, sizeof words, "11|0|0|2|1|Find|%s|Search", text);
    control(CONTROL | 1u, 20, 100, 200, 24, words)->tint = focused ? 1u : 0u;
    show();
}
// Lets the shell handle what was posted, and gives the last text that a field sent, or nil.
static NSString *g_text;
static int g_keys, g_texts;
static uint32_t g_said;
static void hear(void) {
    HostEvent some[64];
    g_text = nil;
    g_keys = g_texts = 0;
    g_said = 0;
    for (int i = 0; i < 4; i++) {
        uint64_t n = blood_ui_poll(g_host, 5u, some, 64u);
        for (uint64_t k = 0u; k < n; k++) {
            if (some[k].kind == GOT_KEY || some[k].kind == GOT_TEXT) g_keys++;
            if (some[k].kind == UI_EV_CONTROL) g_said = some[k].mods;
            if (some[k].kind != UI_EV_CONTROL_TEXT) continue;
            CHECK((uint32_t)some[k].a == (CONTROL | 1u));
            uint8_t bytes[256];
            uint64_t len = some[k].mods ? blood_ui_ime_commit(g_host, bytes, sizeof bytes) : 0u;
            CHECK(len == some[k].mods);
            g_text = [[NSString alloc] initWithBytes:bytes length:len encoding:NSUTF8StringEncoding];
            g_texts++;
        }
    }
}
static void type(unichar c, uint16_t code) {
    [NSApp postEvent:key_event(NSEventTypeKeyDown, [NSString stringWithCharacters:&c length:1], code, 0) atStart:NO];
    hear();
}
static void test_search(void) {
    search("", false);
    NSSearchField *f = (NSSearchField *)what(1);
    CHECK([f isKindOfClass:NSSearchField.class] && [f.placeholderString isEqualToString:@"Search"] && [f.accessibilityLabel isEqualToString:@"Find"]);
    CHECK(in_content());
    // A click brings the caret at once, and the app hears of it. Frames before it answers change nothing.
    mouse(NSEventTypeLeftMouseDown, 120, 112);
    mouse(NSEventTypeLeftMouseUp, 120, 112);
    hear();
    CHECK(g_said == UI_CONTROL_TOOK_KEYS && f.currentEditor != nil, "%u", g_said);
    search("", false);
    CHECK(f.currentEditor != nil);
    search("", true);
    type('a', kVK_ANSI_A);
    CHECK([g_text isEqualToString:@"a"] && g_keys == 0);
    search("a", true);
    type('b', kVK_ANSI_B);
    CHECK([g_text isEqualToString:@"ab"] && g_texts == 1);
    // The app may say no.
    search("a", true);
    CHECK([f.stringValue isEqualToString:@"a"] && f.currentEditor.selectedRange.location == 1u);
    // What an input method composes is sent when it is done, and frames in between leave it alone.
    NSTextView *editor = (NSTextView *)f.currentEditor;
    [editor setMarkedText:@"に" selectedRange:NSMakeRange(1, 0) replacementRange:NSMakeRange(NSNotFound, 0)];
    hear();
    CHECK(g_text == nil);
    search("a", true);
    CHECK(editor.hasMarkedText && [f.stringValue isEqualToString:@"aに"]);
    [editor insertText:@"日" replacementRange:NSMakeRange(NSNotFound, 0)];
    hear();
    CHECK([g_text isEqualToString:@"a日"], "%s", g_text.UTF8String);
    search("a日", true);
    // Tab and Return are the app's.
    type('\t', kVK_Tab);
    CHECK(g_keys == 1 && f.currentEditor != nil);
    type('\r', kVK_Return);
    CHECK(g_keys == 1 && g_text == nil);
    // The button in it.
    [((NSSearchFieldCell *)f.cell).cancelButtonCell performClick:nil];
    hear();
    CHECK([g_text isEqualToString:@""] && g_texts == 1, "%s %d", g_text.UTF8String, g_texts);
    search("", true);
    // Escape empties it and leaves it.
    type('x', kVK_ANSI_X);
    search("x", true);
    type(27, kVK_Escape);
    CHECK([g_text isEqualToString:@""] && g_said == UI_CONTROL_LEFT_KEYS && g_keys == 1 && in_content());
    search("", false);
    CHECK(in_content() && f.stringValue.length == 0);
    // The app's focus brings the caret too, and it needs not hear of that.
    search("", true);
    hear();
    CHECK(f.currentEditor != nil && g_said == 0);
    // Also in an empty one, which has nothing to empty.
    type(27, kVK_Escape);
    CHECK(g_texts == 0 && g_said == UI_CONTROL_LEFT_KEYS && g_keys == 1 && in_content());
    search("", false);
    search("", true);
    hear();
    CHECK(f.currentEditor != nil);
    show();
    CHECK(in_content(), "the keyboard went with the field");
}

// ---- Dates and colors

// The last value a control sent, after the shell handled what was posted.
static bool heard(int32_t *value) {
    HostEvent some[64];
    bool any = false;
    uint64_t n = blood_ui_poll(g_host, 5u, some, 64u);
    for (uint64_t k = 0u; k < n; k++) if (some[k].kind == UI_EV_CONTROL && some[k].mods == 0u) { *value = some[k].b; any = true; }
    return any;
}
static void test_dates(void) {
    // The 28th of February 2024, 13:45, in minutes since 2001.
    int32_t at = (8458 * 24 + 13) * 60 + 45, got = 0;
    char words[96];
    snprintf(words, sizeof words, "12|2|%d|2|1|Starts", at);
    control(CONTROL | 1u, 20, 100, 200, 24, words);
    snprintf(words, sizeof words, "13|0|%d|2|1|Day", at);
    control(CONTROL | 2u, 20, 140, 139, 148, words);
    show();
    NSDatePicker *field = (NSDatePicker *)what(1), *month = (NSDatePicker *)what(2);
    CHECK([field isKindOfClass:NSDatePicker.class] && [month isKindOfClass:NSDatePicker.class]);
    CHECK(month.datePickerStyle == NSDatePickerStyleClockAndCalendar && [field.accessibilityLabel isEqualToString:@"Starts"]);
    NSCalendar *here = [NSCalendar calendarWithIdentifier:NSCalendarIdentifierGregorian];
    NSCalendarUnit all = NSCalendarUnitYear | NSCalendarUnitMonth | NSCalendarUnitDay | NSCalendarUnitHour | NSCalendarUnitMinute;
    NSDateComponents *c = [here components:all fromDate:field.dateValue];
    CHECK(c.year == 2024 && c.month == 2 && c.day == 28 && c.hour == 13 && c.minute == 45, "%ld-%ld-%ld", (long)c.year, (long)c.month, (long)c.day);
    // One day more is the 29th by the clock on the wall.
    field.dateValue = [here dateByAddingUnit:NSCalendarUnitDay value:1 toDate:field.dateValue options:0];
    [field sendAction:field.action to:field.target];
    CHECK(heard(&got) && got == at + 1440, "%d", got - at);
    show();
    // A click on the 14th, two rows above the 28th.
    snprintf(words, sizeof words, "13|0|%d|2|1|Day", at);
    control(CONTROL | 2u, 20, 140, 139, 148, words);
    show();
    setenv("GIFTAPFEL_BACKGROUND", "1", 1);
    mouse(NSEventTypeLeftMouseDown, 66, 223);
    mouse(NSEventTypeLeftMouseUp, 66, 223);
    CHECK(heard(&got) && got == at - 14 * 1440, "%d", (got - at) / 1440);
    unsetenv("GIFTAPFEL_BACKGROUND");
    show();
}
static void test_colors(void) {
    int32_t got = 0;
    control(CONTROL | 1u, 20, 100, 48, 24, "14|0|862362111|2|1|Accent");  // 0x336699FF
    control(CONTROL | 2u, 90, 100, 48, 24, "14|1|862362111|2|1|Small");
    control(CONTROL | 3u, 160, 100, 72, 24, "14|2|862362111|2|1|Wide");
    show();
    NSColorWell *w = (NSColorWell *)what(1);
    CHECK([w isKindOfClass:NSColorWell.class] && bits_of(w.color) == 0x336699FFu, "%x", bits_of(w.color));
    CHECK(((NSColorWell *)what(2)).colorWellStyle == NSColorWellStyleMinimal && ((NSColorWell *)what(3)).colorWellStyle == NSColorWellStyleExpanded);
    // Red has the highest bit, so it is a negative number on its way.
    w.color = [NSColor colorWithSRGBRed:1 green:0 blue:0 alpha:1];
    [w sendAction:w.action to:w.target];
    CHECK(heard(&got) && (uint32_t)got == 0xFF0000FFu, "%x", (uint32_t)got);
    show();
}

// ---- Over a sidebar

static void test_sidebar(void) {
    search("", false);
    UiControlBox *b = control_box(what(1));
    CHECK(!b.quiet && what(1).superview == b);
    // The sidebar comes under it: the field is in glass that nobody sees, and works as before.
    pane(SIDEBAR, 0, 0, 240, 200);
    search("", false);
    if (@available(macOS 26.0, *)) {
        CHECK([b.quiet isKindOfClass:NSGlassEffectView.class] && NSIsEmptyRect(b.quiet.frame));
        CHECK(NSEqualRects([b.control convertRect:b.control.bounds toView:b], b.bounds));
    }
    CHECK(control_box(under(120, 112)) == b, "%s", object_getClassName(under(120, 112)));
    mouse(NSEventTypeLeftMouseDown, 120, 112);
    mouse(NSEventTypeLeftMouseUp, 120, 112);
    hear();
    CHECK(g_said == UI_CONTROL_TOOK_KEYS && ((NSSearchField *)b.control).currentEditor != nil);
    // It stays where it is while a person types in it.
    pane(SIDEBAR, 0, 0, 240, 200);
    search("", true);
    CHECK(((NSSearchField *)b.control).currentEditor != nil);
    show();
    search("", false);
    CHECK(!control_box(what(1)).quiet);
    show();
}

// ---- Buttons without a bezel, and colors

static void looks(int on) {
    char words[160];
    snprintf(words, sizeof words, "7|5|0|3,15,4280435967,0|%d|sf:play.fill Play", on);  // 0xFF2244FF
    control(CONTROL | 1u, 20, 100, 34, 34, words);
    control(CONTROL | 2u, 60, 100, 90, 28, "7|1|0|3,0,4280435967,1|1|sf:play.fill Play");
    control(CONTROL | 3u, 160, 100, 100, 16, "4|0|500000|2,0,4280435967,0|1|Volume");
    control(CONTROL | 4u, 270, 100, 30, 30, "6|5|0|3,14,0,0|1|sf:ellipsis More");
    show();
}
static void test_looks(void) {
    looks(1);
    NSButton *flat = (NSButton *)what(1), *red = (NSButton *)what(2);
    NSSlider *line = (NSSlider *)what(3);
    NSPopUpButton *more = (NSPopUpButton *)what(4);
    CHECK(flat.showsBorderOnlyWhileMouseInside && flat.bezelStyle == NSBezelStyleAccessoryBar && flat.title.length == 0 && flat.image != nil);
    CHECK([flat.toolTip isEqualToString:@"Play"] && NSHeight(flat.superview.frame) == 34);
    CHECK([red.title isEqualToString:@"Play"] && red.image && red.imagePosition == NSImageLeading && bits_of(red.bezelColor) == 0xFF2244FFu, "%x", bits_of(red.bezelColor));
    CHECK(bits_of(line.trackFillColor) == 0xFF2244FFu);
    CHECK(more.showsBorderOnlyWhileMouseInside && ((NSPopUpButtonCell *)more.cell).arrowPosition == NSPopUpNoArrow && [more.itemArray[0] image]);
    // A color gets faint with its button.
    NSImage *was = flat.image;
    looks(0);
    CHECK(!flat.enabled && flat.image != was);
    // Without a color the slider has the Mac's again.
    control(CONTROL | 3u, 160, 100, 100, 16, "4|0|500000|2|1|Volume");
    show();
    CHECK(((NSSlider *)what(3)).trackFillColor == nil);
    show();
}

// ---- Menus of the app under native buttons

// What the last menu had when it was about to open. It never does here: the test chooses an item, or none, and closes it.
static NSString *g_items;
static NSInteger g_choice;
static void menu_opens(id self, SEL _cmd, NSMenu *menu) {
    (void)self; (void)_cmd;
    NSMutableArray *all = [NSMutableArray array];
    for (NSMenuItem *item in menu.itemArray) [all addObject:item.title];
    g_items = [all componentsJoinedByString:@"/"];
    if (g_choice > 0) [menu performActionForItemAtIndex:g_choice];
    [menu cancelTrackingWithoutAnimation];
}
// Presses at a point as a person would, with an app that answers with a menu if `answers`. Gives the part it heard of,
// and what it was told once the menu closed.
static int32_t press_for_menu(CGFloat x, bool answers, int32_t *chosen) {
    static const uint8_t wire[] = { 2, 1, 1, 7, 0, 0, 0, 3, 0, 'O', 'n', 'e', 1, 1, 8, 0, 0, 0, 3, 0, 'T', 'w', 'o', 4 };
    static uint64_t token = 40u;
    HostEvent some[64];
    int32_t part = -1;
    *chosen = -1;
    g_items = nil;
    token++;
    mouse(NSEventTypeLeftMouseDown, x, 112);
    mouse(NSEventTypeLeftMouseUp, x, 112);
    for (int i = 0; i < 80; i++) {
        uint64_t n = blood_ui_poll(g_host, 5u, some, 64u);
        for (uint64_t k = 0u; k < n; k++) {
            if (some[k].kind == UI_EV_CONTROL) {
                part = some[k].b;
                if (answers) CHECK(blood_ui_popup_menu(g_host, token, 1, 0, 0, 0, 0, wire, sizeof wire) == 1u);
            }
            if (some[k].kind == 9u && some[k].mods == UI_ANSWER_POPUP) { CHECK(some[k].b == (int32_t)token); *chosen = some[k].a; }
        }
    }
    return part;
}
// Three parts, of which the second and the third open a menu, and the third has an arrow.
static void menu_buttons(void) {
    char words[160];
    snprintf(words, sizeof words, "0|%lld|-1|2|1|Actions|sf:trash|sf:tag Tags|sf:folder", 1LL | 6LL << 8 | 4LL << 32);
    control(CONTROL | 1u, 20, 100, 120, 24, words);
    control(CONTROL | 2u, 160, 100, 24, 24, "6|3|0|2|1|sf:ellipsis More");
    show();
}
static void test_app_menus(void) {
    Method opens = class_getInstanceMethod(UiAskedMenu.class, @selector(menuWillOpen:));
    IMP was = method_setImplementation(opens, (IMP)menu_opens);
    int32_t chosen;
    menu_buttons();
    NSSegmentedControl *s = (NSSegmentedControl *)what(1);
    CHECK(![s menuForSegment:0] && [s menuForSegment:1] && [s showsMenuIndicatorForSegment:2] && ![s showsMenuIndicatorForSegment:1]);
    CHECK([[s toolTipForSegment:1] isEqualToString:@"Tags"]);
    int32_t part = press_for_menu(45, false, &chosen);
    CHECK(part == 0 && !g_items, "%d %s", part, g_items.UTF8String);
    menu_buttons();
    // The one in the middle opens on the press. Closing it without a choice says so.
    g_choice = 0;
    part = press_for_menu(70, true, &chosen);
    CHECK(part == 1 && [g_items isEqualToString:@"One/Two"] && chosen == 0, "%d %s %d", part, g_items.UTF8String, chosen);
    menu_buttons();
    // A pull-down button has itself as the first item, and a choice is sent once.
    g_choice = 2;
    part = press_for_menu(172, true, &chosen);
    CHECK(part == 0 && [g_items isEqualToString:@"/One/Two"] && chosen == 8, "%d %s %d", part, g_items.UTF8String, chosen);
    menu_buttons();
    part = press_for_menu(172, true, &chosen);
    CHECK([g_items isEqualToString:@"/One/Two"] && chosen == 8, "the old items are gone");
    CHECK(((NSPopUpButton *)what(2)).accessibilityLabel.length > 0);
    method_setImplementation(opens, was);
    show();
}

// What the views around `v` say about the place it is in. 0 means that the next one knows.
static NSInteger place_for(NSView *v) {
    SEL name = NSSelectorFromString(@"_semanticContext");
    NSInteger place = 0;
    for (; v && place == 0; v = v.superview) {
        if ([v respondsToSelector:name]) place = ((NSInteger (*)(id, SEL))objc_msgSend)(v, name);
    }
    return place;
}

// Segments on a toolbar are a piece of glass with a plain selection, and a symbol has words of its own. Nothing else
// says that it is on a toolbar.
static void test_toolbar(void) {
    control(ON_GLASS | 1u, 20, 8, 160, 36, "0|0|0|4|9|View|sf:chevron.left Back|sf:chevron.right");
    control(ON_GLASS | 2u, 200, 8, 160, 24, "0|0|0|2|1|View|A|B");
    control(CONTROL | 3u, 20, 100, 160, 36, "0|0|0|4|1|View|A|B");
    control(ON_GLASS | 4u, 200, 50, 36, 36, "7|3|0|4|1|sf:trash Delete");
    control(ON_GLASS | 5u, 240, 50, 80, 36, "7|0|0|4|1|Gray");
    show();
    NSSegmentedControl *s = (NSSegmentedControl *)what(1);
    CHECK([[s imageForSegment:0].accessibilityDescription isEqualToString:@"Back"] && [s imageForSegment:1].accessibilityDescription.length > 0);
    CHECK([s isEnabledForSegment:0] && ![s isEnabledForSegment:1], "one part can be off");
    CHECK(box(2).glass == nil && box(3).glass == nil && box(5).glass == nil);
    CHECK([what(4).accessibilityLabel isEqualToString:@"Delete"]);
    if (@available(macOS 26.0, *)) {
        CHECK([box(1).glass isKindOfClass:NSGlassEffectView.class] && [s isDescendantOf:box(1).glass]);
        CHECK(NSEqualSizes(box(1).glass.frame.size, NSMakeSize(160, 36)) && ((NSGlassEffectView *)box(1).glass).cornerRadius == 18);
        CHECK([under(60, 26) isDescendantOf:box(1).glass]);
    }
    bool exact = has_toolbar_look();
    NSInteger window = place_for(g_window.contentView);
    CHECK(place_for(what(2)) == window && place_for(what(3)) == window && place_for(what(5)) == window);
#ifdef GIFTAPFEL_PUBLIC_API_ONLY
    CHECK(!exact);
#else
    if (@available(macOS 27.0, *)) CHECK(exact, "this macOS has lost what toolbar_look_mac.inc asks for");
    CHECK(!gives_number(NSWindow.class, @selector(title)) && !gives_number(NSWindow.class, @selector(close)));
    CHECK(!gives_number(NSWindow.class, @selector(setLevel:)) && !gives_number(NSWindow.class, NSSelectorFromString(@"no such thing")));
#endif
    CHECK((place_for(s) == 4) == exact && (box(4).glass != nil) == exact);
#if __MAC_OS_X_VERSION_MAX_ALLOWED >= 270000
    if (@available(macOS 27.0, *)) {
        CHECK(s.role == (exact ? NSSegmentedControlRoleAutomatic : NSSegmentedControlRoleTabs));
        CHECK(((NSSegmentedControl *)what(3)).role == NSSegmentedControlRoleAutomatic);
        CHECK(fabs(s.intrinsicContentSize.width - 160) < 2, "the parts fill it: %g", s.intrinsicContentSize.width);
    }
#endif
    show();
}

int main(void) {
    @autoreleasepool {
        start();
        test_words();
    test_presses();
        test_spares();
        test_use();
        test_order();
        test_scroll();
        test_held();
        test_focus();
        test_search();
        test_dates();
        test_colors();
        test_sidebar();
        test_looks();
        test_app_menus();
        test_toolbar();
        blood_ui_close(g_host);
        puts("ok");
    }
    return 0;
}
