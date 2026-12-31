// The 3D pad and bag of caps: loads the models, paints the caps, draws with Metal, and says what's under a point.
#include "kt.h"
#include "scene_lights.h"
#import <AppKit/AppKit.h>
#import <CoreText/CoreText.h>
#import <ImageIO/ImageIO.h>
#import <Metal/Metal.h>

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
    __strong id<MTLBuffer> vb, ib; __strong id<MTLTexture> image[40]; __strong id<MTLTexture> maps, open; __strong id<MTLTexture> face;
    float posed[64]; bool lit, stale;
} Model;

static Model pad, bag; static bool ready;
static id<MTLDevice> dev; static id<MTLCommandQueue> q;
static id<MTLRenderPipelineState> part_pipe, desk_pipe, open_pipe, shade_pipe;
static id<MTLDepthStencilState> depth_on, depth_off;
static id<MTLTexture> out[2][BUSY], color_ms[2], depth_ms[2]; static int turn[2];
static NSString *assets; static NSDictionary<NSString *, NSString *> *icons; static CTFontRef text_font, icon_font;
static NSMutableDictionary<NSString *, NSString *> *painted;
static simd_float3 knob_color = {0.0110f, 0.0110f, 0.0116f}; static float knob_rough = 0.5f;
static simd_float3 led_at[3];

static simd_float4x4 pose(simd_float3 at, simd_quatf r) { simd_float4x4 m = simd_matrix4x4(r); m.columns[3] = simd_make_float4(at, 1); return m; }
static simd_float3 through(simd_float4x4 m, simd_float3 p) { return simd_mul(m, simd_make_float4(p, 1)).xyz; }
static simd_float3 linear(uint32_t hex) {
    simd_float3 c = (simd_float3){(hex >> 16) & 255, (hex >> 8) & 255, hex & 255} / 255.f, r;
    for (int i = 0; i < 3; i++) r[i] = c[i] <= 0.04045f ? c[i] / 12.92f : powf((c[i] + 0.055f) / 1.055f, 2.4f);
    return r;
}

// Models

static id<MTLTexture> texture(int w, int h, int layers, MTLPixelFormat f, MTLTextureUsage use, bool mips, MTLStorageMode where) {
    MTLTextureDescriptor *d = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:f width:w height:h mipmapped:mips];
    if (layers > 0) { d.textureType = MTLTextureType2DArray; d.arrayLength = layers; }
    d.usage = use; d.storageMode = where;
    return [dev newTextureWithDescriptor:d];
}
static void mips(NSArray<id<MTLTexture>> *all) {
    id<MTLCommandBuffer> b = [q commandBuffer]; id<MTLBlitCommandEncoder> e = [b blitCommandEncoder];
    for (id<MTLTexture> t in all) if (t.mipmapLevelCount > 1) [e generateMipmapsForTexture:t];
    [e endEncoding]; [b commit];
}
static id<MTLTexture> picture(NSData *png) {
    CGImageSourceRef src = CGImageSourceCreateWithData((__bridge CFDataRef)png, NULL);
    CGImageRef im = src ? CGImageSourceCreateImageAtIndex(src, 0, NULL) : NULL;
    if (src) CFRelease(src);
    if (!im) return nil;
    size_t w = CGImageGetWidth(im), h = CGImageGetHeight(im); NSMutableData *px = [NSMutableData dataWithLength:w * h * 4];
    CGColorSpaceRef srgb = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    CGContextRef c = CGBitmapContextCreate(px.mutableBytes, w, h, 8, w * 4, srgb, (CGBitmapInfo)kCGImageAlphaPremultipliedLast);
    CGContextDrawImage(c, CGRectMake(0, 0, w, h), im);
    CGContextRelease(c); CGColorSpaceRelease(srgb); CGImageRelease(im);
    id<MTLTexture> t = texture((int)w, (int)h, 0, MTLPixelFormatRGBA8Unorm_sRGB, MTLTextureUsageShaderRead, true, MTLStorageModeShared);
    [t replaceRegion:MTLRegionMake2D(0, 0, w, h) mipmapLevel:0 withBytes:px.bytes bytesPerRow:w * 4];
    return t;
}
static float num(NSDictionary *d, NSString *k, float other) { return d[k] ? [d[k] floatValue] : other; }
static simd_float3 vec3(NSArray *a, simd_float3 other) { return a ? (simd_float3){[a[0] floatValue], [a[1] floatValue], [a[2] floatValue]} : other; }

