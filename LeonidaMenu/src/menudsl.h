#ifndef VICEWAVE_MENUDSL_H
#define VICEWAVE_MENUDSL_H

#include <stddef.h>
#include <stdint.h>

#define MD_MAX_BYTES 65536u
#define MD_MAX_ARGS 4u

enum md_op {
    MD_NEEDS_NEW_ACTION, MD_SUBMENU, MD_TOGGLE, MD_SLIDER, MD_CHOICE, MD_TELEPORT,
    MD_SPAWN, MD_SET_STAT, MD_GIVE_WEAPON, MD_NATIVE_CALL, MD_RUN_SCRIPT, MD_WEATHER,
    MD_NOTIFY, MD_INTERIOR, MD_OWNER_ACTION, MD_OWNER_LINK, MD_OWNER_BROWSER,
    MD_OWNER_STATUS, MD_DISABLED, MD_VIEW_ONLY, MD_OP_COUNT
};
enum md_when { MD_ALWAYS, MD_ON_FOOT, MD_IN_VEHICLE, MD_SCRIPTS_ENABLED };

typedef struct {
    const uint8_t *pages, *rows, *words, *strings;
    uint16_t page_count, row_count, word_count, string_bytes;
} md_menu;

typedef struct {
    const char *name;
    uint16_t count;
} md_page;

typedef struct {
    const char *page, *key, *config;
    uint64_t hash;
    uint32_t args[MD_MAX_ARGS];
    uint8_t op, when, argc;
} md_row;

/* Borrow the immutable blob through the last lookup/callback. No allocation.
 * A failed open invalidates the output. Only use views produced by md_open. */
int md_open(md_menu *out, const uint8_t *blob, size_t size);
int md_page_at(const md_menu *menu, unsigned page, md_page *out);
int md_row_at(const md_menu *menu, unsigned page, unsigned index, md_row *out);

/* Trusted code owns the table and context. A missing handler is a refusal.
 * The row passed to a callback is valid for the duration of that call only. */
typedef int (*md_handler)(void *ctx, const md_row *row);
typedef struct { md_handler by_op[MD_OP_COUNT]; } md_handlers;
typedef struct { int in_vehicle, scripts_enabled; } md_env;
int md_visible(const md_row *row, md_env env);
int md_dispatch(const md_menu *menu, unsigned page, unsigned index, md_env env,
                const md_handlers *handlers, void *ctx);

#endif
