// The game's button prompts, for the device in use.
//
// The game draws each button in a prompt (HUD hints, menus, the key guide) as a small texture of its layouts'
// archives (bin/appli/*/bin/*.arc, "button_icon_A_00^t"...): the letter in the colour channel, dark on white, the
// button's outline in the alpha. Which texture a prompt uses is the layout's business, so the textures are what change:
// each is recognised by its contents, and on upload its texels are replaced by an icon drawn here at the same place and
// size: a keycap or mouse button from the keyboard bindings, an Xbox or PlayStation button through the controller
// bindings, or the game's own. The files are never touched, and nothing of the game's is shipped: shapes are drawn,
// labels set in Fira Sans (OFL, third_party/fonts).
//
// A texture goes up again whenever what to show changes (glyphs_generation), so prompts on screen follow at once.
//
// DAWNPEAK_GLYPH_DUMP=1 (debugging): every small block-compressed texture is saved as build/glyph_<w>x<h>_<hash>.pgm (the
// colour channel, the alpha below it), and what is drawn for an icon beside it.
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "glyphs.h"
#include "../input_bind.h"
#include "../paths.h"
#include "../rt.h"
#include "../settings.h"

#define STBTT_STATIC
#define STB_TRUETYPE_IMPLEMENTATION
#include "../../third_party/imgui/imstb_truetype.h"

// ---- the game's icons
enum { DIR_U = 1, DIR_D = 2, DIR_L = 4, DIR_R = 8, DIR_ALL = 15 };
enum { G_BUTTON, G_LSTICK, G_RSTICK, G_HUD_MINUS };       // a button (slot: BIND_*); a stick (its directions); hud_pool
enum { TEX_LA, TEX_A, TEX_RGBA };                         // BC5: colour, alpha; BC4: alpha; BC3
typedef struct { uint64_t hash; uint8_t w, h, tex, kind, slot; } Icon;
static const Icon k_icons[] = {  // (FNV-1a of level 0's blocks, version 1.1.1; another version's changed icon stays the game's)
    {0x9a1925f9cc0f6f9bull, 42, 42, TEX_LA, G_BUTTON, BIND_A},       // button_icon_A_00^t
    {0xdc0cb501aea01e5full, 42, 42, TEX_RGBA, G_BUTTON, BIND_A},     // button_icon_A_00^q
    {0xea4302b91f9b52d8ull, 38, 38, TEX_A, G_BUTTON, BIND_A},        // button_icon_A_01^s (the letter alone)
    {0x9038fdda77299d6bull, 42, 42, TEX_LA, G_BUTTON, BIND_B},       // button_icon_B_00^t
    {0x1f8eef24e1a8c921ull, 42, 42, TEX_LA, G_BUTTON, BIND_X},       // button_icon_X_00^t
    {0x21a24f2e7bd84be9ull, 42, 42, TEX_RGBA, G_BUTTON, BIND_X},     // button_icon_X_00^q
    {0x6aad16d84194468aull, 42, 42, TEX_LA, G_BUTTON, BIND_Y},       // button_icon_Y_00^t
    {0x4bdf2c7fdf2711cdull, 42, 42, TEX_LA, G_BUTTON, BIND_L},       // button_icon_L_00^t
    {0xbef7b0d5f61c7751ull, 56, 46, TEX_LA, G_BUTTON, BIND_L},       // button_icon_L_round_00^t
    {0x8e7394372e02eedfull, 42, 42, TEX_LA, G_BUTTON, BIND_R},       // button_icon_R_00^t
    {0x1dedf16eec92c8abull, 52, 40, TEX_LA, G_BUTTON, BIND_R},       // button_icon_R_l_00^t
    {0xe5ce9f45cfa7b365ull, 56, 46, TEX_LA, G_BUTTON, BIND_R},       // button_icon_R_round_00^t
    {0x63e140907f3fafa7ull, 56, 52, TEX_LA, G_BUTTON, BIND_ZL},      // button_icon_ZL_l_00^t
    {0xeb1722c62caa7ae3ull, 56, 46, TEX_LA, G_BUTTON, BIND_ZL},      // button_icon_ZL_round_00^t
    {0x8830766e64a8cbe8ull, 56, 52, TEX_LA, G_BUTTON, BIND_ZR},      // button_icon_ZR_l_00^t
    {0x284e756993e7445bull, 56, 46, TEX_LA, G_BUTTON, BIND_ZR},      // button_icon_ZR_round_00^t
    {0x9c56f6006f808427ull, 42, 42, TEX_LA, G_BUTTON, BIND_MINUS},   // button_icon_minus_00^t
    {0xd49c5aecafc30281ull, 42, 42, TEX_LA, G_BUTTON, BIND_PLUS},    // button_icon_plus_00^t
    {0xf7bb7890bc654bf0ull, 42, 42, TEX_LA, G_BUTTON, BIND_LSTICK},  // button_icon_stick_push_l_00^t
    {0x2c9afafbec33a54bull, 42, 42, TEX_LA, G_BUTTON, BIND_RSTICK},  // button_icon_stick_push_r_00^t
    {0xb459e603eae2ac5cull, 42, 42, TEX_LA, G_LSTICK, DIR_ALL},          // button_icon_stick_l_00^t
    {0x11995e2d913f43deull, 42, 42, TEX_LA, G_RSTICK, DIR_ALL},      // button_icon_stick_r_00^t
    {0x0dfc9989949590d7ull, 38, 38, TEX_A, G_HUD_MINUS, BIND_MINUS}, // (the HUD's corner: the sign alone, on a round button)
    {0x9e217a0d68eaf5d3ull, 38, 38, TEX_A, G_BUTTON, BIND_UP},       // (likewise: the d-pad's arrow, beside the satchel)
    {0xfd53655489a108ceull, 42, 42, TEX_LA, G_RSTICK, DIR_L | DIR_R},  // button_icon_stick_lr_r_00^t
    {0x469176d186469612ull, 42, 42, TEX_LA, G_RSTICK, DIR_U},        // (the same pushed up, down, both)
    {0x167c85b6008f6926ull, 42, 42, TEX_LA, G_RSTICK, DIR_D},
    {0x3b92ccce076d2283ull, 42, 42, TEX_LA, G_RSTICK, DIR_U | DIR_D},
    {0x1cafabfe3341848cull, 42, 42, TEX_LA, G_BUTTON, BIND_ZL},      // (the map's)
    {0x452f1c64ffb5175dull, 42, 42, TEX_LA, G_BUTTON, BIND_ZR},
};

