/* Player Model Menu, the rows the open menu lacked, hand written from the v0.6 dump
 * (parity/v06/rea/leonida06-menu-tree.txt lines 80-135 and the per-row dump in
 * scratch/v06-areas/playermodel.json): same row order, same types and the same action/argument
 * pairs as Leonida v0.6. Only the rows with status "deels: ontbreekt" are here; "Model Changer",
 * "Outfit Changer" and "Model favorites (XML)" already are rows of the generated kPlayer table
 * (open page 19) and are not repeated (see INTEGRATION.md for the one link row kPlayer needs).
 *
 * Types follow the shared MenuItem layout: 0 = command (action runs on X), 1 = subpage,
 * 2 = toggle on its own global, 3 = slider (min/max/step, own global), 4 = choice list
 * (names, own global), 5 = read-only text, 6 = header.
 *
 * Slider range, choice strings, defaults and info texts are the ones of the v0.6 image: each row
 * record there is this MenuItem plus a hash, tools/v06_row_metadata.py reads them (output:
 * parity/v06/row-metadata.json, pages 19, 62, 196, 197, 213). The initial values were read from
 * the ELF again for this file: .data 0x1186a8 (Slot) = 1, .data 0x11928c (Animal attack) = 1,
 * every other value slot is .bss and starts at 0. No game address is invented anywhere in this
 * file: rows whose effect needs game code that the v0.6 evidence does not prove say what they
 * need; the rows the effect layer implements point at playermodel_effects.c.
 *
 * Page ids: see playermodel_menu.h. 136 = the rest of v0.6 p19, 137 = v0.6 p62, 138 = v0.6 p213,
 * 139 = v0.6 p196, 140 = v0.6 p197. */
#include "tables.h"
#include "community_presets_menu.h"
#include "playermodel_menu.h"

/* v0.6 0xc0350, 4 options: p19 row 14 (the record stores four pointers, no terminator slot) */
static const char* const kPmRandomEvery[] = {"Off", "5 s", "10 s", "30 s", 0};

/* v0.6 p19, the rows kPlayer lacks, in v0.6 order. "Model Changer" (row 1), "Model favorites
 * (XML)" (row 6) and "Outfit Changer" (row 8) are the existing kPlayer rows and are left out. */
const MenuItem kPmOptions[20] __attribute__((section(".table.kPmOptions"), used)) = {
    {.type = 6, .label = "Model"},
    {.type = 0, .action = 53, .arg = 1, .label = "Type model name"}, /* playermodel_effects.c: leonida06-menu.elf @ 0x11d65c, test_typed_name_matches; queues Model Changer */
    {.type = 0, .action = 50, .arg = 2, .label = "Back to my character"}, /* playermodel_effects.c queues playermodel_return.c: v0.6 FUN_0016a328 arg 2, native at 0x6a635, remembered Model Changer ped only. */
    {.type = 6, .label = "Favorites"},
    {.type = 0, .action = 52, .arg = 40, .label = "Favorite current model"}, /* effect: needs a round-trip-safe outfits.cfg writer for the v0.6 binary favorites array, not the XML favorites writer; current ID reader exists (0x15f0da.c @ 0x5f0da (toggle membership); 0x15f163.c @ 0x5f163 (outfits.cfg); playermodel_effects.c pm_ped_model) */
    {.type = 6, .label = "Outfits"},
    {.type = 1, .page = OL_PM_PRESETS_PAGE, .label = "Outfit presets"},
    {.type = 6, .label = "Outfit options"},
    {.type = 2, .label = "Lock outfit", .value = &g_pmLockOutfit}, /* effect: needs the wardrobe snapshot/reapply engine and refresh/release rules for request -3 (0x161306.c @ 0x61306; 0x15f39c.c @ 0x5f39c) */
    {.type = 2, .label = "Keep look, allow accessories", .value = &g_pmKeepLook}, /* effect: needs a validated accessory mask and merge against the held outfit snapshot (0x161306.c @ 0x61306) */
    {.type = 4, .label = "Random outfit every (saved!)", .value = &g_pmRandomEvery, .min = 0, .max = 3, .names = kPmRandomEvery}, /* playermodel_effects.c: timer (5/10/30 s, Off again on a ped change); the outfit change stays a request */
    {.type = 6, .label = "Model options"},
    {.type = 2, .label = "Keep weapons on model change", .value = &g_pmKeepWeapons}, /* effect: needs weapon capture and restore ordering across ped replacement and the script-context give ABI (0x160d4f.c @ 0x60d4f (native hash 0x8171d92)) */
    {.type = 2, .label = "Animal attack (R2)", .value = &g_pmAnimalAttack}, /* effect: needs the animal-only R2 gate and the task arguments on the script thread (leonida06-menu.elf @ 0x2d2f5) */
    {.type = 5, .label = "Fight & grab on a model", .text = "try rows below"},
    {.type = 2, .label = "Use Lucia's animations", .value = &g_pmLuciaAnims}, /* effect: needs a verified animation-set resolver/write for Lucia and its restoration on ped change (leonida06-menu.elf @ 0x475) */
    {.type = 2, .label = "Use Jason's animations", .value = &g_pmJasonAnims}, /* effect: needs a verified animation-set resolver/write for Jason, with Lucia/Jason mutual exclusion and restoration (leonida06-menu.elf @ 0x475) */
    {.type = 6, .label = "Story"},
    {.type = 5, .label = "Shops & items on a model", .text = "need Soft swap"},
    {.type = 1, .page = OL_PM_SOFTSWAP_PAGE, .label = "Soft swap (the story keeps working)"},
};

