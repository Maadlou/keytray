// Asks a made-up pad that is slow, silent or stuck, and measures how long the asker waits. Nothing real is touched.
#include <stdbool.h>
#include <stdint.h>
#include <windows.h>
static bool fake_send(HANDLE d, const uint8_t *q);
#define KT_SEND fake_send
#include "../pad.c"

enum { ANSWERS, SILENT, STUCK, REFUSES };
static _Atomic int mood, sends;
static int bad;
#define CHECK(x) do { const bool ok = (x); if (!ok) bad++; printf("%s %s\n", ok ? "  ok" : "FAIL", #x); } while (0)
static char posted[16];

void kt_post(const char *kind, const void *text, size_t n) { (void)kind; memcpy(posted, text, n < 15 ? n : 15); }
void kt_let_go(void) {}
static bool fake_send(HANDLE d, const uint8_t *q) {
    (void)d;
    sends++;
    if (mood == STUCK) Sleep(1200);
    if (mood == ANSWERS || mood == STUCK) { uint8_t a[REPORT]; memcpy(a, q, REPORT); if (q[0] == 2) a[2] = 4; on_report(a); }
    return mood != REFUSES;
}
static double ms_for(const uint8_t *q, size_t n, int32_t *result) {
    uint8_t a[REPORT];
    LARGE_INTEGER x, y, f;
    QueryPerformanceFrequency(&f);
    QueryPerformanceCounter(&x);
    *result = kt_pad_ask(q, n, a, REPORT);
    QueryPerformanceCounter(&y);
    return (double)(y.QuadPart - x.QuadPart) * 1e3 / (double)f.QuadPart;
}

int main(void) {
    puts("What the pad may be asked");
    // Resets, the bootloader and bulk writes.
    const uint8_t never[] = {0x06, 0x0A, 0x0B, 0x0F, 0x10, 0x13};
    int let = 0;
    for (size_t i = 0; i < sizeof never; i++) { uint8_t q[REPORT] = {never[i]}; for (size_t n = 1; n <= REPORT; n++) let += kt_pad_allowed(q, n) != 0; }
    CHECK(let == 0);
    for (int k = 0; k < 4; k++) { const uint8_t q[6] = {0x05, 0, 0, 1, 0x7C, (uint8_t)k}, d[6] = {0x15, 0, 0, 0, 0x7C, (uint8_t)k}; let += kt_pad_allowed(q, 6) || kt_pad_allowed(d, 6); }
    CHECK(let == 0);
    const uint8_t key[6] = {0x05, 0, 0, 1, 0, 4};
    CHECK(kt_pad_allowed(key, 6) == 6);

    puts("A slow or silent pad");
    const uint8_t version[1] = {1}, layers[1] = {0x11};
    int32_t r;
    CHECK(ms_for(version, 1, &r) < 50 && r == -1); // no pad
    AcquireSRWLockExclusive(&mu);
    pad = (HANDLE)1;
    ReleaseSRWLockExclusive(&mu);
    begin(send_thread);
    double all = 0;
    int answered = 0;
    for (int i = 0; i < 150; i++) { all += ms_for(version, 1, &r); answered += !r; }
    CHECK(answered == 150 && all < 150);
    _putenv("KEYTRAY_PAD=read");
    sends = 0;
    ms_for(key, 6, &r);
    CHECK(r == -1 && sends == 0);
    _putenv("KEYTRAY_PAD=");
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
    Sleep(150);
    CHECK(!strcmp(posted, "04000000"));
    mood = SILENT;
    Sleep(900);
    CHECK(!strcmp(posted, "04000000"));
    AcquireSRWLockExclusive(&mu);
    pad = NULL;
    WakeAllConditionVariable(&changed);
    ReleaseSRWLockExclusive(&mu);
    Sleep(700);
    CHECK(!strcmp(posted, "00000000"));
    puts(bad ? "FAILED" : "all good");
    return bad != 0;
}
