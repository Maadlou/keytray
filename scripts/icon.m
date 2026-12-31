// Draws the app icon, the line drawing from the pad's box lid on yellow, in every size macOS wants: `icon OUT.iconset`.
#import <AppKit/AppKit.h>

static void line(NSBezierPath *p, CGFloat w) { p.lineWidth = w; [p stroke]; }
static NSBezierPath *box(CGFloat x, CGFloat y, CGFloat w, CGFloat h, CGFloat r) { return [NSBezierPath bezierPathWithRoundedRect:NSMakeRect(x, y, w, h) xRadius:r yRadius:r]; }

static NSData *draw(int px) {
    NSBitmapImageRep *b = [[NSBitmapImageRep alloc] initWithBitmapDataPlanes:NULL pixelsWide:px pixelsHigh:px bitsPerSample:8 samplesPerPixel:4 hasAlpha:YES isPlanar:NO colorSpaceName:NSDeviceRGBColorSpace bytesPerRow:0 bitsPerPixel:0];
    [NSGraphicsContext saveGraphicsState];
    NSGraphicsContext.currentContext = [NSGraphicsContext graphicsContextWithBitmapImageRep:b];
    NSAffineTransform *t = [NSAffineTransform transform];
    [t translateXBy:0 yBy:px];
    [t scaleXBy:px / 1024. yBy:-px / 1024.];
    [t concat];
    [NSGraphicsContext saveGraphicsState];
    NSShadow *s = [NSShadow new];
    s.shadowColor = [NSColor colorWithWhite:0 alpha:.3];
    s.shadowOffset = NSMakeSize(0, -10 * px / 1024.);
    s.shadowBlurRadius = 20 * px / 1024.;
    [s set];
    [[NSColor colorWithSRGBRed:1 green:0xC8 / 255. blue:0 alpha:1] set];
    const CGFloat in = px == 16 ? 64 : 100; // whole pixels when there are few
    [box(in, in, 1024 - 2 * in, 1024 - 2 * in, 186) fill];
    [NSGraphicsContext restoreGraphicsState];

    if (px <= 32) { // only the keys, on whole pixels
        const int n = px == 16 ? 3 : 4, step = px == 16 ? 3 : 5, from = (px - n * step + 1) / 2;
        const CGFloat one = 1024. / px;
        [[NSColor colorWithSRGBRed:.08 green:.08 blue:.08 alpha:1] set];
        for (int i = 0; i < n * n; i++) {
            const bool round = i == n - 1 || i == n * n - 1 || i == n * (n - 1);
            const CGFloat side = (step - 1) * one;
            [box((from + i % n * step) * one, (from + i / n * step) * one, side, side, round ? side / 2 : side / 6) fill];
        }
        [NSGraphicsContext restoreGraphicsState];
        return [b representationUsingType:NSBitmapImageFileTypePNG properties:@{}];
    }

    // The drawing is 108 wide, as in design/ink/lib.js. At 64 pixels it gets fewer, thicker lines.
    const bool small = px <= 64;
    NSAffineTransform *lid = [NSAffineTransform transform];
    [lid translateXBy:512 yBy:512];
    [lid scaleBy:(small ? 660 : 600) / 108.];
    [lid translateXBy:-54 yBy:-54];
    [lid concat];
    [[NSColor colorWithSRGBRed:.08 green:.08 blue:.08 alpha:1] set];
    const CGFloat w = small ? 5 : 1.9;
    line(box(.6, .6, 106.8, 106.8, small ? 18 : 14), w);
    if (!small) {
        line(box(8, 8, 92, 92, 6), w);
        for (int i = 0; i < 4; i++) line(box(i & 1 ? 93 : 11, i & 2 ? 93 : 11, 4, 4, 2), w * .8);
    }
    for (int row = 0; row < 4; row++) for (int col = 0; col < 4; col++) {
        const CGFloat step = small ? 22 : 18, x = 54 + (col - 1.5) * step, y = 54 + (row - 1.5) * step;
        const bool roller = !row && !col, knob = !row && col == 3, touch = row == 3 && (col == 0 || col == 3);
        if (small) { [(knob || touch ? box(x - 7, y - 7, 14, 14, 7) : box(x - 7, y - 7, 14, 14, 3)) fill]; continue; }
        if (roller) line(box(x - 6.5, y - 6.5, 13, 13, 1.5), w);
        else if (knob) line(box(x - 7.5, y - 7.5, 15, 15, 7.5), w);
        else if (touch) line(box(x - 5.5, y - 5.5, 11, 11, 5.5), w);
        else { line(box(x - 7.5, y - 7.5, 15, 15, 4), w); if (px >= 256) line(box(x - 5, y - 5, 10, 10, 5), w * .7); }
    }
    [NSGraphicsContext restoreGraphicsState];
    return [b representationUsingType:NSBitmapImageFileTypePNG properties:@{}];
}
int main(int argc, char **argv) {
    if (argc < 2) return 2;
    @autoreleasepool {
        NSString *dir = @(argv[1]);
        [NSFileManager.defaultManager createDirectoryAtPath:dir withIntermediateDirectories:YES attributes:nil error:nil];
        for (int pt = 16; pt <= 512; pt *= 2) {
            if (pt == 64) continue;
            for (int x = 1; x <= 2; x++) {
                NSString *name = [NSString stringWithFormat:@"icon_%dx%d%@.png", pt, pt, x == 2 ? @"@2x" : @""];
                if (![draw(pt * x) writeToFile:[dir stringByAppendingPathComponent:name] atomically:YES]) return 1;
            }
        }
    }
    return 0;
}
