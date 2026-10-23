# Combat

The battle and the choice of a tile's defender (#110). Addresses are Steam's,
then GOG's; names with a class prefix are C3X's
(`docs/research/community-re.md`), as guides only.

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
