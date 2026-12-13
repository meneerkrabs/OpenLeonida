#include "esp_menu.h"
#include "esp_effects.h"
#include "tables.h"

/* Initial values from v0.6 p28 and p33, including zero-initialized BSS. */
int32_t g_espPedNames, g_espVehicleNames, g_espObjectHashes, g_espSnapFrom;
int32_t g_espShowDistance = 1, g_espShowHealth = 1, g_espShowModelName = 1;
int32_t g_espShowModelHash, g_espShowStatus, g_espShowWeapon, g_espShowVehicle;
int32_t g_espMaxDrawn = 10;
int32_t g_espMenuTime;

static const EspPageRow* esp_page(int32_t page)
{
    for (unsigned i = 0; i < sizeof kEspPages / sizeof kEspPages[0]; ++i)
        if (kEspPages[i].page == page) return &kEspPages[i];
    return 0;
}

int esp_menu_page(int32_t page) { return esp_page(page) != 0; }
int32_t esp_menu_count(int32_t page)
{
    const EspPageRow* p = esp_page(page);
    return p ? p->count : 0;
}

int esp_menu_item(int32_t page, int32_t row, MenuItem* item, char* label)
{
    const EspPageRow* p = esp_page(page);
    (void)label;
    if (!p || row < 0 || row >= p->count) return 0;
    if (page == ESP_MENU_PAGE && kEspLegacyRows[row] >= 0)
        *item = kEsp[(unsigned)kEspLegacyRows[row]];
    else if (page == ESP_VIEW_PAGE && row == 0)
        *item = kMisc[0];
    else if (page == ESP_SCREEN_PAGE && row < 4) {
        /* open p34 order: Vignette, Dark edges, DOF, Lens flare. */
        static const uint8_t positions[] = {5, 7, 6, 8};
        *item = kPostFx[positions[row]];
    } else
        *item = p->items[row];
    return 1;
}

const char* esp_menu_title(int32_t page)
{
    const EspPageRow* p = esp_page(page);
    return p ? p->title : 0;
}

bool esp_menu_action(int32_t page, uint8_t action, int32_t arg)
{
    return esp_menu_page(page) && esp_effects_action(page, action, arg);
}

void esp_menu_tick(void) { esp_effects_tick(); }
