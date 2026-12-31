// Doing what a key says: pressing keys, typing, media, opening things, Shortcuts, the microphone. In order, on one queue.
#include "kt.h"
#import <AppKit/AppKit.h>
#import <Carbon/Carbon.h>
#import <CoreAudio/CoreAudio.h>
#import <IOKit/hidsystem/ev_keymap.h>

// `Kind` in src/model.blood, in its order.
enum { NONE, KEYS, MEDIA, LAYER, OPEN, WEB, SHORTCUT, TEXT, MIC };

static dispatch_queue_t queue(void) {
    static dispatch_queue_t q;
    static dispatch_once_t once;
    dispatch_once(&once, ^{ q = dispatch_queue_create("keytray.actions", dispatch_queue_attr_make_with_qos_class(DISPATCH_QUEUE_SERIAL, QOS_CLASS_USER_INTERACTIVE, 0)); });
    return q;
}
static void failed(NSString *why) {
    NSData *d = [why dataUsingEncoding:NSUTF8StringEncoding];
    kt_post("failed", d.bytes, d.length);
}
static void pause_ms(unsigned ms) { usleep(ms * 1000); }

// Keycodes. A QMK code is a USB keyboard usage with modifiers above it: 1 control, 2 shift, 4 option, 8 command, 16 for the right-hand ones.

static const uint8_t KEY_OF[0x74] = { // macOS key by usage, 0xFF for none
    0xFF, 0xFF, 0xFF, 0xFF, 0, 11, 8, 2, 14, 3, 5, 4, 34, 38, 40, 37, 46, 45, 31, 35, 12, 15, 1, 17, 32, 9, 13, 7, 16, 6,
    18, 19, 20, 21, 23, 22, 26, 28, 25, 29, 36, 53, 51, 48, 49, 27, 24, 33, 30, 42, 42, 41, 39, 50, 43, 47, 44, 57,
    122, 120, 99, 118, 96, 97, 98, 100, 101, 109, 103, 111, 105, 107, 113, 114, 115, 116, 117, 119, 121, 124, 123, 125, 126,
    71, 75, 67, 78, 69, 76, 83, 84, 85, 86, 87, 88, 89, 91, 92, 82, 65, 10, 110, 0xFF, 81, 105, 107, 113, 106, 64, 79, 80, 90,
    0xFF, 0xFF, 0xFF, 0xFF,
};
static const uint8_t MODIFIER[8] = {kVK_Control, kVK_Shift, kVK_Option, kVK_Command, kVK_RightControl, kVK_RightShift, kVK_RightOption, kVK_RightCommand};
static const uint64_t FLAG[4] = {kCGEventFlagMaskControl, kCGEventFlagMaskShift, kCGEventFlagMaskAlternate, kCGEventFlagMaskCommand};

int kt_mac_key(uint32_t code) {
    const uint32_t u = code & 0xFF;
    if (code > 0x1FFF) return -1;
    if (u >= 0xE0 && u <= 0xE7) return MODIFIER[u - 0xE0];
    return u < sizeof KEY_OF && KEY_OF[u] != 0xFF ? KEY_OF[u] : -1;
}
uint32_t kt_usb_key(uint16_t key) {
    for (uint32_t u = 4; u < sizeof KEY_OF; u++) {
        if (u == 0x32 || (u >= 0x46 && u <= 0x48)) continue; // other names for backslash and F13 to F15
        if (KEY_OF[u] == key) return u;
    }
    return 0;
}
int kt_media_key(uint32_t code) {
    switch (code) {
    case 0xA8: return NX_KEYTYPE_MUTE;
    case 0xA9: return NX_KEYTYPE_SOUND_UP;
    case 0xAA: return NX_KEYTYPE_SOUND_DOWN;
    case 0xAB: return NX_KEYTYPE_NEXT;
    case 0xAC: return NX_KEYTYPE_PREVIOUS;
    case 0xAE: return NX_KEYTYPE_PLAY;
    case 0xB0: return NX_KEYTYPE_EJECT;
    case 0xBB: return NX_KEYTYPE_FAST;
    case 0xBC: return NX_KEYTYPE_REWIND;
    case 0xBD: return NX_KEYTYPE_BRIGHTNESS_UP;
    case 0xBE: return NX_KEYTYPE_BRIGHTNESS_DOWN;
    default: return -1;
    }
}

// Pressing keys

