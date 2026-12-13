# abilities/veh progress
- start: 6 rijen; plan: eerst lezen
- decomp in ~/.hermes/cache/scratch/dec/all/functions (unzip parity/v06/rea zip). Ghidra addr = menu .text + 0x100000.
- chauffeur: 0x15cca6 (waypoint reader, buildable), 0x19b396 (ground z: 0x15e9d9 -> native 0x6d739e0), 0x15d11c uses menu-.data request 0x233b80 + game fn 0x57a8970; async machine in 0x13e60e (DAT_00282e00 states)
- Ghost tint 0x9b9ca: native 0x6b4f140(+0x400000=0x6f4f140) 5 slots {id,r,g,b floats/255,0}; gate id>0 && word 0x184274>0; rainbow idx6 via 0x9bb39
- WARNING: bound awk ranges with exit; huge outputs. Superman pose fn = 0x9a193 (decomp 0x19a193.c). Hulk melee gates: words 0x158920/0x158924 (set by unported hit hook), consumers 0x3a439/0x3b4bb
- FINDING: 0x19bc68 does NOT call 0x15d11c; it queues a pending vehicle (state DAT_00282e00) -> tick 0x13e60e@3763 (state1: game fn 0x71dd370(req 0x2848f0,out 0x2849a0,status 0x284a00); state2: pool 0xdc27180 scan -> 0x15ce1b handle). 0x15d11c = request block 0x133b80 for ped create 0x57a8970 (used by crew peds 0x13e60e@3909).
- Ghost tint: native 0x6b4f140 (+0x400000 = 0x6f4f140), 5 slots {idx,r,g,b,0}; 0x165cc8 = vehicle valid (type byte+0x30==2, ptr +0x38, fn 0x422430(obj+0x9c))
- Hulk punch: post-hit impulse @3b4bb..3b5e2 (4 ticks, force 0x6c56f), explosion 0x16e954 (lr_swap_begin); hit source @3b31f..3b4a2
- NOTE: awk with exit on missing label dumps 1MB: use sed -n LINE ranges. Plan: abilities_more (tint 0x6f4f140 {id,r,g,b,0}, vehicle_valid, superman pose 0x9a193, punch consumers 3b4bb), bodyguard_veh (waypoint, ground z 0x71739e0, heading, ped create block 0x15d11c, vehicle queue 0x19bc68 + 0x71dd370 machine). clone row stays inert.
