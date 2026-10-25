# Reads of dead stack and of scratch registers

Recompiled code that runs later on the same stack can read what a function's
frame left there, and callers what it left in its scratch registers, so a
hand-written function keeps the parts of the original's frame and scratch
registers that such code reads (`docs/ARCHITECTURE.md`, "What a hand-written
function keeps"). This finds the readers in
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

- `tools/tests/golden.sh`'s sessions (`tools/tests/golden-sessions.sh`);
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

writes the tables. Run at once on 24 cores, the two releases' runs take
about 15 minutes for Steam and 9 for GOG; `golden.sh`'s doomstacked session
alone takes 5 minutes of Steam's and 3 of GOG's, and 26 seconds on a build
without the audit. `stack-audit.sh` keeps
each session's logs, saves and golden-master hashes in
`~/.cache/civ3-remaster/audit`, by a hash of what that session depends on
(`tools/tests/golden_key.py --sessions`), and gives the kept ones of a
session whose key is unchanged instead of playing it. Every key has the
audit build's executable without its debug information, the install, the
poison options (and `GOLDEN_UNSET`), the system libraries, the CPU and
`stack-audit.sh`; then a session's own definition and the files it names:
for `golden.sh`'s, the line that `golden.sh --list` prints of it (its
arguments in `golden-sessions.sh`: its script, save, autosaves and the
rest, expanded) with `golden.sh` itself, which sets up the overlays and
plays and hashes the sessions, `savediff.py` and the saves it plays; for
`menus`, `menus.txt`; for `load-<save>`, the save. A session or a save
added plays that one alone; a change to `golden.sh` or `stack-audit.sh`
plays all of them, which keeps every key covering the code that sets a
session up, whereas `golden-sessions.sh` holds nothing but the sessions'
definitions, each of which only its own key covers. An entry is written
whole or not at all, and those used by the last 8 runs stay (each run
lists its keys in `runs/`).

`tools/recomp/data/kept.json` is written by `tools/tests/kept.sh`, never by
hand: it brings both audit builds up to date, runs `stack-audit.sh` on each
and `python -m recomp audit --kept` over the logs. The audit builds have no
overrides, so a new hand-written function leaves their logs as they were,
and only the analysis runs (about a minute, configuring the builds
included); the tester's overrides suite refuses a hand-written function
that `kept.json` lacks.

## Results

| | Steam | GOG |
|---|---|---|
| instructions that read dead stack (functions) | 352 (161) | 353 (163) |
| of them in jgl.dll | 2 | 3 |
| of them reading bytes nothing ever wrote (fresh stack) | 24 | 21 |
| of them stale slots | 3 | 3 |
| instructions that read ecx or edx another function left: left (merges) / through | 131 (70) / 63 | 137 (69) / 110 |
| hand-written functions whose frames reads that matter read (bytes, `kept.json`) | 0 | 0 |
| recompiled functions whose frames reads that matter read (bytes, `kept.json`) | 0 | 0 |
| hand-written functions that keep parts of ecx or edx (`kept.json`) | 12 | 14 |
| static candidates (functions), of them escaping | 3487 (736), 3026 | 3177 (688), 2703 |
| functions whose depths the static pass cannot follow | 101 | 118 |
| the runs' readers in the exe the static candidates have | 284 of 350 | 271 of 350 |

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
takes, which a callee may write through the pointer. A `push ecx` counts as a
write unless a callee left ecx, as for the audit, so a local reserved at the
entry with the caller's ecx (often `this`) is taken for written. The pass covers the exe only, not
jgl.dll, and leaves out the functions whose stack depths it cannot follow
(its guess at what a call through a pointer pops, or a frame it cannot size).
Of the runs' readers in the exe, it misses 63 in Steam and 75 in GOG: reads of
a stack object through a pointer (`mov ecx, [ecx+8]` in a method of a local
object, the positive offsets in the tables), string instructions over stack
buffers, blocks reached at more than one depth, and those functions.

## What the reads change

The audit's poison option (`CIV3R_STACK_AUDIT_POISON`, `docs/ARCHITECTURE.md`,
"Testing aids") gives the reads other values than the original's, and
`tools/tests/stack-poison.sh` compares the sessions with and without it:

- `stack:a5` fills every dead byte that recompiled code reads with 0xa5. In
  both releases every session plays as before and every saved game is the
  same but for 63 bytes of one record, the game's date (DATE, `Game+0x370`,
  "What varies" in `docs/re/saves.md`): the date is copied from a stack
  temporary of 0x40 bytes that nothing sets in full (`rep movsd`, Steam
  0x004fdbc5, GOG 0x004f48a7), and the date's copy reads a temporary's field
  nothing set (Steam 0x004fdfd6, GOG 0x004f4c86). The state hashes change:
  other dead bytes reach the memory the golden master hashes (the allocators
  of the constructors above), without changing what the game does. Nor does
  a save whose dates hold other bytes there change anything when the game
  loads it ("Loading the date's bytes" below).
