// Checks the native half without pressing a key, showing a window or writing to the pad. Run with scripts/test-native.sh.
#include "../kt.h"
#import <AppKit/AppKit.h>
#import <Carbon/Carbon.h>
#include <fcntl.h>
#include <pthread.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>

NSURL *kt_web_url(NSString *text);
NSArray<NSString *> *kt_text_parts(NSString *text);
CGEventRef kt_key_event(kt_press p, bool again);
uint32_t kt_recorded_code(uint16_t key, uint64_t flags);
void *kt_menu_icon(void);

static int bad;
#define CHECK(...) do { const bool ok = (__VA_ARGS__); if (!ok) bad++; printf("%s %s\n", ok ? "  ok" : "FAIL", #__VA_ARGS__); } while (0)

// Pumps AppKit the way Blood does, until an event of this kind arrives.
static uint8_t event[1 << 20];
static NSString *wait_for(NSString *kind, double seconds) {
    NSDate *end = [NSDate dateWithTimeIntervalSinceNow:seconds];
    while (end.timeIntervalSinceNow > 0) {
        for (size_t n; (n = kt_next(event, sizeof event));) {
            NSString *s = [[NSString alloc] initWithBytes:event length:n encoding:NSUTF8StringEncoding];
            if ([s isEqualToString:kind] || [s hasPrefix:[kind stringByAppendingString:@" "]]) return s;
        }
        NSEvent *e = [NSApp nextEventMatchingMask:NSEventMaskAny untilDate:[NSDate dateWithTimeIntervalSinceNow:.01] inMode:NSDefaultRunLoopMode dequeue:YES];
        if (e) [NSApp sendEvent:e];
    }
    return nil;
}

static void keys(void) {
    puts("Keycodes");
    int lost = 0;
    for (uint32_t u = 4; u < 0x74; u++) {
        const int k = kt_mac_key(u);
        const bool alias = u == 0x32 || (u >= 0x46 && u <= 0x48);
        if (k >= 0 && !alias && kt_usb_key((uint16_t)k) != u) lost++;
    }
    CHECK(lost == 0);
    CHECK(kt_mac_key(0x04) == kVK_ANSI_A && kt_mac_key(0x1D) == kVK_ANSI_Z && kt_mac_key(0x27) == kVK_ANSI_0 && kt_mac_key(0x2C) == kVK_Space);
    CHECK(kt_mac_key(0x3A) == kVK_F1 && kt_mac_key(0x45) == kVK_F12 && kt_mac_key(0x52) == kVK_UpArrow && kt_mac_key(0x58) == kVK_ANSI_KeypadEnter);
    CHECK(kt_mac_key(0x68) == kVK_F13 && kt_mac_key(0x6B) == kVK_F16 && kt_mac_key(0x6C) == kVK_F17 && kt_mac_key(0x6D) == kVK_F18 && kt_mac_key(0x6E) == kVK_F19 && kt_mac_key(0x6F) == kVK_F20);
    CHECK(kt_mac_key(0x0C04) == kVK_ANSI_A && kt_mac_key(0x5201) == -1 && kt_mac_key(0) == -1 && kt_mac_key(0xA9) == -1);
    CHECK(kt_recorded_code(kVK_ANSI_K, NSEventModifierFlagCommand | NSEventModifierFlagShift) == 0x0A0E);
    CHECK(kt_recorded_code(kVK_Escape, 0) == 0 && kt_recorded_code(kVK_Escape, NSEventModifierFlagCommand) == 0x0829);
    CHECK(kt_media_key(0xA9) == 0 && kt_media_key(0xAE) == 16 && kt_media_key(0xAD) == -1);
    kt_press p[KT_PLAN];
    CHECK(kt_key_plan(0x0A0E, true, p) == 3 && p[0].key == kVK_Shift && p[1].key == kVK_Command && p[2].key == kVK_ANSI_K && p[2].down);
    CHECK(p[0].flags == kCGEventFlagMaskShift && p[2].flags == (kCGEventFlagMaskShift | kCGEventFlagMaskCommand));
    CHECK(kt_key_plan(0x0A0E, false, p) == 3 && p[0].key == kVK_ANSI_K && !p[0].down && p[2].key == kVK_Shift && p[2].flags == 0);
    CHECK(kt_key_plan(0x5201, true, p) == 0 && kt_key_plan(0x1804, true, p) == 2 && p[0].key == kVK_RightCommand);
    // ⌘ held on the pad and V on another key is ⌘V, and ⌘ stays down after ⇧⌘K.
    CHECK(kt_join_held(p, kt_key_plan(0x19, true, p), kCGEventFlagMaskCommand) == 1 && p[0].key == kVK_ANSI_V && p[0].flags == kCGEventFlagMaskCommand);
    CHECK(kt_join_held(p, kt_key_plan(0x0A0E, false, p), kCGEventFlagMaskCommand) == 2 && p[1].key == kVK_Shift && p[1].flags == kCGEventFlagMaskCommand);
    CHECK(kt_join_held(p, kt_key_plan(0xE3, false, p), 0) == 1 && p[0].key == kVK_Command && p[0].flags == 0);
    CGEventRef e = kt_key_event((kt_press){kVK_LeftArrow, true, kCGEventFlagMaskControl}, false);
    CHECK(CGEventGetIntegerValueField(e, kCGKeyboardEventKeycode) == kVK_LeftArrow && CGEventGetFlags(e) == (kCGEventFlagMaskControl | kCGEventFlagMaskSecondaryFn | kCGEventFlagMaskNumericPad));
    CFRelease(e);
}

