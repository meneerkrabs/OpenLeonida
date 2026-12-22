/* Reviewed terminal rows. The explanation is compiled, never supplied by a file. */
/* pad_enter: page 20 ignores the character argument; arg 4 needs a static parent. */
MD_NOTICE(DISABLED, "Jason", "Ready outfits", "Player outfits only")
MD_NOTICE(DISABLED, "Lucia", "Ready outfits", "Player outfits only")
MD_NOTICE(DISABLED, "Outfit slot", "Ready outfits", "Needs static parent")
/* kPatchesMissionList is a placeholder, not a selectable chapter list. */
MD_NOTICE(DISABLED, "Mission Replay", "Chapter 1", "No mission list")
MD_NOTICE(DISABLED, "Mission Replay", "Chapter 2", "No mission list")
MD_NOTICE(DISABLED, "Mission Replay", "Chapter 3", "No mission list")
MD_NOTICE(DISABLED, "Mission Replay", "Chapter 4", "No mission list")
MD_NOTICE(DISABLED, "Mission Replay", "Chapter 5", "No mission list")
MD_NOTICE(DISABLED, "Mission Replay", "Other missions", "No mission list")
/* pad_enter refuses page 41 categories 116 and 84, and the empty page 153. */
MD_NOTICE(DISABLED, "Paint", "Body trim (gold, carbon)", "No trim list")
MD_NOTICE(DISABLED, "Paint", "Wraps & liveries (gold)", "No wrap list")
MD_NOTICE(DISABLED, "Ped god mode", "Pick nearby peds", "Ped list empty")
/* Both characters share each key; Clouds is both a choice and a preset. */
MD_NOTICE(DISABLED, "Stats Menu", "Criminal profile", "Character unspecified")
MD_NOTICE(DISABLED, "Stats Menu", "Max all", "Character unspecified")
MD_NOTICE(DISABLED, "Stats Menu", "Max focus", "Character unspecified")
MD_NOTICE(DISABLED, "Stats Menu", "Max health", "Character unspecified")
MD_NOTICE(DISABLED, "Stats Menu", "Max melee stamina", "Character unspecified")
MD_NOTICE(DISABLED, "Stats Menu", "Max stamina", "Character unspecified")
MD_NOTICE(DISABLED, "Stats Menu", "Reset profile", "Character unspecified")
MD_NOTICE(DISABLED, "Weather Menu", "Clouds", "Choice or preset?")
/* kWeaponMenu declares browse rows, not actions or a selectable catalogue. */
MD_NOTICE(VIEW_ONLY, "Weapon Menu", "Give weapon", "Browse only")
MD_NOTICE(VIEW_ONLY, "Weapon Menu", "All weapons & variants", "Browse only")
MD_NOTICE(VIEW_ONLY, "Weapon Menu", "Weapon Editor (held gun)", "Browse only")

