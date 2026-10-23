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

Still to hand-write (#123): `sub_004a7a90` (0x004a0ed0, C3X's
`Fighter_get_combat_odds`), `Fighter_unit_can_defend` (0x004a8140,
0x004a1590), `Fighter_find_defensive_bombarder` (0x004a86e0, 0x004a1ae0) and
`sub_004a88e0` (0x004a1cd0, C3X's `Fighter_check_combat_anim_visibility`).
