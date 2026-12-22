/* The v0.6 links select a component category, not a whole-car style or an
 * RGB index. Use the vehicle registry filter but never issue action 28. */
#include "paint_preview.h"
#include "bullets_paint.h"
#include "items.h"
#include "scan.h"

static const BpCat* category(int style)
{
    return style >= -116 && style < -1 ? bp_paint_cat(-style) : 0;
}

const char* paint_preview_title(int style)
{
    const BpCat* c = category(style);
    return c ? c->name : "Paint";
}

int paint_preview_fill(int style, uint64_t vehicle, intptr_t data)
{
    const BpCat* c = category(style);
    return c && vehicle && data ? vc_collect(vehicle, data, c->hash, 0) : 0;
}

int paint_preview_item(int style, uint32_t token, MenuItem* item, char* label)
{
    const BpCat* c = category(style);
    if (!c || !token || !item || !label) return 0;
    const VehicleItem* entry = (const VehicleItem*)vc_item_def(token);
    if (!entry || entry->resource.enabled != 1 || entry->resource.hash != token) return 0;
    const VehicleItemDef* def = (const VehicleItemDef*)entry->resource.definition;
    if (!def || def->category != c->hash) return 0;
    const char* name = lbl_text(veh_item_label(entry));
    if (!name || !*name) {
        label[0] = '#';
        for (int i = 0; i < 8; ++i) label[1+i] = "0123456789ABCDEF"[(token >> (28-4*i)) & 15];
        label[9] = 0;
        name = label;
    }
    *item = (MenuItem){.type = 5, .label = name, .text = "View only"};
    return 1;
}
