# ExamplePlugin — POE2Fixer Plugin SDK Example

Current version: 1.1.2

Requires POE2Fixer 366 or newer.

A reference plugin demonstrating all features of the POE2Fixer Plugin SDK (v6). Use this as a starting point for building your own plugins.

## What It Does

ExamplePlugin draws an info window with one tab per part of the SDK. Its settings tab switches the tabs on and off; each tab is one header in `examples/`.

- **Area & Vitals**: the current area, the map's modifiers with their Stats.dat Ids, the player's life, energy shield and mana, and the player's position on the screen (`Game`, `Render`).
- **Buffs** (`ExampleBuffs.h`): the player's buffs with time left, charges, source and a progress bar, with a name filter and sorting by column.
- **Entities** (`ExampleEntities.h`): every entity of the area, filtered by id, path or type; open one to see its components (life, render, position, targetable, animation, skills, buffs, monster mods). `EntityList` shows how to hold a list that is too expensive to copy on every frame.
- **Inventories** (`ExampleInventory.h`): scans the inventories and the worn equipment, draws an inventory's slots and lists its items with rarity, item level, mods with all their values, quality, sockets, defences and stack size. `InventoryTab` shows when to ask for a reading and when to take it.
- **Flasks & Charms** (`ExampleFlasks.h`): the belt's flasks and charms with charges, cost per use, state and mods.
- **Skills & Timing** (`ExampleSkills.h`): the skill in each bar slot with the DPS the game computed, a live table of every active skill, the skill gems with their supports, an animation timing sampler, and a skill's evaluated stats. Above them the character's class and passives (`ExampleCharacter.h`: `Game.ReadCharacterBuild`).
- **Prices** (`ExamplePrices.h`): the host's price database: load status, conversion rates, a lookup by name, and the value of the backpack by item identity.
- **Currency Exchange** (`ExampleExchange.h`, POE2Fixer 430 or later): what the program's Currency Exchange does, the orders and rules, and one buy rule of the plugin's own with a total, a highest price, Start and Stop. Trading needs the user's switch at the top of the plugin's tab.
- **UI Explorer** (`ExampleUiExplorer.h`): walks the game's UI tree (`Ui.Read`, `Ui.GetChildren`, `Ui.ComputeScreenRect`) with element properties, a search by StringId and highlights over the game. Above it what the game's own tooltip belongs to, with a frame around it (`ExampleCharacter.h`: `Ui.ReadGameTooltip`).
- **Memory** (`ExampleMemory.h`): module base and size, the host's pattern addresses and a hex viewer, for what no other service covers.
- **Components** (`ComponentReader.h`): the `Components` readers, enumerators and helpers on live entities, including items on the ground and ground effects.
- **Render**, **Terrain**, **Events**, **Log**: world and map projection; walkable and height grids, tile locations and the area's generated rooms (filtered with the Radar's room pattern rule); event subscriptions with live counters; one button per log level.

The line above the tabs shows how many SDK services answer (`Examples::ComputeCoverage`); hover it for each service's state.

## Settings

The settings tab is the reference layout for plugin settings, built with the plugin UI
kit `POEFixer/plugin_sdk/PluginUi.h`: one card per section, one measured label column
per block, a wrapped tooltip on every non-obvious control, dependent controls dimmed
rather than hidden. It has the info-window switch, overlay mode, window opacity, a
toggle hotkey (a key, or the right, middle or a side mouse button; it shows or hides the info window in game)
and one switch per demo tab.

`tools/plugin_ui_preview` renders a plugin's settings tab to PNG at several widths and
font scales without the game (see its README).

## Informational windows (PluginInfoWindow.h)

The info window is drawn through `PluginSDK::InfoWindow` (`POEFixer/plugin_sdk/PluginInfoWindow.h`)
instead of `ImGui::Begin` / `End`. With POE2Fixer 366 or later the host gives such a window a gear
menu (Lock window, Game overlay mode, Reset position, Close) and remembers its position (separately
in and out of the game), size and collapsed state; with Game overlay mode off the window is drawn
outside the game, anywhere on the screens, in another ImGui context. On an older host it is a plain
window at `legacyPos` / `defaultPos`. Rules:

- Never `SetNextWindowPos` / `SetNextWindowCollapsed` for it (`SetNextWindowSize` only for an `AlwaysAutoResize` or `NoResize` window). `legacyPos` / `legacyCollapsed` seed the host's store once from a position the plugin saved before.
- Push window-level style and call `SetNextWindowBgAlpha` / `SetNextWindowSizeConstraints` before it; pop only after it ended (wrap it in its own `{ }` block).
- Inside it draw only into the window: no `GetForegroundDrawList`. Draw over the game after the window ended (the UI Explorer's highlights do). `Detached()` tells whether it is out of the game: an in-game hover test or `Overlay.SetWantsOverlayInput` applies only in game.
- Close clears the flag passed as `open`; save it then like any setting.

```cpp
PluginSDK::InfoWindowOptions o;
o.id = "main";                      // stable, 1-48 of [A-Za-z0-9_.-]
o.title = "My window";              // nullptr with ImGuiWindowFlags_NoTitleBar
o.defaultPos = ImVec2(60, 60);
o.defaultSize = ImVec2(480, 420);   // resizable windows only
ImGui::SetNextWindowBgAlpha(m_alpha);
{
    PluginSDK::InfoWindow window(ctx()->Overlay, o, &m_showWindow);   // Close clears m_showWindow
    if (window) ImGui::Text("...");
}                                   // the window ends here
if (!m_showWindow) SaveSettings();
```

## Localization (PluginI18n.h)

Every text of this plugin follows the program language (POE2Fixer 371 or later; English on an
older host). `examples/Text.h` is the short version of the rules; `PluginI18n.h` (included by
`PluginSDK.h`) has the full API.

- **Files.** `lang/en.json` plus one file per program language (`pt_BR`, `ru`, `th`, `de`, `fr`,
  `es`, `ja`, `ko`, `zh_TW`), each one flat JSON object of `"key": "text"`, UTF-8, next to the DLL
  in `Plugins\ExamplePlugin\lang\`. The English is also compiled in: after editing `lang/en.json`
  run `python tools/plugin_i18n/gen.py Plugins/ExamplePlugin` (it writes `lang_en.generated.h`,
  included once, by `ExamplePlugin.cpp`, after `PluginSDK.h`).
- **Calls.** `I18n::Tr("key")` for a text; `I18n::TrF("key", { { "name", value } })` for a text
  with `{name}` placeholders (numbers are formatted by code, `Num("%.1f", x)`, never by a printf
  format in the text); `I18n::TrId("key")` for every widget whose label is its ImGui id (Button,
  Checkbox, TreeNode, CollapsingHeader, BeginTabItem, Selectable, Combo, InputText,
  TableSetupColumn): it returns `"<text>###<key>"`, so the id is the same in every language;
  `I18n::Key("key")` for a key kept in a table (`kPanels` in `ExamplePlugin.cpp`) and looked up when
  drawn. Nothing translated is kept in a `static`.
- **Layout is code.** No leading, trailing or doubled spaces in a text: two values on one line are
  two keys and `ImGui::SameLine`, an indented line is `ImGui::Indent`. No pixel widths sized for the
  English text: a fixed table column of width 0 (in a table that is not `Resizable`) fits its
  translated header every frame, a field width is in em (`ImGui::GetFontSize() * n`), a label column
  is measured (`PluginUi::LabelColumn`). A long label is fine: the kit's widgets keep their `###id`
  at any length. Cut a localized text by characters, never bytes (`Shorten` in `examples/Text.h`).
- **What stays English.** SDK names (services, components, enum identifiers such as
  `EntityTypeName`), the game's own strings (they arrive in the game's language), log lines and the
  clipboard's debug dump. A game term in a translation is the game's own word for it in that
  language (its client tables), e.g. Russian "Волшебный" for Magic, "Собственные" for implicit mods.
- **The gate.** `python tools/plugin_i18n/gen.py --gate --check Plugins/ExamplePlugin` checks the
  ten files (keys, `{placeholders}`, no printf conversion, `###` or layout spacing in a value), that
  every `Tr` / `TrF` / `TrId` / `Key` key is in `lang/en.json`, that every key of `lang/en.json` is
  used (a plugin that builds keys at run time lists their prefix in `lang/dynamic_prefixes.txt`),
  that each `TrF` call passes exactly its text's placeholders, and that the generated header is
  current. The publisher runs it before every release.