/* v0.6 p62 Outfit presets. Slot slider: .data 0x1186a8, min 1, max 20, step 1, initial 1. */
const MenuItem kPmPresets[18] __attribute__((section(".table.kPmPresets"), used)) = {
    {.type = 3, .label = "Slot", .value = &g_pmSlot, .min = 1, .max = 20, .step = 1}, /* playermodel_effects.c: the slot Save/Clear act on */
    {.type = 5, .label = "In this slot", .text = g_pmSlotText}, /* v0.6 .bss 0x139760: "empty" or "<model> (<outfit>, N items)" */
    {.type = 0, .action = 52, .arg = 1, .label = "Save current outfit here"}, /* effect: needs appearance snapshot field layout and slot/persistence update, not just model ID capture (leonida06-menu.elf @ 0x15334) */
    {.type = 0, .action = 52, .arg = 2, .label = "Load (model, then outfit)"}, /* effect: needs model completion detection and application of the outfit payload to the resulting ped (leonida06-menu.elf @ 0x664e) */
    {.type = 0, .action = 52, .arg = 3, .label = "Clear this slot"}, /* playermodel_effects.c: clears the slot record (FUN_00160814); the outfits.cfg write is not ported */
    {.type = 1, .page = COMMUNITY_OUTFIT_MENU_PAGE, .label = "Saved outfits (XML)"}, /* v0.6 p245; open page 52 already is this list */
    {.type = 6, .label = "Current model"},
    {.type = 0, .action = 52, .arg = 4, .label = "Naked (take off all clothes)"}, /* effect: needs the one-way wardrobe clear call for request -1, not the open menu no-clothing toggle (0x15f39c.c @ 0x5f39c) */
    {.type = 0, .action = 52, .arg = 6, .label = "Random outfit"}, /* effect: needs wardrobe registry traversal and resolved drawable selection/apply calls for request -2 (0x15f39c.c @ 0x5f39c) */
    {.type = 0, .action = 52, .arg = 14, .label = "Remove tattoos"}, /* effect: needs a verified tattoo item lookup and remove ABI for request -5 (0x15f39c.c @ 0x5f39c; 0x15d784.c @ 0x5d784) */
    {.type = 0, .action = 52, .arg = 5, .label = "Undo last change"}, /* effect: needs the pre-change slot-20 snapshot and its model/outfit restore engine (0x16055d.c @ 0x6055d) */
    {.type = 6, .label = "Nearest ped (30 m)"},
    {.type = 0, .action = 52, .arg = 7, .label = "Random outfit for nearest ped"}, /* effect: needs the wardrobe apply ABI for request -2; nearby-ped scanning is not outfit application (0x15f39c.c @ 0x5f39c; fx_nearby_peds) */
    {.type = 0, .action = 52, .arg = 13, .label = "Remove tattoos of nearest ped"}, /* effect: needs the tattoo remove ABI for request -5 on the selected valid nearest ped (0x15f39c.c @ 0x5f39c; 0x15d784.c @ 0x5d784) */
    {.type = 6, .label = "Jason / Lucia"},
    {.type = 1, .page = OL_PM_JASON_PAGE, .label = "Jason"},
    {.type = 1, .page = OL_PM_LUCIA_PAGE, .label = "Lucia"},
    {.type = 5, .label = "Presets file", .text = g_pmPresetsFileText}, /* v0.6 .bss 0x139720: "saved" or "write error" after a save, empty before (.text 0xba3); the presets file is not ported */
};

