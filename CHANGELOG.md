# Changelog

What changed for the user, one section per version from now on. POEFixer shows it with the update, and a release without it fails.

## 1.2.2

- Fixed: the Rumours table of the Atlas overlay was hidden behind the game's box for the same place, such as Uncharted Waters. It now stays on top of that box, while map names, icons and lines are still hidden there.

## 1.2.1

- Fixed: the window that opens with a click on a map, such as Recruitment Outpost, was only kept clear while the pointer was on that map. Map names and lines now stay hidden behind it wherever the pointer is. The same goes for other Atlas windows that show troops.

## 1.2.0

- On the Atlas, map names, icons and route lines no longer run over the game's own interface: the title and act buttons, the button columns at both sides, the life and mana globes, flasks, skills and the army bar.

## 1.1.1

- In stash tabs that scroll, such as Gems, prices of items that are scrolled out of view are no longer drawn over the rest of the stash, the life globe and the flasks.

## 1.1.0

- New option "Show the damage per second of weapons": weapon tooltips show the physical damage per second (pDPS) and the elemental one (eDPS, fire, cold and lightning together) beside the damage lines. It is on at first and needs the game in English.

## 1.0.1

- The Atlas overlay is now hidden behind every window that you open on the Atlas, whatever its size and place. This includes the game's Bookmarks and Doryani's Science.

## 1.0.0

- New option "Show the item level": tooltips show it beside the item type, for example "iLvl 82", without holding Alt. It is on at first and also works on normal, unique and unidentified items. Waystones are left out.

## 0.9.1

- Windows of other plugins stay visible over the game's panels, for example the Expedition Planner beside Runeshape Combinations. Only the radar, the Atlas overlay and other drawings of the game world are hidden there.
- Marks that a plugin puts on the rows of Runeshape Combinations stay as well, such as Expedition Planner's prices and its BEST label.

## 0.9.0

- The Atlas overlay and the radar no longer cover the castle list. Beside the list they stay.
- The same now applies to other large panels of the game at the left or right edge, and to large windows in the middle such as Reserve Troops and the Currency Exchange. Prices stay visible.
- Bags, stashes and shops are left as they were, because other plugins mark items there.

## 0.8.0

- Overlays are hidden behind every tooltip of the game, not only items: skill gems, passives, buffs and buttons as well, and without an open bag. Needs POEFixer 438 or later.
- Tooltips are found with POEFixer's own new function, so a game patch is less likely to break it.
- Built with the plugin SDK headers of POEFixer 438.

## 0.7.0

- You can choose which modifier tiers are shown on tooltips: any of T1 to T9, T10 and weaker, or all. T1 and T2 stay the default.
- T1 is gold, T2 is green, weaker tiers are grey.

## 0.6.0

- The radar's lines and icons no longer cover the Runeshape Combinations panel. The prices and weights on its rows stay visible.
- The tooltips of that panel's rewards, such as skill gems, are kept clear as well.
