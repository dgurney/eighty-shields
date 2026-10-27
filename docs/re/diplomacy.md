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
