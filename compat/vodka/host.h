#ifndef VICEWAVE_VODKA_HOST_H
#define VICEWAVE_VODKA_HOST_H
#include "vicehook.h"
#include "../../LeonidaMenu/src/natives.h"

/* Host-only driver, NOT exports of VODKA or ViceHook. Single owner thread,
 * one cooperative script. All borrowed storage must outlive vw_detach(). */
typedef struct {
    uint64_t id;
    void (*handler)(NativeCtx *);
} VwNative;

typedef struct {
    const VwNative *table;
    size_t count;
    void *arena; /* The only permitted target of memRead/memWrite. */
    size_t bytes;
    void (*log)(const char *);
} VwHost;

typedef BOOL (*VwEntry)(HMODULE, DWORD, void *);
bool vw_attach(const VwHost *host, HMODULE module, VwEntry entry, void (*on_load)(void));
/* Monotonic milliseconds. Drives one slice until yield/return; false if idle. */
bool vw_tick(uint64_t now_ms);
void vw_detach(void);
#endif
