#ifndef LEONIDA_OBJECTBROWSER_H
#define LEONIDA_OBJECTBROWSER_H

#include "types.h"

/* Port ids, not v0.6 ids. Port p72 belongs to Bodyguard. */
enum { OBJECTBROWSER_CATEGORIES = 193, OBJECTBROWSER_MODELS = 194, OBJECTBROWSER_SPAWN = 229 };

typedef struct {
    char title[32];
    uint16_t first, count;
} ObjectBrowserCategory;

typedef struct {
    uint64_t hash;
    char name[41]; /* v0.6 field can occupy all 40 bytes. */
} ObjectBrowserModel;

extern const ObjectBrowserCategory kObjectBrowserCategories[];
extern const ObjectBrowserModel kObjectBrowserModels[];
extern const int kObjectBrowserCategoryCount, kObjectBrowserModelCount;

int objectbrowser_page(int page);
int objectbrowser_select_category(int category);
int objectbrowser_count(int page);
const char *objectbrowser_title(int page);
int objectbrowser_item(int page, int row, MenuItem *item);
int objectbrowser_effects_action(int32_t page, uint8_t action, int32_t arg);
void objectbrowser_effects_tick(void);

#endif
