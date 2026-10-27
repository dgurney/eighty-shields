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

A mission's record (`Espionage` in `civ3/include/civ3/game/player.h`): the
owner (0x1c), the chance (0x20, a byte), the mission (0x24), the kind
(0x28), the target city (0x2c) and its owner as the mission is set up
(0x30), 0x34 (-1 from every start), and the cost (0x38).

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

## Starting a mission

These are native in both releases (`civ3/game/espionage_missions.cpp`,
`civ3/include/civ3/game/espionage.h`): the code is the same but for the
frames, GOG's string copies, its percentages of the cost in the level's
popup (in its code, where Steam reads them from the table) and its text
labels' "Gold" (0x578 where Steam's is at 0x57c).

| Function | Steam / GOG | What |
|---|---|---|
| `espionage_start(mission, target, choice)` | 0x00532ff0 / 0x00528ca0 | the start of missions 0 to 8; false for another |
| `espionage_start_embassy`, `espionage_start_planting` | 0x0052e600, 0x0052f4c0 / 0x00524500, 0x005252f0 | against the target's capital at 100 or 50 percent. A person on the screen whose target is itself chooses from a popup among the players in the game with a capital and contact (bit 0) whose government is not immune: without an embassy and at peace, or without a spy in them, each "formal name (cost Gold)"; none gives "ESPIONAGE_NO_EMBASSIES_AT_THIS_TIME" or "ESPIONAGE_NO_CIVS_WITHOUT_MOLES" |
| `espionage_start_investigation` | 0x0052eb00 / 0x005249b0 | only for a person on the screen, at 100 percent, against the screen's city (`choice`) or one chosen from a popup of the target's cities it has explored (the tile's `explored` bit of its id), whose government is not immune, "name (cost Gold)" priced by the city's id; none gives "..._INVESTIGATE_CITY_IMMUNE" |
| `espionage_start_tech_theft`, `_map_theft`, `_plans_theft` | 0x0052f160, 0x0052f310, 0x0052f9b0 / 0x00524fb0, 0x00525150, 0x00525780 | against the target's capital at the chosen level; a person on the screen is told of a government immune to them ("..._IMMUNE", the capital's name and the target's adjective) |
| `espionage_start_propaganda` | 0x0052fb60 / 0x00525920 | an AI's city is its slot 0x68's choice (0x0044c5b0, called directly, `player_ai_propaganda_target`); a person on the screen's, the screen's or a popup's (the cities as for an investigation, priced by their slot); at no level, the chance being the CULT record's `propaganda_chance` that the culture opinion of the two players' cultures (0x005023c0, `culture_opinion`) names |
| `espionage_start_sabotage` | 0x00530130 / 0x00525ea0 | an AI's city is its slot 0x6c's (0x0044c780, `player_ai_sabotage_target`); a person on the screen's, the screen's or a popup's of names alone; at the chosen level |
| `espionage_start_exposure` | 0x00530630 / 0x005263a0 | as the embassy's popup, of names alone and every player in the game with contact; against the target's capital at the chosen level |
| `espionage_choose_level(mission, city, &cost, &chance, choice)` | 0x0052e1e0 / 0x005240e0 | the level: the screen's (`choice`'s second dword), an AI's 1, a person on the screen's from "ESPIONAGE_SAFETY_LEVEL" (the three costs as text parameters); -1 for a person who is not the screen's. Writes the cost at 100, 150 or 200 percent and the chance, 60 for a diplomat and 75 for a spy plus -20, 0 or 10 by the level, at most 95 |
| `espionage_cost(mission, city)` | 0x0052df40 / 0x00523e40 | 0 without the city; else the ESPN record's `base_cost`: plus the city's size (embassy), times it (investigation, propaganda), times the city's owner's techs (player+0x1a0) and the world size's `tech_rate` over 100 (tech), times half the map's width and height (map), alone (spy, exposure), times the owner's units (plans), times the city's shields (sabotage); propaganda adds the base times the owner's treasury halved over the spy's treasury and times the owner's culture over the spy's (either 0 divides by 0). Then plus the distance from the spy's nearest city (`find_nearest_city`, which leaves it in 0x009e5ce4) times the city's level plus one (by `scenario_city_level_max_size`), and the sum scaled by (2 size - the city's citizens of the spy's race + 1) / (2 size + 1) |
| `espionage_set_up(chance, city, unknown_34, cost, mission)` | 0x0052e510 / 0x00524410 | the record: the chance plus the government's level of diplomats or spies (-30, 0, 10, 25), at most 100 (another kind doubles the chance), the city and its owner, 0x34, the cost and the mission |
| `espionage_carry_out()` | 0x00530930 / 0x005266a0 | nothing without the city; a treasury below the cost tells a person on the screen "NOTENOUGHGOLD"; else the cost paid (the treasury split anew, `players::split_treasury`), the mission's outcome run (below) and the message log refreshed |
| `player_choose_espionage(e, q)` | 0x00446f60 / 0x00445160 | the AI's choice ("Who spies") |

The starts other than the investigation's run a mission in a network game
for a person through the network (0x00475a70, `mp_send_espionage`), else
set it up and carry it out. The popups that a person's start with itself
as the target shows are reached by no caller found: the screen passes the
target it chose, and the AI chooses others.

