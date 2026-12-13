/* Bodyguard Menu glue: page registry, row accessor, action queue and page titles.
 *
 * The rows themselves are static tables in tables/menu_bodyguard.c; this file only maps this port's page ids to
 * them and owns the state behind the toggles and sliders. Actions are v0.6 numbers (50/53/58/74) that need the
 * game side (ped spawn, tasks, weapons, convoy). Nothing of that is verifiable from the v0.6 dump, so an action
 * only records the request in g_bodyguard; a game-side handler can pick up pending_action/pending_arg and clear
 * them when the effect exists. The convoy page's status row reports exactly that queue. */
#include "bodyguard_menu.h"
#include "tables.h"

/* Defaults: a single guard, a 10 m animation radius, a 50 m chase limit and 2 m spacing. */
BodyguardState g_bodyguard = {
    .radius = 10,
    .max_chase = 50,
    .count = 1,
    .spacing = 2,
    .attacker_count = 3,
    .face_clip = 1, /* v0.6 default; Face clip # is 1..35 */
};

typedef struct BodyguardPage {
	int page;
	const char* title;
	const MenuItem* items;
	int count;
} BodyguardPage;

static const BodyguardPage kBodyguardPages[] = {
    {BODYGUARD_MENU_PAGE, BODYGUARD_MENU_TITLE, kBodyguard,
     (int)(sizeof kBodyguard / sizeof kBodyguard[0])},
    {BODYGUARD_ANIMATIONS_PAGE, BODYGUARD_ANIMATIONS_TITLE, kBodyguardAnimations,
     (int)(sizeof kBodyguardAnimations / sizeof kBodyguardAnimations[0])},
    {BODYGUARD_FACE_PAGE, BODYGUARD_FACE_TITLE, kBodyguardFace,
     (int)(sizeof kBodyguardFace / sizeof kBodyguardFace[0])},
    {BODYGUARD_CONVOY_PAGE, BODYGUARD_CONVOY_TITLE, kBodyguardConvoy,
     (int)(sizeof kBodyguardConvoy / sizeof kBodyguardConvoy[0])},
    {BODYGUARD_ATTACKERS_PAGE, BODYGUARD_ATTACKERS_TITLE, kBodyguardAttackers,
     (int)(sizeof kBodyguardAttackers / sizeof kBodyguardAttackers[0])},
    {BODYGUARD_OTHER_PEDS_PAGE, BODYGUARD_OTHER_PEDS_TITLE, kBodyguardOtherPeds,
     (int)(sizeof kBodyguardOtherPeds / sizeof kBodyguardOtherPeds[0])},
    {BODYGUARD_PLAYER_ACTIONS_PAGE, BODYGUARD_PLAYER_ACTIONS_TITLE, kBodyguardPlayerActions,
     (int)(sizeof kBodyguardPlayerActions / sizeof kBodyguardPlayerActions[0])},
};

static const BodyguardPage* find(int page)
{
	for (unsigned i = 0; i < sizeof kBodyguardPages / sizeof kBodyguardPages[0]; ++i)
		if (kBodyguardPages[i].page == page) return &kBodyguardPages[i];
	return 0;
}

static char* append(char* out, const char* text)
{
	while (*text) *out++ = *text++;
	*out = 0;
	return out;
}

static char* decimal(char* out, int32_t value)
{
	char digits[12];
	unsigned n = 0;
	uint32_t magnitude = value < 0 ? 0u - (uint32_t)value : (uint32_t)value;
	do { digits[n++] = (char)('0' + magnitude % 10u); magnitude /= 10u; } while (magnitude);
	if (value < 0) *out++ = '-';
	while (n) *out++ = digits[--n];
	*out = 0;
	return out;
}

int bodyguard_menu_is_page(int page)
{
	return find(page) != 0;
}

int bodyguard_menu_count(int page)
{
	const BodyguardPage* p = find(page);
	return p ? p->count : 0;
}

/* The convoy status row is the one v0.6 row without a label value: it reports what the menu queued, so the
 * player can see the request the game side has not consumed yet. */
static const char* convoy_status(char* label)
{
	if (!g_bodyguard.pending_action) return "idle";
	char* out = append(label, "request ");
	out = decimal(out, g_bodyguard.pending_action);
	out = append(out, "/");
	out = decimal(out, g_bodyguard.pending_arg);
	append(out, " queued");
	return label;
}

int bodyguard_menu_item(int page, int index, MenuItem* item, char* label)
{
	const BodyguardPage* p = find(page);
	if (!p || index < 0 || index >= p->count) return 0;
	*item = p->items[index];
	if (page == BODYGUARD_CONVOY_PAGE && index == 1) {
		/* Row 1 is the v0.6 type-5 "Convoy" status row. */
		item->type = 5;
		item->text = convoy_status(label);
	}
	return 1;
}

void bodyguard_menu_action(unsigned action, int32_t arg)
{
	if (action != BODYGUARD_ACTION_PEDS && action != BODYGUARD_ACTION_ANIM &&
	    action != BODYGUARD_ACTION_EXTRA && action != BODYGUARD_ACTION_CONVOY)
		return;
	g_bodyguard.pending_action = (int32_t)action;
	g_bodyguard.pending_arg = arg;
	++g_bodyguard.requests;
}

const char* bodyguard_menu_page_title(int page)
{
	const BodyguardPage* p = find(page);
	return p ? p->title : 0;
}