static bool load(Model *m, NSString *path) {
    NSData *file = [NSData dataWithContentsOfFile:path];
    if (file.length < 28) return false;
    const uint8_t *b = file.bytes; uint32_t n = *(const uint32_t *)(b + 12);
    NSDictionary *j = [NSJSONSerialization JSONObjectWithData:[NSData dataWithBytesNoCopy:(void *)(b + 20) length:n freeWhenDone:NO] options:0 error:NULL];
    if (!j) return false;
    const uint8_t *bin = b + 28 + n; NSArray *acc = j[@"accessors"], *views = j[@"bufferViews"], *nodes = j[@"nodes"];
    const void *(^data)(NSNumber *) = ^const void *(NSNumber *i) { NSDictionary *a = acc[i.intValue]; return bin + [views[[a[@"bufferView"] intValue]][@"byteOffset"] intValue] + [a[@"byteOffset"] intValue]; };
    uint32_t nv = 0, ni = 0;
    for (NSDictionary *x in nodes) if (x[@"mesh"]) for (NSDictionary *p in j[@"meshes"][[x[@"mesh"] intValue]][@"primitives"]) { nv += [acc[[p[@"attributes"][@"POSITION"] intValue]][@"count"] intValue]; ni += [acc[[p[@"indices"] intValue]][@"count"] intValue]; }
    m->v = malloc(nv * sizeof(Vert)); m->ix = malloc(ni * 4); m->root = matrix_identity_float4x4;
    int k = 0;
    for (NSDictionary *im in j[@"images"]) if (k < 40) { NSDictionary *w = views[[im[@"bufferView"] intValue]]; m->image[k++] = picture([NSData dataWithBytesNoCopy:(void *)(bin + [w[@"byteOffset"] intValue]) length:[w[@"byteLength"] intValue] freeWhenDone:NO]); }
    for (NSDictionary *x in nodes) {
        simd_float3 at = vec3(x[@"translation"], 0); NSArray *r = x[@"rotation"];
        simd_quatf rot = r ? simd_quaternion([r[0] floatValue], [r[1] floatValue], [r[2] floatValue], [r[3] floatValue]) : simd_quaternion(0.f, 0.f, 0.f, 1.f);
        Node *o = &m->node[m->nodes++]; const char *name = [x[@"name"] UTF8String];
        strlcpy(o->name, name, sizeof o->name); o->at = o->to = o->down = at; o->turn = o->to_turn = rot; o->slot = -1;
        o->lo = INFINITY; o->hi = -INFINITY; o->first = m->ni; o->piece = m->pieces;
        int id = 0;
        if (sscanf(name, "cap-%d", &id) == 1) o->slot = id - 1;
        else if (sscanf(name, "slot-%d", &id) == 1) o->slot = 99 + id;
        else if (!strncmp(name, "roller", 6)) o->slot = 12;
        else if (!strcmp(name, "knob") || !strcmp(name, "encoder")) o->slot = 13;
        else if (!strncmp(name, "stem", 4) || !strncmp(name, "switch-housing", 14)) { const char *d = strrchr(name, '-'); o->slot = d && sscanf(d, "-%d", &id) == 1 ? id - 1 : 0; }
        o->shades = strcmp(name, "underplate") && strcmp(name, "leds") && strncmp(name, "stem", 4);
        if (!x[@"mesh"]) { if (!strcmp(name, "pad")) m->root = pose(at, rot); continue; }
        for (NSDictionary *p in j[@"meshes"][[x[@"mesh"] intValue]][@"primitives"]) {
            NSDictionary *a = p[@"attributes"], *mat = j[@"materials"][[p[@"material"] intValue]], *pbr = mat[@"pbrMetallicRoughness"];
            const float *P = data(a[@"POSITION"]), *N = data(a[@"NORMAL"]), *U = data(a[@"TEXCOORD_0"]); const uint16_t *X = data(p[@"indices"]);
            uint32_t c = [acc[[a[@"POSITION"] intValue]][@"count"] intValue], ci = [acc[[p[@"indices"] intValue]][@"count"] intValue];
            for (uint32_t i = 0; i < c; i++) {
                m->v[m->nv + i] = (Vert){{P[3 * i], P[3 * i + 1], P[3 * i + 2]}, {N[3 * i], N[3 * i + 1], N[3 * i + 2]}, {U[2 * i], U[2 * i + 1]}};
                simd_float3 s = {P[3 * i], P[3 * i + 1], P[3 * i + 2]}; o->lo = simd_min(o->lo, s); o->hi = simd_max(o->hi, s);
            }
            for (uint32_t i = 0; i < ci; i++) m->ix[m->ni + i] = m->nv + X[i];
            NSArray *bc = pbr[@"baseColorFactor"]; NSString *mn = mat[@"name"];
            Piece *q = &m->piece[m->pieces++]; NSDictionary *tx = pbr[@"baseColorTexture"];
            *q = (Piece){m->ni, ci, {simd_make_float4(vec3(bc, 1), 1), simd_make_float4(vec3(mat[@"emissiveFactor"], 0), 0), num(pbr, @"metallicFactor", 1), num(pbr, @"roughnessFactor", 1), PLAIN, 0},
                         tx ? [j[@"textures"][[tx[@"index"] intValue]][@"source"] intValue] : -1};
            if ([mn isEqual:@"cable"] || [mn isEqual:@"cord"]) q->part.color = (simd_float4){0.80f, 0.80f, 0.80f, 1};
            if ([mn isEqual:@"touch"]) q->part.color = (simd_float4){0.70f, 0.70f, 0.70f, 1};
            if ([mn hasPrefix:@"cap-"] || [mn hasPrefix:@"slot-"]) { q->part.kind = CAP; q->part.layer = o->slot % 100; }
            else if ([mn isEqual:@"case"]) q->part.kind = CASE;
            else if ([mn isEqual:@"plate"]) q->part.kind = PLATE;
            else if ([mn isEqual:@"led-lit"] || [mn isEqual:@"leds"]) {
                bool two = [mn isEqual:@"leds"]; q->part.kind = LED; q->part.emit = 0; q->part.color = simd_make_float4(0.56f, 0.58f, 0.32f, 1);
                for (int h = 0; h < 1 + two; h++) { simd_float3 s = 0; uint32_t w = c / (1 + two); for (uint32_t i = h * w; i < (h + 1) * w; i++) s += (simd_float3){P[3 * i], P[3 * i + 1], P[3 * i + 2]}; led_at[two + h] = s / w; }
                q->part.layer = two;
                if (two) { q->count = ci / 2; Piece half = *q; half.first += ci / 2; half.part.layer = 2; m->piece[m->pieces++] = half; }
            }
            m->nv += c; m->ni += ci; o->count += ci;
        }
        o->pieces = m->pieces - o->piece;
    }
    for (NSDictionary *an in j[@"animations"]) {
        NSString *name = an[@"name"]; bool down = [name hasPrefix:@"press-"] || [name hasPrefix:@"take-"];
        if ([name isEqual:@"all-off"]) continue;
        for (NSDictionary *c in an[@"channels"]) {
            NSNumber *o = an[@"samplers"][[c[@"sampler"] intValue]][@"output"]; const float *f = data(o); int last = [acc[o.intValue][@"count"] intValue] - 1;
            Node *t = &m->node[[c[@"target"][@"node"] intValue]];
            if ([c[@"target"][@"path"] isEqual:@"rotation"]) t->to_turn = simd_quaternion(f[4 * last], f[4 * last + 1], f[4 * last + 2], f[4 * last + 3]);
            else { simd_float3 p = {f[3 * last], f[3 * last + 1], f[3 * last + 2]}; if (down) t->down = p; else t->to = p; }
        }
    }
    m->desk = INFINITY;
    for (int i = 0; i < m->nodes; i++) {
        Node *o = &m->node[i]; if (!o->count || !strcmp(o->name, "cable")) continue;
        simd_float4x4 w = simd_mul(m->root, pose(o->at, o->turn));
        for (uint32_t t = o->first; t < o->first + o->count; t++) { const float *p = m->v[m->ix[t]].p; m->desk = fminf(m->desk, through(w, (simd_float3){p[0], p[1], p[2]}).y); }
    }
    m->vb = [dev newBufferWithBytes:m->v length:nv * sizeof(Vert) options:MTLResourceStorageModeShared];
    m->ib = [dev newBufferWithBytes:m->ix length:ni * 4 options:MTLResourceStorageModeShared];
    free(m->v); free(m->ix); m->v = m->vb.contents; m->ix = m->ib.contents;
    return true;
}

