#include "stats_menu.h"

/* RELR-decoded v0.6 ELF row records and choice arrays. */
static const char* const kStatsChoices0[] __attribute__((section(".table.kStatsChoices0"), used)) = {"Running on Empty", "Partners in Crime", "Crazy in Love", "Hot Together"};
static const char* const kStatsChoices1[] __attribute__((section(".table.kStatsChoices1"), used)) = {"Psychopathic", "Ruthless", "Hardened", "Professional"};
static const char* const kStatsChoices2[] __attribute__((section(".table.kStatsChoices2"), used)) = {"$1,000", "$10,000", "$100,000", "$1,000,000", "$10,000,000"};

static const MenuItem kStatsRows[] __attribute__((section(".table.kStatsRows"), used)) = {
    {.type = 6, .label = "Jason & Lucia"}, /* 0xc4750 */
    {.type = 4, .label = "Relationship", .max = 3, .value = &g_statsRelation, .names = kStatsChoices0}, /* 0xc4790 */
    {.type = 3, .label = "Relationship points", .max = 100, .step = 5, .value = &g_statsPoints}, /* 0xc47d0 */
    {.type = 6, .label = "Lucia"}, /* 0xc4810 */
    {.type = 4, .label = "Criminal profile", .max = 3, .value = &g_statsLuciaProfile, .names = kStatsChoices1}, /* 0xc4850 */
    {.type = 0, .label = "Reset profile", .action = 44, .arg = 2}, /* 0xc4890 */
    {.type = 3, .label = "Max health", .max = 100, .step = 10, .value = &g_statsLuciaHealth}, /* 0xc48d0 */
    {.type = 3, .label = "Max stamina", .max = 100, .step = 10, .value = &g_statsLuciaStamina}, /* 0xc4910 */
    {.type = 3, .label = "Max melee stamina", .max = 100, .step = 10, .value = &g_statsLuciaMelee}, /* 0xc4950 */
    {.type = 3, .label = "Max focus", .max = 100, .step = 10, .value = &g_statsLuciaFocus}, /* 0xc4990 */
    {.type = 0, .label = "Max all", .action = 44, .arg = 1}, /* 0xc49d0 */
    {.type = 6, .label = "Jason"}, /* 0xc4a10 */
    {.type = 4, .label = "Criminal profile", .max = 3, .value = &g_statsJasonProfile, .names = kStatsChoices1}, /* 0xc4a50 */
    {.type = 0, .label = "Reset profile", .action = 44, .arg = 10}, /* 0xc4a90 */
    {.type = 3, .label = "Max health", .max = 100, .step = 10, .value = &g_statsJasonHealth}, /* 0xc4ad0 */
    {.type = 3, .label = "Max stamina", .max = 100, .step = 10, .value = &g_statsJasonStamina}, /* 0xc4b10 */
    {.type = 3, .label = "Max melee stamina", .max = 100, .step = 10, .value = &g_statsJasonMelee}, /* 0xc4b50 */
    {.type = 3, .label = "Max focus", .max = 100, .step = 10, .value = &g_statsJasonFocus}, /* 0xc4b90 */
    {.type = 0, .label = "Max all", .action = 44, .arg = 9}, /* 0xc4bd0 */
    {.type = 6, .label = "Money"}, /* 0xc4c10 */
    {.type = 4, .label = "Add cash", .action = 42, .arg = 1, .max = 4, .value = &g_statsCashAdd, .names = kStatsChoices2}, /* 0xc4c50 */
    {.type = 4, .label = "Add bank", .action = 42, .arg = 2, .max = 4, .value = &g_statsBankAdd, .names = kStatsChoices2}, /* 0xc4c90 */
    {.type = 4, .label = "Remove cash", .action = 42, .arg = 3, .max = 4, .value = &g_statsCashRemove, .names = kStatsChoices2}, /* 0xc4cd0 */
    {.type = 4, .label = "Remove bank", .action = 42, .arg = 4, .max = 4, .value = &g_statsBankRemove, .names = kStatsChoices2}, /* 0xc4d10 */
};

const StatsPage kStatsPages[1] __attribute__((section(".table.kStatsPages"), used)) = {
    {STATS_MENU_PAGE, sizeof kStatsRows / sizeof kStatsRows[0], "Stats Menu", kStatsRows},
};