/* v0.6 p196 Jason: "Ready outfits" opens the outfit list with arg 3, the command loads slot
 * g_pmSlot on Jason. */
const MenuItem kPmJason[2] __attribute__((section(".table.kPmJason"), used)) = {
    {.type = 1, .page = 20, .arg = 3, .label = "Ready outfits"}, /* v0.6 p20; open page 20 already is this list */
    {.type = 0, .action = 52, .arg = 20, .label = "Load this slot on Jason"}, /* effect: needs the wardrobe engine behind outfit_jl.c (jl_bind hooks for FUN_0015f39c .text 0x5f39c dress, FUN_0016055d 0x6055d undo snapshot, FUN_0015f24b 0x5f24b items ready), a slot store with items (Save current outfit here), jl_action and jl_tick in playermodel_effects.c and a console measurement; the claim, the request 12/2 gate and the ped selection are transcribed and host-tested */
};

/* v0.6 p197 Lucia: same shape, arg 2 and argument 21. */
const MenuItem kPmLucia[2] __attribute__((section(".table.kPmLucia"), used)) = {
    {.type = 1, .page = 20, .arg = 2, .label = "Ready outfits"},
    {.type = 0, .action = 52, .arg = 21, .label = "Load this slot on Lucia"}, /* effect: needs the wardrobe engine behind outfit_jl.c (jl_bind hooks for FUN_0015f39c .text 0x5f39c dress, FUN_0016055d 0x6055d undo snapshot, FUN_0015f24b 0x5f24b items ready), a slot store with items (Save current outfit here), jl_action and jl_tick in playermodel_effects.c and a console measurement; the claim, the request 12/2 gate and the ped selection are transcribed and host-tested */
};

/* v0.6 p213 Soft swap. The info texts are .rodata strings of the v0.6 image (0xe77b1, 0xe8284,
 * 0xdcf86, 0xddaaf); "Status" points at the .data string "off" (0x1186c0). */
const MenuItem kPmSoftSwap[9] __attribute__((section(".table.kPmSoftSwap"), used)) = {
    {.type = 5, .label = "1.", .text = "Model Changer: pick a human"},
    {.type = 5, .label = "2.", .text = "Switch on Lucia or Jason"},
    {.type = 5, .label = "3.", .text = "Load a save: the swap starts"},
    {.type = 5, .label = "Both", .text = "repeat 1-2 for the other"},
    {.type = 6, .label = "Swap"},
    {.type = 2, .label = "Lucia plays as this model", .value = &g_pmLuciaPlays}, /* effect: needs the Lucia soft-swap lifecycle, request 9/10 selection and verified ped-info +0x60 ownership (leonida06-menu.elf: requests 9/10) */
    {.type = 2, .label = "Jason plays as this model", .value = &g_pmJasonPlays}, /* effect: needs the Jason soft-swap lifecycle, request 9/10 selection and verified ped-info +0x60 ownership (leonida06-menu.elf: requests 9/10) */
    {.type = 2, .label = "Keep the model's walk & voice", .value = &g_pmKeepWalkVoice}, /* effect: needs the model-info copy lifetime and restoration for walk and voice across a soft swap (0x161017.c @ 0x61017; leonida06-menu.elf @ 0x1100) */
    {.type = 5, .label = "Status", .text = "off"},
};

/* Page registry, in menu order. Counts are the v0.6 row counts (kPmOptions: v0.6 p19 minus
 * the three rows kPlayer already has). */
const PmPageRow kPlayerModelPages[5] __attribute__((section(".table.kPlayerModelPages"), used)) = {
    {OL_PM_OPTIONS_PAGE, 20, "Player Model Menu", kPmOptions},
    {OL_PM_PRESETS_PAGE, 18, "Outfit presets", kPmPresets},
    {OL_PM_SOFTSWAP_PAGE, 9, "Soft swap", kPmSoftSwap},
    {OL_PM_JASON_PAGE, 2, "Jason", kPmJason},
    {OL_PM_LUCIA_PAGE, 2, "Lucia", kPmLucia},
};
