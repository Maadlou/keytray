// How the pad, the bag and the desk are lit on Windows. The same as scene.metal, line for line where the languages allow:
// change both. Compiled by native/win/scene.c when the app starts.

static const int RAYS = 32;
static const float2 BAG = float2(10.04, 5.8);  // half as wide and deep as the bag

struct Vert { float3 p : P; float3 n : N; float2 uv : U; };
struct Ray { float4 x, y, z, dir; };  // rows from world to shadow map; direction, strength
struct V { float4 at : SV_Position; float3 w : W; float3 n : N; float2 uv : U; };
struct S { float4 at : SV_Position; uint layer : SV_RenderTargetArrayIndex; };
struct G { float4 at : SV_Position; uint layer : LAYER; };

cbuffer Where : register(b1) { float4x4 m_world; };
cbuffer Rays : register(b2) { Ray rays[32]; };
cbuffer FrameData : register(b3) {
    float4x4 f_vp;
    float4x4 f_to_pad;     // world to the plate's own frame
    float4 f_eye;          // where the camera is
    float4 f_room;         // darkness, height of the desk, bag instead of pad, how lit the edge is
    float4 f_focus;        // slot under the pointer, slot selected, height of the picture, whether the pad and the bag share a desk
    float4 f_edge[8], f_edge_at[8];
    float4 f_key[12], f_key_at[12];
    float4 f_led[3], f_led_at[3];
};
cbuffer PartData : register(b4) { float4 m_color; float4 m_emit; float m_metal, m_rough, m_kind, m_layer; };  // kinds are in scene_core.h

Texture2DArray<float> maps : register(t0);
Texture2D art : register(t1);
Texture2DArray caps : register(t2);
Texture2D<float> open_sky : register(t3);
SamplerComparisonState shade_s : register(s0);
SamplerState tri_s : register(s1);
SamplerState edge_s : register(s2);
SamplerState soft_s : register(s3);

G shade_vs(Vert v, uint k : SV_InstanceID) {
    float4 w = mul(m_world, float4(v.p, 1));
    G o;
    o.at = float4(dot(rays[k].x, w) * 2 - 1, 1 - dot(rays[k].y, w) * 2, dot(rays[k].z, w), 1);
    o.layer = k;
    return o;
}
// Not every graphics card can pick the shadow map in the step before this.
[maxvertexcount(3)] void shade_gs(triangle G t[3], inout TriangleStream<S> o) {
    for (int i = 0; i < 3; i++) { S s; s.at = t[i].at; s.layer = t[i].layer; o.Append(s); }
}
V part_vs(Vert v) {
    float4 w = mul(m_world, float4(v.p, 1));
    V o;
    o.at = mul(f_vp, w); o.w = w.xyz; o.n = mul(m_world, float4(v.n, 0)).xyz; o.uv = v.uv;
    return o;
}
V desk_vs(uint i : SV_VertexID) {
    float2 q = float2(i & 1, i >> 1) * 2 - 1;
    V o;
    o.w = float3(q.x * 24, f_room.y, q.y * 24); o.at = mul(f_vp, float4(o.w, 1)); o.n = float3(0, 1, 0); o.uv = q;
    return o;
}

float hash(float2 p) { return frac(52.9829189 * frac(dot(p, float2(0.06711056, 0.00583715)))); }
// Little steps around a point, turned differently for every pixel, to blur the edges between shadows. Lights take turns.
static const int STEPS = 8;
static const float2 STEP[8] = {{0.2500, 0.0000}, {-0.3193, 0.2925}, {0.0489, -0.5569}, {0.4024, 0.5249}, {-0.7385, -0.1306}, {0.6996, -0.4450}, {-0.2340, 0.8705}, {-0.4463, -0.8593}};
float round_box(float2 p, float2 half_size, float r) { float2 q = abs(p) - half_size + r; return length(max(q, 0)) + min(max(q.x, q.y), 0.0) - r; }
float max3(float3 v) { return max(v.x, max(v.y, v.z)); }

