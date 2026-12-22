/* Leonida v0.6 p88, records 0xc95f0..0xc9730. The root and p89 link to the existing Open pages. */
#include "teleport_rest_menu.h"
#include "tables.h"
#include "globals.h"

/* v0.6 record 0xc9630: .bss value 0x1288a4, 0..4, five relocated names. */
static const char* const kTeleportRestTypes[] __attribute__((section(".table.kTeleportRestTypes"), used)) = {
    "All", "Cars", "Bikes", "Aircraft", "Boats",
};

static const MenuItem kTeleportRestVehicles[] __attribute__((section(".table.kTeleportRestVehicles"), used)) = {
    {.type = 4, .action = 9, .label = "Nearest vehicle", .value = &g_tpSeat, .max = 1, .names = kSeats},
    {.type = 4, .label = "Nearest: type", .value = &g_tpNearestType, .max = 4, .names = kTeleportRestTypes},
    /* Existing Open slider, retaining its current step and state. */
    {.type = 3, .label = "Nearest: not closer than (m)", .value = &g_tpNearestMin, .max = 500, .step = 5},
    {.type = 4, .action = 10, .label = "Last used vehicle", .value = &g_tpSeat, .max = 1, .names = kSeats},
    {.type = 1, .page = 16, .label = "Personal vehicles"},
    /* effect: needs a console run; teleport_rest_menu_tick: occupied vehicle only, local Z target via vehx velocity calls */
    {.type = 0, .action = 55, .arg = 6, .label = "Launch vehicle up"},
};

const TeleportRestPage kTeleportRestPages[1] __attribute__((section(".table.kTeleportRestPages"), used)) = {
    { TELEPORT_REST_VEHICLES_PAGE, sizeof kTeleportRestVehicles / sizeof kTeleportRestVehicles[0],
      kTeleportRestVehicles, "Teleport to vehicles" },
};
