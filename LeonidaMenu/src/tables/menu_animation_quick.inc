/* Read-only label data from Leonida v0.6 p70's embedded Quick table.
 * Retain order within each v0.6 group; omit all dictionary keys and actions.
 * See parity/v06/ANIMATIONS.md for the source audit. */
const MenuItem kAnimationQuick[6] = {
    { .type = 6, .label = "Quick presets (view only)" },
    {1, 54, 0, 0, 0, "Dances", 0, 0, 0, 0, 0, 0, 0},
    {1, 55, 0, 0, 0, "Strip club", 0, 0, 0, 0, 0, 0, 0},
    {1, 56, 0, 0, 0, "Sexy", 0, 0, 0, 0, 0, 0, 0},
    {1, 57, 0, 0, 0, "Gestures", 0, 0, 0, 0, 0, 0, 0},
    {1, 58, 0, 0, 0, "Fun", 0, 0, 0, 0, 0, 0, 0},
};

const MenuItem kQuickDances[16] = {
    { .type = MENU_ITEM_BROWSE, .label = "Techno (male)" },
    { .type = MENU_ITEM_BROWSE, .label = "Hip hop (male)" },
    { .type = MENU_ITEM_BROWSE, .label = "Techno (female)" },
    { .type = MENU_ITEM_BROWSE, .label = "Techno max (male)" },
    { .type = MENU_ITEM_BROWSE, .label = "Techno max (female)" },
    { .type = MENU_ITEM_BROWSE, .label = "Hip hop (female)" },
    { .type = MENU_ITEM_BROWSE, .label = "Hip hop chill (male)" },
    { .type = MENU_ITEM_BROWSE, .label = "Hip hop cringe" },
    { .type = MENU_ITEM_BROWSE, .label = "Latin (female)" },
    { .type = MENU_ITEM_BROWSE, .label = "Latin (male)" },
    { .type = MENU_ITEM_BROWSE, .label = "Rock (male)" },
    { .type = MENU_ITEM_BROWSE, .label = "Rock (female)" },
    { .type = MENU_ITEM_BROWSE, .label = "Rock max (male)" },
    { .type = MENU_ITEM_BROWSE, .label = "Rock + drink" },
    { .type = MENU_ITEM_BROWSE, .label = "Drunk dance" },
    { .type = MENU_ITEM_BROWSE, .label = "Railing techno" },
};

const MenuItem kQuickStripClub[12] = {
    { .type = MENU_ITEM_BROWSE, .label = "Pole dance (front)" },
    { .type = MENU_ITEM_BROWSE, .label = "Pole dance (back)" },
    { .type = MENU_ITEM_BROWSE, .label = "Pole look (loop)" },
    { .type = MENU_ITEM_BROWSE, .label = "Pole idle (low)" },
    { .type = MENU_ITEM_BROWSE, .label = "Pole idle (med)" },
    { .type = MENU_ITEM_BROWSE, .label = "Pole enter" },
    { .type = MENU_ITEM_BROWSE, .label = "Stripper idle 1" },
    { .type = MENU_ITEM_BROWSE, .label = "Stripper idle 2" },
    { .type = MENU_ITEM_BROWSE, .label = "Stripper walk" },
    { .type = MENU_ITEM_BROWSE, .label = "Club dance (Jason)" },
    { .type = MENU_ITEM_BROWSE, .label = "Club head bob (Jason)" },
    { .type = MENU_ITEM_BROWSE, .label = "Club paired (Jason)" },
};

const MenuItem kQuickSexy[16] = {
    { .type = MENU_ITEM_BROWSE, .label = "Twerk" },
    { .type = MENU_ITEM_BROWSE, .label = "Twerk 2" },
    { .type = MENU_ITEM_BROWSE, .label = "Twerk (stage)" },
    { .type = MENU_ITEM_BROWSE, .label = "Twerk (booth)" },
    { .type = MENU_ITEM_BROWSE, .label = "Twerk (railing)" },
    { .type = MENU_ITEM_BROWSE, .label = "Sexy hip hop" },
    { .type = MENU_ITEM_BROWSE, .label = "Sexy hip hop max" },
    { .type = MENU_ITEM_BROWSE, .label = "Sexy latin" },
    { .type = MENU_ITEM_BROWSE, .label = "Sexy latin, hands up" },
    { .type = MENU_ITEM_BROWSE, .label = "Sexy rock max" },
    { .type = MENU_ITEM_BROWSE, .label = "Sexy techno max" },
    { .type = MENU_ITEM_BROWSE, .label = "Sexy techno" },
    { .type = MENU_ITEM_BROWSE, .label = "Dancer waiting A" },
    { .type = MENU_ITEM_BROWSE, .label = "Dancer waiting B" },
    { .type = MENU_ITEM_BROWSE, .label = "Dancer waiting C" },
    { .type = MENU_ITEM_BROWSE, .label = "Sexy (railing)" },
};

const MenuItem kQuickGestures[9] = {
    { .type = MENU_ITEM_BROWSE, .label = "Cheer" },
    { .type = MENU_ITEM_BROWSE, .label = "Talk (male)" },
    { .type = MENU_ITEM_BROWSE, .label = "Talk (female)" },
    { .type = MENU_ITEM_BROWSE, .label = "Angry (male)" },
    { .type = MENU_ITEM_BROWSE, .label = "Angry (female)" },
    { .type = MENU_ITEM_BROWSE, .label = "Annoyed" },
    { .type = MENU_ITEM_BROWSE, .label = "Shocked" },
    { .type = MENU_ITEM_BROWSE, .label = "Karen shouting" },
    { .type = MENU_ITEM_BROWSE, .label = "Cheer (female)" },
};

const MenuItem kQuickFun[14] = {
    { .type = MENU_ITEM_BROWSE, .label = "Push-ups" },
    { .type = MENU_ITEM_BROWSE, .label = "Sit-ups" },
    { .type = MENU_ITEM_BROWSE, .label = "Yoga" },
    { .type = MENU_ITEM_BROWSE, .label = "Meditate" },
    { .type = MENU_ITEM_BROWSE, .label = "Selfie" },
    { .type = MENU_ITEM_BROWSE, .label = "Drunk (vomit)" },
    { .type = MENU_ITEM_BROWSE, .label = "Smoke (railing)" },
    { .type = MENU_ITEM_BROWSE, .label = "Drunk smoke (railing)" },
    { .type = MENU_ITEM_BROWSE, .label = "Sunbathe" },
    { .type = MENU_ITEM_BROWSE, .label = "Cower" },
    { .type = MENU_ITEM_BROWSE, .label = "Music, upbeat" },
    { .type = MENU_ITEM_BROWSE, .label = "Sleep (Jason)" },
    { .type = MENU_ITEM_BROWSE, .label = "Sleep (Lucia)" },
    { .type = MENU_ITEM_BROWSE, .label = "Selfie (kneel)" },
};
