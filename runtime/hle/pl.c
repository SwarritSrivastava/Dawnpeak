// nn::pl shared system fonts. The Switch's system fonts are not part of the game; in order of preference:
//  1. DAWNPEAK_FONT=<file> (.ttf / .otf / .ttc face 0 / .bfttf)
//  2. a dump from the user's own console in fonts/: nintendo_udsg-r_std_003.bfttf (Standard, Morisawa UD Shin Go)
//     and nintendo_ext_003.bfttf (NintendoExt button glyphs); plain .ttf versions of those names also work
//  3. a Japanese gothic like UD Shin Go (much closer to the game's look than Arial): Hiragino Sans W4 on macOS,
//     Yu Gothic Regular / Medium on Windows
//  4. Arial
// .bfttf is the console's obfuscated TTF: 8-byte header (magic, size) then every u32 XORed with a fixed key.
// .ttc collections get face 0 copied out as a standalone font (the game's font engine wants one sfnt).
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "../game.h"
#include "../hle.h"

typedef struct { uint64_t addr, size; } Font;
static Font fonts[6];  // 0 Standard, 1 ChineseSimple, 2 ChineseSimpleExt, 3 ChineseTrad, 4 Korean, 5 NintendoExt

static uint32_t be32(const uint8_t *p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | (uint32_t)p[3]; }
static void put32(uint8_t *p, uint32_t v) { p[0] = v >> 24; p[1] = v >> 16; p[2] = v >> 8; p[3] = v; }

static uint8_t *read_file(const char *path, size_t *len) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    *len = (size_t)ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t *p = malloc(*len + 4);
    if (fread(p, 1, *len, f) != *len) { free(p); p = NULL; }
    fclose(f);
    return p;
}

// .bfttf -> TTF in place (returns the new length, 0 if it isn't one)
static size_t bfttf_decode(uint8_t *d, size_t len) {
    static const uint32_t KEY = 0x49621806;
    if (len < 12) return 0;
    for (int swap = 0; swap < 2; swap++) {
        uint32_t k = swap ? __builtin_bswap32(KEY) : KEY;
        uint32_t w0 = be32(d), w1 = be32(d + 4), w2 = be32(d + 8);
        uint32_t size = w1 ^ k, ver = w2 ^ k;
        if (size == 0 || size > len - 8 || (ver != 0x00000100u && ver != 0x4F54544Fu)) {
            memcpy(&w0, d, 4); memcpy(&w1, d + 4, 4); memcpy(&w2, d + 8, 4);
            size = w1 ^ k; ver = w2 ^ k;
            if (size == 0 || size > len - 8 || (ver != 0x00000100u && ver != 0x4F54544Fu))
                continue;
            k = __builtin_bswap32(k);  // (matched as little-endian words; the loop below reads them big-endian)
        }
        for (size_t i = 0; i + 4 <= size; i += 4) {
            uint32_t w = be32(d + 8 + i) ^ k;
            put32(d + i, w);
        }
        return size;
    }
    return 0;
}

// .ttc -> face 0 as its own sfnt (table data copied, offsets rewritten)
static uint8_t *ttc_face0(const uint8_t *f, size_t len, size_t *out_len) {
    if (len < 16 || memcmp(f, "ttcf", 4)) return NULL;
    uint32_t o = be32(f + 12);
    if (o + 12 > len) return NULL;
    uint32_t nt = (uint32_t)f[o + 4] << 8 | f[o + 5];
    size_t total = 12 + 16 * nt;
    for (uint32_t i = 0; i < nt; i++) total += (be32(f + o + 12 + 16 * i + 12) + 3) & ~3u;
    uint8_t *out = calloc(1, total);
    memcpy(out, f + o, 12);
    size_t pos = 12 + 16 * nt;
    for (uint32_t i = 0; i < nt; i++) {
        const uint8_t *e = f + o + 12 + 16 * i;
        uint32_t off = be32(e + 8), n = be32(e + 12);
        if ((size_t)off + n > len) { free(out); return NULL; }
        memcpy(out + 12 + 16 * i, e, 8);  // tag, checksum
        put32(out + 12 + 16 * i + 8, (uint32_t)pos);
        put32(out + 12 + 16 * i + 12, n);
        memcpy(out + pos, f + off, n);
        pos += (n + 3) & ~3u;
    }
    *out_len = total;
    return out;
}

