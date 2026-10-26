# Debug mode

The game has a debug mode left in from development: it shows the whole map
and every player, adds information to the advisors and the diplomacy
screen, and has a few commands that change the game: a unit creator, gold,
techs, and a city screen that works on any city. It is the game object's
`debug_bits` (`Game+0x28`, `docs/re/saves.md`, "The game object"), saved in
the GAME record, so a save carries it.

Addresses are Steam's, then GOG's (`docs/re/gog.md`) where they were found
(functions paired by `recomp.match`, globals by their uses); names with a class prefix are C3X's (`docs/research/community-re.md`), as
guides only. **[likely: ...]** marks inference; everything else is read
from the code. Several of the functions below are missing from Ghidra's
export (the main screen's key handler 0x004e8f90 among them): they were
read from the disassembly, with the recompiler's function entries
(`build/gen/civ3/`) as their bounds.

## The bits

`debug_bits` is Steam 0x00a74e78, GOG 0x00a52680 (the game object at
0x00a74e50 / 0x00a52658, plus 0x28). Of its four low bits only 4 and 8 are
debug mode; 1 and 2 are two unrelated states of the main screen that share
the word.

| Bit | What | Set | Cleared |
|---|---|---|---|
| 1 | **Clean Map**: the map drawn without what the Clean Map preferences hide | the Map menu's "Clean Map (Ctrl-Shift-M)" (`GMENU_MAP` item 2, 0x00579300 / 0x0056c980 calls 0x004f47f0 / 0x004eb970) and Ctrl+Shift+M on the main screen (the `M` case of 0x004e8f90): both toggle it | the same toggles; Esc on the main screen clears it (0x004e8f90, and the network game's key handler 0x0046cbe0) |
| 2 | the turn's units are all moved: the main screen waits for the player to end the turn | 0x004e8540 / 0x004dfb90, the end of the unit cycle, when no unit is left to select | the same function at the turn's end |
| 4 | **debug mode** | the toggle 0x004eba60 / 0x004e3210 | the toggle; multiplayer |
| 8 | **see everything** | with 4, by the toggle | with 4 |

Besides the direct tests of the global, `Game::has_debug_bit(mask)`
(0x00428a70 / 0x00427310, thiscall on the game object) tests them: it
clears 4 and 8 in multiplayer and returns `(debug_bits & mask) == mask`. It
is called 17 times, with 4 by the city screen and with 8 by the map, the
leaders panel and the unit search (below).

The toggle is the only code that sets bit 8, and it sets or clears it with
4, so in a game the two are on together unless a save has them otherwise
(`tools/tests/savedebug.py` sets both). The code tests them separately:
bit 4 gates the commands and the extra information, bit 8 the map's and
the units' visibility (below).

Bit 1 copies the Clean Map preferences (`Game+0x5ec`, 0x00a7543c) to
0x009ea07c as it turns on; the unit drawing (0x005dae60) then leaves out
units when bit 0x10000 of the copy is set, and the tile drawing (0x004cc7a0)
counts tiles the player has explored as seen. The Clean Map preferences'
dialog (0x004f5460 / 0x004ec5a0, "Clean Map Preferences (Ctrl-Shift-N)") writes the
preferences and, with bit 1 set, marks the map for a redraw, else toggles
bit 1 too. Bit 2 also decides what Enter and Space do on the main screen
(0x004e8f90: with it set, or with Shift, Enter clears the selected unit
and the unit cycle's flag, main screen `+0x2e198`, **[likely: which ends
the turn]**; Space clears that flag only with bit 2 set).

### Multiplayer

Nearly every test of bits 4 and 8 is preceded by the same three lines:

```
if (is_multiplayer())            // 0x0047e9b0, the jmp to 0x0049f9f0 (docs/re/multiplayer.md)
    debug_bits &= ~0xc;
if ((debug_bits & 4) == 4) ...
```