int32_t kt_scene_open(const uint8_t *a, size_t n) {
    if (ready) return 0;
    @autoreleasepool {
        assets = [[NSString alloc] initWithBytes:a length:n encoding:NSUTF8StringEncoding];
        dev = MTLCreateSystemDefaultDevice(); q = [dev newCommandQueue]; painted = [NSMutableDictionary new];
        NSString *src = [NSString stringWithContentsOfFile:[assets stringByAppendingString:@"/scene.metal"] encoding:NSUTF8StringEncoding error:NULL];
        NSError *err = nil; id<MTLLibrary> lib = src && q ? [dev newLibraryWithSource:src options:nil error:&err] : nil;
        if (!lib) { if (err) NSLog(@"scene.metal: %@", err.localizedDescription); return -1; }
        MTLRenderPipelineDescriptor *d = [MTLRenderPipelineDescriptor new];
        d.vertexFunction = [lib newFunctionWithName:@"part_vs"]; d.fragmentFunction = [lib newFunctionWithName:@"part_fs"];
        d.rasterSampleCount = 4; d.colorAttachments[0].pixelFormat = MTLPixelFormatBGRA8Unorm_sRGB; d.depthAttachmentPixelFormat = MTLPixelFormatDepth32Float;
        part_pipe = [dev newRenderPipelineStateWithDescriptor:d error:&err];
        d.vertexFunction = [lib newFunctionWithName:@"desk_vs"]; d.fragmentFunction = [lib newFunctionWithName:@"desk_fs"];
        desk_pipe = [dev newRenderPipelineStateWithDescriptor:d error:&err];
        d.rasterSampleCount = 1; d.colorAttachments[0].pixelFormat = MTLPixelFormatR16Float; d.depthAttachmentPixelFormat = MTLPixelFormatInvalid;
        d.vertexFunction = [lib newFunctionWithName:@"open_vs"]; d.fragmentFunction = [lib newFunctionWithName:@"open_fs"];
        open_pipe = [dev newRenderPipelineStateWithDescriptor:d error:&err];
        MTLRenderPipelineDescriptor *s = [MTLRenderPipelineDescriptor new];
        s.vertexFunction = [lib newFunctionWithName:@"shade_vs"]; s.depthAttachmentPixelFormat = MTLPixelFormatDepth16Unorm; s.inputPrimitiveTopology = MTLPrimitiveTopologyClassTriangle;
        shade_pipe = [dev newRenderPipelineStateWithDescriptor:s error:&err];
        if (!part_pipe || !desk_pipe || !open_pipe || !shade_pipe) { NSLog(@"scene.metal: %@", err.localizedDescription); return -1; }
        MTLDepthStencilDescriptor *z = [MTLDepthStencilDescriptor new]; z.depthCompareFunction = MTLCompareFunctionLess; z.depthWriteEnabled = YES;
        depth_on = [dev newDepthStencilStateWithDescriptor:z]; z.depthWriteEnabled = NO; depth_off = [dev newDepthStencilStateWithDescriptor:z];

        NSMutableDictionary *names = [NSMutableDictionary new];
        for (NSString *line in [[NSString stringWithContentsOfFile:[assets stringByAppendingString:@"/icons.txt"] encoding:NSUTF8StringEncoding error:NULL] componentsSeparatedByString:@"\n"]) {
            NSArray *p = [line componentsSeparatedByString:@" "]; if (p.count == 2) names[p[0]] = [NSString stringWithFormat:@"%C", (unichar)strtoul([p[1] UTF8String], NULL, 16)];
        }
        icons = names;
        CTFontRef (^font)(NSString *) = ^CTFontRef(NSString *f) {
            NSArray *all = CFBridgingRelease(CTFontManagerCreateFontDescriptorsFromURL((__bridge CFURLRef)[NSURL fileURLWithPath:[assets stringByAppendingString:f]]));
            return all.count ? CTFontCreateWithFontDescriptor((__bridge CTFontDescriptorRef)all[0], 100, NULL) : NULL;
        };
        text_font = font(@"/fonts/Geist-SemiBold.ttf"); icon_font = font(@"/fonts/Keytray-Icons.ttf");
        if (!load(&pad, [assets stringByAppendingString:@"/models/creator-micro.glb"]) || !load(&bag, [assets stringByAppendingString:@"/models/tray.glb"])) return -1;
        pad.face = texture(CAP_PX, CAP_PX, 12, MTLPixelFormatRGBA8Unorm_sRGB, MTLTextureUsageShaderRead, true, MTLStorageModeShared);
        bag.face = texture(SLOT_PX, SLOT_PX, 45, MTLPixelFormatRGBA8Unorm_sRGB, MTLTextureUsageShaderRead, true, MTLStorageModeShared);
        uint8_t white[4] = {255, 255, 255, 255};
        for (Model *m = &pad; m; m = m == &pad ? &bag : NULL) {
            m->image[39] = texture(1, 1, 0, MTLPixelFormatRGBA8Unorm, MTLTextureUsageShaderRead, false, MTLStorageModeShared);
            [m->image[39] replaceRegion:MTLRegionMake2D(0, 0, 1, 1) mipmapLevel:0 withBytes:white bytesPerRow:4];
            NSMutableArray *t = [NSMutableArray new]; for (int i = 0; i < 39; i++) if (m->image[i]) [t addObject:m->image[i]];
            mips(t);
        }
        // Blood has no event for pinching on a trackpad.
        static id pinch;
        if (!pinch) pinch = [NSEvent addLocalMonitorForEventsMatchingMask:NSEventMaskMagnify handler:^NSEvent *(NSEvent *e) {
            char by[16]; int k = snprintf(by, sizeof by, "%.4f", 1 / fmax(1 + e.magnification, 0.2)); kt_post("pinch", by, k); return e;
        }];
        ready = true;
        return 0;
    }
}