// The HUD's "-" sign is also the map's zoom slider's, which is no button. The HUD's is in the memory pool that has the
// satchel's arrow (its archive's textures).
#define HUD_ARROW 0x9e217a0d68eaf5d3ull
static uint64_t hud_pool;

static uint64_t fnv1a(const uint8_t *p, uint64_t n) {
    uint64_t h = 0xcbf29ce484222325ull;
    for (uint64_t i = 0; i < n; i++) h = (h ^ p[i]) * 0x100000001b3ull;
    return h;
}

// ---- BC4 (BC5: two of them a block; BC3: alpha, then colour)
static void bc4_decode(const uint8_t *in, uint32_t step, uint32_t wb, uint32_t hb, uint8_t *img) {
    for (uint32_t i = 0; i < wb * hb; i++) {
        const uint8_t *k = in + i * step;
        int a = k[0], b = k[1], pal[8] = {a, b, 0, 0, 0, 0, 0, 255};
        for (int j = 1; j < (a > b ? 7 : 5); j++) pal[j + 1] = a > b ? ((7 - j) * a + j * b) / 7 : ((5 - j) * a + j * b) / 5;
        uint64_t bits = 0;
        for (int j = 0; j < 6; j++) bits |= (uint64_t)k[2 + j] << (8 * j);
        for (uint32_t j = 0; j < 16; j++)
            img[(i / wb * 4 + j / 4) * wb * 4 + i % wb * 4 + j % 4] = (uint8_t)pal[bits >> (3 * j) & 7];
    }
}

static void block_range(const uint8_t *img, uint32_t wb, uint32_t i, uint8_t v[16], int *lo, int *hi) {
    *lo = 255, *hi = 0;
    for (uint32_t j = 0; j < 16; j++) {
        v[j] = img[(i / wb * 4 + j / 4) * wb * 4 + i % wb * 4 + j % 4];
        if (v[j] < *lo) *lo = v[j];
        if (v[j] > *hi) *hi = v[j];
    }
}

static void bc4_encode(const uint8_t *img, uint32_t wb, uint32_t hb, uint8_t *out, uint32_t step) {
    for (uint32_t i = 0; i < wb * hb; i++) {
        uint8_t v[16], *k = out + i * step;
        int lo, hi;
        block_range(img, wb, i, v, &lo, &hi);
        uint64_t bits = 0;
        for (int j = 0; j < 16 && hi > lo; j++) {  // (seven steps from hi to lo: index 0, 2..7, 1)
            int q = ((hi - v[j]) * 7 + (hi - lo) / 2) / (hi - lo);
            bits |= (uint64_t)(q == 0 ? 0 : q == 7 ? 1 : q + 1) << (3 * j);
        }
        k[0] = (uint8_t)hi, k[1] = (uint8_t)lo;
        for (int j = 0; j < 6; j++) k[2 + j] = (uint8_t)(bits >> (8 * j));
    }
}

