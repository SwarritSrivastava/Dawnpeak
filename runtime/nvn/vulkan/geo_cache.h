// Vertices and indices outside the game's heap, kept in video memory (part of exec.c, after the heap copy).
//
// The game keeps its models in mapped physical memory. The GPU can't read that in place (guest_direct), so each
// of a frame's ~45 command lists copied every model it drew again: 60-130 MB a frame, and the thread that translates
// the lists was the whole frame time. Now a range (a vertex buffer as bound, the indices of a draw) that a frame went by
// without a write to is copied once into a buffer of video memory, and drawn from there until it is written.
//
// What tells of a write is Windows' write watch (platform.h): asked for a range the first time a list uses it, as that
// is when the copy it replaces was made. Asking resets the pages' marks, which other ranges may share, so each page
// keeps the count of the look that last found it written (geo_ver) and a range is good while no page of it is newer
// than its copy. A range's first and last page are shared with its neighbours (most models are, and a neighbour is
// written nearly every frame): of those the range's own bytes are compared with what they were (edge).
// Memory given back and mapped again is told by the kernel (geo_remapped).
// A range written again after it was kept has to stay unwritten for twice as many frames before it is kept again: what the
// game writes every frame (skinned models, the HUD) goes on being copied for each list as before.
//
// DAWNPEAK_VK_GEO=0: off. DAWNPEAK_VK_GEO_MB=<n>: at most n MB (768). DAWNPEAK_VK_GEO_CHECK=1 (test): every use is
// compared with guest memory. DAWNPEAK_VK_GEO_LOG=1: counts every 2 s.
#define GEO_PAGE 4096ull
#define GEO_MAX_RANGE (32ull << 20)
#define GEO_FRAME_BYTES (64ull << 20)  // kept anew in one frame at most
#define GEO_TAB 8192
#define GEO_NO_INDEX 0xFFFFFFFFu

typedef struct GeoRange {
    struct GeoRange *next;
    uint64_t addr, size;
    uint64_t gen, epoch;        // the list generation it was last looked at in
    uint64_t bound_seq;         // the last submission that draws from buf
    uint64_t still_frame, used_frame;
    uint32_t ver, wait;         // geo_look when last looked at; frames to stay unwritten before it is kept
    uint32_t serial;            // changes found
    bool held;                  // buf has the range as it is now
    VkBuffer buf;
    VmaAllocation mem;
    uint32_t idx_isz, idx_restart, idx_serial, idx_max;  // the largest index in it (idx_isz 0: not looked for)
    uint8_t *edge;              // its bytes in its first and its last page, as last seen
    uint8_t *check;
} GeoRange;

static GeoRange *geo_tab[GEO_TAB];
static uint32_t *geo_ver, geo_look = 1;  // per guest page: the look that last found it written
static uint64_t geo_epoch;               // this thread wrote guest memory without a new list generation
static uint64_t geo_bytes, geo_cap, geo_frame, geo_frame_bytes;
static int geo_state = -1;
static bool geo_check, geo_log;
static struct { uint64_t hit, miss, kept, kept_bytes, written, bad, look_ns; } geo_n;

// Any thread (runtime/kernel.c): these pages were given back to the system, and read as zeros from now on
static pthread_mutex_t geo_remap_lock = PTHREAD_MUTEX_INITIALIZER;
static struct { uint64_t addr, size; } geo_remap[64];
static _Atomic int geo_nremap;
static uint64_t geo_remap_lo = ~0ull, geo_remap_hi;  // (more than fit: the span around the rest)
void vk_geo_remapped(uint64_t addr, uint64_t size) {
    pthread_mutex_lock(&geo_remap_lock);
    int n = atomic_load(&geo_nremap);
    if (n < 64) geo_remap[n].addr = addr, geo_remap[n].size = size, atomic_store(&geo_nremap, n + 1);
    else {
        if (addr < geo_remap_lo) geo_remap_lo = addr;
        if (addr + size > geo_remap_hi) geo_remap_hi = addr + size;
    }
    pthread_mutex_unlock(&geo_remap_lock);
}

static void geo_mark(uint64_t lo, uint64_t hi) {
    if (lo < GUEST_LO) lo = GUEST_LO;
    if (hi > GUEST_HI) hi = GUEST_HI;
    for (uint64_t p = (lo - GUEST_LO) / GEO_PAGE; lo < hi && p <= (hi - 1 - GUEST_LO) / GEO_PAGE; p++) geo_ver[p] = geo_look;
}

