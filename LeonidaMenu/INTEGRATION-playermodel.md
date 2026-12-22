# Player Model menu ownership

The `kPlayer[5]` table in `src/tables/menu_pages.c` links to
`OL_PM_OPTIONS_PAGE` (136). It is not the source of the model-name command.
The static menu delegates page lookup before indexing the legacy tables:

```c
// items.c
if (playermodel_menu_page(page)) return playermodel_menu_item(page, index, item, label);
// pad.c
if (playermodel_menu_page(page)) return playermodel_menu_count(page);
// gfx_tick.c
if (playermodel_menu_page(page)) return playermodel_menu_title(page);
```

For this module `playermodel_menu_action` validates membership and records
diagnostics; its success alone is not an effect. The static pad checks keyboard
ownership before calling the effects module:

```c
if (!playermodel_effects_action(g_page, item->action, item->arg)) sound_hash(0x45021b6f);
```

[MDSL](../docs/MENU-DSL.md) passes the resolved owner rather than changing
`g_page`. The two 50/2 return commands on pages 65 and 136 require the bound
Model Changer restore callback; the Alien page is not a Player Model page and
bypasses only the diagnostic call, just as on the pad. Neither route restores a
possessed pedestrian. Page 136's 53/1 opens the menu keyboard. Page 137's 52/3
clears the selected in-memory slot, not the saved outfit file.