// What a shiny surface sees in direction d: a ceiling, a big soft box behind and to the left, a strip on the right.
float3 studio(float3 d, float rough) {
    float soft = 0.05 + rough * 0.7;
    float up = smoothstep(-0.25 - rough * 0.5, 0.9, d.y);
    float3 c = lerp(float3(0.30, 0.30, 0.30), float3(0.92, 0.93, 0.95), up);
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
float3 shoulder(float3 c) { return c < 0.82 ? c : 0.82 + 0.18 * (1 - exp((0.82 - c) / 0.18)); }

// Diffuse light, light reaching the back of a thin shell, and how open the mirror direction is.
struct Lit { float front, through, open; };
// `skip` 2 asks only every other light, enough for what blurs light inside itself.
Lit gather(float3 w, float3 n, float3 r, float wrap, float blur, int skip, float4 at) {
    float3 u = normalize(cross(n, abs(n.y) < 0.9 ? float3(0, 1, 0) : float3(1, 0, 0))), q = cross(n, u);
    float turn = hash(at.xy) * 6.2832, tc = cos(turn) * blur, ts = sin(turn) * blur;
    float a = 0, b = 0, o = 0, t = 1e-3;
    [loop] for (int i = 0; i < RAYS; i += skip) {
        float2 e = STEP[(i / (uint)skip) % 8u], j = float2(tc * e.x - ts * e.y, ts * e.x + tc * e.y);
        float4 p = float4(w + n * 0.03 + u * j.x + q * j.y, 1), l = rays[i].dir;
        float nl = dot(n, l.xyz), seen = maps.SampleCmpLevelZero(shade_s, float3(dot(rays[i].x, p), dot(rays[i].y, p), i), dot(rays[i].z, p) - 0.0015);
        a += l.w * seen * max((nl + wrap) / (1 + wrap), 0.0);
        b += l.w * (0.25 + 0.75 * saturate(-nl)) * lerp(0.55, 1.0, seen);
        float g = saturate(dot(r, l.xyz)); g = g * g * g; g = g * g + 0.02;
        o += g * seen; t += g;
    }
    Lit z; z.front = a * skip; z.through = b * skip; z.open = o / t;
    return z;
}

// Light from the edge LEDs at a point in the plate's frame: their colours mixed by how near they are.
float3 edge_color(float3 p, float spread) {
    float3 c = 0; float t = 0;
    for (int i = 0; i < 8; i++) { float3 d = p - f_edge_at[i].xyz; float w = 1 / (dot(d, d) + spread); w *= w; c += f_edge[i].rgb * w; t += w; }
    return c / t;
}
float3 key_glow(float3 p) {
    float3 c = 0;
    for (int i = 0; i < 12; i++) {
        float2 d = p.xz - f_key_at[i].xz;
        c = max(c, f_key[i].rgb * exp(-max(round_box(d, 0.72, 0.3), 0.0) * 3.4) * exp(-max(p.y, 0.0) * 1.6));
    }
    return c;
}
float3 led_glow(float3 p, float r) {
    float3 c = 0;
    for (int i = 0; i < 3; i++) { float3 d = p - f_led_at[i].xyz; c += f_led[i].rgb * r / (r + dot(d, d)); }
    return c;
}

// What the eye meets on its way through the frosted acrylic from p: the colour of the edge LEDs in the haze, how much
// of the circuit board, and how much comes through clear.
struct Ice { float3 glow; float board, clear_part; };
Ice look_in(float3 p, float3 eye, float3 n) {
    float3 way = refract(eye, n, 0.67); way = abs(way) < 1e-4 ? 1e-4 : way;
    float3 far = (sign(way) * float3(5.48, 0.475, 5.48) - (p + float3(0, 0.51, 0))) / way;
    float deep = clamp(min(far.x, min(far.y, far.z)), 0.0, 4.0);
    // Rounded corners are thinner than the box around them.
    deep *= smoothstep(0.35, -0.25, round_box((p + way * deep).xz, 5.48, 1.38));
    float board = 0;
    for (int i = 1; i <= 4; i++) { float3 k = p + way * (deep * 0.25 * i); board = max(board, smoothstep(0.55, -0.35, round_box(k.xz, 4.6, 0.6)) * exp(-deep * 0.25 * i * 0.3)); }
    float3 glow = 0;
    for (int j = 0; j < 8; j++) {
        // A lamp in fog: its light along the whole way, brightest where the way comes closest to it.
        float3 d = f_edge_at[j].xyz - p; float t = dot(d, way), h = sqrt(max(dot(d, d) - t * t, 0.0) + 0.22);
        glow += f_edge[j].rgb * (atan((deep - t) / h) + atan(t / h)) / h * exp(-clamp(t, 0.0, deep) * 0.7);
    }
    Ice z; z.glow = glow * 0.24 + edge_color(p, 1.0) * 0.34; z.board = board; z.clear_part = exp(-deep * 1.15);
    return z;
}

float4 part_fs(V v, bool front : SV_IsFrontFace) : SV_Target {
    int kind = int(m_kind);
    float3 n = normalize(v.n) * (front ? 1 : -1), e = normalize(f_eye.xyz - v.w), r = reflect(-e, n);
    float3 p = mul(f_to_pad, float4(v.w, 1)).xyz;
    float dark = f_room.x, level = exp2(-3.55 * dark);
    float3 base = m_color.rgb; float glow = 0, rough = m_rough, metal = m_metal;
    // Asked for before any branch, which is where the size of a pixel is known.
    float4 cap = caps.SampleBias(edge_s, float3(v.uv, m_layer), -0.5); float3 drawn = art.Sample(tri_s, v.uv).rgb;
    float over = f_focus.x;
    float2 mark = p.xz - float2(over == 19 ? 2.8575 : -2.8575, 2.8575); float fine = fwidth(length(mark));
    // In a dim room caps get a bit more, so their names stay easy to read.
    if (kind == 1) level *= 1 + 1.3 * dark * (1 - dark);
    if (kind == 1) { base = cap.rgb; glow = cap.a; }
    else base *= drawn;
    if (kind == 3) { metal = 0; base *= 1.36; }
    bool frost = kind == 2;
    Lit l = gather(v.w, n, r, frost ? 0.5 : 0.0, kind == 3 ? 0.07 : 0.035, frost ? 2 : 1, v.at);
    if (kind == 3) {
        // Between caps hardly any of the lights get in, and which ones would show as grain. It's about this dark there.
        float gap = 9;
        for (int i = 0; i < 12; i++) gap = min(gap, round_box(p.xz - f_key_at[i].xz, 0.86, 0.3));
        l.front = lerp(l.front, 0.24 + 0.5 * saturate(gap * 2), 0.8 * smoothstep(0.45, 0.1, gap));
    }
    float bounce = max(0.5 - 0.5 * n.y, 0.0) * 0.42;
    // Light bounces between pale things, so white corners stay lighter than black ones.
    float open = min(l.front, 1.0), pale = dot(base, float3(0.33, 0.33, 0.33));
    float light = (max(l.front, open * (1 + (1 - open) * (0.2 + 1.0 * pale))) + bounce * lerp(0.45, 1.0, l.open)) * level;
    float nv = saturate(dot(n, e));
    float3 f0 = lerp(float3(0.04, 0.04, 0.04), base, metal);
    float2 ab = env_brdf(nv, rough);
    float3 shine = studio(r, rough) * (f0 * ab.x + ab.y) * lerp(0.25, 1.0, l.open) * level;
    float3 c = base * (1 - metal) * light + shine * (kind == 1 ? 0.32 : 1.0);
    float3 lamp = m_emit.rgb;

    float clear_part = 0;
    if (frost) {
        Ice i = look_in(p, normalize(mul(f_to_pad, float4(-e, 0)).xyz), normalize(mul(f_to_pad, float4(n, 0)).xyz));
        float under = saturate(-n.y);
        i.board *= lerp(0.45, 1.0, saturate(n.y));
        // Milk: pale where light gets in all round, darker the more board is behind it.
        float3 milk = float3(0.69, 0.70, 0.715) * lerp(0.8, 1.1, base.g);
        clear_part = i.clear_part * 0.95 * (1 - 0.6 * i.board);
        c = milk * (1 - clear_part) * (light * 0.62 + l.through * level * 0.42) * lerp(1.0, 0.45, i.board);
        c += shine * 0.75 + pow(max(1 - nv, 0), 3.0) * 0.16 * level * (1 - under);
        // Where a lamp shines, its colour takes the place of the white of the room, and even full white leaves some shape.
        float most = max3(i.glow), by = saturate(2 * most);
        c *= 1 - by * (0.35 + 0.35 * (1 - i.glow / max(most, 1e-4)));
        i.glow /= 1 + 0.75 * most * (1 - 0.6 * dark);
        lamp += i.glow * (1 + 0.5 * dark);
    }
    if (kind == 3) lamp += base * edge_color(p, 1.2) * 0.25 * exp(round_box(p.xz, 4.59, 0.6) * 2.2);
    if (f_room.z < 0.5 && !frost && kind != 4) {
        lamp += base * (key_glow(p) * (kind == 3 ? 1.5 : 0.8) + led_glow(p, 0.10) * 1.4);
        if (kind == 3) lamp += led_glow(p, 0.03) * 0.35;
    }
    if (kind == 1 && f_room.z < 0.5) {
        float3 k = f_key[int(m_layer)].rgb;
        float north = saturate(1.0 - v.uv.y);
        float print = smoothstep(0.6, 1.0, glow);
        lamp += lerp(k * base * glow * lerp(0.9, 2.1, north) * lerp(0.6, 1.25, l.front), k * 1.5 + dot(k, float3(0.12, 0.12, 0.12)), print);
    }
    if (kind == 4) { float3 k = f_led[int(m_layer)].rgb; lamp += k * 3; c *= 1 - saturate(k.r); }

    if (kind == 3 && f_room.z < 0.5) {
        // A ring on the plate round a touch mark: yellow when it's being edited, thin when the pointer is on it.
        float d = abs(length(mark) - 0.82);
        if (f_focus.y == 14) { float q = abs(length(p.xz - float2(-2.8575, 2.8575)) - 0.82); c = lerp(c, float3(1, 0.578, 0) * max(light, 0.5), smoothstep(0.045 + fine, 0.045, q)); }
        else if (over == 14 || over == 19) c = lerp(c, float3(0.02, 0.02, 0.02), smoothstep(0.018 + fine, 0.018, d) * 0.8);
    }
    c = shoulder(c + lamp);
    c += (hash(v.at.xy) - 0.5) / 255 * sqrt(max(c, 0.003)) * 2;
    // Through the clear part shows what's behind the picture, in the shade of the pad.
    return float4(c, 1 - clear_part);
}

// How much light reaches the desk, as a picture of the desk from above. It only changes when something moves, not with the camera.
static const float NEAR_BY = 8;
float2 half_of() { return f_room.z > 0.5 ? BAG : float2(5.48, 5.48); }
V open_vs(uint i : SV_VertexID) {
    float2 q = float2(i & 1, i >> 1) * 2 - 1, half_size = half_of() + NEAR_BY;
    V o;
    o.at = float4(q.x, -q.y, 0, 1); o.w = float3(q.x * half_size.x, f_room.y, q.y * half_size.y); o.n = float3(0, 1, 0); o.uv = q;
    return o;
}
float open_fs(V v) : SV_Target {
    float d = max(round_box(v.w.xz, half_of(), 1.38), 0.0), blur = 0.05 + 0.35 * saturate(d * 0.4), a = 0;
    [loop] for (uint i = 0; i < 32; i++) [loop] for (uint k = 0; k < 4; k++) {
        float2 j = STEP[(i + k * 3) % 8] * blur; float4 p = float4(v.w.x + j.x, v.w.y, v.w.z + j.y, 1);
        a += 0.25 * rays[i].dir.w * rays[i].dir.y * maps.SampleCmpLevelZero(shade_s, float3(dot(rays[i].x, p), dot(rays[i].y, p), i), dot(rays[i].z, p) - 0.0005);
    }
    return a;
}

float4 desk_fs(V v) : SV_Target {
    float3 at = mul(f_to_pad, float4(v.w, 1)).xyz;
    float d = max(round_box(at.xz, half_of(), 1.38), 0.0), near_by = smoothstep(NEAR_BY, 1.0, d);
    float a = open_sky.Sample(soft_s, 0.5 + 0.5 * v.w.xz / (half_of() + NEAR_BY));
    float fade = smoothstep(1.0, 0.7, length(v.uv));
    // The bag's picture lies right under the pad's, so both end evenly there.
    float to_edge = f_focus.w > 0.5 ? smoothstep(0.0, 0.25, (f_room.z > 0.5 ? v.at.y : f_focus.z - v.at.y) / f_focus.z) : 1.0;
    float shade = (1 - a) * near_by * to_edge * lerp(0.74, 0.5, f_room.x);
    float3 lamp = 0;
    if (f_room.w > 0 && f_room.z < 0.5) {
        lamp = edge_color(at, 2.5) * (0.36 * exp(-d * 0.95) + 0.05 * exp(-d * 0.38)) * fade * lerp(0.5, 1.0, saturate(2 * f_room.x - 1));
        lamp = max(lamp + (hash(v.at.xy) - 0.5) / 255 * sqrt(max(lamp, 0.0)) * 2, 0.0);
    }
    // Blood leaves out pixels with no alpha at all, even when they glow.
    // A little of the room's light reaches the desk, so in the dark there's something for the shadow to fall on.
    float reach = saturate(1 - d / 13); lamp += float3(0.030, 0.030, 0.033) * a * reach * reach * near_by * smoothstep(0.0, 0.2, f_room.x) * smoothstep(1.0, 0.6, f_room.x);
    lamp = lerp(float3(0.006, 0.006, 0.006) * smoothstep(0.0, 0.2, f_room.x), lamp, to_edge);
    float most = saturate(max3(lamp));
    return float4(lamp, max(shade * (1 - most) + most, min(most * 8, 0.012)));
}

// Blood takes pictures on Windows with their colour not yet multiplied by alpha.
Texture2D drawn_picture : register(t0);
float4 last_vs(uint i : SV_VertexID) : SV_Position { return float4(float2(i & 1, i >> 1) * 4 - 1, 0, 1); }
float4 last_fs(float4 at : SV_Position) : SV_Target {
    float4 c = drawn_picture.Load(int3(at.xy, 0));
    return float4(saturate(c.rgb / max(c.a, 1e-4)), c.a);
}