static void geo_take_remaps(void) {
    pthread_mutex_lock(&geo_remap_lock);
    geo_look++;
    int n = atomic_load(&geo_nremap);
    for (int i = 0; i < n; i++) geo_mark(geo_remap[i].addr, geo_remap[i].addr + geo_remap[i].size);
    if (geo_remap_lo < geo_remap_hi) geo_mark(geo_remap_lo, geo_remap_hi);
    geo_remap_lo = ~0ull, geo_remap_hi = 0;
    atomic_store(&geo_nremap, 0);
    pthread_mutex_unlock(&geo_remap_lock);
    geo_epoch++;
}

static bool geo_on(void) {
    if (geo_state >= 0) return geo_state;
    const char *e = getenv("DAWNPEAK_VK_GEO"), *mb = getenv("DAWNPEAK_VK_GEO_MB");
    geo_check = getenv("DAWNPEAK_VK_GEO_CHECK") != NULL;
    geo_log = geo_check || getenv("DAWNPEAK_VK_GEO_LOG") != NULL;
    uint64_t vram;
    vram_device_local(NULL, NULL, &vram);
    geo_cap = (mb && atoi(mb) > 0 ? (uint64_t)atoi(mb) : 768) << 20;
    if (geo_cap > vram / 6) geo_cap = vram / 6;
    geo_state = !(e && !atoi(e)) && plat_any_written(GUEST_LO, GEO_PAGE) >= 0;
    if (geo_state) geo_ver = calloc((GUEST_HI - GUEST_LO) / GEO_PAGE, sizeof *geo_ver);
    if (!geo_ver) geo_state = 0;
    LOG("[vk] models kept in video memory: %s (up to %llu MB)\n", geo_state ? "on" : "off", (unsigned long long)(geo_cap >> 20));
    return geo_state;
}

static bool geo_buffer_free(GeoRange *e) {  // false: the GPU may still read it
    if (!e->buf) return true;
    if (e->bound_seq > vk_completed_seq()) return false;
    vmaDestroyBuffer(g_vk.vma, e->buf, e->mem);
    e->buf = VK_NULL_HANDLE;
    e->held = false;
    geo_bytes -= e->size;
    return true;
}

// Ranges not drawn for `idle` frames go
static void geo_sweep(uint64_t idle) {
    bool any = false;
    for (int i = 0; i < GEO_TAB; i++)
        for (GeoRange **p = &geo_tab[i]; *p;) {
            GeoRange *e = *p;
            bool had = e->buf != VK_NULL_HANDLE;
            if (geo_frame - e->used_frame <= idle || !geo_buffer_free(e)) { p = &e->next; continue; }
            any |= had;
            *p = e->next;
            free(e->edge);
            free(e->check);
            free(e);
        }
    if (any) {  // (a new buffer may get the old handle: nothing recorded may be taken as still bound)
        vk_dyn_forget();
        setc_gen++;
    }
}

static void geo_reset(void) {  // (in-place reboot, the GPU idle)
    for (int i = 0; i < GEO_TAB; i++)
        for (GeoRange *e = geo_tab[i], *n; e; e = n) {
            n = e->next;
            if (e->buf) vmaDestroyBuffer(g_vk.vma, e->buf, e->mem);
            free(e->edge);
            free(e->check);
            free(e);
        }
    memset(geo_tab, 0, sizeof geo_tab);
    geo_bytes = 0;
}

static void geo_new_frame(uint64_t f) {
    geo_frame = f;
    geo_frame_bytes = 0;
    if (f % 256 == 0) geo_sweep(geo_bytes > geo_cap / 4 * 3 ? 120 : 1800);
    static uint64_t t;
    uint64_t now = SDL_GetTicksNS();
    if (!geo_log || now - t < 2000000000ull) return;
    t = now;
    LOG("[geo] 2 s: %llu uses from video memory, %llu copied; %llu ranges kept anew (%.1f MB), %llu found written; %.1f ms "
        "looking; %.0f MB held%s", (unsigned long long)geo_n.hit, (unsigned long long)geo_n.miss, (unsigned long long)geo_n.kept,
        geo_n.kept_bytes / 1048576.0, (unsigned long long)geo_n.written, geo_n.look_ns / 1e6, geo_bytes / 1048576.0, geo_check ? "" : "\n");
    if (geo_check) LOG("; CHECK: %llu differ\n", (unsigned long long)geo_n.bad);
    memset(&geo_n, 0, sizeof geo_n);
}

