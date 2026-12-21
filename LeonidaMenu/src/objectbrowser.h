#ifndef LEONIDA_OBJECTBROWSER_H
#define LEONIDA_OBJECTBROWSER_H

#include "types.h"

/* Port ids, not v0.6 ids. Port p72 belongs to Bodyguard. */
enum { OBJECTBROWSER_CATEGORIES = 193, OBJECTBROWSER_MODELS = 194, OBJECTBROWSER_SPAWN = 229 };

typedef struct {
    char title[32];
    uint16_t first, count;
} ObjectBrowserCategory;

/* Compact: hashes + 32-bit offsets into one packed name blob (was 56 B/entry, now 12 B). */
typedef struct __attribute__((packed)) {
    uint64_t hash;
    uint32_t name_off;
} ObjectBrowserModel;

extern const ObjectBrowserCategory kObjectBrowserCategories[];
extern const ObjectBrowserModel kObjectBrowserModels[];
extern const char kObjectBrowserModelNames[];
static inline const char *objectbrowser_model_name(int index) {
    return kObjectBrowserModelNames + kObjectBrowserModels[index].name_off;
}
extern const int kObjectBrowserCategoryCount, kObjectBrowserModelCount;

int objectbrowser_page(int page);
int objectbrowser_select_category(int category);
int objectbrowser_count(int page);
const char *objectbrowser_title(int page);
int objectbrowser_item(int page, int row, MenuItem *item);
int objectbrowser_effects_action(int32_t page, uint8_t action, int32_t arg);
void objectbrowser_effects_tick(void);

#endif
