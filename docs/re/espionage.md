# Espionage in Civ3Conquests.exe

The missions of the scenario's nine ESPN records (`docs/re/bic.md`), in
their order: 0 establishing an embassy, 1 investigating a city, 2 stealing a
tech, 3 stealing the world map, 4 planting a spy, 5 stealing plans, 6
propaganda, 7 sabotaging production and 8 exposing a spy. Addresses are
Steam's, then GOG's (`docs/re/gog.md`). **[guess]** marks inference;
everything else is read from the code. The player's fields they use are in
`docs/re/players.md` and `docs/re/diplomacy.md`.

## The espionage objects

Each player holds two (`Player::espionage`, player+0x1848 and +0x1884):
DataIOs of "ESPN" whose record is 0x1c to 0x3b, of kinds 1 and 2. The
kind is tested against each ESPN record's `performed_by` mask (1 the
embassy, 3 investigating and stealing a tech, 2 the rest): kind 1 is the
diplomat's, kind 2 the spy's (the espionage screen's "Diplomatic" and "Spy"
mission types). Their vtables (0x0068ad3c and 0x0068ad20 / 0x0066dc54 and
0x0066dc38) add two slots to the DataIO's five; slot 0x14 says whether
the object can act:

| Kind | Slot 0x14 | It can act where its owner |
|---|---|---|
| 1 | 0x0050e0a0 | has a capital (player+0x2c not -1), knows a tech of flag 1 (`knows_tech_with_flags(1)`) and is not in anarchy (its government not the scenario's transition government, 0x009e65d0) |
| 2 | 0x005b42c0 | has a small wonder of flag 0x80 (`count_wonders_with_small_flag(0x80, 0)` above 0; the Intelligence Agency in conquests.biq) and is not in anarchy |

A mission's record: the owner (0x1c), the chance (0x20, a byte), the
mission (0x24), the kind (0x28), the target city (0x2c) and its owner
(0x30), 0x34, and the cost (0x38).

## Who spies

The AI chooses its missions once a turn in its slot 0x30 (0x00447290 /
0x00445490), for each other player q from 1 to 31 in the game
(`Game::player_bits`) it has contact with (`contact[q]` bit 0). Its
treasury (`gold_key + gold_rest`) is compared with its cities times 16, 32
or 64, plus 1000 / its small wonders of flag 8 (Wall Street in
conquests.biq) where it has any: an AI without one only needs the cities'
share.

- Its diplomat (kind 1), not at war with q, able to act and with more than
  16 a city: without an embassy with q, where q has a capital and the
  embassy's ESPN record allows kind 1, it establishes one, against a
  person (`Game::human_players`) only at a draw of 1 in 64 (`rand_int(64)`
  of 0), against an AI always. Then, against a person alone, with an
  embassy, still not at war and with more than 64 a city, it chooses a
  mission (below).
- Its spy (kind 2), against a person alone, able to act and with more than
  32 a city: without a spy in q and without `unknown_d90[q]`, where q has a
  capital and planting a spy allows kind 2, it plants one at a draw of 1 in
  16 (1 in 4 at war); with a spy there and more than 64 a city, it
  chooses a mission.

So an AI spies on people only, apart from the embassy: in the golden
master's late games no mission ran until #208 gave the AIs at peace with
the person enough gold and hostility.

`sub_00446f60` (0x00446f60 / 0x00445160, `ret 8` with the espionage object
and q) chooses the mission: a draw of `rand_int(n)`, n by its mood toward q
(`player_mood_toward(q, 0)`, slot 0x88, `docs/re/diplomacy.md`, "The AI's
attitude"; the higher, the more hostile): 200,000 for 0, 20,000, 2,000,
200 and 20 for 4, halved at war with q or with `relations[q][4]` (the
spies of q's it caught) above 0. The draw names the mission, which runs
(`sub_00532ff0(mission, q, 0)` on the object) where the object's kind is
in its ESPN record's `performed_by` and q's government is not immune to it
(GOVT `immune_to`, Democracy's propaganda in conquests.biq): 0 and 1
stealing a tech, where q knows more techs (player+0x1a0); 2 the world map,
where its slot 0x5c `(q, 0)` is above 0; 3 the plans; 4 and 5 propaganda;
6 and 7 sabotage; 8 and 9 exposing a spy, where q has one in it
(`spy[it]` of q's). A draw of 10 or more does nothing, so a mood of 0
almost never spies. The AI never investigates a city: only a person does.

A person runs missions from the espionage screen (a city's right-click
menu, "Conduct Espionage"), which calls the same `sub_00532ff0` with the
choices made on it: the target, the mission, the city and one of three
levels of cost. The screen offers only the missions the person's objects
can perform, with the target at peace, the costs the treasury can pay and
a government that is not immune: the start's own messages for a person
who can't pay ("NOTENOUGHGOLD") or a government immune to the mission are
not reached through it.

Propaganda takes the city where at least 3 in 4 of its citizens draw
below a chance: the mission's (30 at the screen's safest level in the
golden master's session), less 5 for each unit in the city
(`count_units_at(x, y, 4, ...)`), 40 in the target's capital and 20 for an
improvement of flag 0x80, plus 10 or less 10 by the city's flags and the
bribery modifier of the spy's government against the target's (GOVT
`relations`), with 20 more for a citizen of the spy's race, at most 95. In
the late games of the golden master's saves it fails everywhere.
