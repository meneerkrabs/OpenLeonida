/* Main > Consumables Menu: the 83 rows of Leonida v0.6's Consumables area, in tree order (parity/v06/rea/
 * leonida06-menu-tree.txt p99-p106; rows and types also in parity/v06/BACKLOG.json). Page ids 79-83 are the ids
 * assigned to this port; the v0.6 ids (99, 102, 103, 104, 106) are kept on each table for traceability.
 *
 * Types are the menu's own: 3 = slider, 4 = choice list, 1 = submenu, 0 = action. Every item row keeps v0.6's
 * action 61 and its global item index in .arg, so the menu code can stay a 1:1 dump of the reference.
 *
 * effect: needs a consumable spawn path in game code. Action 61 only records the request (consumables_menu.c
 * keeps the amount, the spawn target and the hand in g_consReq/g_consItem); giving the item to the player or
 * dropping it in the world needs the game's object/weapon natives, which this port does not have yet.
 *
 * Hand written, same MenuItem layout as the generated tables (tools/gen_tables.py writes the others). */
#include "tables.h"
#include "consumables_menu.h"

/* The two choice lists and the Amount range are the ones of the v0.6 menu image (p99 rows 0-2), read by
 * tools/v06_row_metadata.py (output: parity/v06/row-metadata.json). Both lists are static in v0.6. Each ends in
 * a 0 slot, so max = count - 1. Mind the indices: Spawn to 0 = Inventory, 1 = Ground; Hand 0 = Game picks,
 * 1 = Right, 2 = Left. Amount is 1..10 step 1 in v0.6 as well. */
/* v0.6 0xca420, 2 options: p99 row 1 */
static const char* const kConsSpawnTo[] = {"Inventory", "Ground", 0};
/* v0.6 0xca430, 3 options: p99 row 2 */
static const char* const kConsHand[] = {"Game picks", "Right", "Left", 0};

/* Main page, v0.6 p99: Amount, Spawn to, Hand, then the four categories. */
const MenuItem kConsumables[7] __attribute__((section(".table.kConsumables"), used)) = {
    {3, 0, 0, 0, 0, "Amount", &g_consAmount, 1, 10, 1, 0, 0, 0},
    {4, 0, 0, 0, 0, "Spawn to", &g_consSpawnTo, 0, 1, 0, 0, kConsSpawnTo, 0},
    {4, 0, 0, 0, 0, "Hand", &g_consHand, 0, 2, 0, 0, kConsHand, 0},
    {1, CONSUMABLES_FOOD_PAGE, 0, 0, 0, "Food", 0, 0, 0, 0, 0, 0, 0},
    {1, CONSUMABLES_DRINKS_PAGE, 0, 0, 0, "Drinks", 0, 0, 0, 0, 0, 0, 0},
    {1, CONSUMABLES_MEDICAL_PAGE, 0, 0, 0, "Medical & armor", 0, 0, 0, 0, 0, 0, 0},
    {1, CONSUMABLES_OTHER_PAGE, 0, 0, 0, "Other", 0, 0, 0, 0, 0, 0, 0},
};

