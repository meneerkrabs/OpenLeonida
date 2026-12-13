#ifndef OL_XML_SLOTS_MENU_H
#define OL_XML_SLOTS_MENU_H
#include "types.h"
#include <stdbool.h>

#define XML_SLOTS_ROOT_PAGE 185
#define XML_SLOTS_GARAGE_PAGE 186
#define XML_SLOTS_OUTFIT_PAGE 187
#define XML_SLOTS_MAPS_PAGE 188
#define XML_SLOTS_VEHICLES_PAGE 189

typedef struct {
    int32_t page;
    int32_t count;
    const MenuItem* items;
    const char* title;
} XmlSlotsPage;
extern const XmlSlotsPage kXmlSlotsPages[5];
extern int32_t g_xmlGarageSlot, g_xmlOutfitSlot;
/* Unresolved command, published by the menu owner; not an effect acknowledgement. */
extern int32_t g_xmlSlotsReqPage, g_xmlSlotsReqAction, g_xmlSlotsReqArg, g_xmlSlotsReqSlot;
extern uint32_t g_xmlSlotsReq;

int xml_slots_menu_page(int32_t page);
int32_t xml_slots_menu_count(int32_t page);
int xml_slots_menu_item(int32_t page, int32_t row, MenuItem* item, char* label);
const char* xml_slots_menu_title(int32_t page);
bool xml_slots_menu_action(int32_t page, uint8_t action, int32_t arg);
void xml_slots_menu_tick(void);
#endif
