#include "wanted_menu.h"

/* RELR-decoded v0.6 ELF row records and choice arrays. */
static const char* const kWantedChoices0[] __attribute__((section(".table.kWantedChoices0"), used)) = {"0", "1", "2", "3", "4", "5", "6"};
static const char* const kWantedChoices1[] __attribute__((section(".table.kWantedChoices1"), used)) = {"Game", "0", "1", "2", "3", "4", "5", "6"};
static const char* const kWantedChoices2[] __attribute__((section(".table.kWantedChoices2"), used)) = {"Game", "Very easy", "Easy", "Normal", "Hard", "Very hard"};

static const MenuItem kWantedRows[] __attribute__((section(".table.kWantedRows"), used)) = {
    {.type = 6, .label = "Status"}, /* 0xc4e00 */
    {.type = 5, .label = "Wanted level", .text = "-"}, /* 0xc4e40 */
    {.type = 5, .label = "Police", .text = "-"}, /* 0xc4e80 */
    {.type = 6, .label = "Wanted level"}, /* 0xc4ec0 */
    {.type = 4, .label = "Set wanted stars", .action = 46, .arg = 1, .max = 6, .value = &g_wantedStars, .names = kWantedChoices0}, /* 0xc4f00 */
    {.type = 0, .label = "Clear wanted level", .action = 46, .arg = 2}, /* 0xc4f40 */
    {.type = 2, .label = "Never wanted", .value = &g_wantedNever}, /* 0xc4f80 */
    {.type = 2, .label = "Freeze wanted level", .value = &g_wantedFreeze}, /* 0xc4fc0 */
    {.type = 4, .label = "Max wanted level", .max = 7, .value = &g_wantedMax, .names = kWantedChoices1}, /* 0xc5000 */
    {.type = 6, .label = "Police"}, /* 0xc5040 */
    {.type = 2, .label = "Police ignore me", .value = &g_wantedIgnore}, /* 0xc5080 */
    {.type = 2, .label = "Crimes add no stars", .value = &g_wantedNoCrime}, /* 0xc50c0 */
    {.type = 4, .label = "Police difficulty", .max = 5, .value = &g_wantedDifficulty, .names = kWantedChoices2}, /* 0xc5100 */
};

const WantedPage kWantedPages[1] __attribute__((section(".table.kWantedPages"), used)) = {
    {WANTED_MENU_PAGE, sizeof kWantedRows / sizeof kWantedRows[0], "Wanted Level Menu", kWantedRows},
};
