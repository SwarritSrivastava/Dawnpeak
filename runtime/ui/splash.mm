// The start screen's background (splash.h). The player's own picture when there is one (rt_user_splash: splash.jpg /
// splash.png in the data folder, decoded with stb_image), shown filling the window; else Dawnpeak's own art, drawn
// here: a snowy mountain under a tear of light in the sky, firs, swaying grass and petals on the wind. The menu sits on
// the left, so the mountain is on the right. The start screen lays its
// dark banners over either, which keep its text readable.
#ifdef __APPLE__
#import <Metal/Metal.h>
#endif
#include <algorithm>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <vector>

#include "imgui.h"
#include "imgui_internal.h"  // (ImDrawListSharedData: the white pixel's UV for hand-made geometry)
#include "splash.h"

#include "imageload.h"  // (stb_image, JPEG / PNG: SDL 3.2, which the distributions ship, has no SDL_LoadPNG)

extern "C" {
#include "paths.h"
#ifdef __APPLE__
void *ui_metal_device(void);
#else
uint64_t vk_imgui_texture_rgba(const void *rgba, int w, int h);  // runtime/nvn/vulkan/imgui_glue.cpp
void vk_imgui_texture_free(uint64_t tex);
#endif
}

// ------------------------------------------------------------------ the player's picture
static ImTextureID g_tex;
static int g_tex_w, g_tex_h;
#ifdef __APPLE__
static id<MTLTexture> g_mtl_tex;  // (ImGui only holds the pointer)
#endif

void splash_load(void) {
    splash_unload();
    char path[1100];
    if (!rt_user_splash(path, sizeof path)) return;
    int w, h;
    if (!rt_image_info(path, &w, &h) || w <= 0 || h <= 0 || w > 8192 || h > 8192) {
        fprintf(stderr, "[splash] %s: not a JPEG / PNG up to 8192x8192, using the default art\n", path);
        return;
    }
    unsigned char *px = rt_image_rgba(path, &w, &h);
    if (!px) {
        fprintf(stderr, "[splash] %s: %s, using the default art\n", path, rt_image_error());
        return;
    }
#ifdef __APPLE__
    id<MTLDevice> dev = (__bridge id<MTLDevice>)ui_metal_device();
    MTLTextureDescriptor *td = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA8Unorm
                                                                                   width:w height:h mipmapped:NO];
    g_mtl_tex = [dev newTextureWithDescriptor:td];
    if (g_mtl_tex) {
        [g_mtl_tex replaceRegion:MTLRegionMake2D(0, 0, w, h) mipmapLevel:0 withBytes:px bytesPerRow:(NSUInteger)w * 4];
        g_tex = (ImTextureID)(intptr_t)(__bridge void *)g_mtl_tex;
    }
#else
    g_tex = (ImTextureID)vk_imgui_texture_rgba(px, w, h);
#endif
    rt_image_free(px);
    if (g_tex) g_tex_w = w, g_tex_h = h;
    fprintf(stderr, "[splash] %s (%dx%d)%s\n", path, w, h, g_tex ? "" : ": no texture, using the default art");
}

void splash_unload(void) {
    if (!g_tex) return;
#ifdef __APPLE__
    g_mtl_tex = nil;
#else
    vk_imgui_texture_free((uint64_t)g_tex);
#endif
    g_tex = 0;
}

bool splash_is_user(void) { return g_tex != 0; }

// ------------------------------------------------------------------ drawing helpers
static ImU32 rgba(uint32_t rgb, float a = 1) {
    return IM_COL32(rgb >> 16 & 255, rgb >> 8 & 255, rgb & 255, (int)(a * 255 + 0.5f));
}

// A filled (concave) polygon shaded from ca at a to cb at b (a linear gradient). ImGui anti-aliases clockwise
// outlines (on screen, y down) outwards: counter-clockwise ones are turned around first.
static void fill_grad(ImDrawList *dl, const ImVec2 *p, int n, ImVec2 a, ImVec2 b, ImU32 ca, ImU32 cb) {
    float area = 0;
    for (int i = 0; i < n; i++) area += p[i].x * p[(i + 1) % n].y - p[(i + 1) % n].x * p[i].y;
    std::vector<ImVec2> rev;
    if (area < 0) rev.assign(p, p + n), std::reverse(rev.begin(), rev.end()), p = rev.data();
    int v0 = dl->VtxBuffer.Size;
    dl->AddConcavePolyFilled(p, n, IM_COL32_WHITE);
    ImVec2 d(b.x - a.x, b.y - a.y);
    float dd = d.x * d.x + d.y * d.y;
    ImVec4 A = ImGui::ColorConvertU32ToFloat4(ca), B = ImGui::ColorConvertU32ToFloat4(cb);
    for (int i = v0; i < dl->VtxBuffer.Size; i++) {
        ImDrawVert &v = dl->VtxBuffer[i];
        float f = dd > 0 ? ((v.pos.x - a.x) * d.x + (v.pos.y - a.y) * d.y) / dd : 0;
        f = f < 0 ? 0 : f > 1 ? 1 : f;
        float fringe = (float)(v.col >> IM_COL32_A_SHIFT & 255) / 255.0f;  // (0 on the anti-aliased edge)
        v.col = ImGui::ColorConvertFloat4ToU32(ImVec4(A.x + (B.x - A.x) * f, A.y + (B.y - A.y) * f,
                                                      A.z + (B.z - A.z) * f, (A.w + (B.w - A.w) * f) * fringe));
    }
}


