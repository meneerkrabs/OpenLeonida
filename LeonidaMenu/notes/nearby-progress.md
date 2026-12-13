# nearby_more progress
- src/nearby_more.c/.h + tests/test_nearby_more.py (11 tests OK); v06_port.py --verify nearby_more.h: 0 mismatches.
- Done: Funny car map 0x1024bc -> 0xfb260 (12 hashes+names), state machine 0x43dc2..0x44f8a, height reattach (0x9ed27 seq).
- Done: strip gate/ring/step compare (0x24d8, 0x61e3b, 0x2676); aircraft Z request; style prep/apply lanes.
- Missing: prop-creation queue consumer (FUN_001649b1 -> 0x1fd8210) + reply-ring scan 0x146640; outfit removal 0x5f39c + collector 0x60300;
  spawn Z lane in port spawn path; style token pool builder 0x63de9 + 0xa9cb50. Rows stay blocked in tables.
