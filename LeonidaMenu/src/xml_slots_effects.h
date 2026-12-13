#ifndef OL_XML_SLOTS_EFFECTS_H
#define OL_XML_SLOTS_EFFECTS_H
#include <stddef.h>
#include <stdint.h>
#include "fx.h"
typedef struct { uint32_t token, category; } XmlSlotPart;
typedef uint32_t (*XmlSlotPartCategory)(uint32_t token);
/* Script thread, only on the confirmed new vehicle. `current` is a validated
 * snapshot from the installed-parts array; lookup returns 0 if not registered. */
int xml_slots_apply_parts(FxEntity car, const XmlSlotPart* current, unsigned count,
                          XmlSlotPartCategory lookup);

int xml_slots_effects_action(int32_t page, uint8_t action, int32_t arg);
void xml_slots_effects_tick(void);
/* Script thread: read-only staging from the existing browser or legacy XML reader.
 * Invalid XML leaves the current contents unchanged. Never writes back to disk. */
int xml_slots_stage_xml(int32_t page, int32_t slot, const char* xml, size_t len);
const char* xml_slots_slot_status(int32_t page, int32_t slot);
/* Same script thread as effects_tick; consume when idle and no regular spawn is pending.
 * Pins the selected list for xml_slots_apply_parts until the next successful take. */
uint64_t xml_slots_take_spawn_model(void);
int xml_slots_spawn_has_parts(void);
#endif
