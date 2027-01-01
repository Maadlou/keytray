// Events for the app, and everything it needs from macOS itself: hidden shortcuts, the app in front, lists, the menu
// bar, recording a shortcut, the clipboard, light and dark, permissions, login. Actions are in act.m, agents in link.m.
#include "kt.h"
#import <AppKit/AppKit.h>
#import <Carbon/Carbon.h>
#import <ServiceManagement/ServiceManagement.h>
#import <objc/runtime.h>
#include <crt_externs.h>
#include <fcntl.h>
#include <pthread.h>
#include <unistd.h>
#include <utmpx.h>

// Events

enum { LARGEST_EVENT = 1 << 20 };
static int pipefd[2] = {-1, -1};
static NSMutableArray<NSData *> *events;
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;

void kt_post(const char *kind, const void *text, size_t n) {
    @autoreleasepool {
        NSMutableData *d = [NSMutableData dataWithBytes:kind length:strlen(kind)];
        if (text && n) { [d appendBytes:" " length:1]; [d appendBytes:text length:n]; }
        if (d.length > LARGEST_EVENT) return;
        pthread_mutex_lock(&lock);
        if (!events) events = [NSMutableArray new];
        [events addObject:d];
        pthread_mutex_unlock(&lock);
        if (pipefd[1] >= 0) (void)write(pipefd[1], "!", 1);
    }
}
static void post(const char *kind, NSString *text) {
    @autoreleasepool {
        NSData *d = [text dataUsingEncoding:NSUTF8StringEncoding];
        kt_post(kind, d.bytes, d.length);
    }
}
uint64_t kt_next(uint8_t *out, size_t n) {
    @autoreleasepool {
        NSData *d;
        pthread_mutex_lock(&lock);
        do {
            d = events.firstObject;
            if (d) [events removeObjectAtIndex:0];
            if (d.length > n) NSLog(@"Keytray dropped an event of %lu bytes: only %lu fit", (unsigned long)d.length, (unsigned long)n);
        } while (d.length > n);
        if (!d) { char b[256]; while (read(pipefd[0], b, sizeof b) > 0) {} }
        pthread_mutex_unlock(&lock);
        if (d) memcpy(out, d.bytes, d.length);
        return d.length;
    }
}
bool kt_waiting(void) {
    pthread_mutex_lock(&lock);
    const bool yes = events.count > 0;
    pthread_mutex_unlock(&lock);
    return yes;
}
static NSString *text_of(const uint8_t *t, size_t n) {
    return [[NSString alloc] initWithBytes:t length:n encoding:NSUTF8StringEncoding] ?: @"";
}
// Blood calls in without an autorelease pool, so whatever makes objects on the main thread brings its own.
static void on_main(dispatch_block_t work) {
    if (NSThread.isMainThread) { @autoreleasepool { work(); } } else dispatch_async(dispatch_get_main_queue(), work);
}

// Hidden shortcuts. Blood's window code keeps its own list with another signature, and each handler passes on what isn't its own.

enum { HOT_TAG = 'KTRY', MOST = 128 };
static struct { uint32_t code, id; EventHotKeyRef ref; bool down; } hot[MOST];
static size_t hot_n;
static _Atomic uint32_t held_modifiers;
static bool recording;

