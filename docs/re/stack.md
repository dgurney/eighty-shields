# Reads of dead stack and of scratch registers

Hand-written functions keep the original's frame, because recompiled code that
runs later on the same stack can read what the frame left there, and the
original's scratch registers, because callers can read those
(`docs/ARCHITECTURE.md`, "Hand-written functions"). This finds the readers in
the code that runs: the stack audit (`docs/ARCHITECTURE.md`, "Testing aids")
over the sessions below, both releases, with the static candidates beside it.
`docs/re/stack-sites.md` has the tables, generated; this explains them.

## What is read

- **Dead stack**: bytes below the entry esp of some running function that were
  freed (esp rose above them) since they were last written, and are read again
  after the stack has grown back over them, through an uninitialised local, a
  slot that `push ecx` reserved and nothing wrote, or a dword of which only a
  byte was written. What such a read gets is what an earlier call left: its
  saved registers, locals, arguments and return addresses. A hand-written
  function that leaves other bytes there changes what the reader gets.
- **Stale slots**: a `push` of eax, ecx or edx that holds what a function that
  has returned left in the register (not what a call kept), which the reading
  function reserved its local with. They are listed with the dead stack. A
  stale slot that a callee reads as its argument is a register read (a
  returned function's register passed on, usually a result), and only
  counted.
- **Scratch registers** that another function left: ecx or edx written by a
  function that has returned since (`left`), or the reader's own (or its
  caller's) kept through a call that did not write it (`through`), which the
  callee must then keep too. These confirm `registers.py`'s static analysis
  (`docs/ARCHITECTURE.md`, "Callers' reads of scratch registers") on the paths
  the sessions run. eax, which callers read for results, is only counted.

## The runs

`tools/tests/stack-audit.sh` runs these sessions on a build with
`-DCIV3_STACK_AUDIT=ON -DCIV3_OVERRIDES=OFF`, so that the original's code alone
writes and reads:

- `benchmark` and `doomstacked`: `tools/tests/golden.sh`'s sessions, an AI turn
  of each of its saves;
- `menus`: a new game on a tiny map through the setup screens, a few turns with
  the city screen, the advisors and the Civilopedia, a save, the preferences,
  retiring through the end-of-game screens, and the Hall of Fame
  (`tools/tests/menus.txt`);
- `load-<save>`: each save of `saves/` loaded and saved again.

Both releases' audit builds give the same golden-master hashes and saves as
their plain `-DCIV3_OVERRIDES=OFF` builds: the audit only watches. Then

```sh
CIV3_DIR=$PWD/game_steam tools/tests/stack-audit.sh build-audit-steam /tmp/audit-steam
CIV3_DIR=$PWD/game_gog tools/tests/stack-audit.sh build-audit-gog /tmp/audit-gog
cd tools && .venv/bin/python -m recomp audit --release ../game_steam/Conquests/Civ3Conquests.exe /tmp/audit-steam \
    --release ../game_gog/Conquests/Civ3Conquests.exe /tmp/audit-gog --markdown ../docs/re/stack-sites.md
```

writes the tables. The runs take about 8 minutes per release, most of it
`golden.sh`'s doomstacked session.

## Results

| | Steam | GOG |
|---|---|---|
| instructions that read dead stack (functions) | 339 (154) | 349 (158) |
| of them in jgl.dll | 4 | 6 |
| of them reading bytes nothing ever wrote (fresh stack) | 27 | 27 |
| of them stale slots | 3 | 3 |
| instructions that read ecx or edx another function left: left / through | 110 / 58 | 119 / 104 |
| hand-written functions whose frames those reads read | 80 | 66 |
| hand-written functions whose ecx or edx they read | 13 | 13 |
| static candidates (functions), of them escaping | 3487 (736), 3026 | 3177 (688), 2703 |
| functions whose depths the static pass cannot follow | 101 | 118 |
| the runs' readers in the exe the static candidates have | 264 of 335 | 249 of 343 |

The readers are spread over the game, the engine and the C runtime. The
writers are concentrated: the frames read most are those of the engine's
surface (`surface_release`, `surface_construct`) and its FLC and PCX decoders,
the C runtime's heap, locks and string functions, and jgl's drawing code, all
of which run often and deep on the stack, so that what they leave is what an
uninitialised local higher up finds. The hand-written functions among them are
listed by name in the tables' "written last by" column.

The golden-master difference that `_lock` and `_unlock` caused when they did not
keep their frames (`docs/re/exe-os.md`, 1.1) is in the tables: three static
constructors that run before WinMain (Steam 0x004f13f0, 0x00580aa0 and
0x005c0ea0; GOG 0x004e8760, 0x00573d30 and 0x005b2590) start with `mov al,
[esp+3]` (twice in the second), a byte of their 0x14, 0x30 and 0x38 bytes of
uninitialised locals, and store it into the objects they construct: Steam's
0x00a13f70, 0x00b67ed0 and 0x00b67eec, and 0x00cc88a8. In Steam the byte is
the one `_unlock` leaves (its saved register, pushed at `_unlock`+0); in GOG,
where other start-up code runs before them, one that `_unlock`,
`surface_construct` and another function leave. The audit's watch
(`CIV3R_STACK_AUDIT_WATCH`) shows the stores: Steam's constructor at 0x004f13f0
writes 0x00a13f70 at 0x004f1418. The byte is an empty class's (MSVC 6's
`std::vector` takes its allocator by value), so it is the copy of one
uninitialised byte, as `exe-os.md` guessed.

The static candidates (`tools/recomp/frame.py`) are a superset to triage, not
a verdict: every read of a function's own frame through `[esp+x]`, `[ebp-x]`,
a pop or `leave` that some path reaches before a write to all its bytes. 87%
(Steam) and 85% (GOG) of them are slots at or above an address the function
takes, which a callee may write through the pointer. A `push ecx` counts as a write unless a callee
left ecx, as for the audit, so a local reserved at the entry with the caller's
ecx (often `this`) is taken for written. The pass covers the exe only, not
jgl.dll, and leaves out the functions whose stack depths it cannot follow
(its guess at what a call through a pointer pops, or a frame it cannot size).
Of the runs' readers in the exe, it misses 71 in Steam and 94 in GOG: reads of
a stack object through a pointer (`mov ecx, [ecx+8]` in a method of a local
object, the positive offsets in the tables), string instructions over stack
buffers, blocks reached at more than one depth, and those functions.
