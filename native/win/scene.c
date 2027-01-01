// The 3D pad and bag of caps on Windows: loads the models, paints the caps and draws with Direct3D 11. Blood draws with
// its own Direct3D 12 and takes pictures as plain pixels, so each one is read back; kt_scene_pixels hands it over.
#include "win.h"
#include <initguid.h>
#include <d3d11.h>
#include <d3dcompiler.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <stdio.h>
#include <stdlib.h>
#include <wchar.h>
#include <wincodec.h>
#undef near // Windows still has words from 1985
#undef far
#undef small
#define KT_MODEL_GPU ID3D11Buffer *vb, *ib; ID3D11ShaderResourceView *image[40], *maps, *open, *face; ID3D11Texture2D *face_t; ID3D11DepthStencilView *maps_d; ID3D11RenderTargetView *open_r;
#include "../scene_core.h"

static ID3D11Device *dev;
static ID3D11DeviceContext *gpu;
static ID3D11VertexShader *shade_vs, *part_vs, *desk_vs, *open_vs, *last_vs;
static ID3D11GeometryShader *shade_gs;
static ID3D11PixelShader *part_fs, *desk_fs, *open_fs, *last_fs;
static ID3D11InputLayout *layout;
static ID3D11DepthStencilState *depth_on, *depth_off, *depth_none;
static ID3D11RasterizerState *solid, *both_sides;
static ID3D11SamplerState *samplers[4];
static ID3D11Buffer *where_b, *rays_b, *frame_b, *part_b;
static struct { UINT w, h; ID3D11Texture2D *flat, *last, *back; ID3D11Texture2D *ms, *ms_depth; ID3D11RenderTargetView *ms_r, *last_r; ID3D11DepthStencilView *ms_d; ID3D11ShaderResourceView *flat_s; } out[2];
static int shown_last = -1;
static wchar_t assets[MAX_PATH * 2];
static char *looks[2][45], *knob_look; // what every cap looks like now, to paint them again on a new graphics card
static struct { char name[40]; wchar_t ch; } *icon; static size_t icons;

#define DROP(p) do { if (p) { IUnknown_Release((IUnknown *)(p)); (p) = NULL; } } while (0)

// A little JSON, for the models

typedef struct json { char kind; double n; const char *s; size_t len; struct json *kid, *next; } json; // kind: { [ " n t; a member's name is in s
typedef struct { const char *p, *end; json *pool; size_t used, room; } reader;
static void blank(reader *r) { while (r->p < r->end && strchr(" \t\r\n,:", *r->p)) r->p++; }
static json *read_json(reader *r) {
    blank(r);
    if (r->p >= r->end || r->used == r->room) return NULL;
    json *j = &r->pool[r->used++];
    const char c = *r->p;
    if (c == '{' || c == '[') {
        json **at = &j->kid;
        j->kind = c; r->p++;
        for (blank(r); r->p < r->end && *r->p != '}' && *r->p != ']'; blank(r)) {
            const char *name = NULL; size_t n = 0;
            if (c == '{') { name = ++r->p; while (r->p < r->end && *r->p != '"') r->p++; n = (size_t)(r->p++ - name); }
            json *k = read_json(r);
            if (!k) return NULL;
            if (name && k->kind != '"') { k->s = name; k->len = n; }
            else if (name) { // a text needs its own place for its name
                if (r->used == r->room) return NULL;
                json *w = &r->pool[r->used++]; *w = (json){.kind = '=', .s = name, .len = n, .kid = k}; k = w;
            }
            *at = k; at = &k->next; j->n++;
        }
        r->p++;
    } else if (c == '"') { j->kind = c; j->s = ++r->p; while (r->p < r->end && *r->p != '"') r->p += *r->p == '\\' ? 2 : 1; j->len = (size_t)(r->p++ - j->s); }
    else { char *e; j->kind = 'n'; j->n = strtod(r->p, &e); if (e == r->p) { while (r->p < r->end && *r->p >= 'a' && *r->p <= 'z') r->p++; } else r->p = e; }
    return j;
}
static const json *get(const json *j, const char *name) {
    for (const json *k = j ? j->kid : NULL; k; k = k->next) if (k->len == strlen(name) && !memcmp(k->s, name, k->len)) return k->kind == '=' ? k->kid : k;
    return NULL;
}
static const json *nth(const json *j, int i) { const json *k = j ? j->kid : NULL; while (k && i-- > 0) k = k->next; return k; }
static int whole(const json *j) { return j ? (int)j->n : 0; }
static float num(const json *d, const char *k, float other) { const json *v = get(d, k); return v ? (float)v->n : other; }
static simd_float3 vec3(const json *a, simd_float3 other) { return a ? (simd_float3){(float)nth(a, 0)->n, (float)nth(a, 1)->n, (float)nth(a, 2)->n} : other; }
static void text_of(const json *j, char *out, size_t cap) { const size_t n = j ? min(j->len, cap - 1) : 0; if (n) memcpy(out, j->s, n); out[n] = 0; }

// Models

