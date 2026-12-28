// The made-up photos: "messages:NAME:TAIL:WIDTH". TAIL is where a bubble's tail is cut out of it, "left" or "right",
// or "none", or "whole" for a picture without round corners. WIDTH is in points.
#import <AppKit/AppKit.h>
#include "../../../pkg/ui/mac/ui_pictures.h"

static NSColor *rgb(unsigned v) {
    return [NSColor colorWithSRGBRed:(v >> 16) / 255.0 green:((v >> 8) & 255) / 255.0 blue:(v & 255) / 255.0 alpha:1];
}
static void fall(NSRect r, unsigned top, unsigned bottom) {
    [[[NSGradient alloc] initWithStartingColor:rgb(top) endingColor:rgb(bottom)] drawInRect:r angle:90];
}
static void disc(CGFloat x, CGFloat y, CGFloat r, NSColor *c) {
    [c setFill];
    [[NSBezierPath bezierPathWithOvalInRect:NSMakeRect(x - r, y - r, 2 * r, 2 * r)] fill];
}
/// A line of hills across `w`, filled down to `h`.
static NSBezierPath *hills(CGFloat w, CGFloat h, CGFloat y, CGFloat tall, CGFloat seed, CGFloat sharp) {
    NSBezierPath *p = [NSBezierPath bezierPath];
    [p moveToPoint:NSMakePoint(-9, h + 9)];
    for (int i = 0; i <= 120; i++) {
        CGFloat x = i / 120.0, wave = sin(x * 4.1 + seed) * 0.6 + sin(x * 9.3 + seed * 2.3) * 0.28;
        CGFloat edge = fabs(sin(x * 11 + seed * 3)) * 0.5 + fabs(sin(x * 23 + seed)) * 0.2 + sin(x * 71 + seed) * 0.03;
        [p lineToPoint:NSMakePoint(x * (w + 18) - 9, y - tall * (wave * (1 - sharp) + edge * sharp))];
    }
    [p lineToPoint:NSMakePoint(w + 9, h + 9)];
    [p closePath];
    return p;
}
static void fill_hills(NSBezierPath *p, unsigned top, unsigned bottom) {
    [[[NSGradient alloc] initWithStartingColor:rgb(top) endingColor:rgb(bottom)] drawInBezierPath:p angle:90];
}

static void dunes(CGFloat w, CGFloat h) {
    fall(NSMakeRect(0, 0, w, h), 0x6F8FC4, 0xFFD3A1);
    disc(w * 0.68, h * 0.40, h * 0.30, [rgb(0xFFE9C4) colorWithAlphaComponent:0.25]);
    disc(w * 0.68, h * 0.40, h * 0.085, rgb(0xFFF6DF));
    fill_hills(hills(w, h, h * 0.55, h * 0.07, 0.4, 0), 0xD99A7A, 0xC27A62);
    fill_hills(hills(w, h, h * 0.67, h * 0.10, 2.2, 0), 0xE8A66C, 0xB96A47);
    fill_hills(hills(w, h, h * 0.86, h * 0.12, 4.4, 0), 0xC97A4C, 0x74382F);
}
static void peaks(CGFloat w, CGFloat h) {
    fall(NSMakeRect(0, 0, w, h), 0x3F7FC1, 0xCDE6F5);
    fill_hills(hills(w, h, h * 0.62, h * 0.42, 1.1, 1), 0xF4F8FC, 0x8FA9C4);
    fill_hills(hills(w, h, h * 0.76, h * 0.36, 2.9, 1), 0x7E95AE, 0x4C637C);
    fill_hills(hills(w, h, h * 0.86, h * 0.08, 5.0, 0), 0x4E7A55, 0x24452F);
}
static void map(CGFloat w, CGFloat h) {
    fall(NSMakeRect(0, 0, w, h), 0xBFDDE8, 0xA6CEDD);
    fill_hills(hills(w, h, h * 0.45, h * 0.22, 0.9, 0.2), 0xEFE6CB, 0xD9CFA9);
    for (int i = 0; i < 6; i++) {
        NSBezierPath *p = hills(w, h, h * (0.56 + i * 0.09), h * 0.2, 0.9 + i * 0.12, 0.1);
        [[rgb(0x9C8B5E) colorWithAlphaComponent:0.45] setStroke];
        p.lineWidth = 1;
        [p stroke];
    }
    NSPoint c = NSMakePoint(w * 0.80, h * 0.30);
    CGFloat r = h * 0.17;
    disc(c.x, c.y, r * 1.25, [NSColor colorWithWhite:1 alpha:0.75]);
    for (int s = -1; s <= 1; s += 2) {
        NSBezierPath *n = [NSBezierPath bezierPath];
        [n moveToPoint:NSMakePoint(c.x, c.y + s * r)];
        [n lineToPoint:NSMakePoint(c.x - r * 0.27, c.y)];
        [n lineToPoint:NSMakePoint(c.x + r * 0.27, c.y)];
        [n closePath];
        [rgb(s < 0 ? 0xD8503F : 0x4A5560) setFill];
        [n fill];
    }
}