static int load_one(const char *path, Font *ft) {
    size_t len;
    uint8_t *d = read_file(path, &len);
    if (!d) return 0;
    size_t n = strlen(path);
    if (n > 6 && !strcasecmp(path + n - 6, ".bfttf")) {
        len = bfttf_decode(d, len);
        if (!len) { LOG("[pl] %s: not a valid .bfttf\n", path); free(d); return 0; }
    } else if (len >= 4 && !memcmp(d, "ttcf", 4)) {
        size_t l2;
        uint8_t *f0 = ttc_face0(d, len, &l2);
        free(d);
        if (!f0) { LOG("[pl] %s: bad font collection\n", path); return 0; }
        d = f0;
        len = l2;
    }
    void *p = hle_alloc(len + 16);
    memcpy(p, d, len);
    free(d);
    ft->addr = (uint64_t)p;
    ft->size = len;
    LOG("[pl] system font %s (%zu bytes)\n", path, len);
    return 1;
}

static int g_fonts_loaded;
RT_ON_RESET(pl_reset) { g_fonts_loaded = 0; memset(fonts, 0, sizeof fonts); }  // (they were in the HLE heap)

// Forward declaration of fontll_decode
static void fontll_decode(Cpu *c);

// The SDK also calls Decode by address, not only through its symbol: where it is, and the instructions it starts with
void pl_init(void) {
    static const uint32_t code[8] = {0x7100203f, 0x54000363, 0xb9400008, 0x52934fe9, 0x72a30049, 0x6b09011f, 0x54000061, 0x91002000};
    hle_override_checked(0x7005527004ull, code, 8, fontll_decode, "nn::fontll::ScalableFontEngineHelper::Decode");
}

static void load_fonts(void) {
    if (g_fonts_loaded) return;
    g_fonts_loaded = 1;

    const char *env = getenv("DAWNPEAK_FONT");
    const char *std[] = {env,
                         "fonts/FOT-RodinNTLGPro-DB.otf",
                         "fonts/nintendo_udsg-r_std_003.ttf",
                         "fonts/nintendo_udsg-r_std_003.bfttf",
                         "fonts/FOT-UDKakugoC80Pro-DB.otf",
                         "fonts/nintendo_udsgr_std_003.ttf", "fonts/nintendo_udsgr_std_003.bfttf",
                         "C:/Windows/Fonts/YuGothR.ttc", "C:/Windows/Fonts/YuGothM.ttc",
                         "C:/Windows/Fonts/msgothic.ttc",
                         "C:/Windows/Fonts/arial.ttf",
                         "/System/Library/Fonts/ヒラギノ角ゴシック W4.ttc",
                         "/System/Library/Fonts/Supplemental/Arial.ttf",
                         "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf", "/usr/share/fonts/TTF/DejaVuSans.ttf",
                         "/usr/share/fonts/dejavu-sans-fonts/DejaVuSans.ttf"};
    for (size_t i = 0; i < sizeof std / sizeof *std && !fonts[0].addr; i++)
        if (std[i]) load_one(std[i], &fonts[0]);
    if (!fonts[0].addr) FATAL("no usable system font substitute\n");

    // Chinese (Simplified 1, ExtSimplified 2, Traditional 3)
    const char *zh[] = {"C:/Windows/Fonts/msyh.ttc", "C:/Windows/Fonts/simsun.ttc", "C:/Windows/Fonts/msyhl.ttc"};
    for (int t = 1; t <= 3; t++) {
        for (size_t i = 0; i < sizeof zh / sizeof *zh && !fonts[t].addr; i++)
            load_one(zh[i], &fonts[t]);
        if (!fonts[t].addr) fonts[t] = fonts[0];
    }

    // Korean (4)
    const char *ko[] = {"C:/Windows/Fonts/malgun.ttf", "C:/Windows/Fonts/gulim.ttc", "C:/Windows/Fonts/batang.ttc"};
    for (size_t i = 0; i < sizeof ko / sizeof *ko && !fonts[4].addr; i++)
        load_one(ko[i], &fonts[4]);
    if (!fonts[4].addr) fonts[4] = fonts[0];

    // NintendoExt (5)
    if (!load_one("fonts/nintendo_ext_003.bfttf", &fonts[5]))
        if (!load_one("fonts/nintendo_ext_003.ttf", &fonts[5]))
            fonts[5] = fonts[0];
}

