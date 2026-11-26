# Reads of dead stack and of scratch registers

Code that runs later on the same stack can read what a function's
frame left there, and callers what it left in its scratch registers, so a
hand-written function keeps the parts of the original's frame and scratch
registers that such code reads (`docs/ARCHITECTURE.md`, "What a hand-written
function keeps"). This finds the readers in
the code that runs: the stack audit (`docs/ARCHITECTURE.md`, "Testing aids")
over the sessions below, with the static candidates beside it.
The tables of the reading sites are made when they are wanted ("The runs"),
from the sessions of the day; this explains them.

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
  callee must then keep too. These confirm `registers.rs`'s static analysis
  (`docs/ARCHITECTURE.md`, "Callers' reads of scratch registers") on the paths
  the sessions run. eax, which callers read for results, is only counted.

## The runs

`tools/tests/tool.sh golden audit` runs these sessions (`golden list --audit`) on a build with
`-DCIV3_STACK_AUDIT=ON -DCIV3_OVERRIDES=OFF`, so that the original's code alone
writes and reads:

- the golden master's sessions (`tools/tests/golden-sessions.txt`),
  `menus` among them: a new game on a tiny map through the setup screens, a
  few turns with the city screen, the advisors and the Civilopedia, the
  preferences, retiring through the end-of-game screens, and the Hall of
  Fame (it had its own script, with a save, until #240);
- `load-<save>`: each save of `saves/` loaded and saved again (a hot seat
  game's after its turn's message), which the
  golden master itself does not play.

The audit build gives the same golden-master hashes and saves as
the plain `-DCIV3_OVERRIDES=OFF` builds: the audit only watches. Then

```sh
tools/tests/tool.sh golden audit build-audit /tmp/audit
tools/tests/recomp.sh audit game_gog/Conquests/Civ3Conquests.exe /tmp/audit \
    --markdown /tmp/audit/stack-sites.md
```

writes the tables, which are not kept in the repository: they are of the
sessions they were made from, and a kept copy is out of date at the next
session added. `golden audit` keeps
each session's logs, saves and golden-master hashes in
`~/.cache/civ3-remaster/audit`, by a hash of what that session depends on
(`tools/tester/crates/golden/src/key.rs`), and gives the kept ones of a
session whose key is unchanged instead of playing it (`--no-cache` plays
them all and keeps nothing). Every key has the
audit build's executable without its debug information, the install, the
poison options (and `GOLDEN_UNSET`), the system libraries, the CPU and
the audit's version (`VERSION` in `key.rs`, bumped by hand when the audit's
own code changes what it keeps); then a session's own definition and the
files it names: the line that `civ3-tester golden list --audit` prints of it (its
arguments, for the golden master's in `golden-sessions.txt`: its script, save, autosaves and the
rest, expanded) with the code that sets up the overlays and
plays and hashes the sessions (`crates/golden/src/play.rs`, `save.rs`) and the save it plays. A session or a save
added plays that one alone; a change to that code or a bumped version
plays all of them, which keeps every key covering the code that sets a
session up, whereas `golden-sessions.txt` holds nothing but the sessions'
definitions, each of which only its own key covers. An entry is written
whole or not at all, and those used by the last 8 runs of all the sessions
stay (each lists its keys in `runs/`).

The poison experiment ("What the reads change") needs neither the logs nor
the memory hashes, and `golden audit --verdict` plays the sessions
without them, for `stack-poison.sh`: without a log the audit keeps only
each stack byte's kind, which is what the poison needs, counts nothing,
and but for the registers' poison does nothing at the register hooks
(`rc::audit::track_registers`). One `load-benchmark_civ3complete` session on
one core takes 4.9 s that way, 9.4 s with the logs, and 2.1 s in a plain
build. The `--verdict` entries in the
cache have a key of their own (the mode is in it, as are the poison's
ranges). `tools/tests/stack-bisect.sh <build> <out> <session> <poison>`
plays one session as `--verdict` does, clean and poisoned, and where they
differ takes the candidates from the session's logs (the readers of dead
stack for `stack:`, the merges' readers for `registers:`, the calls that
allocated the blocks read for `heap:`), splits them into as many ranges as
there are CPUs, plays them all at once with the poison limited to each
(`CIV3R_STACK_AUDIT_POISON_AT`, `CIV3R_HEAP_AUDIT_POISON_SITES`) and splits
again each one that changes the session, down to single readers or to a
range whose parts change nothing alone. On 24 cores, with nothing kept,
the run of the 119 sessions with the logs took 4 minutes, the clean
`--verdict` run a minute and a half and each poisoned one up to 2 minutes,
so the experiment with `stack:a5`, `registers:a5` and `heap:a5` took 7
minutes; the bisect of `government` under `stack:a5` took 7 minutes too
(121 CPU-minutes), 52 games in three rounds.

