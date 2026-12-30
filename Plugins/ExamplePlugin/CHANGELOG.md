# Changelog

## 1.1.2

- The Inventories page lists what the character wears: body armour, weapons of both sets, helmet, amulet, rings, gloves, boots, belt, flasks and charms, and the jewels in the passive tree (`ctx->Inventory.ScanEquipment()`; before POEFixer 426 they stay empty).
- Each modifier shows all its values and stat keys (`Mod::Values`, `Mod::StatKeys`, POEFixer 438 and later).
- An item shows its quality, its sockets and what stands in them (`ctx->Inventory.ReadItemDetails()`, POEFixer 438 and later). An amulet, a ring or a belt states no quality: that is shown as unknown, not as 0 %.
- The Skills & Timing page lists the character's skill gems with their supports, level and quality (`ctx->Inventory.ReadSkillGems()`, POEFixer 438 and later).
- The UI Explorer page says what the game's own tooltip belongs to and frames it (`ctx->Ui.ReadGameTooltip()`, POEFixer 438 and later).
- The Skills page shows the character's class, ascendancy number, level and passives (`ctx->Game.ReadCharacterBuild()`, POEFixer 438 and later).
- Built with the plugin SDK headers of POEFixer 438.

## 1.1.1

- Built with the plugin SDK headers of POEFixer 431: the Currency Exchange tab also says so when an order was collected before the program saw how it ended. The rule then waits for you, as after an order you closed yourself.

## 1.1.0

- New tab Currency Exchange (`ctx->Exchange`, POEFixer 430 and later): what the program's Currency Exchange does, its orders and rules, and one buy rule of the plugin's own with a total and a highest price. It is off until you tick it, and trading needs your permission at the top of the plugin's tab.
- The Prices page shows the league and the source of the prices (`ctx->Prices.GetOrigin()`, POEFixer 429 and later).
- Built with the plugin SDK headers of POEFixer 430.

## 1.0.9

- The UI Explorer no longer crashes on an element without children or freezes during a search.
- "Scan & price inventory" prices the backpack; buff sorting, the hex viewer's size and the map projection are corrected.
- The skill timing sampler assigns its samples by itself.
- The open window no longer copies every entity of the area on each frame.

## 1.0.8

- Path of Exile 2 patch 1.0.1: the Skills page and the waystone totals on the Inventory page use the game's new stat ids.

## 1.0.7

- Path of Exile 2 1.0: the Skills page names the game's 1.0 stat ids (DPS, attacks and casts per second, average damage, the "shows average damage" flag).

## 1.0.6

- Built with the current plugin SDK headers (desktop 396: the Well of Souls offers; desktop 395: merchant tab listings and item granted skills). Nothing changes in what the plugin does.

## 1.0.5

- Built with the current plugin SDK: a controller that is not XInput reports no port (-1) even when ready.

## 1.0.4

- Follows the program language (ten languages).
- Columns and fields size themselves to the translated text instead of pixel widths made for English, and long translated labels keep every switch, tab and section working.
- Entity types are shown by their SDK names, the same names as in the type filter.
- Game terms read as the game names them in each language (for example the Magic rarity and implicit modifiers in Russian, the skill names in the Skills tab).

## 1.0.3

- Works with the separate menu window (POEFixer 366): the host hands the plugin the right drawing context for its settings tab and for its overlay.
- The example sets its drawing context at every entry point (OnEnable, DrawSettings, DrawUI), and the README explains why: with a separate menu window the settings tab and the overlay are drawn in two different ImGui contexts.
- Its window now has the POEFixer gear menu (POEFixer 366): lock it, take it out of the game onto any screen, reset its position or close it; its place and size are remembered separately in and out of the game.
- Shows the informational window helper (PluginInfoWindow.h) in the code and in a new README section; closing the window now saves "Show the info window", and the UI Explorer draws its on-game highlights after the window ended.

## 1.0.2

- Rebuilt with the updated plugin SDK headers (POEFixer 365 adds optional calls for UI control names, stash objects and tabs, wider entity scans and the host automation flag). No change in what the plugin does.

## 1.0.1

- The "?" next to the Demo tabs title now sits in its own gap instead of on the section's line (Heading takes the help text).

## 1.0.0

- First versioned release.
- Settings rebuilt with the shared plugin UI kit (PluginUi.h): cards, measured label columns and tooltips.
