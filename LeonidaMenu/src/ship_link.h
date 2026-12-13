#ifndef LEONIDA_SHIP_LINK_H
#define LEONIDA_SHIP_LINK_H
/* Testhaak voor de scheepsbesturing: één object aan één voertuig hangen.
 * Aanvraag via het bestaande kanaal:
 *   u32 magic, u32 op (1 = hangen), i32 result, u32 pad,
 *   u64 child0, u64 child1, u64 parent0, u64 parent1.
 * De tick wist magic. Resultaat 1 betekent aanroep verstuurd, niet gekoppeld;
 * -1 betekent ongeldig entiteitspaar en -2 betekent onbekende operatie. */
/* Queue from the menu; vehicle and object resolution occur on the script tick. */
void ship_link_queue_current(void);
void ship_link_tick(void);
#endif
