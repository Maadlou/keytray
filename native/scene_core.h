// The 3D view without any drawing in it: the parts of the models, where they are, the camera, the lights, and what's under a
// point. The same on every system. Define KT_MODEL_GPU, what a Model keeps on the graphics card, before including this.
#pragma once
#include "kt.h"
#include "scene_lights.h"
#include <string.h>

enum { RAYS = 32, SHADOW = 640, DESK = 640, BUSY = 3, CAP_PX = 768, SLOT_PX = 256 };
enum { PLAIN, CAP, CASE, PLATE, LED };

typedef struct { float p[3], n[3], uv[2]; } Vert;
typedef struct { simd_float4 x, y, z, dir; } Ray;
typedef struct {
    simd_float4x4 vp, to_pad;
    simd_float4 eye, room, focus, edge[8], edge_at[8], key[12], key_at[12], led[3], led_at[3];
} Frame;
typedef struct { simd_float4 color, emit; float metal, rough, kind, layer; } Part;

typedef struct { uint32_t first, count; Part part; int image; } Piece;
typedef struct {
    char name[24]; int slot;               // what a click on it means, or -1
    simd_float3 at; simd_quatf turn;       // rest
    simd_float3 to; simd_quatf to_turn;    // fully lifted, raised or turned, from the model's own clip
    simd_float3 down;                      // fully pressed or taken
    simd_float3 lo, hi;
    uint32_t first, count; int piece, pieces; bool shades;
} Node;
typedef struct {
    Vert *v; uint32_t *ix; uint32_t nv, ni;
    Node node[64]; int nodes; Piece piece[256]; int pieces;
    simd_float4x4 root; float desk;
    KT_MODEL_GPU
    float posed[64]; bool lit, stale;
} Model;

static Model pad, bag; static bool ready;
static simd_float3 knob_color = {0.0110f, 0.0110f, 0.0116f}; static float knob_rough = 0.5f;
static simd_float3 led_at[3];

static simd_float4x4 pose(simd_float3 at, simd_quatf r) { simd_float4x4 m = simd_matrix4x4(r); m.columns[3] = simd_make_float4(at, 1); return m; }
static simd_float3 through(simd_float4x4 m, simd_float3 p) { return simd_mul(m, simd_make_float4(p, 1)).xyz; }
static simd_float3 linear(uint32_t hex) {
    simd_float3 c = (simd_float3){(hex >> 16) & 255, (hex >> 8) & 255, hex & 255} / 255.f, r;
    for (int i = 0; i < 3; i++) r[i] = c[i] <= 0.04045f ? c[i] / 12.92f : powf((c[i] + 0.055f) / 1.055f, 2.4f);
    return r;
}

static float amount(const kt_shot *s, const Node *o) { return o->slot >= 100 ? -s->taken[o->slot - 100] : 0; }
/// Where every part is right now, in the world.
static void place_all(Model *m, const kt_shot *s, simd_float4x4 w[64]) {
    for (int i = 0; i < m->nodes; i++) {
        const Node *o = &m->node[i]; simd_float3 at = o->at; simd_quatf r = o->turn; bool top = !strncmp(o->name, "cap-", 4);
        if (top) { float u = s->lift[o->slot]; at += (o->to - o->at) * u + (o->down - o->at) * s->press[o->slot]; r = simd_slerp(o->turn, o->to_turn, u); }
        else if (!strncmp(o->name, "stem", 4)) at += (o->down - o->at) * s->press[o->slot];
        else if (o->slot >= 100) { float u = amount(s, o); at += u > 0 ? (o->to - o->at) * u : (o->down - o->at) * -u; }
        else if (!strcmp(o->name, "knob")) { r = simd_quaternion(-s->knob * (float)M_PI / 180, (simd_float3){0, 1, 0}); at.y -= 0.05f * s->knob_press; }
        else if (!strcmp(o->name, "roller")) { r = simd_quaternion(-s->roller * (float)M_PI / 180, (simd_float3){1, 0, 0}); at.y -= 0.05f * s->roller_press; }
        w[i] = simd_mul(m->root, pose(at, r));
    }
}
static bool shown(const Node *o, const kt_shot *s) { return o->count && !(s->cable < 0.5f && !strcmp(o->name, "cable")) && !(o->slot >= 100 && s->taken[o->slot - 100] > 0.98f); }

