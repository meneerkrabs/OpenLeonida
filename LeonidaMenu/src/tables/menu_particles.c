#include "particles_menu.h"

static const char* const kParticlesChoices1[] __attribute__((section(".table.kParticlesChoices1"), used)) = {
    "Cash burst", "Flashbang", "Barrel blast", "Blood mist", "Sparks", "Firework", "Feathers", "Water blast", "Cash debris"
};

static const char* const kParticlesChoices2[] __attribute__((section(".table.kParticlesChoices2"), used)) = {
    "Head", "Right hand", "Left hand", "Right foot", "Body"
};

static const char* const kParticlesChoices3[] __attribute__((section(".table.kParticlesChoices3"), used)) = {
    "Off", "Fire", "Lightning", "Smoke", "Sparks", "Flare", "Sparkler", "Bonfire", "Steam", "Snow", "Fireflies", "Butterflies", "Bees", "Embers", "Fountain", "Leaves"
};

static const MenuItem kParticles84[] __attribute__((section(".table.kParticles84"), used)) = {
    /* 0xc8ea0 */ {.type = 4, .label = "One-shot FX", .action = 58, .arg = 1281, .value = &gParticlesOneShotFx, .max = 8, .names = kParticlesChoices1},
    /* 0xc8ee0 */ {.type = 4, .label = "One-shot on", .value = &gParticlesOneShotOn, .max = 4, .names = kParticlesChoices2},
    /* 0xc8f20 */ {.type = 4, .label = "Looped body FX", .value = &gParticlesLoopedBodyFx, .max = 15, .names = kParticlesChoices3},
    /* 0xc8f60 */ {.type = 4, .label = "Car wheel trail", .value = &gParticlesCarWheelTrail, .max = 15, .names = kParticlesChoices3},
    /* 0xc8fa0 */ {.type = 3, .label = "FX scale", .value = &gParticlesFxScale, .flags = 1, .min = 2, .max = 30, .step = 1},
    /* 0xc8fe0 */ {.type = 1, .label = "More particles", .page = 116},
};

static const char* const kParticlesChoices4[] __attribute__((section(".table.kParticlesChoices4"), used)) = {
    "Me", "Last aimed", "My vehicle"
};

static const char* const kParticlesChoices5[] __attribute__((section(".table.kParticlesChoices5"), used)) = {
    "Natural", "Red", "Green", "Blue", "Purple", "Gold", "Rainbow"
};

static const MenuItem kParticles156[] __attribute__((section(".table.kParticles156"), used)) = {
    /* 0xcc550 */ {.type = 4, .label = "One-shot target", .value = &gParticlesOneShotTarget, .max = 2, .names = kParticlesChoices4},
    /* 0xcc590 */ {.type = 2, .label = "Repeat one-shot", .value = &gParticlesRepeatOneShot},
    /* 0xcc5d0 */ {.type = 3, .label = "Repeat every s", .value = &gParticlesRepeatEveryS, .flags = 1, .min = 2, .max = 50, .step = 1},
    /* 0xcc610 */ {.type = 4, .label = "Looped on last aimed", .value = &gParticlesLoopedOnLastAimed, .max = 15, .names = kParticlesChoices3},
    /* 0xcc650 */ {.type = 4, .label = "Looped on my vehicle", .value = &gParticlesLoopedOnMyVehicle, .max = 15, .names = kParticlesChoices3},
    /* 0xcc690 */ {.type = 4, .label = "Loop colour", .value = &gParticlesLoopColour, .max = 6, .names = kParticlesChoices5},
    /* 0xcc6d0 */ {.type = 4, .label = "Place looped FX here", .action = 58, .arg = 1288, .value = &gParticlesPlaceLoopedFxHere, .max = 15, .names = kParticlesChoices3},
    /* 0xcc710 */ {.type = 0, .label = "Remove placed FX", .action = 58, .arg = 1289},
};

const ParticlesPage kParticlesPages[PARTICLES_PAGE_COUNT] __attribute__((section(".table.kParticlesPages"), used)) = {
    {PARTICLES_PAGE_84, sizeof kParticles84 / sizeof kParticles84[0], kParticles84, "Particles Menu"},
    {PARTICLES_PAGE_156, sizeof kParticles156 / sizeof kParticles156[0], kParticles156, "More particles"},
};