// BC3's colour half, a grey image: two 5:6:5 greys and two steps between them
static void grey_encode(const uint8_t *img, uint32_t wb, uint32_t hb, uint8_t *out, uint32_t step) {
    for (uint32_t i = 0; i < wb * hb; i++) {
        uint8_t v[16], *k = out + i * step;
        int lo, hi;
        block_range(img, wb, i, v, &lo, &hi);
        uint32_t c0 = (uint32_t)(hi >> 3) << 11 | (uint32_t)(hi >> 2) << 5 | (uint32_t)(hi >> 3);
        uint32_t c1 = (uint32_t)(lo >> 3) << 11 | (uint32_t)(lo >> 2) << 5 | (uint32_t)(lo >> 3), bits = 0;
        for (int j = 0; j < 16 && hi > lo; j++) {
            static const uint8_t index[4] = {0, 2, 3, 1};
            bits |= (uint32_t)index[((hi - v[j]) * 3 + (hi - lo) / 2) / (hi - lo)] << (2 * j);
        }
        k[0] = (uint8_t)c0, k[1] = (uint8_t)(c0 >> 8), k[2] = (uint8_t)c1, k[3] = (uint8_t)(c1 >> 8);
        for (int j = 0; j < 4; j++) k[4 + j] = (uint8_t)(bits >> (8 * j));
    }
}

// ---- the canvas: coverage 0..1, texels, y down
#define CELL 64
typedef struct {
    float shape[CELL * CELL];  // the button (alpha)
    float ink[CELL * CELL];    // what is dark on it (colour)
    bool fixed;                // the shape is the game's: only the label changes
} Canvas;
typedef struct { float cx, cy, s, w; } Box;  // the original button's centre, height and width

typedef enum { SH_CIRCLE, SH_BOX, SH_SEG, SH_TRI } ShapeType;
typedef struct { ShapeType t; float p[6], r, ring; } Shape;  // ring > 0: only a band that thick on its edge

static float maxf(float a, float b) { return a > b ? a : b; }
static float minf(float a, float b) { return a < b ? a : b; }
static float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }

static float sd_seg(float px, float py, float ax, float ay, float bx, float by) {
    float dx = bx - ax, dy = by - ay, h = clampf(((px - ax) * dx + (py - ay) * dy) / maxf(dx * dx + dy * dy, 1e-6f), 0, 1);
    return hypotf(px - ax - dx * h, py - ay - dy * h);
}

static float sd(const Shape *s, float x, float y) {
    float d = 0;
    switch (s->t) {
    case SH_CIRCLE: d = hypotf(x - s->p[0], y - s->p[1]) - s->r; break;
    case SH_BOX: {  // centre, half sizes, corner radius r
        float qx = fabsf(x - s->p[0]) - s->p[2] + s->r, qy = fabsf(y - s->p[1]) - s->p[3] + s->r;
        d = hypotf(maxf(qx, 0), maxf(qy, 0)) + minf(maxf(qx, qy), 0) - s->r;
        break;
    }
    case SH_SEG: d = sd_seg(x, y, s->p[0], s->p[1], s->p[2], s->p[3]) - s->r; break;
    case SH_TRI: {  // three corners (any order)
        float e = minf(minf(sd_seg(x, y, s->p[0], s->p[1], s->p[2], s->p[3]), sd_seg(x, y, s->p[2], s->p[3], s->p[4], s->p[5])),
                       sd_seg(x, y, s->p[4], s->p[5], s->p[0], s->p[1]));
        float c1 = (s->p[2] - s->p[0]) * (y - s->p[1]) - (s->p[3] - s->p[1]) * (x - s->p[0]);
        float c2 = (s->p[4] - s->p[2]) * (y - s->p[3]) - (s->p[5] - s->p[3]) * (x - s->p[2]);
        float c3 = (s->p[0] - s->p[4]) * (y - s->p[5]) - (s->p[1] - s->p[5]) * (x - s->p[4]);
        bool in = (c1 >= 0 && c2 >= 0 && c3 >= 0) || (c1 <= 0 && c2 <= 0 && c3 <= 0);
        d = (in ? -e : e) - s->r;
        break;
    }
    }
    return s->ring > 0 ? fabsf(d) - s->ring : d;
}

static float cover(float d) { return clampf(0.5f - d, 0, 1); }
static void paint(float *a, Shape s) {
    for (int y = 0; y < CELL; y++)
        for (int x = 0; x < CELL; x++) a[y * CELL + x] = maxf(a[y * CELL + x], cover(sd(&s, x + 0.5f, y + 0.5f)));
}
static void fill(Canvas *c, Shape s) { if (!c->fixed) paint(c->shape, s); }
static void cut(Canvas *c, Shape s) { paint(c->ink, s); }
static Shape circle(float x, float y, float r) { return (Shape){SH_CIRCLE, {x, y}, r, 0}; }
static Shape box(float x, float y, float hw, float hh, float r) { return (Shape){SH_BOX, {x, y, hw, hh}, r, 0}; }
static Shape seg(float ax, float ay, float bx, float by, float r) { return (Shape){SH_SEG, {ax, ay, bx, by}, r, 0}; }
static Shape tri(float ax, float ay, float bx, float by, float cx, float cy) { return (Shape){SH_TRI, {ax, ay, bx, by, cx, cy}, 0, 0}; }
static Shape ring(Shape s, float t) { s.ring = t; return s; }