- `registers:a5` fills the parts of every merge with 0xa5: the first read of
  an upper part of eax, ecx or edx that a returned function left, together
  with a part below it that the code replaced (`mov cx, [esp+4]; add eax,
  ecx` in Steam's `tile_at`). Nothing changes in either release: the hashes
  and saved games are the same. A merge of what an import left is its
  result, not a merge (GOG's 0x005b97b9 reads the key state's high byte, in
  ah, that GetKeyState returned; poisoned, the AI's turn went otherwise),
  and so is a part that the code changed bit by bit (`call clamp_int; and
  al, 0FEh; mov [m], eax`) or read before, a part read alone (`mov cl, 1;
  mov [m], ch`) and one that a shift or rotate moves down (`mov cx, ax; shr
  ecx, 16`).

Stale slots are not poisoned: the register a returned function left that a
function pushes is as often its result, which the function keeps on the
stack, as a local it reserves.

### Loading the date's bytes

The date's 63 bytes are the tail of its text (`docs/re/saves.md`, "Dates"):
the formatter writes the text and reads it as a string, so nothing reads
past its terminator, and the only code that touches the GAME's date's text in
either release is the copy from the temporary; the rest reads its fields at
+0x5c and +0x68. To see that a load changes nothing either (#131), every DATE
record of the five saves that `golden.sh` loads had the bytes after its
text's terminator rewritten (0xa5, 0x00, 0xff, seeded random bytes, and the
other release's addresses), and all of `golden.sh`'s sessions played over them
on `-DCIV3_OVERRIDES=OFF` builds of both releases, against the same saves
uncompressed but not rewritten. Every session played the same, with the same
value hashes and the same autosaves but for those bytes (`savediff.py
--unset`); the state hashes, which cover the loaded bytes, differ. So the
date's reads are don't-care: no reads of dead stack matter.

## Classes

`docs/re/stack-sites.md` gives every read its class (`python -m recomp
audit`, from `tools/recomp/data/reads.toml`, which records what the poison
experiment found, and the instruction):

- reads of dead stack: **save** where the bytes reach a saved game and
  change the game when it is loaded, which matters, of which there are none
  (the date's two reads above reach every save, but nothing reads their
  bytes); **don't-care** for the runs' reads, which change neither the
  game's course nor what a saved game holds that is read again, but can
  reach hashed memory and the bytes of a save that nothing reads; **stale**
  for a stale slot read, which is the read of the register pushed. The
  static candidates that no run reached are not classified: what they read
  depends on what ran before them;
- reads of ecx and edx, in the runs and as `registers.py` finds them: a
  **result** where the code uses what the function left as a value (the
  64-bit helpers' edx, GOG's functions that return in edx); a **convention**
  where the function keeps what its caller had there, by leaving it (GOG's
  optimised code calls functions it knows keep ecx) or restoring it
  (`_chkstk`'s ecx, the `restore` of `reads.toml`), or where a read reaches
  past a call that did not write the register (`through` in the runs);
  **pushed** where it goes on the stack, as an argument or a local, which is
  taken for a use where a run reads the slot (a stale slot above);
  **reserved** for a push whose slot the code writes whole before anything
  reads it (`push ecx` before `fstp dword ptr [esp]`); a **merge** (above),
  which changes nothing where the runs reach it, and is taken to elsewhere;
  **cpuid** for ecx that the CPU-info library's `cpuid` reads, as a subleaf
  that none of its leaves takes (those set next to the `cpuid` are 0, 2 and
  0x80000000; the others are taken to be too; the library is dropped,
  #86); **independent** for `or r, eax` that a `jne` after `cmp eax, -1`
  falls through to; **unreachable** for code in an exception handler,
  which guest exceptions never reach; and **game**, a merge that changes the
  game, which the experiment found none of. Code after a call that does not
  return (`exit`) is not followed.

What a hand-written function has to keep, by class, is in
`docs/ARCHITECTURE.md`, "What a hand-written function keeps", and the bytes
and registers that this gives each one are in `tools/recomp/data/kept.json`,
which `python -m recomp audit --kept` writes from the runs (`tools/tests/kept.sh`): the bytes of its
frames that a run read after it returned, but for don't-care reads, as offsets from its entry esp
(up to the end of its arguments, which it may reuse as locals: above them
are its callers' bytes, which it writes through pointers as results), and the parts of ecx and edx
its callers read as results, by convention, or by pushing them to a slot
that a run reads. The bytes of a slot that a push of a register filled are
the pusher's, and the register part its writer's. Every hand-written
function is listed, so that one missing is one added since the runs. The
recompiled functions' frame bytes that the runs read are listed too, by
entry (`"<release> recompiled"`), but for don't-care reads too: the tester compares those of a recompiled
callee in a hand-written function's test, and nothing else of its frame
(`tools/recomp/tests/README.md`).
