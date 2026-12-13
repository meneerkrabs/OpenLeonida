#ifndef LEONIDA_WALK_TASK_H
#define LEONIDA_WALK_TASK_H
/* Native walk-to task (TASK_GO_TO_COORD_ANY_MEANS). Returns 1 when the task was issued for the player ped.
 * The game gives no acknowledgement, so the caller has to verify movement by reading the ped position. */
int walk_to(float x, float y, float z, float speed);
#endif