// A soft round glow: inner at the centre, mid at mid_at of the radius, nothing at the edge
static void glow(ImDrawList *dl, ImVec2 c, float r, ImU32 inner, ImU32 mid, float mid_at) {
    const int N = 72;
    ImU32 out = mid & ~IM_COL32_A_MASK;
    ImVec2 uv = dl->_Data->TexUvWhitePixel;
    dl->PrimReserve(N * 3 + N * 6, 1 + 2 * N);
    unsigned base = dl->_VtxCurrentIdx;
    dl->PrimWriteVtx(c, uv, inner);
    for (int ring = 0; ring < 2; ring++)
        for (int i = 0; i < N; i++) {
            float a = i * 6.2831853f / N, rr = ring ? r : r * mid_at;
            dl->PrimWriteVtx(ImVec2(c.x + cosf(a) * rr, c.y + sinf(a) * rr), uv, ring ? out : mid);
        }
    for (int i = 0; i < N; i++) {
        unsigned j = (i + 1) % N, a = base + 1 + i, b = base + 1 + j, a2 = a + N, b2 = b + N;
        dl->PrimWriteIdx((ImDrawIdx)base), dl->PrimWriteIdx((ImDrawIdx)a), dl->PrimWriteIdx((ImDrawIdx)b);
        dl->PrimWriteIdx((ImDrawIdx)a), dl->PrimWriteIdx((ImDrawIdx)b2), dl->PrimWriteIdx((ImDrawIdx)b);
        dl->PrimWriteIdx((ImDrawIdx)a), dl->PrimWriteIdx((ImDrawIdx)a2), dl->PrimWriteIdx((ImDrawIdx)b2);
    }
}

// a small repeatable pseudo-random number in 0..1 (where trees, blades of grass and petals go)
static float hash01(uint32_t x) {
    x ^= x >> 16, x *= 0x7feb352d, x ^= x >> 15, x *= 0x846ca68b, x ^= x >> 16;
    return (x & 0xFFFFFF) / 16777216.0f;
}

static ImU32 mix(ImU32 a, ImU32 b, float f) {
    ImVec4 A = ImGui::ColorConvertU32ToFloat4(a), B = ImGui::ColorConvertU32ToFloat4(b);
    return ImGui::ColorConvertFloat4ToU32(ImVec4(A.x + (B.x - A.x) * f, A.y + (B.y - A.y) * f, A.z + (B.z - A.z) * f,
                                                 A.w + (B.w - A.w) * f));
}

// ------------------------------------------------------------------ Dawnpeak's own art
// A wild highland at daybreak, drawn here (nothing of the game's): a snowy mountain under a tear of light in the sky,
// ridges fading into the haze, firs, and tall grass swaying with petals on the wind. The menu and the game files card sit
// on the left, so the mountain is on the right.

// A blade of grass from (x, y), `h` tall, its tip `bend` aside; darker at the root
static void blade(ImDrawList *dl, float x, float y, float w, float h, float bend, ImU32 root, ImU32 tip) {
    ImVec2 p[5] = {ImVec2(x - w, y), ImVec2(x - w * 0.55f + bend * 0.3f, y - h * 0.55f), ImVec2(x + bend, y - h),
                   ImVec2(x + w * 0.55f + bend * 0.3f, y - h * 0.55f), ImVec2(x + w, y)};
    fill_grad(dl, p, 5, ImVec2(x, y), ImVec2(x + bend, y - h), root, tip);
}

// A ridge across the window: rolling hills around height y, `amp` high, down to the window's bottom
static void ridge(ImDrawList *dl, float W, float H, float y, float amp, uint32_t seed, ImU32 top, ImU32 bottom) {
    enum { N = 40 };
    ImVec2 p[N + 3];
    for (int i = 0; i <= N; i++) {
        float u = (float)i / N, a = 6.2831853f;
        float h = 0.5f * sinf(a * (1.1f * u + hash01(seed))) + 0.3f * sinf(a * (2.7f * u + hash01(seed + 1))) +
                  0.14f * sinf(a * (6.1f * u + hash01(seed + 2)));
        p[i] = ImVec2(u * W, y - amp * h);
    }
    p[N + 1] = ImVec2(W, H), p[N + 2] = ImVec2(0, H);
    fill_grad(dl, p, N + 3, ImVec2(0, y - amp), ImVec2(0, y + amp * 2.5f), top, bottom);
}

