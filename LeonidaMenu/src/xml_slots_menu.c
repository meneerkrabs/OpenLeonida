#include "xml_slots_menu.h"
#include "xml_slots_effects.h"

int32_t g_xmlGarageSlot = 1, g_xmlOutfitSlot = 1;
int32_t g_xmlSlotsReqPage, g_xmlSlotsReqAction, g_xmlSlotsReqArg, g_xmlSlotsReqSlot;
uint32_t g_xmlSlotsReq;

static const XmlSlotsPage* find_page(int32_t page)
{
    for (unsigned i = 0; i < sizeof kXmlSlotsPages / sizeof kXmlSlotsPages[0]; ++i)
        if (kXmlSlotsPages[i].page == page) return &kXmlSlotsPages[i];
    return 0;
}

int xml_slots_menu_page(int32_t page) { return find_page(page) != 0; }
int32_t xml_slots_menu_count(int32_t page)
{
    const XmlSlotsPage* p = find_page(page);
    return p ? p->count : 0;
}

int xml_slots_menu_item(int32_t page, int32_t row, MenuItem* item, char* label)
{
    const XmlSlotsPage* p = find_page(page);
    (void)label;
    if (!p || !item || row < 0 || row >= p->count) return 0;
    *item = p->items[row];
    if (page == XML_SLOTS_GARAGE_PAGE && row == 1)
        item->text = xml_slots_slot_status(page, g_xmlGarageSlot);
    if (page == XML_SLOTS_OUTFIT_PAGE && row == 3)
        item->text = xml_slots_slot_status(page, g_xmlOutfitSlot);
    return 1;
}

const char* xml_slots_menu_title(int32_t page)
{
    const XmlSlotsPage* p = find_page(page);
    return p ? p->title : 0;
}

bool xml_slots_menu_action(int32_t page, uint8_t action, int32_t arg)
{
    const XmlSlotsPage* p = find_page(page);
    if (!p || !action || (page != XML_SLOTS_GARAGE_PAGE && page != XML_SLOTS_OUTFIT_PAGE)) return false;
    int32_t slot = page == XML_SLOTS_GARAGE_PAGE ? g_xmlGarageSlot : g_xmlOutfitSlot;
    if (slot < 1 || slot > (page == XML_SLOTS_GARAGE_PAGE ? 10 : 20)) return false;
    for (int32_t i = 0; i < p->count; ++i) {
        const MenuItem* item = &p->items[i];
        if (item->type != 0 || item->action != action || item->arg != arg) continue;
        if (!xml_slots_effects_action(page, action, arg)) {
            g_xmlSlotsReqPage = page;
            g_xmlSlotsReqAction = action;
            g_xmlSlotsReqArg = arg;
            g_xmlSlotsReqSlot = slot;
            ++g_xmlSlotsReq;
        }
        return true;
    }
    return false;
}

void xml_slots_menu_tick(void) { xml_slots_effects_tick(); }
