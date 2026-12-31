// How the pad, the bag and the desk are lit. Compiled by native/scene.m when the app starts.
// Light comes from many small directional lights, each with its own shadow map: together they are a studio with one big
// soft box and a bright ceiling, so shadows are soft and corners darken by themselves.
#include <metal_stdlib>
using namespace metal;

constant int RAYS = 32;
constant float2 BAG = float2(10.04, 5.8);  // half as wide and deep as the bag

struct Vert { packed_float3 p, n; packed_float2 uv; };
struct Ray { float4 x, y, z, dir; };  // rows from world to shadow map; direction, strength
struct Frame {
    float4x4 vp;
    float4x4 to_pad;     // world to the plate's own frame
    float4 eye;          // where the camera is
    float4 room;         // darkness, height of the desk, bag instead of pad, how lit the edge is
    float4 focus;        // slot under the pointer, slot selected, height of the picture, whether the pad and the bag share a desk
    float4 edge[8], edge_at[8];
    float4 key[12], key_at[12];
    float4 led[3], led_at[3];
};
struct Part { float4 color; float4 emit; float metal, rough, kind, layer; };  // kinds are in scene.m
struct V { float4 at [[position]]; float3 w, n; float2 uv; };
struct S { float4 at [[position]]; uint layer [[render_target_array_index]]; };

vertex S shade_vs(uint i [[vertex_id]], uint k [[instance_id]], device const Vert *v [[buffer(0)]], constant float4x4 &m [[buffer(1)]], constant Ray *rays [[buffer(2)]]) {
    float4 w = m * float4(float3(v[i].p), 1);
    return { float4(dot(rays[k].x, w) * 2 - 1, 1 - dot(rays[k].y, w) * 2, dot(rays[k].z, w), 1), k };
}
vertex V part_vs(uint i [[vertex_id]], device const Vert *v [[buffer(0)]], constant float4x4 &m [[buffer(1)]], constant Frame &f [[buffer(3)]]) {
    float4 w = m * float4(float3(v[i].p), 1);
    return { f.vp * w, w.xyz, (m * float4(float3(v[i].n), 0)).xyz, float2(v[i].uv) };
}
vertex V desk_vs(uint i [[vertex_id]], constant Frame &f [[buffer(3)]]) {
    float2 q = float2(i & 1, i >> 1) * 2 - 1;
    float3 w = float3(q.x * 24, f.room.y, q.y * 24);
    return { f.vp * float4(w, 1), w, float3(0, 1, 0), q };
}

float hash(float2 p) { return fract(52.9829189 * fract(dot(p, float2(0.06711056, 0.00583715)))); }
// Little steps around a point, turned differently for every pixel, to blur the edges between shadows. Lights take turns.
constant int STEPS = 8;
constant float2 STEP[STEPS] = {{0.2500, 0.0000}, {-0.3193, 0.2925}, {0.0489, -0.5569}, {0.4024, 0.5249}, {-0.7385, -0.1306}, {0.6996, -0.4450}, {-0.2340, 0.8705}, {-0.4463, -0.8593}};
float2x2 spin(float2 p) { float a = hash(p) * 6.2832, c = cos(a), s = sin(a); return float2x2(c, s, -s, c); }
float round_box(float2 p, float2 half_size, float r) { float2 q = abs(p) - half_size + r; return length(max(q, 0)) + min(max(q.x, q.y), 0.0) - r; }