size_t kt_key_plan(uint32_t code, bool down, kt_press out[KT_PLAN]) {
    const int key = kt_mac_key(code);
    const uint32_t mods = code >> 8 & 15, right = code >> 12 & 1 ? 4 : 0;
    uint64_t flags = 0;
    size_t n = 0;
    if (key < 0) return 0;
    if (!down) {
        for (int i = 0; i < 4; i++) if (mods >> i & 1) flags |= FLAG[i];
        out[n++] = (kt_press){(uint16_t)key, false, flags};
    }
    for (int k = 0; k < 4; k++) {
        const int i = down ? k : 3 - k;
        if (!(mods >> i & 1)) continue;
        flags ^= FLAG[i];
        out[n++] = (kt_press){MODIFIER[i + right], down, flags};
    }
    if (down) out[n++] = (kt_press){(uint16_t)key, true, flags};
    // A modifier pressed as a key of its own shows up in its own flags.
    for (int i = 0; i < 8; i++) if (MODIFIER[i] == key && down) out[n - 1].flags |= FLAG[i & 3];
    return n;
}
size_t kt_join_held(kt_press p[KT_PLAN], size_t n, uint64_t held) {
    size_t kept = 0;
    for (size_t k = 0; k < n; k++) {
        bool there = false;
        for (int i = 0; i < 8; i++) if (MODIFIER[i] == p[k].key && FLAG[i & 3] & held) there = true;
        if (there) continue;
        p[kept] = p[k];
        p[kept++].flags |= held;
    }
    return kept;
}
static CGEventSourceRef source(void) {
    static CGEventSourceRef s;
    static dispatch_once_t once;
    dispatch_once(&once, ^{
        s = CGEventSourceCreate(kCGEventSourceStatePrivate);
        CGEventSourceSetLocalEventsSuppressionInterval(s, 0); // or real typing stalls for a moment
    });
    return s;
}
CGEventRef kt_key_event(kt_press p, bool again) {
    CGEventRef e = CGEventCreateKeyboardEvent(source(), p.key, p.down);
    const CGEventFlags kept = CGEventGetFlags(e) & (kCGEventFlagMaskSecondaryFn | kCGEventFlagMaskNumericPad);
    CGEventSetFlags(e, p.flags | kept);
    if (again) CGEventSetIntegerValueField(e, kCGKeyboardEventAutorepeat, 1);
    return e;
}
static void emit(CGEventRef e) { CGEventPost(kCGHIDEventTap, e); CFRelease(e); }
static uint64_t holding; // flags of the lone modifiers held down for the pad; only used on the queue
static void send_plan(uint32_t code, bool down) {
    kt_press p[KT_PLAN];
    const size_t n = kt_join_held(p, kt_key_plan(code, down, p), holding);
    for (size_t i = 0; i < n; i++) emit(kt_key_event(p[i], false));
}
static bool may_press(void) {
    if (AXIsProcessTrusted()) return true;
    kt_post("press", "0", 1); // the app says what to do about it
    return false;
}
// Caps Lock only listens to a real keyboard.
static bool can_press(uint32_t code) {
    if (kt_mac_key(code) >= 0 && (code & 0xFF) != 0x39) return true;
    failed(@"Only the pad itself can press this key, when it does the same in every profile.");
    return false;
}
// The hidden shortcut's own modifiers are still down on the pad. Lift them first, so they don't join what gets pressed.
static void lift_trigger(void) {
    const uint32_t held = kt_held_modifiers() >> 8;
    for (int i = 0; i < 4; i++) if (held >> i & 1 && !(FLAG[i] & holding)) emit(kt_key_event((kt_press){MODIFIER[i + (held >> 4 & 1 ? 4 : 0)], false, holding}, false));
}
static void press(uint32_t code) {
    if (!can_press(code) || !may_press()) return;
    lift_trigger();
    send_plan(code, true);
    pause_ms(8);
    send_plan(code, false);
}
// Gives keys let go of while quitting the time to really go up.
static void finish(void) {
    dispatch_semaphore_t done = dispatch_semaphore_create(0);
    dispatch_async(queue(), ^{ dispatch_semaphore_signal(done); });
    dispatch_semaphore_wait(done, dispatch_time(DISPATCH_TIME_NOW, NSEC_PER_SEC / 2));
}
void kt_hold(uint32_t code, bool down) {
    static struct { uint32_t code; dispatch_source_t repeat; } held[8]; // only used on the queue
    static dispatch_once_t once;
    dispatch_once(&once, ^{ atexit(finish); });
    if (down ? !can_press(code) : kt_mac_key(code) < 0) return;
    dispatch_async(queue(), ^{
        int at = -1;
        for (int i = 0; i < 8; i++) if (held[i].repeat && held[i].code == code) at = i;
        if (!down) {
            if (at < 0) return;
            dispatch_source_cancel(held[at].repeat);
            held[at].repeat = nil;
            holding = 0;
            for (int i = 0; i < 8; i++) if (held[i].repeat && (held[i].code & 0xFF) >= 0xE0) holding |= FLAG[held[i].code & 3];
            send_plan(code, false);
            return;
        }
        for (int i = 0; i < 8 && at < 0; i++) if (!held[i].repeat) at = i;
        if (at < 0 || held[at].repeat || !may_press()) return;
        lift_trigger();
        send_plan(code, true);
        kt_press p[KT_PLAN];
        const kt_press last = p[kt_key_plan(code, true, p) - 1];
        held[at].code = code;
        held[at].repeat = dispatch_source_create(DISPATCH_SOURCE_TYPE_TIMER, 0, 0, queue());
        const uint64_t every = (uint64_t)(MAX(NSEvent.keyRepeatInterval, .008) * NSEC_PER_SEC);
        dispatch_source_set_timer(held[at].repeat, dispatch_time(DISPATCH_TIME_NOW, (int64_t)(NSEvent.keyRepeatDelay * NSEC_PER_SEC)), every, NSEC_PER_MSEC);
        const bool modifier = (code & 0xFF) >= 0xE0;
        if (modifier) holding |= FLAG[code & 3];
        dispatch_source_set_event_handler(held[at].repeat, ^{ if (!modifier) emit(kt_key_event((kt_press){last.key, true, last.flags | holding}, true)); });
        dispatch_resume(held[at].repeat);
    });
}
// Text as events: new lines and tabs by themselves, the rest in whole characters and at most 20 units, since macOS drops what's over.
NSArray<NSString *> *kt_text_parts(NSString *text) {
    NSMutableArray<NSString *> *parts = [NSMutableArray new];
    text = [text stringByReplacingOccurrencesOfString:@"\r\n" withString:@"\n"];
    [text enumerateSubstringsInRange:NSMakeRange(0, text.length) options:NSStringEnumerationByComposedCharacterSequences usingBlock:^(NSString *s, NSRange r, NSRange e, BOOL *stop) {
        (void)r; (void)e; (void)stop;
        if ([@[@"\n", @"\r", @"\u2028", @"\u2029"] containsObject:s]) { [parts addObject:@"\n"]; return; }
        NSString *last = parts.lastObject;
        if (last && ![s isEqualToString:@"\t"] && ![last isEqualToString:@"\n"] && ![last isEqualToString:@"\t"] && last.length + s.length <= 20) {
            parts[parts.count - 1] = [last stringByAppendingString:s];
            return;
        }
        // A letter under a pile of accents can be longer than an event.
        while (s.length > 20) {
            const NSUInteger n = CFStringIsSurrogateHighCharacter([s characterAtIndex:19]) ? 19 : 20;
            [parts addObject:[s substringToIndex:n]];
            s = [s substringFromIndex:n];
        }
        [parts addObject:s];
    }];
    return parts;
}
static void type_text(NSString *text) {
    if (!may_press()) return;
    lift_trigger();
    for (NSString *s in kt_text_parts(text)) {
        const bool line = [s isEqualToString:@"\n"];
        if (line || [s isEqualToString:@"\t"]) {
            send_plan(line ? 0x28 : 0x2B, true);
            send_plan(line ? 0x28 : 0x2B, false);
        } else {
            unichar c[20];
            [s getCharacters:c range:NSMakeRange(0, s.length)];
            for (int down = 1; down >= 0; down--) {
                CGEventRef e = kt_key_event((kt_press){0, down, 0}, false);
                CGEventKeyboardSetUnicodeString(e, s.length, c);
                emit(e);
            }
        }
        pause_ms(4);
    }
}

