# Verifying the scenario editor

Run these commands from the repository root. The editor has a separate Cargo
workspace. The installed scenarios, rules, artwork, and game loader tests run
only with `--include-ignored`.

```sh
(
  export CIV3_DIR="${CIV3_DIR:-$PWD/game_gog}"
  export CARGO_TARGET_DIR="$PWD/target/scenario-editor"
  # Match the canonical paths the editor uses for in-place saves on macOS.
  if [ "$(uname)" = Darwin ]; then
    export TMPDIR="$(cd "${TMPDIR:-/tmp}" && pwd -P)"
  fi
  manifest=tools/scenario-editor/Cargo.toml
  cargo fmt --manifest-path "$manifest" --check &&
  cargo clippy --release --locked --manifest-path "$manifest" --all-targets -- -D warnings &&
  cargo build --release --locked --manifest-path "$manifest" &&
  cargo test --release --locked --manifest-path "$manifest" -- --include-ignored
)
```

For changes to shared game code also run the [game checks](../../docs/testing.md).
The editor uses the game's terrain generation and starting location search.
Its lake placement and starting site scores match the Conquests editor.
[Generation tests](src/tests/generation.rs) compare the world settings,
map, tiles, continents, and starts with 14 maps saved by the original editor.
Unrelated header bytes can differ between runs.

## Reference and test data

Use a disposable copy of the installation and a separate output directory.
On Linux, copy [the Wine launcher](../run-conquests-editor.sh) into
`tools/` beside the disposable `game_gog/` directory and set a separate
`WINEPREFIX` for it. The launcher writes the installation paths to the Wine
registry. Use a fresh `XDG_CONFIG_HOME` for the GPUI editor and a separate
`CIV3R_OVERLAY` for each game run.

Compare against the menus, context menus, toolbar, keyboard commands, and
visible dialogs in `Conquests/Civ3ConquestsEdit.exe` and the topics in
`Conquests/Civ3ConquestsEdit.chm`. Check behavior by making one change in
each editor from the same source, saving, reopening, and comparing records.
For ordinary BIQs, also open the GPUI output in Conquests and save another
copy. Keep expanded files away from the original editor.

The [installed scenario tests](src/tests.rs) check compressed and plain
files, inherited and custom rules, and the values in property dialogs.
[Composition tests](src/tests/transfer.rs) save and reopen the same world
with inherited, custom, and expanded rules, with and without a fixed map and
player data, and with both compression settings. Each of the 24 combinations
loads in a fresh game session without preloading the default rules.
[Legacy tests](src/tests/legacy.rs) convert installed BIC and BIX files,
check the original files, and reopen the new BIQs. Test the real game
separately. A preview with installed defaults can hide missing rule data.

## Feature checklist

Repeat key actions with the pointer and keyboard, at the smallest window
size and at a larger desktop size. Check the preview after applying, undoing,
redoing, saving, closing, and reopening. Make another edit after reopening.