// What a shiny surface sees in direction d: a ceiling, a big soft box behind and to the left, a strip on the right.
float3 studio(float3 d, float rough) {
    float soft = 0.05 + rough * 0.7;
    float up = smoothstep(-0.25 - rough * 0.5, 0.9, d.y);
    float3 c = mix(float3(0.30), float3(0.92, 0.93, 0.95), up);
    float3 k = normalize(float3(-0.55, 0.80, -0.45)), x = normalize(cross(k, float3(0, 1, 0))), y = cross(x, k);
    float2 q = float2(dot(d, x), dot(d, y)) / max(dot(d, k), 0.05);
    float box = smoothstep(soft, -soft, max(abs(q.x) - 0.52, abs(q.y) - 0.36)) * step(0.0, dot(d, k));
    float2 s = float2(atan2(d.x, d.z) - 1.25, d.y - 0.35);
    float strip = smoothstep(soft, -soft, abs(s.x) - 0.10) * smoothstep(soft, -soft, abs(s.y) - 0.42);
    return c + box * (2.6 - 1.7 * rough) + strip * (1.0 - 0.75 * rough);
}
float2 env_brdf(float nv, float rough) {
    float4 r = rough * float4(-1, -0.0275, -0.572, 0.022) + float4(1, 0.0425, 1.04, -0.04);
    float a = min(r.x * r.x, exp2(-9.28 * nv)) * r.x + r.y;
    return float2(-1.04, 1.04) * a + r.zw;
}
float3 shoulder(float3 c) { return select(0.82 + 0.18 * (1 - exp((0.82 - c) / 0.18)), c, c < 0.82); }

// Diffuse light, light reaching the back of a thin shell, and how open the mirror direction is.
struct Lit { float front, through, open; };
// `skip` 2 asks only every other light, enough for what blurs light inside itself.
Lit gather(float3 w, float3 n, float3 r, half wrap, float blur, int skip, float4 at, constant Ray *rays, depth2d_array<float> maps) {
    constexpr sampler s(filter::linear, address::clamp_to_border, border_color::opaque_white, compare_func::less_equal);
    float3 u = normalize(cross(n, abs(n.y) < 0.9 ? float3(0, 1, 0) : float3(1, 0, 0))), q = cross(n, u);
    float2x2 turn = spin(at.xy) * blur; float4 near[STEPS];
    for (int i = 0; i < STEPS; i++) { float2 j = turn * STEP[i]; near[i] = float4(w + n * 0.03 + u * j.x + q * j.y, 1); }
    half3 hn = half3(n), hr = half3(r);
    half a = 0, b = 0, o = 0, t = 1e-3h;
    for (int i = 0; i < RAYS; i += skip) {
        float4 p = near[i / skip % STEPS];
        half4 l = half4(rays[i].dir);
        half nl = dot(hn, l.xyz), seen = half(maps.sample_compare(s, float2(dot(rays[i].x, p), dot(rays[i].y, p)), i, dot(rays[i].z, p) - 0.0015));
        a += l.w * seen * max((nl + wrap) / (1 + wrap), 0.0h);
        b += l.w * (0.25h + 0.75h * saturate(-nl)) * mix(0.55h, 1.0h, seen);
        half g = saturate(dot(hr, l.xyz)); g = g * g * g; g = g * g + 0.02h;
        o += g * seen; t += g;
    }
    return { float(a) * skip, float(b) * skip, float(o / t) };
}

// Light from the edge LEDs at a point in the plate's frame: their colours mixed by how near they are.
float3 edge_color(float3 p, constant Frame &f, float spread) {
    float3 c = 0; float t = 0;
    for (int i = 0; i < 8; i++) { float3 d = p - f.edge_at[i].xyz; float w = 1 / (dot(d, d) + spread); w *= w; c += f.edge[i].rgb * w; t += w; }
    return c / t;
}
float3 key_glow(float3 p, constant Frame &f) {
    float3 c = 0;
    for (int i = 0; i < 12; i++) {
        float2 d = p.xz - f.key_at[i].xz;
        c = max(c, f.key[i].rgb * exp(-max(round_box(d, 0.72, 0.3), 0.0) * 3.4) * exp(-max(p.y, 0.0) * 1.6));
    }
    return c;
}
float3 led_glow(float3 p, constant Frame &f, float r) {
    float3 c = 0;
    for (int i = 0; i < 3; i++) { float3 d = p - f.led_at[i].xyz; c += f.led[i].rgb * r / (r + dot(d, d)); }
    return c;
}