// Cap tops, laid out on a 256 unit square like `labelFace` in design/ink/lib.js

static void put(CGContextRef c, CTFontRef font, float size, NSString *s, simd_float3 ink, float x, float y, float room) {
    CTFontRef f = CTFontCreateCopyWithAttributes(font, size, NULL, NULL);
    CGColorRef col = CGColorCreateSRGB(ink.x, ink.y, ink.z, 1);
    CTLineRef line = CTLineCreateWithAttributedString((__bridge CFAttributedStringRef)[[NSAttributedString alloc] initWithString:s attributes:@{(id)kCTFontAttributeName: (__bridge id)f, (id)kCTForegroundColorAttributeName: (__bridge id)col}]);
    double w = CTLineGetTypographicBounds(line, NULL, NULL, NULL), k = room && w > room ? fmax(room / w, 0.72) : 1;
    if (room && w * k > room) {
        CTLineRef dots = CTLineCreateWithAttributedString((__bridge CFAttributedStringRef)[[NSAttributedString alloc] initWithString:@"…" attributes:@{(id)kCTFontAttributeName: (__bridge id)f, (id)kCTForegroundColorAttributeName: (__bridge id)col}]);
        CTLineRef cut = CTLineCreateTruncatedLine(line, room / k, kCTLineTruncationEnd, dots); CFRelease(dots);
        if (cut) { CFRelease(line); line = cut; w = CTLineGetTypographicBounds(line, NULL, NULL, NULL); }
    }
    CGContextSaveGState(c); CGContextTranslateCTM(c, x - w * k / 2, y); CGContextScaleCTM(c, k, k);
    CGContextSetTextPosition(c, 0, 0); CTLineDraw(line, c); CGContextRestoreGState(c);
    CFRelease(line); CGColorRelease(col); CFRelease(f);
}
static uint32_t hex(NSString *s) { return (uint32_t)strtoul([s hasPrefix:@"#"] ? s.UTF8String + 1 : s.UTF8String, NULL, 16); }

