# Weapon menu ownership

The static root in `src/tables/menu_pages.c` links to the module, not to an
MDSL page:

```c
{1, WEAPON_MENU_PAGE, 0, 0, 0, "Weapon Menu", 0, 0, 0, 0, 0, 0, 0},
```

The six pages share the title and count switch arms in `gfx_tick.c` and
`pad.c`. For the root alone, the equivalent hooks are:

```c
case WEAPON_MENU_PAGE: return weapon_menu_title(page);
case WEAPON_MENU_PAGE: return weapon_menu_count(page);
```

`items.c` delegates the row lookup and the static pad posts a request:

```c
if (page >= WEAPON_MENU_PAGE && page <= WEAPON_GUNMODES_PAGE)
    return weapon_menu_item(page, index, item, label);
weapon_menu_action(item->action, item->arg);
```

In [MDSL](../docs/MENU-DSL.md), `Max ammo` and `Refill clip` (41/1 and 41/2)
are consumed by `weapon_effects_tick`; `Type weapon name` (53/2) is handled by
`weapon_give_tick`. `weapon_menu_try_action` reserves the idle request word for
these three commands only. Neither the name nor a weapon ID is supplied by the
file. The three browse rows without destinations and the owned-weapon and
loadout requests without consumers are not runnable MDSL commands.

The v0.6 row `Give all weapons` (41/3) is retired: upstream v0.7.1 removed it
after reports of stalled story progress. The module records nothing for 41/3 and
`weapon_loadout_tick` drains a stale value with a refusal. `Give as pickup` is a
different, unported action.
