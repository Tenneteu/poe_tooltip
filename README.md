# Tooltip

A POEFixer plugin for Path of Exile 2 that hides the overlays of all plugins where the game shows a tooltip, so that you can read it. Prices, badges and the radar beside the tooltip stay visible. It also marks the tiers of an item's modifiers and shows the item level and the damage per second of weapons.

![Simulated demo: prices and radar lines cover an item's tooltip, then the plugin hides them behind it only. Good modifiers get T1 and T2 marks and the item level and a weapon's physical and elemental damage per second stand beside its first lines, the settings show a checkbox for each tier and one for all, and the radar disappears behind the Runeshape Combinations panel and a skill gem's tooltip while the prices on the rows stay](docs/tooltip.gif)

## Install

In POEFixer choose **Add from GitHub** and enter `https://github.com/Tenneteu/poe_tooltip`, then enable the plugin. Or unzip `poe_tooltip.zip` from the [latest release](https://github.com/Tenneteu/poe_tooltip/releases/latest) into the POEFixer folder. POEFixer 438 or later is recommended.

## Where overlays are hidden

- **Tooltips of the game:** items, skill gems, passives, buffs and buttons. Before POEFixer 438 only items, while a bag, stash or shop is open.
- **Maps on the Atlas:** the box with the map's details.
- **The Well of Souls,** while it offers modifiers to choose from.
- **Runeshape Combinations:** the radar is hidden behind the panel. The prices and marks that Ninja Pricer and Expedition Planner put on its rows stay.
- **The castle list and other large panels:** the radar and the Atlas overlay are hidden behind panels at the left or right edge of the screen and large windows in the middle, such as Reserve Troops and the Currency Exchange.
- **Every window on the Atlas,** whatever its size and place, such as Bookmarks or Doryani's Science.
- **The interface that always lies on the Atlas:** the title with the act buttons, the button columns at both sides, the globes, flasks and skills, and the army. The cut follows their shape, so the Atlas overlay stays right up to the globes.

The tables of the Atlas overlay, such as Rumours, stay on top of all this.

Behind these panels and windows, prices and the windows of other plugins stay. Bags, stashes and shops are left out, because other plugins mark items there. Only in stash tabs that scroll, such as Gems, the prices of items scrolled out of view are hidden.

This works for the drawing of every plugin, and for the map names and lines of POEFixer's own Atlas overlay. The other plugins need no changes. While the POEFixer menu is open, nothing is hidden.

## Tiers of modifiers

Magic and rare items show the tier beside each modifier on the normal tooltip, without holding Alt: **T1** in gold, **T2** in green, weaker ones in grey. At first only T1 and T2 are shown.

- `T1+T4` means that the game added two modifiers up in one line.
- Implicit modifiers, modifiers with only one tier, and waystones get no mark.
- The game must be in English. The tiers come from the tables that POEFixer installs.

## Item level

Items that can have modifiers show their level beside the item type below the name, for example **iLvl 82**, without holding Alt. This also works on normal, unique and unidentified items, and in every language of the game. Waystones are left out. When the game shows the item level itself, the mark is hidden (English only).

## Damage per second of weapons

Weapons show **pDPS** (physical) and **eDPS** (fire, cold and lightning together) beside their damage lines. A dagger with 27-82 physical and 28-42 cold damage at 1.80 attacks per second has pDPS 98.1 and eDPS 63.0.

- The values come from the tooltip itself, so quality, runes and modifiers are in them, as the weapon is now.
- Chaos damage and critical hits are not counted.
- The game must be in English.

## Settings

| Setting | At first | What it does |
| --- | --- | --- |
| Hide overlays behind tooltips and game windows | on | The places listed above |
| Show the tiers of modifiers | on | With a checkbox for each of T1 to T9, for T10 and weaker, and for all tiers |
| Show the item level | on | Beside the item type |
| Show the damage per second of weapons | on | pDPS and eDPS beside the damage lines |
| Show a blue frame around the tooltip | off | Shows which area is kept clear |
| Write a dump file | off | For finding errors, see below |

## Dump files

If something is not hidden, the plugin can list the interface elements on screen in a file in its `dumps` folder. Dump files can contain chat text. They stay on your PC and are never sent anywhere.

## Changes, build and licence

What changed in each version is in [CHANGELOG.md](CHANGELOG.md). Build with `build.ps1` (MSVC x64). GPL-3.0, see [LICENSE](LICENSE).
