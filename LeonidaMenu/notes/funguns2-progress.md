# funguns2 voortgang
- start: rijen 0..12 van kWeaponFunGuns lezen; basis weapon_funguns.c (niet wijzigen).
- gelezen: 0x1974e, 0x39432-0x3969f, 0x39b40-0x39c89, 0x39fc6-0x3a0f6, 0x3a41d-0x3a4e5, 0x3a522, 0x3a939-0x3aa72, 0x3ab81, 0x3b456-0x3b54d, 0x4952b, 0x96341.
- volgende: weapon_funguns2.c/.h + test_weapon_funguns2.py schrijven, daarna verifier en rest van 0x3a4e5.., 0x3abbf..
- klaar: src/weapon_funguns2.c/.h, tests/test_weapon_funguns2.py (11 tests OK), v06_port.py --verify = 0 mismatches, clang x86_64-freebsd compile schoon.
- ontbreekt: 0x5b322/0x6c24c pool-walker, 0x6af25 lookup, 0x67d8f aim-origin, 0x5ebd4/0x5c6b0 ray, 0x6e906/0x6e954, padblok r12, tick-koppeling; 0x3aba4-pad en 0x3aa72-lus (H_AIM_ROW_B 0x71902f0) niet volledig gelezen.
- geen commit, bestaande bestanden ongewijzigd.
