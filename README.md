# Tooltip

A POEFixer plugin for Path of Exile 2 that hides the overlays of all plugins where the game shows the tooltip of an item or of a map on the Atlas, so that you can read it. Prices, badges and buttons beside the tooltip stay visible.

- Works for all tooltips of the game: items, skill gems, passives, buttons. This needs POEFixer 438 or later. With an older version only the tooltips of items are covered, while a bag, stash or shop is open.
- Works for maps on the Atlas.
- Keeps the Well of Souls window clear as well, while it offers modifiers to choose from (new in 0.5.0, not yet tested in the game).
- Hides the radar and other overlays behind the Runeshape Combinations panel, and keeps the prices and weights that Ninja Pricer shows on its rows. New in 0.6.0, not yet tested in the game.
- Works for the drawing of every plugin, and for the map names and lines of POEFixer's own Atlas overlay. The other plugins need no changes.
- Marks the tiers of modifiers on the normal tooltip of magic and rare items, without holding Alt: **T1** in gold, **T2** in green, weaker ones in grey. You choose in the settings which tiers are shown, or all of them. At first it is T1 and T2. `T1+T4` means that the game added two modifiers up in one line. Needs the game in English. Waystones and modifiers with only one tier get no mark. The tiers come from the tables that POEFixer installs.
- Can show a blue frame around the tooltip. This is off until you choose it in the settings.
- Pauses while the POEFixer menu is open.

To install, add `https://github.com/Tenneteu/poe_tooltip` as a source in POEFixer, or unzip `poe_tooltip.zip` from the release into the POEFixer folder. Then enable the plugin.

## Diagnostics

Off by default. The settings can write dump files of the interface elements into the plugin's `dumps` folder. Dump files can contain chat text. They stay on your PC and are never sent anywhere.

With a POEFixer older than 438 the plugin itself reads where the hovered item keeps its tooltip. A game patch can move that place.

Build with `build.ps1` (MSVC x64). GPL-3.0, see `LICENSE`.
