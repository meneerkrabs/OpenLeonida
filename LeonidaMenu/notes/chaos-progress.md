# Chaos & zombies (Fun page 61) progress

Module: src/chaos_more.c/.h, test tests/test_chaos_more.py (19 tests), verifier `tools/v06_port.py --verify src/chaos_more.c` = 0 mismatches.
Not wired in: hooks.c / pad.c / tables untouched. Wiring needed: call chaos_more_tick() next to fun_ped_effects_tick();
route action 45 arg 2 on page 61 through chaos_more_action() (pad.c).

| row | state |
|-----|-------|
| Chaos mode / Chaos every (s) | ported (scheduler, 11-row event table, weather branch); notification text left out |
| Ped chaos | ported (Riot/Aggressive/Purge, restore on mode change); first ped of Riot has no combat target |
| Lightning strike (aim) | ported (camera ray, 10 m min, flash + owned explosion 33) |
| Massacre | ported; weather save/restore tested only on the failure path, blast paths untested |
| Waypoint blasts | ported + tested |
| Lightning storm | already in fun_storm.c |
| Arm nearby peds | missing: weapon grant (FUN_00160e3a, game 0x1edc2b0 with 9 args + scratch buffers) |
| Zombie mode / Zombies | missing: ped create machine 0x1d07e80 + 0x2ec0430, owned list 0x2545f8, sweep FUN_0016c370 |
