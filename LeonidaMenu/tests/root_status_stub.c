#include "wanted_menu.h"
#include "xml_slots_effects.h"

const char* wanted_effects_status(int32_t row) { (void)row; return ""; }
const char* xml_slots_slot_status(int32_t page, int32_t slot) { (void)page; (void)slot; return ""; }

/* No root link should need a generated browser page to pass mm_page_ok. */
int objectbrowser_page(int page) { (void)page; return 0; }
int spooner_browser_page(int page) { (void)page; return 0; }