`tools/tester/data/kept.toml` is written by `tools/tests/kept.sh`, never by
hand: it brings the audit build up to date, runs `golden audit` on it
and `recomp audit --kept` over the logs, which lists the hand-written
functions of `jgl/overrides.toml` too. The audit builds have no
overrides, so a new hand-written function leaves their logs as they were,
and only the analysis runs (about a minute, configuring the build
included); the tester's overrides suite refuses a hand-written function
that `kept.toml` lacks. The file is sealed: it records the game the audit
played and each session's definition, `tools/tests/kept.sh --check` says
which sessions it is stale for, and git merges two branches' entry by entry
(`docs/testing.md`, "Generated data files").

## Results

| | Count |
|---|---|
| instructions that read dead stack (functions) | 471 (206) |
| of them in jgl.dll | 3 |
| of them reading bytes nothing ever wrote (fresh stack) | 27 |
| of them stale slots | 4 |
| of them departures (`reads.toml`) | 2 |
| instructions that read ecx or edx another function left: left (merges) / through | 223 (113) / 143 |
| hand-written functions whose frames reads that matter read (bytes, `kept.toml`) | 0 |
| recompiled functions whose frames reads that matter read (bytes, `kept.toml`) | 0 |
| hand-written functions that keep parts of ecx or edx (`kept.toml`) | 18 |
| static candidates (functions), of them escaping | 3149 (681), 2675 |
| functions whose depths the static pass cannot follow | 118 |
| the runs' readers in the exe the static candidates have | 358 of 468 |

The readers are spread over the game, the engine and the C runtime. The
writers are concentrated: the frames read most are those of the engine's
surface (`surface_release`, `surface_construct`) and its FLC and PCX decoders,
the C runtime's heap, locks and string functions, and jgl's drawing code, all
of which run often and deep on the stack, so that what they leave is what an
uninitialised local higher up finds. The hand-written functions among them are
listed by name in the tables' "written last by" column.

The golden-master difference that `_lock` and `_unlock` caused when they did not
keep their frames is in the tables: three static
constructors that run before WinMain (0x004e8760, 0x00573d30 and
0x005b2590) start with `mov al,
[esp+3]` (twice in the second), a byte of their 0x14, 0x30 and 0x38 bytes of
uninitialised locals, and store it into the objects they construct:
0x009f1770, 0x00b456b0 and 0x00b456cc, and 0x00ca6044. The byte is one that
`_unlock`, `surface_construct` and another function leave. The audit's watch
(`CIV3R_STACK_AUDIT_WATCH`) shows the stores: the constructor at 0x004e8760
writes 0x009f1770 at 0x004e8788. The byte is an empty class's (MSVC 6's
`std::vector` takes its allocator by value), so it is the copy of one
uninitialised byte.