| Area | Exercise |
| --- | --- |
| Startup | Launch without a path and check the welcome screen. Open an installed scenario, quit, and launch again. Reopen the scenario from Recent scenarios with Enter. Close it and click its row to reopen it. Check that clearing File → Open recent hides the list. Pass a path to open that file directly. |
| Files | Check the system dialogs for Open, Installed scenarios, Import, and Save As. Try saving with and without the BIQ extension, including an existing destination. Cancel replacement and check the original bytes. Test compressed and plain saves, revert, close, quit, external changes, and canceling Save As during a pending open or quit. |
| Open recent | Open two scenarios with the same name in different folders. Reopen each by mouse and keyboard. Move diagonally into the submenu, return with Left or Escape, test a missing file, then clear the list and restart. Check that the files and other preferences remain intact. |
| Revert | Start with an unsaved edit. Apply changes on two pages, enter an invalid number, and click Revert. Check the original values, preview, and earlier unsaved edit. Repeat with Alt+R, a new civilization, and two units in a stack. Revert city name and building changes. |
| Composition | Combine inherited and custom rules, players, and maps. Clear rules, restore defaults, reset players, and remove a map. Import a whole scenario, then individual groups with different record orders and artwork paths. |
| World | Generate with a seed and custom dimensions, clear to blank terrain, wrap in each direction, switch ice caps, crop through objects, and redistribute starts, resources, huts, and bonus grassland. |
| Brushes | Paint land, sea, landmark terrain, resources, improvements, structures, ownership, fog, and markers. Use each size and erase. Connect and remove river corners. Inspect both tiles on each bank and across wrapped edges. |
| Selection | Fill and clear a region and the entire map. Copy, cut, and paste tiles, objects, and stacks within and between files. Check dependent objects and cancellation of replacements. |
| Objects | Place, move, reassign, edit, and delete cities, starts, units, and colonies. Check name lists, palace transfers, walls, ships in port, stacked units with different owners, and disputed borders. |
| Scenario | Edit title, description, search folders, game options, calendar, timers, victory types, scoring, permanent wars, alliance members, plague, and volcanoes. |
| Players | Resize the slot list. Exercise human and computer players, Random, Unassigned, named civilizations, embassies, colors, governments, leader overrides, future era, free advances, and starting armies. |
| Views | Pan, zoom, fit, change zoom quality, switch colors, layers, yields, grid coordinates, toolbar, status, and sidebar. Change minimap modes, highlight an owner, restore defaults, and restart to check preferences. |
| Windows and Linux | Press and release Alt alone and check that menus stay closed. Open File with Alt+F and hover across menus. Use F10 and arrows, Enter, and Escape. |
| macOS | Check the system menu bar with the mouse and Control-F2 (Fn-Control-F2 on some keyboards). Open File, move to Edit, use the arrows, Return, and Escape. Check Open Recent, the Grid checkmark, and Save and Undo availability after an edit. Test Command-W and Command-Q with unapplied changes. Check that Edit commands affect a focused text field and that map shortcuts leave dialogs alone. |
| Desktop | Use Tab in both directions and Shift+F10. Right-click sprites, labels, counts, and inspector entries. Test text selection, clipboard, search, scroll, resize, context help, and closing with unapplied changes. |

### Rules

Open every category. Search by entry, field, and choice. Cancel edits, then
apply them. Check default entries, copies, renames, and deletion where the
category permits them. When removing a referenced entry, try both canceling
and selecting a replacement. Check dependents after the list shifts.

| Categories | Representative checks |
| --- | --- |
| Citizens, combat experience, culture, difficulty levels | Citizen effects, hit points, promotions, culture thresholds, and AI costs |
| Civilizations, governments, diplomats and spies | Name lists, art, traits, free advances, unit access, preferences, support costs, and mission availability |
| Civilization advances, eras, flavors | Prerequisite loops, era changes, tree positions, flavor assignments, and relationships |
| Improvements and wonders, general settings | Dependencies, wonders, spaceship parts, starting units, city thresholds, and road movement |
| Natural resources, terrain, worker jobs, world sizes | Resource classes, yields, terrain permissions, removal of incompatible objects, job requirements, and map presets |
| Units | Class, cost, combat, movement, orders, abilities, transport, availability, AI strategies, and upgrade chains |

### Play saved scenarios

1. Make an ordinary fixed world with a named capital, buildings, two veteran
   units of a new type, one assigned to a slot and one to a civilization,
   and two alliances at permanent war. Check it in the original editor.
   In Eighty Shields, check the treasury, city screen, unit names and stats,
   and diplomacy. Save the game, load it, and end a turn.
2. Copy a civilization in [Austria](../../scenarios/README.md), customize its
   leader and city names, and place a start, capital, and units for it. Remove
   an earlier civilization. Check that the objects, alliances, and unit
   access follow the copy across IDs 33, 32, and 31. Confirm that converting
   back to ordinary format requires a separate choice.
3. At 64 records including barbarians, check that another addition is refused.
   Give only civilization 63 access to a new unit. Verify the setup portrait,
   starting city, ownership, and production list in play. Save and reload,
   then play as another civilization to verify the unit stays exclusive.