uint32_t kt_held_modifiers(void) { return held_modifiers; }
static void hot_changed(size_t i, bool down) {
    if (hot[i].down == down) return;
    hot[i].down = down;
    uint32_t m = 0;
    for (size_t k = 0; k < hot_n; k++) if (hot[k].down) m |= hot[k].code & 0x1F00;
    held_modifiers = m;
    post(down ? "hot" : "hotup", @(hot[i].id).stringValue);
}
static OSStatus on_hot(EventHandlerCallRef next, EventRef e, void *c) {
    (void)next; (void)c;
    EventHotKeyID k = {0};
    if (GetEventParameter(e, kEventParamDirectObject, typeEventHotKeyID, NULL, sizeof k, NULL, &k) || k.signature != HOT_TAG || k.id >= hot_n) return eventNotHandledErr;
    const bool down = GetEventKind(e) == kEventHotKeyPressed;
    if (!down || !recording) hot_changed(k.id, down);
    return noErr;
}
// When the pad is pulled out, the screen locks or the Mac sleeps, macOS may never say that a key came up.
void kt_let_go(void) { on_main(^{ for (size_t i = 0; i < hot_n; i++) hot_changed(i, false); }); }
uint32_t kt_triggers(const uint32_t *p, size_t n) {
    static EventHandlerRef handler;
    if (!handler) {
        const EventTypeSpec kinds[] = {{kEventClassKeyboard, kEventHotKeyPressed}, {kEventClassKeyboard, kEventHotKeyReleased}};
        if (InstallEventHandler(GetApplicationEventTarget(), on_hot, 2, kinds, NULL, &handler)) return 0;
    }
    for (size_t i = 0; i < hot_n; i++) { hot_changed(i, false); UnregisterEventHotKey(hot[i].ref); }
    hot_n = 0;
    for (size_t i = 0; i + 1 < n && hot_n < MOST; i += 2) {
        const int key = kt_mac_key(p[i]);
        const uint32_t m = p[i] >> 8;
        if (key < 0) continue;
        const UInt32 mods = (m & 1 ? controlKey : 0) | (m & 2 ? shiftKey : 0) | (m & 4 ? optionKey : 0) | (m & 8 ? cmdKey : 0);
        EventHotKeyRef ref = NULL;
        if (RegisterEventHotKey((UInt32)key, mods, (EventHotKeyID){HOT_TAG, (UInt32)hot_n}, GetApplicationEventTarget(), 0, &ref) || !ref) continue;
        hot[hot_n].code = p[i]; hot[hot_n].id = p[i + 1]; hot[hot_n].ref = ref; hot[hot_n].down = false;
        hot_n++;
    }
    return (uint32_t)hot_n;
}

// Recording a shortcut. Blood hands key presses to its own views, so an NSEvent monitor never sees them. This sits where
// both get their events from.

static void *system_shortcuts_off;
static void stop_recording(uint32_t code) {
    recording = false;
    if (system_shortcuts_off) { PopSymbolicHotKeyMode(system_shortcuts_off); system_shortcuts_off = NULL; }
    post("recorded", @(code).stringValue);
}
uint32_t kt_recorded_code(uint16_t key, uint64_t flags) {
    const uint32_t mods = (flags & NSEventModifierFlagControl ? 0x100 : 0) | (flags & NSEventModifierFlagShift ? 0x200 : 0)
        | (flags & NSEventModifierFlagOption ? 0x400 : 0) | (flags & NSEventModifierFlagCommand ? 0x800 : 0);
    if (key == kVK_Escape && !mods) return 0;
    const uint32_t usage = kt_usb_key(key);
    return usage ? mods | usage : 0;
}
@interface NSApplication (Keytray) @end
@implementation NSApplication (Keytray)
- (NSEvent *)kt_nextEventMatchingMask:(NSEventMask)mask untilDate:(NSDate *)until inMode:(NSRunLoopMode)mode dequeue:(BOOL)take {
    NSEvent *e = [self kt_nextEventMatchingMask:mask untilDate:until inMode:mode dequeue:take];
    if (!recording || !take || e.type != NSEventTypeKeyDown) return e;
    if (!e.isARepeat) stop_recording(kt_recorded_code(e.keyCode, e.modifierFlags));
    return nil;
}
@end
void kt_record(bool on) {
    static dispatch_once_t once;
    dispatch_once(&once, ^{
        method_exchangeImplementations(class_getInstanceMethod(NSApplication.class, @selector(nextEventMatchingMask:untilDate:inMode:dequeue:)),
                                       class_getInstanceMethod(NSApplication.class, @selector(kt_nextEventMatchingMask:untilDate:inMode:dequeue:)));
        [NSNotificationCenter.defaultCenter addObserverForName:NSApplicationDidResignActiveNotification object:nil queue:nil
            usingBlock:^(NSNotification *n) { (void)n; if (recording) stop_recording(0); }];
    });
    if (on == recording) return;
    recording = on;
    // Lets shortcuts macOS keeps for itself, such as Command Shift 4, be recorded too. Needs the Accessibility permission.
    if (on) system_shortcuts_off = PushSymbolicHotKeyMode(kHIHotKeyModeAllDisabled);
    else if (system_shortcuts_off) { PopSymbolicHotKeyMode(system_shortcuts_off); system_shortcuts_off = NULL; }
}

// Apps and Shortcuts

