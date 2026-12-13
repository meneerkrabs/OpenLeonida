#ifndef OL_IPL_MENU_H
#define OL_IPL_MENU_H
#include "types.h"
#include <stdbool.h>

enum { IPL_PAGE_219 = 113, IPL_PAGE_253 = 114, IPL_PAGE_254 = 120, IPL_PAGE_COUNT = 3 };
typedef struct IplPage {
    int32_t page, count;
    const MenuItem* items;
    const char* title;
} IplPage;
extern const IplPage kIplPages[IPL_PAGE_COUNT];

int ipl_menu_page(int32_t page);
int32_t ipl_menu_count(int32_t page);
int ipl_menu_item(int32_t page, int32_t row, MenuItem* item, char* label);
const char* ipl_menu_title(int32_t page);
bool ipl_menu_action(int32_t page, uint8_t action, int32_t arg);
void ipl_menu_tick(void);
int ipl_effects_action(int32_t page, uint8_t action, int32_t arg);
void ipl_effects_tick(void);
#endif
