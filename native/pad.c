// The pad's USB connection. It lives on its own thread; questions come from any thread, one at a time. Sending has a
// thread too: macOS can hold a send up for seconds when the pad hangs, and whoever asks waits half a second at most.
#include "kt.h"
#include <IOKit/hid/IOHIDManager.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

enum { LAYERS = 4, SIDE = 4, REPORT = 32, WAIT_MS = 250, POLL_MS = 16 };

static pthread_mutex_t turn = PTHREAD_MUTEX_INITIALIZER; // held for one question and its answer
static pthread_mutex_t mu = PTHREAD_MUTEX_INITIALIZER;   // guards everything below
static pthread_cond_t changed = PTHREAD_COND_INITIALIZER;
static IOHIDDeviceRef pad;                       // the VIA interface, open
static CFMutableSetRef seen;                     // every interface of the pad; only the HID thread uses it
static int32_t state;
static uint8_t inbox[64], want[REPORT], reply[REPORT];
static size_t want_n;                            // leading bytes the answer has to repeat, 0 when nobody waits
static int got;                                  // 1 answered, -1 the pad doesn't know the command or it couldn't be sent
static IOHIDDeviceRef out;                       // where `want` is being sent, NULL when nothing is on its way
static bool watching;

size_t kt_pad_allowed(const uint8_t *q, size_t n) {
    #define NEED(count, ok) return n >= (count) && (ok) ? (count) : 0
    if (!q || n < 1 || n > REPORT) return 0;
    const uint8_t a = n > 1 ? q[1] : 0, b = n > 2 ? q[2] : 0, c = n > 3 ? q[3] : 0;
    const bool light = n > 2 && (a == 0 ? b == 1 : (a == 2 || a == 3) && b >= 1 && b <= 4);
    switch (q[0]) {
    case 0x01: case 0x0C: case 0x0D: case 0x11: return 1;
    case 0x02: NEED(2, a >= 1 && a <= 4);
    case 0x04: NEED(4, a < LAYERS && b < SIDE && c < SIDE);
    // 0x7C00 to 0x7C03 are the keycodes that start the bootloader, restart the pad, debug it and wipe it.
    case 0x05: NEED(6, a < LAYERS && b < SIDE && c < SIDE && !(q[4] == 0x7C && q[5] <= 3));
    case 0x07: NEED(4, light && (b != 4 || n >= 5));
    case 0x08: NEED(3, light);
    case 0x09: NEED(2, a == 0 || a == 2 || a == 3);
    case 0x0E: NEED(4, a < 4 && c >= 1 && c <= 28);
    case 0x12: NEED(4, c >= 1 && c <= 28 && (a << 8 | b) + c <= LAYERS * SIDE * SIDE * 2);
    case 0x14: NEED(4, a < LAYERS && b < 2 && c < 2);
    case 0x15: NEED(6, a < LAYERS && b < 2 && c < 2 && !(q[4] == 0x7C && q[5] <= 3));
    default: return 0;
    }
    #undef NEED
}
static bool writes(uint8_t c) { return c == 0x05 || c == 0x07 || c == 0x09 || c == 0x15; }
static bool env_is(const char *v) { const char *e = getenv("KEYTRAY_PAD"); return e && !strcmp(e, v); }

static void on_report(void *c, IOReturn r, void *s, IOHIDReportType t, uint32_t id, uint8_t *d, CFIndex n) {
    (void)c; (void)r; (void)s; (void)t; (void)id;
    if (n < REPORT) return;
    pthread_mutex_lock(&mu);
    if (want_n && !got) {
        if (!memcmp(d, want, want_n)) got = 1;
        else if (d[0] == 0xFF && !memcmp(d + 1, want + 1, want_n - 1)) got = -1;
        if (got) { memcpy(reply, d, REPORT); pthread_cond_broadcast(&changed); }
    }
    pthread_mutex_unlock(&mu);
}

