// The part of Apple's <simd/simd.h> that the shared 3D code uses, for Windows. Same names, same layout in memory.
#pragma once
#include <float.h>
#include <math.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

typedef __attribute__((ext_vector_type(2))) float simd_float2;
typedef __attribute__((ext_vector_type(3))) float simd_float3;
typedef __attribute__((ext_vector_type(4))) float simd_float4;
typedef struct { simd_float4 columns[4]; } simd_float4x4;
typedef struct { simd_float4 vector; } simd_quatf; // x y z w

#define KT_SIMD static inline __attribute__((overloadable, unused))

KT_SIMD simd_float4 simd_make_float4(simd_float3 v, float w) { return (simd_float4){v.x, v.y, v.z, w}; }
KT_SIMD simd_float4 simd_make_float4(float x, float y, float z, float w) { return (simd_float4){x, y, z, w}; }

KT_SIMD float simd_dot(simd_float3 a, simd_float3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
KT_SIMD float simd_dot(simd_float4 a, simd_float4 b) { return a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w; }
KT_SIMD simd_float3 simd_cross(simd_float3 a, simd_float3 b) { return a.yzx * b.zxy - a.zxy * b.yzx; }
KT_SIMD float simd_length(simd_float3 a) { return sqrtf(simd_dot(a, a)); }
KT_SIMD simd_float3 simd_normalize(simd_float3 a) { return a / simd_length(a); }
KT_SIMD simd_float3 simd_min(simd_float3 a, simd_float3 b) { return (simd_float3){fminf(a.x, b.x), fminf(a.y, b.y), fminf(a.z, b.z)}; }
KT_SIMD simd_float3 simd_max(simd_float3 a, simd_float3 b) { return (simd_float3){fmaxf(a.x, b.x), fmaxf(a.y, b.y), fmaxf(a.z, b.z)}; }
KT_SIMD simd_float3 simd_clamp(simd_float3 a, float lo, float hi) { return simd_min(simd_max(a, (simd_float3)(lo)), (simd_float3)(hi)); }
KT_SIMD simd_float3 simd_abs(simd_float3 a) { return (simd_float3){fabsf(a.x), fabsf(a.y), fabsf(a.z)}; }
KT_SIMD simd_float3 simd_fract(simd_float3 a) { return (simd_float3){a.x - floorf(a.x), a.y - floorf(a.y), a.z - floorf(a.z)}; }
KT_SIMD float simd_reduce_min(simd_float3 a) { return fminf(a.x, fminf(a.y, a.z)); }
KT_SIMD float simd_reduce_max(simd_float3 a) { return fmaxf(a.x, fmaxf(a.y, a.z)); }

KT_SIMD simd_float4 simd_mul(simd_float4x4 m, simd_float4 v) { return m.columns[0] * v.x + m.columns[1] * v.y + m.columns[2] * v.z + m.columns[3] * v.w; }
KT_SIMD simd_float4x4 simd_mul(simd_float4x4 a, simd_float4x4 b) {
    simd_float4x4 r;
    for (int i = 0; i < 4; i++) r.columns[i] = simd_mul(a, b.columns[i]);
    return r;
}
static const simd_float4x4 matrix_identity_float4x4 = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
/// Gauss-Jordan on the matrix beside the identity.
KT_SIMD simd_float4x4 simd_inverse(simd_float4x4 m) {
    float a[4][8];
    for (int r = 0; r < 4; r++) for (int c = 0; c < 4; c++) { a[r][c] = m.columns[c][r]; a[r][c + 4] = r == c; }
    for (int i = 0; i < 4; i++) {
        int best = i;
        for (int r = i + 1; r < 4; r++) if (fabsf(a[r][i]) > fabsf(a[best][i])) best = r;
        for (int c = 0; c < 8; c++) { const float t = a[i][c]; a[i][c] = a[best][c]; a[best][c] = t; }
        const float d = a[i][i];
        for (int c = 0; c < 8; c++) a[i][c] /= d;
        for (int r = 0; r < 4; r++) if (r != i) { const float f = a[r][i]; for (int c = 0; c < 8; c++) a[r][c] -= f * a[i][c]; }
    }
    for (int r = 0; r < 4; r++) for (int c = 0; c < 4; c++) m.columns[c][r] = a[r][c + 4];
    return m;
}

KT_SIMD simd_quatf simd_quaternion(float x, float y, float z, float w) { return (simd_quatf){{x, y, z, w}}; }
KT_SIMD simd_quatf simd_quaternion(float angle, simd_float3 axis) { return (simd_quatf){simd_make_float4(axis * sinf(angle / 2), cosf(angle / 2))}; }
KT_SIMD simd_quatf simd_slerp(simd_quatf a, simd_quatf b, float t) {
    float d = simd_dot(a.vector, b.vector);
    if (d < 0) { b.vector = -b.vector; d = -d; }
    simd_float4 v;
    if (d > 0.9995f) v = a.vector + (b.vector - a.vector) * t;
    else { const float o = acosf(d); v = (a.vector * sinf((1 - t) * o) + b.vector * sinf(t * o)) / sinf(o); }
    return (simd_quatf){v / sqrtf(simd_dot(v, v))};
}
KT_SIMD simd_float4x4 simd_matrix4x4(simd_quatf q) {
    const float x = q.vector.x, y = q.vector.y, z = q.vector.z, w = q.vector.w;
    return (simd_float4x4){{{1 - 2 * (y * y + z * z), 2 * (x * y + z * w), 2 * (x * z - y * w), 0}, {2 * (x * y - z * w), 1 - 2 * (x * x + z * z), 2 * (y * z + x * w), 0},
                            {2 * (x * z + y * w), 2 * (y * z - x * w), 1 - 2 * (x * x + y * y), 0}, {0, 0, 0, 1}}};
}
