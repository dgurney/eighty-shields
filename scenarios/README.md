# Bundled scenarios

Open **Civ-Content** in the Linux installation, the macOS and iOS app
bundles, or the web build. For other builds, copy the files for the scenario
you want into `Conquests/Scenarios/`. For `./run.sh`, use
`game_gog/Conquests/Scenarios/`. Tests and benchmarks hide these scenarios
from their scenario lists.

## Critical Mass

Choose **Civ-Content → Critical Mass** and select **Rome**. You start in
2000 AD with two cities. The 30 AI players control the other 510 cities.
Four alliances are permanently at war with one another. The 362 × 362 map
starts at the unit limit of 8,192.

To stress-test a release build, choose **Sid** and **Most Aggressive**.
Press **Shift+Enter** to end your turn with units still able to move.
Expect long turns. To spend less time watching the AI, disable battle
animations and the display of friendly and enemy moves in Preferences.

For manual installation, copy [Critical Mass.biq](Critical%20Mass.biq).

## Giant World

Choose **Civ-Content → Giant World**, then select **Giant** on the world
setup screen. The game generates a 362 × 362 map with 65,522 tiles, just
over five times the area of Huge. Giant keeps Huge's 16 player slots,
starting distance, optimal city count, and technology rate. All five
standard sizes, including **Huge** (160 × 160), are still available.
**Random** can select any of the six. New Game keeps the standard list.

For manual installation, copy [Giant World.biq](Giant%20World.biq).

### Extra world sizes

In the scenario editor, use **Rules → World sizes** to add or copy presets.
The first five slots are required. The setup screen shows six presets at a
time. Use the arrows or mouse wheel to see more. Random stays in view.

Extra `WSIZ` records use BIQ **13.01** so Conquests rejects the scenario
at its version check. Scenarios with an [expanded roster](#expanded-rosters)
use **13.00** with `XCIV` and can also have extra sizes.

A running game only needs its chosen preset. If it was beyond the first
five, the game puts it in the fifth slot and updates the map's size index.
Saves use the usual `CIV3` header and five sizes unless the roster requires
`CIVR`. You can reload without the scenario file.

## Austria

For manual installation, copy [Austria.biq](Austria.biq) and the
[Austria folder](Austria) together.

The scenario uses the art and text installed with Conquests. The Austria
folder supplies the Hussar victory sound with the WAV format chunk length
corrected from 0 to 16. The audio samples are unchanged. Only Austria
uses this copy.

All 31 original civilizations are selectable alongside Austria. Charles V
leads the Austrians and appears as their king in Regicide. Austria is
Militaristic and Industrious and starts with Masonry and Warrior Code.

The Austrian names, cities, scientific leaders, and diplomacy index 26 come
from Napoleonic Europe. The epic game uses different governments and units.
The military leader list, preferred Monarchy, shunned Communism, and colours
are reconstruction choices. Austria uses orange (palette 23) so it can play
alongside Rome and Byzantium without a colour clash.

The Hussar replaces Cavalry in the upgrade chain. It has the same
prerequisites and a unique unit's Golden Age ability.
Its 7/3/3 stats follow [Sulla's account](https://sullla.com/Civ3/CQ/CQ_civs.html).
The **80-shield cost is a guess** based on ordinary Cavalry.

### Expanded rosters

An expanded scenario sets `VER#` to **13.00** and includes one `XCIV` section
between `PRTO` and `RACE`. The remaster requires both to read up to 64 records
and rejects larger rosters. Older BIQ versions ignore `XCIV` and keep at most
32 records, including barbarians at index 0. The original editor cannot
preserve the extension.

`XCIV` has the usual BIQ section header, record count 1, and a byte length
followed by these fields in order. All numbers are little-endian 32-bit words.

| Field | Contents |
| --- | --- |
| Version | 1 |
| Civilizations in play | Zero in the scenario. Bits for IDs 32–63 in a save |
| Unit count | Must match the number of `PRTO` records |
| Unit availability | One word per `PRTO` in file order. Bit 0 allows ID 32, bit 31 allows ID 63 |
| Remaining bytes | Optional `PediaIcons.txt` entries for missing leader pictures, Civilopedia icons, victory portraits, and unit animation folders |

The original `GAME` and `PRTO` fields keep bits 0–31. Player setup and
multiplayer use 64-bit masks for taken civilizations. Production, AI
research, and unit rewards use the same availability check. Random is the
roster length. The default game's Random value, 32, is Austria here.
Expanded games leave the ordinary game's `Faction` and `ActualCiv` choices,
custom names, and leader gender intact.

Player slots, map ownership, and diplomacy still use player IDs. The usual
limits of 31 players plus barbarians and eight multiplayer slots apply.
Multiplayer peers need compatible builds. Expanded saves embed the active
13.00 rules, including `XCIV`. Their decompressed header starts with
`CIVR` because the original save loader accepts higher version numbers.
Ordinary saves retain `CIV3` and omit the extra section.

Conquests 1.22 rejects the scenario with “Scenario Version Invalid!” and
its saves with “NOT A VALID SAVE FILE”. Both messages are expected. Open
these files in the remaster.
