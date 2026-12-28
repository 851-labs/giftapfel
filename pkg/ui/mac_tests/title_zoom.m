// A double click on the title bar zooms the window in steps, and the app hears of each step in time to draw it.
#include "harness.h"

enum { GOT_RESIZE = 2u, GOT_DOWN = 4u };

static int g_steps;

@interface Steps : NSObject
@end
@implementation Steps
- (void)resized:(NSNotification *)n { (void)n; g_steps++; }
@end

int main(void) {
    @autoreleasepool {
        [NSUserDefaults.standardUserDefaults setVolatileDomain:@{ @"AppleActionOnDoubleClick": @"Maximize" } forName:NSArgumentDomain];
        start();
        Steps *steps = [[Steps alloc] init];
        [NSNotificationCenter.defaultCenter addObserver:steps selector:@selector(resized:) name:NSWindowDidResizeNotification object:g_window];
        NSRect was = g_window.frame;
        for (int turn = 0; turn < 2; turn++) {
            NSPoint at = NSMakePoint(200.0, g_window.frame.size.height - 20.0);
            g_steps = 0;
            for (NSInteger clicks = 1; clicks <= 2; clicks++) for (int up = 0; up < 2; up++) {
                [NSApp postEvent:[NSEvent mouseEventWithType:up ? NSEventTypeLeftMouseUp : NSEventTypeLeftMouseDown location:at
                    modifierFlags:0 timestamp:NSProcessInfo.processInfo.systemUptime windowNumber:g_window.windowNumber
                    context:nil eventNumber:1 clickCount:clicks pressure:1.0f] atStart:NO];
            }
            HostEvent got[64];
            int heard = 0, last_w = 0, in_time = 0, clicks = 0;
            uint64_t end = clock_gettime_nsec_np(CLOCK_UPTIME_RAW) + 1500000000uLL;
            while (clock_gettime_nsec_np(CLOCK_UPTIME_RAW) < end) {
                uint64_t n = blood_ui_poll(g_host, 8u, got, 64u);
                for (uint64_t i = 0u; i < n; i++) {
                    // The app says of both presses that they are free.
                    if (got[i].kind == GOT_DOWN) { clicks++; (void)blood_ui_move_window(g_host); }
                    if (got[i].kind != GOT_RESIZE || got[i].a == last_w) continue;
                    last_w = got[i].a;
                    heard++;
                    if (fabs(last_w / 16.0 - ((NSView *)g_window.contentView).frame.size.width) < 1.0) in_time++;
                }
            }
            fprintf(stderr, "turn %d: clicks %d steps %d heard %d in time %d, %g to %g wide\n", turn, clicks, g_steps, heard, in_time,
                was.size.width, g_window.frame.size.width);
            CHECK(clicks == 2);
            CHECK((g_window.frame.size.width > was.size.width + 100.0) == (turn == 0), "%g", g_window.frame.size.width);
            CHECK(heard >= 4 && heard * 2 >= g_steps, "of %d steps the app heard of %d", g_steps, heard);
            CHECK(in_time * 10 >= heard * 9, "%d of %d were late", heard - in_time, heard);
        }
        blood_ui_close(g_host);
        puts("ok");
    }
    return 0;
}