static NSString *app_line(NSString *bundle, NSString *name, NSString *path) {
    NSCharacterSet *breaks = [NSCharacterSet characterSetWithCharactersInString:@"\t\r\n"];
    NSMutableArray *parts = [NSMutableArray new];
    for (NSString *s in @[bundle ?: @"", name ?: @"", path ?: @""]) [parts addObject:[[s componentsSeparatedByCharactersInSet:breaks] componentsJoinedByString:@" "]];
    return [parts componentsJoinedByString:@"\t"];
}
static void post_front(NSRunningApplication *a) {
    if (!a) return;
    const bool me = a.processIdentifier == getpid();
    post("app", app_line(me ? @"app.keytray.mac" : a.bundleIdentifier, me ? @"Keytray" : a.localizedName, a.bundleURL.path ?: a.executableURL.path));
}
static NSArray<NSString *> *find_apps(void) {
    NSFileManager *fm = NSFileManager.defaultManager;
    NSMutableDictionary<NSString *, NSString *> *found = [NSMutableDictionary new];
    NSMutableArray<NSString *> *paths = [NSMutableArray new];
    for (NSString *root in @[@"/Applications", [NSHomeDirectory() stringByAppendingPathComponent:@"Applications"], @"/System/Applications"]) {
        for (NSString *a in [fm contentsOfDirectoryAtPath:root error:nil]) {
            NSString *p = [root stringByAppendingPathComponent:a];
            if ([a hasSuffix:@".app"]) { [paths addObject:p]; continue; }
            for (NSString *b in [a hasPrefix:@"."] ? @[] : [fm contentsOfDirectoryAtPath:p error:nil]) if ([b hasSuffix:@".app"]) [paths addObject:[p stringByAppendingPathComponent:b]];
        }
    }
    [paths addObjectsFromArray:@[@"/System/Library/CoreServices/Finder.app", @"/Applications/Safari.app"]];
    for (NSString *p in paths) {
        NSDictionary *info = CFBridgingRelease(CFBundleCopyInfoDictionaryForURL((__bridge CFURLRef)[NSURL fileURLWithPath:p]));
        NSString *bundle = info[@"CFBundleIdentifier"];
        if (!bundle || found[bundle]) continue;
        NSString *name = [fm displayNameAtPath:p];
        found[bundle] = app_line(bundle, [name hasSuffix:@".app"] ? name.stringByDeletingPathExtension : name, p);
    }
    return [found.allValues sortedArrayUsingComparator:^(NSString *a, NSString *b) {
        return [[a componentsSeparatedByString:@"\t"][1] localizedStandardCompare:[b componentsSeparatedByString:@"\t"][1]];
    }];
}
static NSString *shortcut_names(void) {
    NSTask *t = [NSTask new];
    NSPipe *out = [NSPipe pipe];
    t.executableURL = [NSURL fileURLWithPath:@"/usr/bin/shortcuts"];
    t.arguments = @[@"list"];
    t.standardOutput = out; t.standardError = NSFileHandle.fileHandleWithNullDevice; t.standardInput = NSFileHandle.fileHandleWithNullDevice;
    if (![t launchAndReturnError:nil]) return @"";
    NSData *d = [out.fileHandleForReading readDataToEndOfFile];
    return [[[NSString alloc] initWithData:d encoding:NSUTF8StringEncoding] stringByTrimmingCharactersInSet:NSCharacterSet.newlineCharacterSet];
}
void kt_list(uint32_t what) {
    dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^{
        if (what == 0) post("apps", [find_apps() componentsJoinedByString:@"\n"]);
        else if (what == 1) post("shortcuts", shortcut_names());
    });
}

// Menu bar

@interface KtMenu : NSObject @end
@implementation KtMenu
- (void)pick:(NSMenuItem *)i { post("menu", i.representedObject); }
- (void)letGo:(NSNotification *)n { (void)n; kt_let_go(); }
- (void)theme:(NSNotification *)n {
    (void)n;
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, NSEC_PER_SEC / 10), dispatch_get_main_queue(), ^{ kt_post("theme", kt_is_dark() ? "1" : "0", 1); });
}
- (void)reopen:(NSAppleEventDescriptor *)e reply:(NSAppleEventDescriptor *)r { (void)e; (void)r; kt_post("reopen", NULL, 0); }
@end
static KtMenu *target;

// The pad: a rounded square with 12 keys, the roller, the knob and two touch marks.
static NSImage *menu_icon(void) {
    NSImage *i = [NSImage imageWithSize:NSMakeSize(18, 18) flipped:YES drawingHandler:^BOOL(NSRect r) {
        (void)r;
        [NSColor.blackColor set];
        NSBezierPath *body = [NSBezierPath bezierPathWithRoundedRect:NSMakeRect(1.6, 1.6, 14.8, 14.8) xRadius:3.6 yRadius:3.6];
        body.lineWidth = 1.2;
        [body stroke];
        for (int row = 0; row < 4; row++) for (int col = 0; col < 4; col++) {
            const NSRect at = NSMakeRect(3.8 + col * 2.8, 3.8 + row * 2.8, 2, 2);
            const CGFloat round = (row == 0 && col == 3) || (row == 3 && (col == 0 || col == 3)) ? 1 : .4;
            [[NSBezierPath bezierPathWithRoundedRect:at xRadius:round yRadius:round] fill];
        }
        return YES;
    }];
    i.template = YES;
    return i;
}
void *kt_menu_icon(void) { return (__bridge_retained void *)menu_icon(); }