// What the eye meets on its way through the frosted acrylic from p: the colour of the edge LEDs in the haze, how much
// of the circuit board, and how much comes through clear.
struct Ice { float3 glow; float board, clear; };
Ice look_in(float3 p, float3 eye, float3 n, constant Frame &f) {
    float3 in = refract(eye, n, 0.67); in = select(in, float3(1e-4), abs(in) < 1e-4);
    float3 far = (sign(in) * float3(5.48, 0.475, 5.48) - (p + float3(0, 0.51, 0))) / in;
    float deep = clamp(min3(far.x, far.y, far.z), 0.0, 4.0);
    // Rounded corners are thinner than the box around them.
    float3 mid = p + in * deep * 0.5;
    deep *= smoothstep(0.35, -0.25, round_box((p + in * deep).xz, 5.48, 1.38));
    float board = 0;
    for (int i = 1; i <= 4; i++) { float3 k = p + in * (deep * 0.25 * i); board = max(board, smoothstep(0.55, -0.35, round_box(k.xz, 4.6, 0.6)) * exp(-deep * 0.25 * i * 0.3)); }
    float3 glow = 0;
    for (int i = 0; i < 8; i++) {
        // A lamp in fog: its light along the whole way, brightest where the way comes closest to it.
        float3 d = f.edge_at[i].xyz - p; float t = dot(d, in), h = sqrt(max(dot(d, d) - t * t, 0.0) + 0.22);
        glow += f.edge[i].rgb * (atan((deep - t) / h) + atan(t / h)) / h * exp(-clamp(t, 0.0, deep) * 0.7);
    }
    glow = glow * 0.24 + edge_color(p, f, 1.0) * 0.34;
    return { glow, board, exp(-deep * 1.15) };
}

