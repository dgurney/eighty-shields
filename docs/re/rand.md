# Random numbers in Civ3Conquests.exe

The exe has two generators: the statically linked C runtime's `rand`, which
it uses mostly for presentation, and a generator of its own for the game
rules. Both are linear congruential generators with the same output
(bits 16 to 30 of the state), but different constants and state.

**[guess]** marks inference; everything else is read from the code.

## The C runtime's `rand` and `srand`

| | Address |
|---|---|
| `srand(seed)` | 0x0064a201 |
| `rand()` | 0x0064a20e |
| `_getptd()`: the thread's data block (`_tiddata`, 0x74 bytes) | 0x0064dc93 |
| `_initptd(ptd)`: sets `holdrand = 1` (and `+0x50`) | 0x0064dc80 |

MSVC 6's multithreaded CRT, `rand` hand-written in `civ3/crt/rand.cpp` for the
hand-written game code that draws from it (`srand` stays recompiled):

```
holdrand = holdrand * 214013 + 2531011        (mod 2^32, at offset 0x14 of the thread's block)
rand()   = (holdrand >> 16) & 0x7FFF
```

`_getptd` keeps the last error and returns the block in the CRT's TLS slot
(0x0073ab90). A thread without one gets a new block
from `calloc` and `_initptd`, so each thread has its own sequence, starting
at `holdrand = 1`. `_initptd` is the only other code that touches `holdrand`:
the other `_getptd` callers use other fields.

Seeding:
- Startup: 0x0056c1fa, `srand(timeGetTime())`, just
  after the game generator's state gets another `timeGetTime()` (below).
- 0x006389de, in the GameSpy SDK's `piPingInit` (0x006388e0),
  which `peerSetTitle` calls when the lobby connects to GameSpy,
  `srand(GetTickCount())`, once its pinger has bound a UDP port. It
  restarts the sequence of the thread that runs it, presumably the main one
  **[guess]**. Under the HLE `socket` fails and the pinger returns before
  it. The SDK is dropped, without this second seed, which nothing needs
  (`docs/re/multiplayer.md`, "LAN games and GameSpy").

Nothing calls `rand` indirectly: its address is in no data and no
instruction but the 70 direct `call`s. They are in 39 functions, all run
on the main thread **[guess from the call graph; the timer
callback of the ambient sounds is confirmed, `docs/re/exe-os.md`]**. The sound
and jgl DLLs do not call it.

### Callers

What `r` (the result) is used for. The first two groups change what a saved
game holds; the others only show or play something.

**New-game setup** (11 sites):

| Site | Function | Use |
|---|---|---|
| 0x0054e488, 0x0054e5be, 0x0054e724 | 0x0054e140 | A random civilization for a player set to "random": `r % (races - 1)` starts the search ("Failed to assign a race to player"); the third only without culturally linked starts |
| 0x005a078c, 0x005a0900, 0x005a0ab5, 0x005a0c2d | 0x005a0050 | The same while placing the players (two of them for culturally linked starts) |
| 0x0048e092 | 0x0048dde0 | The same for multiplayer slots |
| 0x00584ba2 | 0x00584a50 | A random one of a scenario's playable civilizations **[guess]** |
| 0x0054eb94 | 0x0054ea40 (`main_menu_new_game`) | World size "random": `r % 5` |
| 0x005dce7a | 0x005dcd50 (`world_setup_run`) | The same as the world setup screen closes |

**During play** (12 sites):