static void texts(void) {
    puts("Typed text");
    CHECK([kt_text_parts(@"Hi 👩‍👩‍👧‍👦\r\n\tDag") isEqualToArray:@[@"Hi 👩‍👩‍👧‍👦", @"\n", @"\t", @"Dag"]]);
    CHECK([kt_text_parts(@"0123456789012345678👋🏽") isEqualToArray:@[@"0123456789012345678", @"👋🏽"]]);
    CHECK(kt_text_parts(@"").count == 0);
    NSMutableString *tall = [NSMutableString stringWithString:@"e"];
    for (int i = 0; i < 90; i++) [tall appendString:@"\u0301"];
    NSArray<NSString *> *parts = kt_text_parts(tall);
    CHECK([[parts componentsJoinedByString:@""] isEqualToString:tall] && parts.count == 5);
}

static void addresses(void) {
    puts("Addresses");
    #define OK(s, to) CHECK([kt_web_url(@s).absoluteString isEqualToString:@to])
    #define REFUSED(s) CHECK(!kt_web_url(@s))
    OK("https://figma.com/files", "https://figma.com/files");
    OK(" figma.com ", "https://figma.com");
    OK("localhost:3000/a", "http://localhost:3000/a");
    OK("example.com:8080", "https://example.com:8080");
    OK("tel:0201234567", "tel:0201234567");
    OK("mailto:a@example.com", "mailto:a@example.com");
    OK("figma://file/abc", "figma://file/abc");
    OK("x-apple.systempreferences:com.apple.Keyboard-Settings.extension", "x-apple.systempreferences:com.apple.Keyboard-Settings.extension");
    REFUSED(""); REFUSED("file:///etc/passwd"); REFUSED("FILE:///etc/passwd"); REFUSED("javascript:alert(1)"); REFUSED("JavaScript:alert(1)"); REFUSED("data:text/html,hi"); REFUSED("/etc/passwd"); REFUSED("~/x"); REFUSED("https://");
    REFUSED("java\nscript:alert(1)"); REFUSED("smb://server/share"); REFUSED("ssh://server");
}

