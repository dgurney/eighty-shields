# Combat

The battle's set-up, the choice of a tile's defender, bombardment and the
zones of control (#110). Addresses are Steam's, then GOG's; names with a
class prefix are C3X's (`docs/research/community-re.md`), as guides only.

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
`radar_cover` (Steam 0x004af000, inlined; what the bit means is not known),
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

`fighter_defensive_bombard_damage` (0x004a9ed0, 0x004a3280, C3X's
`Fighter_damage_by_defensive_bombard`, `civ3/game/combat_units.cpp`), a
thiscall of the Fighter with the bombarder and the attacker (`ret 8`), is
the bombard itself: one round, of the bombarder's `fighter_odds` against the
attacker as a bombard without the defensive bonuses, which it wins with a
draw of `random_int(1024)` at or above them. A won round costs the attacker
a hit point (its damage clamped to 0 or more), and at one hit point left
counts the attack against the bombarder's owner (`player_count_aggression`).
Either way the bombarder gets status bit 0x40, which keeps it from bombarding
again (above). The original's loop runs once.

## An army's fighter

`unit_army_fighter` (0x005cba10, 0x005bce60, C3X's
`Unit_select_army_member_for_combat`), a thiscall of a unit with a count of
hit points and a flag of attack (`ret 8`), gives the unit that fights a
round of a battle for an army. For a unit that is no army it is the unit
itself. Otherwise the members are the units on its tile whose container is
the army, counted with what each carries (`unit_carried_count` plus 1), and
the count divides the hit points as `idiv` does (a divide error for none): a
share each, one more for the first ones where it does not divide. The
army's own hit points (from 0 to 9999) come first, then each member in turn
is the best by `fighter_prefer_defender`'s rules, or for an attack Steam
0x004a7da0's (GOG 0x004a11f0, the same over attack [guess]), of a strength
of its attack times its hit points, or of its defence with the odds'
fortification bonus (its army's, or the RULE's for a fortified land unit on
land with moves left) times its hit points over 100; but one that would take
the place of the member before it is passed over, as is that member. The
walk stops at the member whose share is more than the hit points left. Where
the count is not above 0 the original returns the flag's dword, which a
divide error comes before. The count's walk passes `tile_units_get` a local
0x14 below the entry esp, and the fighter's walk one 0x24 below it, which
the hand-written one keeps there.

## The retreat

`unit_retreat` (0x005ce700, 0x005bfb60), a thiscall of a unit with a
direction (`ret 4`), moves it to a neighbouring tile out of a battle; whether
it did. The direction is Steam 0x005f65d0's (GOG 0x005e6d70: its argument
below 9, else the direction of a farther tile), then the next one round and
the one before it, by the image's tables at Steam 0x0068d668 and 0x0068d644
(`direction_next`, `direction_previous`), which it indexes unchecked. A tile
qualifies that is land, without a hut (`Tile::has_goody_hut(0)`), that the
unit may step to (`unit_can_pass_between` of 0) and that no one holds but
its owner (`holder_at` by sight); then Steam 0x00536b80 (GOG 0x0052c720) of
the path finder at Steam 0x00a69158 [guess: the AI's], with 0x101, the
tile, the unit's owner and id, 1, 2, 0 and 0, takes a tile below 0 at once,
else the first that qualified is kept. Without one it returns false.

The screen shows the move where the debug bits show everything (a network
game clears bits 2 and 3 first), the screen player sees the unit's tile, its
owner has contact bit 6 with the screen player (C3X's
`Unit_check_contact_bit_6`), or the screen player has its bit in the
destination's `visible` (the first word by the tile's index, the others by
`tile_at`, which gives the dummy tile off the map) or `visible_by_recon`. Then the
unit's animation (and that of its army's top defender, for an army) is set
to its idle kind, and the move is animated (Steam 0x005c9990 with the
neighbour's index from `map_neighbor_index(..., 9)` and the animation's byte
at 0x111) or, in a network game, queued in the queue of moves at that
`timeGetTime`. The queue of moves is eight arrays of 0x2000 after the queue
of animations (Bombardment, above), at 0x44268 (the unit's id), 0x4c268,
0x54268 (where it moves from), 0x5c268 (the neighbour's index), 0x64268 (the
byte), 0x66268, 0x68268 (bytes it clears) and 0x6a268 (the time), and a
byte at 0x72268 that it sets: before the first entry with a later time,
moving up those as far as the next without a time (past the arrays' end,
where there is none in them), else after the last with a time. Last the
unit loses its orders (`unit_set_state(0)`) and moves (C3X's `Unit_move`).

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
  the tile's `visible` or `visible_by_recon`, or contact bit 6 with its owner.

Then either way, a unit whose class's preferences lack bit 0x400 hides the
battle. The original reads the screen player again before each unit, which
nothing between writes.

## Setting up a battle

`fighter_choose_defender` (0x004a82f0, 0x004a1740) gives the defender a
battle meets at (x, y) (`ret 8`): none off the map, else of the units on
the tile (the walk of `tile_units_get`, whose next slot is a local 0xc below
the entry esp in both releases) those `fighter_can_defend` takes there,
each with a strength of `(fortification + 100) * defence * hit points / 100`
in 32 bits (the fortification of `unit_fortification_bonus`, Steam
0x0042d120, the defence `unit_defence_strength`, the hit points left clamped
to 0 to 9999), and the one `fighter_prefer_defender` takes over the best so
far, from none of strength 0, with its flag that the best's strength be
above 0. After the check the original despawns a unit with a defence and no
hit points left in a network game, as `fighter_can_defend` does; that never
happens, as `fighter_can_defend` has refused it.

`fighter_choose_weakest_defender` (0x004a84e0, 0x004a1910) is the same walk
from a best strength of 1000, which leaves out the units of strength 0 and
asks 0x004a7fe0 (GOG 0x004a1430), the mirror of `fighter_prefer_defender`:
of the units that are not kings, the weaker, and of equals the one that
carries, attacks, bombards and has more. `Fighter_begin` asks it for an
attacker with the special action of a stealth attack (`actions[1]` &
0x10010000, C3X's `UCV_Stealth_Attack`) in a network game only.

`fighter_begin` (0x004ab470, 0x004a47c0, C3X's `Fighter_begin`), `ret 0xc`,
of an attacker, a direction and a candidate defender, or none: the
Fighter's direction and its opposite (`path_opposite`), the attacker's place
and, by `neighbor_offset` (whose results go to the attacker's and the
direction's argument slots), the defender's, wrapped by the map. The
candidate defends where `fighter_can_defend` takes it at that place, else
the choice above. Without a defender it ends there, and in a network game
also for a defender of the attacker's owner. A defender that moves with
the units it escorts (`group_move`) leaves them (Steam 0x005dc2c0 [guess]).
Each may retreat with more move points than a road's
(`unit_max_move_points` against the RULE's road movement rate), neither
where both could, and the defender not on a city's tile. Where the screen
shows the battle (`fighter_shows_battle`, its `play_animations`), the low
bit of the dword at Steam 0x00a4a9cc is set (`battle_shown` [guess]), the two
units' `unknown_1dc`, the animator starts the battle, the main screen turns
to the defender's tile outside a network game, and the animator runs.

`fighter_begin_against` (0x004ab670, 0x004a49c0), `ret 0xc`, of an
attacker, a defender (or none) and a direction, which `Fighter_fight` calls
instead of `Fighter_begin` where it has its defender: the same set-up but
for the choice of defender, the network game's refusal, the release of the
group and the screen's turn to the tile. Its wrapping of the defender's
place is the map's, inlined.

The tester runs the choices over the unit queries' worlds at a place mostly
the unit's own, where its stack is, and the set-ups of a unit of such a
world, a direction and a candidate, mostly a unit of its tile, else none
or itself; the network game is one state in seven of each. The strengths
are small, so that a change to the fortification's percentage or the
weakest choice's start of 1000 would rarely show.

## The battle

`fighter_fight` (0x004ac060, 0x004a53a0, C3X's `Fighter_fight`,
`civ3/game/fight.cpp`), `ret 0xc`, of an attacker, a direction and a
candidate defender, returns whether the attacker won (`al`). Its callers
are the unit's attack (Steam 0x005c4b40) and the network game's (Steam
0x0046c360). In order:

- In a network game, an attacker with an opponent (the unit whose id is at
  its 0x248, which Steam 0x005c1100 and 0x005c1120 set and get through an
  object at 0x22c) sets up against it (`fighter_begin_against`). Otherwise
  `fighter_begin` sets up the battle; in a network game, a defender of the
  screen player out of sight of the main screen (Steam 0x004ef440) has the
  message log tell of the attack, naming the city nearest it
  (`find_nearest_city`, Steam 0x005799c0, of its owner on its landmass) if
  that is closer than 6 moves (the distance it leaves at Steam 0x009e5ce0,
  `nearest_city_steps`), with text label 0xa4, else 0xa0, and the sound
  0x2f, and both units move to their places (Steam 0x005c96e0).
- In a network game, a battle of a player's own units, or against a
  defender whose owner is not the attacker's 0x254 and neither of which has
  hidden nationality (ability 0x11), is not fought here: the host sends it
  for a computer player's units (Steam 0x00473c80), the attacker's
  animation is sent (Steam 0x005dc450), and it returns false. Without a
  defender it returns true.
- The attacker has attacked (status bit 4). A network game forgets both
  units' queued animations (Steam 0x0046e6a0). A fortified defender's
  animation will be its fortification's (7); one with other orders loses
  them (`unit_set_state(0)`) and will be idle (1), but in state 0xf, which
  it keeps.
- The defensive bombard (`fighter_defensive_bombarder`), after
  `fighter_begin` only and for an attacker whose byte at 0x244 is 0: sent
  in a network game (Steam 0x00477710), else shown (the bombarder's attack
  animation, C3X's `Unit_play_attack_animation`, or a pause of 250 ms) and
  fought (`fighter_defensive_bombard_damage`). A network game's attacker
  with that byte set returns false here.
- A shown battle turns the screen to the defender's tile, sets
  `battle_animating`, faces the armies, and starts both units' attack
  animations.

Then the rounds, from the hit points each has left (clamped to 0 to 9999).
Each round, the member of each army that fights (`unit_army_fighter`, the
units themselves for no army) takes its place, with the animations of the
change, and the odds (`fighter_odds`) are asked again where either
changed. A draw of `random_int(1024)` at or above the odds is the
attacker's round: the defender (the army itself, not its member) loses a
hit point, and an attacker with a bombard strength and the special action
of collateral damage (`actions[1]` & 0x10080000) causes it once a battle
(`fighter_collateral_damage`) where it has no attack or the defender's
place has a city. Otherwise the defender's round costs the attacker one.
The loser of a round dies at no hit points: its death's animation, or its
entry in the network game's queue of animations (`mp::queue_animation`),
the winner's score (`unit_score_kill`, with whether it attacked), its
despawn (`mp_despawn` or `unit_despawn`, by the winner's owner), and in a
network game a message to the screen player out of sight (text labels
0x3c and 0x40 to the winner's, 0x44 and 0x48 to the loser's, with the
names of both units and the nearest city to the loser if near). At one hit
point left, with the other above one and a player's unit that may retreat
(`fighter_begin`'s flags), a draw of `random_int` of the other's
experience's `retreat_bonus` plus 50, below its own `retreat_bonus`, ends
the battle: the defender retreats (`unit_retreat`, in the attack's
direction) or, failing that, fights on; the attacker breaks off where it
is. Each counts against the other's owner (`player_count_aggression`). The
attacker wins a death or retreat of the defender. A network game fights
one round a call. A shown battle pauses (`animator_wait`) at the rounds'
changes, by whether the attack's animation has started: a local the
original tests before it first sets it, so that its first value is the
compiler's. GOG's build keeps it in the slot of its copy of the flag of
`fighter_begin`'s call (0x2f0 below the entry esp, which the defensive
bombard tests), which holds that flag then; Steam's keeps it in a slot
that nothing sets before (0x2ef), which holds what earlier code left
there. The hand-written code starts it as that flag in both releases: it
decides only the round pauses, and Steam's value is a leftover of the
compiler's arrangement, not a rule (the tester allows the pauses to
differ, `tools/recomp/tests/known.py`). The defender's kind of animation
for a defender in state 0xf is also a local the original reads unset, at
0x2d4 below the entry esp in both releases, which holds what earlier code
left there; it is kept, as the hand-written code reads it there: the
battle writes it into the defender's animation (its next kind, and its
facing for a fortification), which outlives the battle, which the value
hash covers and by which the animator picks the unit's art.

At the end a shown battle clears the low bit of `battle_shown`, the units'
`unknown_1dc` and `battle_animating`, and sets the main screen's byte at
0x4e94 (`main_screen_redraw` [guess]). Outside a network game, or where the
battle was decided, the Fighter is reset (no units, directions and places
-1, flags 0). The Surface the original constructs on its stack and destroys
again, under its C++ exception frame, is kept, with its calls: nothing else
reads it. Animations' kinds are set through Steam 0x004041d0, which the
tile's `set_resource` shares, on the animation at 0x27c plus 4.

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

The defensive bombard's round, an army's fighter and the retreat run over
the same worlds: the bombarder's round against a unit around it, the
fighter of a world's unit, mostly an army, for 0 to 23 hit points, and the
retreat of a unit in a direction, mostly in a network game and over a queue
of moves of a few entries (`mp-move-queue`, `tools/recomp/tests/bombard.py`),
with the image's tables of directions and the debug bits varied. The
worlds' tiles have the game's `has_goody_hut` in their vtable's slot 0x3c,
which the retreat asks. The path finder, the contact, the move's animation
and the move are stubs whose calls the log compares; the attacker's choice
of Steam 0x004a7da0 is the original's copy. An army's top defender is
mostly one of its units, for the check that only an army's is set to idle.

The battle runs over worlds of the unit queries' whose units are as large
as their animations (`battle-unit`), with a direction and a candidate
defender out of any army or transport and now and then of a faster type
than the attacker's (`battle-rival`), half of them in a network game with
its queue of animations, 2048 random states. The set-up's release of a
defender's group (Steam 0x005dc2c0) is a stub there, which `fighter_begin`'s
test then logs too: its copy followed the random words of the worlds' units
to a fault. In a run some 300 states fight a battle; the defensive bombard,
both deaths, both retreats, the network game's set-up against an opponent
and its messages are reached. Not reached: a network game's death of an
army defender (its queue's player), the fortified defender's facing in a
network game, and the boundaries of a draw equal to the odds or one below
a retreat's limit. The golden master's battles, amphibious, doomstacked and
skirmish sessions fight its battles in single-player games.