The static candidates (`tools/tester/crates/recomp/src/frame.rs`) are a superset to triage, not
a verdict: every read of a function's own frame through `[esp+x]`, `[ebp-x]`,
a pop or `leave` that some path reaches before a write to all its bytes. 85%
of them are slots at or above an address the function
takes, which a callee may write through the pointer. A `push ecx` counts as a
write unless a callee left ecx, as for the audit, so a local reserved at the
entry with the caller's ecx (often `this`) is taken for written. The pass covers the exe only, not
jgl.dll, and leaves out the functions whose stack depths it cannot follow
(its guess at what a call through a pointer pops, or a frame it cannot size).
Of the runs' readers in the exe, it misses 110: reads of
a stack object through a pointer (`mov ecx, [ecx+8]` in a method of a local
object, the positive offsets in the tables), string instructions over stack
buffers, blocks reached at more than one depth, and those functions.

## What the reads change

The audit's poison option (`CIV3R_STACK_AUDIT_POISON`, `docs/ARCHITECTURE.md`,
"Testing aids") gives the reads other values than the original's, and
`tools/tests/stack-poison.sh` compares the sessions with and without it. It
compares the value and screen hashes and the saved games, which tell whether
the game went otherwise, and not the memory hashes: the poison writes guest
memory, and the dead bytes it writes reach memory that the memory hashes
cover without changing what the game does (the allocators of the
constructors above), so they differ in every session. Its runs play without
the logs and the memory hashes (`golden audit --verdict`).
`tools/tests/stack-bisect.sh <build> <out> <session> <poison>` then finds,
in a session that a poison changes, the reading instructions whose poison
alone changes it ("The runs"). The classes default to what the experiment
found of the sessions it ran, so a session added goes through it too
(`stack-poison.sh` with `stack:a5`, `registers:a5` and `heap:a5`, and a
bisect of each session it changes); `recomp heap-audit` fails on a heap
reader without a class (`docs/re/heap.md`).

