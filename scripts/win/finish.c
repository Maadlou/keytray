// Gives keytray.exe its icon and version details, and makes it a program without a console: `finish keytray.exe 0.1.0`.
// The icon is the same drawing as scripts/icon.m.
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>
#undef small // a type in there

typedef struct { int px; float *rgba; } canvas; // premultiplied, on a drawing 1024 wide
static float coverage(float d) { return fminf(fmaxf(.5f - d, 0), 1); }
static float away(float x, float y, float l, float t, float w, float h, float r) { // how far outside a rounded box
    const float qx = fabsf(x - l - w / 2) - w / 2 + r, qy = fabsf(y - t - h / 2) - h / 2 + r;
    return hypotf(fmaxf(qx, 0), fmaxf(qy, 0)) + fminf(fmaxf(qx, qy), 0) - r;
}
static void over(canvas c, int i, float a, float r, float g, float b) {
    const float in[4] = {r * a, g * a, b * a, a};
    for (int k = 0; k < 4; k++) c.rgba[4 * i + k] = in[k] + c.rgba[4 * i + k] * (1 - a);
}
// A box filled, or its line when `line` isn't 0. All in units of the drawing.
static void box(canvas c, float l, float t, float w, float h, float r, float line, bool yellow) {
    const float k = (float)c.px / 1024;
    for (int y = 0; y < c.px; y++) for (int x = 0; x < c.px; x++) {
        const float d = away((float)x + .5f, (float)y + .5f, l * k, t * k, w * k, h * k, r * k);
        const float a = line ? coverage(fabsf(d) - line * k / 2) : coverage(d);
        if (a > 0) { if (yellow) over(c, y * c.px + x, a, 1, 0xC8 / 255.f, 0); else over(c, y * c.px + x, a, .08f, .08f, .08f); }
    }
}
static canvas draw(int px) {
    canvas c = {px, calloc((size_t)px * (size_t)px * 4, sizeof(float))};
    if (!c.rgba) exit(1);
    const float in = px <= 32 ? 32 : 48; // Windows draws icons without the room macOS leaves for a shadow
    box(c, in, in, 1024 - 2 * in, 1024 - 2 * in, 200, 0, true);
    if (px <= 32) { // only the keys, on whole pixels
        const int n = px < 24 ? 3 : 4, step = px / (n + 1), from = (px - n * step + 1) / 2;
        const float one = 1024.f / (float)px;
        for (int i = 0; i < n * n; i++) {
            const bool round = i == n - 1 || i == n * n - 1 || i == n * (n - 1);
            const float side = (float)(step - 1) * one;
            box(c, (float)(from + i % n * step) * one, (float)(from + i / n * step) * one, side, side, round ? side / 2 : side / 6, 0, false);
        }
        return c;
    }
    const bool small = px <= 64;
    const float k = (small ? 720 : 660) / 108.f, o = 512 - 54 * k, w = (small ? 5 : 1.9f) * k;
    #define BOX(x, y, s, t, r, l) box(c, o + (x) * k, o + (y) * k, (s) * k, (t) * k, (r) * k, l, false)
    BOX(.6f, .6f, 106.8f, 106.8f, small ? 18 : 14, w);
    if (!small) {
        BOX(8, 8, 92, 92, 6, w);
        for (int i = 0; i < 4; i++) BOX(i & 1 ? 93 : 11, i & 2 ? 93 : 11, 4, 4, 2, w * .8f);
    }
    for (int row = 0; row < 4; row++) for (int col = 0; col < 4; col++) {
        const float step = small ? 22 : 18, x = 54 + ((float)col - 1.5f) * step, y = 54 + ((float)row - 1.5f) * step;
        const bool roller = !row && !col, knob = !row && col == 3, touch = row == 3 && (col == 0 || col == 3);
        if (small) { BOX(x - 7, y - 7, 14, 14, knob || touch ? 7 : 3, 0); continue; }
        if (roller) BOX(x - 6.5f, y - 6.5f, 13, 13, 1.5f, w);
        else if (knob) BOX(x - 7.5f, y - 7.5f, 15, 15, 7.5f, w);
        else if (touch) BOX(x - 5.5f, y - 5.5f, 11, 11, 5.5f, w);
        else { BOX(x - 7.5f, y - 7.5f, 15, 15, 4, w); if (px >= 256) BOX(x - 5, y - 5, 10, 10, 5, w * .7f); }
    }
    return c;
}

#pragma pack(push, 2)
typedef struct { uint8_t w, h, colors, zero; uint16_t planes, bits; uint32_t size; uint16_t id; } entry;
typedef struct { uint16_t zero, type, count; entry e[8]; } group;
#pragma pack(pop)
static bool add_icon(HANDLE u) {
    static const int sizes[] = {16, 20, 24, 32, 48, 64, 128, 256};
    group g = {.type = 1, .count = ARRAYSIZE(sizes)};
    for (int i = 0; i < ARRAYSIZE(sizes); i++) {
        const int px = sizes[i];
        const size_t mask = (size_t)((px + 31) / 32 * 4) * (size_t)px, n = sizeof(BITMAPINFOHEADER) + (size_t)px * (size_t)px * 4 + mask;
        uint8_t *b = calloc(n, 1);
        canvas c = draw(px);
        if (!b) return false;
        *(BITMAPINFOHEADER *)b = (BITMAPINFOHEADER){.biSize = sizeof(BITMAPINFOHEADER), .biWidth = px, .biHeight = px * 2, .biPlanes = 1, .biBitCount = 32};
        for (int y = 0; y < px; y++) for (int x = 0; x < px; x++) {
            const float *f = c.rgba + 4 * ((px - 1 - y) * px + x), a = f[3];
            uint8_t *q = b + sizeof(BITMAPINFOHEADER) + 4 * (y * px + x);
            for (int k = 0; k < 3; k++) q[k] = a > 0 ? (uint8_t)lroundf(fminf(f[2 - k] / a, 1) * 255) : 0;
            q[3] = (uint8_t)lroundf(a * 255);
        }
        g.e[i] = (entry){.w = (uint8_t)px, .h = (uint8_t)px, .planes = 1, .bits = 32, .size = (uint32_t)n, .id = (uint16_t)(i + 1)};
        if (!UpdateResourceW(u, RT_ICON, MAKEINTRESOURCEW(i + 1), MAKELANGID(LANG_ENGLISH, SUBLANG_ENGLISH_US), b, (DWORD)n)) return false;
        free(b); free(c.rgba);
    }
    return UpdateResourceW(u, RT_GROUP_ICON, MAKEINTRESOURCEW(1), MAKELANGID(LANG_ENGLISH, SUBLANG_ENGLISH_US), &g, sizeof g);
}

