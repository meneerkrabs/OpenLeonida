#ifndef OL_WORLD_WEATHER_H
#define OL_WORLD_WEATHER_H
#include <stdint.h>

/* "Hold the picked weather" tegen het eigen weerplanner-overschrijven van het spel.
 *
 * Het menu roept SET_WEATHER_TYPE precies één keer per keuze (bytegelijk aan v0.6,
 * raw/LeonidaMenu.disasm.txt 0x19f5..0x1a69). Daarna schrijft de weersplanner van het
 * spel het type zelf weer weg: v0.6 loste dat loader-side op met de gamepatch
 * "weather fix" (cave 0x936a400 + hooks 0x18e7406/0x18e7421/0x191bf25,
 * notes/patches.md), en die patch is in deze port niet overgezet. De menu-side
 * tegenhanger hier is: houd de gekozen hash en zet hem periodiek opnieuw met het
 * bewezen aanroeppatroon, zolang de bestaande rij "Hold the picked weather"
 * (g_wxHold, standaard aan) aan staat. De rij uit zet het gedrag terug naar het
 * eenmalige v0.6-gedrag. */

#define WORLD_WEATHER_REQUEST_RESET 1u  /* pad action 21: "Natural weather" */
#define WORLD_WEATHER_HOLD_PERIOD 128u  /* scriptticks tussen herhaalde toepassingen (~2 s) */

/* Consumeert g_wxReq, bewaart de gekozen hash en past hem (opnieuw) toe.
 * Geeft nonzero terug als de beller de bevestigingsklank moet spelen
 * (alleen bij expliciete menuverzoeken, zoals in v0.6). */
int world_weather_tick(void);

/* De hash die vastgehouden wordt; 0 = niets vastgehouden. */
uint32_t world_weather_held(void);

#endif