// ---- text (Fira Sans SemiBold)
static stbtt_fontinfo g_font;
static int g_font_state;  // 0 not tried, 1 loaded, -1 missing

static bool font_ready(void) {
    if (g_font_state) return g_font_state > 0;
    g_font_state = -1;
    char path[1100];
    if (!rt_resource("FiraSans-SemiBold.ttf", "third_party/fonts/FiraSans/FiraSans-SemiBold.ttf", path, sizeof path)) {
        LOG("[glyphs] Fira Sans not found: the game's own button icons stay\n");
        return false;
    }
    FILE *f = fopen(path, "rb");
    if (!f) return false;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    unsigned char *d = malloc((size_t)n);
    if (fread(d, 1, (size_t)n, f) != (size_t)n || !stbtt_InitFont(&g_font, d, stbtt_GetFontOffsetForIndex(d, 0))) {
        fclose(f);
        free(d);
        return false;
    }
    fclose(f);
    g_font_state = 1;  // (d stays: stbtt reads it)
    return true;
}

// The text's capitals cap_h tall (less if it is wider than max_w), centred on (cx, cy): coverage into t (added to what is there)
static void text(float *t, const char *s, float cx, float cy, float cap_h, float max_w) {
    if (!font_ready() || !*s) return;
    int cap_y0, cap_y1, x0, x1;  // the height of "H" gives the scale for capitals
    stbtt_GetCodepointBox(&g_font, 'H', &x0, &cap_y0, &x1, &cap_y1);
    float scale = cap_h / (float)(cap_y1 > 0 ? cap_y1 : 700);
    float width = 0;
    for (const char *p = s; *p; p++) {
        int adv, lsb;
        stbtt_GetCodepointHMetrics(&g_font, (unsigned char)*p, &adv, &lsb);
        width += adv * scale;
        if (p[1]) width += stbtt_GetCodepointKernAdvance(&g_font, (unsigned char)*p, (unsigned char)p[1]) * scale;
    }
    if (width > max_w) scale *= max_w / width, width = max_w;
    float pen = cx - width / 2, base = cy + cap_y1 * scale / 2;
    static unsigned char bm[CELL * 4 * CELL * 4];
    for (const char *p = s; *p; p++) {
        int cp = (unsigned char)*p, bx0, by0, bx1, by1, adv, lsb;
        float sx = pen - floorf(pen);
        stbtt_GetCodepointBitmapBoxSubpixel(&g_font, cp, scale, scale, sx, 0, &bx0, &by0, &bx1, &by1);
        int bw = bx1 - bx0, bh = by1 - by0;
        if (bw > 0 && bh > 0 && bw * bh <= (int)sizeof bm) {
            stbtt_MakeCodepointBitmapSubpixel(&g_font, bm, bw, bh, bw, scale, scale, sx, 0, cp);
            int ox = (int)floorf(pen) + bx0, oy = (int)lroundf(base) + by0;
            for (int y = 0; y < bh; y++)
                for (int x = 0; x < bw; x++) {
                    int X = ox + x, Y = oy + y;
                    if (X >= 0 && X < CELL && Y >= 0 && Y < CELL)
                        t[Y * CELL + X] = maxf(t[Y * CELL + X], bm[y * bw + x] / 255.0f);
                }
        }
        stbtt_GetCodepointHMetrics(&g_font, cp, &adv, &lsb);
        pen += adv * scale;
        if (p[1]) pen += stbtt_GetCodepointKernAdvance(&g_font, cp, (unsigned char)p[1]) * scale;
    }
}
// ---- icons

// A round button with its letter
static void round_label(Canvas *c, Box b, const char *s) {
    fill(c, circle(b.cx, b.cy, b.s / 2));
    text(c->ink, s, b.cx, b.cy, b.s * (strlen(s) > 1 ? 0.4f : 0.55f), b.s * 0.76f);
}

// A rounded tab with its label (shoulders, triggers, other buttons)
static void tab_label(Canvas *c, Box b, const char *s) {
    float hw = c->fixed ? b.w / 2 : maxf(b.w / 2, b.s * 0.56f), hh = b.s * 0.42f;
    fill(c, box(b.cx, b.cy, hw, hh, b.s * 0.2f));
    text(c->ink, s, b.cx, b.cy, b.s * 0.46f, hw * 2 - b.s * 0.2f);
}

