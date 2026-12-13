#ifndef OL_MENU_GEOMETRY_H
#define OL_MENU_GEOMETRY_H

typedef struct {
    double body_height, footer_y, footer_center_y;
} OlMenuGeometry;

static inline OlMenuGeometry ol_menu_geometry(int rows, int limit)
{
    int visible = rows < limit ? rows : limit;
    double height = visible * 64.0;
    return (OlMenuGeometry){height, 604.0 + height, 641.5 + height};
}
#endif
