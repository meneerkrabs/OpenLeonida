#include "tables.h"

int32_t g_fxReq, g_valRev;
static int32_t vignette, dof, edges, flare;
const MenuItem kMisc[5] = {[0] = {.type = 1, .page = 34, .label = "Post Effects Camera Menu"}};
const MenuItem kPostFx[9] = {
    [5] = {.type = 2, .label = "No vignette", .value = &vignette},
    [6] = {.type = 2, .label = "No dark edges", .value = &edges},
    [7] = {.type = 2, .label = "No depth of field", .value = &dof},
    [8] = {.type = 2, .label = "No lens flare", .value = &flare},
};
