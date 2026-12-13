#include "xml_slots_menu.h"
#include "community_presets_menu.h"
#include "community_favorites_menu.h"

#define TABLE(n) __attribute__((section(".table." #n), used))
#define LINK(title, target) {.type = 1, .page = target, .label = title}
#define CMD(title, id, n) {.action = id, .arg = n, .label = title}
#define INFO(title, detail) {.type = 5, .label = title, .text = detail}
#define HEAD(title) {.type = 6, .label = title}

/* v0.6 p195, ELF 0xcd500..0xcd640: p194/p245/p246/p247/p186/p187. */
static const MenuItem kXmlRoot[] TABLE(kXmlRoot) = {
    LINK("Teleport Menu", 47),
    LINK("Outfits", COMMUNITY_OUTFIT_MENU_PAGE),
    LINK("Garage", COMMUNITY_GARAGE_MENU_PAGE),
    LINK("Model favorites", COMMUNITY_FAVORITES_MENU_PAGE),
    LINK("Spooner maps", XML_SLOTS_MAPS_PAGE),
    LINK("Spooner vehicles", XML_SLOTS_VEHICLES_PAGE),
};

/* v0.6 p249; slider record 0xd0910, value at 0x11a0ec. */
static const MenuItem kXmlGarageSlot[] TABLE(kXmlGarageSlot) = {
    {.type = 3, .label = "Garage slot", .value = &g_xmlGarageSlot, .min = 1, .max = 10, .step = 1},
    INFO("In this slot", "Slot storage unavailable"),
    CMD("Save current car here", 51, 2),
    CMD("Spawn saved car", 51, 3),
    CMD("Clear this slot", 51, 4),
    CMD("Export the 10 slots", 67, 34),
    INFO("Garage file", "No slot file connected"),
};

/* v0.6 p252; Ready outfits record 0xd0ad0, slider 0xd0b50, value at 0x1186a8. */
static const MenuItem kXmlOutfitSlot[] TABLE(kXmlOutfitSlot) = {
    {.type = 1, .page = 20, .arg = 4, .label = "Ready outfits"},
    HEAD("Saved presets"),
    {.type = 3, .label = "Slot", .value = &g_xmlOutfitSlot, .min = 1, .max = 20, .step = 1},
    INFO("In this slot", "Slot storage unavailable"),
    CMD("Load this slot on them", 52, 30),
    HEAD("Quick"),
    CMD("Take their clothes off", 52, 31),
    CMD("Random outfit for them", 52, 32),
    CMD("Remove their tattoos", 52, 33),
};

/* Dynamic v0.6 pages outside the assigned row fixture; explicit placeholders. */
static const MenuItem kXmlMaps[] TABLE(kXmlMaps) = {INFO("Status", "Spooner map browser not connected")};
static const MenuItem kXmlVehicles[] TABLE(kXmlVehicles) = {INFO("Status", "Spooner vehicle browser not connected")};
#define PAGE(id, name, rows) {id, sizeof(rows) / sizeof((rows)[0]), rows, name}
const XmlSlotsPage kXmlSlotsPages[5] TABLE(kXmlSlotsPages) = {
    PAGE(XML_SLOTS_ROOT_PAGE, "XML Community Menu", kXmlRoot),
    PAGE(XML_SLOTS_GARAGE_PAGE, "Garage slot", kXmlGarageSlot),
    PAGE(XML_SLOTS_OUTFIT_PAGE, "Outfit slot", kXmlOutfitSlot),
    PAGE(XML_SLOTS_MAPS_PAGE, "Spooner maps", kXmlMaps),
    PAGE(XML_SLOTS_VEHICLES_PAGE, "Spooner vehicles", kXmlVehicles),
};
