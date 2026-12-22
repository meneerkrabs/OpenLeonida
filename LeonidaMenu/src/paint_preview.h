#ifndef OL_PAINT_PREVIEW_H
#define OL_PAINT_PREVIEW_H
#include "vehsub_menu.h"

/* -1 is the normal list, >=0 a wheel style. Reserve only the four negative
 * category codes for read-only p41 links, never indices into kVehCat[111]. */
static inline int paint_preview_style(int parent, int arg)
{
    if (parent != OL_VEHSUB_PAINT_PAGE) return 0;
    return arg == 114 || arg == 115 || arg == 84 || arg == 116 ? -arg : 0;
}
const char* paint_preview_title(int style);
int paint_preview_fill(int style, uint64_t vehicle, intptr_t data);
int paint_preview_item(int style, uint32_t token, MenuItem* item, char* label);
#endif
