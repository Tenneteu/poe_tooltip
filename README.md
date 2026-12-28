# Tooltip

A POEFixer plugin for Path of Exile 2 that hides the overlays of all plugins where the game shows an item tooltip, so that you can read it. Prices, badges and buttons beside the tooltip stay visible.

- Works for items in the bag, the stash and shops, while one of them is open.
- Works for the drawing of every plugin. The other plugins need no changes.
- Pauses while the POEFixer menu is open.

To install, add `https://github.com/Tenneteu/poe_tooltip` as a source in POEFixer, or unzip `poe_tooltip.zip` from the release into the POEFixer folder. Then enable the plugin.

## Diagnostics

Both are off by default. The settings can draw a frame around the tooltip that was found, and write dump files of the interface elements into the plugin's `dumps` folder. Dump files can contain chat text. They stay on your PC and are never sent anywhere.

The plugin reads where the hovered item keeps its tooltip. A game patch can move that place. The plugin then searches for it again, but may need an update.

Build with `build.ps1` (MSVC x64). GPL-3.0, see `LICENSE`.