// PlayStation face buttons: cross, circle, square, triangle
static void ps_face(Canvas *c, Box b, int host) {
    float t = b.s * 0.06f, k = b.s * 0.22f, x = b.cx, y = b.cy;
    fill(c, circle(x, y, b.s / 2));
    switch (host) {
    case SDL_GAMEPAD_BUTTON_SOUTH: cut(c, seg(x - k, y - k, x + k, y + k, t)); cut(c, seg(x - k, y + k, x + k, y - k, t)); break;
    case SDL_GAMEPAD_BUTTON_EAST: cut(c, ring(circle(x, y, k * 1.05f), t)); break;
    case SDL_GAMEPAD_BUTTON_WEST: cut(c, ring(box(x, y, k * 0.95f, k * 0.95f, 0), t)); break;
    default: cut(c, ring(tri(x, y - k * 1.15f, x - k * 1.1f, y + k * 0.8f, x + k * 1.1f, y + k * 0.8f), t)); break;
    }
}

// Xbox Menu / View, PlayStation Options / Create
static void menu_button(Canvas *c, Box b, bool start, bool ps) {
    float x = b.cx, y = b.cy, s = b.s, t = s * 0.045f;
    fill(c, ps ? box(x, y, s * 0.5f, s * 0.34f, s * 0.34f) : circle(x, y, s / 2));
    if (start) {  // three lines
        for (int i = -1; i <= 1; i++) cut(c, seg(x - s * 0.19f, y + i * s * 0.13f, x + s * 0.19f, y + i * s * 0.13f, t));
    } else if (ps) {  // a small square
        cut(c, ring(box(x, y, s * 0.11f, s * 0.11f, s * 0.02f), t));
    } else {  // two overlapping windows
        cut(c, ring(box(x - s * 0.06f, y - s * 0.06f, s * 0.13f, s * 0.1f, 0), t));
        cut(c, ring(box(x + s * 0.07f, y + s * 0.07f, s * 0.13f, s * 0.1f, 0), t));
    }
}

static Shape arrow(float x, float y, float k, int dir) {  // a triangle pointing dir, k: its half size
    switch (dir) {
    case DIR_U: return tri(x, y - k, x - k, y + k * 0.7f, x + k, y + k * 0.7f);
    case DIR_D: return tri(x, y + k, x - k, y - k * 0.7f, x + k, y - k * 0.7f);
    case DIR_L: return tri(x - k, y, x + k * 0.7f, y - k, x + k * 0.7f, y + k);
    default: return tri(x + k, y, x - k * 0.7f, y - k, x - k * 0.7f, y + k);
    }
}

// The d-pad with one arm marked
static void dpad(Canvas *c, Box b, int dir) {
    float L = b.s * 0.5f, w = b.s * 0.18f, d = b.s * 0.31f;
    fill(c, box(b.cx, b.cy, L, w, b.s * 0.05f));
    fill(c, box(b.cx, b.cy, w, L, b.s * 0.05f));
    cut(c, arrow(b.cx + (dir == DIR_R ? d : dir == DIR_L ? -d : 0), b.cy + (dir == DIR_D ? d : dir == DIR_U ? -d : 0),
                 b.s * 0.12f, dir));
}

// A keycap with its label, or arrows (dirs)
static void keycap(Canvas *c, Box b, const char *label, int dirs) {
    size_t len = label ? strlen(label) : 0;
    float hh = b.s * 0.46f, hw = c->fixed ? b.w / 2 : len > 1 || (dirs & (dirs - 1)) ? maxf(b.w / 2, b.s * 0.62f) : hh;
    fill(c, box(b.cx, b.cy, hw, hh, b.s * 0.14f));
    if (label) {
        text(c->ink, label, b.cx, b.cy, b.s * (len > 1 ? 0.42f : 0.54f), hw * 2 - b.s * 0.18f);
        return;
    }
    int n = 0, d[4];
    for (int i = 0; i < 4; i++) if (dirs & (1 << i)) d[n++] = 1 << i;
    float k = b.s * (n == 1 ? 0.2f : 0.1f);
    if (n > 2) {  // the arrow cluster
        cut(c, arrow(b.cx, b.cy - k * 2, k, DIR_U));
        cut(c, arrow(b.cx, b.cy + k * 2, k, DIR_D));
        cut(c, arrow(b.cx - k * 2.6f, b.cy, k, DIR_L));
        cut(c, arrow(b.cx + k * 2.6f, b.cy, k, DIR_R));
    } else {
        for (int i = 0; i < n; i++) cut(c, arrow(b.cx + (n > 1 ? (i ? 1 : -1) * k * 1.7f : 0), b.cy, k, d[i]));
    }
}