static void paint_cap(Model *m, int layer, NSDictionary<NSString *, NSString *> *o) {
    int px = (int)m->face.width; float k = px / 256.f;
    uint32_t col = hex(o[@"color"] ?: @"292928"), body = o[@"ring"] ? hex(o[@"ring"]) : col;
    simd_float3 lin = linear(col); float y = simd_dot(lin, (simd_float3){0.2126f, 0.7152f, 0.0722f});
    simd_float3 ink = y > 0.2f ? (simd_float3){0.09f, 0.09f, 0.102f} : y > 0.05f ? 1 : (simd_float3){0.902f, 0.902f, 0.918f};
    CGColorSpaceRef srgb = CGColorSpaceCreateWithName(kCGColorSpaceSRGB); NSMutableData *a = [NSMutableData dataWithLength:px * px * 4], *b = [NSMutableData dataWithLength:px * px];
    CGContextRef c = CGBitmapContextCreate(a.mutableBytes, px, px, 8, px * 4, srgb, (CGBitmapInfo)kCGImageAlphaNoneSkipLast);
    CGContextRef g = CGBitmapContextCreate(b.mutableBytes, px, px, 8, px, NULL, (CGBitmapInfo)kCGImageAlphaOnly);
    CGContextRef both[2] = {c, g}; NSString *label = o[@"label"], *app = o[@"app"], *ch = icons[o[@"icon"] ?: @""];
    CGContextSetRGBFillColor(c, (body >> 16) / 255.f, (body >> 8 & 255) / 255.f, (body & 255) / 255.f, 1); CGContextFillRect(c, CGRectMake(0, 0, px, px));
    for (int i = 0; i < 2; i++) CGContextScaleCTM(both[i], k, k);
    CGRect dish = CGRectMake(29, 29, 198, 198);
    if (o[@"ring"]) { CGContextSetRGBFillColor(c, (col >> 16) / 255.f, (col >> 8 & 255) / 255.f, (col & 255) / 255.f, 1); CGContextFillEllipseInRect(c, dish); }
    if (o[@"outline"]) { CGContextSetRGBStrokeColor(c, 0.09, 0.09, 0.102, 1); CGContextSetLineWidth(c, 11); CGContextStrokeEllipseInRect(c, CGRectInset(dish, 5.5, 5.5)); }
    bool round = o[@"outline"] != nil; // the chosen key's circle leaves less room
    bool words = label.length > 0, drawn = [o[@"icon"] hasPrefix:@"cap-"];
    // A name too wide for one line breaks where its halves come out most alike.
    NSUInteger cut = 0; float small = label.length > 10 ? 25 : 28;
    if (words && text_font && label.length > 12) for (NSUInteger i = 1; i + 1 < label.length; i++) if ([label characterAtIndex:i] == ' ' && labs((long)i * 2 - (long)label.length) < labs((long)cut * 2 - (long)label.length)) cut = i;
    float cy = cut ? 176 : words ? 164 : 128, size = drawn ? 88 : cut ? 66 : words ? 78 : 88;
    if (app.length) {
        NSImage *im = [NSWorkspace.sharedWorkspace iconForFile:app]; float s = cut ? 78 : words ? 92 : 112;
        CGRect r = CGRectMake(128 - s / 2, cy - s / 2, s, s); CGRect ask = CGRectMake(0, 0, s * k, s * k);
        CGImageRef pic = [im CGImageForProposedRect:&ask context:nil hints:nil]; CGContextSetInterpolationQuality(c, kCGInterpolationHigh); if (pic) CGContextDrawImage(c, r, pic);
    } else if (ch && icon_font) {
        for (int i = 0; i < 2; i++) put(both[i], icon_font, size, ch, ink, 128, cy - size * 0.5f, 0);
    }
    if (words && text_font) for (int i = 0; i < 2; i++) {
        if (cut) { put(both[i], text_font, 25, [label substringToIndex:cut], ink, 128, 105, round ? 166 : 180); put(both[i], text_font, 25, [label substringFromIndex:cut + 1], ink, 128, 77, round ? 138 : 160); }
        else put(both[i], text_font, small, label, ink, 128, 114 - small, round ? 156 : 186);
    }
    // Alpha is how much light gets through: all of it where something is printed, some through a coloured cap, none through a black one.
    uint8_t *p = a.mutableBytes; const uint8_t *t = b.bytes; int base = y > 0.05f ? 140 : 0;
    for (int i = 0; i < px * px; i++) p[4 * i + 3] = (uint8_t)(base + (255 - base) * t[i] / 255);
    [m->face replaceRegion:MTLRegionMake2D(0, 0, px, px) mipmapLevel:0 slice:layer withBytes:p bytesPerRow:px * 4 bytesPerImage:0];
    CGContextRelease(c); CGContextRelease(g); CGColorSpaceRelease(srgb);
}
bool kt_scene_paint(const uint8_t *p, size_t pn, const uint8_t *l, size_t ln) {
    @autoreleasepool {
        NSString *part = [[NSString alloc] initWithBytes:p length:pn encoding:NSUTF8StringEncoding], *look = [[NSString alloc] initWithBytes:l length:ln encoding:NSUTF8StringEncoding];
        if (!part || !look || !dev || [painted[part] isEqual:look]) return false;
        painted[part] = look;
        NSMutableDictionary *o = [NSMutableDictionary new];
        for (NSString *line in [look componentsSeparatedByString:@"\n"]) { NSRange e = [line rangeOfString:@"="]; if (e.length) o[[line substringToIndex:e.location]] = [line substringFromIndex:e.location + 1]; }
        int i = [part componentsSeparatedByString:@"-"].lastObject.intValue;
        if ([part isEqual:@"knob"]) { uint32_t c = hex(o[@"color"] ?: @"292928"); knob_color = c == 0x292928 ? (simd_float3){0.0110f, 0.0110f, 0.0116f} : linear(c); knob_rough = 0.5f; }
        else if ([part hasPrefix:@"cap-"] && i >= 1 && i <= 12) { paint_cap(&pad, i - 1, o); pad.stale = true; }
        else if ([part hasPrefix:@"slot-"] && i >= 1 && i <= 45) { paint_cap(&bag, i - 1, o); bag.stale = true; }
        return true;
    }
}