- **Local check.** Building `POEFixer.sln` copies `lang\*.json` next to the DLL
  (`x64\Release\Plugins\ExamplePlugin\lang\`), so switching the program language shows the
  translations right away. `tools/plugin_ui_preview --lang <code>` renders the settings tab in a
  language without the game.

## Creating Your Own Plugin

1. Copy `Plugins/ExamplePlugin/` to `Plugins/YourPlugin/` (keep the `POEFixer/` folder next to `Plugins/`: the project compiles against `POEFixer/plugin_sdk` and `POEFixer/imgui` by relative path)
2. Rename the .vcxproj and main .cpp, give the project a new `ProjectGuid`, and add it to a solution (or copy `ExamplePlugin.sln` and point it at the new project)
3. Subclass `PluginSDK::Plugin` and override the lifecycle hooks (see `ExamplePlugin.cpp`)
4. Describe it once with `POEFIXER_PLUGIN_INFO(...)` after including `imgui.h` (id = folder and DLL name, display name, version `X.Y.Z`, author, one short description; see the end of `ExamplePlugin.cpp`). POE2Fixer refuses a DLL without it
5. Use `ctx()->Service.Method(...)` to access game data (Game, Entities, Components, Inventory, Ui, Render, Terrain, Memory, Log, Events, Overlay, Flasks, Prices, Exchange, Runeshape, Atlas, Sekhema)
6. Start `OnEnable()`, `DrawSettings()` and `DrawUI()` with `ImGui::SetCurrentContext(ctx()->ImGuiContext)` (`BindImGui()` in `ExamplePlugin.cpp`). With Settings -> "Separate menu window" `DrawSettings()` runs in the menu window's ImGui context and `DrawUI()` in the in-game overlay's, each with its own frame count, time, display size and windows: never compare `ImGui::GetFrameCount()`, ids or windows between the two, and in `DrawSettings()` take the game's size from `ctx()->Game.GetScreenSize()`, not `io.DisplaySize`
7. Lay out `DrawSettings()` with `PluginUi.h` (cards, label columns, tips)
8. Put every text a user reads in `lang/en.json` and draw it through `I18n::Tr` / `TrF` / `TrId` /
   `Key` (see "Localization" above and `examples/Text.h`); run `python tools/plugin_i18n/gen.py
   Plugins/YourPlugin`, include the generated `lang_en.generated.h` once after `PluginSDK.h`, add the
   nine other language files and check them with `--gate --check`
9. Build and copy the DLL to `Plugins/YourPlugin/` next to the POEFixer executable, with its `lang/`
   folder (the solution build already copies `lang/` into its output folder)

## Install

Install it from POE2Fixer → Plugins → Plugin Manager (one click, updates included), or download `ExamplePlugin.zip` from [Releases](https://github.com/POEFixer/ExamplePlugin/releases/latest) and extract it into the POE2Fixer folder (it creates `Plugins\ExamplePlugin\`). Then enable the plugin in the Plugins tab.

## Build from source

This repository is the plugin folder from the POE2Fixer source tree (`Plugins/ExamplePlugin/`) together with the host files it compiles against, kept at the same relative paths:

- `POEFixer/plugin_sdk/` - the POE2Fixer Plugin SDK v6 headers (`PluginAbi.h`, `PluginSDK.h`)
- `POEFixer/imgui/` - the Dear ImGui sources the DLL compiles against
- `POEFixer/core/` - small self-contained helper headers used by the plugin
- `tools/plugin_i18n/gen.py` - the translation tool: after editing `Plugins/ExamplePlugin/lang/en.json` run `python tools/plugin_i18n/gen.py Plugins/ExamplePlugin` (it rewrites the embedded English header); `--gate` checks every language file and the keys the sources use

1. Install Visual Studio 2022 with the "Desktop development with C++" workload (MSVC v143, Windows 10/11 SDK).
2. Open `ExamplePlugin.sln`, select **Release | x64** and build the solution.
3. The plugin is written to `x64\Release\Plugins\ExamplePlugin\ExamplePlugin.dll` (Release builds carry no debug information, see `Directory.Build.targets`).
4. Copy `ExamplePlugin.dll` into `Plugins\ExamplePlugin\` next to the POE2Fixer executable, together with `Plugins\ExamplePlugin\lang` from this repository (same folder names).
