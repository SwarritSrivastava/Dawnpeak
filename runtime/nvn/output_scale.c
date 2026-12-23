// Output resolution, shared by the Metal and Vulkan backends (each calls output_scale() once per presented frame).
// Render targets the game sizes for the Switch's 1920x1080 screen are allocated at (sx, sy) times their size, so the
// 3D image, the HUD and the menus are drawn at the window's resolution; smaller 16:9 targets take (scene_sx, scene_sy)
// (vulkan/textures.c RS_OUT / RS_SCENE). The image is then drawn into (vx, vy, vw, vh) of the window: the game keeps
// its 16:9 framing, with bars on a window of another shape. The window size itself is runtime/window_size.c's.
// Test override: DAWNPEAK_SCALE=<f> (render height = 1080 x f).
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../settings.h"
#include "output_scale.h"

#define MAX_TEX 16384.0
#define SCENE_LINES 900.0  // the height the RS_SCENE targets are measured against

void output_scale(double dw, double dh, OutScale *o) {
    static double forced = -1;
    if (forced < 0) forced = getenv("DAWNPEAK_SCALE") ? atof(getenv("DAWNPEAK_SCALE")) : 0;
    double fit = fmin(dw / 1920.0, dh / 1080.0);
    double s = fmax(forced > 0 ? forced : fit, 0.1);  // (a tiny window)
    s = fmin(s, MAX_TEX / 1920.0);
    o->sx = o->sy = s;
    o->scene_sx = o->scene_sy = fmin(s * 1080.0 / SCENE_LINES, MAX_TEX / 1920.0);
    o->vw = 1920.0 * fit, o->vh = 1080.0 * fit;
    o->vx = (dw - o->vw) / 2, o->vy = (dh - o->vh) / 2;
}

void output_scale_screen(double sw, double sh, int iw, int ih, OutScale *o) {
    double k = fmin(sw / iw, sh / ih), ox = (sw - iw * k) / 2, oy = (sh - ih * k) / 2;
    o->vx = ox + o->vx * k; o->vy = oy + o->vy * k;
    o->vw *= k; o->vh *= k;
}

// Video > Anti-aliasing (settings.h AA_*). Test override: DAWNPEAK_AA_AT=<frame>:<off|smaa>,... from that presented
// frame on (same-view A/B in one run).
uint64_t renderer_present_count(void);
int rt_antialias(void) {
    static int n = -1;
    static unsigned long long at[8];
    static int mode[8];
    if (n < 0) {
        n = 0;
        for (const char *e = getenv("DAWNPEAK_AA_AT"); e && *e && n < 8;) {
            char name[16] = "";
            if (sscanf(e, "%llu:%15[^,]", &at[n], name) != 2) break;
            mode[n++] = !strcmp(name, "smaa") ? AA_SMAA : AA_OFF;
            e = strchr(e, ',');
            if (e) e++;
        }
    }
    int r = g_settings.antialias;
    uint64_t frame = n ? renderer_present_count() : 0;
    for (int i = 0; i < n; i++)
        if (frame >= at[i]) r = mode[i];
    return r;
}