// Sound

static AudioDeviceID device(bool input) {
    AudioObjectPropertyAddress a = {input ? kAudioHardwarePropertyDefaultInputDevice : kAudioHardwarePropertyDefaultOutputDevice, kAudioObjectPropertyScopeGlobal, kAudioObjectPropertyElementMain};
    AudioDeviceID d = kAudioObjectUnknown;
    UInt32 n = sizeof d;
    return AudioObjectGetPropertyData(kAudioObjectSystemObject, &a, 0, NULL, &n, &d) ? kAudioObjectUnknown : d;
}
// Reads a switch or a level on every channel the device lets us change: the highest one, or -1 when there is none.
static float sound_get(AudioDeviceID d, bool input, AudioObjectPropertySelector what) {
    float best = -1;
    for (UInt32 ch = 0; ch <= 2; ch++) {
        AudioObjectPropertyAddress a = {what, input ? kAudioObjectPropertyScopeInput : kAudioObjectPropertyScopeOutput, ch};
        union { UInt32 on; Float32 level; } v = {0};
        UInt32 n = 4;
        Boolean can = false;
        if (AudioObjectIsPropertySettable(d, &a, &can) || !can || AudioObjectGetPropertyData(d, &a, 0, NULL, &n, &v)) continue;
        best = MAX(best, what == kAudioDevicePropertyMute ? (float)v.on : v.level);
    }
    return best;
}
static void sound_set(AudioDeviceID d, bool input, AudioObjectPropertySelector what, float to) {
    for (UInt32 ch = 0; ch <= 2; ch++) {
        AudioObjectPropertyAddress a = {what, input ? kAudioObjectPropertyScopeInput : kAudioObjectPropertyScopeOutput, ch};
        union { UInt32 on; Float32 level; } v;
        Boolean can = false;
        if (what == kAudioDevicePropertyMute) v.on = to > 0; else v.level = to;
        if (!AudioObjectIsPropertySettable(d, &a, &can) && can) AudioObjectSetPropertyData(d, &a, 0, NULL, 4, &v);
    }
}
static void toggle_mic(void) {
    static float before = .75f; // the level to go back to, for microphones without a mute switch
    const AudioDeviceID d = device(true);
    const float mute = d ? sound_get(d, true, kAudioDevicePropertyMute) : -1, level = d ? sound_get(d, true, kAudioDevicePropertyVolumeScalar) : -1;
    bool off;
    if (mute >= 0) {
        off = mute == 0;
        sound_set(d, true, kAudioDevicePropertyMute, off);
        if ((sound_get(d, true, kAudioDevicePropertyMute) > 0) != off) { failed(@"This microphone didn't let Keytray mute it."); return; }
    } else if (level >= 0) {
        off = level > 0;
        if (off) before = level;
        sound_set(d, true, kAudioDevicePropertyVolumeScalar, off ? 0 : before);
    } else {
        failed(d ? @"This microphone can't be muted from the Mac." : @"This Mac has no microphone to mute.");
        return;
    }
    kt_post("mic", off ? "1" : "0", 1);
}
static void media(uint32_t code) {
    const int key = kt_media_key(code);
    if (key < 0) { failed(code == 0xAD ? @"macOS has no Stop key. Use Play or pause." : @"Keytray can't press this key."); return; }
    if (AXIsProcessTrusted()) {
        lift_trigger();
        for (int down = 1; down >= 0; down--) {
            NSEvent *e = [NSEvent otherEventWithType:NSEventTypeSystemDefined location:NSZeroPoint modifierFlags:down ? 0xA00 : 0xB00 timestamp:0 windowNumber:0 context:nil
                                             subtype:NX_SUBTYPE_AUX_CONTROL_BUTTONS data1:key << 16 | (down ? NX_KEYDOWN : NX_KEYUP) << 8 data2:-1];
            CGEventPost(kCGHIDEventTap, e.CGEvent);
        }
        return;
    }
    // Sound works without permission, only without the picture on screen.
    const AudioDeviceID d = device(false);
    const float mute = d ? sound_get(d, false, kAudioDevicePropertyMute) : -1, level = d ? sound_get(d, false, kAudioDevicePropertyVolumeScalar) : -1;
    if (code == 0xA8 && mute >= 0) sound_set(d, false, kAudioDevicePropertyMute, mute == 0);
    else if ((code == 0xA9 || code == 0xAA) && level >= 0) {
        if (mute > 0) sound_set(d, false, kAudioDevicePropertyMute, 0);
        sound_set(d, false, kAudioDevicePropertyVolumeScalar, MIN(1, MAX(0, level + (code == 0xA9 ? 1 : -1) / 16.f)));
    } else may_press();
}

