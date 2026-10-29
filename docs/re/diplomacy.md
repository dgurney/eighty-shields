# Diplomacy in Civ3Conquests.exe

The rules between players, as far as the hand-written code goes: the
player's diplomacy fields and the queries that read them
(`civ3/game/diplomacy.cpp`), and contact, war and peace
(`civ3/game/diplomacy_war.cpp`), native in both releases. Addresses are
Steam's, then GOG's (`docs/re/gog.md`). **[guess]** marks inference;
everything else is read from the code of both releases, which is the same
in each of these functions but for the compilers' arrangement of
registers. The player's other fields are in `docs/re/players.md`.

## The player's fields

By other player q (or by a third player e), 32 entries each:

| Field | Offset | Type | What |
|---|---|---|---|
| `at_war` | 0x0d30 | uint8 | not 0 at war with q |
| `embassy` | 0x0d50 | uint8 | an embassy with q: 0x00577cd0, which the embassy mission calls, sets it and reveals the tiles around q's capital |
| `spy` | 0x0d70 | uint8 | a spy planted with q: 0x00531b10 sets it, 0x0050c950 clears it when the spy is caught |
| `contact` | 0x0eb0 | uint32 | bits: 1 contact (`Player::has_contact`), 0x20 counted with the wars by `war_count(1)` **[guess: a war that is not declared yet]**, 0x40 the military map |
| `treaties` | 0x0f30 | uint32 | bits: 1 a mutual protection pact, 2 a right of passage, 4 (below) |
| `alliances` | 0x0fb0 | uint32 | by e: bit p, an alliance with p against e |
| `embargoes` | 0x1030 | uint32 | by e: bit p, an embargo with p against e |
| `cities_on_landmass` | 0x1610 | int32* | by landmass, its cities there |
| `unknown_1614` | 0x1614 | uint8* | by GOOD record (0x60 bytes) and player (3 bytes each): not 0 where it trades the resource with the player |

A deal's items of kind 1 and 2 set treaty bits 1 and 2 (0x0050ca73,
0x0050cb6c / their GOG partners), and their end clears them (0x0050d2de,
0x0050d303). Bit 4 is tested with bit 1 wherever the pact is, but no
instruction sets it: a scan of every write to `treaties` in the Steam exe
finds only those four and whole dwords of other objects' 0xf30 (the
diplomacy screen's at 0x00519559). So only a save can bring it, and the
queries treat it as a second pact.

The other players' fields are read at their own addresses where the
original indexes them by a player: `players_at_war`, `players_embassy`,
`players_spy`, `players_contact`, `players_alliances` and
`players_cities_on_landmass` (`civ3/overrides.toml`).

## The queries

All are thiscall on the player, q a player's index; they return in al but
`embassy_or_spy`, which sets all of eax. "In the game" is a bit of
`Game::player_bits` by the player's `id` (`players_id`), and the loops go
through the players 1 to 31.

