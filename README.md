# Tooltip

> **Test version.** 0.1.1 found item tooltips in the game but also showed frames where there was no tooltip. 0.1.2 fixes that and has passed simulated tests only.

A POEFixer plugin for Path of Exile 2 that hides the overlays of all plugins where the game shows a tooltip. Everything beside the tooltip stays visible. It works while a bag, stash or shop is open.

The test version draws a frame around the tooltip it found and writes dump files of the interface elements into its `dumps` folder. Dump files can contain chat text. They stay on your PC and are never sent anywhere. Both can be turned off in the settings.

To install, unzip `poe_tooltip.zip` from the release into the POEFixer folder and enable the plugin.

Build with `build.ps1` (MSVC x64). GPL-3.0, see `LICENSE`.