// The range as it is now into its buffer, ahead of this submission's draws
static bool geo_keep(GeoRange *e) {
    if (geo_frame_bytes + e->size > GEO_FRAME_BYTES || e->bound_seq == vk_pending_seq()) return false;
    bool fresh = !e->buf;
    if (fresh) {
        if (geo_bytes + e->size > geo_cap) return false;
        VkBufferCreateInfo bi = {.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, .size = e->size,
                                 .usage = VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT};
        VmaAllocationCreateInfo ai = {.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE};
        if (vmaCreateBuffer(g_vk.vma, &bi, &ai, &e->buf, &e->mem, NULL) != VK_SUCCESS) {
            e->buf = VK_NULL_HANDLE;
            geo_cap = geo_bytes;  // (no more room: what is held stays)
            return false;
        }
        geo_bytes += e->size;
    }
    VkSpan s = vk_transient_copy((const void *)(uintptr_t)e->addr, e->size, 16);
    if (geo_check) {
        if (!e->check) e->check = malloc(e->size);
        memcpy(e->check, (const void *)(uintptr_t)e->addr, e->size);
    }
    VkCommandBuffer cb = vk_upload_cmd();
    VkMemoryBarrier2 mb = {.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2,
                           .srcStageMask = VK_PIPELINE_STAGE_2_VERTEX_ATTRIBUTE_INPUT_BIT | VK_PIPELINE_STAGE_2_INDEX_INPUT_BIT,
                           .dstStageMask = VK_PIPELINE_STAGE_2_COPY_BIT};
    VkDependencyInfo di = {.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO, .memoryBarrierCount = 1, .pMemoryBarriers = &mb};
    if (!fresh) rec_CmdPipelineBarrier2(cb, &di);  // (earlier submissions may still draw from it)
    rec_CmdCopyBuffer(cb, s.buf, e->buf, 1, &(VkBufferCopy){s.off, 0, e->size});
    mb = (VkMemoryBarrier2){.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2, .srcStageMask = VK_PIPELINE_STAGE_2_COPY_BIT,
                            .srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT,
                            .dstStageMask = VK_PIPELINE_STAGE_2_VERTEX_ATTRIBUTE_INPUT_BIT | VK_PIPELINE_STAGE_2_INDEX_INPUT_BIT,
                            .dstAccessMask = VK_ACCESS_2_VERTEX_ATTRIBUTE_READ_BIT | VK_ACCESS_2_INDEX_READ_BIT};
    rec_CmdPipelineBarrier2(cb, &di);
    geo_frame_bytes += e->size;
    geo_n.kept++, geo_n.kept_bytes += e->size;
    return e->held = true;
}

// The range's bytes in its first page (which 0) or its last (1): offset and size
static uint64_t geo_edge(const GeoRange *e, int which, uint64_t *n) {
    uint64_t head = GEO_PAGE - (e->addr & (GEO_PAGE - 1));
    if (head > e->size) head = e->size;
    if (!which) { *n = head; return 0; }
    uint64_t tail = (e->addr + e->size - 1) % GEO_PAGE + 1;
    if (tail > e->size - head) tail = e->size - head;  // (one page holds it all: none)
    *n = tail;
    return e->size - tail;
}

// Whether the range's own bytes in that page changed since last seen (and what they are now is kept)
static bool geo_edge_changed(GeoRange *e, int which) {
    uint64_t n, off = geo_edge(e, which, &n);
    const uint8_t *now = (const uint8_t *)(uintptr_t)(e->addr + off);
    uint8_t *was = e->edge + which * GEO_PAGE;
    if (!n || !memcmp(was, now, n)) return false;
    memcpy(was, now, n);
    return true;
}

