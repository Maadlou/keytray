// Asks a made-up pad that is slow, silent or stuck, and measures how long the asker waits. Nothing real is touched.
#define IOHIDDeviceSetReport fake_send
#include "../pad.c"
#include <stdio.h>

enum { ANSWERS, SILENT, STUCK, REFUSES };
static _Atomic int mood;
static _Atomic int sends;
static int bad;
#define CHECK(x) do { const bool ok = (x); if (!ok) bad++; printf("%s %s\n", ok ? "  ok" : "FAIL", #x); } while (0)
static char posted[16];

void kt_post(const char *kind, const void *text, size_t n) { (void)kind; memcpy(posted, text, n < 15 ? n : 15); }
void kt_let_go(void) {}
IOReturn fake_send(IOHIDDeviceRef d, IOHIDReportType t, CFIndex id, const uint8_t *q, CFIndex n) {
    (void)d; (void)t; (void)id;
    sends++;
    if (mood == STUCK) usleep(1200000);
    if (mood == ANSWERS || mood == STUCK) { uint8_t a[REPORT]; memcpy(a, q, (size_t)n); if (q[0] == 2) a[2] = 4; on_report(NULL, 0, NULL, 0, 0, a, n); }
    return mood == REFUSES ? kIOReturnError : kIOReturnSuccess;
}
static double ms_for(const uint8_t *q, size_t n, int32_t *result) {
    uint8_t a[REPORT];
    struct timespec x, y;
    clock_gettime(CLOCK_MONOTONIC, &x);
    *result = kt_pad_ask(q, n, a, REPORT);
    clock_gettime(CLOCK_MONOTONIC, &y);
    return (double)(y.tv_sec - x.tv_sec) * 1e3 + (double)(y.tv_nsec - x.tv_nsec) / 1e6;
}

int main(void) {
    puts("A slow or silent pad");
    const uint8_t version[1] = {1}, layers[1] = {0x11};
    int32_t r;
    pthread_t t;
    CHECK(ms_for(version, 1, &r) < 50 && r == -1); // no pad
    pthread_mutex_lock(&mu);
    pad = (IOHIDDeviceRef)CFSTR("a pad");
    pthread_mutex_unlock(&mu);
    pthread_create(&t, NULL, send_thread, NULL);
    double all = 0;
    int answered = 0;
    for (int i = 0; i < 150; i++) { all += ms_for(version, 1, &r); answered += !r; }
    CHECK(answered == 150 && all < 150);
    mood = SILENT; sends = 0;
    const double silent = ms_for(version, 1, &r);
    CHECK(r == -1 && sends == 2 && silent > 450 && silent < 650);
    mood = REFUSES;
    CHECK(ms_for(version, 1, &r) < 50 && r == -1);
    mood = STUCK; sends = 0;
    const double stuck = ms_for(version, 1, &r);
    CHECK(r == -1 && sends == 1 && stuck > 450 && stuck < 650);
    // The answer to that comes late and isn't taken for the next one's.
    CHECK(ms_for(layers, 1, &r) < 650 && r == -1);
    mood = ANSWERS;
    CHECK(ms_for(layers, 1, &r) < 650 && r == 0);
    // A missed answer lets no key go; the pad going away does.
    kt_pad_watch(true);
    usleep(150000);
    CHECK(!strcmp(posted, "04000000"));
    mood = SILENT;
    usleep(900000);
    CHECK(!strcmp(posted, "04000000"));
    pthread_mutex_lock(&mu);
    pad = NULL;
    pthread_cond_broadcast(&changed);
    pthread_mutex_unlock(&mu);
    usleep(700000);
    CHECK(!strcmp(posted, "00000000"));
    puts(bad ? "FAILED" : "all good");
    return bad != 0;
}