| Function (Steam / GOG) | What |
|---|---|
| `player_embassy_or_spy(q)` (0x0050b5a0 / 0x00501910) | an embassy with q while not at war with it, or a spy planted with it: what it may see of q |
| `player_can_sign_pact(q, ignore_alliances)` (0x0050b5e0 / 0x00501950, `ret 8`) | either knows a tech of flag 0x100, it has an embassy with q, its treaty with q has neither bit 4 nor 1, and unless `ignore_alliances` (a byte) neither has an alliance against the other (its `alliances[q]` and q's `alliances[id]` both 0) |
| `player_can_sign_passage(q)` (0x0050b680 / 0x005019f0, `ret 8`, its second argument unread) | either knows a tech of flag 0x200, an embassy with q, no right of passage yet |
| `player_can_sign_alliance(q, e, ignore_wars)` (0x0050b6f0 / 0x00501a60, `ret 0xc`) | an alliance with q against e: either knows a tech of flag 0x400, an embassy with q, no such alliance yet (bit q of `alliances[e]`); unless `ignore_wars`, it or q at war with e, neither allied with the other against e (its `alliances[q]` and q's `alliances[id]` without bit e), and neither with a pact's bits toward e |
| `player_can_sign_embargo(q, e, ignore_trade)` (0x0050b810 / 0x00501b80, `ret 0xc`) | an embargo with q against e: either knows a tech of flag 0x800, an embassy with q, no such embargo yet (bit q of `embargoes[e]`); unless `ignore_trade`, neither trades a resource with e |
| `player_can_trade_maps(q)`, `player_can_trade_communications(q)` (0x0050b8c0, 0x0050b910 / 0x00501c30, 0x00501c80) | either knows a tech of flag 0x8000, or 0x10000. The diplomacy screen asks them for its trade items: the first for a pair of items (0x0043d4b0's table at +0x13ac, **[guess: the world and territory maps]**), the second for an item per third player it has contact with and the other has not (+0x13b0) |
| `player_shares_landmass(q)` (0x0050af60 / 0x00501320) | a landmass on which both have cities, among the map's count of them (`map::continent_count`, whose fields it reads at their addresses, `map_landmass_*`) |
| `player_trades_resource_with(q)` (0x0056a990 / 0x0055e8e0) | q in the game, and a byte of its `unknown_1614` at q not 0 for one of the GOOD records |
| `player_contact_count()` (0x0050ab40 / 0x00500f00) | the players in the game but itself (its index against `id`) it has contact with |
| `player_war_count(with_contact_20)` (0x0050ab90 / 0x00500f50, `ret 4`) | the players in the game but itself it is at war with, or with the flag (a byte) whose contact has bit 0x20 |
| `player_pact_count()` (0x0050ac10 / 0x00500fd0) | the players in the game (itself too) whose treaty with it has bit 4 or 1 |
| `player_alliances_with_count(p)` (0x0050ac60 / 0x00501020, `ret 4`) | the players e in the game that it is allied with p against (bit p of `alliances[e]`) |
| `player_allies_against_count(e)` (0x0050acb0 / 0x00501070, `ret 4`) | the players q in the game that it is allied with against e (bit q of `alliances[e]`) |
| `diplomacy_item_lasts(kind, sub_kind)` (0x0050c9d0 / 0x00502d40, stdcall `ret 0xc`, its third argument unread) | whether a deal's item lasts over turns: kinds 0, 1, 2, 5 and 6, and 7 (gold) of sub-kind 0, a sum a turn; through a jump table of kinds 0 to 10 |

The tester runs them in a production phase's world with the players'
diplomacy (`tools/recomp/tests/city_turn.py`, `phase-diplomat`), toward
another of its players (`phase-other`): embassies, spies, wars, treaties,
alliances and embargoes by player with their by-player copies, cities on
each of the map's landmasses, resources traded and TECH records of the
flags above.

## Deals

A deal is a list of items, each three dwords: a kind, a sub-kind and an
amount (`civ3/game/diplomacy_deals.cpp`, native in both releases, whose
code is the same in each but for the compilers' arrangement). The kinds,
from the jump tables of the item's application (0x0050d224) and end
(0x0050d4a4) and what each case does:

| Kind | Item | Sub-kind | Amount |
|---|---|---|---|
| 0 | a treaty | 0 peace, 1 a mutual protection pact, 2 a right of passage | |
| 1, 2 | an alliance, an embargo | the player it is against | |
| 3 | a map | 0 the explored tiles, 1 those of the territory only | |
| 4 | communications | the player whose contact it gives | |
| 5, 6 | a strategic resource, a luxury | the GOOD record | |
| 7 | gold | 0 a turn, 1 a lump | the gold |
| 8 | a tech | the TECH record | |
| 9 | a city | its id | |
| 10 | a unit | its id | |

The lists are `TripleList`s (`player.h`): a vtable (0x00683b18 /
0x00666ac0), the count of nodes, the first and the last; each node a
vtable (0x00683b1c / 0x00666ac4, its one slot the scalar deleting
destructor), the three dwords, the next and the previous. Their methods:

| Function (Steam / GOG) | What |
|---|---|
| `triple_list_construct` (0x00526500 / 0x0051c800) | empty, and gives itself back; the player's arrays' constructor |
| `triple_list_destruct` (0x00443a40 / 0x00441c60) | the base's vtable, its nodes deleted through theirs (flag 1), empty |
| `triple_list_clear` (0x00443a80 / 0x00441ca0, C3X's `TradeOfferList_clear`) | the same without the vtable |
| `triple_node_construct` (0x00443c90 / 0x00441ea0) | a node of the item, unlinked |
| `triple_list_append` (0x00443b30 / 0x00441d50) | a node from operator new (0x18 bytes) at the end; a failed allocation is linked even so, which writes at address 0x14 |
| `triple_list_remove` (0x00443ba0 / 0x00441dc0) | a node unlinked, deleted and counted out: the node after it, none for none |

0x00443ac0 (not hand-written) is the same as the append at the front, and
0x00443c30 the list's scalar deleting destructor.

### A deal's record

A player's `lists[q]` holds its deals with q (`player.h`). Each deal is a
header node of kind -1 whose sub-kind is the count of the items after it
and whose amount is the turn it ends, the game's turn + 20, then its
items. `player_apply_trade(q, a, b)` (0x0050d4d0 / 0x00503830, `ret 0xc`)
makes one: the header where `a` (what it gets) or `b` (what it gives)
holds an item that lasts (`diplomacy_item_lasts`, which it inlines: the
kinds 0, 1, 2, 5 and 6, and 7 with sub-kind 0), then the lasting items of
`b` alone, whose count it writes into the header; and each item of `b` is
applied by q (`players[q].apply_deal_item(id, ...)`). The deal's two
sides make two calls of it, one on each player (the diplomacy screen, the
AI's negotiations), so that each records what it gives and applies it to
the other.

| Function (Steam / GOG) | What |
|---|---|
| `player_apply_deal_item(q, kind, sub, amount)` (0x0050ca20 / 0x00502d90, `ret 0x10`) | the item that it gets from q, after the game's popup form is fetched: peace (`player_make_peace(q)`); a pact (treaty bit 1, and "MUTUALPROTECTIONPACT" in the message log where neither is the screen's player, q's treaty with it has neither pact bit and the screen's player has an embassy at peace or a spy with either); a right of passage (treaty bit 2, then in a network game with a person among the two the network's message 0x004784f0(id, q, 0x1c, 1), else contact bits 0x1c cleared, and `unknown_db0[q]` 0); an alliance with q against e (bit q of `alliances[e]`, "MILITARYALLIANCE" or, against the screen's player, "MILITARYALLIANCEAGAINSTUS" where q has none against it with it yet and the screen's player sees either; then q declares war on e for the reason id + 0x22 where it is at war with e, else it declares war on e for q + 0x22 where q is); an embargo (bit q of `embargoes[e]`, and the popup "TRADEEMBARGO" to e where e is the screen's player, q has no such embargo yet and not both are at war with e); q's map revealed to it (`player_reveal_map`); contact with sub (`player_make_contact(sub, 0)`); q's export of the resource (`player_record_export`); gold a turn (q's `unknown_e30[id]` += amount) or a lump (q's treasury less it, its own more, each split anew through `timeGetTime` as `player_set_treasury` does, written inline); a tech (`player_unlock_technology(tech, 0, 1, 1)`, after its civilization's noun of q's is noted with the tech at +0xac to +0xf0 where it researches it, as the Great Library notes its gifts); a city of either's (`player_capture_city(city, 0, 0, 0)`); q's unit (a new one of its type and race at its capital, the old one despawned, through the network's message in a network game) |
| `player_end_deal_item(q, kind, sub, amount)` (0x0050d250 / 0x005035b0, `ret 0x10`) | the item of a deal with q ended: peace ends in war (`player_declare_war(q, 0)`) where both are in the game; the pact's and the passage's bits cleared, and the alliance's and embargo's (with "TRADEEMBARGOENDS" to e where it is the screen's player, q's embargo against it still is and not both are at war with it); q's export of the resource ended (`player_erase_export`); gold a turn no longer paid (q's `unknown_e30[id]` less it); a map, communications, a tech, a city and a unit have no end |
| `player_deal_holds(q, kind, sub)` (0x0050a670 / 0x00500a60, `ret 0xc`) | whether a deal with q that still runs (its end after the game's turn) holds such an item; the peace's (0x0050c230) question of the alliances it breaks |
| `player_cancel_pact(q, kind, sub, count_broken)` (0x0050d6b0 / 0x00503a10, `ret 0x10`) | walks its deals with q and q's with it (`players[q].lists[id]`) in step, header by header, to the first of its own that holds such an item: war (`player_declare_war(q, 0)`) where that deal holds peace; else, with `count_broken`, a deal that still ran counted in q's `relations[id][1]`, both headers removed, q's items ended by it (`end_deal_item(q, ...)`) and its own by q, and removed. A deal it skips moves both walks past their counts of items, so that the two lists stay in step only as long as they hold the same deals. The items are read at the walk's node even past a list's end, at address 0, as the original reads them |

`relations[q][1]` counts the deals with q broken while they ran
(`player_cancel_pact`'s `count_broken`; #202's cancellation of every deal,
0x0050a440, counts the same).

### Maps and resources

| Function (Steam / GOG) | What |
|---|---|
| `player_reveal_map(to, territory)` (0x00567300 / 0x0055b3a0, `ret 8`) | for each tile of the map (by its index, the map's coordinates of it, a divide error for a map less than two tiles wide), unless `territory` asks for those of its territory alone (the tile's slot 0x98), those whose `explored` has its bit revealed to `to` (`sight_reveal_tile`); then the sight's redraw flag (`sight_redraw`) |
| `player_can_export(q, good, spare_only, route_war, routed)` (0x0056ab90 / 0x0055eae0, `ret 0x14`) | none for -1; q must know the GOOD's tech (+0x4c, none for -1, never the tech count: `Game::per_tech_1`), and where q is in the game get it from no one in the game yet (no byte pair of q's set at another player); with `routed`, a trade route between their capitals (0x0056aa60, with `route_war`: none at war, no embargo either way, connected cities); then not traded with q yet, and yes with a spare copy, else (unless `spare_only`) with its own in use |
| `player_record_export(q, good)` (0x0056ad30 / 0x0055ec80, `ret 8`) | where it may export it (`player_can_export(q, good, 0, 1, 1)`): a spare copy taken, else its own use of it given up; the trade marked at both, and the receiving byte at q's |
| `player_erase_export(q, good)` (0x0056ae10 / 0x0055ed60, `ret 8`) | where it trades it with q: "LOSTGOOD" with the good's name to q where it is the screen's player and popups are on; the trade cleared at both, and its copy back in its own use, or a spare one if it uses one already |

`unknown_1614` is by GOOD record (0x60 bytes) and player (3 bytes): the
first byte a trade of the resource with the player, or at its own index
its own use of it; the second set at the one that receives it. The
exporter's `unknown_1618`, by GOOD record, counts its spare copies.

The tester runs them in a production phase's world with the players'
diplomacy and their deals (`tools/recomp/tests/city_turn.py`,
`phase-dealer`): each player's lists of deals with the others, now and
then the same deals both ways as a deal leaves them, with the by-player
copies the original reads of another's (`players_lists`,
`players_unknown_1614`, `players_embargoes`, `players_relations_1`),
the resources traded and spare, and the GOOD records' techs; and the
lists' methods on a list of a few nodes (`triple-list`).

## The relations

`relations[q]` (0x01b0, 19 int32 by other player q) count what q did to it.
The start of a turn lets each fall by one at a draw, the tenth by ten, the
fifteenth to 0 (`docs/re/players.md`, "The player's start of turn"). Their
writers name some (a scan of the stores into the array in the Steam exe;
`Player::Relation`):

| Field | Name | Written by | In the attitude |
|---|---|---|---|
| 0 | | `Leader_declare_war` (every declaration: the victim's toward the aggressor) | 4 times; slot `relation_score` reads it both ways |
| 1 | `deals_broken` **[guess]** | 0x0050a440 (a war's end of every deal, counting those still running in the other's `relations[it][1]`), 0x0050d6b0 (a deal broken) | 4 times, at most 8 |
| 2 | | `Leader_make_peace` (0x0050c230) | 8 times, at most 16 |
| 3 | `sneak_attacks` **[guess: the game's sneak attacks]** | `Leader_declare_war` (0x0050bbb0: only where one of the aggressor's units that the victim sees is in the victim's territory, under the victim's right of passage or a threat of 0x200; field 0 counts every declaration) | twice, at most 4 |
| 4 | | 0x0050c950 (a spy caught); `Leader_declare_war` reads it: 0 makes a declaration of reason 0 weigh on war weariness | 4 times |
| 5 | | 0x005c3bf0, `unit_may_declare_war` (0x005c3f50) | at most 10 |
| 6 | | `DiploForm_do_diplomacy` (0x0050fd30) | twice |
| 7, 8, 9 | | the screen's answer to a person's demand (0x00520e50), 0x00517970 | 7 taken off, 8 added, 9 / 10 at most 10 taken off |
| 10 | | `negotiate_with` (0x004411a0), 0x00520a10 | at most 1 taken off |
| 11, 12 | | 0x005c2670 | (12 + 2 × 11) × 16 |
| 13 | `aggression` | `player_count_aggression` (0x0056f450: the victim's toward the attacker, with 14), `player_capture_city`; `Leader_make_peace` halves it | at most 10 |
| 14 | `aggression_now` | the same; cleared at peace and at the start of each turn | at most 10 |
| 15 | | `player_capture_city` | at most 10 taken off |
| 16 | | `city_spawn_unit_if_done`, 0x004f3710, `player_raze_captured_city` | 16 times |
| 17 | `units_lost` **[guess]** | `unit_despawn` (the player of a lost unit's race, toward the owner), `city_remove_population` | added |
| 18 | `threats` | 0x00439f00 (the AI's threat over a person's units in its territory, +1 to the person's toward it) | added |

## The AI's attitude

The player's vtable slots that weigh another player, its answer to a
meeting and its war plans (`civ3/game/attitude.cpp`, native in both
releases, whose code is the same but for the compilers' arrangement of
registers). The higher an attitude, the more hostile.

| Function (Steam / GOG) | What |
|---|---|
| `player_attitude_toward(other, alone)` (slot 0x84; 0x00441ed0 / 0x00440100, `ret 8`, `alone` a byte) | its race's `effective_aggression` (RACE slot 0x20), plus its relations toward other by the table above; one for each unit of its own of other's race (`unit+0x38`); 10 for an alliance of other's against it, an embargo 2 at war, else 10; 5 at war or with contact bit 0x10 (a threat of intruders), else 1 for bit 8 (intruders); other's government not its own: 5 for its race's `shunned_government`, else 1, its own: 5 off for its `favourite_government`; 1 where other's culture (`Culture::total`) is below half its own, 1 off above twice; an embassy 1 at war, else 2 off; 1 off for the same `culture_group`; 5 off for a resource traded, 10 for a pact's bits, 5 for a right of passage, twice `alliances_with_count(other)`; and for each player in the game it is at war with: where other is too, 3, its `relations[other][14]` to 1, `[4]` to 2, `[5]` to 4 and `[13]` to 5 off, else 2 off where other embargoes it. That sum goes through `diplomacy_by_affinity(compare_races(other), sum, 0)`; then for each player q but these up to `Game::unknown_144`, not at war with it while in the game, that it has contact with, `by_affinity(compare_races(q), v, 0)` of q's `relations[other]` 0 to 2, 1 to 2, 2 to 3, 3 to 1, 16 to 8 and 17 to 1 is added. At war a hostility below 0 is 0; unless `alone`, one below 0 is halved toward a stronger other (`unknown_24`). Clamped to ± half the map's height and width |
| `player_mood_toward(other, alone)` (slot 0x88; 0x004428b0 / 0x00440ad0, `ret 8`) | the attitude against a tenth of half the map's height and width, h: 0 below −h, 4 above h, 1 below 0, 2 at 0, 3 above |
| `player_compare_races(other)` (slot 0xa8; 0x00442850 / 0x00440a70, `ret 4`) | the affinity of the RACE records' `flavours` (`flavors_affinity`, 0x00537c00, on the scenario's `flavors`, `docs/re/bic.md`, "FLAV"): 0 to 100, 50 for none |
| `diplomacy_by_affinity(affinity, value, toward)` (0x00442520 / 0x00440750, cdecl, `toward` a byte) | by conquests.ini's FlavorRelationType (0x007652d0 / 0x0074af30, `flavor_relation_type`, 0 to 4, 4 by default) and FlavorRelationPortion (0x006a19a8 / 0x006849b0, its percent / 100, 0.9 by default), which 0x004424b0 reads: the value as a float f, `(1 - portion) × f + portion × s`, truncated (`_ftol`), where s is the affinity a times the value × 0.02, a² × 0.0004 or a³ × 0.000008 (types 0 to 2, `flavor_linear`, `flavor_square`, `flavor_cubic`), or by a's steps (above 60, above 30, below) twice, once or half the value (type 3), or f (otherwise); where `toward` and the value's sign (above 0) disagree, 100 − aᵏ and the steps the other way round. The first three store their product of integers in the third argument's slot, as the original does |
| `player_relation_score(other)` (slot 0x98; 0x00544320 / 0x00539ce0, `ret 4`) | `((relations[other][0] + other's relations[id][0] + 1) / 2) × 8` |
| `player_eight()` (slot 0x9c; 0x00544370 / 0x00539d30) | 8 |
| `player_ai_would_meet_with(other)` (0x00442c00 / 0x00440e10, `ret 4`, al) | yes at peace or with no wait (`unknown_bb0[other]` 0); no with a wait of 5 or more; else yes where its lead in aggression suffered (`relations[other][13]` less other's toward it) per city (at least 1) reaches the wait |
| `player_would_yield_to_demand(other, amount)` (slot 0x90; 0x00442c80 / 0x00440e90, `ret 8`, al) | no at a mood of 4; else the amount added to `unknown_c30[other]` where the sum stays above 0 |
| `player_roll_to_declare_war(other)` (slot 0x8c; 0x00442940 / 0x00440b60, `ret 4`, eax 0 or 1) | the race's aggression, 2 off for a government's `war_weariness` of 2, 1 for 1; by the mood: 0 the players in the game less 1 off, 1 one off, 3 one more, 4 the players less 1 more; its lead in aggression per city off where above 0; a draw of `0x20 - other.unknown_24` (outside a network game; in one half of that rank off 0x20); at least `0x20 - unknown_24` |
| `player_cannot_plot_war_against(other)` (0x0043af90 / 0x00439410, `ret 4`, al) | yes with a wait or treaty bit 4; no where other is a person of rank 31 (the strongest); else a draw of 1 + 2 for each war in the game they share + 2 for a pact + twice `alliances_with_count(other)` other than 0. The original keeps the treaty, then its pact's bit, in its argument's slot |
| `player_war_target_value(other)` (0x0043b090 / 0x00439510, `ret 4`) | twice the players in the game plus other's rank less 0x20; where it has a capital, 0x40 over `unknown_009e5ce4` after `find_nearest_city` of other's from it (on the capital's landmass); 1, 2, 4 or 8 for a mood of 1 to 4; 4, 2 or 1 where other's offensive and defensive units (`units_by_strategy[0]` and `[1]`) per city are 0, 1 or 2; 1 for other in the transition government (anarchy); doubled where other is a person of rank 31 with more than twice the points (`unknown_28`) of the second (`Game::players_by_rank[30]`); three quarters for a resource traded; two thirds for each war they share; halved without a shared landmass, for a pact of other's with anyone, and for a pact's bits between them; over 1 + `alliances_with_count(other)`, and over 1 + its lead in aggression per city where above 0 |
| `player_ai_choose_war()` (0x0043b360 / 0x004397f0) | of the players in the game but itself that it has contact with and is at peace with and may plot war against, the best `war_target_value` above 0: contact bit 0x20 toward it (which `war_count(1)` counts with the wars) and its slot 0x44 with 1 |

`Leader_begin_turn` calls the meeting's answer and the war's choice
directly (`civ3/game/player_turn.cpp`). The tester runs these in the world
of the start of a turn with the relations, waits, grudges, cultures, ranks,
points, units by strategy, races and two RACE records they read
(`city_turn.py`, `phase-negotiator`), the scenario's flavours and the game's
players by rank, toward another of its players (`phase-other`); the
player's slots they call are callbacks. The attitude's test leaves out
64-bit precision, which the double model lacks (`tests/known.py`): there
one state's sums truncate apart, as the recompiled original's do.

## Contact, war and peace

`civ3/game/diplomacy_war.cpp`, native in both releases, whose code is the
same but for the compilers' arrangement of blocks and registers (GOG's
peace tests the third player's place in the game before it loads the unit
list's last index, Steam's after). All are thiscall on the player p, q
another player's index. "Human" is a bit of `Game::human_players` (Game+0x64)
by the player's `id`, "in the game" one of `Game::player_bits` (+0x68). The
network's calls (`mp_send_diplomacy(from, to, kind, flag)`, 0x004784f0 /
0x00475670, on the network object: kind 1 contact, 2 the AI's contact bit,
0x3e war) take the place of a change in a network game
(`is_multiplayer`) where either is a person; the network then makes it on
every machine. `Unit_confirm_war` (0x005c40e0 / 0x005b5790), the sixth
function of #202, was hand-written before as `units::confirm_war`
(`civ3/game/unit_move.cpp`): it is where a pact's war is declared, with
the reason of the pact's other member plus 2.

| Function (Steam / GOG) | What |
|---|---|
| `player_check_contact(q)` (0x005674c0 / 0x0055b540, `ret 4`) | the production phase's check of a meeting (`docs/re/players.md`). Where p is an AI and q a person, q's check toward p instead. Else, over the unit list: a unit of q (as p sees its owner: none for one of hidden nationality, ability 0x11, of another) that p sees (`unit_is_visible_to(p, 0)`) on a tile p sees (a bit p in the tile's three `visible` words or `visible_by_recon`, read through `map_tile` and three `tile_at`), or a unit of p's (as q sees it) on a tile any of whose nine neighbours (`neighbor_offset` 0 to 8, x wrapped by `map_wrap_x`, y as `map_wrap_y` inlined, on the map) is q's territory. Any such unit (the loop goes on to the end) makes contact, `make_contact(q, 0)` |
| `player_make_contact(q, local)` (0x0050b960 / 0x00501cd0, `ret 8`, `local` a byte) | closes the advisor where p is the screen's player; nothing for q of 0 or less, p itself or contact already. Contact (bit 1) both ways; on the side of each that is an AI, contact bit 2 **[guess: the AI's wish to meet the other, which `player_begin_turn` turns into an audience]**. Unless `local`, through the network as above. Between an AI and a person, the AI's `unknown_b30[person]` is set to 0x20, the wait before it meets the person |
| `player_declare_war(q, reason)` (0x0050bbb0 / 0x00501f20, `ret 8`) | nothing for q of 0 or less, p itself, or at war already. `make_contact(q, 0)` first. Where p has q's right of passage or q's threat of p's units in its territory (`players[q].unknown_db0[p]`) is 0x200 or more: one unit of p's (as q sees it) that q sees (`unit_is_visible_to(q, 0)`) in q's territory adds 1 to q's `relations[p][3]`. Then q's `relations[p][0]` + 1; `at_war` both ways (or through the network, kind 0x3e, both ways); else contact bits 2 to 0x20 (`& ~0x3e`) cleared both ways; `unknown_db0` cleared both ways. For reason 0 where p's `relations[q][4]` is 0: by p's `mood_toward(q, 0)` (slot 0x88), 60 (mood 0) or 30 (mood 1) more of p's war weariness toward q (`unknown_cb0[q]`), and 30 less of q's toward p, whatever the mood. q, an AI, sets its `unknown_bb0[p]` to slot 0x98's `relation_score` inlined, `((players[p].relations[q][0] + q's relations[p][0] + 1) / 2) * 8` (the first read through q's `id`); p, an AI, to its slot 0x98. Their deals end (`cancel_deals(q, 1)`), the trade network is recomputed for both, the resources too. The screen's player is told: neither, but with an embassy at peace or a spy with either, `SUMMARY_DECLARE_WAR` (p's formal name, q's noun); else by the reason: 0 or 1, to q, `SUMMARY_THEY_DECLARE_WAR_ON_US` (p's noun); 2 to 0x21, `MUTUALPROTECTIONOURWAR` to p (q's and the ally's formal names) or `MUTUALPROTECTIONWARONUS` to q (the ally's noun, p's); 0x22 and above, `MILITARYALLIANCEOURWAR` to p (the ally's formal name, q's) or `MILITARYALLIANCEWARONUS` to q (the ally's noun, p's); the ally being player reason - 2 or reason - 0x22. Then each player k 1 to 31 in the game but p and q: k declares war on q with reason p + 0x22 where p is allied with k against q (bit k of p's `alliances[q]`), else on p with reason q + 0x22 where q is allied with k against p. Last q's landmasses recomputed (0x0044a3b0), p's slot 0x44(1), q's cities' method 0x4c (0x0044a690, the slot 0x48's code, called directly) where q is an AI, and p's slot 0x48 where p is one |
| `player_cancel_deals(q, count)` (0x0050a440 / 0x00500830, `ret 8`, `count` a byte) | the end of the deals between p and q (`player_end`, the war): while q's list of deals with p (`players[q].lists[p]`) and p's with q (`lists[q]`) both have a node, each list's first deal (a header node of kind -1, its count of items and its last turn) is removed (0x00443ba0), then its items, each ended (0x0050d250: p's end of q's items with q, q's end of p's with p) and unlinked by hand and deleted. With `count`, a deal of p's with items whose turn is still to come adds 1 to q's `relations[p][1]` |
| `player_make_peace(q)` (0x0050c230 / 0x005025b0, `ret 4`) | nothing for q of 0 or less, p itself or not at war. `aggression` (`relations[13]`) of each toward the other halved (rounded toward 0) and `aggression_now` (14) cleared; at war no more both ways; a side mobilized (`mobilized` 1) is so no more, with its gains recomputed (`player_recompute_gains`); q, an AI, sets its `unknown_bb0[p]` to 8, p, an AI, to its slot 0x9c (8); the trade network and resources recomputed; `MAKEPEACE` (p's formal name, q's) to a screen's player who is neither and has an embassy at peace or a spy with either. Then each player k 1 to 31 in the game but p and q: the deal of an alliance p has with k against q is broken (`player_cancel_pact(k, 1, q, 1)`, 0x0050d6b0), counting 1 in k's `relations[p][2]` where it still runs (0x0050a670(k, 1, q)), else that of one q has with k against p, the same way on q's side. And where p has a pact (treaty bit 1 or 4) with k and k is at war with q, a military unit of q's (as k sees it) that k sees (`unit_is_visible_to(k, 1)`) in k's territory breaks p's pact with k (`player_cancel_pact(k, 0, 1, 1)`, counting in k's `relations[p][2]` where it runs, 0x0050a670(k, 0, 1)); and the same with p and q's roles swapped. A military unit here: an attack or defence above 0, or a bombard (with or without ability 3), or ability 0x10. Last q's landmasses recomputed, p's slot 0x44(1), q's end of its deals (`expire_deals`, the slot 0x70's code, called directly) where q is an AI, and p's slot 0x70 where p is one |

The relation fields these change ("The relations"): 0, every war declared
on the player; 1 (`deals_broken`), the deals with it that a war broke
while they ran; 2, the alliances' and pacts' deals with it a peace broke
while they ran; 3 (`sneak_attacks`), the wars it declared while its units
were in the other's territory (0 counts every declaration); 4, read here only: 0 makes a declaration of reason 0
weigh on the war weariness **[guess: provocations]**; 13 (`aggression`) and
14 (`aggression_now`), which the peace halves and clears. The war weariness toward a player is `unknown_cb0`;
`unknown_bb0` is set to a grudge **[guess]** by both; `unknown_db0` is the
threat of the other's units in its territory (`player_begin_turn`).

The other's fields are read where the original indexes them by a player at
the players_ globals of the first player's: `players_relations_0` to `_3`,
`_13` and `_14`, `players_unknown_b30`, `_bb0`, `_cb0`, `_db0`,
`players_lists`, `players_at_war`, `players_contact`, `players_alliances`,
`players_mobilized` and `players_id`; the peace reaches the third player's
`at_war[q]` and `relations[q][2]` through pointers from the players' array
itself, as the hand-written code does through the third's address.

The tester runs them in a production phase's world with the players'
diplomacy, units and deals (`city_turn.py`'s `phase-reviewer` and
`phase-diplomat`, whose deals' lists are those of the first four players to
each other, with their copies at `players_lists`), toward another player
(`phase-other`), the reasons 0 to 4 and 0x22 to 0x24, and the screen's
player one of the first four. A function that calls itself (the war, the
check of contact) reaches its own stub there, as its direct call does.

## The AI's value of a deal

`civ3/game/diplomacy_value.cpp`, native in both releases: the AI's answer
to a deal (the player's slot 0x94) and its values of each kind of item,
which its own proposals (#206) use too. Every value is a count of points
times 20; "for an AI" and "for a person" are by `Game::human_players`
and the player's id. Divisions are the original's, toward zero, and a
divisor of 0 traps as its `idiv` does.

### The values

| Function (Steam / GOG) | What |
|---|---|
| `player_peace_value(q)` (0x0043ac30 / 0x004390a0, `ret 4`) | at peace with q, `0x20 - unknown_24` (its distance from the top of the power ranking); at war, more: `relations[q][13] * 8` over both players' cities, q's cities per city of its own (at most 4), its wars (`war_count(0)`), its government's `war_weariness` (1 or 2 more); for each landmass on which q's `unknown_1608` names a city of its own, 1 for q's units (`combat_occupier_at(x, y, id, 1)`) on that landmass among the 24 tiles around the city, 2 where one is among the 8 next to it, and where none of its units defend the city (`count_units_at(x, y, 6, -1, 0, -1)`) the whole doubled (next to it) or by 3/2 (further), or else 1 where q has cities there; halved for an alliance against q (`alliances[q]` not 0) and again for any pact. The 24 tiles' offsets come from `neighbor_offset`, through locals at -8 and -4, wrapped once where the map wraps |
| `player_pact_value(q)` (0x0043a1e0 / 0x00438650, `ret 4`) | q's rank plus the players in the game (`count_bits(player_bits)`) less 31, times `pact_count()² + 1` and `war_count(0)² + 1`, both its own (the original asks each twice); for an AI scaled by its attitude (`diplomacy_by_affinity(100 - compare_races(q), v, 1)`, "The AI's attitude"), for a person times `relations[id][2] * 4 + 1` of the third player of pacts (below), 16 times more where that is q |
| `player_passage_value(q)` (0x0043a2e0 / 0x00438740, `ret 4`) | without a pact with q (treaty bit 4 or 1) or an enemy in common: `(q's rank + players in the game - 32) / 4 + 1`, plus q's cities × 4 over the distance between their capitals (the larger of the two axes' distances less half of (their half-sum less the smaller, plus 1), 1 without both capitals); with one, none, but a person computes it where it has a third player of passage. For an AI scaled by its attitude, for a person times `relations[id][3] * 4 + 1` of the third player of passage, 256 times more where that is q |
| `player_alliance_value(q, e)` (0x0043a540 / 0x004389a0, `ret 8`) | `2 × (q's rank + players in the game) - 63`, plus 64 over the distance `find_nearest_city` leaves (`unknown_009e5ce4`) from its capital to e's nearest city on the capital's landmass, plus 1, 2, 4 or 8 for its mood toward e (`mood_toward(e, 0)` of 1 to 4); at war with e, plus the war's balance (`relations[e][13]` less e's toward it) per city where positive; at peace with e, halved, quartered with a resource trade with e, halved for each enemy in common with e, without a shared landmass, for e's pacts and its own pact with e, then divided by its alliances with e (`alliances_with_count(e) + 1`) and by the war's balance per city plus 1. For a person times the third player of pacts' regard, 16 times where it is q; no attitude for an AI |
| `player_embargo_value(q, e)` (0x0043a840 / 0x00438cb0, `ret 8`) | at war with e while q is not: a quarter of the values to e (`strategic_value` or `luxury_value(good, 1, 0)` by the GOOD's type) of each tradable resource (type 1 or 2) that e could get from q (`player_can_import_from(q, good, 1, 0, 0)`, on e) and does not import |
| `player_communications_value(q)` (0x0043a130 / 0x004385a0, `ret 4`) | 20 × (q's cities + 2) and 20 for each tech q has more (`unknown_1a0`, **[guess: its count of techs]**), divided by the players in the game that both it and q have contact with where more than one |
| `player_strategic_value(good, offered, received)` (0x0043d150 / 0x0043b540, `ret 0xc`) | none where `offered` and it has the resource (with `received`, uses a copy it receives, 0x0056a7c0; else imports it); else a point for each of the 13 TFRM records (whatever the count) of a tech it knows that needs it, each improvement (`player_can_build_improvement(b, 1)`) and unit (`player_can_build_unit(u, 0, 0)`) it can build that needs it, plus their tech's era where it is its own era (and a land unit's 1 more); times its cities / 3 + 1, plus twice the players in the game less those that have it (`map_resource_count`) less 1 where positive |
| `player_luxury_value(good, offered, received)` (0x0043d360 / 0x0043b730, `ret 0xc`) | none as above; else of its luxuries imported, counted to 11 (and the one offered without `received`), the happy faces one more brings (`marketplace_luxury_faces`, less 1) times its cities with a marketplace (BLDG flag 0x400), plus its cities, plus the players lacking it as above; halved, rounding up |
| `player_city_value(id)` (0x0043a940 / 0x00438db0, `ret 4`) | none for no city; its citizens of the player's race squared (`city_count_citizens_of_race`, asked twice) plus its size squared, times 10; 100 for each tile of the 21 around it whose resource is a luxury or strategic; 200 for each of its improvements of BLDG flag 4 whose government is none or the player's and whose obsoleting tech it does not know; doubled while it has fewer than twice its optimal cities |
| `player_unit_value(id)` (0x0043ab20 / 0x00438f90, `ret 4`) | none for no unit; its cost (`player_unit_cost(type, 1)`), by 2/3 for a unit of the player's race while it runs a deficit with no spare support, a research left, taxes above science and its research's turns above the RULE's minimum, else by 3/2 for another race's; 4 times that where the unit's owner is an AI |
| `player_tech_to_make_up(q, tech, have, want, over)` (0x0043c070 / 0x0043a4a0, `ret 0x14`) | where all three pointers are set and `*have < *want`: of the techs q has (`players[q]`'s) and it can research and q would trade (slot 0xa4), the one whose value (`tech_value(t, 0, 0)`) is the largest within `*want - *have`, or with `over`, where none is within, the smallest above; it goes to `*tech` and its value is added to `*have` |
| `player_third_of_relation_1/2/3(other)` (0x0050ad20, 0x0050ade0, 0x0050aea0 / 0x005010e0, 0x005011a0, 0x00501260, `ret 4`) | of the players 1 to 31 but itself, up to `Game::unknown_144`, that `other` has contact with (or is) and is not at war with or that are out of the game, the one whose `relations[id][k]` toward it is the largest and positive, for k = 1, 2, 3: in the first other's own wins a tie, in the other two other's own counts 4 times. -1 for none |

The relations ("Contact, war and peace"): field 1 is
`Player::deals_broken`, 2 the alliances' and pacts' deals that a peace
broke while they ran (not named yet), and 3 `sneak_attacks`, so that the
third player of passage is the one with the most sneak attacks on it.

### The answer

`player_consider_trade(theirs, ours, q, random_adjust, by_attitude,
unchecked, no_city_gift, shortfall, lasting_shortfall, third)`
(0x00442cd0 / 0x00440ee0, `ret 0x28`): the three out pointers are cleared
where set; without both lists, 0x26. The items of `theirs` (what q gives)
are valued by the AI's own values toward q, those of `ours` (what it
gives) by q's values toward it (on `players[q]`; q's maps and techs by
the AI's own functions of slots 0x5c and 0x54, 0x0044b4b0 and 0x0044ab10,
called directly). A map's world map (0) is worth less the territory map
(1) where both are in, gold a turn 18 a gold (`(gold × 180) / 10`), up to
what the payer can spare (a person's income, an AI's above a gold a
city) where not `unchecked`, a lump its amount, a tech nothing unless q
would give it, a city and a unit their values to both. Each item that
lasts (`diplomacy_item_lasts`) adds to the lasting sums too. Without
peace in the deal, what it gives is adjusted (0x0043a000, with
`random_adjust` and `by_attitude`: a draw and its attitude). An item
either side cannot sign (the queries of a treaty, alliance or embargo,
unless it holds one already), a resource of ours without a spare copy or
gold a turn of ours beyond what it can spare (both unless `unchecked`)
refuse it. Then:

| Answer | When |
|---|---|
| 0x28 | refused (above); gold a turn or a lump both ways, unless in a single-player game q is the screen's player and it is not; a city in a deal of peace with more than one item each side or while not at war; a city without peace when what it gives is worth anything, or with `no_city_gift` |
| 0x2a | without peace, with lasting items worth something and what it gives worth more than its lasting part: the third player of trades (by q), when that is itself (the value it gives multiplied by that player's `relations[q][1] * 4 + 1` first, whoever it is); and as the last check below |
| 0x24 | its side worth what it gives or more |
| 0x25 | worth more than 7/8 of it |
| 0x26 | worth more than half |
| 0x27 | less, unless the deal has a pact or an alliance and a third player of pacts (0x2c), a passage and a third player of passage (0x2b), or the case of 0x2a |

The third player of an answer goes to `*third`. `*shortfall` takes its
side's value less what it gives, and `*lasting_shortfall` the lasting
parts' difference. The diplomacy screen's advisor reads the answer
("DIPLOADVICETRADE_DEAL_ACCEPT" to "..._TOTALREJECT", 0x00521360).

The tester runs them in a production phase's world with the players'
diplomacy and what the values read (`tools/recomp/tests/city_turn.py`,
`phase-valuer`): 13 TFRM records, the BLDG and PRTO records' techs, the
players' cities by landmass, counts of techs, ranks, capitals, spare
resources and relation fields 1 to 3 and 13 at their by-player copies
(`players_relations`), and a deal's lists (`trade-list`); the AI's
adjustment of values, its values of maps and techs and the resource tests are stubs
(`gen_overrides.STUBS`). The answer is checked in the golden master's
sessions by the shadow check too.

## The AI's negotiations

What the AI starts (`civ3/game/ai_diplomacy.cpp`, native in both releases):
the player's slots 0x70 to 0x80 and 0xa0, and the proposals, demands and
warnings that they and the start of its turn (`player_begin_turn`) make.
The code is the same in both releases but for the compilers' arrangement;
GOG's frames of the proposals are smaller, and the code calls below the
smaller of the two (`propose_depth` and the rest). The items' values are the value of a deal's (#205, above):
peace, the pact, alliances, embargoes, communications, resources and the
tech that makes up a deal (`tech_to_make_up`), called natively; the
adjustment of a value (0x0043a000), the maps' and techs' values and the
makeweight of gold (0x0043c180) stay calls of the originals.

| Function (Steam / GOG) | What |
|---|---|
| `negotiate_all` (slot 0x80; 0x00441120 / 0x0043f370) | `negotiate_with` each AI in the game it has contact with, from the one after the game's turn modulo `Game::unknown_144` (read again after each; 0 divides by 0) |
| `negotiate_with(q)` (slot 0x7c; 0x004411a0 / 0x0043f3f0) | at peace only. Resources first, one each way a round while either side has one to export (0x0056acf0) that the other lacks, the exporter's best valued (strategic 0x0043d150, luxury 0x0043d360); a side with none gives gold 1 a turn where the other already trades a resource both ways with it (0x0056a9f0); both apply the deal. Then rounds while one trades: the tech each has and the other can research that it would trade (slot 0xa4) and values least, communications each lacks (valued by the side that gains), the gap made up by the side that gives less with its map (sub-kind 0), a lump of gold up to its treasury, then gold a turn up to its income less one (over 20 turns); a deal where each side's value is within the difficulty's margin (`DIFF+0x70`, 0x00445850) of the other's: relation 10 up both ways, the techs ("Tech traded" to the debugger; in a network game the host sends them and the round ends), the maps revealed, the gold moved (both treasuries split anew), the gold a turn applied as a deal, and contact made with each third player the other knows. Last both reveal their territories' maps where they can trade maps |
| `propose_treaties(q)` (slot 0x78; 0x004401d0 / 0x0043e470) | at war, unless either waits (`unknown_bb0`): peace with a chance of 1 in a sum less one of 4 × each's alliances against the other, cities short of twice the optimal, fewer than two wars, a rank in the bottom half, relations 13 within half of each other, war weariness of their governments (or `unknown_cb0` under 60), a shared landmass, a city of the other's on each capital's landmass (`unknown_1608` by landmass), both civilizations' aggression, less one for `Game::flags & 0x16`; the side that values peace less (0x0043ac30) pays the gap from its treasury and slot 0xa0 follows. At peace, unless its mood toward q is 4: a right of passage a quarter of the time; a pact where neither has two (1 in 16), with a right of passage put first in the deal where it can sign one; for each third player at war with it and not with q, whom q knows: two draws of a half choose an embargo or an alliance and whether to try it, where both are in the mood toward the third and (for an alliance) q does not wait toward it. Each where it values the treaty more than q but not beyond q's value and twice its treasury, and pays q the gap up to its treasury |
| `expire_deals` (slot 0x70; 0x0043c340 / 0x0043a790) | its record of each deal toward k beside k's toward it (`players_lists`): one ends where its turn has come and one side gives nothing, or between AIs once its turn has passed where slot 0x38 says so; each item ends on its side (0x0050d250), but a peace between two players in the game, which stays with the rest of that side; in a network game the host's or the screen's machine sends it (0x00478b80). Toward a person once the turn has passed, the AI weighs the deal again (slot 0x94): unless it holds peace (then where either side holds more) and the answer accepts it (0x24) without `Game::preferences & 0x8000000`, every item ends and the person is offered it anew (kind 0x20, or 5 where the AI refused it as it was) or peace again (kind 6), through the hotseat queue, the diplomacy screen or the network's pending deal; the person's other deals wait for the next turn |
| `make_alliance_peace(q)` (slot 0xa0; 0x0043fec0 / 0x0043e160) | in a scenario of alliances (the game setup's, 0x005f1c30): peace between each two players at war of different alliances among its own and q's (alliance 0 only for itself and q): both asked the value of peace, their `unknown_bb0` toward each other cleared, both apply a deal of peace |
| `hold_meeting(q, propose)` (slot 0x74; 0x0043fd30 / 0x0043dfd0) | the meeting that contact bit 2 asks for. With a person: with `propose`, a proposal, else the warning where its units came in (contact bit 4); without, the screen's greeting (mode 0) and outside a network game a wait of 0x20 (`unknown_b30`). With an AI: bit 2 cleared both ways (sent in a network game), then `negotiate_with` each way |
| `propose(q, forced)` (`player_ai_propose_trade`, 0x0043b5a0 / 0x00439a10) | a proposal to a person: a luxury, a tech, a map of sub-kind 1, of sub-kind 0, then communications, the first that can be made, and unless forced with chances of a half, a quarter, a third and a half (and a draw that changes nothing before communications); the screen's kinds 0xf, 0xe, 0x12, 0x12 and 0x14 (1 where forced), through the hotseat queue, the screen or the pending deal, then a wait of 0x20. #198 named it `player_ai_make_demand` |
| `propose_luxury`, `propose_tech`, `propose_map_0`, `propose_map_1`, `propose_communications` (0x0043e380, 0x0043e0f0, 0x0043e7f0, 0x0043e9b0, 0x0043eb70 / 0x0043c700, 0x0043c480, 0x0043cb50, 0x0043cd00, 0x0043ceb0) | the proposal's makers, each into two lists of a deal: the item of its own that the person values least (a luxury it can export, a tech the person can research whose flavours suit the AI by 25 or more, `tech_trade_flavor_min`, the map, the communications the person lacks, valued by the person), marked up (0x0043a000, by haggling and by attitude), and of the person's the item it values that makes the deal, with a tech and gold that make up the rest. The issue paired GOG's 0x0043cd00 with Steam's 0x0043e7f0: it is 0x0043e9b0's |
| `demand_tribute(demands, cleared, q)` (C3X's `Leader_demand_items`, 0x0043d4b0 / 0x0043b880) | the start of its turn's demand: worth 20, the communications it values most of those q has and it lacks, its best valued strategic resource and luxury that q could export, a tech, q's map (sub-kind 1 where it values it, else 0), and gold up to 100: each while the sum falls short. #198 named it `player_ai_offer_treaty` |
| `warn_intruder(q)` (0x00439c90 / 0x004380f0) | of a person's units it sees on its tiles, the one nearest a city of its (one not military counts 16 times as far); the screen's warning (mode 7) names the city for the screen's person; then contact bit 4 cleared (sent in a network game) |
| `threaten_intruder(q)` (0x00439f00 / 0x00438370) | a person's `relations[it].threats` up by one (sent in a network game), the screen's threat (mode 8), contact bit 4 cleared |

The tester runs them in worlds of the start of a player's turn
(`phase-negotiator`, `phase-reviewer`), with the deals' lists and what the
value of a deal reads for the trades and the makers (`phase-trader`, a
negotiator's world with `phase-dealer`'s deals and `phase-valuer`'s
values) and the expiry (`phase-dealer`). The nodes they add to a list take
the game's node vtable (`triple_node_vtable`), whose deletion the worlds
make a callback, and the scenario's flavours are as the reader leaves
them (`city_turn.game_flavors`). The hand-written values and deals run
as they are; the stubs of the value of a deal's (the adjustment of a
value, the maps' and techs' values and the resource tests), the makeweight
of gold, the margin and alliances of the rules, the screen and the network
stand for the rest (`gen_overrides.STUBS`).