typedef struct { simd_float3 eye, right, up, back; float fx, fy; } Camera;
/// The design's cameras: `lens` 85 shows 14.4 cm across at 35.6 cm.
static Camera camera(const kt_shot *s, float w, float h) {
    float y = s->yaw * M_PI / 180, p = s->pitch * M_PI / 180; Camera c;
    c.back = (simd_float3){sinf(y) * cosf(p), sinf(p), cosf(y) * cosf(p)};
    c.right = (simd_float3){cosf(y), 0, -sinf(y)}; c.up = simd_cross(c.back, c.right);
    c.eye = (simd_float3){s->tx, s->ty, s->tz} + c.back * s->dist;
    c.fx = 4.9427f * s->lens / 85; c.fy = c.fx * w / h;
    return c;
}
static simd_float4x4 view_projection(Camera c) {
    float near = 2, far = fmaxf(140, 2 * simd_length(c.eye)), a = far / (near - far), b = near * a;
    simd_float4x4 v = {{{c.right.x, c.up.x, c.back.x, 0}, {c.right.y, c.up.y, c.back.y, 0}, {c.right.z, c.up.z, c.back.z, 0}, {-simd_dot(c.right, c.eye), -simd_dot(c.up, c.eye), -simd_dot(c.back, c.eye), 1}}};
    simd_float4x4 p = {{{c.fx, 0, 0, 0}, {0, c.fy, 0, 0}, {0, 0, a, -1}, {0, 0, b, 0}}};
    return simd_mul(p, v);
}

/// The studio: 17 lights over the ceiling and 15 in the soft box. Strengths add up to 1 on something flat and open.
static void aim(Ray rays[RAYS], const Model *m, const simd_float4x4 w[64], const kt_shot *s) {
    simd_float3 lo = INFINITY, hi = -INFINITY;
    for (int i = 0; i < m->nodes; i++) if (shown(&m->node[i], s) && m->node[i].shades) for (int c = 0; c < 8; c++) {
        const Node *o = &m->node[i]; simd_float3 p = through(w[i], (simd_float3){c & 1 ? o->hi.x : o->lo.x, c & 2 ? o->hi.y : o->lo.y, c & 4 ? o->hi.z : o->lo.z}); lo = simd_min(lo, p); hi = simd_max(hi, p);
    }
    enum { SKY = 17 }; float sum[2] = {0, 0}; const float gold = 2.39996323f;
    simd_float3 key = simd_normalize((simd_float3){-0.50f, 0.86f, -0.34f}), kx = simd_normalize(simd_cross(key, (simd_float3){0, 0, 1})), ky = simd_cross(kx, key);
    for (int i = 0; i < RAYS; i++) {
        simd_float3 d; float f;
        if (i < SKY) { float y = 0.10f + 0.88f * (i + 0.5f) / SKY, r = sqrtf(1 - y * y); d = (simd_float3){r * cosf(i * gold), y, r * sinf(i * gold)}; f = 0.75f + 0.25f * y; }
        else { int k = i - SKY; float r = 0.36f * sqrtf((k + 0.5f) / (RAYS - SKY)); d = simd_normalize(key + kx * r * cosf(k * gold) + ky * r * sinf(k * gold)); f = 1; }
        rays[i].dir = simd_make_float4(d, f); sum[i >= SKY] += f * d.y;
    }
    for (int i = 0; i < RAYS; i++) {
        rays[i].dir.w *= (i < SKY ? 0.45f : 0.55f) / sum[i >= SKY];
        simd_float3 d = rays[i].dir.xyz, x = simd_normalize(simd_cross((simd_float3){0, 0, 1}, d)), y = simd_cross(d, x), a = INFINITY, b = -INFINITY;
        for (int c = 0; c < 8; c++) { simd_float3 p = {c & 1 ? hi.x : lo.x, c & 2 ? hi.y : lo.y, c & 4 ? hi.z : lo.z}, l = {simd_dot(x, p), simd_dot(y, p), simd_dot(d, p)}; a = simd_min(a, l); b = simd_max(b, l); }
        a -= 0.06f; b += 0.06f; simd_float3 k = 1 / (b - a);
        rays[i].x = simd_make_float4(x * k.x, -a.x * k.x); rays[i].y = simd_make_float4(-y * k.y, b.y * k.y); rays[i].z = simd_make_float4(-d * k.z, b.z * k.z);
    }
}

/// Everything that moves a shadow, to tell whether one did.
static void where(uint32_t view, const kt_shot *s, float now[64]) {
    if (view) memcpy(now, s->taken, sizeof s->taken); else { memcpy(now, s->lift, 48); memcpy(now + 12, s->press, 48); now[24] = s->knob; now[25] = s->roller; now[26] = s->knob_press; now[27] = s->roller_press; now[28] = s->cable; }
}
/// The camera and the lights of this moment.
static void light(Frame *f, const Model *m, uint32_t view, const kt_shot *s, uint32_t w, uint32_t h) {
    Camera c = camera(s, w, h);
    f->vp = view_projection(c); f->to_pad = simd_inverse(m->root); f->eye = simd_make_float4(c.eye, 0);
    f->focus = (simd_float4){s->hover, s->selected, h, s->shared};
    if (!view) {
        simd_float3 e[8], k[12]; simd_float2 grid[12];
        edge_lights(s->edge, s->time, e);
        for (int n = 0; n < 12; n++) { int r = n < 2 ? 0 : n < 6 ? 1 : n < 10 ? 2 : 3, x = n < 2 ? n + 1 : n < 6 ? n - 2 : n < 10 ? n - 6 : n - 9; f->key_at[n] = (simd_float4){(x - 1.5f) * 1.905f, 0.2f, (r - 1.5f) * 1.905f, 0}; grid[n] = (simd_float2){(x - 1.5f) / 1.5f, (r - 1.5f) / 1.5f}; }
        key_lights(s->keys, s->time, grid, k);
        static const simd_float2 round_edge[8] = {{-1.9f, -4.75f}, {1.9f, -4.75f}, {4.75f, -1.9f}, {4.75f, 1.9f}, {1.9f, 4.75f}, {-1.9f, 4.75f}, {-4.75f, 1.9f}, {-4.75f, -1.9f}};
        for (int n = 0; n < 8; n++) { f->edge[n] = simd_make_float4(e[n], 0); f->edge_at[n] = (simd_float4){round_edge[n].x, -0.45f, round_edge[n].y, 0}; f->room.w = fmaxf(f->room.w, simd_reduce_max(e[n])); }
        for (int n = 0; n < 12; n++) f->key[n] = simd_make_float4(k[n], 0);
        for (int n = 0; n < 3; n++) { float on = (int)lroundf(s->layer) == n + 1 ? s->leds : 0; f->led[n] = (simd_float4){1, 0.93f, 0.78f, 0} * on; f->led_at[n] = simd_make_float4(led_at[n], 0); }
    }
}