static void whitelist(void) {
    puts("What the pad may be asked");
    #define ALLOWED(...) kt_pad_allowed((const uint8_t[]){__VA_ARGS__}, sizeof((const uint8_t[]){__VA_ARGS__}))
    int let_in = 0;
    for (int c = 0; c < 256; c++) if (!memchr("\x01\x02\x04\x05\x07\x08\x09\x0C\x0D\x0E\x11\x12\x14\x15", c ?: 0xFF, 14)) for (int a = 0; a < 256; a++) if (ALLOWED((uint8_t)c, (uint8_t)a, 1, 1, 1, 1)) let_in++;
    CHECK(let_in == 0);
    CHECK(!ALLOWED(0x06) && !ALLOWED(0x0A) && !ALLOWED(0x0B) && !ALLOWED(0x0F, 0, 0, 28) && !ALLOWED(0x10) && !ALLOWED(0x13, 0, 0, 28));
    CHECK(ALLOWED(0x01) == 1 && ALLOWED(0x02, 3) == 2 && !ALLOWED(0x02, 9) && !ALLOWED(0x02));
    CHECK(ALLOWED(0x05, 3, 3, 2, 0, 4) == 6 && !ALLOWED(0x05, 4, 0, 0, 0, 4) && !ALLOWED(0x05, 0, 4, 0, 0, 4) && !ALLOWED(0x05, 0, 0, 0, 4));
    CHECK(!ALLOWED(0x05, 0, 0, 0, 0x7C, 0) && !ALLOWED(0x05, 0, 0, 0, 0x7C, 1) && !ALLOWED(0x05, 0, 0, 0, 0x7C, 3) && !ALLOWED(0x15, 0, 0, 0, 0x7C, 0));
    CHECK(ALLOWED(0x12, 0, 112, 16) && !ALLOWED(0x12, 0, 112, 17) && !ALLOWED(0x12, 0, 0, 29) && !ALLOWED(0x12, 0, 0, 0));
    CHECK(ALLOWED(0x07, 2, 1, 9) && ALLOWED(0x07, 0, 1, 2) && !ALLOWED(0x07, 0, 2, 2) && !ALLOWED(0x07, 1, 1, 2) && !ALLOWED(0x07, 3, 5, 2) && !ALLOWED(0x07, 3, 4, 2));
    CHECK(ALLOWED(0x15, 3, 1, 1, 0, 4) == 6 && !ALLOWED(0x15, 0, 2, 0, 0, 4) && !ALLOWED(0x15, 0, 0, 2, 0, 4));
    const uint8_t old[32] = {2, 3, 1, 2, 4, 8, 0xAA}, new[32] = {2, 3, 0, 1, 2, 4, 8};
    CHECK(!memcmp(kt_pad_rows(old), "\1\2\4\10", 4) && !memcmp(kt_pad_rows(new), "\1\2\4\10", 4));
}