| Site | Function | Use |
|---|---|---|
| 0x00447ba5, 0x00447d74, 0x00447feb | 0x00446840 (a player's turn start) | Which proposal an AI makes when it contacts a human player **[guess that it is always a human]**: `r % 3`, `r & 1`; the third result is discarded. The 50% chance of contact before it comes from the game's generator |
| 0x00439a9f, 0x00439c55, 0x00439e0b, 0x0043a000, 0x0043a226 | 0x00439a10 | The same choice among other deals, called at the start of a turn; the last result is discarded |
| 0x00449244, 0x00449258 | 0x00448bf0 (AI valuation of a technology) | `r % 32 + r % 32` of noise, from `rand` where a second test of `is_multiplayer` passes with the flag at 0x0074d09b set (around the evaluation when a diplomacy screen closes, 0x0050d830), after a first that skips the noise in any network game: so never; otherwise from the game's generator (`docs/re/players.md`, "The AI's evaluations") |
| 0x004aec63 | 0x004ae2a0 (a new city) | 6 distinct values `r & 7` (by rejection, so a varying number of calls) at `City+0x74..0x88`, the first four again at `+0x8c..0x98`. Purpose unknown, probably cosmetic **[guess]** |
| 0x005900e3 | 0x00590030 (saving and loading the game data) | When saving: `r % 1024` into `Game+0x1c` (0x00a52674), which nothing else writes, just before the game object is written |

So `rand` decides which civilizations play and the world size of a new
game, which deals an AI offers a human, and two values that end up in the
save. Everything else in the rules uses the game's generator. That seems to
be by design **[guess]**: in multiplayer every machine runs the rules with
the same game generator, and `rand` is for what runs on one machine only;
the technology valuation, which switches to `rand` exactly when it runs
locally in an online game, shows it most clearly.

**Visual effects** (13 sites):

| Site | Function | Use |
|---|---|---|
| 0x004022df | 0x00402270 | An animated sprite's idle timer: `r % 1000 * 0.1 + 90` |
| 0x0040272b | 0x004026a0 | Re-arms it |
| 0x00406962 | 0x004068e0 | First frame of a worker's animation |
| 0x004c0b8a | 0x004c0ac0 | First frame of a city's (riot) animation |
| 0x005da711 | 0x005da5e0 | First frame of an animated map effect |
| 0x005cb0dd, 0x005cb0ee, 0x005cb0ff | 0x005caf80 | Explosion of a bombardment or attack: x and y offset `r % 21`, variant `r & 3` |
| 0x004f0672, 0x004f06a4 | 0x004f0660 | Screen shake: `r % 4 - 2` in x and y |
| 0x004c86d6, 0x004c872c, 0x004c8761 | 0x004c85a0 | Wobble of an animated widget of the diplomacy screen **[which one: guess]** |

**Sounds** (6 sites):

| Site | Function | Use |
|---|---|---|
| 0x004d7ec4, 0x004d7edc, 0x004d7f16, 0x004d7f60 | 0x004d7ec0 | Ambient map sound (`docs/re/sound.md`): pan `r % 127 - 63`, `62 - r % 8` (which sound **[guess]**), pitch `r % 1200 - 600` cents, next one after `30000 + r % 30000` ms |
| 0x004be1cf, 0x004be3b2 | 0x004bdff0 | Which of three riot sounds plays, in the local player's cities |

**Texts and screens** (28 sites):

| Site | Function | Use |
|---|---|---|
| 0x004282f3, 0x0042835a | 0x00427fc0 (`foreign_advisor_word`) | Foreign advisor's trade route advice (`DIPLOADVICE_TRADE_HAS_ROUTE*`) and a civilization |
| 0x0042a9bd, 0x0042a9d5, 0x0042ab53 | 0x0042a9b0 (`advisor_quip`) | Advisors' rare quips: 1 in 500, which one (`r & 7`), a civilization (`r & 31`) |
| 0x004fb39b, 0x004fb552, 0x004fb72f | 0x004fb330, 0x004fb4a0, 0x004fb660 | A civilization or city in the cultural advisor's texts |
| 0x0052121b, 0x005214ef | 0x005211f0, 0x00521440 | A city in the domestic advisor's texts |
| 0x005af703, 0x005af84b, 0x005afa1b | 0x005af690, 0x005af7b0, 0x005af920 | A civilization or resource in the trade advisor's texts |
| 0x00534d52, 0x00534da1 | 0x00534cf0 | Foreign advisor's `FA_*` texts: a civilization, then the variant (`r % 3`) |
| 0x00506e47 | 0x00505f40 (`diplomacy_form_do_diplomacy`, the diplomacy screen) | A third civilization an AI's greeting mentions |
| 0x0053aa78 | 0x0053aa50 | One of a government's ruler titles |
| 0x005995cc | 0x005995a0 | One of an era's researcher names |
| 0x0052361b | 0x00523080 | New era splash `ERA_SPLASH_` 1 or 2 |
| 0x0053e92e, 0x0053e96e | 0x0053e900 | Title and topic of a history book (`Great_Books.txt`) |
| 0x004f12b1 | 0x004f0e60 | One of two texts for a lost game |
| 0x005cea7d, 0x005ceaa1, 0x005ceab2, 0x005ceab8, 0x005ceac9, 0x005cef16 | 0x005ce920 (reached only through the end-of-game screen's virtual table; Ghidra has no function there) | The leaders' remarks on the end-of-game screen: the speaker, `r % 31` discarded results, the remark, and the time to the next (`0x1a00 + (r & 0x200)` ms) |

## The game's own generator

A class whose state is one `uint32` (`this` in ecx). The only LCG constants
in the exe are these and the CRT's.

| | Address |
|---|---|
| step, result in ST(0) | 0x0060ba80 |
| `rand_int(limit)`, thiscall, `ret 4` | 0x0060bab0 |
| constructor (`state = 0`) | inlined |
| the game's instance (`Game+0x5c`) | 0x00a526b4 |

```
state         = state * 0x41C64E6D + 0x3039                  (mod 2^32)
step          = ((state >> 16) & 0x7FFF) / 32768.0
rand_int(lim) = (int)(step * (lim & 0xFFFF))                 (__ftol: 0 to lim - 1)
```

The step computes the quotient with `fild dword` and `fmul
3.0517578125e-05`, the same value as a division by 32768.0. The product of the
step and the limit has up to 31 significant bits: under 53-bit precision,
the game's, it is exact, while 24-bit precision would round it and could
carry a value just below an integer up to it (a step of 0x4001 / 32768 times
0xFFFE is 32768.99994, which rounds to 32769). They are hand-written
(`civ3/game/random.cpp`), with the original's frames and scratch registers.
There are 258 calls to `rand_int` and 103 to the step. The game's instance draws for combat, barbarians, the AI's
decisions, cities, units, pollution, global warming and volcanoes. Other
instances live on the stack with deterministic seeds: terrain art (0x00412c20)
seeds one from the tile's position, and each step of the map generator from
the world seed (below).

The game's instance is seeded:
- at startup with `timeGetTime()` (0x0056c1f2, before `srand`);
- when a save is loaded, from the save, or with `timeGetTime()` again
  (0x00591b76) unless the rules preserve the random
  seed (`00a5267c & 0x100`, the game's `flags`): the state is in the game's
  GAME record, which holds `Game+0x1c` to `+0x36b` (`docs/re/saves.md`);
- in multiplayer, from the host's (0x009903b8) at
  0x00478fac (the resync through `Saves\resynch.sav`) and in 0x00494630;
- the map generator (0x005d16f0) uses the world seed, or `timeGetTime()`
  when it is 0.

### The map generator's seeds

`Map_impl_generate` (`docs/re/map.md`, "Generation") stores the world seed
at the map's 0x1ec, and each of its steps that draws seeds a generator of
its own on the stack from it, or a noise map's (`noise::fill`, whose own
generator is seeded with its `seed` argument, or `timeGetTime()` for 0, and
stepped once). The seeds, as each step computes them (`seed` is the world
seed; sums and products wrap):

| Step | Seed |
|---|---|
| `map::finalize_settings` (0x005f1f50) | `seed + 0xcc98`, stepped three times before its draws |
| `map::make_land` (0x005eceb0) | `seed + 0xcc98`, stepped twice; its k-th noise map (counting the retries) with `s = seed + 113k`: the land's `~s`, the seams' `s + 0x3039`, the continents' detail `s` |
| `map::make_hills` (0x005edb70) | a noise map `seed + 0x9a2112`; its generator `seed + 0xd431`, which draws one shuffle's worth (of the tile count, then one less, and so on) before its volcanoes |
| `map::make_regions` (0x005eddb0) | `seed + 0xd431`, the tiles' shuffle first |
| `map::make_lakes` (0x005ed5d0) | `seed + 0x7c0`, stepped three times before it shuffles the tiles |
| `map::make_rivers` (0x005f07d0) | `seed + 0x87b01`, not stepped before it shuffles the tiles |
| `map::make_climate` (0x005f1480) | `seed + 0xf0ff3`, the tiles' shuffle first; noise maps `seed + 0x1e1735` and `seed + 0x34b59e` |
| 0x005f22a0, 0x005f21b0, 0x005f2090 | `(seed + 0x180e3) × n`, `(seed + 0x8ace) × n`, `(seed + 0x8cf78) × n` of their argument n, 1 from the generation |
| 0x005eeee0 (the start locations) | `seed + 0x16062 + ` its second argument, 0 from the generation |
| `map::choose_terrain_art` (0x005ec2d0, slot 0x80's), per tile | `seed + 101 × index + 0x1d9d3` of the tile's index, stepped five times; and of the index of each of the four tiles at its corner where it looks around them, the same |
| `map::grow_region` (0x005ee470), per region | `seed + 29 × region` of the region's number (the landmass's count of regions so far), stepped four times |
| 0x005ef880, 0x005f0530 (per tile, called by the steps above) | `seed + 666 × index`, `seed + 42 × index`, by the tile's index |

The steps of #221 to #224 are hand-written with these seeds and draws
(`civ3/game/map_generation.cpp`, `civ3/game/map_terrain.cpp`,
`civ3/game/map_rivers.cpp`, `civ3/game/map_placement.cpp`; the bonus
grassland, 0x005f2090, is `map::add_bonus_grassland`, whose generator is
its argument's slot; the resources, the goody huts and the start locations
are in `docs/re/map.md`, "What is placed", whose generators are seeded
without a step but the start locations' (32 steps, or 4 where the
scenario's are kept)). The lakes' and rivers' 0x005ef880 and 0x005f0530
(`map::river_tile_appeal` and `map::river_fork`), whose generators, of a
tile and of a corner, are stepped four times before their draws, draw the
same wherever a river's course asks for it.