// Pointing

int32_t kt_scene_pick(uint32_t view, const kt_shot *s, uint32_t w, uint32_t h, float x, float y) {
    if (view > 1 || !w || !h || !ready) return -1;
    Model *m = view ? &bag : &pad; simd_float4x4 at[64]; place_all(m, s, at); Camera c = camera(s, w, h);
    simd_float3 dir = simd_normalize(c.right * ((x * 2 - 1) / c.fx) + c.up * ((1 - y * 2) / c.fy) - c.back);
    float best = INFINITY; int hit = -1;
    for (int i = 0; i < m->nodes; i++) {
        const Node *o = &m->node[i]; if (!shown(o, s)) continue;
        simd_float4x4 in = simd_inverse(at[i]); simd_float3 e = through(in, c.eye), d = simd_mul(in, simd_make_float4(dir, 0)).xyz;
        simd_float3 a = (o->lo - e) / d, b = (o->hi - e) / d; float t0 = simd_reduce_max(simd_min(a, b)), t1 = simd_reduce_min(simd_max(a, b));
        if (t1 < fmaxf(t0, 0) || t0 > best) continue;
        for (uint32_t k = o->first; k < o->first + o->count; k += 3) {
            const float *A = m->v[m->ix[k]].p, *B = m->v[m->ix[k + 1]].p, *C = m->v[m->ix[k + 2]].p;
            simd_float3 p = {A[0], A[1], A[2]}, u = (simd_float3){B[0], B[1], B[2]} - p, v = (simd_float3){C[0], C[1], C[2]} - p, n = simd_cross(d, v), r = e - p;
            float det = simd_dot(u, n); if (fabsf(det) < 1e-9f) continue;
            float a1 = simd_dot(r, n) / det; if (a1 < 0 || a1 > 1) continue;
            simd_float3 z = simd_cross(r, u); float a2 = simd_dot(d, z) / det, t = simd_dot(v, z) / det;
            if (a2 < 0 || a1 + a2 > 1 || t < 0 || t >= best) continue;
            best = t; hit = o->slot;
        }
    }
    if (hit < 0 && !view && best < INFINITY) {
        simd_float3 p = through(simd_inverse(m->root), c.eye + dir * best);
        if (hypotf(p.x + 2.8575f, p.z - 2.8575f) < 0.9f) return 14;
        if (hypotf(p.x - 2.8575f, p.z - 2.8575f) < 0.9f) return 19;
    }
    return hit;
}
bool kt_scene_place(uint32_t view, const kt_shot *s, uint32_t w, uint32_t h, uint32_t slot, float *xy, size_t n) {
    if (view > 1 || !w || !h || n < 2 || !ready) return false;
    Model *m = view ? &bag : &pad; simd_float4x4 at[64]; place_all(m, s, at); simd_float3 p = 0; bool found = false;
    if (slot == 15 || slot == 16) slot = 12;
    if (slot == 17 || slot == 18) slot = 13;
    if (slot == 14 || slot == 19) { p = through(m->root, (simd_float3){slot == 14 ? -2.8575f : 2.8575f, 0, 2.8575f}); found = true; }
    for (int i = 0; i < m->nodes && !found; i++) {
        const Node *o = &m->node[i]; if (o->slot != (int)slot || !o->count || (strncmp(o->name, "cap-", 4) && strncmp(o->name, "slot-", 5) && strcmp(o->name, "knob") && strcmp(o->name, "roller"))) continue;
        p = through(at[i], (simd_float3){0, slot == 12 ? 0.6f : o->hi.y, 0}); found = true;
    }
    if (!found) return false;
    simd_float4 c = simd_mul(view_projection(camera(s, w, h)), simd_make_float4(p, 1));
    xy[0] = 0.5f + 0.5f * c.x / c.w; xy[1] = 0.5f - 0.5f * c.y / c.w;
    return c.w > 0 && xy[0] >= 0 && xy[0] <= 1 && xy[1] >= 0 && xy[1] <= 1;
}
