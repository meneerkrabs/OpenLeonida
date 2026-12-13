#ifndef OL_ESP_MENU_H
#define OL_ESP_MENU_H

#include "types.h"

#define ESP_MENU_PAGE 165
#define ESP_MISC_PAGE 166
#define ESP_VIEW_PAGE 167
#define ESP_SCREEN_PAGE 168
#define ESP_GRADING_REQUEST_PAGE 169
#define ESP_UNAVAILABLE_PAGE 170

extern int32_t g_espPedNames, g_espVehicleNames, g_espObjectHashes, g_espSnapFrom;
extern int32_t g_espShowDistance, g_espShowHealth, g_espShowModelName, g_espShowModelHash;
extern int32_t g_espShowStatus, g_espShowWeapon, g_espShowVehicle, g_espMaxDrawn;
extern int32_t g_espMenuTime;

typedef struct EspPageRow {
    int32_t page, count;
    const char* title;
    const MenuItem* items;
} EspPageRow;
extern const EspPageRow kEspPages[6];
extern const int8_t kEspLegacyRows[33];

/* The original Main and Debug links still target these legacy ids. */
static inline int32_t esp_menu_route(int32_t page)
{
    return page == 28 ? ESP_MENU_PAGE : page == 33 ? ESP_MISC_PAGE : page;
}

int esp_menu_page(int32_t page);
int32_t esp_menu_count(int32_t page);
int esp_menu_item(int32_t page, int32_t row, MenuItem* item, char* label);
const char* esp_menu_title(int32_t page);
bool esp_menu_action(int32_t page, uint8_t action, int32_t arg);
void esp_menu_tick(void);

#endif