void kt_menu(const uint8_t *t, size_t n) {
    if (!target) return;
    NSString *text = text_of(t, n);
    on_main(^{
        static NSStatusItem *item;
        if (!text.length) {
            if (item) [NSStatusBar.systemStatusBar removeStatusItem:item];
            item = nil;
            return;
        }
        if (!item) {
            item = [NSStatusBar.systemStatusBar statusItemWithLength:NSSquareStatusItemLength];
            item.button.image = menu_icon();
            item.button.accessibilityLabel = @"Keytray";
        }
        NSMenu *m = [NSMenu new];
        m.autoenablesItems = NO;
        for (NSString *line in [text componentsSeparatedByString:@"\n"]) {
            if (!line.length) continue;
            if ([line isEqualToString:@"-"]) { [m addItem:NSMenuItem.separatorItem]; continue; }
            NSArray<NSString *> *p = [line componentsSeparatedByString:@"\t"];
            NSString *flags = p.count > 2 ? p[2] : @"";
            NSMenuItem *i = [[NSMenuItem alloc] initWithTitle:p.count > 1 ? p[1] : p[0] action:@selector(pick:) keyEquivalent:@""];
            i.target = target;
            i.representedObject = p[0];
            i.state = [flags containsString:@"c"] ? NSControlStateValueOn : NSControlStateValueOff;
            i.enabled = ![flags containsString:@"d"];
            [m addItem:i];
        }
        item.menu = m;
    });
}

// The rest

void kt_copy(const uint8_t *t, size_t n) {
    NSPasteboard *p = NSPasteboard.generalPasteboard;
    [p clearContents];
    [p setString:text_of(t, n) forType:NSPasteboardTypeString];
}
bool kt_is_dark(void) {
    CFPreferencesAppSynchronize(kCFPreferencesAnyApplication);
    NSString *s = CFBridgingRelease(CFPreferencesCopyAppValue(CFSTR("AppleInterfaceStyle"), kCFPreferencesAnyApplication));
    return [s isKindOfClass:NSString.class] && [s isEqualToString:@"Dark"];
}
// Watches for the answer for five minutes after asking, then stops looking.
bool kt_may_press(bool ask) {
    const bool yes = AXIsProcessTrusted();
    if (yes || !ask) return yes;
    AXIsProcessTrustedWithOptions((__bridge CFDictionaryRef)@{(__bridge NSString *)kAXTrustedCheckOptionPrompt: @YES});
    static dispatch_source_t timer;
    static int left;
    left = 300;
    if (timer) return false;
    timer = dispatch_source_create(DISPATCH_SOURCE_TYPE_TIMER, 0, 0, dispatch_get_main_queue());
    dispatch_source_set_timer(timer, DISPATCH_TIME_NOW, NSEC_PER_SEC, NSEC_PER_SEC / 5);
    dispatch_source_set_event_handler(timer, ^{
        const bool now = AXIsProcessTrusted();
        if (now) kt_post("press", "1", 1);
        if (now || --left <= 0) { dispatch_source_cancel(timer); timer = nil; }
    });
    dispatch_resume(timer);
    return false;
}
bool kt_at_login(uint32_t set) {
    if (![NSBundle.mainBundle.bundlePath hasSuffix:@".app"]) {
        if (set == 1) post("failed", @"Only Keytray.app can open at login.");
        return false;
    }
    SMAppService *me = SMAppService.mainAppService;
    NSError *e = nil;
    if (set == 1 && (![me registerAndReturnError:&e] || me.status == SMAppServiceStatusRequiresApproval)) post("failed", @"macOS didn't let Keytray open at login. Turn it on in System Settings, General, Login Items.");
    if (set == 2 && me.status == SMAppServiceStatusEnabled && ![me unregisterAndReturnError:&e]) post("failed", @"macOS didn't let Keytray turn this off. Do it in System Settings, General, Login Items.");
    return me.status == SMAppServiceStatusEnabled;
}
void kt_front(bool dock) {
    on_main(^{
        const NSApplicationActivationPolicy p = dock ? NSApplicationActivationPolicyRegular : NSApplicationActivationPolicyAccessory;
        if (NSApp.activationPolicy != p) [NSApp setActivationPolicy:p];
        if (dock) [NSApp activateIgnoringOtherApps:YES];
    });
}
static bool just_logged_in(void) {
    const time_t now = time(NULL);
    bool yes = false;
    struct utmpx *u;
    setutxent();
    while ((u = getutxent())) if (u->ut_type == USER_PROCESS && !strcmp(u->ut_line, "console") && now - u->ut_tv.tv_sec < 90) yes = true;
    endutxent();
    return yes;
}
static bool started_with(const char *flag) {
    for (int i = 1; i < *_NSGetArgc(); i++) if (!strcmp((*_NSGetArgv())[i], flag)) return true;
    return false;
}
bool kt_quiet(void) {
    if (started_with("--background")) return true;
    return just_logged_in() && kt_at_login(0);
}
uint64_t kt_assets(uint8_t *out, size_t n) {
    NSString *beside = [NSBundle.mainBundle.executablePath.stringByDeletingLastPathComponent stringByAppendingPathComponent:@"../assets"].stringByStandardizingPath;
    for (NSString *p in @[[NSBundle.mainBundle.resourcePath stringByAppendingPathComponent:@"assets"], beside, @"assets"]) {
        const char *s = p.fileSystemRepresentation;
        if (access(s, R_OK) || strlen(s) > n) continue;
        memcpy(out, s, strlen(s));
        return strlen(s);
    }
    return 0;
}

