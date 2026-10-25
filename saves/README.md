# Test saves

Saved games for tests and investigations. The release in a name is the one
that made the save; both releases load all of them.

| save | release | what it is |
|---|---|---|
| `benchmark_civ3complete.SAV` | Steam | A late game. `tools/tests/golden.sh`'s benchmark session, and the save that `docs/re/saves.md` was checked against. |
| `doomstacked_gog.SAV` | GOG | A late game with the AI winning a war with large stacks, so its AI turn runs far more combat and AI code. `golden.sh`'s doomstacked session, and its skirmish session (a knight's attack and Germany's complaint about it). |
| `doomstack_almost_dead.sav` | GOG | The same game later, with the player almost wiped out (saved in game as `doomstack_only_oil_springs`). `golden.sh`'s defeat session: an AI's audience, and the loss of the last city on the next AI turn. |
| `idle_workers_gog.SAV` | GOG | 1345 AD, Iroquois, Regent. Loads into the end-of-turn wait, where two idle automated Workers in Pompeii search for a path on every pass of the turn loop, making the UI lag (#63). `golden.sh`'s idleworkers session. |
| `hiewatha_close_to_score_win.SAV` | GOG | An Iroquois (Hiawatha) game shortly before the player wins on score at the end of the game, which ends after its next AI turn. `golden.sh`'s victory session. |
| `hiewatha_after_score_win.SAV` | GOG | The same game after the score win. |
| `xerxes_war_few_turns_from_score_win.SAV` | GOG | 2046 AD, Persia (Xerxes), Regent, Communism, 4 turns before the player wins on score at the end of the game in 2050 AD. Persia is at war with America and China, at peace with Greece and Japan. |
| `xerxes_after_score_win_america_peace.SAV` | GOG | The same game in 2050 AD, after the score win, with peace signed with America; still at war with China. |
| `huns_fall_of_rome_battles.SAV` | Steam | 324 AD, the "3 Fall of Rome" scenario's Huns, Regent, with 4 Marauders and 2 Catapults next to Sassanid Arbela and a Marauder next to Byzantine Nisibis, placed in debug mode (`tools/tests/savedebug.py`, Shift+F1), which is off again. `golden.sh`'s battles session (#122): bombardment, collateral damage, capturing a city and razing one. |
| `huns_amphibious_marauder.SAV` | Steam | The battles save in the same turn, with the Marauder's abilities in the save's own rules (its embedded PRTO records) given amphibious and blitz (`abilities` 0x2 to 0x46), a Huns Marauder placed in debug mode on the lake west of Singara and a Sassanid Spearman on the land east of it; debug mode is off again. `golden.sh`'s amphibious session (#123): the amphibious attack bonus of the battle's odds. |
| `huns_victory_point_limit.SAV` | Steam | `huns_fall_of_rome_battles.SAV` edited in its GAME record: the game's victory point limit (`Game+0x268`, `docs/re/saves.md`) from 35000 to 1; written uncompressed. Once the Huns' Marauder takes Arbela and the turn ends, the next starts with the Huns' Victory Point Victory, a win of the "3 Fall of Rome" campaign of Conquests! (its GAME's `unknown_1b94` is 1). `golden.sh`'s campaign session (#165): the campaigns' record's win, reload and the Campaigns screen. |
| `iroquois_democracy_war_weary.SAV` | GOG | `idle_workers_gog.SAV` edited in its LEAD and PALV records: the player (Iroquois, player 1) made a Democracy (GOVT 5), at war with Egypt (player 4, `at_war` both ways) at a war weariness of 2000 (`unknown_cb0[4]`), and its palace's achievement of culture above 5000 (PALV flag 0x2000000) cleared; written uncompressed. `golden.sh`'s government session: the production phase's revolution, palace upgrade and end of anarchy (#130). |
| `diplo_loss.SAV` | GOG | 2036 AD, the Celts, Communism, 14 turns left, Entremont building the SS Stasis Chamber. Whatever the player chooses, the Netherlands win a diplomatic victory and the player loses. |
| `space_win.SAV` | GOG | The same game in the same turn, with debug mode on (`debug_bits` 0xe) and used to finish the last spaceship part in time, so the spaceship can be launched and the game won. The score at the end comes out as 0 **[why: not known; a guess is debug mode, or the debug-mode edit changing something it shouldn't]**. |