static uint8_t *file_at(const wchar_t *name, size_t *n) {
    wchar_t path[MAX_PATH * 3];
    swprintf(path, ARRAYSIZE(path), L"%ls/%ls", assets, name);
    const HANDLE h = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    LARGE_INTEGER size = {0};
    DWORD got = 0;
    if (h == INVALID_HANDLE_VALUE) return NULL;
    uint8_t *b = GetFileSizeEx(h, &size) && size.QuadPart < 1 << 28 ? malloc((size_t)size.QuadPart + 1) : NULL;
    if (b && (!ReadFile(h, b, (DWORD)size.QuadPart, &got, NULL) || got != (DWORD)size.QuadPart)) { free(b); b = NULL; }
    CloseHandle(h);
    if (b) b[got] = 0;
    *n = got;
    return b;
}
static ID3D11Buffer *buffer(const void *data, size_t n, UINT use) {
    ID3D11Buffer *b = NULL;
    const bool often = use == D3D11_BIND_CONSTANT_BUFFER;
    const D3D11_BUFFER_DESC d = {.ByteWidth = (UINT)n, .Usage = often ? D3D11_USAGE_DYNAMIC : D3D11_USAGE_IMMUTABLE, .BindFlags = use, .CPUAccessFlags = often ? D3D11_CPU_ACCESS_WRITE : 0};
    ID3D11Device_CreateBuffer(dev, &d, data ? &(D3D11_SUBRESOURCE_DATA){.pSysMem = data} : NULL, &b);
    return b;
}
static void fill(ID3D11Buffer *b, const void *data, size_t n) {
    D3D11_MAPPED_SUBRESOURCE m;
    if (FAILED(ID3D11DeviceContext_Map(gpu, (ID3D11Resource *)b, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) return;
    memcpy(m.pData, data, n);
    ID3D11DeviceContext_Unmap(gpu, (ID3D11Resource *)b, 0);
}
static ID3D11Texture2D *texture(UINT w, UINT h, UINT layers, UINT mips, DXGI_FORMAT f, UINT use, UINT samples) {
    ID3D11Texture2D *t = NULL;
    const D3D11_TEXTURE2D_DESC d = {.Width = w, .Height = h, .MipLevels = mips, .ArraySize = layers, .Format = f, .SampleDesc = {samples, 0}, .BindFlags = use, .MiscFlags = mips ? 0 : D3D11_RESOURCE_MISC_GENERATE_MIPS};
    ID3D11Device_CreateTexture2D(dev, &d, NULL, &t);
    return t;
}
static ID3D11ShaderResourceView *view_of(ID3D11Texture2D *t, const D3D11_SHADER_RESOURCE_VIEW_DESC *d) {
    ID3D11ShaderResourceView *v = NULL;
    if (t) ID3D11Device_CreateShaderResourceView(dev, (ID3D11Resource *)t, d, &v);
    return v;
}
static ID3D11ShaderResourceView *picture(IWICImagingFactory *wic, const uint8_t *png, size_t n) {
    IWICStream *s = NULL; IWICBitmapDecoder *d = NULL; IWICBitmapFrameDecode *f = NULL; IWICFormatConverter *c = NULL;
    ID3D11ShaderResourceView *v = NULL;
    UINT w = 0, h = 0;
    if (SUCCEEDED(IWICImagingFactory_CreateStream(wic, &s)) && SUCCEEDED(IWICStream_InitializeFromMemory(s, (BYTE *)png, (DWORD)n))
        && SUCCEEDED(IWICImagingFactory_CreateDecoderFromStream(wic, (IStream *)s, NULL, WICDecodeMetadataCacheOnDemand, &d)) && SUCCEEDED(IWICBitmapDecoder_GetFrame(d, 0, &f))
        && SUCCEEDED(IWICImagingFactory_CreateFormatConverter(wic, &c)) && SUCCEEDED(IWICFormatConverter_Initialize(c, (IWICBitmapSource *)f, &GUID_WICPixelFormat32bppPRGBA, WICBitmapDitherTypeNone, NULL, 0, WICBitmapPaletteTypeCustom))
        && SUCCEEDED(IWICFormatConverter_GetSize(c, &w, &h))) {
        uint8_t *px = malloc((size_t)w * h * 4);
        if (px && SUCCEEDED(IWICFormatConverter_CopyPixels(c, NULL, w * 4, w * h * 4, px))) {
            ID3D11Texture2D *t = texture(w, h, 1, 0, DXGI_FORMAT_R8G8B8A8_UNORM_SRGB, D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET, 1);
            if (t) ID3D11DeviceContext_UpdateSubresource(gpu, (ID3D11Resource *)t, 0, NULL, px, w * 4, 0);
            if ((v = view_of(t, NULL))) ID3D11DeviceContext_GenerateMips(gpu, v);
            DROP(t);
        }
        free(px);
    }
    DROP(c); DROP(f); DROP(d); DROP(s);
    return v;
}

typedef struct { const json *acc, *views; const uint8_t *bin; } glb;
static const void *data(const glb *g, const json *i) {
    const json *a = nth(g->acc, whole(i));
    return g->bin + whole(get(nth(g->views, whole(get(a, "bufferView"))), "byteOffset")) + whole(get(a, "byteOffset"));
}
static uint32_t count(const glb *g, const json *i) { return (uint32_t)whole(get(nth(g->acc, whole(i)), "count")); }

static bool load_model(Model *m, const uint8_t *b, size_t size, IWICImagingFactory *wic) {
    if (size < 28) return false;
    const uint32_t n = *(const uint32_t *)(b + 12);
    if ((size_t)n + 28 > size) return false;
    reader r = {.p = (const char *)b + 20, .end = (const char *)b + 20 + n, .room = n / 2 + 16};
    json *pool = r.pool = calloc(r.room, sizeof *r.pool);
    const json *j = pool ? read_json(&r) : NULL;
    if (!j) { free(pool); return false; }
    const glb g = {get(j, "accessors"), get(j, "bufferViews"), b + 28 + n};
    const json *nodes = get(j, "nodes"), *meshes = get(j, "meshes"), *materials = get(j, "materials");
    #define EACH(x, list) const json *x = (list) ? (list)->kid : NULL; x; x = x->next
    for (EACH(x, nodes)) if (get(x, "mesh")) for (EACH(p, get(nth(meshes, whole(get(x, "mesh"))), "primitives"))) { m->nv += count(&g, get(get(p, "attributes"), "POSITION")); m->ni += count(&g, get(p, "indices")); }
    const uint32_t nv = m->nv, ni = m->ni;
    m->v = malloc(nv * sizeof(Vert)); m->ix = malloc(ni * 4); m->root = matrix_identity_float4x4; m->nv = m->ni = 0;
    if (!m->v || !m->ix) { free(pool); return false; }
    int k = 0;
    for (EACH(im, get(j, "images"))) if (k < 39) { const json *w = nth(g.views, whole(get(im, "bufferView"))); m->image[k++] = picture(wic, g.bin + whole(get(w, "byteOffset")), (size_t)whole(get(w, "byteLength"))); }
    for (EACH(x, nodes)) {
        if (m->nodes == ARRAYSIZE(m->node)) break;
        const simd_float3 at = vec3(get(x, "translation"), 0);
        const json *q = get(x, "rotation");
        const simd_quatf rot = q ? simd_quaternion((float)nth(q, 0)->n, (float)nth(q, 1)->n, (float)nth(q, 2)->n, (float)nth(q, 3)->n) : simd_quaternion(0.f, 0.f, 0.f, 1.f);
        Node *o = &m->node[m->nodes++];
        text_of(get(x, "name"), o->name, sizeof o->name);
        const char *name = o->name;
        o->at = o->to = o->down = at; o->turn = o->to_turn = rot; o->slot = -1;
        o->lo = INFINITY; o->hi = -INFINITY; o->first = m->ni; o->piece = m->pieces;
        int id = 0;
        if (sscanf(name, "cap-%d", &id) == 1) o->slot = id - 1;
        else if (sscanf(name, "slot-%d", &id) == 1) o->slot = 99 + id;
        else if (!strncmp(name, "roller", 6)) o->slot = 12;
        else if (!strcmp(name, "knob") || !strcmp(name, "encoder")) o->slot = 13;
        else if (!strncmp(name, "stem", 4) || !strncmp(name, "switch-housing", 14)) { const char *d = strrchr(name, '-'); o->slot = d && sscanf(d, "-%d", &id) == 1 ? id - 1 : 0; }
        o->shades = strcmp(name, "underplate") && strcmp(name, "leds") && strncmp(name, "stem", 4);
        if (!get(x, "mesh")) { if (!strcmp(name, "pad")) m->root = pose(at, rot); continue; }
        for (EACH(p, get(nth(meshes, whole(get(x, "mesh"))), "primitives"))) {
            const json *a = get(p, "attributes"), *mat = nth(materials, whole(get(p, "material"))), *pbr = get(mat, "pbrMetallicRoughness"), *tx = get(pbr, "baseColorTexture");
            const float *P = data(&g, get(a, "POSITION")), *N = data(&g, get(a, "NORMAL")), *U = data(&g, get(a, "TEXCOORD_0"));
            const uint16_t *X = data(&g, get(p, "indices"));
            const uint32_t c = count(&g, get(a, "POSITION")), ci = count(&g, get(p, "indices"));
            for (uint32_t i = 0; i < c; i++) {
                m->v[m->nv + i] = (Vert){{P[3 * i], P[3 * i + 1], P[3 * i + 2]}, {N[3 * i], N[3 * i + 1], N[3 * i + 2]}, {U[2 * i], U[2 * i + 1]}};
                const simd_float3 s = {P[3 * i], P[3 * i + 1], P[3 * i + 2]};
                o->lo = simd_min(o->lo, s); o->hi = simd_max(o->hi, s);
            }
            for (uint32_t i = 0; i < ci; i++) m->ix[m->ni + i] = m->nv + X[i];
            char mn[32];
            text_of(get(mat, "name"), mn, sizeof mn);
            Piece *e = &m->piece[m->pieces++];
            *e = (Piece){m->ni, ci, {simd_make_float4(vec3(get(pbr, "baseColorFactor"), 1), 1), simd_make_float4(vec3(get(mat, "emissiveFactor"), 0), 0), num(pbr, "metallicFactor", 1), num(pbr, "roughnessFactor", 1), PLAIN, 0},
                         tx ? whole(get(nth(get(j, "textures"), whole(get(tx, "index"))), "source")) : -1};
            if (!strcmp(mn, "cable") || !strcmp(mn, "cord")) e->part.color = (simd_float4){0.80f, 0.80f, 0.80f, 1};
            if (!strcmp(mn, "touch")) e->part.color = (simd_float4){0.70f, 0.70f, 0.70f, 1};
            if (!strncmp(mn, "cap-", 4) || !strncmp(mn, "slot-", 5)) { e->part.kind = CAP; e->part.layer = (float)(o->slot % 100); }
            else if (!strcmp(mn, "case")) e->part.kind = CASE;
            else if (!strcmp(mn, "plate")) e->part.kind = PLATE;
            else if (!strcmp(mn, "led-lit") || !strcmp(mn, "leds")) {
                const int two = !strcmp(mn, "leds");
                e->part.kind = LED; e->part.emit = 0; e->part.color = simd_make_float4(0.56f, 0.58f, 0.32f, 1);
                for (int h = 0; h < 1 + two; h++) {
                    simd_float3 s = 0;
                    const uint32_t w = c / (uint32_t)(1 + two);
                    for (uint32_t i = (uint32_t)h * w; i < (uint32_t)(h + 1) * w; i++) s += (simd_float3){P[3 * i], P[3 * i + 1], P[3 * i + 2]};
                    led_at[two + h] = s / (float)w;
                }
                e->part.layer = (float)two;
                if (two) { e->count = ci / 2; Piece half = *e; half.first += ci / 2; half.part.layer = 2; m->piece[m->pieces++] = half; }
            }
            m->nv += c; m->ni += ci; o->count += ci;
        }
        o->pieces = m->pieces - o->piece;
    }
    for (EACH(an, get(j, "animations"))) {
        char name[32];
        text_of(get(an, "name"), name, sizeof name);
        const bool down = !strncmp(name, "press-", 6) || !strncmp(name, "take-", 5);
        if (!strcmp(name, "all-off")) continue;
        for (EACH(c, get(an, "channels"))) {
            const json *o = get(nth(get(an, "samplers"), whole(get(c, "sampler"))), "output"), *to = get(c, "target");
            const float *f = data(&g, o);
            const uint32_t end = count(&g, o) - 1;
            const int at = whole(get(to, "node"));
            char path[16];
            text_of(get(to, "path"), path, sizeof path);
            if (at >= m->nodes) continue;
            Node *t = &m->node[at];
            if (!strcmp(path, "rotation")) t->to_turn = simd_quaternion(f[4 * end], f[4 * end + 1], f[4 * end + 2], f[4 * end + 3]);
            else { const simd_float3 p = {f[3 * end], f[3 * end + 1], f[3 * end + 2]}; if (down) t->down = p; else t->to = p; }
        }
    }
    free(pool);
    m->desk = INFINITY;
    for (int i = 0; i < m->nodes; i++) {
        const Node *o = &m->node[i];
        if (!o->count || !strcmp(o->name, "cable")) continue;
        const simd_float4x4 w = simd_mul(m->root, pose(o->at, o->turn));
        for (uint32_t t = o->first; t < o->first + o->count; t++) { const float *p = m->v[m->ix[t]].p; m->desk = fminf(m->desk, through(w, (simd_float3){p[0], p[1], p[2]}).y); }
    }
    m->vb = buffer(m->v, nv * sizeof(Vert), D3D11_BIND_VERTEX_BUFFER);
    m->ib = buffer(m->ix, ni * 4, D3D11_BIND_INDEX_BUFFER);
    return m->vb && m->ib;
}
static bool load(Model *m, const wchar_t *name, IWICImagingFactory *wic, UINT px, UINT caps) {
    size_t n = 0;
    uint8_t *b = file_at(name, &n);
    const bool ok = b && load_model(m, b, n, wic);
    free(b);
    if (!ok) return false;
    m->face_t = texture(px, px, caps, 0, DXGI_FORMAT_R8G8B8A8_UNORM_SRGB, D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET, 1);
    m->face = view_of(m->face_t, NULL);
    ID3D11Texture2D *white = texture(1, 1, 1, 1, DXGI_FORMAT_R8G8B8A8_UNORM, D3D11_BIND_SHADER_RESOURCE, 1), *maps = texture(SHADOW, SHADOW, RAYS, 1, DXGI_FORMAT_R16_TYPELESS, D3D11_BIND_DEPTH_STENCIL | D3D11_BIND_SHADER_RESOURCE, 1),
        *open = texture(DESK, DESK, 1, 1, DXGI_FORMAT_R16_FLOAT, D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE, 1);
    if (white) ID3D11DeviceContext_UpdateSubresource(gpu, (ID3D11Resource *)white, 0, NULL, ((const uint8_t[4]){255, 255, 255, 255}), 4, 0);
    m->image[39] = view_of(white, NULL);
    if (maps) {
        const D3D11_DEPTH_STENCIL_VIEW_DESC d = {.Format = DXGI_FORMAT_D16_UNORM, .ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2DARRAY, .Texture2DArray = {.ArraySize = RAYS}};
        const D3D11_SHADER_RESOURCE_VIEW_DESC s = {.Format = DXGI_FORMAT_R16_UNORM, .ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2DARRAY, .Texture2DArray = {.MipLevels = 1, .ArraySize = RAYS}};
        ID3D11Device_CreateDepthStencilView(dev, (ID3D11Resource *)maps, &d, &m->maps_d);
        m->maps = view_of(maps, &s);
    }
    m->open = view_of(open, NULL);
    if (open) ID3D11Device_CreateRenderTargetView(dev, (ID3D11Resource *)open, NULL, &m->open_r);
    DROP(white); DROP(maps); DROP(open);
    return m->face && m->image[39] && m->maps_d && m->maps && m->open && m->open_r;
}

// Opening

static ID3DBlob *compile(const uint8_t *src, size_t n, const char *name, const char *as) {
    ID3DBlob *code = NULL, *errors = NULL;
    if (FAILED(D3DCompile(src, n, "scene.hlsl", NULL, NULL, name, as, D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &code, &errors)))
        fprintf(stderr, "scene.hlsl, %s: %s\n", name, errors ? (const char *)ID3D10Blob_GetBufferPointer(errors) : "didn't compile");
    DROP(errors);
    return code;
}
typedef struct { const uint8_t *src; size_t n; const char *name, *as; ID3DBlob *code; } shader;
static DWORD WINAPI compile_thread(void *a) { shader *s = a; s->code = compile(s->src, s->n, s->name, s->as); return 0; }
static bool make_shaders(void) {
    size_t n = 0;
    uint8_t *src = file_at(L"scene.hlsl", &n);
    if (!src) return false;
    shader s[] = {{src, n, "part_fs", "ps_5_0", 0}, {src, n, "desk_fs", "ps_5_0", 0}, {src, n, "open_fs", "ps_5_0", 0}, {src, n, "last_fs", "ps_5_0", 0}, {src, n, "shade_vs", "vs_5_0", 0}, {src, n, "part_vs", "vs_5_0", 0},
                  {src, n, "desk_vs", "vs_5_0", 0}, {src, n, "open_vs", "vs_5_0", 0}, {src, n, "last_vs", "vs_5_0", 0}, {src, n, "shade_gs", "gs_5_0", 0}};
    HANDLE t[ARRAYSIZE(s)];
    bool ok = true;
    for (size_t i = 0; i < ARRAYSIZE(s); i++) t[i] = CreateThread(NULL, 0, compile_thread, &s[i], 0, NULL);
    for (size_t i = 0; i < ARRAYSIZE(s); i++) { if (t[i]) { WaitForSingleObject(t[i], INFINITE); CloseHandle(t[i]); } else compile_thread(&s[i]); ok &= s[i].code != NULL; }
    free(src);
    #define PART(i) ID3D10Blob_GetBufferPointer(s[i].code)
    #define SIZE_OF(i) ID3D10Blob_GetBufferSize(s[i].code)
    if (ok) {
        ID3D11PixelShader **ps[] = {&part_fs, &desk_fs, &open_fs, &last_fs};
        ID3D11VertexShader **vs[] = {&shade_vs, &part_vs, &desk_vs, &open_vs, &last_vs};
        for (size_t i = 0; i < 4; i++) ok &= SUCCEEDED(ID3D11Device_CreatePixelShader(dev, PART(i), SIZE_OF(i), NULL, ps[i]));
        for (size_t i = 0; i < 5; i++) ok &= SUCCEEDED(ID3D11Device_CreateVertexShader(dev, PART(4 + i), SIZE_OF(4 + i), NULL, vs[i]));
        ok &= SUCCEEDED(ID3D11Device_CreateGeometryShader(dev, PART(9), SIZE_OF(9), NULL, &shade_gs));
        const D3D11_INPUT_ELEMENT_DESC in[] = {{"P", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0}, {"N", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 12, D3D11_INPUT_PER_VERTEX_DATA, 0}, {"U", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 24, D3D11_INPUT_PER_VERTEX_DATA, 0}};
        ok &= SUCCEEDED(ID3D11Device_CreateInputLayout(dev, in, 3, PART(5), SIZE_OF(5), &layout));
    }
    for (size_t i = 0; i < ARRAYSIZE(s); i++) DROP(s[i].code);
    return ok;
}
static bool make_states(void) {
    bool ok = true;
    D3D11_DEPTH_STENCIL_DESC z = {.DepthEnable = TRUE, .DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ALL, .DepthFunc = D3D11_COMPARISON_LESS};
    ok &= SUCCEEDED(ID3D11Device_CreateDepthStencilState(dev, &z, &depth_on));
    z.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
    ok &= SUCCEEDED(ID3D11Device_CreateDepthStencilState(dev, &z, &depth_off));
    z.DepthEnable = FALSE;
    ok &= SUCCEEDED(ID3D11Device_CreateDepthStencilState(dev, &z, &depth_none));
    D3D11_RASTERIZER_DESC r = {.FillMode = D3D11_FILL_SOLID, .CullMode = D3D11_CULL_BACK, .FrontCounterClockwise = TRUE, .DepthClipEnable = TRUE, .MultisampleEnable = TRUE};
    ok &= SUCCEEDED(ID3D11Device_CreateRasterizerState(dev, &r, &solid));
    r.CullMode = D3D11_CULL_NONE;
    ok &= SUCCEEDED(ID3D11Device_CreateRasterizerState(dev, &r, &both_sides));
    const D3D11_SAMPLER_DESC s[4] = {
        {.Filter = D3D11_FILTER_COMPARISON_MIN_MAG_LINEAR_MIP_POINT, .AddressU = D3D11_TEXTURE_ADDRESS_BORDER, .AddressV = D3D11_TEXTURE_ADDRESS_BORDER, .AddressW = D3D11_TEXTURE_ADDRESS_BORDER, .ComparisonFunc = D3D11_COMPARISON_LESS_EQUAL, .BorderColor = {1, 1, 1, 1}},
        {.Filter = D3D11_FILTER_ANISOTROPIC, .AddressU = D3D11_TEXTURE_ADDRESS_WRAP, .AddressV = D3D11_TEXTURE_ADDRESS_WRAP, .AddressW = D3D11_TEXTURE_ADDRESS_WRAP, .MaxAnisotropy = 8, .MaxLOD = D3D11_FLOAT32_MAX},
        {.Filter = D3D11_FILTER_ANISOTROPIC, .AddressU = D3D11_TEXTURE_ADDRESS_CLAMP, .AddressV = D3D11_TEXTURE_ADDRESS_CLAMP, .AddressW = D3D11_TEXTURE_ADDRESS_CLAMP, .MaxAnisotropy = 8, .MaxLOD = D3D11_FLOAT32_MAX},
        {.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR, .AddressU = D3D11_TEXTURE_ADDRESS_CLAMP, .AddressV = D3D11_TEXTURE_ADDRESS_CLAMP, .AddressW = D3D11_TEXTURE_ADDRESS_CLAMP, .MaxLOD = D3D11_FLOAT32_MAX}};
    for (int i = 0; i < 4; i++) ok &= SUCCEEDED(ID3D11Device_CreateSamplerState(dev, &s[i], &samplers[i]));
    return ok && (where_b = buffer(NULL, 64, D3D11_BIND_CONSTANT_BUFFER)) && (rays_b = buffer(NULL, sizeof(Ray) * RAYS, D3D11_BIND_CONSTANT_BUFFER))
        && (frame_b = buffer(NULL, sizeof(Frame), D3D11_BIND_CONSTANT_BUFFER)) && (part_b = buffer(NULL, sizeof(Part), D3D11_BIND_CONSTANT_BUFFER));
}
static void drop_out(int i) {
    DROP(out[i].flat); DROP(out[i].last); DROP(out[i].back); DROP(out[i].ms); DROP(out[i].ms_depth); DROP(out[i].ms_r); DROP(out[i].last_r); DROP(out[i].ms_d); DROP(out[i].flat_s);
    out[i].w = out[i].h = 0;
}
static void close_all(void) {
    ready = false; shown_last = -1;
    for (int i = 0; i < 2; i++) {
        Model *m = i ? &bag : &pad;
        drop_out(i);
        for (int k = 0; k < 40; k++) DROP(m->image[k]);
        DROP(m->vb); DROP(m->ib); DROP(m->maps); DROP(m->open); DROP(m->face); DROP(m->face_t); DROP(m->maps_d); DROP(m->open_r);
        free(m->v); free(m->ix);
        memset(m, 0, sizeof *m);
    }
    for (int i = 0; i < 4; i++) DROP(samplers[i]);
    DROP(where_b); DROP(rays_b); DROP(frame_b); DROP(part_b); DROP(solid); DROP(both_sides); DROP(depth_on); DROP(depth_off); DROP(depth_none); DROP(layout);
    DROP(shade_vs); DROP(part_vs); DROP(desk_vs); DROP(open_vs); DROP(last_vs); DROP(shade_gs); DROP(part_fs); DROP(desk_fs); DROP(open_fs); DROP(last_fs);
    DROP(gpu); DROP(dev);
}
static void read_icons(void) {
    size_t n = 0;
    char *b = icon ? NULL : (char *)file_at(L"icons.txt", &n), *next = b;
    if (!b || !(icon = calloc(1024, sizeof *icon))) { free(b); return; }
    for (char *line; icons < 1024 && (line = next);) {
        char *end = strchr(line, '\n'), *cut = strchr(line, ' ');
        next = end ? end + 1 : NULL;
        if (!cut || (end && cut > end) || (size_t)(cut - line) >= sizeof icon->name) continue;
        memcpy(icon[icons].name, line, (size_t)(cut - line));
        icon[icons++].ch = (wchar_t)strtoul(cut, NULL, 16);
    }
    free(b);
}
static bool open_all(void) {
    static const D3D_DRIVER_TYPE kinds[] = {D3D_DRIVER_TYPE_HARDWARE, D3D_DRIVER_TYPE_WARP}; // the second draws without a graphics card
    const D3D_FEATURE_LEVEL level = D3D_FEATURE_LEVEL_11_0;
    for (int i = 0; i < 2 && !dev; i++) if (FAILED(D3D11CreateDevice(NULL, kinds[i], NULL, 0, &level, 1, D3D11_SDK_VERSION, &dev, NULL, &gpu))) dev = NULL;
    IWICImagingFactory *wic = NULL;
    ready = dev && make_shaders() && make_states() && SUCCEEDED(CoCreateInstance(&CLSID_WICImagingFactory, NULL, CLSCTX_INPROC_SERVER, &IID_IWICImagingFactory, (void **)&wic))
        && load(&pad, L"models/creator-micro.glb", wic, CAP_PX, 12) && load(&bag, L"models/tray.glb", wic, SLOT_PX, 45);
    DROP(wic);
    if (!ready) close_all();
    return ready;
}
int32_t kt_scene_open(const uint8_t *a, size_t n) {
    if (ready) return 0;
    wchar_t *w = kt_wide(a, n), font[MAX_PATH * 3];
    wcsncpy_s(assets, ARRAYSIZE(assets), w, _TRUNCATE);
    free(w);
    (void)CoInitializeEx(NULL, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    read_icons();
    for (int i = 0; i < 2; i++) {
        swprintf(font, ARRAYSIZE(font), L"%ls/fonts/%ls", assets, i ? L"Keytray-Icons.ttf" : L"Geist-SemiBold.ttf");
        AddFontResourceExW(font, FR_PRIVATE, NULL);
    }
    return open_all() ? 0 : -1;
}

// Cap tops, laid out on a 256 unit square like `labelFace` in design/ink/lib.js, counted from the bottom as in scene.m

typedef struct { int px; float k; uint8_t *color, *through; } face; // four bytes a pixel, and how much light gets through
static void blend(const face *f, int x, int y, float a, simd_float3 ink, bool prints) {
    if (x < 0 || y < 0 || x >= f->px || y >= f->px || a <= 0) return;
    uint8_t *p = f->color + 4 * (y * f->px + x), *t = f->through + y * f->px + x;
    for (int i = 0; i < 3; i++) p[i] = (uint8_t)lroundf(p[i] + (ink[i] * 255 - p[i]) * a);
    if (prints) *t = (uint8_t)lroundf(*t + (255 - *t) * a);
}
static float advance(HDC big, wchar_t c) { // how wide a letter is, for a font one unit high
    GLYPHMETRICS g;
    const MAT2 same = {{0, 1}, {0, 0}, {0, 0}, {0, 1}};
    return GetGlyphOutlineW(big, c, GGO_METRICS, &g, 0, NULL, &same) == GDI_ERROR ? 0 : (float)g.gmCellIncX / 1000;
}
static HFONT font_of(const wchar_t *name, float px) { return CreateFontW(-(int)lroundf(px), 0, 0, 0, FW_DONTCARE, 0, 0, 0, DEFAULT_CHARSET, OUT_TT_ONLY_PRECIS, 0, ANTIALIASED_QUALITY, 0, name); }
static void put(const face *f, const wchar_t *font, float size, const wchar_t *text, size_t n, simd_float3 ink, float x, float y, float room) {
    const HDC dc = CreateCompatibleDC(NULL);
    const HFONT big = font_of(font, 1000);
    const HGDIOBJ was = SelectObject(dc, big);
    wchar_t s[130];
    float w = 0, k = 1;
    n = min(n, 128);
    wmemcpy(s, text, n);
    for (size_t i = 0; i < n; i++) w += advance(dc, s[i]) * size;
    if (room && w > room) k = fmaxf(room / w, 0.72f);
    if (room && w * k > room) {
        const float dots = advance(dc, 0x2026) * size;
        while (n && (w + dots) * k > room) w -= advance(dc, s[--n]) * size;
        while (n && s[n - 1] == L' ') w -= advance(dc, s[--n]) * size;
        s[n++] = 0x2026;
        w += dots;
    }
    const float em = size * k * f->k;
    const HFONT small = font_of(font, em);
    float pen = (x - w * k / 2) * f->k;
    const int line = (int)lroundf((256 - y) * f->k);
    for (size_t i = 0; i < n; i++) {
        const MAT2 same = {{0, 1}, {0, 0}, {0, 0}, {0, 1}};
        GLYPHMETRICS g;
        SelectObject(dc, big);
        const float step = advance(dc, s[i]) * em;
        SelectObject(dc, small);
        const DWORD size_of = GetGlyphOutlineW(dc, s[i], GGO_GRAY8_BITMAP, &g, 0, NULL, &same);
        uint8_t *b = size_of && size_of != GDI_ERROR ? malloc(size_of) : NULL;
        if (b && GetGlyphOutlineW(dc, s[i], GGO_GRAY8_BITMAP, &g, size_of, b, &same) != GDI_ERROR) {
            const UINT wide = (g.gmBlackBoxX + 3) & ~3u;
            const int left = (int)lroundf(pen) + g.gmptGlyphOrigin.x, top = line - g.gmptGlyphOrigin.y;
            for (UINT r = 0; r < g.gmBlackBoxY && (r + 1) * wide <= size_of; r++) for (UINT c = 0; c < g.gmBlackBoxX; c++) blend(f, left + (int)c, top + (int)r, b[r * wide + c] / 64.f, ink, true);
        }
        free(b);
        pen += step;
    }
    SelectObject(dc, was);
    DeleteObject(big); DeleteObject(small); DeleteDC(dc);
}
static void draw_app(const face *f, const wchar_t *path, float middle, float s) {
    IShellItemImageFactory *i = NULL;
    HBITMAP b = NULL;
    BITMAP is;
    const int px = (int)lroundf(s * f->k), left = (f->px - px) / 2, top = (int)lroundf((256 - middle) * f->k - (float)px / 2);
    if (FAILED(SHCreateItemFromParsingName(path, NULL, &IID_IShellItemImageFactory, (void **)&i))) return;
    if (FAILED(IShellItemImageFactory_GetImage(i, ((SIZE){px, px}), SIIGBF_ICONONLY, &b))) b = NULL;
    IShellItemImageFactory_Release(i);
    if (!b) return;
    if (GetObjectW(b, sizeof is, &is) && is.bmBitsPixel == 32) {
        BITMAPINFO how = {.bmiHeader = {.biSize = sizeof how.bmiHeader, .biWidth = is.bmWidth, .biHeight = -is.bmHeight, .biPlanes = 1, .biBitCount = 32}};
        uint8_t *p = malloc((size_t)is.bmWidth * (size_t)is.bmHeight * 4);
        const HDC dc = GetDC(NULL);
        if (p && GetDIBits(dc, b, 0, (UINT)is.bmHeight, p, &how, DIB_RGB_COLORS)) for (int y = 0; y < is.bmHeight; y++) for (int x = 0; x < is.bmWidth; x++) {
            const uint8_t *q = p + 4 * (y * is.bmWidth + x);
            const float a = q[3] / 255.f;
            if (q[3]) blend(f, left + x, top + y, a, simd_min((simd_float3){q[2], q[1], q[0]} / (255 * a), (simd_float3)(1)), false); // its colours are multiplied already
        }
        ReleaseDC(NULL, dc);
        free(p);
    }
    DeleteObject(b);
}
// A filled circle, or a ring when `inner` isn't 0, in the middle.
static void circle(const face *f, float outer, float inner, simd_float3 ink) {
    for (int y = 0; y < f->px; y++) for (int x = 0; x < f->px; x++) {
        const float d = hypotf((float)x + .5f - (float)f->px / 2, (float)y + .5f - (float)f->px / 2);
        const float a = fminf(fmaxf(outer * f->k - d + .5f, 0), 1) * (inner ? fminf(fmaxf(d - inner * f->k + .5f, 0), 1) : 1);
        blend(f, x, y, a, ink, false);
    }
}
static uint32_t hex(const char *s, uint32_t other) { return s ? (uint32_t)strtoul(s + (*s == '#'), NULL, 16) : other; }
static simd_float3 shade_of(uint32_t c) { return (simd_float3){(float)(c >> 16 & 255), (float)(c >> 8 & 255), (float)(c & 255)} / 255; }
typedef struct { const char *color, *ring, *outline, *icon, *app, *label; } look;
// Cuts `name=value` lines apart in place.
static look read_look(char *t) {
    look o = {0};
    for (char *next = t; next && *next;) {
        char *line = next, *end = strchr(line, '\n'), *is;
        next = end ? end + 1 : NULL;
        if (end) *end = 0;
        if (!(is = strchr(line, '='))) continue;
        *is++ = 0;
        const char **to = !strcmp(line, "color") ? &o.color : !strcmp(line, "ring") ? &o.ring : !strcmp(line, "outline") ? &o.outline : !strcmp(line, "icon") ? &o.icon : !strcmp(line, "app") ? &o.app : !strcmp(line, "label") ? &o.label : NULL;
        if (to) *to = is;
    }
    return o;
}
static void paint_cap(Model *m, int layer, look o) {
    const int px = m == &bag ? SLOT_PX : CAP_PX;
    face f = {px, (float)px / 256, malloc((size_t)px * (size_t)px * 4), calloc((size_t)px, (size_t)px)};
    if (!f.color || !f.through) { free(f.color); free(f.through); return; }
    const uint32_t col = hex(o.color, 0x292928), body = hex(o.ring, col);
    const float y = simd_dot(linear(col), (simd_float3){0.2126f, 0.7152f, 0.0722f});
    const simd_float3 ink = y > 0.2f ? (simd_float3){0.09f, 0.09f, 0.102f} : y > 0.05f ? (simd_float3)(1) : (simd_float3){0.902f, 0.902f, 0.918f};
    for (int i = 0; i < px * px; i++) { f.color[4 * i] = (uint8_t)(body >> 16); f.color[4 * i + 1] = (uint8_t)(body >> 8); f.color[4 * i + 2] = (uint8_t)body; }
    if (o.ring) circle(&f, 99, 0, shade_of(col));
    if (o.outline) circle(&f, 99, 88, (simd_float3){0.09f, 0.09f, 0.102f});
    const bool round = o.outline; // the chosen key's circle leaves less room
    wchar_t *label = kt_wide(o.label ? o.label : "", o.label ? strlen(o.label) : 0);
    const size_t n = wcslen(label);
    const bool words = n, drawn = o.icon && !strncmp(o.icon, "cap-", 4);
    wchar_t ch = 0;
    for (size_t i = 0; o.icon && i < icons && !ch; i++) if (!strcmp(icon[i].name, o.icon)) ch = icon[i].ch;
    // A name too wide for one line breaks where its halves come out most alike.
    size_t cut = 0;
    const float small = n > 10 ? 25 : 28;
    if (n > 12) for (size_t i = 1; i + 1 < n; i++) if (label[i] == L' ' && labs((long)i * 2 - (long)n) < labs((long)cut * 2 - (long)n)) cut = i;
    const float cy = cut ? 176 : words ? 164 : 128, size = drawn ? 88 : cut ? 66 : words ? 78 : 88;
    if (o.app && *o.app) { wchar_t *path = kt_wide(o.app, strlen(o.app)); draw_app(&f, path, cy, cut ? 78 : words ? 92 : 112); free(path); }
    else if (ch) put(&f, L"Keytray Icons", size, &ch, 1, ink, 128, cy - size * 0.5f, 0);
    if (cut) { put(&f, L"Geist SemiBold", 25, label, cut, ink, 128, 105, round ? 166 : 180); put(&f, L"Geist SemiBold", 25, label + cut + 1, n - cut - 1, ink, 128, 77, round ? 138 : 160); }
    else if (words) put(&f, L"Geist SemiBold", small, label, n, ink, 128, 114 - small, round ? 156 : 186);
    free(label);
    // Alpha is how much light gets through: all of it where something is printed, some through a coloured cap, none through a black one.
    const int base = y > 0.05f ? 140 : 0;
    for (int i = 0; i < px * px; i++) f.color[4 * i + 3] = (uint8_t)(base + (255 - base) * f.through[i] / 255);
    D3D11_TEXTURE2D_DESC d;
    ID3D11Texture2D_GetDesc(m->face_t, &d);
    ID3D11DeviceContext_UpdateSubresource(gpu, (ID3D11Resource *)m->face_t, (UINT)layer * d.MipLevels, NULL, f.color, (UINT)px * 4, 0);
    m->stale = true;
    free(f.color); free(f.through);
}
static void paint(int which, int i, const char *what) { // 0 a cap, 1 one in the bag, 2 the knob
    char *t = _strdup(what);
    if (!t) return;
    const look o = read_look(t);
    if (which == 2) { const uint32_t c = hex(o.color, 0x292928); knob_color = c == 0x292928 ? (simd_float3){0.0110f, 0.0110f, 0.0116f} : linear(c); knob_rough = 0.5f; }
    else paint_cap(which ? &bag : &pad, i, o);
    free(t);
}
bool kt_scene_paint(const uint8_t *p, size_t pn, const uint8_t *l, size_t ln) {
    char part[24] = {0};
    int i = 0;
    if (!ready || pn >= sizeof part) return false;
    memcpy(part, p, pn);
    const int which = !strcmp(part, "knob") ? 2 : sscanf(part, "cap-%d", &i) == 1 && i >= 1 && i <= 12 ? 0 : sscanf(part, "slot-%d", &i) == 1 && i >= 1 && i <= 45 ? 1 : -1;
    if (which < 0) return false;
    char **was = which == 2 ? &knob_look : &looks[which][i - 1];
    if (*was && strlen(*was) == ln && !memcmp(*was, l, ln)) return false;
    char *now = calloc(ln + 1, 1);
    if (!now) return false;
    memcpy(now, l, ln);
    free(*was);
    *was = now;
    paint(which, i - 1, now);
    return true;
}
// A new driver or a graphics card that went to sleep takes everything with it.
static bool open_again(void) {
    close_all();
    if (!open_all()) return false;
    for (int k = 0; k < 2; k++) for (int i = 0; i < 45; i++) if (looks[k][i]) paint(k, i, looks[k][i]);
    if (knob_look) paint(2, 0, knob_look);
    return true;
}

// Drawing

static bool make_out(int i, UINT w, UINT h) {
    if (out[i].w == w && out[i].h == h) return true;
    drop_out(i);
    // Half floats keep faint shadows smooth when their colour is divided by alpha.
    const DXGI_FORMAT f = DXGI_FORMAT_R16G16B16A16_FLOAT;
    out[i].ms = texture(w, h, 1, 1, f, D3D11_BIND_RENDER_TARGET, 4);
    out[i].ms_depth = texture(w, h, 1, 1, DXGI_FORMAT_D32_FLOAT, D3D11_BIND_DEPTH_STENCIL, 4);
    out[i].flat = texture(w, h, 1, 1, f, D3D11_BIND_SHADER_RESOURCE, 1);
    out[i].last = texture(w, h, 1, 1, DXGI_FORMAT_B8G8R8A8_UNORM_SRGB, D3D11_BIND_RENDER_TARGET, 1);
    const D3D11_TEXTURE2D_DESC d = {.Width = w, .Height = h, .MipLevels = 1, .ArraySize = 1, .Format = DXGI_FORMAT_B8G8R8A8_UNORM_SRGB, .SampleDesc = {1, 0}, .Usage = D3D11_USAGE_STAGING, .CPUAccessFlags = D3D11_CPU_ACCESS_READ};
    ID3D11Device_CreateTexture2D(dev, &d, NULL, &out[i].back);
    out[i].flat_s = view_of(out[i].flat, NULL);
    if (out[i].ms) ID3D11Device_CreateRenderTargetView(dev, (ID3D11Resource *)out[i].ms, NULL, &out[i].ms_r);
    if (out[i].last) ID3D11Device_CreateRenderTargetView(dev, (ID3D11Resource *)out[i].last, NULL, &out[i].last_r);
    if (out[i].ms_depth) ID3D11Device_CreateDepthStencilView(dev, (ID3D11Resource *)out[i].ms_depth, NULL, &out[i].ms_d);
    if (!out[i].ms_r || !out[i].ms_d || !out[i].flat_s || !out[i].last_r || !out[i].back) { drop_out(i); return false; }
    out[i].w = w; out[i].h = h;
    return true;
}
static void onto(ID3D11RenderTargetView *color, ID3D11DepthStencilView *depth, UINT w, UINT h) {
    ID3D11DeviceContext_PSSetShaderResources(gpu, 0, 4, ((ID3D11ShaderResourceView *[4]){0})); // nothing may be drawn on and looked at together
    ID3D11DeviceContext_OMSetRenderTargets(gpu, color ? 1 : 0, color ? &color : NULL, depth);
    ID3D11DeviceContext_RSSetViewports(gpu, 1, (&(D3D11_VIEWPORT){.Width = (float)w, .Height = (float)h, .MaxDepth = 1}));
}
uint64_t kt_scene_draw(uint32_t view, const kt_shot *s, uint32_t w, uint32_t h) {
    if (view > 1 || !w || !h || w > 16384 || h > 16384) return 0;
    shown_last = -1;
    if (dev && FAILED(ID3D11Device_GetDeviceRemovedReason(dev)) && !open_again()) return 0;
    if (!ready || !make_out((int)view, w, h)) return 0;
    Model *m = view ? &bag : &pad;
    static Ray rays[2][RAYS];
    simd_float4x4 at[64];
    place_all(m, s, at);
    if (m->stale) { ID3D11DeviceContext_GenerateMips(gpu, m->face); m->stale = false; }
    Frame f = {.room = {s->dark, m->desk, (float)view, 0}};
    ID3D11Buffer *const b[4] = {where_b, rays_b, frame_b, part_b};
    ID3D11DeviceContext_VSSetConstantBuffers(gpu, 1, 4, b);
    ID3D11DeviceContext_PSSetConstantBuffers(gpu, 1, 4, b);
    ID3D11DeviceContext_PSSetSamplers(gpu, 0, 4, samplers);
    ID3D11DeviceContext_IASetInputLayout(gpu, layout);
    ID3D11DeviceContext_IASetVertexBuffers(gpu, 0, 1, &m->vb, &(UINT){sizeof(Vert)}, &(UINT){0});
    ID3D11DeviceContext_IASetIndexBuffer(gpu, m->ib, DXGI_FORMAT_R32_UINT, 0);
    float now[64] = {0};
    where(view, s, now);
    if (!m->lit || memcmp(now, m->posed, sizeof now)) {
        // Shadows depend only on where things are, so turning the camera reuses them.
        memcpy(m->posed, now, sizeof now);
        m->lit = true;
        aim(rays[view], m, at, s);
        fill(rays_b, rays[view], sizeof rays[view]);
        fill(frame_b, &f, sizeof f);
        onto(NULL, m->maps_d, SHADOW, SHADOW);
        ID3D11DeviceContext_ClearDepthStencilView(gpu, m->maps_d, D3D11_CLEAR_DEPTH, 1, 0);
        ID3D11DeviceContext_RSSetState(gpu, both_sides);
        ID3D11DeviceContext_OMSetDepthStencilState(gpu, depth_on, 0);
        ID3D11DeviceContext_IASetPrimitiveTopology(gpu, D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        ID3D11DeviceContext_VSSetShader(gpu, shade_vs, NULL, 0);
        ID3D11DeviceContext_GSSetShader(gpu, shade_gs, NULL, 0);
        ID3D11DeviceContext_PSSetShader(gpu, NULL, NULL, 0);
        for (int k = 0; k < m->nodes; k++) if (shown(&m->node[k], s) && m->node[k].shades) {
            fill(where_b, &at[k], 64);
            ID3D11DeviceContext_DrawIndexedInstanced(gpu, m->node[k].count, RAYS, m->node[k].first, 0, 0);
        }
        ID3D11DeviceContext_GSSetShader(gpu, NULL, NULL, 0);
        onto(m->open_r, NULL, DESK, DESK);
        ID3D11DeviceContext_OMSetDepthStencilState(gpu, depth_none, 0);
        ID3D11DeviceContext_PSSetShaderResources(gpu, 0, 1, &m->maps);
        ID3D11DeviceContext_VSSetShader(gpu, open_vs, NULL, 0);
        ID3D11DeviceContext_PSSetShader(gpu, open_fs, NULL, 0);
        ID3D11DeviceContext_IASetPrimitiveTopology(gpu, D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
        ID3D11DeviceContext_Draw(gpu, 4, 0);
    }
    light(&f, m, view, s, w, h);
    fill(rays_b, rays[view], sizeof rays[view]);
    fill(frame_b, &f, sizeof f);
    onto(out[view].ms_r, out[view].ms_d, w, h);
    ID3D11DeviceContext_ClearRenderTargetView(gpu, out[view].ms_r, (const float[4]){0});
    ID3D11DeviceContext_ClearDepthStencilView(gpu, out[view].ms_d, D3D11_CLEAR_DEPTH, 1, 0);
    ID3D11DeviceContext_RSSetState(gpu, solid);
    ID3D11DeviceContext_OMSetDepthStencilState(gpu, depth_on, 0);
    ID3D11DeviceContext_IASetPrimitiveTopology(gpu, D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    ID3D11DeviceContext_VSSetShader(gpu, part_vs, NULL, 0);
    ID3D11DeviceContext_PSSetShader(gpu, part_fs, NULL, 0);
    ID3D11DeviceContext_PSSetShaderResources(gpu, 0, 1, &m->maps);
    ID3D11DeviceContext_PSSetShaderResources(gpu, 2, 1, &m->face);
    for (int k = 0; k < m->nodes; k++) {
        const Node *o = &m->node[k];
        if (!shown(o, s)) continue;
        fill(where_b, &at[k], 64);
        for (int g = o->piece; g < o->piece + o->pieces; g++) {
            Part part = m->piece[g].part;
            if (!view && !strcmp(o->name, "knob") && g == o->piece) { part.color = simd_make_float4(knob_color, 1); part.rough = knob_rough; }
            fill(part_b, &part, sizeof part);
            ID3D11DeviceContext_PSSetShaderResources(gpu, 1, 1, &m->image[m->piece[g].image < 0 ? 39 : m->piece[g].image]);
            ID3D11DeviceContext_DrawIndexed(gpu, m->piece[g].count, m->piece[g].first, 0);
        }
    }
    ID3D11DeviceContext_RSSetState(gpu, both_sides);
    ID3D11DeviceContext_OMSetDepthStencilState(gpu, depth_off, 0);
    ID3D11DeviceContext_PSSetShaderResources(gpu, 3, 1, &m->open);
    ID3D11DeviceContext_VSSetShader(gpu, desk_vs, NULL, 0);
    ID3D11DeviceContext_PSSetShader(gpu, desk_fs, NULL, 0);
    ID3D11DeviceContext_IASetPrimitiveTopology(gpu, D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
    ID3D11DeviceContext_Draw(gpu, 4, 0);

    ID3D11DeviceContext_ResolveSubresource(gpu, (ID3D11Resource *)out[view].flat, 0, (ID3D11Resource *)out[view].ms, 0, DXGI_FORMAT_R16G16B16A16_FLOAT);
    onto(out[view].last_r, NULL, w, h);
    ID3D11DeviceContext_OMSetDepthStencilState(gpu, depth_none, 0);
    ID3D11DeviceContext_PSSetShaderResources(gpu, 0, 1, &out[view].flat_s);
    ID3D11DeviceContext_VSSetShader(gpu, last_vs, NULL, 0);
    ID3D11DeviceContext_PSSetShader(gpu, last_fs, NULL, 0);
    ID3D11DeviceContext_Draw(gpu, 3, 0);
    ID3D11DeviceContext_CopyResource(gpu, (ID3D11Resource *)out[view].back, (ID3D11Resource *)out[view].last);
    ID3D11DeviceContext_Flush(gpu);
    shown_last = (int)view;
    return 1;
}
// The picture kt_scene_draw just made: blue, green, red and alpha, row by row.
bool kt_scene_pixels(uint8_t *to, size_t n) {
    if (shown_last < 0) return false;
    const UINT w = out[shown_last].w, h = out[shown_last].h;
    D3D11_MAPPED_SUBRESOURCE m;
    if (n != (size_t)w * h * 4 || FAILED(ID3D11DeviceContext_Map(gpu, (ID3D11Resource *)out[shown_last].back, 0, D3D11_MAP_READ, 0, &m))) return false;
    for (UINT y = 0; y < h; y++) memcpy(to + (size_t)y * w * 4, (const uint8_t *)m.pData + (size_t)y * m.RowPitch, (size_t)w * 4);
    ID3D11DeviceContext_Unmap(gpu, (ID3D11Resource *)out[shown_last].back, 0);
    return true;
}