// A fir: tiers of branches, each wider than the one above
static void fir(ImDrawList *dl, float x, float ground, float h, ImU32 top, ImU32 bottom) {
    dl->AddRectFilled(ImVec2(x - h * 0.025f, ground - h * 0.2f), ImVec2(x + h * 0.025f, ground), bottom);
    for (int i = 4; i >= 0; i--) {
        float y0 = ground - h + i * h * 0.155f, y1 = y0 + h * 0.27f, w = h * (0.09f + 0.045f * i);
        ImVec2 p[3] = {ImVec2(x, y0), ImVec2(x + w, y1), ImVec2(x - w, y1)};
        fill_grad(dl, p, 3, ImVec2(0, ground - h), ImVec2(0, ground - h * 0.1f), top, bottom);
    }
}

static void highland_art(ImDrawList *dl, ImVec2 sz, float t) {
    float W = sz.x, H = sz.y, s = H / 720.0f;
    dl->AddRectFilledMultiColor(ImVec2(0, 0), ImVec2(W, H * 0.40f), rgba(0x14284e), rgba(0x1d3f70), rgba(0x5f97b8), rgba(0x3a6a94));
    dl->AddRectFilledMultiColor(ImVec2(0, H * 0.40f), ImVec2(W, H * 0.75f), rgba(0x3a6a94), rgba(0x5f97b8), rgba(0xf3d9b0), rgba(0xa9b6b0));
    ImVec2 m(W * 0.76f, H * 0.27f);  // the summit
    glow(dl, ImVec2(m.x, H * 0.52f), H * 0.75f, rgba(0xfff0c8, 0.40f), rgba(0xffdca0, 0.16f), 0.4f);
    {   // the tear of light above it, breathing slowly
        float k = 0.85f + 0.15f * sinf(t * 0.8f);
        ImVec2 c(m.x + 0.03f * H, H * 0.13f);
        glow(dl, c, H * 0.26f, rgba(0xd9f4ff, 0.50f * k), rgba(0x8fd0ff, 0.17f * k), 0.35f);
        ImVec2 z[10] = {ImVec2(-0.19f, 0.020f), ImVec2(-0.09f, -0.016f), ImVec2(-0.045f, -0.004f), ImVec2(0.035f, -0.034f), ImVec2(0.08f, -0.018f),
                        ImVec2(0.20f, -0.045f), ImVec2(0.10f, 0.008f), ImVec2(0.055f, 0.002f), ImVec2(-0.02f, 0.030f), ImVec2(-0.07f, 0.012f)};
        for (auto &q : z) q = ImVec2(c.x + q.x * H, c.y + q.y * H * (0.9f + 0.1f * k));
        fill_grad(dl, z, 10, ImVec2(c.x - 0.19f * H, c.y), ImVec2(c.x + 0.20f * H, c.y), rgba(0xa8dcff, 0.95f), rgba(0xffffff));
    }
    ridge(dl, W, H, H * 0.60f, H * 0.045f, 11, rgba(0x86a8b8), rgba(0xc4c8bc));
    {   // the mountain: a lit side, a shaded side, snow on the summit
        ImVec2 l[6] = {m, ImVec2(m.x + 0.015f * H, H * 0.42f), ImVec2(m.x - 0.02f * H, H * 0.70f), ImVec2(m.x - 0.56f * H, H * 0.70f),
                       ImVec2(m.x - 0.33f * H, H * 0.55f), ImVec2(m.x - 0.13f * H, H * 0.375f)};
        ImVec2 r[6] = {m, ImVec2(m.x + 0.10f * H, H * 0.36f), ImVec2(m.x + 0.29f * H, H * 0.54f), ImVec2(m.x + 0.52f * H, H * 0.70f),
                       ImVec2(m.x - 0.02f * H, H * 0.70f), ImVec2(m.x + 0.015f * H, H * 0.42f)};
        fill_grad(dl, l, 6, m, ImVec2(m.x, H * 0.70f), rgba(0x4d6f93), rgba(0x9fb0b0));
        fill_grad(dl, r, 6, m, ImVec2(m.x, H * 0.70f), rgba(0x7f9cb4), rgba(0xc6c4b2));
        ImVec2 sl[6] = {m, ImVec2(m.x + 0.010f * H, H * 0.375f), ImVec2(m.x - 0.025f * H, H * 0.355f), ImVec2(m.x - 0.055f * H, H * 0.415f),
                        ImVec2(m.x - 0.085f * H, H * 0.370f), ImVec2(m.x - 0.130f * H, H * 0.375f)};
        ImVec2 sr[6] = {m, ImVec2(m.x + 0.10f * H, H * 0.36f), ImVec2(m.x + 0.135f * H, H * 0.393f), ImVec2(m.x + 0.085f * H, H * 0.385f),
                        ImVec2(m.x + 0.05f * H, H * 0.435f), ImVec2(m.x + 0.010f * H, H * 0.375f)};
        fill_grad(dl, sl, 6, m, ImVec2(m.x, H * 0.42f), rgba(0xc4dcee), rgba(0x9fbdd6));
        fill_grad(dl, sr, 6, m, ImVec2(m.x, H * 0.42f), rgba(0xffffff), rgba(0xe6eef0));
    }
    ridge(dl, W, H, H * 0.675f, H * 0.030f, 23, rgba(0x6f958a), rgba(0x8fa888));
    ridge(dl, W, H, H * 0.735f, H * 0.030f, 37, rgba(0x4d7a5c), rgba(0x3c6446));
    for (uint32_t i = 0; i < 26; i++) {  // firs, thicker towards the right edge
        float x = W * (0.36f + 0.66f * powf(hash01(i * 5 + 1), 0.7f)), h = H * (0.05f + 0.06f * hash01(i * 5 + 2));
        fir(dl, x, H * (0.745f + 0.035f * hash01(i * 5 + 3)), h, rgba(0x35604f), rgba(0x1f4034));
    }
    fir(dl, W * 0.955f, H * 0.90f, H * 0.36f, rgba(0x2b5647), rgba(0x12291f));
    fir(dl, W * 0.565f, H * 0.86f, H * 0.21f, rgba(0x2f5b4a), rgba(0x173026));
    ridge(dl, W, H, H * 0.82f, H * 0.018f, 53, rgba(0x7a9a4c), rgba(0x24472a));
    for (uint32_t i = 0; i < 420; i++) {  // grass, taller in front, swaying
        float f = hash01(i * 4 + 900), y = H * (0.83f + 0.20f * f), x = hash01(i * 4 + 901) * W * 1.04f - W * 0.02f;
        float h = H * (0.03f + 0.12f * f) * (0.7f + 0.6f * hash01(i * 4 + 902));
        float light = 1 - fminf(fabsf(x - W * 0.76f) / (W * 0.55f), 1);
        float bend = h * (0.24f * sinf(t * 1.2f + x * 0.007f / s + hash01(i * 4 + 903) * 1.5f) + 0.16f);
        blade(dl, x, y, H * (0.0022f + 0.003f * f), h, bend, mix(rgba(0x2f5a30), rgba(0x0f2616), f),
              mix(rgba(0x5f8a42), rgba(0xe8e79a), light * (1 - 0.35f * f)));
    }
    for (uint32_t i = 0; i < 60; i++) {  // petals on the wind
        float vx = 24 + 30 * hash01(i * 6 + 400), vy = 5 + 10 * hash01(i * 6 + 401), r = (1.6f + 1.8f * hash01(i * 6 + 402)) * s;
        float x = fmodf(hash01(i * 6 + 403) * W + t * vx * s, W + 40) - 20;
        float y = fmodf(hash01(i * 6 + 404) * H + t * vy * s, H + 40) - 20 + sinf(t * 1.4f + i) * 8 * s;
        dl->AddEllipseFilled(ImVec2(x, y), ImVec2(r, r * 0.55f), hash01(i * 6 + 405) < 0.5f ? rgba(0xffe4ec, 0.85f) : rgba(0xfffaf0, 0.85f),
                             t * (1 + hash01(i)) + i, 10);
    }
    ImU32 v = rgba(0x060c18, 0.45f), z = rgba(0x060c18, 0);  // darker at the edges
    dl->AddRectFilledMultiColor(ImVec2(0, 0), ImVec2(W, H * 0.20f), v, v, z, z);
    dl->AddRectFilledMultiColor(ImVec2(0, H * 0.84f), sz, z, z, v, v);
}

void splash_draw(ImDrawList *dl, ImVec2 sz, float t) {
    if (!g_tex) { highland_art(dl, sz, t); return; }
    // the picture fills the window (cropped to its shape, centred)
    float ia = (float)g_tex_w / g_tex_h, da = sz.x / sz.y;
    ImVec2 uv0(0, 0), uv1(1, 1);
    if (ia > da) uv0.x = (1 - da / ia) * 0.5f, uv1.x = 1 - uv0.x;
    else uv0.y = (1 - ia / da) * 0.5f, uv1.y = 1 - uv0.y;
    dl->AddImage(g_tex, ImVec2(0, 0), sz, uv0, uv1);
    dl->AddRectFilled(ImVec2(0, 0), sz, IM_COL32(4, 8, 20, 56));  // (a touch darker: the text stays the brightest)
}
