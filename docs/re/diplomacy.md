# Diplomacy in Civ3Conquests.exe

The rules between players, as far as the hand-written code goes: the
player's diplomacy fields and the queries that read them
(`civ3/game/diplomacy.cpp`, native in both releases). Addresses are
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