The experiment is for both builds of the stack audit, and its results below
hold for both: without the hand-written code (`-DCIV3_OVERRIDES=OFF`, the
audit's own runs above), where the original's code makes every read, and with
it, where the hand-written functions' rewrites make theirs. With the
hand-written code no session is to play otherwise poisoned and clean: the
great leader's read below is the original's alone. A difference there is a
hand-written function that keeps or reads stack that the audit takes for
dead, or one that writes guest memory past the audit's hooks, which
civ3/include/civ3/guest/hand_written.h's `guest_copy` and `guest_fill` exist to
prevent (#368). Say which build a run was on when reporting it.

- `stack:a5` fills every dead byte that recompiled code reads with 0xa5. Three
  sessions play otherwise, `government`, `spacerace` and `diplowin`, each
  through one read alone: the great leader's AI asks `city_order_turns` the
  turns of an order of its frame that it never sets (0x004bfd29, the id),
  which decides whether the leader hurries a city or heads for one. The
  rewrite does not make that read (`docs/re/departures.md`, "The great leader's order"), so
  it is of the class **departure** ("Classes"). The network sessions
  (`tools/tests/mp-sessions.txt`) are not the audit's, and `stack-bisect.sh`
  plays none of them; poisoned by hand (`golden mp` with `--game=<g>:<script>`
  setting each game's poison and log), only `un_vote` plays otherwise, through
  the same read (0x004bfd29) alone. Every other session plays as
  before, and every saved game is the same but for 63 bytes of one record,
  the game's date (DATE, `Game+0x370`): the date is copied from a stack
  temporary of 0x40 bytes that nothing sets in full (`rep movsd`,
  0x004f48a7), and the date's copy reads a temporary's field nothing set
  (0x004f4c86). Nor does a save whose dates hold other bytes there change
  anything when the game loads it ("Loading the date's bytes" below). A few
  saves differ in a byte more, of those that `docs/re/heap.md` ("The saves")
  lists as saved without being set: the units' and the cities' base
  constructors copy a byte of their frames into an empty class's allocator
  (0x005b289a, the unit's escorters' at 0x21c; 0x004ac73e, the city's
  timers' at 0x378), which an object made later in the freed block saves
  among its unset bytes (`government`'s, `plague`'s and `spyexpose`'s CTZN
  records through the first, `wonders`' UNIT record through the second).
- `registers:a5` fills the parts of every merge with 0xa5: the first read of
  an upper part of eax, ecx or edx that a returned function left, together
  with a part below it that the code replaced (`mov cx, [esp+4]; add eax,
  ecx` in `tile_at`). Nothing changes: the hashes
  and saved games are the same. A merge of what an import left is its
  result, not a merge (0x005b97b9 reads the key state's high byte, in
  ah, that GetKeyState returned; poisoned, the AI's turn went otherwise),
  and so is a part that the code changed bit by bit (`call clamp_int; and
  al, 0FEh; mov [m], eax`) or read before, a part read alone (`mov cl, 1;
  mov [m], ch`) and one that a shift or rotate moves down (`mov cx, ax; shr
  ecx, 16`).

Stale slots are not poisoned: the register a returned function left that a
function pushes is as often its result, which the function keeps on the
stack, as a local it reserves.

### Loading the date's bytes

The date's 63 bytes are the tail of its text:
the formatter writes the text and reads it as a string, so nothing reads
past its terminator, and the only code that touches the GAME's date's text is the copy from the temporary; the rest reads its fields at
+0x5c and +0x68. To see that a load changes nothing either (#131), every DATE
record of the five saves that the golden master loads had the bytes after its
text's terminator rewritten (0xa5, 0x00, 0xff, seeded random bytes, and
addresses), and all of its sessions played over them
on a `-DCIV3_OVERRIDES=OFF` build, against the same saves
uncompressed but not rewritten. Every session played the same, with the same
value hashes and the same autosaves but for those bytes (`civ3-tester savediff
--unset`); the state hashes, which cover the loaded bytes, differ. So the
date's reads are don't-care: no read of dead stack matters but the
departures'.

## Classes

The tables give every read its class (`recomp
audit`, from `tools/tester/data/reads.toml`, which records what the poison
experiment found, and the instruction):

- reads of dead stack: **save** where the bytes reach a saved game and
  change the game when it is loaded, which matters, of which there are none
  (the date's two reads above reach every save, but nothing reads their
  bytes); **departure** where the value decides the game's course in the
  original and the rewrite takes another reading instead
  (`docs/re/departures.md`), so that no hand-written function keeps the
  bytes for it; **don't-care** for the runs' reads, which change neither the
  game's course nor what a saved game holds that is read again, but can
  reach hashed memory and the bytes of a save that nothing reads; **stale**
  for a stale slot read, which is the read of the register pushed. The
  static candidates that no run reached are not classified: what they read
  depends on what ran before them;
- reads of ecx and edx, in the runs and as `registers.rs` finds them: a
  **result** where the code uses what the function left as a value (the
  64-bit helpers' edx, functions that return in edx); a **convention**
  where the function keeps what its caller had there, by leaving it (the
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
and registers that this gives each one are in `tools/tester/data/kept.toml`,
which `recomp audit --kept` writes from the runs (`tools/tests/kept.sh`): the bytes of its
frames that a run read after it returned, but for don't-care reads, as offsets from its entry esp
(up to the end of its arguments, which it may reuse as locals: above them
are its callers' bytes, which it writes through pointers as results), and the parts of ecx and edx
its callers read as results, by convention, or by pushing them to a slot
that a run reads. The bytes of a slot that a push of a register filled are
the pusher's, and the register part its writer's. Every hand-written
function is listed, so that one missing is one added since the runs. The
recompiled functions' frame bytes that the runs read are listed too, by
entry (under `recompiled`), but for don't-care reads too: the tester compares those of a recompiled
callee in a hand-written function's test, and nothing else of its frame
(`tools/tester/README.md`).
