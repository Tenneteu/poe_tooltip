# Tooltip

> **Untested test version.** 0.1.0 passed simulated tests only and has not been tried in the game yet. It may miss the tooltip or hide overlays in the wrong place.

A POEFixer plugin for Path of Exile 2 that hides the overlays of all plugins where the game shows a tooltip. Everything beside the tooltip stays visible.

The test version draws a frame around the tooltip it found (green: by name, orange: guessed) and writes dump files of the interface elements into its `dumps` folder. Dump files can contain chat text. They stay on your PC and are never sent anywhere. Both can be turned off in the settings.

To install, unzip `poe_tooltip.zip` from the release into the POEFixer folder and enable the plugin.

Build with `build.ps1` (MSVC x64). GPL-3.0, see `LICENSE`.
