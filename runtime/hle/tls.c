// Horizon / nn::os Thread Local Storage (TLS) emulation
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "../hle.h"
#include "../kernel.h"

#define MAX_TLS_SLOTS 32

static uint32_t g_allocated_slots = 0;
static uint64_t g_slot_dtors[MAX_TLS_SLOTS];
static pthread_mutex_t g_tls_mutex = PTHREAD_MUTEX_INITIALIZER;

RT_ON_RESET(tls_reset) {  // (reboot: the game allocates its slots again)
    g_allocated_slots = 0;
    memset(g_slot_dtors, 0, sizeof g_slot_dtors);
}

static int alloc_slot(uint64_t dtor) {
    pthread_mutex_lock(&g_tls_mutex);
    int slot = -1;
    // Nintendo SDK typically allocates slots 0..15
    for (int i = 0; i < MAX_TLS_SLOTS; i++) {
        if (!(g_allocated_slots & (1u << i))) {
            g_allocated_slots |= (1u << i);
            g_slot_dtors[i] = dtor;
            slot = i;
            break;
        }
    }
    pthread_mutex_unlock(&g_tls_mutex);
    return slot;
}

static void free_slot(int slot) {
    if (slot < 0 || slot >= MAX_TLS_SLOTS) return;
    pthread_mutex_lock(&g_tls_mutex);
    g_allocated_slots &= ~(1u << slot);
    g_slot_dtors[slot] = 0;
    pthread_mutex_unlock(&g_tls_mutex);
}

static inline uint64_t *get_slot_ptr(Cpu *c, uint32_t slot) {
    if (slot >= MAX_TLS_SLOTS) return NULL;
    if (!c->tpidrro) return NULL;
    uint64_t tt = *(uint64_t *)(uintptr_t)(c->tpidrro + 0x1F8);
    if (!tt) return NULL;
    return (uint64_t *)(uintptr_t)(tt + 0x80 + ((uint64_t)slot << 3));
}

static void do_allocate_tls_slot(Cpu *c) {
    uint32_t *out_slot = (uint32_t *)(uintptr_t)c->x[0];
    uint64_t dtor = c->x[1];
    int slot = alloc_slot(dtor);
    LOG("[tls] AllocateTlsSlot out_slot=%p dtor=%llx -> slot=%d\n", (void *)out_slot, (unsigned long long)dtor, slot);
    if (slot >= 0 && out_slot) {
        *out_slot = (uint32_t)slot;
        uint64_t *val_ptr = get_slot_ptr(c, (uint32_t)slot);
        if (val_ptr) *val_ptr = 0;
        c->x[0] = 0; // ResultSuccess
    } else {
        c->x[0] = 0x1203; // ResultNoFreeTlsSlot
    }
}

static void do_free_tls_slot(Cpu *c) {
    uint32_t slot = (uint32_t)c->x[0];
    uint64_t *val_ptr = get_slot_ptr(c, slot);
    if (val_ptr) *val_ptr = 0;
    free_slot((int)slot);
}

static void do_get_tls_value(Cpu *c) {
    uint32_t slot = (uint32_t)c->x[0];
    uint64_t *val_ptr = get_slot_ptr(c, slot);
    c->x[0] = val_ptr ? *val_ptr : 0;
}

static void do_set_tls_value(Cpu *c) {
    uint32_t slot = (uint32_t)c->x[0];
    uint64_t val = c->x[1];
    uint64_t *val_ptr = get_slot_ptr(c, slot);
    if (val_ptr) *val_ptr = val;
}

static void do_get_used_count(Cpu *c) {
    pthread_mutex_lock(&g_tls_mutex);
    int count = __builtin_popcount(g_allocated_slots);
    pthread_mutex_unlock(&g_tls_mutex);
    c->x[0] = (uint32_t)count;
}

// Mangled C++ and C symbols
HLE_FUNC("_ZN2nn2os15AllocateTlsSlotEPNS0_7TlsSlotEPFvmE", os_alloc_tls) { do_allocate_tls_slot(c); }
HLE_FUNC("_ZN2nn2os18SdkAllocateTlsSlotEPNS0_7TlsSlotEPFvmE", os_sdk_alloc_tls) { do_allocate_tls_slot(c); }
HLE_FUNC("nnosAllocateTlsSlot", nnos_alloc_tls) { do_allocate_tls_slot(c); }

HLE_FUNC("_ZN2nn2os11FreeTlsSlotENS0_7TlsSlotE", os_free_tls) { do_free_tls_slot(c); }
HLE_FUNC("nnosFreeTlsSlot", nnos_free_tls) { do_free_tls_slot(c); }

HLE_FUNC("_ZN2nn2os11GetTlsValueENS0_7TlsSlotE", os_get_tls) { do_get_tls_value(c); }
HLE_FUNC("nnosGetTlsValue", nnos_get_tls) { do_get_tls_value(c); }

HLE_FUNC("_ZN2nn2os11SetTlsValueENS0_7TlsSlotEm", os_set_tls) { do_set_tls_value(c); }
HLE_FUNC("nnosSetTlsValue", nnos_set_tls) { do_set_tls_value(c); }

HLE_FUNC("_ZN2nn2os19GetUsedTlsSlotCountEv", os_used_tls_count) { do_get_used_count(c); }
HLE_FUNC("nnosGetUsedTlsSlotCount", nnos_used_tls_count) { do_get_used_count(c); }
