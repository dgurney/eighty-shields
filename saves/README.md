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
