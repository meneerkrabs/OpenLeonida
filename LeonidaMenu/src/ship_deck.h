#ifndef LEONIDA_SHIP_DECK_H
#define LEONIDA_SHIP_DECK_H
/* Bestuurbaar draagplatform voor de cruiseschipmod. Het dek is de groep objecten die wij zelf hebben
 * neergezet (de Spooner-roster, waar de kaartlader ook in adopteert); elk blok schuift met dezelfde
 * delta via native 0x6f69ae0 en de speler die erop staat krijgt die delta via tp_finish, dezelfde
 * route als de werkende teleport. Sturen: dpad omhoog +2 m/s, omlaag -1 m/s, links/rechts het roer.
 * Aanvraag via scratch offset 0x300: u32 magic "DEK1", u32 op (1 start, 2 stop, 3 eenmalige delta),
 * i32 result, u32 pad, f32 x, y, z, dx, dy, u64 handle[2] (niet gebruikt). */
void ship_deck_tick(void);
/* Flatdeck-stuurstoel: status van de laatste aanvraag (g_flatdeckHelm 1 = verzoek, 0 = uit). */
enum { FLATDECK_OFF = 0, FLATDECK_ON = 1, FLATDECK_EXITED = -1, FLATDECK_NOT_DRIVER = -2, FLATDECK_WRONG_MODEL = -3,
       FLATDECK_NOT_VEHICLE = -4, FLATDECK_CONFLICT = -5, FLATDECK_INVALID = -6, FLATDECK_BLOCKED_HEADING = -7 };
int ship_deck_flatdeck_status(void);
#endif
