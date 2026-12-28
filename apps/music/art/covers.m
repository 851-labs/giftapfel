// Paints the covers: "cover|design|color|color|color|seed|title|artist". Everything on them is made of gradients,
// shapes and letters here, in a square of 100 by 100 with the origin at the top left.
#import <AppKit/AppKit.h>
#include "../../../pkg/ui/mac/ui_pictures.h"

typedef struct { CGFloat c[3][3]; unsigned seed; NSString *title, *artist; } Cover;

static CGFloat luck(unsigned seed, unsigned n) {
    unsigned x = (seed + 1) * 2654435761u ^ (n + 7) * 2246822519u;
    x ^= x >> 15; x *= 2246822519u; x ^= x >> 13; x *= 3266489917u; x ^= x >> 16;
    return (x & 0xFFFF) / 65535.0;
}
static NSColor *ink(const Cover *k, int i, CGFloat alpha) { return [NSColor colorWithSRGBRed:k->c[i][0] green:k->c[i][1] blue:k->c[i][2] alpha:alpha]; }
/// Between two of its colors.
static NSColor *between(const Cover *k, int a, int b, CGFloat t) {
    CGFloat m[3];
    for (int i = 0; i < 3; i++) m[i] = k->c[a][i] + (k->c[b][i] - k->c[a][i]) * t;
    return [NSColor colorWithSRGBRed:m[0] green:m[1] blue:m[2] alpha:1];
}
static CGFloat light(const Cover *k, int i) { return 0.3 * k->c[i][0] + 0.59 * k->c[i][1] + 0.11 * k->c[i][2]; }
static void fill(NSColor *c, NSRect r) { [c setFill]; NSRectFillUsingOperation(r, NSCompositingOperationSourceOver); }
static void disc(NSColor *c, CGFloat x, CGFloat y, CGFloat r) { [c setFill]; [[NSBezierPath bezierPathWithOvalInRect:NSMakeRect(x - r, y - r, r * 2, r * 2)] fill]; }
static void ramp(NSColor *a, NSColor *b, NSRect r, CGFloat angle) { [[[NSGradient alloc] initWithStartingColor:a endingColor:b] drawInRect:r angle:angle]; }
static NSFont *face(NSString *name, CGFloat size, NSFontWeight weight) { return [NSFont fontWithName:name size:size] ?: [NSFont systemFontOfSize:size weight:weight]; }

/// Words with the top of their line at `y`. `side` is 0 for left, 1 for the middle and 2 for right.
static void words(NSString *s, NSFont *f, NSColor *c, CGFloat x, CGFloat y, int side, CGFloat apart) {
    NSDictionary *look = @{ NSFontAttributeName: f, NSForegroundColorAttributeName: c, NSKernAttributeName: @(apart) };
    CGFloat w = [s sizeWithAttributes:look].width - apart;
    [s drawAtPoint:NSMakePoint(x - w * side / 2.0, y) withAttributes:look];
}
/// The size at which `s` is `w` wide, but not over `most`.
static CGFloat fitting(NSString *s, NSString *name, NSFontWeight weight, CGFloat w, CGFloat most) {
    CGFloat at = [s sizeWithAttributes:@{ NSFontAttributeName: face(name, 10, weight) }].width;
    return at > 0 ? MIN(most, 10 * w / at) : most;
}
static NSString *longest(NSString *s) {
    NSString *best = @"";
    for (NSString *w in [s componentsSeparatedByString:@" "]) if (w.length > best.length) best = w;
    return best;
}

