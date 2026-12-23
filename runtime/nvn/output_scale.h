// Output resolution (runtime/nvn/output_scale.c), shared by the Metal and Vulkan backends.
#pragma once

typedef struct {
    double sx, sy;             // render-target scale (relative to the game's 1920x1080 sizes)
    double scene_sx, scene_sy; // the smaller 16:9 targets' scale (vulkan/textures.c RS_SCENE)
    double vx, vy, vw, vh;     // where the image is drawn in the window (pixels)
} OutScale;

// dw x dh: the window's drawable size in pixels
void output_scale(double dw, double dh, OutScale *o);
// Fullscreen on a size the display has no mode for (runtime/window_size.c): output_scale ran on that iw x ih image
// size; this moves its placement onto the sw x sh screen (scaled to fit, centred).
void output_scale_screen(double sw, double sh, int iw, int ih, OutScale *o);
int rt_antialias(void);  // Video > Anti-aliasing (settings.h AA_*), or DAWNPEAK_AA_AT's
