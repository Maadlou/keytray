// The pad's USB connection on Windows. One thread finds the pad and reads from it, one sends, and questions come from any
// thread, one at a time. Whoever asks waits half a second at most, also when the pad hangs.
#include "../pad_rules.h"
#include <windows.h>
#include <setupapi.h>
#include <hidsdi.h>
#include <stdio.h>

static SRWLOCK turn = SRWLOCK_INIT; // held for one question and its answer
static SRWLOCK mu = SRWLOCK_INIT;   // guards everything below
static CONDITION_VARIABLE changed = CONDITION_VARIABLE_INIT;
static HANDLE pad;                  // the VIA interface, open, or NULL
static int32_t state;
static uint8_t want[REPORT], reply[REPORT];
static size_t want_n;               // leading bytes the answer has to repeat, 0 when nobody waits
static int got;                     // 1 answered, -1 the pad doesn't know the command or it couldn't be sent
static HANDLE out;                  // where `want` is being sent, NULL when nothing is on its way
static bool watching;

static void on_report(const uint8_t *d) {
    AcquireSRWLockExclusive(&mu);
    if (want_n && !got) {
        if (!memcmp(d, want, want_n)) got = 1;
        else if (d[0] == 0xFF && !memcmp(d + 1, want + 1, want_n - 1)) got = -1;
        if (got) { memcpy(reply, d, REPORT); WakeAllConditionVariable(&changed); }
    }
    ReleaseSRWLockExclusive(&mu);
}
static void set_state(int32_t now) {
    AcquireSRWLockExclusive(&mu);
    const bool news = now != state;
    state = now;
    ReleaseSRWLockExclusive(&mu);
    if (news) kt_post("pad", (const char[]){(char)('0' + now)}, 1);
}

// Windows puts the report's number, 0 here, in front of the 32 bytes.
#ifndef KT_SEND
#define KT_SEND send_report
static bool send_report(HANDLE d, const uint8_t *q) {
    uint8_t b[REPORT + 1] = {0};
    memcpy(b + 1, q, REPORT);
    OVERLAPPED o = {.hEvent = CreateEventW(NULL, TRUE, FALSE, NULL)};
    DWORD n = 0;
    const bool sent = o.hEvent && (WriteFile(d, b, sizeof b, NULL, &o) || GetLastError() == ERROR_IO_PENDING) && GetOverlappedResult(d, &o, &n, TRUE);
    if (o.hEvent) CloseHandle(o.hEvent);
    return sent;
}
#endif
static DWORD WINAPI send_thread(void *a) {
    (void)a;
    uint8_t q[REPORT];
    AcquireSRWLockExclusive(&mu);
    for (;;) {
        while (!out) SleepConditionVariableSRW(&changed, &mu, INFINITE, 0);
        const HANDLE d = out;
        memcpy(q, want, REPORT);
        ReleaseSRWLockExclusive(&mu);
        const bool sent = KT_SEND(d, q);
        AcquireSRWLockExclusive(&mu);
        out = NULL;
        if (!sent && !got) got = -1;
        WakeAllConditionVariable(&changed);
    }
}

// Opens the VIA interface when the pad is there. `seen` says whether any part of the pad is.
static HANDLE find_pad(bool *seen) {
    GUID hid;
    HidD_GetHidGuid(&hid);
    *seen = false;
    HANDLE found = NULL;
    const HDEVINFO all = SetupDiGetClassDevsW(&hid, NULL, NULL, DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);
    if (all == INVALID_HANDLE_VALUE) return NULL;
    SP_DEVICE_INTERFACE_DATA at = {.cbSize = sizeof at};
    for (DWORD i = 0; !found && SetupDiEnumDeviceInterfaces(all, NULL, &hid, i, &at); i++) {
        union { SP_DEVICE_INTERFACE_DETAIL_DATA_W d; uint8_t room[2048]; } path;
        path.d.cbSize = sizeof path.d;
        if (!SetupDiGetDeviceInterfaceDetailW(all, &at, &path.d, sizeof path, NULL, NULL)) continue;
        // Opened without asking to read or write first: the keyboard part of the pad belongs to Windows.
        const HANDLE look = CreateFileW(path.d.DevicePath, 0, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL);
        if (look == INVALID_HANDLE_VALUE) continue;
        HIDD_ATTRIBUTES id = {.Size = sizeof id};
        PHIDP_PREPARSED_DATA about = NULL;
        HIDP_CAPS caps = {0};
        const bool mine = HidD_GetAttributes(look, &id) && id.VendorID == 0x574C && id.ProductID == 0xE6E3;
        const bool via = mine && HidD_GetPreparsedData(look, &about) && HidP_GetCaps(about, &caps) == HIDP_STATUS_SUCCESS
            && caps.UsagePage == 0xFF60 && caps.Usage == 0x61 && caps.InputReportByteLength == REPORT + 1 && caps.OutputReportByteLength == REPORT + 1;
        if (about) HidD_FreePreparsedData(about);
        CloseHandle(look);
        if (mine) *seen = true;
        if (!via) continue;
        const HANDLE h = CreateFileW(path.d.DevicePath, GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, FILE_FLAG_OVERLAPPED, NULL);
        if (h != INVALID_HANDLE_VALUE) found = h;
    }
    SetupDiDestroyDeviceInfoList(all);
    return found;
}
// Passes on what the pad says until it goes away.
static void read_all(HANDLE h) {
    OVERLAPPED o = {.hEvent = CreateEventW(NULL, TRUE, FALSE, NULL)};
    uint8_t b[REPORT + 1];
    DWORD n = 0;
    while (o.hEvent && (ReadFile(h, b, sizeof b, NULL, &o) || GetLastError() == ERROR_IO_PENDING) && GetOverlappedResult(h, &o, &n, TRUE)) {
        if (n == sizeof b) on_report(b + 1);
        ResetEvent(o.hEvent);
    }
    if (o.hEvent) CloseHandle(o.hEvent);
}
static void forget_pad(void) {
    AcquireSRWLockExclusive(&mu);
    const HANDLE h = pad;
    pad = NULL;
    WakeAllConditionVariable(&changed);
    while (out) {
        CancelIoEx(h, NULL);
        SleepConditionVariableSRW(&changed, &mu, 50, 0);
    }
    ReleaseSRWLockExclusive(&mu);
    CloseHandle(h);
    kt_let_go();
}
static DWORD WINAPI hid_thread(void *a) {
    (void)a;
    for (int missed = 0;;) {
        bool seen;
        const HANDLE h = find_pad(&seen);
        if (h) {
            missed = 0;
            AcquireSRWLockExclusive(&mu);
            pad = h;
            ReleaseSRWLockExclusive(&mu);
            set_state(2);
            read_all(h);
            forget_pad();
            set_state(0);
        } else if (!seen) { missed = 0; set_state(0); }
        // Half a second after the pad shows up without a working VIA interface, say so, and keep trying.
        else if (++missed >= 2) set_state(1);
        Sleep(500);
    }
}
static bool begin(LPTHREAD_START_ROUTINE work) {
    const HANDLE t = CreateThread(NULL, 0, work, NULL, 0, NULL);
    if (t) CloseHandle(t);
    return t;
}
int32_t kt_pad_start(void) {
    if (env_is("off")) return 0;
    return begin(send_thread) && begin(hid_thread) ? 0 : -1;
}
int32_t kt_pad_state(void) {
    AcquireSRWLockExclusive(&mu);
    const int32_t s = state;
    ReleaseSRWLockExclusive(&mu);
    return s;
}

