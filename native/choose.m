// Small questions the Keys screen asks macOS: a file, the clipboard, the screen, the keyboard.
#include "kt.h"
#import <AppKit/AppKit.h>
#import <Carbon/Carbon.h>
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>

void kt_choose_file(void) {
    NSOpenPanel *p = [NSOpenPanel openPanel];
    p.canChooseDirectories = YES;
    p.prompt = @"Use on this key";
    p.message = @"Choose a file, folder or app to open.";
    void (^done)(NSModalResponse) = ^(NSModalResponse r) {
        const char *path = r == NSModalResponseOK ? p.URL.fileSystemRepresentation : NULL;
        if (path) kt_post("chosen", path, strlen(path));
    };
    NSWindow *w = NSApp.keyWindow;
    if (w) [p beginSheetModalForWindow:w completionHandler:done]; else [p beginWithCompletionHandler:done];
}
uint64_t kt_pasted(uint8_t *out, size_t n) {
    NSData *d = [[NSPasteboard.generalPasteboard stringForType:NSPasteboardTypeString] dataUsingEncoding:NSUTF8StringEncoding];
    if (!d || d.length > n) return 0;
    memcpy(out, d.bytes, d.length);
    return d.length;
}
void kt_screen(float *out, size_t n) {
    @autoreleasepool {
        NSPoint m = NSEvent.mouseLocation;
        NSScreen *at = NSScreen.mainScreen;
        for (NSScreen *s in NSScreen.screens) if (NSMouseInRect(m, s.frame, NO)) at = s;
        NSRect r = at.visibleFrame;
        float v[4] = {r.origin.x, r.origin.y, r.size.width, r.size.height};
        memcpy(out, v, MIN(n, 4) * sizeof *v);
    }
}
uint64_t kt_layout(uint8_t *out, size_t n) {
    static const uint8_t code[] = {0,11,8,2,14,3,5,4,34,38,40,37,46,45,31,35,12,15,1,17,32,9,13,7,16,6,29,18,19,20,21,23,22,26,28,25};
    static const char *us = "abcdefghijklmnopqrstuvwxyz0123456789";
    TISInputSourceRef src = TISCopyCurrentKeyboardLayoutInputSource();
    if (!src) return 0;
    uint64_t len = 0;
    CFDataRef d = TISGetInputSourceProperty(src, kTISPropertyUnicodeKeyLayoutData);
    bool same = true;
    for (int i = 0; d && same && us[i]; i++) {
        UniChar c[4]; UniCharCount got = 0; UInt32 dead = 0;
        UCKeyTranslate((const UCKeyboardLayout *)CFDataGetBytePtr(d), code[i], kUCKeyActionDisplay, 0, LMGetKbdType(), kUCKeyTranslateNoDeadKeysMask, &dead, 4, &got, c);
        same = got == 1 && c[0] == us[i];
    }
    if (!same) {
        NSData *t = [(__bridge NSString *)TISGetInputSourceProperty(src, kTISPropertyLocalizedName) dataUsingEncoding:NSUTF8StringEncoding];
        if (t.length <= n) { memcpy(out, t.bytes, t.length); len = t.length; }
    }
    CFRelease(src);
    return len;
}