static void first_hot_key(UInt32 kind) {
    EventRef e;
    CreateEvent(NULL, kEventClassKeyboard, kind, GetCurrentEventTime(), kEventAttributeNone, &e);
    SetEventParameter(e, kEventParamDirectObject, typeEventHotKeyID, sizeof(EventHotKeyID), &(EventHotKeyID){'KTRY', 0});
    EventTargetRef to = GetApplicationEventTarget();
    SetEventParameter(e, kEventParamPostTarget, typeEventTargetRef, sizeof to, &to);
    PostEventToQueue(GetMainEventQueue(), e, kEventPriorityStandard);
    ReleaseEvent(e);
}
static void shortcuts(void) {
    puts("Hidden shortcuts and recording");
    CHECK(kt_triggers((const uint32_t[]){0x0F6B, 37, 0x5201, 1, 0x0368, 5}, 6) == 2);
    // The event macOS would send, put in our own queue. No key is pressed.
    first_hot_key(kEventHotKeyPressed);
    CHECK([wait_for(@"hot", 1) isEqualToString:@"hot 37"]);
    CHECK(kt_held_modifiers() == 0x0F00);
    first_hot_key(kEventHotKeyReleased);
    CHECK([wait_for(@"hotup", 1) isEqualToString:@"hotup 37"]);
    CHECK(kt_held_modifiers() == 0);
    // Locking, sleeping or pulling the pad out lets go of what was held.
    first_hot_key(kEventHotKeyPressed);
    CHECK([wait_for(@"hot", 1) isEqualToString:@"hot 37"]);
    [NSWorkspace.sharedWorkspace.notificationCenter postNotificationName:NSWorkspaceWillSleepNotification object:nil];
    CHECK([wait_for(@"hotup", 1) isEqualToString:@"hotup 37"] && kt_held_modifiers() == 0);
    uint32_t all[180];
    for (uint32_t i = 0; i < 90; i++) { all[i * 2] = (i % 15 + 1) << 8 | (i / 15 ? 0x6A + i / 15 : 0x68); all[i * 2 + 1] = i; }
    CHECK(kt_triggers(all, 180) == 90);
    CHECK(kt_triggers(NULL, 0) == 0);
    kt_record(true);
    [NSApp postEvent:[NSEvent keyEventWithType:NSEventTypeKeyDown location:NSZeroPoint modifierFlags:NSEventModifierFlagCommand timestamp:0 windowNumber:0 context:nil
                                    characters:@"q" charactersIgnoringModifiers:@"q" isARepeat:NO keyCode:kVK_ANSI_Q] atStart:NO];
    CHECK([wait_for(@"recorded", 1) isEqualToString:@"recorded 2068"]);
}

static void *agent(void *answer) {
    static const char ask[] = "{\"client\":\"Test\",\n\"tool\":\"look\"}";
    for (int i = 0; i < 2; i++) *(uint64_t *)answer = kt_call((const uint8_t *)ask, sizeof ask - 1, false, (uint8_t *)answer + 8, 100);
    return NULL;
}
static int plug(void) {
    struct sockaddr_un a = {.sun_family = AF_UNIX, .sun_path = "./Library/Application Support/Keytray/agent.sock"};
    const int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    return connect(fd, (struct sockaddr *)&a, sizeof a) ? -1 : fd;
}
static void line_to_agents(void) {
    puts("Agents");
    struct stat s;
    CHECK(!stat("Library/Application Support/Keytray", &s) && (s.st_mode & 0777) == 0700);
    CHECK(!stat("Library/Application Support/Keytray/agent.sock", &s) && (s.st_mode & 0777) == 0600);
    static uint64_t answer[20];
    pthread_t t;
    pthread_create(&t, NULL, agent, answer);
    for (int i = 0; i < 2; i++) {
        NSString *ask = wait_for(@"ask", 2);
        CHECK([ask hasSuffix:@" {\"client\":\"Test\", \"tool\":\"look\"}"]);
        static const char yes[] = "{\"ok\":true,\n\"text\":\"Hi\"}";
        kt_reply((uint32_t)[ask componentsSeparatedByString:@" "][1].intValue, (const uint8_t *)yes, sizeof yes - 1);
    }
    pthread_join(t, NULL);
    CHECK(answer[0] == 24 && !memcmp(answer + 1, "{\"ok\":true, \"text\":\"Hi\"}", 24));
    char b[200];
    const int fd = plug();
    CHECK(fd >= 0 && write(fd, "nope\n{\"client\":\"Two\"}\n{\"client\":\"Three\",\"n\":2}\n", 47) == 47);
    NSString *first = wait_for(@"ask", 1);
    CHECK([first hasSuffix:@"{\"client\":\"Two\"}"] && !wait_for(@"ask", .1));
    CHECK(read(fd, b, sizeof b) > 0 && strstr(b, "wasn't JSON"));
    kt_reply((uint32_t)[first componentsSeparatedByString:@" "][1].intValue, (const uint8_t *)"{}", 2);
    // Under another name now, so the first one has left.
    CHECK([wait_for(@"gone", 1) isEqualToString:@"gone Two"] && [wait_for(@"ask", 1) hasSuffix:@"\"n\":2}"]);
    close(fd);
    CHECK([wait_for(@"gone", 1) isEqualToString:@"gone Three"]);
    // Someone who sends rubbish and never reads the answers can't hold up the others.
    const int rude = plug(), late = plug();
    fcntl(rude, F_SETFL, O_NONBLOCK);
    setsockopt(rude, SOL_SOCKET, SO_NOSIGPIPE, &(int){1}, sizeof(int));
    static char junk[400000];
    for (size_t i = 0; i < sizeof junk; i++) junk[i] = i & 1 ? '\n' : 'x';
    for (size_t sent = 0, waits = 0; sent < sizeof junk && waits < 100;) {
        const ssize_t k = write(rude, junk + sent, sizeof junk - sent);
        if (k > 0) sent += (size_t)k; else if (errno == EAGAIN) { waits++; usleep(10000); } else break;
    }
    CHECK(write(late, "{\"client\":\"Late\"}\n", 18) == 18 && [wait_for(@"ask", 9) hasSuffix:@"{\"client\":\"Late\"}"]);
    close(rude); close(late);
    // A second Keytray finds the first one and brings it forward.
    CHECK(kt_link_start((const uint8_t *)".", 1) == -2);
    CHECK(wait_for(@"reopen", 1) != nil);
}