static void sun(const Cover *k) {
    ramp(ink(k, 2, 1), ink(k, 1, 1), NSMakeRect(0, 0, 100, 100), 90);
    ramp(between(k, 0, 1, 0.25), ink(k, 0, 1), NSMakeRect(22, 18, 56, 56), 90);
    ramp(ink(k, 2, 1), ink(k, 1, 1), NSMakeRect(0, 0, 100, 100), 90);
    [NSGraphicsContext saveGraphicsState];
    [[NSBezierPath bezierPathWithOvalInRect:NSMakeRect(20, 19, 60, 60)] addClip];
    ramp(between(k, 0, 1, 0.45), ink(k, 0, 1), NSMakeRect(20, 19, 60, 60), 90);
    [NSGraphicsContext restoreGraphicsState];
    for (int i = 0; i < 7; i++) fill(between(k, 1, 2, i * 0.05), NSMakeRect(0, 52 + i * 5.2, 100, 0.5 + i * 0.62));
    words(k->title.uppercaseString, face(@"Futura-Medium", fitting(k->title.uppercaseString, @"Futura-Medium", 0.2, 62, 6), 0.2), ink(k, 0, 1), 50, 87, 1, 0.9);
    words(k->artist.uppercaseString, face(@"Futura-Medium", 3.2, 0.2), ink(k, 0, 0.8), 50, 7, 1, 0.8);
}
static void rings(const Cover *k) {
    fill(ink(k, 0, 1), NSMakeRect(0, 0, 100, 100));
    CGFloat x = 30 + 40 * luck(k->seed, 1), y = 62;
    for (int i = 17; i > 0; i--) disc(i % 2 ? ink(k, 1, 1) : ink(k, 0, 1), x, y, i * 3.6);
    disc(ink(k, 2, 1), x, y, 7.2);
    fill(ink(k, 0, 1), NSMakeRect(0, 0, 100, 19));
    words(k->title, face(@"Didot", fitting(k->title, @"Didot", 0, 84, 10), 0), ink(k, 1, 1), 8, 4, 0, 0);
}
static void letters(const Cover *k) {
    ramp(ink(k, 0, 1), between(k, 0, 1, 0.55), NSMakeRect(0, 0, 100, 100), 60);
    NSArray<NSString *> *all = [k->title componentsSeparatedByString:@" "];
    CGFloat y = 3;
    for (NSString *w in all) {
        CGFloat size = MIN(46, fitting(w, @"HelveticaNeue-CondensedBlack", NSFontWeightBlack, 92, 60));
        if (all.count > 2) size = MIN(size, 86.0 / all.count);
        words(w, face(@"HelveticaNeue-CondensedBlack", size, NSFontWeightBlack), y < 4 ? ink(k, 2, 1) : ink(k, 1, 1), 4, y, 0, -size * 0.02);
        y += size * 0.86;
    }
    words(k->artist, [NSFont systemFontOfSize:4.4 weight:NSFontWeightSemibold], ink(k, 2, 1), 5, 91, 0, 0);
}
static void waves(const Cover *k) {
    ramp(ink(k, 2, 1), between(k, 2, 1, 0.6), NSMakeRect(0, 0, 100, 100), 90);
    disc(between(k, 1, 2, 0.35), 70, 27, 12);
    for (int i = 0; i < 9; i++) {
        NSBezierPath *p = [NSBezierPath bezierPath];
        CGFloat base = 38 + i * 7.2, turn = luck(k->seed, i) * 6.3;
        [p moveToPoint:NSMakePoint(0, 100)];
        for (int x = 0; x <= 100; x += 2) [p lineToPoint:NSMakePoint(x, base + (5.5 - i * 0.3) * sin(x * 0.075 + turn) + 1.6 * sin(x * 0.19 + turn))];
        [p lineToPoint:NSMakePoint(100, 100)];
        [p closePath];
        [between(k, 1, 0, i / 8.0) setFill];
        [p fill];
    }
    words(k->title, face(@"Baskerville", fitting(k->title, @"Baskerville", 0, 80, 9.5), 0), ink(k, 0, 1), 8, 7, 0, 0);
    words(k->artist, face(@"Baskerville-Italic", 4.6, 0), ink(k, 0, 0.85), 8, 19, 0, 0);
}
static void quarters(const Cover *k) {
    fill(ink(k, 1, 1), NSMakeRect(0, 0, 100, 100));
    for (int i = 0; i < 16; i++) {
        CGFloat x = i % 4 * 25, y = i / 4 * 25;
        int a = (int)(luck(k->seed, i) * 2.99), b = (a + 1 + (int)(luck(k->seed, i + 40) * 1.99)) % 3, turn = (int)(luck(k->seed, i + 80) * 3.99);
        fill(ink(k, a, 1), NSMakeRect(x, y, 25, 25));
        [NSGraphicsContext saveGraphicsState];
        [[NSBezierPath bezierPathWithRect:NSMakeRect(x, y, 25, 25)] addClip];
        CGFloat cx = x + (turn & 1 ? 25 : 0), cy = y + (turn & 2 ? 25 : 0);
        disc(ink(k, b, 1), cx, cy, 25);
        if (luck(k->seed, i + 120) > 0.55) disc(ink(k, a, 1), cx, cy, 12.5);
        [NSGraphicsContext restoreGraphicsState];
    }
}
static void glow(const Cover *k) {
    fill(ink(k, 0, 1), NSMakeRect(0, 0, 100, 100));
    for (int i = 0; i < 7; i++) {
        CGFloat x = luck(k->seed, i) * 100, y = luck(k->seed, i + 20) * 100, r = 34 + luck(k->seed, i + 30) * 34;
        NSColor *c = i % 3 == 2 ? between(k, 0, 1, 0.4) : ink(k, 1 + i % 2, 1);
        NSGradient *g = [[NSGradient alloc] initWithColorsAndLocations:[c colorWithAlphaComponent:0.95], 0.0, [c colorWithAlphaComponent:0.45], 0.5, [c colorWithAlphaComponent:0], 1.0, nil];
        [g drawFromCenter:NSMakePoint(x, y) radius:0 toCenter:NSMakePoint(x, y) radius:r options:0];
    }
    NSString *t = k->title.lowercaseString;
    words(t, [NSFont systemFontOfSize:fitting(t, @"", NSFontWeightLight, 84, 11) weight:NSFontWeightLight], NSColor.whiteColor, 50, 42, 1, 0);
    if (k->artist.length) words(k->artist.lowercaseString, [NSFont systemFontOfSize:4 weight:NSFontWeightRegular], [NSColor colorWithWhite:1 alpha:0.8], 50, 56, 1, 0.4);
}
static void slants(const Cover *k) {
    fill(ink(k, 2, 1), NSMakeRect(0, 0, 100, 100));
    [NSGraphicsContext saveGraphicsState];
    NSAffineTransform *turn = [NSAffineTransform transform];
    [turn translateXBy:50 yBy:50];
    [turn rotateByDegrees:-45 + 20 * (luck(k->seed, 3) - 0.5)];
    [turn concat];
    CGFloat at = -75;
    for (int i = 0; at < 75; i++) {
        CGFloat w = 3 + 13 * luck(k->seed, i + 50);
        if (i % 2) fill(ink(k, i % 4 == 1 ? 0 : 1, 1), NSMakeRect(-90, at, 180, w));
        at += w;
    }
    [NSGraphicsContext restoreGraphicsState];
    fill(ink(k, 0, 1), NSMakeRect(0, 80, 100, 20));
    words(k->title, [NSFont systemFontOfSize:fitting(k->title, @"", NSFontWeightBold, 66, 7.5) weight:NSFontWeightBold], ink(k, 2, 1), 6, 83, 0, 0);
    words(k->artist, [NSFont systemFontOfSize:3.8 weight:NSFontWeightMedium], ink(k, 2, 0.75), 6, 92, 0, 0);
}
static void planet(const Cover *k) {
    ramp(ink(k, 0, 1), between(k, 0, 1, 0.22), NSMakeRect(0, 0, 100, 100), 90);
    for (int i = 0; i < 90; i++) disc([NSColor colorWithWhite:1 alpha:0.25 + 0.7 * luck(k->seed, i + 300)], luck(k->seed, i) * 100, luck(k->seed, i + 150) * 78, 0.16 + 0.3 * luck(k->seed, i + 450));
    [NSGraphicsContext saveGraphicsState];
    [[NSBezierPath bezierPathWithOvalInRect:NSMakeRect(-22, 56, 144, 144)] addClip];
    ramp(ink(k, 2, 1), ink(k, 1, 1), NSMakeRect(-22, 56, 144, 40), 90);
    for (int i = 0; i < 6; i++) disc(between(k, 1, 0, 0.12 * i), 50, 142 + i * 2.4, 78 - i * 4);
    [NSGraphicsContext restoreGraphicsState];
    disc(ink(k, 2, 1), 71, 26, 6);
    disc(between(k, 0, 1, 0.1), 68.4, 24.6, 5.2);
    CGFloat apart = MIN(2, 26.0 / k->title.length);
    words(k->title.uppercaseString, [NSFont systemFontOfSize:fitting(k->title.uppercaseString, @"", NSFontWeightMedium, 86 - apart * k->title.length, 5) weight:NSFontWeightMedium], NSColor.whiteColor, 50, 40, 1, apart);
}
static void petals(const Cover *k) {
    fill(ink(k, 0, 1), NSMakeRect(0, 0, 100, 100));
    for (int f = 0; f < 4; f++) {
        CGFloat x = (const CGFloat[]){ 58, 14, 92, 6 }[f], y = (const CGFloat[]){ 50, 88, 98, 40 }[f], s = (const CGFloat[]){ 1, 0.55, 0.62, 0.4 }[f];
        for (int layer = 0; layer < 2; layer++) for (int i = 0; i < 11; i++) {
            [NSGraphicsContext saveGraphicsState];
            NSAffineTransform *t = [NSAffineTransform transform];
            [t translateXBy:x yBy:y];
            [t rotateByDegrees:i * 360.0 / 11 + layer * 16 + f * 9];
            [t scaleBy:s * (layer ? 0.66 : 1)];
            [t concat];
            [[ink(k, layer ? 1 : 2, layer ? 0.95 : 0.9) blendedColorWithFraction:0.06 * (i % 3) ofColor:ink(k, 0, 1)] setFill];
            [[NSBezierPath bezierPathWithOvalInRect:NSMakeRect(6, -6.4, 32, 12.8)] fill];
            [NSGraphicsContext restoreGraphicsState];
        }
        disc(ink(k, 0, 1), x, y, 7 * s);
    }
    words(k->title, face(@"Georgia-Italic", fitting(k->title, @"Georgia-Italic", 0, 60, 8), 0), ink(k, 2, 1), 5, 5, 0, 0);
}
static void rows(const Cover *k) {
    fill(ink(k, 0, 1), NSMakeRect(0, 0, 100, 100));
    NSString *t = [k->title.uppercaseString stringByAppendingString:@" "];
    CGFloat size = 15.5;
    for (int i = 0; i < 7; i++) {
        NSMutableString *line = [NSMutableString string];
        while (line.length < 40) [line appendString:t];
        words(line, face(@"HelveticaNeue-CondensedBlack", size, NSFontWeightBlack), i == 3 ? ink(k, 1, 1) : ink(k, 2, light(k, 0) > 0.5 ? 0.3 : 0.55), -3 - i * 11, -2 + i * 14.4, 0, -0.2);
    }
}
static void hills(const Cover *k) {
    ramp(ink(k, 0, 1), [ink(k, 0, 1) blendedColorWithFraction:0.55 ofColor:NSColor.whiteColor], NSMakeRect(0, 0, 100, 100), 90);
    disc([NSColor colorWithWhite:1 alpha:0.85], 32, 30, 9);
    for (int i = 0; i < 5; i++) {
        NSBezierPath *p = [NSBezierPath bezierPath];
        [p moveToPoint:NSMakePoint(0, 100)];
        CGFloat y = 46 + i * 11;
        for (int x = 0; x <= 100; x += 4) {
            CGFloat h = 9 * sin(x * 0.045 * (1 + i * 0.3) + i * 2.1 + k->seed) + 3.5 * (luck(k->seed * 31 + i, x) - 0.5) * (5 - i);
            [p lineToPoint:NSMakePoint(x, y + h)];
        }
        [p lineToPoint:NSMakePoint(100, 100)];
        [p closePath];
        [between(k, i < 2 ? 0 : 1, i < 2 ? 1 : 2, i < 2 ? 0.45 + i * 0.4 : (i - 2) / 2.0) setFill];
        [p fill];
    }
    words(k->title, face(@"AmericanTypewriter-Bold", fitting(k->title, @"AmericanTypewriter-Bold", 0.4, 84, 9), 0.4), ink(k, 0, 1), 50, 82, 1, 0);
}
static void dots(const Cover *k) {
    ramp(ink(k, 0, 1), between(k, 0, 1, 0.35), NSMakeRect(0, 0, 100, 100), 45);
    CGFloat cx = 60 + 12 * luck(k->seed, 2), cy = 38;
    for (int y = 0; y < 22; y++) for (int x = 0; x < 22; x++) {
        CGFloat px = x * 5 + (y % 2) * 2.5 - 3, py = y * 4.8, d = hypot(px - cx, py - cy);
        CGFloat r = 2.9 * MAX(0, 1.12 - d / 52);
        if (r > 0.15) disc(ink(k, 1, 1), px, py, r);
    }
    NSString *big = longest(k->title);
    words(k->title, face(@"AvenirNext-Heavy", fitting(k->title, @"AvenirNext-Heavy", NSFontWeightHeavy, 88, 13), NSFontWeightHeavy), ink(k, 2, 1), 6, 76, 0, big.length ? -0.2 : 0);
    words(k->artist, face(@"AvenirNext-DemiBold", 4.4, NSFontWeightSemibold), ink(k, 2, 1), 6.4, 90, 0, 0);
}

