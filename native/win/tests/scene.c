// Draws the pad and the bag without a window, checks what comes out, and times it.
// scene.exe ASSETS [OUT.bmp] also saves the pad's picture.
#include "../win.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

bool kt_scene_pixels(uint8_t *to, size_t n);
static int bad;
#define CHECK(x) do { const bool ok = (x); if (!ok) bad++; printf("%s %s\n", ok ? "  ok" : "FAIL", #x); } while (0)
static double now(void) { LARGE_INTEGER t, f; QueryPerformanceCounter(&t); QueryPerformanceFrequency(&f); return (double)t.QuadPart * 1e3 / (double)f.QuadPart; }

static void save(const char *path, const uint8_t *px, int w, int h) {
    FILE *f = fopen(path, "wb");
    if (!f) return;
    uint8_t *b = malloc((size_t)w * (size_t)h * 4);
    for (int i = 0; b && i < w * h; i++) for (int c = 0; c < 4; c++) b[4 * i + c] = c == 3 ? 255 : (uint8_t)((px[4 * i + c] * px[4 * i + 3] + (c ? 0xE5 : 0xEF) * (255 - px[4 * i + 3])) / 255);
    const BITMAPINFOHEADER i = {.biSize = sizeof i, .biWidth = w, .biHeight = -h, .biPlanes = 1, .biBitCount = 32};
    const BITMAPFILEHEADER t = {.bfType = 0x4D42, .bfOffBits = sizeof t + sizeof i, .bfSize = (DWORD)(sizeof t + sizeof i + (size_t)w * (size_t)h * 4)};
    if (b) { fwrite(&t, sizeof t, 1, f); fwrite(&i, sizeof i, 1, f); fwrite(b, 4, (size_t)w * (size_t)h, f); }
    free(b);
    fclose(f);
}

int main(int argc, char **argv) {
    enum { W = 1200, H = 1000 };
    const char *assets = argc > 1 ? argv[1] : "assets";
    uint8_t *px = malloc(W * H * 4);
    double t = now();
    CHECK(kt_scene_open((const uint8_t *)assets, strlen(assets)) == 0);
    printf("     opened in %.0f ms\n", now() - t);
    static const char *const cap[12] = {"color=#D92A2A\nicon=cap-move\nlabel=Move", "color=#FFC800\nicon=cap-frame", "color=#292928\nicon=copy\nlabel=Copy", "color=#FFFFFF\nicon=star\nlabel=Create component", "color=#7B3FC4\nlabel=Undo", "color=#35CE8A\nicon=cap-play",
        "color=#292928\nring=#FFC800\noutline=1\nicon=heart\nlabel=Chosen", "color=#29B7DB", "color=#FFFFFF\nicon=cap-rect", "color=#292928\nlabel=A very long name for one key", "color=#DF5773\nicon=rocket", "color=#292928\nicon=moon"};
    for (int i = 0; i < 12; i++) { char part[8]; kt_scene_paint((const uint8_t *)part, (size_t)sprintf(part, "cap-%d", i + 1), (const uint8_t *)cap[i], strlen(cap[i])); }
    CHECK(!kt_scene_paint((const uint8_t *)"cap-1", 5, (const uint8_t *)cap[0], strlen(cap[0])));
    kt_shot s = {.yaw = -12, .pitch = 60, .dist = 40, .lens = 85, .tz = -.6f, .leds = .4f, .cable = 1, .hover = -1, .selected = -1, .edge = {.6f, 9, 0, .5f, 1}, .keys = {.5f, 1, 0, .1f, .5f}};
    CHECK(kt_scene_draw(0, &s, W, H) && kt_scene_pixels(px, W * H * 4));
    long clear = 0, full = 0, bright = 0;
    for (int i = 0; i < W * H; i++) { clear += px[4 * i + 3] < 8; full += px[4 * i + 3] == 255; bright += px[4 * i] + px[4 * i + 1] + px[4 * i + 2] > 300; }
    CHECK(full > W * H / 8 && clear > W * H / 50 && bright > W * H / 50);
    if (argc > 2) save(argv[2], px, W, H);
    t = now();
    for (int i = 0; i < 60; i++) { s.yaw = -12 + (float)i; kt_scene_draw(0, &s, W, H); kt_scene_pixels(px, W * H * 4); }
    printf("     %.1f ms a picture while the camera turns\n", (now() - t) / 60);
    t = now();
    for (int i = 0; i < 60; i++) { s.press[3] = (float)(i % 10) / 10; kt_scene_draw(0, &s, W, H); kt_scene_pixels(px, W * H * 4); }
    printf("     %.1f ms a picture while a key moves\n", (now() - t) / 60);
    s.press[3] = 0; s.yaw = 0;
    // Every key is under the point its own label would be at.
    int hits = 0;
    float xy[2];
    for (uint32_t k = 0; k < 14; k++) hits += kt_scene_place(0, &s, W, H, k, xy, 2) && kt_scene_pick(0, &s, W, H, xy[0], xy[1]) == (int)k;
    CHECK(hits == 14);
    CHECK(kt_scene_pick(0, &s, W, H, .01f, .01f) == -1);
    s.dist = 60;
    CHECK(kt_scene_draw(1, &s, W, H) && kt_scene_pixels(px, W * H * 4));
    CHECK(!kt_scene_pixels(px, 16) && !kt_scene_draw(2, &s, W, H) && !kt_scene_draw(0, &s, 0, H));
    puts(bad ? "FAILED" : "all good");
    return bad != 0;
}