// Drawing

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

uint64_t kt_scene_draw(uint32_t view, const kt_shot *s, uint32_t w, uint32_t h) {
    if (view > 1 || !w || !h || !ready) return 0;
    @autoreleasepool {
        Model *m = view ? &bag : &pad; static Ray rays[2][RAYS]; simd_float4x4 at[64]; place_all(m, s, at);
        int i = turn[view] = (turn[view] + 1) % BUSY;
        if (!color_ms[view] || color_ms[view].width != w || color_ms[view].height != h) {
            for (int k = 0; k < BUSY; k++) out[view][k] = nil;
            MTLTextureDescriptor *d = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatBGRA8Unorm_sRGB width:w height:h mipmapped:NO];
            d.textureType = MTLTextureType2DMultisample; d.sampleCount = 4; d.usage = MTLTextureUsageRenderTarget; d.storageMode = MTLStorageModeMemoryless;
            color_ms[view] = [dev newTextureWithDescriptor:d]; d.pixelFormat = MTLPixelFormatDepth32Float; depth_ms[view] = [dev newTextureWithDescriptor:d];
        }
        if (!out[view][i]) out[view][i] = texture(w, h, 0, MTLPixelFormatBGRA8Unorm_sRGB, MTLTextureUsageRenderTarget | MTLTextureUsageShaderRead, false, MTLStorageModePrivate);

        if (m->stale) { mips(@[m->face]); m->stale = false; }
        id<MTLCommandBuffer> b = [q commandBuffer];
        Frame f = {.room = {s->dark, m->desk, view, 0}};
        float now[64] = {0};
        if (view) memcpy(now, s->taken, sizeof s->taken); else { memcpy(now, s->lift, 48); memcpy(now + 12, s->press, 48); now[24] = s->knob; now[25] = s->roller; now[26] = s->knob_press; now[27] = s->roller_press; now[28] = s->cable; }
        if (!m->lit || memcmp(now, m->posed, sizeof now)) {
            // Shadows depend only on where things are, so turning the camera reuses them.
            if (!m->maps) m->maps = texture(SHADOW, SHADOW, RAYS, MTLPixelFormatDepth16Unorm, MTLTextureUsageRenderTarget | MTLTextureUsageShaderRead, false, MTLStorageModePrivate);
            memcpy(m->posed, now, sizeof now); m->lit = true; aim(rays[view], m, at, s);
            MTLRenderPassDescriptor *p = [MTLRenderPassDescriptor new]; p.renderTargetArrayLength = RAYS;
            p.depthAttachment.texture = m->maps; p.depthAttachment.loadAction = MTLLoadActionClear; p.depthAttachment.storeAction = MTLStoreActionStore; p.depthAttachment.clearDepth = 1;
            id<MTLRenderCommandEncoder> e = [b renderCommandEncoderWithDescriptor:p];
            [e setRenderPipelineState:shade_pipe]; [e setDepthStencilState:depth_on]; [e setVertexBuffer:m->vb offset:0 atIndex:0]; [e setVertexBytes:rays[view] length:sizeof rays[view] atIndex:2];
            for (int k = 0; k < m->nodes; k++) if (shown(&m->node[k], s) && m->node[k].shades) {
                [e setVertexBytes:&at[k] length:64 atIndex:1];
                [e drawIndexedPrimitives:MTLPrimitiveTypeTriangle indexCount:m->node[k].count indexType:MTLIndexTypeUInt32 indexBuffer:m->ib indexBufferOffset:m->node[k].first * 4 instanceCount:RAYS];
            }
            [e endEncoding];
            if (!m->open) m->open = texture(DESK, DESK, 0, MTLPixelFormatR16Float, MTLTextureUsageRenderTarget | MTLTextureUsageShaderRead, false, MTLStorageModePrivate);
            p = [MTLRenderPassDescriptor new]; p.colorAttachments[0].texture = m->open; p.colorAttachments[0].storeAction = MTLStoreActionStore;
            e = [b renderCommandEncoderWithDescriptor:p]; [e setRenderPipelineState:open_pipe]; [e setVertexBytes:&f length:sizeof f atIndex:3]; [e setFragmentBytes:&f length:sizeof f atIndex:3];
            [e setFragmentBytes:rays[view] length:sizeof rays[view] atIndex:2]; [e setFragmentTexture:m->maps atIndex:0];
            [e drawPrimitives:MTLPrimitiveTypeTriangleStrip vertexStart:0 vertexCount:4]; [e endEncoding];
        }

        Camera c = camera(s, w, h);
        f.vp = view_projection(c); f.to_pad = simd_inverse(m->root); f.eye = simd_make_float4(c.eye, 0);
 f.focus = (simd_float4){s->hover, s->selected, h, s->shared};
        if (!view) {
            simd_float3 e[8], k[12]; simd_float2 grid[12];
            edge_lights(s->edge, s->time, e);
            for (int n = 0; n < 12; n++) { int r = n < 2 ? 0 : n < 6 ? 1 : n < 10 ? 2 : 3, x = n < 2 ? n + 1 : n < 6 ? n - 2 : n < 10 ? n - 6 : n - 9; f.key_at[n] = (simd_float4){(x - 1.5f) * 1.905f, 0.2f, (r - 1.5f) * 1.905f, 0}; grid[n] = (simd_float2){(x - 1.5f) / 1.5f, (r - 1.5f) / 1.5f}; }
            key_lights(s->keys, s->time, grid, k);
            static const simd_float2 round_edge[8] = {{-1.9f, -4.75f}, {1.9f, -4.75f}, {4.75f, -1.9f}, {4.75f, 1.9f}, {1.9f, 4.75f}, {-1.9f, 4.75f}, {-4.75f, 1.9f}, {-4.75f, -1.9f}};
            for (int n = 0; n < 8; n++) { f.edge[n] = simd_make_float4(e[n], 0); f.edge_at[n] = (simd_float4){round_edge[n].x, -0.45f, round_edge[n].y, 0}; f.room.w = fmaxf(f.room.w, simd_reduce_max(e[n])); }
            for (int n = 0; n < 12; n++) f.key[n] = simd_make_float4(k[n], 0);
            for (int n = 0; n < 3; n++) { float on = (int)lroundf(s->layer) == n + 1 ? s->leds : 0; f.led[n] = (simd_float4){1, 0.93f, 0.78f, 0} * on; f.led_at[n] = simd_make_float4(led_at[n], 0); }
        }

        MTLRenderPassDescriptor *p = [MTLRenderPassDescriptor new];
        p.colorAttachments[0].texture = color_ms[view]; p.colorAttachments[0].resolveTexture = out[view][i]; p.colorAttachments[0].loadAction = MTLLoadActionClear; p.colorAttachments[0].clearColor = MTLClearColorMake(0, 0, 0, 0); p.colorAttachments[0].storeAction = MTLStoreActionMultisampleResolve;
        p.depthAttachment.texture = depth_ms[view]; p.depthAttachment.loadAction = MTLLoadActionClear; p.depthAttachment.clearDepth = 1; p.depthAttachment.storeAction = MTLStoreActionDontCare;
        id<MTLRenderCommandEncoder> e = [b renderCommandEncoderWithDescriptor:p];
        [e setFrontFacingWinding:MTLWindingCounterClockwise]; [e setCullMode:MTLCullModeBack]; [e setDepthStencilState:depth_on];
        [e setVertexBuffer:m->vb offset:0 atIndex:0]; [e setVertexBytes:&f length:sizeof f atIndex:3]; [e setFragmentBytes:&f length:sizeof f atIndex:3];
        [e setFragmentBytes:rays[view] length:sizeof rays[view] atIndex:2]; [e setFragmentTexture:m->maps atIndex:0]; [e setFragmentTexture:m->face atIndex:2];
        [e setRenderPipelineState:part_pipe];
        for (int k = 0; k < m->nodes; k++) {
            const Node *o = &m->node[k]; if (!shown(o, s)) continue;
            [e setVertexBytes:&at[k] length:64 atIndex:1];
            for (int g = o->piece; g < o->piece + o->pieces; g++) {
                Part part = m->piece[g].part;
                if (!view && !strcmp(o->name, "knob") && g == o->piece) { part.color = simd_make_float4(knob_color, 1); part.rough = knob_rough; }
                [e setFragmentBytes:&part length:sizeof part atIndex:4]; [e setFragmentTexture:m->image[m->piece[g].image < 0 ? 39 : m->piece[g].image] atIndex:1];
                [e drawIndexedPrimitives:MTLPrimitiveTypeTriangle indexCount:m->piece[g].count indexType:MTLIndexTypeUInt32 indexBuffer:m->ib indexBufferOffset:m->piece[g].first * 4];
            }
        }
        [e setRenderPipelineState:desk_pipe]; [e setCullMode:MTLCullModeNone]; [e setFragmentTexture:m->open atIndex:3]; [e setDepthStencilState:depth_off]; [e drawPrimitives:MTLPrimitiveTypeTriangleStrip vertexStart:0 vertexCount:4];
        [e endEncoding]; [b commit]; [b waitUntilCompleted];
        return (uint64_t)(uintptr_t)(__bridge void *)out[view][i];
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