fragment float4 part_fs(V v [[stage_in]], bool front [[front_facing]], constant Part &m [[buffer(4)]], constant Frame &f [[buffer(3)]], constant Ray *rays [[buffer(2)]],
                        depth2d_array<float> maps [[texture(0)]], texture2d<float> art [[texture(1)]], texture2d_array<float> caps [[texture(2)]]) {
    constexpr sampler tri(filter::linear, mip_filter::linear, address::repeat, max_anisotropy(8));
    constexpr sampler edge(filter::linear, mip_filter::linear, address::clamp_to_edge, max_anisotropy(8));
    int kind = int(m.kind);
    float3 n = normalize(v.n) * (front ? 1 : -1), e = normalize(f.eye.xyz - v.w), r = reflect(-e, n);
    float3 p = (f.to_pad * float4(v.w, 1)).xyz;
    float dark = f.room.x, level = exp2(-3.55 * dark);
    float3 base = m.color.rgb; float glow = 0, rough = m.rough, metal = m.metal;
    // In a dim room caps get a bit more, so their names stay easy to read.
    if (kind == 1) level *= 1 + 1.3 * dark * (1 - dark);
    if (kind == 1) { float4 t = caps.sample(edge, v.uv, uint(m.layer), bias(-0.5)); base = t.rgb; glow = t.a; }
    else base *= art.sample(tri, v.uv).rgb;
    if (kind == 3) { metal = 0; base *= 1.36; }
    bool frost = kind == 2;
    Lit l = gather(v.w, n, r, frost ? 0.5h : 0.0h, kind == 3 ? 0.07 : 0.035, frost ? 2 : 1, v.at, rays, maps);
    if (kind == 3) {
        // Between caps hardly any of the lights get in, and which ones would show as grain. It's about this dark there.
        float gap = 9;
        for (int i = 0; i < 12; i++) gap = min(gap, round_box(p.xz - f.key_at[i].xz, 0.86, 0.3));
        l.front = mix(l.front, 0.24 + 0.5 * saturate(gap * 2), 0.8 * smoothstep(0.45, 0.1, gap));
    }
    float bounce = max(0.5 - 0.5 * n.y, 0.0) * 0.42;
    // Light bounces between pale things, so white corners stay lighter than black ones.
    float open = min(l.front, 1.0), pale = dot(base, float3(0.33));
    float light = (max(l.front, open * (1 + (1 - open) * (0.2 + 1.0 * pale))) + bounce * mix(0.45, 1.0, l.open)) * level;
    float nv = saturate(dot(n, e));
    float3 f0 = mix(float3(0.04), base, metal);
    float2 ab = env_brdf(nv, rough);
    float3 shine = studio(r, rough) * (f0 * ab.x + ab.y) * mix(0.25, 1.0, l.open) * level;
    float3 c = base * (1 - metal) * light + shine * (kind == 1 ? 0.32 : 1.0);
    float3 lamp = m.emit.rgb;

    float clear = 0;
    if (frost) {
        Ice i = look_in(p, normalize((f.to_pad * float4(-e, 0)).xyz), normalize((f.to_pad * float4(n, 0)).xyz), f);
        float under = saturate(-n.y);
        i.board *= mix(0.45, 1.0, saturate(n.y));
        // Milk: pale where light gets in all round, darker the more board is behind it.
        float3 milk = float3(0.69, 0.70, 0.715) * mix(0.8, 1.1, base.g);
        clear = i.clear * 0.95 * (1 - 0.6 * i.board);
        c = milk * (1 - clear) * (light * 0.62 + l.through * level * 0.42) * mix(1.0, 0.45, i.board);
        c += shine * 0.75 + pow(1 - nv, 3.0) * 0.16 * level * (1 - under);
        // Where a lamp shines, its colour takes the place of the white of the room, and even full white leaves some shape.
        float most = max3(i.glow.r, i.glow.g, i.glow.b), by = saturate(2 * most);
        c *= 1 - by * (0.35 + 0.35 * (1 - i.glow / max(most, 1e-4)));
        i.glow /= 1 + 0.75 * most * (1 - 0.6 * dark);
        lamp += i.glow * (1 + 0.5 * dark);
    }
    if (kind == 3) lamp += base * edge_color(p, f, 1.2) * 0.25 * exp(round_box(p.xz, 4.59, 0.6) * 2.2);
    if (f.room.z < 0.5 && !frost && kind != 4) {
        lamp += base * (key_glow(p, f) * (kind == 3 ? 1.5 : 0.8) + led_glow(p, f, 0.10) * 1.4);
        if (kind == 3) lamp += led_glow(p, f, 0.03) * 0.35;
    }
    if (kind == 1 && f.room.z < 0.5) {
        float3 k = f.key[int(m.layer)].rgb;
        float north = saturate(1.0 - v.uv.y);
        float print = smoothstep(0.6, 1.0, glow);
        lamp += mix(k * base * glow * mix(0.9, 2.1, north) * mix(0.6, 1.25, l.front), k * 1.5 + dot(k, float3(0.12)), print);
    }
    if (kind == 4) { float3 k = f.led[int(m.layer)].rgb; lamp += k * 3; c *= 1 - saturate(k.r); }

    float over = f.focus.x;
    if (kind == 3 && f.room.z < 0.5) {
        // A ring on the plate round a touch mark: yellow when it's being edited, thin when the pointer is on it.
        float2 at = p.xz - float2(over == 19 ? 2.8575 : -2.8575, 2.8575);
        float w = fwidth(length(at));
        float d = abs(length(at) - 0.82);
        if (f.focus.y == 14) { float q = abs(length(p.xz - float2(-2.8575, 2.8575)) - 0.82); c = mix(c, float3(1, 0.578, 0) * max(light, 0.5), smoothstep(0.045 + w, 0.045, q)); }
        else if (over == 14 || over == 19) c = mix(c, float3(0.02), smoothstep(0.018 + w, 0.018, d) * 0.8);
    }
    c = shoulder(c + lamp);
    c += (hash(v.at.xy) - 0.5) / 255 * sqrt(max(c, 0.003)) * 2;
    // Through the clear part shows what's behind the picture, in the shade of the pad.
    return float4(c, 1 - clear);
}

