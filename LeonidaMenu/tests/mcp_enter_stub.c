/* Compile pad_enter from pad.c against the fixed menu rows and no console hooks. */
#include <stdbool.h>
#include "pad.h"
#include "items.h"
#include "objectbrowser.h"
#include "spooner_browser.h"
#include "patches_menu.h"
#include "paint_preview.h"
int patches_menu_select_chapter(int32_t parent, int32_t chapter)
{
    return parent == OL_PATCHES_MISSION_PAGE && chapter >= 0 && chapter < 6;
}
#include "world_rest_menu.h"
#include "esp_menu.h"
extern int32_t g_page, g_sel, g_depth;
extern bool g_lblQuiet;
int g_stackPage[8], g_stackSel[8], g_imgDict, g_fontTarget, g_font[1] = {7};
static int debug_entry_arg[9], g_placeCat, g_secretCat, g_modelCat, g_wdCat, g_wdSex;
static int g_wdGroup, g_wdGroupN, g_wdGroupFirst, g_wvN, g_wvScan, g_bsScan;
static int g_fxList, g_vehClass, g_vcRowN, g_vcScan, g_vcCat, g_vcStyle, g_vcN, g_vcGroup, g_rev;
static uint64_t g_reqTxd;
static struct { unsigned hash, label_hash; } kImgDicts[4];
static unsigned char kWdCats[515][19];
int host_paint_enter(int source, int arg)
{
    const MenuItem item = {.type = 1, .page = 41, .arg = arg};
    if (!pad_enter(&item, source, 7)) return 0;
    return g_vcScan == 1 && g_vcCat == -1 ? g_vcStyle : 1;
}
#define BMP_MODELS_PAGE 999
#define objectbrowser_select_category(a) 0
int host_refuse;
#define ipl_menu_page(p) (host_refuse && (p) == 9)
#define gamemods_menu_page(p) 0
#define world_rest_menu_count(p) 0
#define sound_hash(h) ((void)0)
#define pad_remember_current() ((void)0)
#define pv_scan() ((void)0)
#define bodyguard_model_picker_select(a) ((void)0)
#define pad_find_outfits() ((void)0)
#define wd_scan() ((void)0)
#define debug_recalled_row(p,parent,a,c) ((void)(parent), -1)