static void mac(void) {
    puts("macOS");
    [NSAppleEventManager.sharedAppleEventManager dispatchRawAppleEvent:[NSAppleEventDescriptor appleEventWithEventClass:kCoreEventClass eventID:kAEReopenApplication
        targetDescriptor:NSAppleEventDescriptor.currentProcessDescriptor returnID:kAutoGenerateReturnID transactionID:kAnyTransactionID].aeDesc withRawReply:&(AppleEvent){0} handlerRefCon:&bad];
    CHECK(wait_for(@"reopen", 1) != nil);
    kt_list(0);
    NSString *apps = wait_for(@"apps", 10);
    CHECK([apps containsString:@"com.apple.Safari\tSafari\t"] && [apps containsString:@"com.apple.finder\tFinder\t"] && [apps containsString:@"com.apple.Terminal\t"]);
    printf("     %lu apps\n", (unsigned long)[apps componentsSeparatedByString:@"\n"].count);
    kt_list(1);
    CHECK(wait_for(@"shortcuts", 10) != nil);
    kt_run(5, 0, (const uint8_t *)"file:///etc/passwd", 18, 0);
    CHECK([wait_for(@"failed", 1) containsString:@"can't open this address"]);
    kt_run(4, 0, (const uint8_t *)"/Applications/Not There.app", 27, 0);
    CHECK([wait_for(@"failed", 1) isEqualToString:@"failed Keytray can't find Not There.app. Choose it again."]);
    kt_run(6, 0, (const uint8_t *)"--no such shortcut", 18, 0);
    CHECK([wait_for(@"failed", 20) containsString:@"--no such shortcut"]);
    CHECK(!kt_at_login(0) && !kt_quiet());
    printf("     dark %d, may press keys %d\n", kt_is_dark(), kt_may_press(false));
}