/// Covers of playlists: a wash of two colors, one large shape and the name.
static void list_cover(const Cover *k, int kind) {
    ramp(ink(k, 0, 1), ink(k, 1, 1), NSMakeRect(0, 0, 100, 100), kind == 20 ? 60 : 120);
    if (kind == 20) for (int i = 0; i < 5; i++) disc(ink(k, 2, 0.13), 78, 82, 14 + i * 13);
    if (kind == 21) for (int i = 0; i < 9; i++) {
        [ink(k, 2, 0.16) setFill];
        CGFloat h = 14 + 52 * luck(k->seed, i);
        [[NSBezierPath bezierPathWithRoundedRect:NSMakeRect(5 + i * 10.3, 104 - h, 7, h + 9) xRadius:3.5 yRadius:3.5] fill];
    }
    if (kind == 22) for (int i = 0; i < 12; i++) disc(ink(k, i % 2 ? 2 : 0, 0.22), luck(k->seed, i) * 100, 40 + luck(k->seed, i + 9) * 60, 5 + 13 * luck(k->seed, i + 70));
    if (kind == 23) for (int i = 0; i < 60; i++) {
        CGFloat x = luck(k->seed, i) * 110, y = 30 + luck(k->seed, i + 90) * 70, l = 5 + 9 * luck(k->seed, i + 200);
        [ink(k, 2, 0.32) setStroke];
        NSBezierPath *p = [NSBezierPath bezierPath];
        p.lineWidth = 0.6;
        [p moveToPoint:NSMakePoint(x, y)];
        [p lineToPoint:NSMakePoint(x - l * 0.3, y + l)];
        [p stroke];
    }
    CGFloat y = 7;
    NSString *line = @"";
    NSFont *f = [NSFont systemFontOfSize:13 weight:NSFontWeightBold];
    for (NSString *w in [[k->title componentsSeparatedByString:@" "] arrayByAddingObject:@""]) {
        NSString *more = line.length ? [NSString stringWithFormat:@"%@ %@", line, w] : w;
        if (w.length && [more sizeWithAttributes:@{ NSFontAttributeName: f }].width < 86) { line = more; continue; }
        words(line, f, ink(k, 2, 1), 7, y, 0, -0.2);
        y += 14;
        line = w;
    }
}