int32_t kt_start(const uint8_t *assets, size_t an, const uint8_t *home, size_t hn) {
    (void)assets; (void)an;
    if (pipefd[0] >= 0) return -1;
    const int32_t listening = kt_link_start(home, hn);
    if (listening == -2) return -2;
    if (pipe(pipefd)) return -1;
    for (int i = 0; i < 2; i++) { fcntl(pipefd[i], F_SETFL, O_NONBLOCK); fcntl(pipefd[i], F_SETFD, FD_CLOEXEC); }
    if (listening) post("failed", @"Agents can't connect to Keytray right now. Open Keytray again to fix it.");
    if (started_with("--headless")) return pipefd[0]; // only the agents' line: no menu bar, no pad
    [NSApplication sharedApplication];
    if (kt_quiet()) kt_front(false);
    target = [KtMenu new];
    // A click on the Dock icon, or opening Keytray again. AppKit puts its own handler in place when it finishes launching.
    void (^watch_reopen)(void) = ^{
        [NSAppleEventManager.sharedAppleEventManager setEventHandler:target andSelector:@selector(reopen:reply:) forEventClass:kCoreEventClass andEventID:kAEReopenApplication];
    };
    watch_reopen();
    [NSNotificationCenter.defaultCenter addObserverForName:NSApplicationDidFinishLaunchingNotification object:nil queue:nil
        usingBlock:^(NSNotification *n) { (void)n; dispatch_async(dispatch_get_main_queue(), watch_reopen); }];
    // Or macOS slows Keytray down while no window shows, and keys lag. It doesn't keep the Mac awake.
    static __unused id awake;
    awake = [NSProcessInfo.processInfo beginActivityWithOptions:NSActivityUserInitiatedAllowingIdleSystemSleep reason:@"Runs the keys on the Creator Micro"];
    NSWorkspace *w = NSWorkspace.sharedWorkspace;
    [w.notificationCenter addObserverForName:NSWorkspaceDidActivateApplicationNotification object:nil queue:nil
        usingBlock:^(NSNotification *n) { post_front(n.userInfo[NSWorkspaceApplicationKey]); }];
    post_front(w.frontmostApplication);
    for (NSString *name in @[NSWorkspaceWillSleepNotification, NSWorkspaceSessionDidResignActiveNotification]) [w.notificationCenter addObserver:target selector:@selector(letGo:) name:name object:nil];
    // These wait until an app is in front unless they're asked for right away.
    NSDistributedNotificationCenter *all = NSDistributedNotificationCenter.defaultCenter;
    [all addObserver:target selector:@selector(theme:) name:@"AppleInterfaceThemeChangedNotification" object:nil suspensionBehavior:NSNotificationSuspensionBehaviorDeliverImmediately];
    [all addObserver:target selector:@selector(letGo:) name:@"com.apple.screenIsLocked" object:nil suspensionBehavior:NSNotificationSuspensionBehaviorDeliverImmediately];
    kt_pad_start();
    return pipefd[0];
}
