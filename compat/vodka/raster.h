#ifndef VICEWAVE_RASTER_H
#define VICEWAVE_RASTER_H
#include "host.h"
#include "internal.h"
#include <math.h>
#include <string.h>
enum { SIDE = 64, AREA = SIDE * SIDE };
static inline bool coord(float x)
{
    return fabsf(x) <= 1e6f;
}
static inline bool box(float x, float y, float w, float h)
{
    return vw_participant() && coord(x) && coord(y) && w > 0 && h > 0 && coord(w) && coord(h);
}
static inline float center(int i)
{
    return (i + .5f) / SIDE;
}
void vw_paint(int index, uint32_t rgba);
void vw_add(int index, uint32_t rgba);
bool vw_rgba(int texture, unsigned char *out, size_t bytes);
#endif