// A mouse: button 1 left, 2 middle, 3 right, 4 / 5 the side buttons, dark; 0: moved (dirs: arrows beside it)
static void mouse(Canvas *c, Box b, int button, int dirs) {
    float sc = button ? 1 : dirs & (DIR_U | DIR_D) ? 0.64f : 0.8f, x = b.cx, y = b.cy, hw = b.s * 0.34f * sc, hh = b.s * 0.5f * sc, t = b.s * 0.028f;
    if (c->fixed) hw *= 0.8f, hh *= 0.8f;
    float split = y - hh * 0.1f;
    Shape body = box(x, y, hw, hh, hw);
    fill(c, body);
    if (c->fixed) cut(c, ring(body, t));  // (on the game's own shape)
    cut(c, seg(x - hw + t, split, x + hw - t, split, t));
    cut(c, seg(x, y - hh + t, x, split, t));
    for (int py = 0; py < CELL; py++)
        for (int px = 0; px < CELL; px++) {
            float X = px + 0.5f, Y = py + 0.5f, d = sd(&body, X, Y) + b.s * 0.05f;
            if (button == 1) d = maxf(d, maxf(X - x, Y - split));
            else if (button == 3) d = maxf(d, maxf(x - X, Y - split));
            else if (button == 4 || button == 5)
                d = maxf(d, maxf(X - (x - hw * 0.2f), fabsf(Y - (y + hh * (button == 4 ? 0.15f : 0.5f))) - hh * 0.13f));
            else continue;
            c->ink[py * CELL + px] = maxf(c->ink[py * CELL + px], cover(d));
        }
    if (button == 2) cut(c, seg(x, y - hh * 0.62f, x, y - hh * 0.35f, hw * 0.24f));
    if (button || c->fixed) return;
    float k = b.s * 0.1f, g = b.s * 0.13f;
    if (dirs & DIR_L) fill(c, arrow(x - hw - g, y, k, DIR_L));
    if (dirs & DIR_R) fill(c, arrow(x + hw + g, y, k, DIR_R));
    if (dirs & DIR_U) fill(c, arrow(x, y - hh - g, k, DIR_U));
    if (dirs & DIR_D) fill(c, arrow(x, y + hh + g, k, DIR_D));
}

// A controller button (fam: input_pad_family)
static void pad_button(Canvas *c, Box b, int host, int fam) {
    static const char *const face[3][4] = {{"B", "A", "Y", "X"}, {"A", "B", "X", "Y"}, {"", "", "", ""}};  // (south, east, west, north)
    static const char *const side[3][6] = {{"L", "R", "ZL", "ZR", "L", "R"}, {"LB", "RB", "LT", "RT", "LS", "RS"},
                                           {"L1", "R1", "L2", "R2", "L3", "R3"}};
    switch (host) {
    case SDL_GAMEPAD_BUTTON_SOUTH: case SDL_GAMEPAD_BUTTON_EAST: case SDL_GAMEPAD_BUTTON_WEST: case SDL_GAMEPAD_BUTTON_NORTH:
        if (fam == 2) ps_face(c, b, host);
        else round_label(c, b, face[fam][host - SDL_GAMEPAD_BUTTON_SOUTH]);
        return;
    case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER: tab_label(c, b, side[fam][0]); return;
    case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER: tab_label(c, b, side[fam][1]); return;
    case PADB_LTRIGGER: tab_label(c, b, side[fam][2]); return;
    case PADB_RTRIGGER: tab_label(c, b, side[fam][3]); return;
    case SDL_GAMEPAD_BUTTON_LEFT_STICK: round_label(c, b, side[fam][4]); return;
    case SDL_GAMEPAD_BUTTON_RIGHT_STICK: round_label(c, b, side[fam][5]); return;
    case SDL_GAMEPAD_BUTTON_START: case SDL_GAMEPAD_BUTTON_BACK:
        if (fam) menu_button(c, b, host == SDL_GAMEPAD_BUTTON_START, fam == 2);
        else round_label(c, b, host == SDL_GAMEPAD_BUTTON_START ? "+" : "-");
        return;
    case SDL_GAMEPAD_BUTTON_DPAD_UP: dpad(c, b, DIR_U); return;
    case SDL_GAMEPAD_BUTTON_DPAD_DOWN: dpad(c, b, DIR_D); return;
    case SDL_GAMEPAD_BUTTON_DPAD_LEFT: dpad(c, b, DIR_L); return;
    case SDL_GAMEPAD_BUTTON_DPAD_RIGHT: dpad(c, b, DIR_R); return;
    default: tab_label(c, b, bind_pad_label(host, fam)); return;
    }
}