/* Food, v0.6 p102, action 61 args 0-21. */
const MenuItem kConsFood[22] __attribute__((section(".table.kConsFood"), used)) = {
    {0, 0, CONSUMABLES_MENU_SPAWN, 0, 0, "Hors d'Oeuvres", 0, 0, 0, 0, 0, 0, 0},
    {0, 0, CONSUMABLES_MENU_SPAWN, 0, 1, "Bam's Buns", 0, 0, 0, 0, 0, 0, 0},
    {0, 0, CONSUMABLES_MENU_SPAWN, 0, 2, "Granola Bar", 0, 0, 0, 0, 0, 0, 0},
    {0, 0, CONSUMABLES_MENU_SPAWN, 0, 3, "Candybox Milk Chocolate", 0, 0, 0, 0, 0, 0, 0},
    {0, 0, CONSUMABLES_MENU_SPAWN, 0, 4, "Meteorite Bar", 0, 0, 0, 0, 0, 0, 0},
    {0, 0, CONSUMABLES_MENU_SPAWN, 0, 5, "Angel-Os", 0, 0, 0, 0, 0, 0, 0},
    {0, 0, CONSUMABLES_MENU_SPAWN, 0, 6, "Muesli", 0, 0, 0, 0, 0, 0, 0},
    {0, 0, CONSUMABLES_MENU_SPAWN, 0, 7, "Bocadillos Chips", 0, 0, 0, 0, 0, 0, 0},
    {0, 0, CONSUMABLES_MENU_SPAWN, 0, 8, "Flaming O's Chili Chips", 0, 0, 0, 0, 0, 0, 0},
    {0, 0, CONSUMABLES_MENU_SPAWN, 0, 9, "Maize Balls", 0, 0, 0, 0, 0, 0, 0},
    {0, 0, CONSUMABLES_MENU_SPAWN, 0, 10, "Phat Chips", 0, 0, 0, 0, 0, 0, 0},
    {0, 0, CONSUMABLES_MENU_SPAWN, 0, 11, "Quads Chips", 0, 0, 0, 0, 0, 0, 0},
    {0, 0, CONSUMABLES_MENU_SPAWN, 0, 12, "Belial Hot Sauce (inventory)", 0, 0, 0, 0, 0, 0, 0},
    {0, 0, CONSUMABLES_MENU_SPAWN, 0, 13, "Glazed Donut", 0, 0, 0, 0, 0, 0, 0},
    {0, 0, CONSUMABLES_MENU_SPAWN, 0, 14, "Empanada", 0, 0, 0, 0, 0, 0, 0},
    {0, 0, CONSUMABLES_MENU_SPAWN, 0, 15, "Fuel Tank Protein Bar", 0, 0, 0, 0, 0, 0, 0},
    {0, 0, CONSUMABLES_MENU_SPAWN, 0, 16, "Throb Protein Bar", 0, 0, 0, 0, 0, 0, 0},
    {0, 0, CONSUMABLES_MENU_SPAWN, 0, 17, "Apple", 0, 0, 0, 0, 0, 0, 0},
    {0, 0, CONSUMABLES_MENU_SPAWN, 0, 18, "Hot Dog", 0, 0, 0, 0, 0, 0, 0},
    {0, 0, CONSUMABLES_MENU_SPAWN, 0, 19, "Mac and Cheese", 0, 0, 0, 0, 0, 0, 0},
    {0, 0, CONSUMABLES_MENU_SPAWN, 0, 20, "Cheese Pasta", 0, 0, 0, 0, 0, 0, 0},
    {0, 0, CONSUMABLES_MENU_SPAWN, 0, 21, "Sandwich", 0, 0, 0, 0, 0, 0, 0},
};

