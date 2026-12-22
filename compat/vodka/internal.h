#ifndef VICEWAVE_VODKA_INTERNAL_H
#define VICEWAVE_VODKA_INTERNAL_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
extern const uint64_t vw_mapped_ids[];
extern const size_t vw_mapped_count;
bool vw_participant(void);
bool vw_owns(void *module);
void vw_as_script(void (*fn)(void *), void *ctx);
bool vw_in_script(void);
bool vw_idle_driver(void);
int vw_next_id(void);
bool vw_text(const char *text, size_t max, bool printable);
void vw_events_reset(bool active);
bool vw_events_tick(void);
void vw_copy_text(char *out, int cap, const char *src);
bool vw_input_tick(void);
void vw_input_reset(void);
void vw_rows_reset(void);
void vw_menu_reset(void);
bool vw_rows_pick(int id);
int vw_private_dir(const char *path);
int vw_storage_root(void);
#endif
