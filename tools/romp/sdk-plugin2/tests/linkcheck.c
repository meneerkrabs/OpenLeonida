#include "ol_vise_glue.h"

extern void *memmove(void *, const void *, size_t);
extern void *memset(void *, int, size_t);
extern void *memcpy(void *, const void *, size_t);
extern int memcmp(const void *, const void *, size_t);
extern int bcmp(const void *, const void *, size_t);

/* Forceer ook symbolen die deze compilerversie toevallig niet aanroept. */
int linkcheck(void *a, void *b, size_t n, const ol_vise_config_t *cfg)
{
    memset(a, 0, n);
    memcpy(a, b, n);
    memmove(b, a, n);
    ol_vise_init(cfg);
    ol_vise_plugin_set(OL_PLUGIN_DECK, 1);
    ol_vise_plugin_set(OL_PLUGIN_HALFHP, 1);
    ol_vise_tick();
    ol_vise_shutdown();
    return memcmp(a, b, n) + bcmp(a, b, n);
}
