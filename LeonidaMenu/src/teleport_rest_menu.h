#ifndef OL_TELEPORT_REST_MENU_H
#define OL_TELEPORT_REST_MENU_H

#include <stdbool.h>
#include "types.h"

#define TELEPORT_REST_VEHICLES_PAGE 159

typedef struct {
    uint8_t page;
    int32_t count;
    const MenuItem* items;
    const char* title;
} TeleportRestPage;

extern const TeleportRestPage kTeleportRestPages[1];
extern int32_t g_tpNearestType;

int teleport_rest_menu_page(int32_t page);
int32_t teleport_rest_menu_count(int32_t page);
int teleport_rest_menu_item(int32_t page, int32_t row, MenuItem* item, char* label);
const char* teleport_rest_menu_title(int32_t page);
bool teleport_rest_menu_action(int32_t page, uint8_t action, int32_t arg);
void teleport_rest_menu_tick(void);

int teleport_rest_effects_action(int32_t page, uint8_t action, int32_t arg);
void teleport_rest_effects_tick(void);
int teleport_rest_nearest_matches(int32_t filter, uint64_t model);

#endif
