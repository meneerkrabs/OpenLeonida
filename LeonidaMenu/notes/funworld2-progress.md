# fun_extra2 (kFunWorld x4, kFunInsanity x2, kFunAlien x1)

Files: src/fun_extra2.c/.h, tests/test_fun_extra2.py (16 tests, host stub + ELF pins), verifier 0 mismatches.
Built (game side, not wired): No gravity table + scans (0x130dca.c:1366-1477), Black hole init/aim/eligibility/force/ring/frame
(0x13831f.c:879-1010), Pinball hit -> lr_swap_begin, Blood & gore roster/producer/expiry, Fly UFO teardown FUN_00164827.
Open: gravity random-force loop 1478-1535; black-hole cache refill 1030-1130; pinball hit-source state machine
0x13831f.c:1240-1350; Fly UFO spawn/flight state machine 0x5900..0x6abc (inert, fx2_ufo_blocker). No console run done.
