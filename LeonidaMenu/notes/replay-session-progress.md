# Mission Replay + Session options: tweede laag (replay_more / session_more)

Bronnen: v0.6-menu-ELF. Nieuw: src/replay_more.c/.h, src/session_more.c/.h, tests/test_replay_more.py, tests/test_session_more.py.
Verifier: `python3 tools/v06_port.py --elf <elf> --verify LeonidaMenu/src/{replay_more,session_more}.h` -> 0 mismatches.

## Mission Replay (8 rijen)
- Wachtrij + toestandsmachine 0x118e30 (0 idle, 1 run, 2 markerwacht, 3 klaarwacht, 4 undo): rm_step_run/marker/done/undo.
- Beslissingen: start 0x3b6f..0x3c97, restore 0x3bac..0x3bfd, reload 0x3b4c, personagepoort 0x6428..0x14c49, tijdvenster 0x14b4d.
- Opzoekingen: sleutelhash 0x6330c, vlagtabel 0x632e4, save-tabel 0x62fda, save-scan 0x62e10, partnertabel 0xf9df0 (45 paren), verhaalobject 0x63412, klaar-predicaat 0x63114.
- Open: R-OBJ (4 van 5 backup-objecttypen), R-STORYW (kind 3 schrijft byte +0x12), R-SAVE (backup/restore schrijven), R-UI.
Geen console of spel gebruikt; alles host-getest met synthetische geheugenbeelden.

## Session options (8 rijen)
- Sync-area-poort 0x7ef02, syncvlaggen 0x7f972, populatiestraal 0x7f177..0x7f45b, vriendelijk-vuur-consumenten 0x7a9f4/0x8a64a/0x8d896, engine-adoptie 0x3c464.
- Open: S-LINK, S-CH45, S-GHOST; alle rijen blijven inert.
