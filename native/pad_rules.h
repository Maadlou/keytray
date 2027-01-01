// What may be asked of the pad, the same on every system. Included once, by the file that talks to it.
#pragma once
#include "kt.h"
#include <stdlib.h>
#include <string.h>

enum { LAYERS = 4, SIDE = 4, REPORT = 32, WAIT_MS = 250, POLL_MS = 16 };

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

const uint8_t *kt_pad_rows(const uint8_t answer[32]) { return answer + (answer[6] == 0xAA ? 2 : 3); }