static void set_state(int32_t now) {
    pthread_mutex_lock(&mu);
    const bool news = now != state;
    state = now;
    pthread_mutex_unlock(&mu);
    if (news) kt_post("pad", (const char[]){(char)('0' + now)}, 1);
}
static void try_open(const void *v, void *c) {
    (void)c;
    IOHIDDeviceRef d = (IOHIDDeviceRef)v;
    // Only the VIA interface is opened. Opening the keyboard one would make macOS ask for Input Monitoring.
    if (pad || !IOHIDDeviceConformsTo(d, 0xFF60, 0x61)) return;
    if (IOHIDDeviceOpen(d, kIOHIDOptionsTypeNone) != kIOReturnSuccess) return;
    IOHIDDeviceRegisterInputReportCallback(d, inbox, sizeof inbox, on_report, NULL);
    IOHIDDeviceScheduleWithRunLoop(d, CFRunLoopGetCurrent(), kCFRunLoopDefaultMode);
    pthread_mutex_lock(&mu);
    pad = (IOHIDDeviceRef)CFRetain(d);
    pthread_mutex_unlock(&mu);
    set_state(2);
}
static void on_add(void *c, IOReturn r, void *s, IOHIDDeviceRef d) {
    (void)c; (void)r; (void)s;
    CFSetAddValue(seen, d);
    try_open(d, NULL);
}
static void on_gone(void *c, IOReturn r, void *s, IOHIDDeviceRef d) {
    (void)c; (void)r; (void)s;
    pthread_mutex_lock(&mu);
    const bool was = d == pad;
    if (was) { pad = NULL; pthread_cond_broadcast(&changed); }
    pthread_mutex_unlock(&mu);
    if (was) { CFRelease(d); kt_let_go(); }
    CFSetRemoveValue(seen, d);
    if (!CFSetGetCount(seen)) set_state(0);
}
// Half a second after the pad shows up without a working VIA interface, say so, and keep trying.
static void on_tick(CFRunLoopTimerRef t, void *c) {
    (void)t; (void)c;
    if (pad || !CFSetGetCount(seen)) return;
    CFSetApplyFunction(seen, try_open, NULL);
    if (!pad) set_state(1);
}

static void *send_thread(void *a) {
    (void)a;
    pthread_setname_np("keytray.send");
    uint8_t q[REPORT];
    pthread_mutex_lock(&mu);
    for (;;) {
        while (!out) pthread_cond_wait(&changed, &mu);
        IOHIDDeviceRef d = out;
        memcpy(q, want, REPORT);
        pthread_mutex_unlock(&mu);
        const bool sent = IOHIDDeviceSetReport(d, kIOHIDReportTypeOutput, 0, q, REPORT) == kIOReturnSuccess;
        CFRelease(d);
        pthread_mutex_lock(&mu);
        out = NULL;
        if (!sent && !got) got = -1;
        pthread_cond_broadcast(&changed);
    }
    return NULL;
}