static void pad(void) {
    puts("The pad, only reading");
    if (kt_pad_state() != 2) { printf("     not plugged in (%d), skipped\n", kt_pad_state()); return; }
    uint8_t r[32];
    #define ASK(...) kt_pad_ask((const uint8_t[]){__VA_ARGS__}, sizeof((const uint8_t[]){__VA_ARGS__}), r, 32)
    CHECK(ASK(0x05, 0, 0, 0, 0, 4) == -1); // KEYTRAY_PAD=read refuses it before anything is sent
    CHECK(ASK(0x01) == 0 && r[1] == 0 && r[2] == 12);
    CHECK(ASK(0x11) == 0 && r[1] == 4);
    const double from = CFAbsoluteTimeGetCurrent();
    int answered = 0;
    static uint8_t map[128];
    for (int o = 0; o < 128; o += 28) { const int n = MIN(28, 128 - o); if (!ASK(0x12, 0, (uint8_t)o, (uint8_t)n)) { answered++; memcpy(map + o, r + 4, (size_t)n); } }
    int same = 0;
    for (int l = 0; l < 4; l++) for (int k = 0; k < 16; k++) same += !ASK(0x04, (uint8_t)l, (uint8_t)(k / 4), (uint8_t)(k % 4)) && !memcmp(r + 4, map + l * 32 + k * 2, 2);
    CHECK(answered == 5 && same == 64);
    printf("     69 answers in %.0f ms\n", (CFAbsoluteTimeGetCurrent() - from) * 1000);
    CHECK(ASK(0x14, 0, 1, 1) == 0 && ASK(0x08, 2, 1) == 0 && ASK(0x08, 3, 4) == 0 && ASK(0x0D) == 0);
    CHECK(ASK(0x02, 3, 0, 0, 0, 0, 0xAA) == 0);
    printf("     pressed keys: %02X %02X %02X %02X %02X (%s firmware layout)\n", r[2], r[3], r[4], r[5], r[6], r[6] == 0xAA ? "older" : "newer");
    // Two threads asking at once still get their own answers while key presses are being watched.
    kt_pad_watch(true);
    __block int wrong = 0;
    dispatch_apply(2, dispatch_get_global_queue(0, 0), ^(size_t who) {
        uint8_t a[32];
        for (uint8_t i = 0; i < 40; i++) {
            const uint8_t q[4] = {0x04, i % 4, i / 4 % 4, (uint8_t)who};
            if (kt_pad_ask(q, 4, a, 32) || memcmp(a, q, 4) || memcmp(a + 4, map + q[1] * 32 + q[2] * 8 + q[3] * 2, 2)) __atomic_add_fetch(&wrong, 1, __ATOMIC_RELAXED);
        }
    });
    CHECK(wrong == 0);
    const char *s = getenv("KEYTRAY_WATCH"); // seconds to press keys on the pad and see them reported
    for (NSDate *end = [NSDate dateWithTimeIntervalSinceNow:s ? atof(s) : 0]; end.timeIntervalSinceNow > 0;) { NSString *m = wait_for(@"matrix", .2); if (m) puts(m.UTF8String); }
    kt_pad_watch(false);
}

int main(int argc, char **argv) {
    @autoreleasepool {
        setenv("KEYTRAY_PAD", "read", 0); // KEYTRAY_PAD=off leaves the pad alone
        setenv("HOME", ".", 1); // the socket's path has to stay short, and the current folder is a temporary one
        keys();
        texts();
        addresses();
        whitelist();
        puts("Starting");
        CHECK(kt_start(NULL, 0, (const uint8_t *)".", 1) >= 0);
        NSString *front = wait_for(@"app", 1);
        CHECK([front componentsSeparatedByString:@"\t"].count == 3);
        [NSThread sleepForTimeInterval:.7];
        line_to_agents();
        shortcuts();
        mac();
        pad();
        if (argc > 1) {
            NSImage *icon = (__bridge_transfer NSImage *)kt_menu_icon();
            NSBitmapImageRep *b = [[NSBitmapImageRep alloc] initWithBitmapDataPlanes:NULL pixelsWide:144 pixelsHigh:144 bitsPerSample:8 samplesPerPixel:4 hasAlpha:YES isPlanar:NO colorSpaceName:NSDeviceRGBColorSpace bytesPerRow:0 bitsPerPixel:0];
            NSGraphicsContext.currentContext = [NSGraphicsContext graphicsContextWithBitmapImageRep:b];
            [NSColor.whiteColor set];
            NSRectFill(NSMakeRect(0, 0, 144, 144));
            [icon drawInRect:NSMakeRect(0, 0, 144, 144)];
            [[b representationUsingType:NSBitmapImageFileTypePNG properties:@{}] writeToFile:@(argv[1]) atomically:YES];
        }
        printf(bad ? "%d failed\n" : "all good\n", bad);
        return bad != 0;
    }
}