/// The outline of a bubble, the same as in bubble.blood.
static void clip_bubble(CGFloat w, CGFloat h, bool tail, bool left) {
    NSBezierPath *body = [NSBezierPath bezierPathWithRoundedRect:NSMakeRect(0, 0, w, h) xRadius:15 yRadius:15];
    if (tail) {
        NSBezierPath *t = [NSBezierPath bezierPath];
        [t moveToPoint:NSMakePoint(w - 18, h - 6)];
        [t lineToPoint:NSMakePoint(w - 15.6, h)];
        [t curveToPoint:NSMakePoint(w - 7.4, h + 4.7) controlPoint1:NSMakePoint(w - 13.6, h + 0.9) controlPoint2:NSMakePoint(w - 10.8, h + 3.8)];
        [t curveToPoint:NSMakePoint(w - 6.5, h + 3.9) controlPoint1:NSMakePoint(w - 6.5, h + 4.9) controlPoint2:NSMakePoint(w - 6.1, h + 4.4)];
        [t curveToPoint:NSMakePoint(w - 8, h - 0.3) controlPoint1:NSMakePoint(w - 7.3, h + 2.7) controlPoint2:NSMakePoint(w - 8.2, h + 1.3)];
        [t curveToPoint:NSMakePoint(w - 5.5, h - 3.4) controlPoint1:NSMakePoint(w - 7.8, h - 1.5) controlPoint2:NSMakePoint(w - 6.7, h - 2.4)];
        [t closePath];
        CGPathRef both = CGPathCreateCopyByUnioningPath(body.CGPath, t.CGPath, false);
        body = [NSBezierPath bezierPathWithCGPath:both];
        CGPathRelease(both);
    }
    if (left) {
        NSAffineTransform *turn = [NSAffineTransform transform];
        [turn translateXBy:w yBy:0];
        [turn scaleXBy:-1 yBy:1];
        [body transformUsingAffineTransform:turn];
    }
    [body addClip];
}

static bool paint(CGContextRef c, const char *name, uint32_t width, uint32_t height) {
    NSArray<NSString *> *parts = [@(name) componentsSeparatedByString:@":"];
    if (parts.count != 4 || parts[3].doubleValue <= 0) return false;
    NSString *what = parts[1], *tail = parts[2];
    CGFloat w = parts[3].doubleValue, scale = width / w, h = height / scale;
    [NSGraphicsContext saveGraphicsState];
    NSGraphicsContext.currentContext = [NSGraphicsContext graphicsContextWithCGContext:c flipped:YES];
    CGContextScaleCTM(c, scale, scale);
    if (![tail isEqualToString:@"whole"]) {
        // The tail reaches into the last six points.
        h -= 6;
        clip_bubble(w, h, ![tail isEqualToString:@"none"], [tail isEqualToString:@"left"]);
        h += 6;
    }
    bool known = true;
    if ([what isEqualToString:@"dunes"]) dunes(w, h);
    else if ([what isEqualToString:@"peaks"]) peaks(w, h);
    else if ([what isEqualToString:@"map"]) map(w, h);
    else known = false;
    [NSGraphicsContext restoreGraphicsState];
    return known;
}

__attribute__((constructor)) static void offer(void) { ui_picture_painter("messages:", paint); }