// Waits for a change until `end`. False when the time is up.
static bool wait_until(ULONGLONG end) {
    const ULONGLONG now = GetTickCount64();
    return now < end && SleepConditionVariableSRW(&changed, &mu, (DWORD)(end - now), 0);
}
static int32_t ask_pad(const uint8_t *ask, size_t n, uint8_t *answer, size_t m, int tries) {
    const size_t echo = kt_pad_allowed(ask, n);
    if (!echo || m < REPORT || (writes(ask[0]) && env_is("read"))) return -1;
    uint8_t q[REPORT] = {0};
    memcpy(q, ask, n);
    int32_t result = -1;
    AcquireSRWLockExclusive(&turn);
    AcquireSRWLockExclusive(&mu);
    for (int try = 0; try < tries && pad && result; try++) {
        const ULONGLONG end = GetTickCount64() + WAIT_MS;
        // An earlier question may still be on its way out.
        while (out && pad && wait_until(end)) {}
        if (out || !pad) continue;
        out = pad;
        memcpy(want, q, REPORT);
        want_n = echo;
        got = 0;
        WakeAllConditionVariable(&changed);
        while (!got && pad && wait_until(end)) {}
        if (got == 1) { memcpy(answer, reply, REPORT); result = 0; }
        want_n = 0;
        if (got < 0) break;
    }
    ReleaseSRWLockExclusive(&mu);
    ReleaseSRWLockExclusive(&turn);
    return result;
}
int32_t kt_pad_ask(const uint8_t *ask, size_t n, uint8_t *answer, size_t m) { return ask_pad(ask, n, answer, m, 2); }

static DWORD WINAPI watch_thread(void *a) {
    (void)a;
    uint8_t last[SIDE] = {0};
    for (;;) {
        AcquireSRWLockExclusive(&mu);
        while (!watching) SleepConditionVariableSRW(&changed, &mu, INFINITE, 0);
        ReleaseSRWLockExclusive(&mu);
        // Older firmware puts the rows at byte 2 and leaves the 0xAA alone. Newer firmware takes byte 2 as the first
        // row to send and puts the rows at byte 3, over the 0xAA.
        const uint8_t q[7] = {0x02, 0x03, 0, 0, 0, 0, 0xAA};
        uint8_t r[REPORT], none[SIDE] = {0};
        const bool ok = !ask_pad(q, sizeof q, r, sizeof r, 1);
        AcquireSRWLockExclusive(&mu);
        const bool on = watching && pad;
        ReleaseSRWLockExclusive(&mu);
        // One missed answer says nothing about the keys.
        const uint8_t *rows = !on ? none : ok ? kt_pad_rows(r) : last;
        if (memcmp(rows, last, SIDE)) {
            char hex[9];
            memcpy(last, rows, SIDE);
            snprintf(hex, sizeof hex, "%02X%02X%02X%02X", last[0], last[1], last[2], last[3]);
            kt_post("matrix", hex, 8);
        }
        Sleep(ok ? POLL_MS : 500);
    }
}
void kt_pad_watch(bool on) {
    static bool started;
    AcquireSRWLockExclusive(&mu);
    if (on && !started) started = begin(watch_thread);
    watching = on;
    WakeAllConditionVariable(&changed);
    ReleaseSRWLockExclusive(&mu);
}