// Opening things

static void open_path(NSString *target) {
    NSString *path = target.stringByExpandingTildeInPath, *name = [NSFileManager.defaultManager displayNameAtPath:path];
    if (!path.isAbsolutePath || ![NSFileManager.defaultManager fileExistsAtPath:path]) {
        failed([NSString stringWithFormat:@"Keytray can't find %@. Choose it again.", target.length ? target.lastPathComponent : @"what this key opens"]);
        return;
    }
    NSURL *url = [NSURL fileURLWithPath:path];
    void (^done)(NSRunningApplication *, NSError *) = ^(NSRunningApplication *a, NSError *e) { (void)a; if (e) failed([NSString stringWithFormat:@"macOS couldn't open %@.", name]); };
    NSWorkspaceOpenConfiguration *how = NSWorkspaceOpenConfiguration.configuration;
    if ([path.pathExtension isEqualToString:@"app"]) [NSWorkspace.sharedWorkspace openApplicationAtURL:url configuration:how completionHandler:done];
    else [NSWorkspace.sharedWorkspace openURL:url configuration:how completionHandler:done];
}
NSURL *kt_web_url(NSString *text) {
    NSString *s = [text stringByTrimmingCharactersInSet:NSCharacterSet.whitespaceAndNewlineCharacterSet];
    if (!s.length || [s rangeOfCharacterFromSet:NSCharacterSet.controlCharacterSet].length) return nil;
    NSRegularExpression *has_scheme = [NSRegularExpression regularExpressionWithPattern:@"^[a-z][a-z0-9+.-]*:(?![0-9]{1,5}(/|\\?|#|$))" options:NSRegularExpressionCaseInsensitive error:nil];
    if (![has_scheme firstMatchInString:s options:0 range:NSMakeRange(0, s.length)]) {
        if ([s hasPrefix:@"/"] || [s hasPrefix:@"~"] || [s hasPrefix:@"."]) return nil;
        s = [([s hasPrefix:@"localhost"] || [s hasPrefix:@"127."] ? @"http://" : @"https://") stringByAppendingString:s];
    }
    NSURL *u = [NSURL URLWithString:s];
    NSString *scheme = u.scheme.lowercaseString;
    if ([@[@"http", @"https"] containsObject:scheme]) return u.host.length ? u : nil;
    // Everything else is an app's own link, except the ones that open files, run code or mount disks.
    NSArray *refused = @[@"file", @"javascript", @"vbscript", @"data", @"blob", @"about", @"applescript", @"smb", @"afp", @"nfs", @"ftp", @"ftps", @"sftp", @"cifs", @"ssh", @"telnet", @"x-man-page"];
    return scheme.length && ![refused containsObject:scheme] ? u : nil;
}
static void open_web(NSString *text) {
    NSURL *u = kt_web_url(text);
    if (!u) { failed(@"Keytray can't open this address. Use one that starts with https://."); return; }
    if (![NSWorkspace.sharedWorkspace URLForApplicationToOpenURL:u]) { failed([NSString stringWithFormat:@"No app on this Mac opens %@ links.", u.scheme]); return; }
    [NSWorkspace.sharedWorkspace openURL:u configuration:NSWorkspaceOpenConfiguration.configuration completionHandler:^(NSRunningApplication *a, NSError *e) {
        (void)a;
        if (e) failed(@"macOS couldn't open this address.");
    }];
}
static void run_shortcut(NSString *name) {
    NSTask *t = [NSTask new];
    t.executableURL = [NSURL fileURLWithPath:@"/usr/bin/shortcuts"];
    t.arguments = @[@"run", @"--", name];
    t.standardInput = NSFileHandle.fileHandleWithNullDevice; t.standardOutput = NSFileHandle.fileHandleWithNullDevice; t.standardError = NSFileHandle.fileHandleWithNullDevice;
    t.terminationHandler = ^(NSTask *x) { if (x.terminationStatus) failed([NSString stringWithFormat:@"The shortcut \"%@\" didn't finish. Open it in Shortcuts to see why.", name]); };
    if (!name.length || ![t launchAndReturnError:nil]) failed(@"Keytray couldn't start this shortcut. Choose it again.");
}

void kt_run(uint32_t kind, uint32_t code, const uint8_t *t, size_t n, uint32_t wait_ms) {
    NSString *target = [[NSString alloc] initWithBytes:t length:n encoding:NSUTF8StringEncoding] ?: @"";
    dispatch_async(queue(), ^{
        switch (kind) {
        case NONE: break;
        case KEYS: press(code); break;
        case MEDIA: media(code); break;
        case OPEN: open_path(target); break;
        case WEB: open_web(target); break;
        case SHORTCUT: run_shortcut(target); break;
        case TEXT: type_text(target); break;
        case MIC: toggle_mic(); break;
        default: failed(@"Only the pad itself can do this. Put it on the pad first.");
        }
        pause_ms(MIN(wait_ms, 10000u));
    });
}