`is_multiplayer` is true on both sides of a network game and in hot seat
and PBEM games, which host a session too (`docs/re/multiplayer.md`), so
debug mode cannot survive in any of them: the first test clears it, and
the save written afterwards has it clear. Most commands also test
`is_multiplayer` before the bit, and some code behind them has a network
version (the unit creator's click sends 0x00476cd0) that can never run.

## Entering debug mode

There is no key, menu item or command-line switch for it. The command line
is read only for the lobby's and Steam's `+connect_lobby`, `+host`,
`+connect`, `+name`, `+room` and `+type` (WinMain, 0x005786f0,
`docs/re/exe-os.md`, 1.3), no INI key names it, and the only call of the
toggle is at a new game's start.

1. **A scenario's debug flag.** The GAME section's `debug_mode` (GAME+0x24,
   the dword 0x009e68f4 / 0x009c40f4, `docs/re/bic.md`, "GAME"), which the
   editor shows as "Debug Mode" in its scenario properties **[likely: the
   editor's string "Debug Mode" is that checkbox]**. The game's start
   (0x004ff550 / 0x004f61b0) calls the toggle once at 0x004ff733 /
   0x004f637b when the flag is not 0, outside a network game, and only on a
   new game: the call is in the branch for `human_turn` (0x00a49099) clear,
   which `load_game` sets (`docs/re/saves.md`). A new game's reset
   (0x005adb60 / 0x0059fd80) clears `debug_bits` first, so the toggle turns it on. The
   flag is the scenario's: a game set up from conquests.biq has it 0.
2. **A save's bits.** Loading a save restores `debug_bits` with the GAME
   record; nothing clears it on a load (only multiplayer, above). This is
   what `tools/tests/savedebug.py` does to a save, without the toggle's
   other effects.

The end of the game reads the scenario's flag again (below).

### What the toggle does

0x004eba60 / 0x004e3210, thiscall on the main screen (0x00a1af00, whose
`+0x4dbc` is the screen player, 0x00a1fcbc / 0x009fd4bc):

1. `debug_bits ^= 4`; clears 4 and 8 in multiplayer; then sets 8 if 4 is
   set, else clears it.
2. 0x005799b0 (sets bit 1 of 0x00a31588 **[likely: a redraw
   request]**), sets the main screen's byte `+0x2fac4` (a full redraw) and
   redraws its panel (`+0x5450`, vtable slot 0x124).
3. Sets the screen player's `score` (player+0x4c, a float, written as the
   dword 0) to 0.
4. Copies "DEBUG" (0x0074650c / 0x00729514) over the screen player's
   civilization's `adjective`, `name` and `noun` (its RACE record, the
   scenario's at 0x009e99d0 + race * 0x974, offsets 0x74, 0x9c and 0xc4,
   `strncpy` of 0x27 and a NUL at 0x27). The leader's name is not changed.

It does this whichever way it toggles, but the game calls it only to turn
debug mode on.

## What a save made with debug mode carries

For golden-master saves built in debug mode, these are the differences a
save keeps from a game played without it:

- `debug_bits` 0xc in the GAME record (the next save keeps it; a load
  restores it).