// A key's short label ("Ctrl", "Space"), NULL for the arrow keys (*dir set)
static const char *key_short(int sc, int *dir) {
    static char buf[16];
    *dir = 0;
    switch (sc) {
    case SDL_SCANCODE_UP: *dir = DIR_U; return NULL;
    case SDL_SCANCODE_DOWN: *dir = DIR_D; return NULL;
    case SDL_SCANCODE_LEFT: *dir = DIR_L; return NULL;
    case SDL_SCANCODE_RIGHT: *dir = DIR_R; return NULL;
    case SDL_SCANCODE_LSHIFT: case SDL_SCANCODE_RSHIFT: return "Shift";
    case SDL_SCANCODE_LCTRL: case SDL_SCANCODE_RCTRL: return "Ctrl";
    case SDL_SCANCODE_LALT: case SDL_SCANCODE_RALT: return "Alt";
    case SDL_SCANCODE_LGUI: case SDL_SCANCODE_RGUI: return "Win";
    case SDL_SCANCODE_RETURN: case SDL_SCANCODE_KP_ENTER: return "Enter";
    case SDL_SCANCODE_ESCAPE: return "Esc";
    case SDL_SCANCODE_BACKSPACE: return "Bksp";
    case SDL_SCANCODE_CAPSLOCK: return "Caps";
    case SDL_SCANCODE_DELETE: return "Del";
    case SDL_SCANCODE_INSERT: return "Ins";
    case SDL_SCANCODE_PAGEUP: return "PgUp";
    case SDL_SCANCODE_PAGEDOWN: return "PgDn";
    case SDL_SCANCODE_SPACE: return "Space";
    default: break;
    }
    const char *n = sc > 0 && sc < SDL_SCANCODE_COUNT ? SDL_GetScancodeName((SDL_Scancode)sc) : "";
    if (!strncmp(n, "Keypad ", 7)) { snprintf(buf, sizeof buf, "Num%s", n + 7); return buf; }
    snprintf(buf, sizeof buf, "%s", n && *n ? n : "?");
    return buf;
}

// A keyboard binding (key or mouse button)
static void key_icon(Canvas *c, Box b, int sc) {
    if (sc > BIND_MOUSE && sc <= BIND_MOUSE_LAST) { mouse(c, b, sc - BIND_MOUSE, 0); return; }
    int dir;
    const char *l = key_short(sc, &dir);
    keycap(c, b, l, dir);
}

// A stick's keys (of the directions dirs) on one keycap: "WASD", or arrows
static void stick_icon(Canvas *c, Box b, int up, int dirs) {
    static const int order[4] = {0, 2, 1, 3};  // (up, left, down, right: BIND_*_UP + ...)
    if (!(dirs & (dirs - 1))) {
        key_icon(c, b, g_bind_key[up + (dirs == DIR_U ? 0 : dirs == DIR_D ? 1 : dirs == DIR_L ? 2 : 3)]);
        return;
    }
    char label[5] = "";
    for (int i = 0, n = 0; i < 4; i++) {
        if (!(dirs & (1 << order[i]))) continue;
        int sc = g_bind_key[up + order[i]], dir;
        const char *l = sc > BIND_MOUSE ? NULL : key_short(sc, &dir);
        if (!l || strlen(l) != 1) { keycap(c, b, NULL, dirs); return; }
        label[n++] = l[0];
    }
    keycap(c, b, label, 0);
}

// ---- what to show
static int resolve_kind(void) {
    int k = g_settings.button_icons;
    if (k > ICONS_AUTO && k < ICONS_COUNT) return k;
    if (input_last_device() == DEVICE_KEYBOARD) return ICONS_KEYBOARD;
    int f = input_pad_family();
    return f == 1 ? ICONS_XBOX : f == 2 ? ICONS_PLAYSTATION : ICONS_NINTENDO;
}

uint32_t glyphs_generation(void) {
    int k = resolve_kind(), n = k == ICONS_KEYBOARD ? BIND_KEY_COUNT : BIND_PAD_COUNT;
    const int16_t *binds = k == ICONS_KEYBOARD ? g_bind_key : g_bind_pad;
    uint32_t h = 2166136261u ^ (uint32_t)k;
    for (int i = 0; i < n; i++) h = (h ^ (uint16_t)binds[i]) * 16777619u;
    return ((h ^ g_settings.mouse_camera) * 16777619u) | 1;
}

static bool draw_icon(Canvas *c, Box b, const Icon *ic, int kind) {  // false: the game's own is right
    bool button = ic->kind == G_BUTTON || ic->kind == G_HUD_MINUS;
    if (kind == ICONS_KEYBOARD) {
        if (button) key_icon(c, b, g_bind_key[ic->slot]);
        else if (ic->kind == G_LSTICK) stick_icon(c, b, BIND_LS_UP, ic->slot);
        else if (g_settings.mouse_camera) mouse(c, b, 0, ic->slot);
        else stick_icon(c, b, BIND_RS_UP, ic->slot);
        return true;
    }
    if (!button) return false;  // (a stick is a stick)
    if ((kind == ICONS_NINTENDO || ic->slot >= BIND_LEFT) && bind_is_default_slot(BIND_DEV_PAD, ic->slot)) return false;
    pad_button(c, b, g_bind_pad[ic->slot], kind == ICONS_XBOX ? 1 : kind == ICONS_PLAYSTATION ? 2 : 0);
    return true;
}