/* Drinks, v0.6 p103, action 61 args 22-58. */
const MenuItem kConsDrinks[37] __attribute__((section(".table.kConsDrinks"), used)) = {
    {0, 0, CONSUMABLES_MENU_SPAWN, 0, 22, "Barracho Beer", 0, 0, 0, 0, 0, 0, 0},
    {0, 0, CONSUMABLES_MENU_SPAWN, 0, 23, "Dreich Pilsner", 0, 0, 0, 0, 0, 0, 0},
    {0, 0, CONSUMABLES_MENU_SPAWN, 0, 24, "Lavazas Beer", 0, 0, 0, 0, 0, 0, 0},
    {0, 0, CONSUMABLES_MENU_SPAWN, 0, 25, "Logger Beer", 0, 0, 0, 0, 0, 0, 0},
    {0, 0, CONSUMABLES_MENU_SPAWN, 0, 26, "Patriot Beer", 0, 0, 0, 0, 0, 0, 0},
    {0, 0, CONSUMABLES_MENU_SPAWN, 0, 27, "Pindayho Beer", 0, 0, 0, 0, 0, 0, 0},
    {0, 0, CONSUMABLES_MENU_SPAWN, 0, 28, "Pisswasser Pilsner", 0, 0, 0, 0, 0, 0, 0},
    {0, 0, CONSUMABLES_MENU_SPAWN, 0, 29, "Stronzo Beer", 0, 0, 0, 0, 0, 0, 0},
    {0, 0, CONSUMABLES_MENU_SPAWN, 0, 30, "Pisswasser Can", 0, 0, 0, 0, 0, 0, 0},
    {0, 0, CONSUMABLES_MENU_SPAWN, 0, 31, "Pisswasser 6-Pack", 0, 0, 0, 0, 0, 0, 0},
    {0, 0, CONSUMABLES_MENU_SPAWN, 0, 32, "Patriot 6-Pack", 0, 0, 0, 0, 0, 0, 0},
    {0, 0, CONSUMABLES_MENU_SPAWN, 0, 33, "Logger 6-Pack", 0, 0, 0, 0, 0, 0, 0},
    {0, 0, CONSUMABLES_MENU_SPAWN, 0, 34, "Barracho 6-Pack", 0, 0, 0, 0, 0, 0, 0},
    {0, 0, CONSUMABLES_MENU_SPAWN, 0, 35, "Lavazas 6-Pack", 0, 0, 0, 0, 0, 0, 0},
    {0, 0, CONSUMABLES_MENU_SPAWN, 0, 36, "Pindayho 6-Pack", 0, 0, 0, 0, 0, 0, 0},
    {0, 0, CONSUMABLES_MENU_SPAWN, 0, 37, "Protein Shake", 0, 0, 0, 0, 0, 0, 0},
    {0, 0, CONSUMABLES_MENU_SPAWN, 0, 38, "Champagne", 0, 0, 0, 0, 0, 0, 0},
    {0, 0, CONSUMABLES_MENU_SPAWN, 0, 39, "La Nuit Etoilee Champagne", 0, 0, 0, 0, 0, 0, 0},
    {0, 0, CONSUMABLES_MENU_SPAWN, 0, 40, "Coffee (Mug)", 0, 0, 0, 0, 0, 0, 0},
    {0, 0, CONSUMABLES_MENU_SPAWN, 0, 41, "Coffee (Low)", 0, 0, 0, 0, 0, 0, 0},
    {0, 0, CONSUMABLES_MENU_SPAWN, 0, 42, "Coffee (Low 2)", 0, 0, 0, 0, 0, 0, 0},
    {0, 0, CONSUMABLES_MENU_SPAWN, 0, 43, "Coffee (Mid)", 0, 0, 0, 0, 0, 0, 0},
    {0, 0, CONSUMABLES_MENU_SPAWN, 0, 44, "Coffee (High)", 0, 0, 0, 0, 0, 0, 0},
    {0, 0, CONSUMABLES_MENU_SPAWN, 0, 45, "Coffee Grounds", 0, 0, 0, 0, 0, 0, 0},
    {0, 0, CONSUMABLES_MENU_SPAWN, 0, 46, "Sprunk Fuel Soda", 0, 0, 0, 0, 0, 0, 0},
    {0, 0, CONSUMABLES_MENU_SPAWN, 0, 47, "Smoothie", 0, 0, 0, 0, 0, 0, 0},
    {0, 0, CONSUMABLES_MENU_SPAWN, 0, 48, "Blitz Berry Smoothie", 0, 0, 0, 0, 0, 0, 0},
    {0, 0, CONSUMABLES_MENU_SPAWN, 0, 49, "Blitz Green Smoothie", 0, 0, 0, 0, 0, 0, 0},
    {0, 0, CONSUMABLES_MENU_SPAWN, 0, 50, "Soda Bottle", 0, 0, 0, 0, 0, 0, 0},
    {0, 0, CONSUMABLES_MENU_SPAWN, 0, 51, "eCola Soda", 0, 0, 0, 0, 0, 0, 0},
    {0, 0, CONSUMABLES_MENU_SPAWN, 0, 52, "Sprunk Soda", 0, 0, 0, 0, 0, 0, 0},
    {0, 0, CONSUMABLES_MENU_SPAWN, 0, 53, "Mr Enigma Soda", 0, 0, 0, 0, 0, 0, 0},
    {0, 0, CONSUMABLES_MENU_SPAWN, 0, 54, "Fizzazz Soda", 0, 0, 0, 0, 0, 0, 0},
    {0, 0, CONSUMABLES_MENU_SPAWN, 0, 55, "CBD Soda", 0, 0, 0, 0, 0, 0, 0},
    {0, 0, CONSUMABLES_MENU_SPAWN, 0, 56, "Raine Water", 0, 0, 0, 0, 0, 0, 0},
    {0, 0, CONSUMABLES_MENU_SPAWN, 0, 57, "Macbeth Whiskey", 0, 0, 0, 0, 0, 0, 0},
    {0, 0, CONSUMABLES_MENU_SPAWN, 0, 58, "Red: Crimson Harlot", 0, 0, 0, 0, 0, 0, 0},
};