The tables of the levels (0x00689684 / 0x0066c594: 100, 150, 200; then
-30, 0, 10, 25 by a government's level; then -20, 0, 10 by the level) are
read where the original reads them, as an index out of range reads on
past them.

## The outcomes

`espionage_carry_out` runs one of these after the payment, on the
mission's record (`civ3/game/espionage_outcomes.cpp`, native in both
releases; the code is the same but for the frames and GOG's string
copies). Each first draws `rand_int(100)` against the record's chance
(propaganda instead draws for each citizen). "Told" is the spy's person on
the screen, on the game's popup; "the log" the victim's person on the
screen, in the message log. A key the outcome builds in `temp_str` is the
mission's key, with "_EXPOSED" appended where the spy is exposed.

| Function | Steam / GOG | What |
|---|---|---|
| `espionage_establish_embassy` | 0x00530b20 / 0x00526870 | an embassy both ways (`player_establish_embassy`); the spy's person sees the city on a popup of its own with the embassy's picture (0x00b60f18) and its leader's title, the victim's adjective, the city's level and name, then the city (`city_zoom_to`); the victim's in the log ("ESPIONAGE_FOREIGN_EMBASSY_ESTABLISHED"). A failure is silent |
| `espionage_investigate_city` | 0x00530eb0 / 0x00526c00 | the 21 tiles around the city revealed to the spy (`map_wrap_x`, `_y`, `sight_reveal_tile`); told, then the city. A failure is silent |
| `espionage_steal_tech` | 0x00531050 / 0x00526da0 | failed: caught (below). Else at a second draw of 80 or more told it failed; else a tech the victim knows and the spy doesn't, of an era not -1, the first in the TECH records' order: none, told it was unable; one, told it succeeded, then an AI takes the tech of the victim's it values most (`player_best_tech_from`, slot 0x64 called directly; none for -1) by `player_unlock_technology` (or the network's), a person on the screen picks it on the science advisor (`advisors_open(5)`) with the victim's era set to its own meanwhile and the spy, victim and city in 0x00cb6cec, 0x00cb6cc8 and 0x00cb5828 |
| `espionage_steal_world_map` | 0x00531710 / 0x00527470 | failed: caught. Else at a second draw under 80 the victim's map revealed to the spy (`player_reveal_map(spy, 0)`) and told; else told it failed |
| `espionage_plant_spy` | 0x00531b10 / 0x00527870 | where no spy of its was caught there (`unknown_d90[victim]`) and the draw succeeds: `spy[victim]` set, the victim's capital's tile revealed to it, told. Else the incident (below), `unknown_d90[victim]` set, told or the log ("ESPIONAGE_CAUGHT_MOLE") |
| `espionage_steal_plans` | 0x00531e50 / 0x00527bb0 | a success sets the spy's contact bit 0x40 toward the victim (in a network game where either is a person, sent through the network instead), and is exposed at a second draw under 10; a failure is always exposed. Exposed: the log ("..._CAUGHT_STEALING_PLANS", with "_SUCCESS" after a success), then the incident; else the log that the spy was missed. Told the key built, with the victim's leader's pronoun (`player_leader_pronoun`) after a success |
| `espionage_spread_propaganda` | 0x00532290 / 0x00527fc0 | each citizen draws against the chance less 5 a unit in the city (`count_units_at(x, y, 4, -1, 0, -1)`), 40 in the capital, 20 for an improvement of flag 0x80, 10 for status bit 2, plus 10 for bit 1, the bribery modifier of the spy's government against the victim's and 20 for a citizen of the spy's race, between 0 and 95. Three in four won (100 × won / the city's size, which divides by 0 for none): the city captured (`player_capture_city(city, 0, 1, 1)`), and where it stayed the victim's, or lost, its `propaganda_unhappy` at least the citizens won and its happiness recomputed; told, or the log |
| `espionage_sabotage_production` | 0x005326b0 / 0x005283e0 | a success halves the city's shields, but no lower than its order's cost (`city_order_cost`, asked twice where it is the lower), and is exposed at a second draw under 20; a failure is always exposed. Exposed: the log, then the incident; else the log that the spy was missed. Told with the order's name |
| `espionage_expose_spy` | 0x00532b20 / 0x00528800 | nothing without the city or the spy's own capital. Where the victim has a spy in the spy's player and the draw succeeds, that spy is lost (the victim's `spy[spy]` cleared) and the mission exposed at a second draw under 10; else always exposed. As steal plans' after |
| `player_establish_embassy(q)` | 0x00577cd0 / 0x0056b7d0 | `embassy[q]` set; the 21 tiles around q's capital revealed to it, with the map's wrap inlined. False without the capital. The new game's set-up calls it too (0x005ade30, 0x005afa50) |
| `player_spy_caught(spy, by_spy)` | 0x0050c950 / 0x00502cc0 | the incident, on the victim: `relations[spy][4]` (spies caught) plus 1; for a mission of kind 2 the spy's `spy[victim]` cleared; an AI victim declares war (`player_declare_war(spy, 0)`) where its slot 0x8c (`roll_to_declare_war`) says |

The incident and its messages are the same for the thefts of a tech and
of the map: the incident, then told (the capital, the city, the victim's
leader's title and name, "..._FAILURE_CAUGHT"), or the log (the spy's
leader's title, name and noun, "ESPIONAGE_CAUGHT_STEALING_...").

`unknown_d90[q]` marks a spy caught planting in q, after which no spy can
be planted there; the player's turn clears it at one draw in 3
(`docs/re/players.md`).