// The game's button in the alpha channel a (stride: wb * 4): its box; *whole: it reaches the texture's edges
static Box shape_box(const uint8_t *a, uint32_t stride, int w, int h, bool *whole) {
    int x0 = w, y0 = h, x1 = -1, y1 = -1;
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++)
            if (a[(uint32_t)y * stride + (uint32_t)x] >= 128) {
                if (x < x0) x0 = x;
                if (x > x1) x1 = x;
                if (y < y0) y0 = y;
                if (y > y1) y1 = y;
            }
    *whole = x1 < 0 || x0 <= 1 || x1 >= w - 2;
    if (x1 < 0) return (Box){w / 2.f, h / 2.f, (float)h * 0.8f, (float)w * 0.8f};
    return (Box){(x0 + x1 + 1) / 2.f, (y0 + y1 + 1) / 2.f, (float)(y1 - y0 + 1), (float)(x1 - x0 + 1)};
}

static void dump(const char *what, uint32_t w, uint32_t h, uint64_t hash, const uint8_t *l, const uint8_t *a, uint32_t stride) {
    char path[128];
    snprintf(path, sizeof path, "build/glyph_%ux%u_%016llx%s.pgm", w, h, (unsigned long long)hash, what);
    FILE *f = fopen(path, "wb");
    if (!f) return;
    fprintf(f, "P5\n%u %u\n255\n", w, h * 2);
    for (uint32_t y = 0; y < h; y++) fwrite(l + y * stride, 1, w, f);
    for (uint32_t y = 0; y < h; y++) fwrite(a + y * stride, 1, w, f);
    fclose(f);
}

bool glyphs_apply(uint64_t pool, uint32_t w, uint32_t h, uint8_t *blocks, uint64_t size) {
    static int dumping = -1;
    if (dumping < 0) dumping = getenv("DAWNPEAK_GLYPH_DUMP") != NULL;
    if (w > CELL || h > CELL) return false;
    uint32_t wb = (w + 3) / 4, hb = (h + 3) / 4, stride = wb * 4;
    uint64_t hash = 0;
    const Icon *ic = NULL;
    for (size_t i = 0; i < sizeof k_icons / sizeof *k_icons && !ic; i++) {
        const Icon *k = &k_icons[i];
        if (k->w != w || k->h != h || size != (uint64_t)wb * hb * (k->tex == TEX_A ? 8 : 16)) continue;
        if (!hash) hash = fnv1a(blocks, size);
        if (k->hash == hash) ic = k;
    }
    if (!ic && !dumping) return false;
    uint32_t bpb = (uint32_t)(size / ((uint64_t)wb * hb));
    if (bpb != 8 && bpb != 16) return false;
    static uint8_t luma[CELL * CELL], alpha[CELL * CELL];  // (the render thread)
    if (dumping) {
        bc4_decode(blocks, bpb, wb, hb, luma);
        bc4_decode(blocks + bpb - 8, bpb, wb, hb, alpha);
        dump("", w, h, fnv1a(blocks, size), luma, alpha, stride);
        if (!ic) return false;
    }
    if (ic->hash == HUD_ARROW) hud_pool = pool;
    if (ic->kind == G_HUD_MINUS && pool != hud_pool) return true;
    uint32_t alpha_at = ic->tex == TEX_LA ? 8 : 0;
    bc4_decode(blocks + alpha_at, bpb, wb, hb, alpha);
    static Canvas c;
    memset(&c, 0, sizeof c);
    Box b = shape_box(alpha, stride, (int)w, (int)h, &c.fixed);
    if (ic->kind == G_LSTICK || ic->kind == G_RSTICK || ic->slot == BIND_LSTICK || ic->slot == BIND_RSTICK)  // (a stick has its own outline:
        b = (Box){w / 2.f, h / 2.f, 32, 34}, c.fixed = false;                      // the size of the others' button)
    bool letter = ic->tex == TEX_A;  // (no button in it: another texture's)
    if (letter) b = (Box){w / 2.f, h / 2.f, h * 0.8f, w * 0.8f}, c.fixed = true;
    if (!font_ready() || !draw_icon(&c, b, ic, resolve_kind())) return true;
    for (uint32_t y = 0; y < hb * 4; y++)
        for (uint32_t x = 0; x < stride; x++) {
            float ink = c.ink[y * CELL + x];
            luma[y * stride + x] = (uint8_t)lroundf(255 * (1 - ink));
            if (letter) alpha[y * stride + x] = (uint8_t)lroundf(255 * ink);
            else if (!c.fixed) alpha[y * stride + x] = (uint8_t)lroundf(255 * c.shape[y * CELL + x]);
        }
    bc4_encode(alpha, wb, hb, blocks + alpha_at, bpb);
    if (ic->tex == TEX_LA) bc4_encode(luma, wb, hb, blocks, bpb);
    else if (ic->tex == TEX_RGBA) grey_encode(luma, wb, hb, blocks + 8, bpb);
    if (dumping) dump("_drawn", w, h, hash, luma, alpha, stride);
    return true;
}