// The range [addr, addr + size), looked at for writes; NULL where the cache doesn't apply. Draw from ->buf if ->held.
static GeoRange *geo_get(uint64_t addr, uint64_t size) {
    if (!size || size > GEO_MAX_RANGE || addr < GUEST_LO || addr + size > GUEST_HI || !geo_on()) return NULL;
    if (addr < HEAP_BASE + HEAP_MAX && addr + size > HEAP_BASE) return NULL;  // (the heap: read in place, or its own copy)
    if (atomic_load_explicit(&geo_nremap, memory_order_acquire)) geo_take_remaps();
    uint64_t f = renderer_present_count(), gen = __atomic_load_n(&gcopy_gen, __ATOMIC_RELAXED);
    if (f != geo_frame) geo_new_frame(f);
    uint64_t h = (addr * 0x9E3779B97F4A7C15ull) ^ (size * 0xC2B2AE3D27D4EB4Full);
    GeoRange **slot = &geo_tab[(h ^ (h >> 32)) & (GEO_TAB - 1)], *e = *slot;
    while (e && (e->addr != addr || e->size != size)) e = e->next;
    bool made = !e;
    if (made) {
        e = calloc(1, sizeof *e);
        if (!e) return NULL;
        *e = (GeoRange){.next = *slot, .addr = addr, .size = size, .wait = 1};
        e->edge = malloc(2 * GEO_PAGE);
        if (!e->edge) { free(e); return NULL; }
        *slot = e;
    }
    e->used_frame = f;
    if (made || e->gen != gen || e->epoch != geo_epoch) {
        uint64_t t0 = geo_log ? SDL_GetTicksNS() : 0;
        uint64_t p0 = (addr - GUEST_LO) / GEO_PAGE, p1 = (addr + size - 1 - GUEST_LO) / GEO_PAGE;
        uint64_t lo = GUEST_LO + p0 * GEO_PAGE, len = (p1 - p0 + 1) * GEO_PAGE;
        static uint64_t pages[GEO_MAX_RANGE / GEO_PAGE + 8];
        if (plat_any_written(lo, len) != 0) {
            long n = plat_written_pages(lo, len, pages, sizeof pages / sizeof *pages);
            geo_look++;
            if (n < 0) geo_mark(lo, lo + len);
            for (long i = 0; i < n; i++) geo_ver[(pages[i] - GUEST_LO) / GEO_PAGE] = geo_look;
        }
        bool written = made;
        for (uint64_t p = p0 + 1; p < p1 && !written; p++) written = geo_ver[p] > e->ver;
        // (after the marks were reset: bytes written from here on are found by the next look)
        if (made || geo_ver[p0] > e->ver) written |= geo_edge_changed(e, 0);
        if (made || geo_ver[p1] > e->ver) written |= geo_edge_changed(e, 1);
        e->ver = geo_look;
        if (written) {
            if (e->held && e->wait < 64) e->wait *= 2;
            geo_n.written += e->held;
            e->held = false;
            e->serial++;
            e->still_frame = f;
        }
        e->gen = gen;
        e->epoch = geo_epoch;
        if (t0) geo_n.look_ns += SDL_GetTicksNS() - t0;
    }
    if (!e->held && f - e->still_frame >= e->wait) geo_keep(e);
    if (e->held) {
        e->bound_seq = vk_pending_seq();
        geo_n.hit++;
        if (geo_check && memcmp(e->check, (const void *)(uintptr_t)addr, size)) {
            geo_n.bad++;
            static int nlog;
            if (nlog++ < 20) LOG("[geo] CHECK: %llx (%llu bytes) differs from guest memory, look %d\n", (unsigned long long)addr,
                                 (unsigned long long)size, plat_any_written(addr & ~(GEO_PAGE - 1), size));
        }
    } else geo_n.miss++;
    return e;
}

// The largest index of a draw (the restart index left out); kept with the range while it isn't written
static uint32_t geo_index_max(GeoRange *e, const void *src, uint32_t count, uint32_t isz, uint32_t restart) {
    if (e && e->idx_isz == isz && e->idx_restart == restart && e->idx_serial == e->serial) return e->idx_max;
    uint32_t m = 0;
    if (isz == 2) { const uint16_t *s = src; for (uint32_t i = 0; i < count; i++) if (s[i] > m && s[i] != (uint16_t)restart) m = s[i]; }
    else { const uint32_t *s = src; for (uint32_t i = 0; i < count; i++) if (s[i] > m && s[i] != restart) m = s[i]; }
    if (e) e->idx_isz = isz, e->idx_restart = restart, e->idx_serial = e->serial, e->idx_max = m;
    return m;
}
