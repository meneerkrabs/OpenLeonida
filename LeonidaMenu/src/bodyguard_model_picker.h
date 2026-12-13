#ifndef BODYGUARD_MODEL_PICKER_H
#define BODYGUARD_MODEL_PICKER_H
/* Bodyguard "Pick model": de Model Changer-lijst als subpagina's.
 *
 * v0.6 p17 is een dynamische pagina: de rijen komen uit de categorietabel kModelCats (17 rijen,
 * elk met een naam-offset in kModelText, een eerste kModels-index en een aantal) en uit het
 * modelregister kModels (1664 rijen, elk met een naam-hash en een tekst-offset). Beide tabellen
 * zijn al uit de v0.6-image geport (tables/decoded.c) en tellen samen op tot 1664 modellen, dus
 * er is geen nieuwe data nodig: alleen de twee pagina's die ze tonen.
 *
 * De pagina's staan op 73 en 74 omdat 66..72 door het Bodyguard Menu zelf gebruikt worden.
 *
 *   73  Pick model: 17 categorieen, elk met het aantal modellen erachter
 *   74  de modellen van de gekozen categorie; een rij kiezen zet g_bodyguardModel
 *
 * De keuze-landing gaat via BODYGUARD_ACTION_EXTRA met een argument boven BMP_ARG_BASE, zodat de
 * bestaande wachtrij van bodyguard_effects.c hem afhandelt en er geen tweede actiekanaal bij komt.
 */
#include <stdint.h>
#include "types.h"

#define BMP_CATS_PAGE 220 /* 66..72 = Bodyguard Menu, 73..78 = Spooner; 220/221 zijn vrij */
#define BMP_MODELS_PAGE 221
#define BMP_CATS_TITLE "Pick model"
#define BMP_MODELS_TITLE "Model"
#define BMP_ARG_BASE 9000 /* arg = BMP_ARG_BASE + kModels-index */

int bodyguard_model_picker_page(int page);                            /* 1 voor 73 en 74 */
int bodyguard_model_picker_count(int page);                           /* 17, of het aantal modellen in de categorie */
int bodyguard_model_picker_item(int page, int index, MenuItem* item, char* label);
void bodyguard_model_picker_select(int cat);                          /* pad_enter: gekozen categorie */
int bodyguard_model_picker_cat(void);
const char* bodyguard_model_picker_title(int page);

#endif