- After the toggle (a scenario's flag only): "DEBUG" as the screen
  player's civilization adjective, name and noun, in the scenario's RACE
  record, so every text of the session that names that civilization says
  "DEBUG" (the leader's name, which the Hall of Fame uses, is unchanged).
  Whether a save keeps the changed names depends on its BIQ data (the
  "BIC " record's, `docs/re/saves.md`), which holds the scenario's own
  sections: not traced here. Where it does not, a load reads the RACE
  records from the scenario again and the names come back. The score is 0
  until the game computes it again **[likely: the turn's score update]**.
  `savedebug.py` does none of this: it only sets the bits.
- At the game's end (0x004f9fb0 / 0x004f0e60, `docs/re/exe-os.md`, "The end
  of a game"), with bit 4 set or the scenario's `debug_mode` set, the
  screen player's score is set to 0 before the end's screens and the
  campaign's win (which truncates that score) **[likely: and before the
  high score is written, so the Hall of Fame records 0]**.
- Whatever the commands below changed: units, gold, techs, a city's
  buildings and production.

- Bit 8 makes every player's unit search ignore the fog of war, so the
  game itself plays differently while it is set (see "Visibility (bit 8)").

## The commands

All are on the human player's side, outside multiplayer, with bit 4 set.

| Key or action | Screen | What it does | Function (Steam / GOG) |
|---|---|---|---|
| Shift+F1 | main screen | opens the unit creator (below); then a click on a tile creates a unit there | key: 0x004e8f90 / 0x004e05f0 (F1 case at 0x004e93e1); creator: 0x004ebed0 / 0x004e3680; click: 0x004ef820 / 0x004e6db0 action 0xc, which calls 0x004ef720 / 0x004e6cb0 |
| `$` (Shift+4) | main screen | adds 100 gold to the screen player | inline in 0x004e8f90 (the `$` case at 0x004ea5af) |
| `+` or `=` | Science Advisor (F6) | gives the player every tech of the era shown that it can reach and lacks, and stops its research | 0x005b71d0 / 0x005a8ca0 |
| Shift+click on a tech | Science Advisor | gives the player that tech, if it lacks it | 0x005b7f40 / 0x005a9980 |
| S | city screen | 100 shields toward the city's build, at most its cost | 0x00420b00 / 0x0041f6d0 |
| A | city screen | one more citizen | 0x00420b00 / 0x0041f6d0 |
| B | city screen | adds a building or wonder of the player's choice | 0x00420b00 / 0x0041f6d0 |
| a foreign city's screen | city screen | its controls work as in one's own city: production, hurry, draft, governor, citizens, selling | see "The city screen" |
| right-click a foreign city (bit 8) | main screen | the city menu: rename, change or hurry production, draft, rally points, and Abandon City where the rules allow it | 0x004f14e0 / 0x004e8850, see "Visibility (bit 8)" |

### The unit creator (Shift+F1)

The F1 case of the main screen's key handler (0x004e8f90; the flags of the
key code are 0x10000 Shift, 0x20000 Ctrl, 0x40000 Alt, which the window's
key routine adds from `GetKeyState`): without Shift it opens the domestic
advisor (0x004a3af0(0) on 0x009d2540); with Shift, outside multiplayer and
with bit 4, it calls 0x004ebed0 on the main screen.

0x004ebed0 loops on the popup `EDITORUNIT` of script.txt ("Select type of
unit to create", a list box and three buttons, All, Player and Experience):

- The list has every PRTO record's name (scenario+0x3cd8, 0x009e99e0,
  `count` 0x009e65b0), the last one chosen (0x00a4abb8) selected.
- **All** flips 0x00a4abb4 and shows the list again; nothing else reads
  0x00a4abb4, so it changes nothing.
- **Player** opens 0x004ebbc0 / 0x004e3370, a list of the players whose bit
  is in `Game+0x68` (`player_bits`, 0x00a74eb8) under the popup key
  `EDITORWHO`, which no script.txt has **[likely: the popup then has no
  text of its own]**; the choice becomes the units' owner. The owner
  starts as the screen player.
- **Experience** lists the four EXPR records' names (0x009e68cc) and keeps
  the choice in 0x0074621c, 1 (the second, Regular in conquests.biq) at
  start. Both it and the type persist for the session.
- Choosing a type sets the main screen's `+0x4ea4` (the type), `+0x4ea0`
  (the owner) and `+0x4ea8` (the experience), and its cursor action
  `+0x4ecc` to 0xc.

The cursor action stays 0xc until it is changed (Space, Esc or another
action), so every left click on a tile would create another unit, with a
unit selected or not (the action table's case 0xc is the same code as the
one without a unit). In play it creates one: a unit of the screen player's
is selected as it is made, which centres the map on it and **[likely: ends the
action]**, so the next click only scrolls the map (seen setting up
`saves/rome_borders_buildings.SAV`); each unit takes Shift+F1 again. The click (0x004ef820, action 0xc) creates nothing with
Shift or Ctrl held, and otherwise calls 0x004ef720:

```
unit = players[owner].spawn_unit(type, x, y, -1, -1, 0, 0, -1)   // 0x00575900 / 0x005694d0
if (unit) {
    unit.experience = experience                                  // unit+0x44
    redraw the tile (0x004ef5c0)
    if (unit.owner == screen player) select it (0x004e4440)
    if (!(player_bits & 1 << owner)) {                            // Game+0x68
        player_bits |= 1 << owner
        Game+0x6c |= 1 << players[owner].race
    }
}
```

`spawn_unit` (`docs/re/units.md`) is the game's own: it fails with 0x2000
units in the game, or where the tile holds another player's units
(0x00579ff0); it checks no terrain **[likely: a sea unit can be created on
land and the reverse]**. A unit made for a player not in the game adds that
player to `player_bits`: it brings a dead or unused player in.

### Gold (`$`)

The `$` case of 0x004e8f90 (Shift+4 gives the character `$`), outside
multiplayer and with bit 4, inlines `set_treasury(treasury + 100)` of the
main screen's player (`+0x4dbc`): the treasury is `gold_key + gold_rest`
(player+0x44 and +0x48, `docs/re/players.md`); the new key is
`timeGetTime() % amount - 0x3039`, or for an amount of 0 or less (from an
overflow) `timeGetTime() % 0xd431 - 0x8235` and a treasury of 0. It then
redraws the panel. Each press is 100 gold; nothing limits the count.

### Techs (Science Advisor)

The Science Advisor's key handler 0x005b71d0 (thiscall, the character in
its first argument): outside multiplayer, with bit 4, on `+` (0x2b) or `=`
(0x3d) and with no tech under the cursor (`this+0x27a4` -1):

1. clears the advisor's goal path (`this+0x33e8`: count 0, start 0, a flag
   set) and the path marks of its tech table (`this+0x33e4`, 0x18 bytes a
   tech, byte 2);