/* v0.7.1: page, exact key, expected evidence, compact UI reason. */
/* bodyguard_menu has no single-guard selector or validated roster deletion; deleting all is not equivalent. */
MD_REFUSAL("Bodyguard Menu", "Delete this guard", "no table match", "No guard selector")
MD_REFUSAL("Bodyguard Menu", "Guard to delete", "no table match", "No guard selector")
/* No guard appearance provider or per-spawn randomization flag in BodyguardState. */
MD_REFUSAL("Bodyguard Menu", "Random look per guard", "no table match", "No appearance provider")
/* chaos_more_action handles 45/2 only; no nearby-ped arm consumer for 45/1. */
MD_REFUSAL("Chaos & zombies", "Arm nearby peds", "kFunChaos", "No arm-peds handler")
/* kFunChaos has no zombie difficulty or spawn cadence controls, bounds or state owners. */
MD_REFUSAL("Chaos & zombies", "Difficulty", "no table match", "No zombie controls")
MD_REFUSAL("Chaos & zombies", "Spawn speed", "no table match", "No zombie controls")
/* world_rest_menu_action only records 45/3 and signals failure; world_rest_effects_action has no clear operation. */
MD_REFUSAL("Clear area", "Clear area", "kWorldRestClear", "No clear handler")
/* No garage bank serializer or file writer for XML export 67/34. */
MD_REFUSAL("Garage slot", "Export the 10 slots", "kXmlGarageSlot", "No garage exporter")
/* Only a ten-slot selector exists; no bank state, limits or switching provider. */
MD_REFUSAL("Garage slot", "Garage bank", "no table match", "No bank selector")
/* xml_slots_effects_action only spawns or clears staged XML. No vehicle snapshot producer for 51/2. */
MD_REFUSAL("Garage slot", "Save current car here", "kXmlGarageSlot", "No vehicle snapshot")
/* kOlSettingsHotkeys uses fixed chords here, not editable choices. The similarly named effect is not a shortcut. */
MD_REFUSAL("Hotkeys", "God mode", "no table match", "Fixed shortcut only")
MD_REFUSAL("Hotkeys", "Teleport to waypoint", "no table match", "Fixed shortcut only")
/* No hunger/thirst timer, HUD or damage owner; no validated settings ranges or restoration consumer. */
MD_REFUSAL("Hunger & thirst", "Damage at 0 (%/s)", "no table match", "No hunger system")
MD_REFUSAL("Hunger & thirst", "Drink restores (%)", "no table match", "No hunger system")
MD_REFUSAL("Hunger & thirst", "Food restores (%)", "no table match", "No hunger system")
MD_REFUSAL("Hunger & thirst", "Hunger empty (min)", "no table match", "No hunger system")
MD_REFUSAL("Hunger & thirst", "Show bars", "no table match", "No hunger system")
MD_REFUSAL("Hunger & thirst", "Thirst empty (min)", "no table match", "No hunger system")
MD_REFUSAL("Hunger & thirst", "Warning at (%)", "no table match", "No hunger system")
/* weapon_menu_try_action rejects inventory 41/4..7. No owned-weapon tick consumer or removal confirmation flow. */
MD_REFUSAL("Inventory", "Next carried gun", "kWeaponInventory", "No inventory handler")
MD_REFUSAL("Inventory", "Put moved weapons back", "kWeaponInventory", "No inventory handler")
MD_REFUSAL("Inventory", "Remove all weapons (reset owned)", "kWeaponInventory", "No inventory handler")
MD_REFUSAL("Inventory", "Reset owned weapons", "kWeaponInventory", "No inventory handler")
/* Weapon requests 58/774 and 58/775 lack a paired loadout snapshot and restore consumer. */
MD_REFUSAL("Inventory", "Restore loadout", "kWeaponInventory", "No loadout snapshot")
MD_REFUSAL("Inventory", "Save loadout", "kWeaponInventory", "No loadout snapshot")
/* outfit_jl has no live slot producer or registered tick; playermodel_effects_action cannot load a character slot. */
MD_REFUSAL("Jason", "Load this slot on Jason", "kPmJason", "No character slot")
/* outfit_jl has no live slot producer or registered tick; playermodel_effects_action cannot load a character slot. */
MD_REFUSAL("Lucia", "Load this slot on Lucia", "kPmLucia", "No character slot")
/* patches_menu_action explicitly refuses restore: no verified backup or save-restore transaction. */
MD_REFUSAL("Mission Replay", "Restore", "kPatchesMission", "No verified backup")
/* community_favorites_menu reads lists only. No live favorites XML export or filename owner. */
MD_REFUSAL("Model favorites (XML)", "Save my favorites as a list", "no table match", "No favorites writer")
/* SPOONER_MENU_ACTION_UNAVAILABLE points to an unconnected XML browser, not a selectable file list. */
MD_REFUSAL("Object Spooner Menu", "Saved maps (XML)", "kSpoonerRoot", "Browser not linked")
MD_REFUSAL("Object Spooner Menu", "Saved vehicles (XML)", "kSpoonerRoot", "Browser not linked")
/* No live outfit snapshot store or twenty-slot exporter in playermodel_effects. */
MD_REFUSAL("Outfit presets", "Export the 20 preset slots", "no table match", "No preset exporter")
/* No populated preset snapshot or post-model wardrobe application in playermodel_effects. */
MD_REFUSAL("Outfit presets", "Load (model, then outfit)", "kPmPresets", "No preset loader")
/* No one-shot wardrobe clear consumer for 52/4; the reversible clothing toggle is a different operation. */
MD_REFUSAL("Outfit presets", "Naked (take off all clothes)", "kPmPresets", "No wardrobe clear")
/* No live wardrobe registry selection and apply handler for a random outfit on the requested target. */
MD_REFUSAL("Outfit presets", "Random outfit", "kPmPresets", "No outfit picker")
MD_REFUSAL("Outfit presets", "Random outfit for nearest ped", "kPmPresets", "No outfit picker")
/* No target-specific tattoo enumeration and removal owner in playermodel_effects. */
MD_REFUSAL("Outfit presets", "Remove tattoos", "kPmPresets", "No tattoo handler")
MD_REFUSAL("Outfit presets", "Remove tattoos of nearest ped", "kPmPresets", "No tattoo handler")
/* No appearance snapshot producer or preset persistence path for 52/1. */
MD_REFUSAL("Outfit presets", "Save current outfit here", "kPmPresets", "No outfit snapshot")
/* No pre-change appearance snapshot or restore engine for 52/5. */
MD_REFUSAL("Outfit presets", "Undo last change", "kPmPresets", "No undo snapshot")
/* xml_slots_effects_action has no outfit target or wardrobe consumer for 52/30..33. Never substitute the player. */
MD_REFUSAL("Outfit slot", "Load this slot on them", "kXmlOutfitSlot", "No outfit target")
MD_REFUSAL("Outfit slot", "Random outfit for them", "kXmlOutfitSlot", "No outfit target")
MD_REFUSAL("Outfit slot", "Remove their tattoos", "kXmlOutfitSlot", "No outfit target")
MD_REFUSAL("Outfit slot", "Take their clothes off", "kXmlOutfitSlot", "No outfit target")
/* No live current-model capture and favorites writer; pm2_fav_save is blocked. */
MD_REFUSAL("Player Model Menu", "Favorite current model", "kPmOptions", "No favorites writer")
/* self_possess_action rejects 50/3 and 50/4: no clone creation ABI or owned clone handles for cleanup. */
MD_REFUSAL("Possess, clone, forcefield", "Clone yourself", "kSelfPossess", "No clone owner")
MD_REFUSAL("Possess, clone, forcefield", "Delete clones", "kSelfPossess", "No clone owner")
/* kGamemods105 links to an empty radio submenu; no editable station, player or audio owner. Config is not a binding. */
MD_REFUSAL("Radio Menu", "AirPlay station on the wheel", "no table match", "No radio controls")
MD_REFUSAL("Radio Menu", "AirPlay: auto pause", "no table match", "No radio controls")
MD_REFUSAL("Radio Menu", "Leonida Player on the wheel", "no table match", "No radio controls")
MD_REFUSAL("Radio Menu", "Radio on foot (headphones)", "no table match", "No radio controls")
MD_REFUSAL("Radio Menu", "Shuffle", "no table match", "No radio controls")
MD_REFUSAL("Radio Menu", "Station in every car", "no table match", "No radio controls")
MD_REFUSAL("Radio Menu", "Volume (%)", "no table match", "No radio controls")
/* spooner_remove2 has a filter only, not a live map-icon registry and removal owner for action 12. */
MD_REFUSAL("Remove Entities", "Remove leftover map icons (50 m)", "kSpoonerRemove", "No map icon registry")
/* community_presets_menu can read XML but has no current-vehicle snapshot and XML writer. */
MD_REFUSAL("Saved cars (XML files)", "Save current car", "no table match", "No vehicle writer")
/* community_presets_menu can read XML but has no current-outfit snapshot and XML writer. */
MD_REFUSAL("Saved outfits (XML)", "Save current outfit", "no table match", "No outfit writer")
/* kSettings implements save/load only; no reviewed delete operation or confirmation. */
MD_REFUSAL("Settings", "Delete saved settings", "no table match", "No settings deletion")
/* No language list, active file provider or translation selector in kSettings. */
MD_REFUSAL("Settings", "Language", "no table match", "No language list")
MD_REFUSAL("Settings", "Language file", "no table match", "No language list")
/* No hue state or validated slider bounds in kSettings. */
MD_REFUSAL("Settings", "Menu hue", "no table match", "No hue control")
/* SPOONER_MENU_ACTION_UNAVAILABLE: spooner_ped category pages are not registered with page_items/get_item. */
MD_REFUSAL("Spawn Entity Into World", "Peds & animals", "kSpoonerSpawn", "Ped list not linked")
/* The typed-ped keyboard and spawn ticks are not wired. The object-name browser accepts only argument 32. */
MD_REFUSAL("Spawn Entity Into World", "Type ped / animal name", "kSpoonerSpawn", "No ped input handler")
/* spooner_more_drop_stash prepares a plan but returns BLOCKED_BAG_CONSUMER; no live bag owner. */
MD_REFUSAL("Spooner / Extras", "Drop stash bag", "kSpoonerExtras", "No stash bag owner")
/* spooner_more_spawn_animal requires the host-only ped job; no live model/roster handoff. */
MD_REFUSAL("Spooner / Extras", "Spawn animal", "kSpoonerExtras", "No animal spawner")
/* kXmlMaps exposes a disconnected status only; no live map file index, reload command or selection provider. */
MD_REFUSAL("Spooner maps", "Cross on a map", "no table match", "Map list not linked")
MD_REFUSAL("Spooner maps", "Reload folder", "no table match", "Map list not linked")
/* spooner_files XML helpers have no connected map export request, filename owner or live file writer. */
MD_REFUSAL("Spooner maps", "Save all spawned as a map", "no table match", "No map writer")
/* kXmlVehicles exposes a disconnected status only; no live build index, reload command or selection provider. */
MD_REFUSAL("Spooner vehicles", "Cross on a build", "no table match", "Build list not linked")
MD_REFUSAL("Spooner vehicles", "Reload folder", "no table match", "Build list not linked")
/* No connected vehicle-and-attachments snapshot, XML serializer and live file writer. */
MD_REFUSAL("Spooner vehicles", "Save my car + attachments", "no table match", "No attachment writer")
/* teleport_rest_effects_action explicitly signals failure for 55/6; no launch consumer. */
MD_REFUSAL("Teleport to vehicles", "Launch vehicle up", "kTeleportRestVehicles", "No launch handler")
/* world_rest_menu_action only records 58/1027 and signals failure. No traffic push consumer. */
MD_REFUSAL("Traffic", "Push cars away", "kWorldRestTraffic", "No push handler")
/* vehx_effects rejects action 51. The XML garage uses a different selector and storage; do not retarget this slot. */
MD_REFUSAL("Vehicle Menu", "Clear this slot", "kVehxRows", "No vehicle slot owner")
MD_REFUSAL("Vehicle Menu", "Save current car here", "kVehxRows", "No vehicle slot owner")
MD_REFUSAL("Vehicle Menu", "Spawn saved car", "kVehxRows", "No vehicle slot owner")
/* No personal-vehicle assignment owner for vehx 51/0. A spawn or teleport is not ownership. */
MD_REFUSAL("Vehicle Menu", "Make personal vehicle", "kVehxRows", "No ownership handler")
/* No nearby vehicle enumeration and chrome upgrade handler for vehx 65. */
MD_REFUSAL("Vehicle Menu", "Max out nearby cars (chrome)", "kVehxRows", "No upgrade handler")
/* No tracker sweep consumer for vehx 60. The current vehicle protection toggle is not a nearby sweep. */
MD_REFUSAL("Vehicle Menu", "Remove trackers on nearby cars", "kVehxRows", "No tracker sweep")
/* vehx_effects has no typed vehicle keyboard and name-resolution consumer for 53/7. */
MD_REFUSAL("Vehicle Menu", "Spawn by name (type it)", "kVehxRows", "No vehicle input")
/* self_air_smash_request latches a phase but no live lift/slam phase consumer is registered. */
MD_REFUSAL("Walk on water / air, flight", "Smash (lift, then slam)", "kSelfFlight", "No slam handler")
/* self_air_throw_request sets a flag, but no live target-list producer feeds the floating-car tick. */
MD_REFUSAL("Walk on water / air, flight", "Throw the floating cars", "kSelfFlight", "No target list")
/* No selected weapon, ground placement or pickup ownership contract in weapon_menu. */
MD_REFUSAL("Weapon Menu", "Give as pickup", "no table match", "No selected weapon")