/// One person against the light: shoulders, neck, head and one of a few heads of hair.
static void person(const Cover *k, CGFloat x, CGFloat y, CGFloat s, unsigned n, CGFloat back) {
    NSColor *dark = between(k, 1, 0, back), *lit = between(k, 0, 2, 0.35 + back * 0.4);
    CGFloat grey = 0.28 + back * 0.5;
    NSColor *cloth = [dark blendedColorWithFraction:grey ofColor:NSColor.blackColor], *hair = [dark blendedColorWithFraction:grey + 0.22 ofColor:NSColor.blackColor];
    [NSGraphicsContext saveGraphicsState];
    NSAffineTransform *t = [NSAffineTransform transform];
    [t translateXBy:x yBy:y]; [t scaleBy:s]; [t concat];
    int kind = (int)(luck(k->seed, n) * 3.99);
    [hair setFill];
    if (kind == 1) [[NSBezierPath bezierPathWithRoundedRect:NSMakeRect(-17, -20, 34, 46) xRadius:16 yRadius:16] fill];
    if (kind == 2) disc(hair, 0, -9, 21);
    if (kind == 3) disc(hair, 5, -23, 7);
    NSBezierPath *body = [NSBezierPath bezierPath];
    [body moveToPoint:NSMakePoint(-38, 72)];
    [body curveToPoint:NSMakePoint(-6, 23) controlPoint1:NSMakePoint(-37, 36) controlPoint2:NSMakePoint(-24, 31)];
    [body lineToPoint:NSMakePoint(6, 23)];
    [body curveToPoint:NSMakePoint(38, 72) controlPoint1:NSMakePoint(24, 31) controlPoint2:NSMakePoint(37, 36)];
    [cloth setFill]; [body fill];
    NSBezierPath *neck = [NSBezierPath bezierPathWithRoundedRect:NSMakeRect(-6, 8, 12, 21) xRadius:6 yRadius:6];
    [[lit blendedColorWithFraction:0.28 ofColor:NSColor.blackColor] setFill]; [neck fill];
    NSBezierPath *head = [NSBezierPath bezierPathWithOvalInRect:NSMakeRect(-12.5, -17, 25, 32)];
    [lit setFill]; [head fill];
    // The hair in front, inside the shape of the head.
    [head addClip];
    [hair setFill];
    [[NSBezierPath bezierPathWithOvalInRect:kind % 2 ? NSMakeRect(-26, -34, 34, 30) : NSMakeRect(-18, -31, 36, 24)] fill];
    [NSGraphicsContext restoreGraphicsState];
}
/// Who made it: one person, or a few when the name sounds like a band.
static void portrait(const Cover *k) {
    ramp(between(k, 0, 2, 0.75), ink(k, 0, 1), NSMakeRect(0, 0, 100, 100), 70);
    CGFloat x = 30 + 40 * luck(k->seed, 40);
    [[[NSGradient alloc] initWithStartingColor:ink(k, 2, 0.75) endingColor:ink(k, 2, 0)] drawFromCenter:NSMakePoint(x, 28) radius:0 toCenter:NSMakePoint(x, 28) radius:62 options:0];
    int people = (int)k->title.integerValue;
    if (people > 2) person(k, 24, 47, 0.74, 3, 0.34);
    if (people > 2) person(k, 77, 48, 0.74, 2, 0.34);
    if (people == 2) { person(k, 66, 46, 0.86, 3, 0.26); person(k, 36, 52, 0.95, 1, 0); return; }
    person(k, 50, 50, people > 2 ? 0.92 : 1.08, 1, 0);
}

