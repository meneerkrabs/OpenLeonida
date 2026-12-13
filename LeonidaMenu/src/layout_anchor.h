#ifndef OL_LAYOUT_ANCHOR_H
#define OL_LAYOUT_ANCHOR_H

/* v0.6 Anchor row (ELF file +0xc6360): choice order is the list index. */
typedef enum {
    OL_LAYOUT_ANCHOR_RIGHT = 0,
    OL_LAYOUT_ANCHOR_CENTRE = 1,
    OL_LAYOUT_ANCHOR_LEFT = 2,
} OlLayoutAnchor;

typedef struct {
    double x, y, scale_x, scale_y;
} OlLayoutTransform;

/* Resting, unclamped position for the current OpenLeonida panel, authored at
 * (2804, 367) with width 805. v0.6 FUN_001acfd8 places the rounded panel
 * width against the chosen horizontal edge (or truncates the centred left
 * coordinate to a stage pixel). The vertical origin is independent of anchor.
 * Pass a valid Settings scale percent (50..150); offsets are stage units.
 * This does not reproduce v0.6's theme-/height-dependent bounds or animation.
 */
static inline OlLayoutTransform ol_layout_anchor(int anchor, int scale_percent, int offset_x, int offset_y)
{
    const double panel_x = 2804.0, panel_y = 367.0;
    const int panel_width = 805;
    double scale_y = scale_percent / 100.0;
    int width = (panel_width * scale_percent + 50) / 100;
    double scale_x = (double)width / panel_width;
    int left;
    switch (anchor) {
    case OL_LAYOUT_ANCHOR_LEFT:   left = 231; break;
    case OL_LAYOUT_ANCHOR_CENTRE: left = (3840 - width) / 2; break;
    default:                     left = 3609 - width; break;
    }
    return (OlLayoutTransform){left + (double)offset_x - panel_x * scale_x,
                               panel_y + offset_y - panel_y * scale_y, scale_x, scale_y};
}

#endif