/* Medical & armor, v0.6 p104, action 61 args 59-66. */
const MenuItem kConsMedical[8] __attribute__((section(".table.kConsMedical"), used)) = {
    {0, 0, CONSUMABLES_MENU_SPAWN, 0, 59, "First Aid Kit", 0, 0, 0, 0, 0, 0, 0},
    {0, 0, CONSUMABLES_MENU_SPAWN, 0, 60, "Trauma Kit", 0, 0, 0, 0, 0, 0, 0},
    {0, 0, CONSUMABLES_MENU_SPAWN, 0, 61, "Adrenaline", 0, 0, 0, 0, 0, 0, 0},
    {0, 0, CONSUMABLES_MENU_SPAWN, 0, 62, "Zombix", 0, 0, 0, 0, 0, 0, 0},
    {0, 0, CONSUMABLES_MENU_SPAWN, 0, 63, "Energy Bar", 0, 0, 0, 0, 0, 0, 0},
    {0, 0, CONSUMABLES_MENU_SPAWN, 0, 64, "Vitality Manifestick", 0, 0, 0, 0, 0, 0, 0},
    {0, 0, CONSUMABLES_MENU_SPAWN, 0, 65, "Pure Manifestick", 0, 0, 0, 0, 0, 0, 0},
    {0, 0, CONSUMABLES_MENU_SPAWN, 0, 66, "Body Armor", 0, 0, 0, 0, 0, 0, 0},
};

/* Other, v0.6 p106, action 61 args 67-75. */
const MenuItem kConsOther[9] __attribute__((section(".table.kConsOther"), used)) = {
    {0, 0, CONSUMABLES_MENU_SPAWN, 0, 67, "Ammo Pack", 0, 0, 0, 0, 0, 0, 0},
    {0, 0, CONSUMABLES_MENU_SPAWN, 0, 68, "Explosives Pack", 0, 0, 0, 0, 0, 0, 0},
    {0, 0, CONSUMABLES_MENU_SPAWN, 0, 69, "Cigarettes", 0, 0, 0, 0, 0, 0, 0},
    {0, 0, CONSUMABLES_MENU_SPAWN, 0, 70, "Macizo Cigar", 0, 0, 0, 0, 0, 0, 0},
    {0, 0, CONSUMABLES_MENU_SPAWN, 0, 71, "Driip Vape", 0, 0, 0, 0, 0, 0, 0},
    {0, 0, CONSUMABLES_MENU_SPAWN, 0, 72, "Joint", 0, 0, 0, 0, 0, 0, 0},
    {0, 0, CONSUMABLES_MENU_SPAWN, 0, 73, "Coke Baggie", 0, 0, 0, 0, 0, 0, 0},
    {0, 0, CONSUMABLES_MENU_SPAWN, 0, 74, "Pet Snacks x10 (inventory)", 0, 0, 0, 0, 0, 0, 0},
    {0, 0, CONSUMABLES_MENU_SPAWN, 0, 75, "Veterinary Pills", 0, 0, 0, 0, 0, 0, 0},
};
