# The multiplayer state in Civ3Conquests.exe

The network layer (the DirectPlay 8 peer, `docs/re/exe-os.md` 8.2, and in
Steam's release Steam lobbies and P2P, 8.1) keeps its state in one dword,
and game code asks it two questions: is this a multiplayer game, and does
this machine host it. The three functions that answer are hand-written in
`civ3/net/multiplayer.cpp`, and the global is `multiplayer_state` in
`civ3/overrides.toml`.

Addresses are Steam's, then GOG's (`docs/re/gog.md`). **[guess]** marks
inference; everything else is read from the code.

## The state

| | Steam | GOG |
|---|---|---|
| `multiplayer_state` | 0x009d24e4 | 0x009afd74 |
| the IDirectPlay8Peer beside it | 0x009d24e0 | 0x009afd70 |

| Value | Meaning | Set by (Steam / GOG) |
|---|---|---|
| 0 | the layer is not set up: single player | the reset of the layer's globals, 0x0049f210 / 0x00499830 (also through the one-`jmp` function 0x0047e990 / 0x0047b510), which Steam's close ends with; GOG's close zeroes the same globals itself instead |
| 1 | set up, in no session | setting up, 0x0049f730 / 0x00499d00: after the peer is created and initialised with the message handler; also where Host or Connect fails |
| 2 | Host is running | hosting, 0x004a0340 / 0x0049a920, around `IDirectPlay8Peer::Host` (vtable +0x24): then 4, or 1 if it failed |
| 3 | Connect is running | joining, 0x004a05c0 / 0x0049ab90, around `IDirectPlay8Peer::Connect` (+0x18): then 5, or 1 if it failed |
| 4 | this machine hosts the session | the above; the message handler (0x004a1620 / 0x0049b9c0) on `DPN_MSGID_HOST_MIGRATE` when the new host is the local player; Steam only: 0x004a20d0, when a Steam lobby's game starts (0x0049da10), on the machine that made the lobby (the flag at 0x007e77dc, which 0x00485550 sets), and from the lobby's chat update callback (0x0049d5d0, registered at 0x0049b75a) when the lobby's owner leaves and Steam names this user the new owner |
| 5 | in another machine's session | the above; Steam only: 0x004a20e0, on the lobby's other members |
| 6 | the layer is being shut down | closing, 0x0049f3e0 / 0x00499940, before it closes the peer, releases the DirectPlay objects and frees the queues; it ends with 0 |

The value is 0 at startup (zero bytes in the image). Closing does nothing in
state 0, and Steam's P2P poll (0x004a1b80) throws away what it receives in
states 0 and 6.

Joining with an asynchronous Connect (a flag of joining's) gets
`DPNSUCCESS_PENDING`, which is a success, so the state is 5 before the
connection is made; its result comes later with `DPN_MSGID_CONNECT_COMPLETE`,
which the handler stores at 0x009d250c (Steam).

### Who sets it up

The multiplayer menu (0x0055a5e0 / 0x0054f5d0) sets the layer up for every
kind of multiplayer game, through 0x0047e9e0 / 0x0047b560 (setting up and
two more steps of the layer), and closes it, through the one-`jmp` function
0x0047e9a0 / 0x0047b520, when the player leaves the setup. Internet
and LAN games host (0x00485550, the lobby) or join (0x004a08a0, 0x004a0960,
0x004a09a0) from the lobby screens, or from the command line's `+host` and
`+connect` (`docs/re/exe-os.md` 1.3). Hot seat and PBEM games host a
session too: for them the menu calls hosting at once, and sets the game
type at 0x009b2a80 / 0x00990390 to 3 or 4 **[which of the two is hot seat:
guess, from the per-player type 3 that `MP_HOTSEAT_PLAYER_IN_NORMAL_GAME`
checks]**. Closing is also called from 0x004e8ad0, 0x004fad70, 0x004ff550
and 0x00574d60 (Steam, a player's end: the person's player destroyed in a
network game, `docs/re/players.md`), when a game ends or the program quits
**[guess]**.

So while a game runs, the state is 0 in a single-player game, 4 on the
machine that hosts a multiplayer game, which a hot seat or PBEM game always
is, and 5 on the others.

## The predicates

All three are cdecl, take nothing and return 0 or 1 in eax.

| Function | Steam | GOG | True in | Direct calls (Steam / GOG) |
|---|---|---|---|---|
| `is_multiplayer` | 0x0049f9f0 | 0x00499fe0 | 4, 5 | 2 / 2 |
| through a one-`jmp` function | 0x0047e9b0 | 0x0047b530 | | 893 / 888 |
| `is_single_player`: calls `is_multiplayer`, `sete al` | 0x0047e9c0 | 0x0047b540 | not 4 or 5 | 1 / 1 |
| `is_multiplayer_host` | 0x0049f9d0 | 0x00499fc0 | 4, 2 | 1 / 1 |
| through a one-`jmp` function | 0x0047e9d0 | 0x0047b550 | | 101 / 94 |

`is_single_player` is also true in states 1 to 3 and 6, which only occur
outside a running game. `is_multiplayer_host` counts the host from the call to
Host on, while `is_multiplayer` counts a session only once Host or Connect
has returned. Many callers of `is_multiplayer_host` ask it about a player
that is not human (the mask at 0x00a74eb4, Steam), so that only the host
acts for the AI players **[guess]**. GOG's DirectPlay Voice setup
(0x0049c130) makes the same test of states 4 and 2 itself, and creates the
voice server ({D3F5B8E6-9B78-4A4C-94EA-CA2397B663D3}) if it holds.

The one-`jmp` functions belong to the game's interface to the layer
(0x0047e9a0 and on, Steam), small functions that call into it; these only
call the layer's function, which the compiler made a tail jump. They keep
their recompiled code, a tail call of the hand-written function, and have
no override of their own: there is nothing in them to write by hand, and
an override would be the same body under a second name.

The golden master's benchmark is a single-player game, state 0
throughout; the `overrides` suite gives the global every state, and values
outside 0 to 6, in every test (`tools/recomp/tests/README.md`).

## LAN games and GameSpy

LAN games are DirectPlay 8's alone, in both releases. The layer's setup
(Steam 0x0047e9e0, GOG 0x0047b560), which the multiplayer menu runs for
every kind of multiplayer game, ends by calling 0x004a0100 / 0x0049a6e0 with
(0, 0), which clears the list of found hosts and calls
`IDirectPlay8Peer::EnumHosts` (vtable +0x64): without a host address it
enumerates the device's network, a broadcast on the LAN with TCP/IP; with
one (through 0x0049ffe0) it asks that host. The message handler's
`DPN_MSGID_ENUM_HOSTS_RESPONSE` case (Steam 0x004a1220) adds each answer to
the list (Steam 0x009d216c, GOG 0x009afa1c), keyed by the application
description's `guidInstance`. Joining and hosting are `Connect` and `Host`
(above).

The GameSpy SDK, statically linked into both releases, is dropped (#87,
`civ3/libs/gamespy.cpp`, `docs/ARCHITECTURE.md`, "Dropped libraries"): its
servers are gone, and LAN play doesn't need it. Its code
(`tools/recomp/data/areas.toml`) is one run in Steam's exe, 0x00659b40 to
0x00667230 (353 functions), and seven runs between the game's objects in
GOG's (639 functions). It calls nothing outside itself but the C runtime and
its imports: all of WSOCK32, which nothing else uses, and in GOG's
`RegCreateKeyExA` and `RegSetValueExA`. Game code enters it at 13 functions
in Steam and 39 in GOG, of which these are reached:

- **Steam: query reporting**, for external server browsers such as GameSpy
  Arcade. The staging screen's setup (0x0049c140, through 0x0049c970 from
  the multiplayer menu 0x0055a5e0) calls `qr_init` (0x0065a600) and the menu
  `qr_shutdown` (0x0065a9f0) after it; two staging handlers (0x0049e2a0,
  0x0049e820) call `qr_send_statechanged` (0x0065a9b0). On Windows `qr_init`
  succeeds wherever a UDP socket binds on a port from 26900: the master
  server's name lookup (0x0065aa60) ignores failure. Nothing calls
  `qr_think`, so the exe never answers a query. The peer object
  (0x0093197c) is never created, so the rest (peer, chat, pinger) is never
  reached.
- **GOG: the lobby's connect**, on every entry to the lobby (0x0047f3e0)
  while its flag +0x141810 is 0 (which the Esc handler clears), for
  Internet and LAN games alike: 0x0047ede0 calls `peerInitialize`
  (0x00622390), which only allocates, and `peerSetTitle` (0x00622630), which
  needs no network either; then the "connecting" popup (0x0053a490) calls
  `peerConnect` (0x00622450), which fails at the name lookup of
  `peerchat.gamespy.com` and reports it on the next `peerThink` (0x00622970)
  that the popup's tick (0x0053a790) calls, to the callback 0x0053a4f0. The
  lobby then shows `GAMESPY_WIN_FAILED` ("No Multiplayer support
  present..."), calls `peerShutdown` (0x00622840), sets `Location` (lobby
  +0x130fac) to 0 and lists the LAN's games. The staging screen calls
  `qr_init` (0x00626aa0), `qr_think` (0x00626d40) every frame, `ptTrackUsage`
  (0x00626270) and, from the menu, `qr_shutdown` (0x00626ec0), as Steam's
  does; under the HLE staging is never reached, as DirectPlay is missing.

The hand-written entries do what those do on Windows today, without the
network: `qr_init` succeeds with a record of 0 that the other query
functions ignore, and the lobby's connect fails on the popup's first tick.
The other entries are reached only through a peer that is connected, and
trap. On Windows `peerSetTitle`'s pinger (`piPingInit`, 0x006388e0) binds
UDP port 13139 and then calls `srand(GetTickCount())` (0x006389de), which
restarts the C runtime's `rand`; under the HLE `socket` fails and it
doesn't. The replacement leaves it out: the game seeds `rand` from the clock
at start-up already, and nothing needs a second seed (`docs/re/rand.md`).

Under the HLE Winsock fails (`hle/src/services.cpp`), which only the build
without hand-written code (`-DCIV3_OVERRIDES=OFF`) still calls, with the
SDK's registry key (`docs/re/gog.md` 3.1). Its lobby makes about 3,800
allocations of the SDK's and frees them, and reads the clock, so the state
hashes and the virtual clock of that build differ from the other's after
a visit to the lobby, but not the game.
