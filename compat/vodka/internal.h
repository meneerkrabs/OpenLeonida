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
bool vw_gameui_start(void);
void vw_gameui_tick(void);
void vw_gameui_reset(void);
void vw_gameui_home(bool open, uint32_t focus, int slot);
bool vw_gameui_app(uint32_t id);
bool vw_gameui_icon(uint32_t id, uint64_t *icon);
uint32_t vw_gameui_focus(void);
void vw_rows_reset(void);
void vw_menu_reset(void);
bool vw_rows_pick(int id);
int vw_private_dir(const char *path);
int vw_storage_root(void);
void vw_phone_reset(void);
void vw_phone_open(bool open);
int vw_stock_slot(uint32_t id);
void vw_hud_reset(void);
void vw_hud_tick(uint64_t now);
void vw_alerts_reset(void);
void vw_map_reset(void);
void vw_map_tick(void);
uint64_t vw_ui_picture(uint64_t key);
void vw_capture_reset(void);
void vw_capture_key(unsigned key, bool up);
void vw_input_commit(void);
struct VhPad;
void vw_capture_commit(const struct VhPad *pad, uint32_t mask);
void vw_claims_reset(void);
void vw_shortcuts_start(void);
void vw_console_toggle(void);
#endif