static void *hid_thread(void *a) {
    (void)a;
    pthread_setname_np("keytray.pad");
    seen = CFSetCreateMutable(NULL, 0, &kCFTypeSetCallBacks);
    IOHIDManagerRef m = IOHIDManagerCreate(NULL, kIOHIDOptionsTypeNone);
    const int ids[2] = {0x574C, 0xE6E3};
    CFTypeRef keys[2] = {CFSTR(kIOHIDVendorIDKey), CFSTR(kIOHIDProductIDKey)};
    CFTypeRef vals[2] = {CFNumberCreate(NULL, kCFNumberIntType, &ids[0]), CFNumberCreate(NULL, kCFNumberIntType, &ids[1])};
    CFDictionaryRef match = CFDictionaryCreate(NULL, keys, vals, 2, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    IOHIDManagerSetDeviceMatching(m, match);
    CFRelease(match); CFRelease(vals[0]); CFRelease(vals[1]);
    IOHIDManagerRegisterDeviceMatchingCallback(m, on_add, NULL);
    IOHIDManagerRegisterDeviceRemovalCallback(m, on_gone, NULL);
    IOHIDManagerScheduleWithRunLoop(m, CFRunLoopGetCurrent(), kCFRunLoopDefaultMode);
    CFRunLoopTimerRef t = CFRunLoopTimerCreate(NULL, CFAbsoluteTimeGetCurrent() + .5, 1, 0, 0, on_tick, NULL);
    CFRunLoopAddTimer(CFRunLoopGetCurrent(), t, kCFRunLoopDefaultMode);
    CFRunLoopRun();
    return NULL;
}
int32_t kt_pad_start(void) {
    pthread_t t;
    if (env_is("off")) return 0;
    if (pthread_create(&t, NULL, send_thread, NULL) || pthread_detach(t) || pthread_create(&t, NULL, hid_thread, NULL)) return -1;
    return pthread_detach(t);
}
int32_t kt_pad_state(void) {
    pthread_mutex_lock(&mu);
    const int32_t s = state;
    pthread_mutex_unlock(&mu);
    return s;
}

static int32_t ask_pad(const uint8_t *ask, size_t n, uint8_t *answer, size_t m, int tries) {
    const size_t echo = kt_pad_allowed(ask, n);
    if (!echo || m < REPORT || (writes(ask[0]) && env_is("read"))) return -1;
    uint8_t q[REPORT] = {0};
    memcpy(q, ask, n);
    int32_t result = -1;
    pthread_mutex_lock(&turn);
    pthread_mutex_lock(&mu);
    for (int try = 0; try < tries && pad && result; try++) {
        struct timespec until;
        clock_gettime(CLOCK_REALTIME, &until);
        until.tv_nsec += WAIT_MS * 1000000L;
        if (until.tv_nsec >= 1000000000L) { until.tv_sec++; until.tv_nsec -= 1000000000L; }
        // An earlier question may still be on its way out.
        while (out && pad && !pthread_cond_timedwait(&changed, &mu, &until)) {}
        if (out || !pad) continue;
        out = (IOHIDDeviceRef)CFRetain(pad);
        memcpy(want, q, REPORT);
        want_n = echo;
        got = 0;
        pthread_cond_broadcast(&changed);
        while (!got && pad && !pthread_cond_timedwait(&changed, &mu, &until)) {}
        if (got == 1) { memcpy(answer, reply, REPORT); result = 0; }
        want_n = 0;
        if (got < 0) break;
    }
    pthread_mutex_unlock(&mu);
    pthread_mutex_unlock(&turn);
    return result;
}

int32_t kt_pad_ask(const uint8_t *ask, size_t n, uint8_t *answer, size_t m) { return ask_pad(ask, n, answer, m, 2); }

const uint8_t *kt_pad_rows(const uint8_t answer[32]) { return answer + (answer[6] == 0xAA ? 2 : 3); }

static void *watch_thread(void *a) {
    (void)a;
    pthread_setname_np("keytray.keys");
    uint8_t last[SIDE] = {0};
    for (;;) {
        pthread_mutex_lock(&mu);
        while (!watching) pthread_cond_wait(&changed, &mu);
        pthread_mutex_unlock(&mu);
        // Older firmware puts the rows at byte 2 and leaves the 0xAA alone. Newer firmware takes byte 2 as the first
        // row to send and puts the rows at byte 3, over the 0xAA.
        const uint8_t q[7] = {0x02, 0x03, 0, 0, 0, 0, 0xAA};
        uint8_t r[REPORT], none[SIDE] = {0};
        const bool ok = !ask_pad(q, sizeof q, r, sizeof r, 1);
        pthread_mutex_lock(&mu);
        const bool on = watching && pad;
        pthread_mutex_unlock(&mu);
        // One missed answer says nothing about the keys.
        const uint8_t *rows = !on ? none : ok ? kt_pad_rows(r) : last;
        if (memcmp(rows, last, SIDE)) {
            char hex[9];
            memcpy(last, rows, SIDE);
            snprintf(hex, sizeof hex, "%02X%02X%02X%02X", last[0], last[1], last[2], last[3]);
            kt_post("matrix", hex, 8);
        }
        const long ms = ok ? POLL_MS : 500;
        nanosleep(&(struct timespec){.tv_sec = 0, .tv_nsec = ms * 1000000L}, NULL);
    }
    return NULL;
}
void kt_pad_watch(bool on) {
    static bool started;
    pthread_mutex_lock(&mu);
    pthread_t t;
    if (on && !started) started = !pthread_create(&t, NULL, watch_thread, NULL) && !pthread_detach(t);
    watching = on;
    pthread_cond_broadcast(&changed);
    pthread_mutex_unlock(&mu);
}
