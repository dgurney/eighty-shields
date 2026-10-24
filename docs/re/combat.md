# Combat

The battle, the choice of a tile's defender, bombardment and the zones of
control (#110). Addresses are Steam's, then GOG's; names with a class
prefix are C3X's (`docs/research/community-re.md`), as guides only.

## The Fighter

A static object of 0x24 bytes at Steam 0x009e9b48, GOG 0x009c7348, the
`fighter` global of `civ3/overrides.toml`, viewed as `civ3::Fighter`
(`civ3/include/civ3/game/fighter.h`). The map (`map`, 0x009e9b6c and
0x009c736c) starts right after it, which bounds its size: the callers of its
methods pass `mov ecx, 0x9e9b48`, and nothing addresses a byte between
0x24 and the map's start through it.

It has no vtable: `Fighter_begin` (0x004ab470, 0x004a47c0) stores the
attacker at offset 0 and the defender it picks at 4, the direction of the
attack at 0xc and the opposite one at 0x10 (read from the table at Steam
0x0068d68c by the direction), the attacker's place at 0x14 and 0x18, and the
defender's at 0x1c and 0x20. The three bytes at 8 to 0xa are C3X's retreat
and animation flags, not checked here; the byte at 0xb is not known.

| Offset | Field | What |
|---|---|---|
| 0x00 | `attacker` | the attacking unit |
| 0x04 | `defender` | the tile's defender the battle chose |
| 0x08 | `defender_may_retreat` | C3X's name |
| 0x09 | `attacker_may_retreat` | C3X's name |
| 0x0a | `play_animations` | C3X's name |
| 0x0c | `attack_direction` | neighbor_offset's 1 to 8 |
| 0x10 | `defence_direction` | the opposite direction |
| 0x14, 0x18 | `attacker_x`, `attacker_y` | |
| 0x1c, 0x20 | `defender_x`, `defender_y` | |

## The choice of defender

The functions that pick a tile's defender walk its units and keep the best
so far, asking `fighter_prefer_defender` (0x004a7e80, 0x004a12d0, C3X's
`Fighter_prefer_first_defender_1`) of each candidate whether it takes the
best's place. Steam has ten calls of it: in the choice of defender
(0x004a82f0), C3X's `Fighter_find_defender_against_bombardment`
(0x004a8bb0), two functions of the unit (0x005cb840, which stores the
winner's id as an army's `army_top_defender`, and 0x005cba10, twice), three
in 0x004ec6e0, one in 0x00450d10 and one in code at 0x0044cc.. that Ghidra
gives no function. It runs some 1.3 million times over the golden master's
sessions, against a few thousand battles. Every caller reads only `al`
after it.

It is a thiscall of the Fighter that never reads it, with five stack
arguments, popped by its `ret 0x14`: the candidate, its strength, the best
so far (or 0), the best's strength, and a flag that the best's strength must
be above 0 rather than not negative. The strength is the caller's: the
choice of defender computes it from the unit's hit points left, its
defence strength and a percentage bonus (from Steam 0x0042d120, not yet
read). In order:

1. With a best and a candidate's strength above 0, a king (ability 0x1d)
   comes after a unit that is not one: a king never takes a non-king's
   place, and a non-king always takes a king's.
2. A stronger candidate takes the place.
3. Of two strengths of 0, a king takes the place: with the first rule
   passed over for a strength of 0, the king of a tile of units that cannot
   defend is the one that does.
4. Otherwise only equal strengths go on, and only where the best's is above
   0 (with the flag) or not negative: a weaker candidate, or one tied with a
   best of a strength the flag refuses, does not take the place.
5. Without a best, the tie goes to the candidate.
6. Of the tied, the one that carries fewer units (`unit_carried_count`, 0
   for an army, whose units are in it rather than aboard) takes the place,
   then the one with the lower attack strength, then that of the type with
   the lower bombard strength (its type's 0x48), then the one with fewer
   hit points (`unit_max_hit_points`); on a full tie the best stays.

So of equally good defenders the tile sends out the one whose loss costs
least: not a loaded transport, not an attacker, not a bombarder. The
original asks the king's ability and the attack strengths twice each; those
queries read only, and the hand-written one asks once. The two releases'
code is the same but for GOG reading the candidate's strength again from
its argument slot.

The tester's `overrides` suite runs it over the unit queries' worlds
(`tools/recomp/tests/unit_queries.py`): the rival is mostly another unit on
the candidate's tile, else none or the candidate itself, and the strengths
mostly 0 to 2, so that the ties and the strengths of 0 are common; the
worlds' unit types give the king's ability now and then and small bombard
strengths.

## The odds

`fighter_odds` (0x004a7a90, 0x004a0ed0, C3X's `Fighter_get_combat_odds`)
gives the defender's chance of winning a round, out of 1024 and clamped to
1 to 1023: a thiscall of the Fighter that does not read it, with the
attacker, the defender, whether the attacker bombards, and whether the
defensive bonuses are ignored (`ret 0x10`). With A the attacker's strength
(its type's bombard strength when it bombards, else `unit_attack_strength`)
plus what its army adds (`unit_army_bonus(0)`, Steam 0x005cb670), D the
defender's `unit_defence_strength` plus its army's `unit_army_bonus(1)`,
and the two percentages below,

    chance = (D * (100 + defence%) << 10) / (A * (100 + attack%) + D * (100 + defence%))

in 32 bits, the shift and products wrapping, with `idiv`'s divide error on
a sum of 0.

The defence percentage, unless the bonuses are ignored, is the sum of:

- the river's (Steam 0x00579700, `map_river_defence_bonus`): the RULE's
  river bonus where the step from the attacker's place to the defender's
  crosses a river, (-1, -1) for a bombard;
- the buildings' at the defender's place for its owner
  (`building_defence_bonus_at`), for no owner (-1) against a bombard;
- the fortification's: that of the outermost army the defender is in
  (Steam 0x0042d120), or for a land unit fortified (state 1) on land with
  moves left (Steam 0x0046a390), the RULE's fortification bonus (0x10c).

Against a barbarian attacker (player 0) it adds the
`barbarian_attack_bonus` of the defender's difficulty, and 100 more where
its owner has a wonder with flag 4 (the Great Wall). The attack percentage
is 25 where the defender's tile has the attacker's owner's bit in its
`unknown_d4` (Steam 0x004af000, inlined; what the bit means is not known),
the same barbarian bonuses for an attack on a barbarian, and 25 more for an
amphibious land unit with an attack that has not attacked this turn (status
bit 4) or has blitz, attacking from water onto land.

The callers read only `eax`; one of them takes 1024 less it as the
attacker's chance. The two releases differ only in their registers.

## Who can defend

`fighter_can_defend` (0x004a8140, 0x004a1590, C3X's
`Fighter_unit_can_defend`) takes a unit and a place, popping three
arguments. It refuses a unit in an army, a unit that is not a sea unit on
water, a sea unit on land, and any aircraft. A unit with a defence and no
hit points left (`unit_max_hit_points` less its damage, 0 or below) cannot
defend either, and is despawned for the other players of a network game:
`mp_despawn` (Steam 0x00476f70, GOG 0x00474140) of the network object (C3X's
`p_mp_object`, Steam 0x00765300, GOG 0x0074af60) with its id and five zeros.

Its code has the rest of the odds' fortification bonus in it, whose
results it drops: the hit points, a defence strength and, for a fortified
land unit on land, its moves left (the army's fortification too, for an
army it has returned for already). Those read only; the hand-written one
keeps the moves left all the same, whose `unit_max_move_points` asks the
civilization's traits through its vtable, which the tester's worlds log.

## The defensive bombard

`fighter_defensive_bombarder` (0x004a86e0, 0x004a1ae0, C3X's
`Fighter_find_defensive_bombarder`) takes the attacker and the defender
(`ret 8`) and returns the unit of the defender's tile that bombards the
attacker before the battle, or 0. There is none against an attacker
without a defence, or one on land or at sea with at most one hit point
left (a land unit's clamped to 0 to 9999 first, which changes nothing of
that). Of the units on the tile, it skips the defender, the units of an
army it is, those of another unit class than the attacker's, those without
a bombard strength, cruise missiles (ability 3) and those with status bit
0x40, and keeps the first of the strongest bombard strength. Its walk of
the tile's units passes `tile_units_get` a local for the next slot, 4
bytes below the entry esp in Steam and 8 in GOG, which the hand-written one
keeps there.

## Showing the battle

`fighter_shows_battle` (0x004a88e0, 0x004a1cd0, C3X's
`Fighter_check_combat_anim_visibility`) takes two units, either of them 0,
and a flag that skips the check of sight (`ret 0xc`). Without the flag, a
battle where neither unit is the screen player's is shown only if the
screen player sees one of them:

- the debug bit 8 of the game (`Game::debug_bits`) shows everything; a
  network game clears bits 2 and 3 first, each time the code asks;
- the attacker, if the game's preferences for its unit class
  (`game_preferences_for`, Steam 0x005438f0: `Game::preferences`, without
  some bits for aircraft in a network game) show the moves of the screen
  player's enemies' units (0x1000000, by `player_is_enemy_unit`) or of the
  others' (0x800000), and the player sees its tile or has contact bit 6
  with its owner;
- else the defender, by the same preferences, if the player has its bit in
  the tile's `visible` or `visible_too`, or contact bit 6 with its owner.

Then either way, a unit whose class's preferences lack bit 0x400 hides the
battle. The original reads the screen player again before each unit, which
nothing between writes.

## Bombardment

`civ3/game/bombard.cpp`. Each round of a bombard is a draw of
`random_int(1024)` against the defence's chance of winning it, out of
1024 and clamped to 1 to 1023 as the odds' (`(D << 10) / (B + D)`, B the
bombarder's type's bombard strength, D the defence, with `idiv`'s divide
error on a sum of 0); the bombarder wins a round with a draw at or above
the chance. Against a tile, a city's population or its buildings, D is a
base defence times the percentage of the tile's bonuses against a bombard,
`100 + river + buildings` (`map_river_defence_bonus` for no attacker's place,
then `building_defence_bonus_at` for no owner), divided by 100 as `idiv`
rounds, in 32 bits.

`fighter_bombard_roll` (0x004a90a0, 0x004a2460, C3X's
`Fighter_roll_for_bombard`), `ret 0xc`: whether a unit's bombard of (x, y)
wins one round of its type's rate of fire against a base defence of 16;
false for none or a type without a bombard strength. Its one caller is
`unit_destroy_tile_improvements` (Steam 0x005c3710, C3X's), the bombard of a
tile's improvements.

`fighter_collateral_damage` (0x004a9190, 0x004a2550, C3X's
`Fighter_cause_collateral_damage`), `ret 8`: of an attacker that beat a
defender in battle (`Fighter_fight` calls it), the bombard of the city on
the defender's tile, of its buildings in at least one round; else, where
`unit_can_pillage` (Steam 0x005c2400) lets the attacker at the tile, one
round against 16 that destroys its improvements
(`unit_destroy_tile_improvements(0, x, y, attacker's owner)`). Whether it
did either.

`fighter_bombard_city` (0x004a9290, 0x004a2650, C3X's
`Fighter_damage_city_by_bombardment`), `ret 0x10`, of a unit, a city, a
kind and a least number of rounds, which the type's rate of fire raises:

- kind 0, the population: only in a city of more than one citizen, against
  the RULE's citizen defence bonus (0xb4). A hit counts against the
  bombarder's owner in its relations with the city's (Steam 0x0056f450, two
  counts of its relations' record of the victim, unless either's id is 0
  or the victim is itself), removes a citizen (C3X's
  `City_remove_population(1, -1, 0)`), plays the bombard's animation
  outside a network game (Steam 0x005d9eb0, a flag of the hit that it reads
  as a byte), tells either player at the screen POPDESTROYED with the
  city's name, and where the city is on the screen and the screen player
  has explored its tile (`explored`), sets the byte at Steam 0x00a4a9c4
  (`map_redraw` [guess]). A miss plays the animation outside a network game
  and tells either player at the screen BOMBARDFAILED or THEIRBOMBARDFAILED,
  BOMBFAILED or THEIRBOMBFAILED for an aircraft;
- kind 1, the buildings: against the RULE's building defence bonus (0xb0).
  A hit asks the city to lose a building (Steam 0x004c8b40), and if it did,
  counts the attack, plays the animation in any game and ends after the
  screen's check of the tile (by its index, as the map does it). Otherwise,
  or on a miss, it plays the animation of a miss and tells only the
  bombarder's owner at the screen, and nothing at all for a type with the
  special action of collateral damage (`actions[1]` & 0x10080000, C3X's
  `UCV_Collateral_Damage`);
- any other kind does nothing, the one case that returns false.

`fighter_bombard_tile` (0x004aa6f0, 0x004a3a70, C3X's
`Fighter_do_bombard_tile`), `ret 0x10`, of a unit, a direction and a place:
the place, or where it is (-500, -500) the neighbour in the direction of
the unit's, wrapped. In a network game where the network object says the
tile's battle is still being shown (C3X's `mp_check_current_combat`), the
message log (Steam 0x00a20350, its method 0x0055f810) gets the text label
at 0xd88 of the labels (GOG's 0xd84, the one difference of the releases'
code) and nothing else happens. Then, at a city:

- a land or sea unit fights its buildings: D is the city's defence against
  a bombard by land or by sea (Steam 0x004c8270, 0x004c8600, from its
  buildings [guess]) times the tile's bonuses' percentage, over 100, and
  only where it is above 0. The rounds are the type's rate of fire; a miss
  plays the animation and ends. A hit counts the attack and has the city
  lose the building such a bombard picks (Steam 0x004c88f0, 0x004c8a30,
  by the buildings' bombard defence [guess]), which also sets a flag that
  it destroyed none, in the slot of the direction's argument, whose
  address the original passes; it plays the animation and, with a building
  destroyed, tells either player at the screen FACDESTROYED with the city's
  and the building's names and ends;
- an aircraft bombards its population or buildings by a draw of `random_int`
  of 4, 5 or 6 kinds (one more each for more than 4 and more than 8 of
  Steam 0x004aa330's count [guess: of the units it could hit]), which ends
  it unless the kind was neither.

What is left bombards the tile's defender against bombardment (C3X's
`Fighter_find_defender_against_bombardment`, with the bombarder's owner and
whether it has lethal land and sea bombardment, abilities 0x1b and 0x1c).
With none, a city's population or buildings by a draw of 2, else the
animation of a miss. A defender that is neither fortified nor in state 0xf
loses its orders (`unit_set_state(0)`), and the odds of the battle are the
defender's chance (`fighter_odds` for a bombard), halved for a ship in a
city as `(chance + 1) * 0.5f` truncated. Where the screen shows the battle
(`fighter_shows_battle`), the defender's `unknown_1dc` and the byte at
Steam 0x00a4a9d0 (`battle_animating` [guess]) are set around it, and outside a
network game the screen goes to the tile and the animator pauses. Each won
round takes a hit point (the damage clamped to 0 or more), plays the
animation and, shown outside a network game, pauses. At one hit point left,
the attack counts and a defender without a defence, or a land or sea one
the bombarder is not lethal against, keeps it: the rounds end. At none, the
defender dies: a shown death plays its animation (6) or, in a network game,
is queued (below), the bombarder scores the kill (C3X's `Unit_score_kill`)
and the defender is despawned (`mp_despawn` in a network game, C3X's
`Unit_despawn` otherwise). With any hit the players at the screen are told
UNITBOMBARDSUCEEDED or THEIRUNITBOMBARDSUCEEDED (UNITBOMBSUCEEDED and
THEIRUNITBOMBSUCEEDED for an aircraft), else the failures above. The
original reads and writes the despawned defender's memory afterwards, its
owner and `unknown_1dc`, and so does the hand-written one.

The network game's queue of animations is twelve arrays of 0x2000 in the
network object (Steam 0x00765300, GOG 0x0074af60) at offsets 0x2268 (a
started flag, bytes), 0x4268 (the unit's id), 0xc268 (the kind, 6 for a
death), 0x14268 (the player), 0x1c268 and 0x1e268 (bytes), 0x20268,
0x28268, 0x30268 (dwords), 0x38268 (a byte), 0x3a268 (the time,
`timeGetTime`) and 0x7226c. The original inlines the insertion, which some
24 other places do too; the hand-written code has it once
(`civ3/game/animation_queue.cpp`): the entries are those up to the last with a time;
the new one goes before the first not started that is later than now,
moving the rest up in all arrays but 0x20268 (and the started flags), else
after them, and every array gets its values at the new index.

`unit_auto_bombard` (0x00468fd0, 0x004669a0), a method of the unit: the
holder of its bombard target (`holder_at` for no player, by sight), else
the tile's territory; where `unit_check_bombard_target` (C3X's) takes the
target and the unit's owner is at war with that player (`at_war`, indexed
by the territory's byte), `unit_bombard_tile` (C3X's), else
`unit_set_state(0)`. The original's test of a holder of -1 after the
territory never passes, as the territory is a byte.

The golden master's battles session bombards Arbela and an irrigated tile,
and its Marauders' wins cause collateral damage (`tools/tests/golden.sh`).
The tester's worlds are the unit queries' with cities around the unit
(`tools/recomp/tests/bombard.py`): their units' damage small, the
bombarder's type with a rate of fire of 2 to 6 mostly and lethal
bombardment now and then, and the screen mostly its owner's, so that some
defenders die where the screen shows it; `fighter_bombard_tile`'s game is
mostly a network game, for the queue, whose times come from the tester's
memory, and the battle's preferences mostly show the battles of a unit
class. The screen's, the animator's, the units' and the cities' changes are
stubs, whose calls the log compares; the defender's choice is the
original's copy.
## Zones of control

`fighter::apply_zone_of_control` (0x004ae370, 0x004a76b0, C3X's
`Fighter_apply_zone_of_control`, `civ3/game/zone_of_control.cpp`) is the
free attack on a unit that moves from one tile to a neighbour: a thiscall
of the Fighter (read only by the battle's visibility it passes it to) with
the unit, the place it leaves and the one it enters (`ret 0x14`). Its
callers are C3X's `Unit_move_to_adjacent_tile` (0x005c7a40) and Steam
0x005d3180; it runs 2,340 times in the golden master's sessions. In order:

1. A unit without a defence (`unit_defence_strength` 0 or less) passes, and
   so does a land or a sea unit with at most a hit point left
   (`unit_max_hit_points` less its damage, through `clamp_int` to 0 to 9999).
   An aircraft goes on, but meets nothing below.
2. For each of the 8 neighbours of the place it leaves (`neighbor_offset`'s
   1 to 8, wrapped), on the map and next to the place it enters (the
   `map_distance_x` and `map_distance_y` of the two, added and halved,
   is 1), it looks for the strongest attacker, which starts at 0:
   - a sea unit, where the tile is water or has a city: first the city
     there (`city_at`), where the unit is visible to its owner and an
     enemy's to it (`player_is_enemy_unit` of the owner), with the sum of
     its buildings' naval defence (C3X's `City_sum_buildings_naval_power`,
     0x004c8860: the 0xc8 of the buildings it has that its owner's techs
     have not made obsolete, their 0xe0);
   - a land unit, where the tile is land; any other class meets nothing;
   - then, on a tile `map_in_bounds` lets through, the units on it of the
     moving unit's class that exert a zone of control: those with an
     attack, or a bombard that is not a cruise missile's, that are in an
     army, on a fortress (the tile's `has_fortress(0)` at their own place)
     or, of a land unit, in a town with a defence (0x00439a00: a city no
     larger than the RULE's largest town and city, `scenario_city_level_max_size`
     and the dword after it, whose 0x004c8270 is above 0); else those whose type's `zone_of_control` is set. The
     unit must be visible to the owner of such a unit and an enemy's to it.
     Its strength is the greater of its attack and its bombard, and it
     faces back along the step (`path_opposite` of the direction).
   A stronger one takes the place; of equals the first stays.
3. Without one, the unit passes. Else the unit holds out where the game's
   random number of 0 to 1023 (`random_int` of `Game::random`, the one
   draw) is below its chance, D << 14 / ((D << 4) + strength) with D its
   defence, clamped to 1 to 1023 in 32 bits: the odds of a round against a
   defence sixteen times its own.
4. Otherwise it loses a hit point (its damage plus 1, 0 where that would
   wrap). Before that, the attack is shown: for a city, where the city or
   the unit is the screen player's, sound 0x11 (C3X's `play_sound_effect`);
   for a unit whose animation has its byte 0x111 set and whose battle the
   screen shows (`fighter_shows_battle`), the screen turns to the place entered (0x004e8090, not in a
   network game), the animator runs what it has (0x004f7ad0), the unit
   faces the moving one (its animation's `direction`), and, where the
   game's preferences show the battles of both units' classes
   (`fighter_shows_battle` again, without the check of sight), the game
   sets the byte
   at Steam 0x00a4a9d0 (`battle_animating`), plays the unit's fortify
   animation (kind 7) where it is not fortified and its art has one
   (0x00405e90, the art's 0x13c table), then its attack (kind 3), and
   clears the byte and queues the idle kind (1) after it; else it waits
   500 ms (0x004f9020). A network game sends the animations to the others
   instead: the fortify one into the network object's queue, and the
   attack one by Steam 0x0046e220 with `timeGetTime`.

The queue is inlined, as in the bombardment: arrays of 0x2000 in the
network object from 0x2268 on, its entries' units, kinds, players, three
bytes and five dwords more, one of them the times (0x3a268). The entries in
use go up to the last whose time is not 0; the new one goes before the
first that a byte of 0x2268 does not pin and whose time is later than its
own, else after them, and those after it move up one. The dwords at
0x20268 do not move with them (the original's loop leaves that array out),
which the hand-written one keeps.

The original asks some read-only queries twice (a candidate's attack and
bombard, the unit's defence, the neighbour's tile); the hand-written one
asks once. The releases' code is the same but for the frame: the walk of
a tile's units keeps its next slot 0x2c below the entry esp in Steam and
0x30 in GOG, and `neighbor_offset`'s dx and dy are at 0x14 and 0x10 in
both.

## Testing

The tester's `overrides` suite runs these over the unit queries' worlds
(`tools/recomp/tests/unit_queries.py`): the choice of defender's rival is
mostly another unit on the candidate's tile, the odds' defender mostly a
unit around the attacker, and the worlds give the scenario difficulty
levels and the players' difficulties. The river's bonus, the army's bonus,
the game's preferences and the despawn are stubs whose calls the log
compares. The worlds rarely reach the amphibious attack's 25, which
`golden.sh`'s amphibious session does
(`saves/huns_amphibious_marauder.SAV`). A battle sets the attacker's
status bit 2 before it asks for the odds, so in a battle only an
amphibious unit with blitz gets it, which the standard rules have none
of: the session's save gives the Marauder both in its own rules (a
scenario's save holds its PRTO records), and one attacks from a lake.
Otherwise it is for the odds
asked before an attack, which is Steam 0x004adf40's (C3X's
`Fighter_eval_tile_vulnerability`): the battle of a unit against the
defender of a tile, without a fight. In the benchmark game, Zulu Marines
in a Transport at war with Persia, placed in debug mode next to a
Persian Spearman on land and a Persian city, had it asked of them only
against units at sea, by the naval AI's weighing of the water tiles the
Transport may move to (C3X's
`Fighter_eval_tile_vulnerability_in_Unit_ai_move_naval_power_unit`), and
never against the Spearman.

`fighter_shows_battle` has `constants = [0x00800000]`: the preference
bit falls in the image's `.data`, and the tester would relocate it as an
address in its copy of the original.

The zone of control moves a unit of those worlds from its place
(`query-here-x`, `query-here-y`) mostly to a neighbour next to a unit
around it (`query-pass-x`, `query-pass-y`), which the kind makes an enemy
of the unit's class with an attack, now and then a strong one against a
defence of 1, now and then of the screen player's battle, and for a ship
now and then in a city of the world. The units' animations have an art
with a table of animations and the byte at 0x111. Few states still get
past the odds and the game's preferences, so the test has 1024 random
states (`states` in `civ3/overrides.toml`): in a run, some 400 find an
attacker, some 150 lose a hit point and a few reach the animation, none
its second check of the preferences (two stub results with bit 0x400), and
no city's naval defence is above 0 (the worlds' cities are 0x2c bytes, and
their buildings are other memory). The golden master's sessions call it
2,967 times on Steam, 4 of them with an attacker and one with a hit point
lost, unseen. Neither runs the network game's paths (the tester keeps
`multiplayer_state` at the image's 0, and the sessions are single-player
games), so nothing but this reading checks the queue. The tester's whole
network object
(`mp_object` with a size and `apart`, 0x7a270 bytes) has a place of its
own in its relocated data, which is why that region is 1 MiB: the
original reaches the queue's arrays both from the object's address and
from an array's.
