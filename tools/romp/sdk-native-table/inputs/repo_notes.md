# Repo excerpts (verbatim, with path:line)

~/projects/openleonida-mcp/COORDINATION.md:79: ## load_map: wat er nog ontbreekt (bijgewerkt)
~/projects/openleonida-mcp/COORDINATION.md:80: 
~/projects/openleonida-mcp/COORDINATION.md:81: `CREATE_OBJECT` én `SET_ENTITY_COORDS` staan **niet** in `tools/game/native_handlers.tsv`, en de native-hashes in deze build zijn **geen joaat van de naam** (`joaat("REQUEST_MODEL")` = `0xfff1b500`, DB zegt `0x9DB903CF05D701C5`), dus opzoeken op naam/hash kan niet. De v0.6-spoontick (`0x164d83`) roept alleen natives aan die wél in de DB staan (`REQUEST_MODEL`, `HAS_MODEL_LOADED`-achtige, setters `0x6f62a10`/`0x6f5ca20`/`0x6f641e0`/`0x701cdb0`, `SET_ENTITY_VELOCITY`); de creatie zelf zit niet als losse native in dat pad.
~/projects/openleonida-mcp/COORDINATION.md:82: Volgende stap: met `native_call` + `DOES_OBJECT_OF_TYPE_EXIST_AT_COORDS` als orakel kandidaten uit de buurt van `CREATE_PED` (0x703a540) één voor één testen, met herstart via de bewaker als een kandidaat het spel laat vallen.
~/projects/openleonida-mcp/COORDINATION.md:83: 

~/projects/openleonida-mcp/HARDWARE-GOAL.md:19: 
~/projects/openleonida-mcp/HARDWARE-GOAL.md:20: Creator-jacht stand 2026-12-07 22:10: `CREATE_OBJECT` en `SET_ENTITY_COORDS` staan niet in `tools/game/native_handlers.tsv`; native-hashes zijn geen joaat van de naam (`joaat("REQUEST_MODEL")`=`0xfff1b500`, DB=`0x9DB903CF05D701C5`). De v0.6-spoontick (`0x164d83`) gebruikt alleen natives die wél in de DB staan en geen daarvan is een creator. Vier kandidaten rond `CREATE_PED` (`0x703a400`, `0x703a630`, `0x703a690`, `0x703a750`) met de GTA V-objectvorm (model + x,y,z + 3 vlaggen) gaven lane0=0 en geen object volgens het orakel. Dus: creator nog niet gevonden; volgende routes zijn een raw game-functie-aanroep plus geheugen schrijven (zoals `veh_spawn_tick` met `GAME_VEHICLE_CREATE_REQUEST 0x71dd370`), of een bredere systematische sweep met het orakel.
~/projects/openleonida-mcp/HARDWARE-GOAL.md:21: 

## joaat() from ~/projects/openleonida-mcp/tools/v06_quick_anims.py:40-51
```python
def joaat(text):
    """Jenkins one-at-a-time over the ASCII-lowercased name: v0.6 menu vaddr 0x669bf + finaliser at 0x2197a."""
    h = 0
    for c in text.encode('latin1'):
        if 0x41 <= c <= 0x5A:
            c += 0x20
        h = (h + c) & 0xFFFFFFFF
        h = (h + (h << 10)) & 0xFFFFFFFF
        h ^= h >> 6
    h = (h + (h << 3)) & 0xFFFFFFFF
    h ^= h >> 11
    return (h + (h << 15)) & 0xFFFFFFFF
```

## Test vectors in the repo (verbatim lines)
~/projects/openleonida-mcp/LeonidaMenu/tests/test_bodyguard_more.py:200:         self.assertEqual(self.one('joaat'), ['373cefea', '1715cbb7'])
~/projects/openleonida-mcp/LeonidaMenu/tests/test_bodyguard_more.py:272:         h = 0x1715cbb7  # joaat("dict") finalized
~/projects/openleonida-mcp/LeonidaMenu/notes/noclothing.md:35:    0x94821659 (`joaat("CPed")`) decides whether it is a ped.

## Result of the repo joaat() on a few strings (computed by orchestrator): {"dict": "0x1715cbb7", "Dict": "0x1715cbb7", "cped": "0x94821659", "CPed": "0x94821659", "REQUEST_MODEL": "0xfff1b500", "PLAYER_PED_ID": "0xfa92e226"}
