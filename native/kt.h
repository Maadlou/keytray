// The C side of src/bridge.blood. Strings are UTF-8 and not NUL-terminated: pointer, then length.
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct kt_shot {
    float yaw, pitch, dist, lens, tx, ty, tz, dark;
    float lift[12], press[12];
    float knob, roller, knob_press, roller_press;
    float edge[5], keys[5]; // brightness, effect, speed, hue, saturation
    float leds, layer, time, cable, hover, selected, shared;
    float taken[45];
} kt_shot;

// engine.m
int32_t kt_start(const uint8_t *assets, size_t an, const uint8_t *home, size_t hn);
uint64_t kt_assets(uint8_t *out, size_t n);
bool kt_quiet(void);
uint64_t kt_next(uint8_t *out, size_t n);
bool kt_waiting(void);
uint32_t kt_triggers(const uint32_t *pairs, size_t n);
void kt_run(uint32_t kind, uint32_t code, const uint8_t *t, size_t n, uint32_t wait_ms);
void kt_hold(uint32_t code, bool down);
bool kt_may_press(bool ask);
void kt_list(uint32_t what);
void kt_menu(const uint8_t *t, size_t n);
void kt_record(bool on);
void kt_copy(const uint8_t *t, size_t n);
void kt_reply(uint32_t id, const uint8_t *t, size_t n);
bool kt_at_login(uint32_t set);
bool kt_is_dark(void);
void kt_front(bool dock);
uint64_t kt_call(const uint8_t *t, size_t n, bool start, uint8_t *out, size_t cap);
bool kt_no_input(uint32_t ms);
// Queues an event for kt_next and wakes the app. Any thread. `text` may be NULL.
void kt_post(const char *kind, const void *text, size_t n);

// choose.m
void kt_choose_file(void);
uint64_t kt_pasted(uint8_t *out, size_t n);
void kt_screen(float *out, size_t n);
uint64_t kt_layout(uint8_t *out, size_t n);

// act.m
enum { KT_PLAN = 6 };
typedef struct kt_press { uint16_t key; bool down; uint64_t flags; } kt_press; // one key going down or up
// Pressing or letting go of a QMK keycode, step by step, modifiers included. The number of steps, 0 when there's no such key.
size_t kt_key_plan(uint32_t code, bool down, kt_press out[KT_PLAN]);
// Lets modifiers that are already held down join in: they're in every step's flags, and aren't pressed again or let go of.
size_t kt_join_held(kt_press p[KT_PLAN], size_t n, uint64_t held);
// The Mac's number for a QMK keycode, or -1. The other way, a USB usage or 0.
int kt_mac_key(uint32_t code);
uint32_t kt_usb_key(uint16_t key);
// The NX_KEYTYPE_* for a QMK media keycode, or -1.
int kt_media_key(uint32_t code);
// QMK modifiers of the hidden shortcuts held down right now (engine.m).
uint32_t kt_held_modifiers(void);
// Counts every hidden shortcut as let go (engine.m). Any thread.
void kt_let_go(void);

// link.m
// Listens for agents. 0 when it worked, -1 when it can't, -2 when Keytray is already running, which is then brought forward.
int32_t kt_link_start(const uint8_t *home, size_t n);

// who.c
bool kt_running(const uint8_t *part, size_t n);
uint64_t kt_self(uint8_t *out, size_t n);

// pad.c
int32_t kt_pad_start(void);
int32_t kt_pad_ask(const uint8_t *ask, size_t n, uint8_t *answer, size_t m);
int32_t kt_pad_state(void);
void kt_pad_watch(bool on);
// How many leading bytes the answer to `ask` repeats, or 0 when the pad may not be asked this.
size_t kt_pad_allowed(const uint8_t *ask, size_t n);
// The four row bytes in an answer to 02 03, in either firmware's layout.
const uint8_t *kt_pad_rows(const uint8_t answer[32]);

// scene.m
int32_t kt_scene_open(const uint8_t *assets, size_t n);
// What the last kt_scene_draw made, as bytes: blue, green, red, alpha. Only on Windows, where Blood takes no textures.
bool kt_scene_pixels(uint8_t *to, size_t n);
bool kt_scene_paint(const uint8_t *part, size_t pn, const uint8_t *look, size_t ln);
uint64_t kt_scene_draw(uint32_t view, const kt_shot *s, uint32_t w, uint32_t h);
int32_t kt_scene_pick(uint32_t view, const kt_shot *s, uint32_t w, uint32_t h, float x, float y);
bool kt_scene_place(uint32_t view, const kt_shot *s, uint32_t w, uint32_t h, uint32_t slot, float *xy, size_t n);