// VERSIONINFO is a tree: length, value length, whether it's text, a name, a value, and more of the same.
static uint8_t info[4096];
static size_t at;
static size_t open_node(const wchar_t *name, const void *value, size_t n, bool text) {
    at = (at + 3) & ~(size_t)3;
    const size_t start = at;
    uint16_t *h = (uint16_t *)(info + at);
    h[1] = (uint16_t)(text ? n / 2 : n); h[2] = text;
    at += 6;
    memcpy(info + at, name, (wcslen(name) + 1) * 2); at += (wcslen(name) + 1) * 2;
    at = (at + 3) & ~(size_t)3;
    if (n) { memcpy(info + at, value, n); at += n; }
    return start;
}
static void close_node(size_t start) { *(uint16_t *)(info + start) = (uint16_t)(at - start); }
static bool add_version(HANDLE u, const char *text) {
    unsigned a = 0, b = 0, c = 0;
    wchar_t v[32];
    if (sscanf(text, "%u.%u.%u", &a, &b, &c) != 3) return false;
    swprintf(v, ARRAYSIZE(v), L"%u.%u.%u", a, b, c);
    const VS_FIXEDFILEINFO f = {.dwSignature = VS_FFI_SIGNATURE, .dwStrucVersion = VS_FFI_STRUCVERSION, .dwFileVersionMS = a << 16 | b, .dwFileVersionLS = c << 16, .dwProductVersionMS = a << 16 | b, .dwProductVersionLS = c << 16,
        .dwFileFlagsMask = VS_FFI_FILEFLAGSMASK, .dwFileOS = VOS_NT_WINDOWS32, .dwFileType = VFT_APP};
    const wchar_t *const words[][2] = {{L"FileDescription", L"Keytray"}, {L"ProductName", L"Keytray"}, {L"FileVersion", v}, {L"ProductVersion", v}, {L"OriginalFilename", L"keytray.exe"}, {L"LegalCopyright", L"Copyright (c) 2026 Mohammed Loulou. AGPL-3.0-only"}};
    const size_t root = open_node(L"VS_VERSION_INFO", &f, sizeof f, false), strings = open_node(L"StringFileInfo", NULL, 0, true), table = open_node(L"040904b0", NULL, 0, true);
    for (size_t i = 0; i < ARRAYSIZE(words); i++) close_node(open_node(words[i][0], words[i][1], (wcslen(words[i][1]) + 1) * 2, true));
    close_node(table); close_node(strings);
    const size_t vars = open_node(L"VarFileInfo", NULL, 0, true);
    close_node(open_node(L"Translation", (const uint16_t[2]){0x0409, 0x04B0}, 4, false));
    close_node(vars); close_node(root);
    return UpdateResourceW(u, RT_VERSION, MAKEINTRESOURCEW(1), MAKELANGID(LANG_ENGLISH, SUBLANG_ENGLISH_US), info, (DWORD)at);
}
static bool no_console(const char *path) {
    FILE *f = fopen(path, "r+b");
    uint32_t pe = 0, sign = 0;
    uint16_t magic = 0, now = 0;
    if (!f) return false;
    const bool ok = !fseek(f, 0x3C, SEEK_SET) && fread(&pe, 4, 1, f) && !fseek(f, (long)pe, SEEK_SET) && fread(&sign, 4, 1, f) && sign == 0x4550 && !fseek(f, (long)pe + 24, SEEK_SET) && fread(&magic, 2, 1, f) && magic == 0x20B
        && !fseek(f, (long)pe + 24 + 68, SEEK_SET) && fread(&now, 2, 1, f) && (now == IMAGE_SUBSYSTEM_WINDOWS_CUI || now == IMAGE_SUBSYSTEM_WINDOWS_GUI) && !fseek(f, (long)pe + 24 + 68, SEEK_SET) && fwrite(&(uint16_t){IMAGE_SUBSYSTEM_WINDOWS_GUI}, 2, 1, f);
    return !fclose(f) && ok;
}

int main(int argc, char **argv) {
    wchar_t path[1024];
    if (argc < 3 || !MultiByteToWideChar(CP_ACP, 0, argv[1], -1, path, ARRAYSIZE(path))) { fputs("finish keytray.exe VERSION\n", stderr); return 2; }
    const HANDLE u = BeginUpdateResourceW(path, FALSE);
    const bool ok = u && add_icon(u) && add_version(u, argv[2]);
    if (!u || !EndUpdateResourceW(u, !ok) || !ok || !no_console(argv[1])) { fprintf(stderr, "Couldn't finish %s (%lu)\n", argv[1], GetLastError()); return 1; }
    return 0;
}
