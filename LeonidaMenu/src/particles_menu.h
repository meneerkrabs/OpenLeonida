#ifndef OL_PARTICLES_MENU_H
#define OL_PARTICLES_MENU_H
#include "types.h"
#include <stdbool.h>

enum { PARTICLES_PAGE_84 = 115, PARTICLES_PAGE_156 = 116, PARTICLES_PAGE_COUNT = 2 };
typedef struct ParticlesPage {
    int32_t page, count;
    const MenuItem* items;
    const char* title;
} ParticlesPage;
extern const ParticlesPage kParticlesPages[PARTICLES_PAGE_COUNT];
extern int32_t gParticlesOneShotFx;
extern int32_t gParticlesOneShotOn;
extern int32_t gParticlesLoopedBodyFx;
extern int32_t gParticlesCarWheelTrail;
extern int32_t gParticlesFxScale;
extern int32_t gParticlesOneShotTarget;
extern int32_t gParticlesRepeatOneShot;
extern int32_t gParticlesRepeatEveryS;
extern int32_t gParticlesLoopedOnLastAimed;
extern int32_t gParticlesLoopedOnMyVehicle;
extern int32_t gParticlesLoopColour;
extern int32_t gParticlesPlaceLoopedFxHere;

int particles_menu_page(int32_t page);
int32_t particles_menu_count(int32_t page);
int particles_menu_item(int32_t page, int32_t row, MenuItem* item, char* label);
const char* particles_menu_title(int32_t page);
bool particles_menu_action(int32_t page, uint8_t action, int32_t arg);
void particles_menu_tick(void);
int particles_effects_action(int32_t page, uint8_t action, int32_t arg);
void particles_effects_tick(void);
#endif
