// The colours the firmware's own light effects give each LED, so the picture moves like the pad does.
// Numbers follow QMK: rgblight for the 8 edge LEDs (without RGB Test and Alternating), rgb_matrix for the 12 key LEDs.
#pragma once
#include <math.h>
#include <simd/simd.h>

static float fr(float x) { return x - floorf(x); }
static simd_float3 hsv(float h, float s, float v) {
    simd_float3 k = simd_fract((simd_float3){h, h + 2.f / 3, h + 1.f / 3}) * 6 - 3;
    simd_float3 c = v * (1 + s * (simd_clamp(simd_abs(k) - 1, 0, 1) - 1));
    return c * c * (0.35f * c + 0.65f); // LED duty to linear light, close enough
}
static float breathe(float t) { float s = expf(sinf(t)); return (s - 0.368f) / 2.35f; }
static float noise(int i, int n) { return fr(sinf(i * 127.1f + n * 311.7f) * 43758.55f); }

/// z is brightness, effect, speed, hue, saturation. The edge's pace is part of its effect number: these are QMK's
/// milliseconds a step, and the pad ignores the separate speed.
static void edge_lights(const float z[5], float t, simd_float3 out[8]) {
    int e = (int)z[1]; float v = z[0], h = z[3], s = z[4];
    static const float breath[4] = {30, 20, 10, 5}, mood[3] = {120, 60, 30}, swirl[3] = {100, 50, 20}, knight[3] = {127, 63, 31}, twinkle[3] = {30, 15, 5};
    for (int i = 0; i < 8; i++) {
        float x = i / 8.f, ms = t * 1000, way = e % 2 ? -1 : 1; simd_float3 c = 0;
        if (e <= 0) {}
        else if (e == 1) c = hsv(h, s, v);
        else if (e <= 5) c = hsv(h, s, breathe(ms / breath[e - 2] / 256 * 2 * M_PI));
        else if (e <= 8) c = hsv(ms / mood[e - 6] / 256, s, v);
        else if (e <= 14) c = hsv(x + way * ms / swirl[(e - 9) / 2] / 256, s, v);
        else if (e <= 20) { float d = fr(way * ms / swirl[(e - 15) / 2] / 8 - x) * 8; if (way < 0) d = 8 - d; c = hsv(h, s, v * fmaxf(0, 1 - d / 4)); }
        else if (e <= 23) { float d = fabsf(fabsf(fr(ms / knight[e - 21] / 20) * 2 - 1) * 7 - i); c = hsv(h, s, v * fmaxf(0, 1.4f - d * 0.7f)); }
        else if (e == 24) c = hsv(((i / 2 + (int)(t / 1.3f)) % 2) ? 0.33f : 0, 1, 1);
        else if (e <= 34) { static const float r[5] = {1, 0.67f, 0.5f, 0.33f, 0.25f}; int j = e - 25; c = hsv(h + (j % 2 ? -1 : 1) * x * r[j / 2], s, v); }
        else { float at = ms / twinkle[(e - 35) % 3] / 64 + i * 0.37f; int n = (int)at; float f = fr(at), on = noise(i, n) > 0.45f ? sinf(f * M_PI) : 0; c = hsv(e < 38 ? h : noise(i + 9, n), s, v * on); }
        out[i] = c;
    }
}
/// `at` is each key's place, -1 to 1 across and down. The last few move in steps, `n` counts them: the pad draws lots for
/// each step, and so does this. Warm keys wait for a press on the pad; here a key now and then is pressed for show.
static void key_lights(const float z[5], float t, const simd_float2 at[12], simd_float3 out[12]) {
    int e = (int)z[1]; float v = z[0], h = z[3], s = z[4], w = t * (0.004f + z[2] * 0.973f), sway = fabsf(sinf(w * M_PI)); // turns: QMK's timer times speed / 4
    static const float column[4] = {0.66f, 0.8f, 0.96f, 1.19f}, down[4] = {0, 0.25f, 0.5f, 1};
    static const int wire[12] = {10, 11, 9, 8, 7, 6, 2, 3, 4, 5, 1, 0}; // the order the lights are chained in
    for (int i = 0; i < 12; i++) {
        int col = (int)lroundf(at[i].x * 1.5f + 1.5f), row = (int)lroundf(at[i].y * 1.5f + 1.5f), n = (int)(t * (z[2] * 255 + 16) / 48);
        float x = at[i].x, y = at[i].y, r = hypotf(x, y), a = atan2f(y, x) / (2 * M_PI); simd_float3 c = 0;
        float band = fmaxf(0, 1 - 2.2f * fabsf(fr(w) * 2.6f - 1.3f - x)), pin = fr(a - w), spin = fr(a + r * 0.6f - w);
        switch (e) {
            case 0: break;
            case 2: c = hsv(h + (i % 2 ? 0.12f : 0), s, v); break;
            case 3: c = hsv(h + z[2] * down[row], s, v); break;
            case 4: c = hsv(h + z[2] * column[col], s, v); break;
            case 5: c = hsv(h, s, v * sway); break;
            case 6: c = hsv(h, s * (1 - band), v); break;
            case 7: c = hsv(h, s, v * band); break;
            case 8: c = hsv(h, s * pin, v); break;
            case 9: c = hsv(h, s, v * pin); break;
            case 10: c = hsv(h, s * spin, v); break;
            case 11: c = hsv(h, s, v * spin); break;
            case 12: c = hsv(w, s, v); break;
            case 13: c = hsv(x * 0.25f - w, s, v); break;
            case 14: c = hsv(y * 0.25f - w, s, v); break;
            case 15: c = hsv(h + fabsf(y) * 0.25f + x * 0.25f - w, s, v); break;
            case 16: c = hsv(r * 0.4f + w, s, v); break;
            case 17: c = hsv(hypotf(fabsf(x) - 0.5f, y) * 0.5f + w, s, v); break;
            case 18: c = hsv(a - w, s, v); break;
            case 19: c = hsv(a + r * 0.35f - w, s, v); break;
            case 20: c = hsv(h + (x * cosf(w * 6) + y * sinf(w * 6)) * 0.15f, s, v); break;
            case 21: case 22: c = hsv(h + (x * cosf(w * 6) + y * sinf(w * 6)) * 0.35f, s, v); break;
            case 23: case 24: case 28: {
                int k = (int)(w * 4 + i * 0.61f);
                c = e == 23 ? hsv(h + (h < 0.7f ? 0.176f : -0.176f) * (int)(noise(i, k) * 4), s, v) : hsv(noise(i, k), 0.5f + noise(i + 5, k) / 2, e == 28 && noise(i + 9, k) < 0.5f ? 0 : v);
                break;
            }
            case 29: { int k = n + wire[i]; c = hsv(noise(1, k), 0.5f + noise(2, k) / 2, noise(3, k) < 0.5f ? 0 : v); break; }
            case 30: c = hsv(h, s, noise(row, n - (col < 2 ? 1 - col : col - 2)) < 0.35f ? v : 0); break;
            case 31: {
                float beat = t / 2.6f + i * 0.37f, heat = noise(i, (int)beat) < 0.45f ? 1 - fr(beat) : 0;
                c = hsv((170 - fmaxf(0, heat * 255 - 85)) / 256, s, v * fminf(1, heat * 3));
                break;
            }
            case 32: {
                float fall = t / 0.45f; int k = (int)fall; // a drop goes down a row, its trail fades in three seconds
                for (int m = k - row; m > k - row - 7; m--) if (noise(col + 3, m) < 0.2f) { float age = fall - m - row; c = hsv(0.33f, age < 1 ? 0.35f : 1, v * fmaxf(0, 1 - age / 7)); break; }
                break;
            }
            case 25: c = hsv(h + 0.047f * sway, s, v); break;
            case 26: c = hsv(h + 0.047f * fabsf(sinf(w * M_PI + x * 0.8f)), s, v); break;
            case 27: c = hsv(h + 0.09f * fabsf(sinf(w * M_PI + x * 0.8f)), s, v); break;
            default: c = hsv(h, s, v);
        }
        out[i] = c;
    }
}