// SharedFontType: 0 Standard, 1 ChineseSimple, 2 ChineseSimpleExt, 3 ChineseTraditional, 4 Korean, 5 NintendoExt
static const Font *font_for(uint64_t type) {
    load_fonts();
    if (type < 6 && fonts[type].addr) return &fonts[type];
    return &fonts[0];
}

HLE_FUNC("_ZN2nn2pl21RequestSharedFontLoadENS0_14SharedFontTypeE", pl_request_load) {
    LOG("[pl] RequestSharedFontLoad type=%llu\n", (unsigned long long)c->x[0]);
    load_fonts();
    c->x[0] = 0;  // ResultSuccess
}
HLE_FUNC("_ZN2nn2pl22GetSharedFontLoadStateENS0_14SharedFontTypeE", pl_get_load_state) {
    LOG("[pl] GetSharedFontLoadState type=%llu -> 1\n", (unsigned long long)c->x[0]);
    c->x[0] = 1;
}
HLE_FUNC("_ZN2nn2pl20GetSharedFontAddressENS0_14SharedFontTypeE", pl_get_address) {
    const Font *f = font_for(c->x[0]);
    LOG("[pl] GetSharedFontAddress type=%llu -> %llx\n", (unsigned long long)c->x[0], (unsigned long long)f->addr);
    c->x[0] = f->addr;
}
HLE_FUNC("_ZN2nn2pl17GetSharedFontSizeENS0_14SharedFontTypeE", pl_get_size) {
    const Font *f = font_for(c->x[0]);
    LOG("[pl] GetSharedFontSize type=%llu -> %llu\n", (unsigned long long)c->x[0], (unsigned long long)f->size);
    c->x[0] = f->size;
}

// nn::fontll::ScalableFontEngineHelper::Decode(const void *data, uint32_t size)
HLE_FUNC("_ZN2nn6fontll24ScalableFontEngineHelper6DecodeEPKvj", fontll_decode) {
    uint64_t addr = c->x[0];
    uint32_t size = (uint32_t)c->x[1];
    if (!addr || size < 4) {
        c->x[0] = 0;
        return;
    }
    const uint8_t *p = (const uint8_t *)(uintptr_t)addr;
    uint32_t magic = be32(p);
    uint32_t w0 = *(const uint32_t *)p;

    // 1. Raw TrueType / OpenType font sfnt: 0x00010000, 'OTTO' (0x4F54544F), 'ttcf' (0x74746366), or 'true' (0x74727565)
    if (magic == 0x00010000u || magic == 0x4F54544Fu || magic == 0x74746366u || magic == 0x74727565u) {
        LOG("[fontll] Decode: raw sfnt font at %llx (magic 0x%08x, size %u) -> returning font ptr %llx\n",
            (unsigned long long)addr, magic, size, (unsigned long long)addr);
        c->x[0] = addr;
        return;
    }

    // 2. Already decrypted Nintendo container (magic 0x18029a7f in little endian)
    if (w0 == 0x18029a7fu) {
        LOG("[fontll] Decode: already decrypted Nintendo container at %llx -> returning %llx\n",
            (unsigned long long)addr, (unsigned long long)(addr + 8));
        c->x[0] = addr + 8;
        return;
    }

    // 3. Encrypted Nintendo font container
    uint32_t k = (w0 == 0x1a879bd9u) ? 0xa6018502u : 0x49621806u;
    if ((magic ^ k) == 0x7f9a0218u) {
        LOG("[fontll] Decode: decrypting Nintendo container at %llx (size %u)\n", (unsigned long long)addr, size);
        uint8_t *mut = (uint8_t *)(uintptr_t)addr;
        *(uint32_t *)mut = 0x18029a7fu;
        for (size_t i = 8; i + 4 <= size; i += 4) {
            uint32_t w = be32(mut + i) ^ k;
            put32(mut + i, w);
        }
        c->x[0] = addr + 8;
        return;
    }

    if (size >= 12) {
        uint32_t inner = be32(p + 8);
        if (inner == 0x00010000u || inner == 0x4F54544Fu) {
            c->x[0] = addr + 8;
            return;
        }
    }

    LOG("[fontll] Decode: pass-through unrecognised magic 0x%08x at %llx\n", magic, (unsigned long long)addr);
    c->x[0] = addr;
}
