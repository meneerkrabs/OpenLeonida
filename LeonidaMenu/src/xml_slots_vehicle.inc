/* Include after the existing veh_* helpers, before veh_spawn_tick. This is
 * the spawner's adapter; the menu/FX module itself never dereferences game
 * data. Reuse the open engine's entity lookup, part registry and types. */
#include "xml_slots_effects.h"

static struct {
    Entity car;
    uint64_t model;
    uint32_t due;
    unsigned remaining;
} xml_vehicle_pass;

static uint32_t xml_vehicle_category(uint32_t token)
{
    const VehicleItem* item = (const VehicleItem*)vc_item_def(token);
    /* FUN_00135111 at 0x37ad2 resolves the registry; types.h VehicleResource
     * and VehicleItemDef describe the verified enabled and category fields. */
    if (!item || item->resource.enabled != 1 || !item->resource.definition) return 0;
    return ((const VehicleItemDef*)item->resource.definition)->category;
}

static uint64_t xml_vehicle_next_model(void)
{
    if (xml_vehicle_pass.remaining) return 0;
    uint64_t model = xml_slots_take_spawn_model();
    if (!model) return 0;
    /* XML_COMMUNITY.md lines 51 and 67: reject models outside the spawner list. */
    for (unsigned i = 0; i < sizeof kVeh / sizeof kVeh[0]; ++i)
        if (model == ((uint64_t)kVeh[i].u_00 | ((uint64_t)kVeh[i].u_04 << 32))) return model;
    fx_sound_fail();
    return 0;
}

static void xml_vehicle_spawned(Entity car, uint64_t model)
{
    if (!xml_slots_spawn_has_parts()) return;
    xml_vehicle_pass.car = car;
    xml_vehicle_pass.model = model;
    xml_vehicle_pass.due = (uint32_t)g_frame + 10u;
    xml_vehicle_pass.remaining = 3;
}

static void xml_vehicle_apply_tick(void)
{
    /* FUN_00135111 0x36ab9..0x36ae3 waits 10 ticks, then 30 between passes. */
    if (!xml_vehicle_pass.remaining || (int32_t)((uint32_t)g_frame - xml_vehicle_pass.due) < 0) return;
    xml_vehicle_pass.due = (uint32_t)g_frame + 30u;
    --xml_vehicle_pass.remaining;
    Entity car = xml_vehicle_pass.car;
    intptr_t entity = veh_resolve(&car);
    if (!entity || *(const uint8_t*)(entity + 0x30) != 2) {
        xml_vehicle_pass.remaining = 0;
        return;
    }
    /* Same model identity read as hook_vehicle.inc when it confirms a spawn. */
    const uint8_t* info = *(const uint8_t* const*)(entity + 0x20);
    if (!info || *(const uint64_t*)(info + 0x60) != xml_vehicle_pass.model) {
        xml_vehicle_pass.remaining = 0;
        return;
    }
    /* FUN_00135111 0x36b0f: existing C ABI and installed list reader, also
     * already used by veh_item_tick. Snapshot before firing any native. */
    const VehicleCustomization* data = veh_customization_data(entity);
    if (!data || (data->installed_count && !data->installed) || data->installed_count >= 1024) {
        if (!xml_vehicle_pass.remaining) fx_sound_fail();
        return;
    }
    static XmlSlotPart snapshot[1024];
    unsigned count = 0;
    for (unsigned i = 0; i < data->installed_count; ++i) {
        const VehicleResource* item = (const VehicleResource*)data->installed[i];
        uintptr_t address = (uintptr_t)item;
        if ((address & 7u) || address < UINT64_C(0x10000) || address >= UINT64_C(0x800000000000)) continue;
        if (item->vtable != GAME_VEHICLE_ITEM_VTABLE || !item->hash || !item->definition) continue;
        const VehicleItemDef* def = (const VehicleItemDef*)item->definition;
        snapshot[count++] = (XmlSlotPart){item->hash, def->category};
    }
    FxEntity fx_car = {{car.slot[0], car.slot[1]}};
    if (!xml_slots_apply_parts(fx_car, snapshot, count, xml_vehicle_category) && !xml_vehicle_pass.remaining)
        fx_sound_fail();
}