2. `players[p].set_research(-1)` (0x0056d9b0: `research` -1,
   `research_bulbs` 0 and `research_turns` 0, player+0xfc, +0xf8, +0x100),
   with p the advisor's player (`this+0x27a8`);
3. for each tech whose table byte 0 is 0 and that the player lacks
   (`Leader_has_tech`, 0x0056d5a0), `Leader_unlock_technology(tech, 0, 1, 1)`
   (0x0056d9e0 / 0x00561860).

The table's byte 0 is 0 for the techs of the era the advisor shows
(`this+0x12e4`, TECH+0x48) that the player can reach: 0x0056d640 is true
for a tech the player has, or one with an era whose prerequisites (TECH
+0x58, four of them) are all reachable. So each press gives the techs of
the shown era, whatever their prerequisites in that era; the era's arrows
(the advisor's left and right keys) show another era.

Shift+click on a tech box (0x005b7f40, the box from 0x005b7770): outside
multiplayer and with bit 4, if the player lacks the tech,
`Leader_unlock_technology(tech, 0, 1, 1)` and a redraw; without Shift or
debug, the click goes to 0x004d3be0(tech, 6) and 0x004d3c60 **[likely: the
tech's Civilopedia entry]**. It gives that one tech, without its
prerequisites.

`Leader_unlock_technology` is the game's own grant: with its second and
third arguments 0 and 1 it shows no discovery popup to the human
(0x0056d9e0 tests both at its start). Its other effects (eras, free techs,
wonders made obsolete, the AI's reactions) are those of a tech learned in
play.

### The city screen

The city screen (`City_Form`, the object at 0x0075ada0 / 0x00740a00; its
city at `+0x19ec`, the global 0x0075c78c) has three debug keys of its own,
and with bit 4 it treats a foreign city as the screen player's.

**The keys.** Its key handler (0x00420b00 / 0x0041f6d0, on the virtual key
with Shift, Ctrl and Alt stripped; missing from Ghidra's export) has three
cases that need bit 4 and no multiplayer, in any city, one's own too:

| Key | What it does | Callee |
|---|---|---|
| S | `shields` (city+0x44) += 100, at most the cost of what the city builds | `City_get_order_cost` 0x004b3d30 / 0x004acd70 |
| A | one more citizen, of the owner's race | `City_add_population(1, -1)` 0x004c15d0 / 0x004b9f60 |
| B | the popup `EDITORBLDG` ("Select type of improvement/wonder to add") lists every BLDG record the city lacks (`City_has_improvement` 0x004b3af0 / 0x004acb50); the choice is added | `City_add_or_remove_improvement(b, 1, 1)` 0x004b3f20 / 0x004acf40 |

S completes nothing by itself: the shields are spent at the turn's
production, as if earned. A grows the city as growth does
(`docs/re/cities.md`, "Growth"). B adds the building as the game's
production would (`docs/re/cities.md`, "Adding and removing an
improvement"), but quietly (no wonder movie) and with no test of techs,
resources, a coast, a wonder another city has, or the owner's ability to
build it **[likely: the list offers wonders built elsewhere, and adding one
records this city as the wonder's]**. Its culture comes from what it
adds: the improvement's BINF entry gets no culture, and the culture income
is recomputed for a building of culture, so the city's culture grows from
the next turn on. A palace moves the capital, a spaceship part counts
toward the owner's spaceship.

**A foreign city.** Every handler of the screen gates its controls on the
city's owner (city+0x28) being the screen player, or bit 4 outside
multiplayer: through the bits (0x0041ccb0, 0x0041cef0, 0x004212d0,
0x00421490, 0x00421a90, 0x00425ac0, 0x00425e90, 0x00420740) or through
`Game::has_debug_bit(mask)` (0x00428a70 / 0x00427310, thiscall on the game
object: clears 0xc in multiplayer, returns `(bits & mask) == mask`; called
with 4 from 0x0041c870, 0x0041f6b0, 0x00420b00, `City_Form_open` 0x00422bf0
/ 0x004216a0 and 0x00425ba0). Without debug, a foreign city's screen only
shows: Esc, Enter, Close and the zoom to the map work. With it:

| Control | Function | What it changes in a foreign city |
|---|---|---|
| buttons: production queue, previous and next city, Hurry, Draft, Governor | 0x0041c870 / 0x0041b6c0 | Hurry (0x004bd0a0, by the government's way: gold or population), Draft (0x004bbf50: `spawn_unit` with experience 0, the city's draft counters, `City_remove_population`), the governor's settings (0x005458f0, `GOVERNOR_WIN`); previous and next go through the owner's cities (0x0041ccb0, 0x0041cef0) |
| keys | 0x00420b00 | Delete and Q edit the queue (0x0041d3f0), G the governor, H hurries |
| left click | 0x004212d0 / 0x0041fdf0 | a citizen's head changes its specialist (`City_cycle_specialist_type` 0x004c6350 / 0x004bed80); a tile works it or not (0x004c2fb0 **[likely]**) |
| right click | 0x00421490 / 0x0041ffb0 | the units in the city: their menu (0x004239c0), which selects and orders them (`Unit_select` 0x005d50e0, `Main_Screen_Form_issue_command` 0x004e3430) **[likely: fortify, wake and the like]** |
| the improvements' list | 0x00425e90 / 0x004248b0 | the improvement's popup (0x00424150) and its Sell (`IMPROVEMENT_SCRAP`, `City_sell_improvement` 0x004ba3a0 / 0x004b3400) |
| hover, Shift, the lists' Civilopedia links | 0x0041f6b0, 0x00421a90, 0x00420740, 0x00425ac0, 0x00425ba0 | nothing (cursors, hints, the production overlay) |

The production change itself goes through the queue panel and the
production list, which take the same gate. A foreign Hurry needs no
confirmation: 0x004bc2d0 returns 0 where the screen player would get a
popup, so such a hurry fails without a word **[likely]**. A foreign city's
screen is reached from the main screen: Enter there opens the city on the
selected unit's tile (`city_at` 0x00579c40, `City_zoom_to` 0x004b3cc0 /
0x004acd20) with bit 8 set or when the city is the screen player's.
0x00416d20's test of bit 4 can never pass (it returns first outside
multiplayer).

Gold that a sale or a hurry changes is stored through `set_treasury`, whose
split depends on `timeGetTime` (`docs/re/players.md`): the halves differ
between runs, their sum does not.

## Information shown

With bit 4 the screens below show more, and change nothing (each was
checked for writes of game state):

| Function | Screen | What debug adds |
|---|---|---|
| 0x0051aa50 / 0x00510730 | diplomacy: the AI's lines | the diplomacy.txt key of each line (AIFIRSTCONTACT, AIDEMANDTRIBUTE, ...) after it |
| 0x0051f320 / 0x005157e0 | diplomacy: the human's lines | the same, for USERACCEPT, USERREJECT, ... |
| 0x00521d70 / 0x005184f0 | diplomacy: the partner's mood | its attitude toward the screen player (`Leader_get_attitude_toward`, 0x00441ed0 / 0x00440100), as a number |
| 0x00533270 / 0x00528f20 | espionage report | every living player in its list, not only those met **[likely: opened from the Foreign Advisor]** |
| 0x0053e920 / 0x005344d0, 0x0053e9f0 / 0x005345a0 | Foreign Advisor (F4) | the relation and alliance lines between every pair or triple of players: these predicates return 1 |
| 0x0053eb10 / 0x005346c0 | Foreign Advisor | the names of players not met |
| 0x0054ceb0 / 0x005426c0, 0x0054d670 / 0x00542e70, 0x00550470 / 0x00545950, 0x00551810 / 0x00546cb0, 0x00552c30 / 0x00547fb0 | Histograph (F8) and the end's ranking | every player's line, legend entry and share, met or not |
| 0x0057ae00 / 0x0056e420, 0x0057d9e0 / 0x00570e20 | Military Advisor (F3) | any living player as the rival compared, and all of them in its chooser |
| 0x005b5cb0 / 0x005a79b0 | Science Advisor | a "Players:" line with each living player's index and civilization (at most 8) |
| 0x005b67d0 / 0x005a8410 | Science Advisor, a tech's box | the indices of the players who have the tech, and the name not cut to the box |
| 0x005b8330 / 0x005a9d00 | Science Advisor, hovering a tech | the advisor's hint for techs not yet researchable too |
| 0x005ba940 / 0x005ac050, 0x005bbd60 / 0x005ad4c0, 0x005bbe50 / 0x005ad5b0 | Trade Advisor | every living player in its three columns and their counts |
| 0x005b8f40 / 0x005aa820 `open_tile_info` | the tile's info box | the box for a tile the player has not explored, and the tile's coordinates (`x`, `y` in decimal) |
| 0x004ec5e0 / 0x004e3d90 | main screen | foreign units are not hidden from the screen player (the predicate returns 0) |

## Visibility (bit 8)

Bit 8 is "see everything": the map has no fog of war, every unit and city
is drawn, and foreign leaders, cities and units are listed without an
embassy. Its tests are the direct ones of the global and
`has_debug_bit(8)` (0x004edfb3, 0x004f159d, 0x00536a68, 0x0057ced5,
0x0057d45d, 0x0057d7f4, 0x0057f343, 0x0057fa50, 0x0058004d, 0x00582bf6,
0x005c1e2a).

**It changes the game, not only the screen.** The unit pass (0x005366a0 /
0x0052c260) of the general tile search (0x00536b80 / 0x0052c720, the search
object 0x00a69158) counts a unit near the searching player P (the search's
`+0x14`) when `has_debug_bit(8)`, or P sees the tile
(`Leader_is_tile_visible` 0x004af030), or P has contact bit 0x40 with its
owner (0x004f6e70); then `Unit_is_visible_to_civ(P, 1)` (0x005ca190) still
filters invisible units. The bit is global, so with it every player's
search, the AI's too, ignores the fog for ordinary units. The searches
that run this pass:

| Search | Flags | Caller in the rules |
|---|---|---|
| a retreat's tile (0x005ce700 / 0x005bfb60) **[likely: `Unit_retreat`]** | 0x101 | `Fighter_fight` (0x004ac060 / 0x004a53a0) at 0x004ad1d2, after the retreat roll |
| a bombard target (0x005d2140 / 0x005c3510) | 0x2007, 0x2207 | the automatic bombardment of `carry_out_orders` (0x00468fd0, 0x00469e90) |
| a rebase target (0x005d2540 / 0x005c3900) | 0x403 | `City_spawn_unit_if_done` (0x004c0210) |
| an airdrop target (0x005d1fd0 / 0x005c33a0) | 1 | the UI only (0x004e4c90) |

The airlift (0x1002) and precision strike (0x2) searches don't take the
pass. So a game with bit 8 can retreat, bombard and rebase otherwise than
the same game without it: **a golden-master session should not run with
bit 8 set** unless that is what it tests. A save built in debug mode can
have the bits cleared afterwards with `tools/tests/savedebug.py --off`,
which leaves what the commands made.

Nothing else under bit 4 or 8 reaches the game's random generator
(`docs/re/rand.md`): the animations, view centring and redraws that bit 8
adds (the battles' `Sleep(250)` or animation in 0x004a88e0, the moves in
`Unit_move_to_adjacent_tile` 0x005c7a40, `Unit_attack_tile` 0x005c3bf0,
the bombard animation 0x005cfda0, the founding of a city 0x005c1e10,
interceptions in 0x005d5700) take time but draw nothing **[likely, for the
13 branches of `Fighter_fight`: those traced are animation, sound or
sleep]**. `find_nearest_city` (0x005799c0) skips its explored filter with
bit 8, but only 0x005c3710 passes a player (the screen player's, to word a
message); every other caller passes -1.

**Bit 8 alone also gives commands over foreign cities**, without bit 4:

- the main screen's right-click menu (`open_right_click_menu`, 0x004f14e0 /
  0x004e8850, and 0x004f3000) offers a foreign city's items: Zoom to City,
  Rename (`city+0x1e0`), Aerial View, Disorder Report, Change Production
  (0x004e5c10), Hurry Production (0x004f0470), Draft Citizen (0x004bd0a0),
  Conduct Espionage, Contact Governor, the rally points (cursor actions 0x14
  and 0x15, city+0x1d8 and +0x1dc, or all the owner's cities on the
  landmass through 0x004c5520), and Abandon City (0x004f3710, under the
  rule flag `Game+0x24` bit 10);
- a left click on a foreign city (0x004f3bf0 / 0x004eada0, missing from
  Ghidra's export) opens its city screen (`City_zoom_to`), as Enter does;
- on the city screen, a click on a tile (0x00421960 / 0x00420480) works or
  frees it in a foreign city.

The rest of bit 8 is display:

| Function | What bit 8 shows |
|---|---|
| map renderer (0x004caa20, 0x004cc500, 0x004cc7a0, 0x004ca9f0, 0x004cb000, 0x004cc360) | every tile and overlay, no fog |
| unit drawing (0x005dae60, 0x005db380, 0x005c9230, 0x004f8400, 0x004f9e70), `find_visible_unit` 0x004ec6e0 | foreign units everywhere |
| `draw_city_hud` 0x004edeb0, `MenuUnitItem_write_text_to_temp_str` 0x004f08f0 | foreign cities' and units' details |
| `open_tile_info` 0x005b8f40 | the tile's resource |
| the leaders panel (`GCON_Leaders`, 0x0057cd30 to 0x00582b60, 0x005834d0, 0x0057ea50, 0x00580420) | foreign leaders and units without an embassy |
| 0x005d0270 | the MADEAIRDROP message for a foreign airdrop |
| `Leader_create_city` 0x00572730 | the map's redraw for a foreign city founded |

## Not found

- No command places a city, colony, airfield, radar tower, outpost,
  barbarian camp, goody hut, terrain, overlay or resource, or removes one
  (but a foreign city through Abandon City, where `Game+0x24` bit 10 allows
  abandoning), or changes a player's diplomacy, contact or the AI's
  control of a player: no test of bit 4 or 8 is on such a path. The only
  things a command places are units (Shift+F1, and the city screen's Draft)
  and buildings (B). The scenario editor
  (Civ3ConquestsEdit.exe) does these; the game's `EDITORUNIT` and
  `EDITORBLDG` popups (script.txt's "Scenario Editor" section) are its only
  editor commands. A city's culture changes only through what its
  buildings give.
- script.txt has a `DEBUGGOODS` popup (`#xs 500`, no text) that the exe
  never names: no string "DEBUGGOODS" is in it.
- C3X adds a way to turn debug mode on in a game under way (typing
  `debug`, `enable_debug_mode_switch`), which sets bits 4 and 8 without the
  toggle; the original has none.
