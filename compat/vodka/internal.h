#ifndef VICEWAVE_VODKA_INTERNAL_H
#define VICEWAVE_VODKA_INTERNAL_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
extern const uint64_t vw_mapped_ids[];
extern const size_t vw_mapped_count;
bool vw_participant(void);
bool vw_in_script(void);
bool vw_idle_driver(void);
void vw_input_reset(void);
int vw_private_dir(const char *path);
int vw_storage_root(void);
#endif