static bool paint(CGContextRef context, const char *name, uint32_t width, uint32_t height) {
    @autoreleasepool {
        NSArray<NSString *> *part = [@(name) componentsSeparatedByString:@"|"];
        if (part.count < 8) return false;
        Cover k = { .seed = (unsigned)part[5].integerValue, .title = part[6], .artist = part[7] };
        for (int i = 0; i < 3; i++) {
            long c = part[2 + i].integerValue;
            k.c[i][0] = (c >> 16 & 255) / 255.0; k.c[i][1] = (c >> 8 & 255) / 255.0; k.c[i][2] = (c & 255) / 255.0;
        }
        NSGraphicsContext.currentContext = [NSGraphicsContext graphicsContextWithCGContext:context flipped:YES];
        CGContextSaveGState(context);
        CGContextScaleCTM(context, width / 100.0, height / 100.0);
        // Letters shouldn't snap to pixels of their own, or a cover looks different at every size.
        CGContextSetShouldSubpixelPositionFonts(context, true);
        CGContextSetShouldSmoothFonts(context, false);
        void (*const all[])(const Cover *) = { sun, rings, letters, waves, quarters, glow, slants, planet, petals, rows, hills, dots };
        int design = (int)part[1].integerValue;
        if (design < 12) all[design](&k); else if (design == 30) portrait(&k); else list_cover(&k, design);
        CGContextRestoreGState(context);
        NSGraphicsContext.currentContext = nil;
        return true;
    }
}

__attribute__((constructor)) static void register_covers(void) { ui_picture_painter("cover|", paint); }