// How much light reaches the desk, as a picture of the desk from above. It only changes when something moves, not with the camera.
constant float NEAR_BY = 8;
vertex V open_vs(uint i [[vertex_id]], constant Frame &f [[buffer(3)]]) {
    float2 q = float2(i & 1, i >> 1) * 2 - 1, half_size = (f.room.z > 0.5 ? BAG : float2(5.48)) + NEAR_BY;
    return { float4(q.x, -q.y, 0, 1), float3(q.x * half_size.x, f.room.y, q.y * half_size.y), float3(0, 1, 0), q };
}
fragment float open_fs(V v [[stage_in]], constant Frame &f [[buffer(3)]], constant Ray *rays [[buffer(2)]], depth2d_array<float> maps [[texture(0)]]) {
    constexpr sampler s(filter::linear, address::clamp_to_border, border_color::opaque_white, compare_func::less_equal);
    float d = max(round_box(v.w.xz, f.room.z > 0.5 ? BAG : float2(5.48), 1.38), 0.0), blur = 0.05 + 0.35 * saturate(d * 0.4), a = 0;
    for (int i = 0; i < RAYS; i++) for (int k = 0; k < 4; k++) {
        float2 j = STEP[(i + k * 3) % STEPS] * blur; float4 p = float4(v.w.x + j.x, v.w.y, v.w.z + j.y, 1);
        a += 0.25 * rays[i].dir.w * rays[i].dir.y * maps.sample_compare(s, float2(dot(rays[i].x, p), dot(rays[i].y, p)), i, dot(rays[i].z, p) - 0.0005);
    }
    return a;
}

fragment float4 desk_fs(V v [[stage_in]], constant Frame &f [[buffer(3)]], texture2d<float> open [[texture(3)]]) {
    constexpr sampler s(filter::linear, address::clamp_to_edge);
    float3 at = (f.to_pad * float4(v.w, 1)).xyz;
    float d = max(round_box(at.xz, f.room.z > 0.5 ? BAG : float2(5.48), 1.38), 0.0), near_by = smoothstep(NEAR_BY, 1.0, d);
    float a = open.sample(s, 0.5 + 0.5 * v.w.xz / ((f.room.z > 0.5 ? BAG : float2(5.48)) + NEAR_BY)).r;
    float fade = smoothstep(1.0, 0.7, length(v.uv));
    // The bag's picture lies right under the pad's, so both end evenly there.
    float to_edge = f.focus.w > 0.5 ? smoothstep(0.0, 0.25, (f.room.z > 0.5 ? v.at.y : f.focus.z - v.at.y) / f.focus.z) : 1.0;
    float shade = (1 - a) * near_by * to_edge * mix(0.74, 0.5, f.room.x);
    float3 lamp = 0;
    if (f.room.w > 0 && f.room.z < 0.5) {
        lamp = edge_color(at, f, 2.5) * (0.36 * exp(-d * 0.95) + 0.05 * exp(-d * 0.38)) * fade * mix(0.5, 1.0, saturate(2 * f.room.x - 1));
        lamp = max(lamp + (hash(v.at.xy) - 0.5) / 255 * sqrt(max(lamp, 0.0)) * 2, 0.0);
    }
    // Blood leaves out pixels with no alpha at all, even when they glow.
    // A little of the room's light reaches the desk, so in the dark there's something for the shadow to fall on.
    float reach = saturate(1 - d / 13); lamp += float3(0.030, 0.030, 0.033) * a * reach * reach * near_by * smoothstep(0.0, 0.2, f.room.x) * smoothstep(1.0, 0.6, f.room.x);
    lamp = mix(float3(0.006) * smoothstep(0.0, 0.2, f.room.x), lamp, to_edge);
    float most = saturate(max3(lamp.r, lamp.g, lamp.b));
    return float4(lamp, max(shade * (1 - most) + most, min(most * 8, 0.012)));
}
