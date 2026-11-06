# Recompiler differential tests

Runs x86 code through the real recompiler (`cfg.Program.build_function`,
`lift.FunctionLifter`, `emit.analyze_flags`), compiles the generated C++
with the game's code-generation flags, and compares every result against
[Unicorn](https://www.unicorn-engine.org/) running the original bytes from
the same initial state: registers, flags (observed through `setcc`, `jcc`,
`adc`/`sbb`/`rcr` and `pushfd`, in the same block and in a successor block;
after `pushfd` every EFLAGS bit but AF, which is not modelled), memory, and
the x87 stack, TOP, control word and the condition codes each instruction
defines. Unicorn runs the code in user mode with Windows' segment
selectors, as the game runs: there `popfd` changes NT, AC and ID but
neither IF nor IOPL. Register-only x87 instructions also run on the host CPU
(x86-64 only, see below), which is the reference where QEMU's x87 emulation
is inexact.

## Running

```sh
cd tools
uv sync --frozen --extra test                       # once; Unicorn provides libunicorn and its headers
.venv/bin/python -m recomp.tests                     # all suites
```

Needs `g++`, Nettle's headers (`nettle-devel` on Fedora, `nettle-dev` on
Debian), and binutils with 32-bit x86 support (`as --32`, `ld -m elf_i386`,
`objcopy`, `nm`). The game is read from `CIV3_DIR` (or `--game`, default `game_gog/`),
whose binaries must be the ones `tools/recomp/data/` has metadata for.
Everything is built outside the checkout, in
`~/.cache/civ3-difftest/<checkout>-<hash>/difftest/` (`$XDG_CACHE_HOME` if
set; one directory per checkout, so worktrees do not share it; the run
prints it, and `--build-dir` chooses another), but for Unicorn's kept
results (below), which every checkout shares. Objects are rebuilt when
their source, their compiler flags or any header they include changes (the
compiler's dependency files). Nothing the recompiler makes is cached between
runs (the recompiler's function discovery runs once per run, about 3 s, and
is shared by the forms, blocks and funcs suites), so a change to the
recompiler is always tested.

For overrides, the hot state generators and checks are compiled from their
Python sources with Cython into `<build dir>/python/`. Game values keep
Python's arithmetic (`annotation_typing=False` and Cython's safe inference);
bounded indexing and integer range predicates use native integers. The game and
the recompiler's generated code are unchanged. The local
extensions rebuild when their source, compiler, Python or Cython changes.
Native headers and Cython bindings are included in their build keys too.
State writes use native records with inline scalars and immutable byte
buffers. Snapshots and wire encoding read those records directly; Sparse
writes copy only their initialized runs. Range field and ownership checks
use native tables, with the source checker retained as a unit-test oracle.
On CPUs with AVX-512 integer multiplication, the driver's ordinary fill
generates eight consecutive SplitMix words together. Other CPUs, floating
fill and non-power-of-two data regions use the scalar algorithm. Both
paths produce the same bytes and leave the same generator counter.
Two compiler processes at most keep that build's memory bounded. Lifted and
hand-written C++ use at most sixteen compilers; state workers still use all
the requested CPUs. `DIFFTEST_PYTHON=1` runs the source
modules instead, for debugging and comparison. Both modes make and check
the same states, and use the same Unicorn reference keys.
The generators' random draws use `std::mt19937`, seeded through Python's
own `Random`, on libraries whose stream representation matches Python's
state. Python remains the fallback elsewhere. Mixed draws and the complete
engine state are checked against Python in the unit suite. This is only
the tester's input generator; the game's random number generators are unchanged.
Constant numeric rows batch those same choices and pack their bytes in the
native generator, preserving every rejection draw and the final engine state.
Placement probes, memory snapshots and the scan of passing fields operate
over native buffers. Findings retain the scalar check and its diagnostics.
Spec encoding batches records in at most 128 KiB and forwards larger payloads
directly, keeping the existing wire bytes and bounded memory.
`DIFFTEST_PROFILE=1` enables Cython's function profiling in a separate build
directory for profiling the generators.

The package installs its native import finder before any tester submodule
loads. An early import of a generator, the harness or `state` builds the
extensions in the default build directory and imports them directly; no
source module is later swapped out. `accelerate.prepare(build_dir, jobs)`
selects another build directory without replacing modules already imported.
The CLI prepares its selected directory after taking the heavy lock.
Set `DIFFTEST_PYTHON=1` before starting Python to use source modules throughout
the process, including when extensions already exist. Changing that variable
after importing the package does not change the process's mode.

To measure cold performance, use `--fresh` and an empty `--build-dir`, with
`CCACHE_DISABLE=1` if the compiler uses ccache. This rebuilds the test code
and runs every reference under Unicorn; previous timings can still guide
scheduling without skipping any work.

Every run, filtered or not, takes the machine's lock for heavy work
(`heavy.py`, which the game's test scripts take too, `tools/tests/heavy.sh`)
before it makes its tests, and runs at the lowest priority (nice 19): a
second run waits for it, as two side by side would each take all the CPUs
and finish no sooner together than one after the other. The kernel lets go
of the lock when the run ends, however it ends. Before running, a run says what the
plan estimates it to take and how many tests have no kept Unicorn
results. A run whose measured work alone is estimated at over
`harness.LONG_RUN_MINUTES` (20) stops unless given `--long`. Estimates
that exceed it only because of guesses warn and continue. Measurements
must match the reference mode: a kept run's time cannot be inferred from
its Unicorn time. Explicit instruction tracing (`DIFFTEST_TRACE`) or fill
tracing (`--fill-traces N` or `DIFFTEST_FILL_TRACES=N`, with N above zero)
always requires `--long`, checked before compilation. Unicorn's kept
results take at most 16 GiB
(`DIFFTEST_CACHE_GIB`), including sealed files from interrupted runs.
Each finished driver workload seals its output before its worker returns,
so a failed state generator or stopped coordinator does not discard that
work: the next run reads those files alongside its existing cache. An abnormal
driver exit can leave its last file incomplete; that file is excluded,
and unsealed parts are swept from every set after a day. A successful run
compacts the results it used into the usual cache files.

The tests run in driver processes, `-j` of them at a time (default:
`CIV3R_JOBS`, or one per CPU), each from a spec that a process of its own makes (making the
states takes long too) and streams to the driver through a pipe, a state at
a time, so that the driver runs a state while the next one is made. Neither
side holds a test's states together (a part of a test can have thousands of
states of a world each, hundreds of megabytes), and no spec is stored: a
full run's would take tens of gigabytes (`--keep-specs` keeps a copy,
below). The specs
are planned so that the processes finish together: from the time each test
took in earlier runs (`times.json`, kept with Unicorn's results, below), tests that take long have their
states split over several specs and the others share specs, and the specs
that take longest run first. Which spec a state runs in changes nothing in
its outcome. A test without generation timings stays whole: splitting it
would regenerate its earlier states in every part before the run knows
how expensive that is.

Unicorn's run of a state depends only on the state, the test (its spec
lines, with the addresses of its snippets), the test's own code, the
driver, Unicorn, and the C library and CPU (Unicorn's x87 functions call
libm's, which glibc picks for the CPU), so its result is kept for later
runs, in `~/.cache/civ3-difftest/reference/`, by a hash of all
of these, the checkout's path not among them, so that checkouts share
them. A test's own code is the pages that its snippet and the snippets it
calls were assembled to, with their bytes (`harness.own_pages`, the spec's
`I` line): a run can go anywhere, so the driver notes a run that runs,
reads or writes any other page of the code region (whose pages are
inaccessible on Unicorn's side while it runs), or past the code's end, and
keeps no result of it. The overrides suite's tests over files (dcl, text,
flc, pcx, then heap and sequence), which take Unicorn longest, are
assembled first, so that a new override's tests, which move the code of
the tests after them, leave theirs in place. Kept are the final registers and
status, and the pages it touched, with the words it changed or, for a page
with many, a SHA-256 hash. A state with a kept result runs only the lifted
code, and is compared as with Unicorn, against the memory Unicorn's run
left, rebuilt from it; if a page kept as a hash is not the same after the
lifted run, the state runs again with Unicorn (and such pages are then
kept as words). So after a change to the lifted or hand-written code
alone, a run gives the outcome of one with `--fresh` (which runs Unicorn
for every state, and keeps its results) but runs Unicorn only where such a
page now differs. The line after the run says how many states' results
were kept, how many of those states ran again, and how many reached other
tests' code. A change to the driver, Unicorn, the C library or the CPU
makes a new set of results; the results used last are kept, of every set,
up to 4 GiB.

The detailed report is `report.txt` in the build directory. A failing
state's differences read the compiled code's value / Unicorn's, and an
address in the overrides suite is followed by the named global or the
tester's dword it is in (`temp_str+0x8`, `tester.LOG_COUNT`: a call
made on one side only). The exit
status is 1 if any test has a state that differs beyond its known
difference (below), or compares no state, or if in the default run a known
difference shows up in more states than recorded, or in none, or if the
lifter warns about anything but the expected (below).

On hosts other than x86-64 (aarch64 Linux with 4 KiB pages;
`tools/tests/container.sh arm64 difftest` runs it in a Fedora container
under qemu-user), binutils are the x86-64 cross tools, `x86_64-linux-gnu-as`
and so on (Fedora's `binutils-x86_64-linux-gnu`; `DIFFTEST_BINUTILS` sets
another prefix), and the host CPU cannot run x87 code: Unicorn is the
reference for every x87 test, the tests in which it is wrong
(`known.needs_host_x87`: transcendentals, partial remainders, C1 after
compares, some NaN and infinity operands of `fscale` and `fxtract`) are
skipped and counted in the summary, and the known-difference counts are not
compared. On x86-64 a run fails if that list misses a test in which Unicorn
disagrees with the host CPU, or, in the default run, lists one in which it
agrees.

## Lifter warnings

The lifter's diagnostics for the test code (the ones the game build writes
to `*_warnings.txt`) are checked: two kinds are expected and counted in the
summary, flags read after a `div`, which leaves them undefined (the tests
mask them), and lift errors in tests whose known difference allows the trap
they cause (`shld r16`). Any other warning, such as flags read after a call
whose callee does not return them, means the lifted code is not what the
test meant to check, and fails the run; the report lists each with the
tests it is in.

## What counts as compared

Each state ends one of three ways, counted separately in the summary:

- compared: both sides finished and their final states were compared (or
  their statuses differed, which fails the state); a compared state passes,
  fails, or differs only as its test's known difference allows;
- trapped: both sides trapped the same way (#DE, a fault), so only the kind
  of trap was compared;
- inconclusive: nothing was compared: a whole function ran into Unicorn's
  limit (below), returned anywhere but to its caller in Unicorn (through a
  stack slot that no longer held its return address; the lifted code
  returns structurally), ran out of demand pages (below) on a load, called
  through a pointer to no function (a state's garbage vtable, which Unicorn
  runs from wherever it lands in the tests' code until that faults, so that
  the place of each test's code decides what happens), or over/underflowed
  the x87 stack.

A test whose states were all trapped or inconclusive fails ("compared no
state"), unless it expects every state to trap (`Test.traps`, the `#DE`
cases), where trapped states count as compared; an `overrides` test fails
too where more than a fifth of them were, unless it says why ("Reachable
states", below).

Every state runs under two limits, so that code that does not end cannot
hang the run: Unicorn stops after 2 million translation blocks, and the
lifted code after 2 s of CPU time (status `timeout`). A lifted side that
times out where Unicorn finished fails the state. Where Unicorn runs into
its limit, the lifted code is not run: in a whole function the state is
inconclusive (a random state may never end it), in any other test it fails
(snippets end by construction, so the test is broken). A test that runs
much longer by design has limits of its own (`Test.limits`): the dcl
test's, which compress whole saved games, the flc test's, which decode
whole animations, and the pcx test's, which decode the largest images.

The fixed regions (data, relocated globals, scratch slots, stack, and the
BIG region of the tests that have it) start every state filled from the
state's seed, a page at a time as either side first touches it, with the
words a fill of the whole region would put there. A page that neither side
touched holds the same words on both and is not compared. Full pages that
the state's input overwrites need no fill, and contiguous input pages are
made accessible together. Code is read-only on both sides: stores fault,
so its unchanged bytes need no comparison after each state.

Memory outside the fixed regions (and the code) is mapped on demand: the first access to such a page maps it on
that side, filled from the state's seed and the page address, so wild
pointers read the same values on both sides instead of faulting, and every
page either side touched is compared. Page 0 is also mapped after 4 GiB on
the lifted side, which does not wrap addresses. Each side gets up to 256 such
pages per state; after that, accesses fault. Writes to the code still fault.
The two pages the driver itself uses (the return address that stops
Unicorn, and the descriptors it enters user mode with) start every state
afresh on both sides and are compared too, so a wild store into them
cannot break later states.

Function tests run 24 states and up to 72 reserve states while none has been
compared, and in about one state in four fill memory with small values, so
that loops over counts and lists read from memory end. Some loops end only
for related arguments, mostly over element ranges (`std::vector` erase,
copies and fills): the functions in `gen_funcs.RELATED_INPUTS` get such
arguments in every state, and the reserve states of all others give their
first stack arguments and the object in `ecx` the shape of element ranges,
with a step that most element sizes divide. Functions the wrapper cannot call (code that pops its
return address, loads `esp` from memory or returns through another stack
slot, mostly case labels and epilogues found by the code-pointer scan), and
two whose loops no random state ends (`gen_funcs.NEEDS_RELATED_INPUTS`), have
no test of their own. They are tested only if they are in the call tree of a
tested function, which few are: the summary counts those that are not tested
at all, and the report lists them.

## Reachable states

The `overrides` suite tests hand-written functions on the states the game
can reach, not on random bytes: a state that no game makes mostly crashes
both sides the same way (trapped) and compares only the kind of the trap,
and the states that would have found a difference are not made. Keeping
the original's crashes is no goal, and hardening code against input the
game never gives it is for much later. So:

- by default the generators make what the game's own code leaves: counts
  that match their arrays (a section's records, a list's ints, a record's
  own arrays), pointers that are null or point to what they should, and
  fields in the ranges that the readers or a reset give, random bytes only
  where the code under test reads no decision from them;
- an edge case that the game reaches, at a modest rate, with a comment that
  says how: a count without its array (a borrowed RACE list or GOVT
  relations, a failed allocation), RULE's spaceship count above 100 and
  negative (its reader clamps it), a PRTO list whose count differs from
  its vector, old files' shorter records, a section of an unexpected
  count, which the readers show an error for, and failed allocations,
  which the C runtime handles and the game's code meets only when memory
  runs out;
- no draws that exist only to crash: the counts that the readers and
  setters allocate for unchecked (negative ones, those whose size
  overflows, those the tester's heap cannot hold), RACE ids that assign
  past their array, a list's count without its vector, an enumeration's
  values outside its range used as a count (`records:<n>`, `biq-length`).

Where a state does not fit in the data region, its records go elsewhere
rather than being left random or capped: the tests of
`gen_overrides.WIDE_KINDS` (the scenario that the writer writes, with up
to three records of every section) also place into the first
`WIDE_ROOM` bytes of the BIG region (`Test.big`, `gen_overrides.Layout`),
and their world's files have room for what is written to them
(`files.ROOMY_CAP`). Their layout also has the deep stack
(`harness.DEEP_STACK`) right below the stack, so that a frame larger than
the stack holds, the new game's setup's of 0x6cc20 bytes, reaches memory
there; their dead stack starts at it, and the call log masks addresses in
it as it does the stack's.

Every state starts with the image's initialised data, as the game's
memory does from its start (`gen_overrides.ImageData`, the driver's
`opt_image`): the raw data of the image's sections but code and
resources, at its relocated place in ABS, each aligned dword that points
into the image's data relocated as the copies' references are, which the
spec's R lines give the driver once (it overlays them on the fill of the
ABS pages it fills). What a state writes takes their place. The
uninitialised data after a section's raw data (the globals the game sets
at run time) is the generators' and the fill's, but for a short reviewed
list of its globals that the game never writes (`gen_overrides.UNWRITTEN`,
each with its evidence), which keep the loader's zeros. A buffer that the
game holds cleared and that is too large for the spec (a surface's
pixels) is a state's zero span (`State.write_zeros`, the 0 lines).

A state that the original does not run to its end (trapped on both
sides, or inconclusive) is one that no game makes: the game's code does
not crash on what the game gives it. Such a state fails its test, in
every run: a generator that broke an invariant of the game (an id without
its record, a count without its array, a pointer to garbage, an object a
stub never built) is to be fixed, not tolerated. The report counts them by
group and sums them by where the original stopped (the game address, from
the copies' places), with the groups they are in. A test whose states all
trap (`Test.traps`, a #DE that it checks) compares the trap's kind, and its
states count as compared.

A state whose outcome depends on the bytes it does not write reads
garbage, which no game gives the code, whether or not the original crashes
on it. So each state that the test compared (the original's lifted code
against Unicorn's run of the original) keeps that native run's initial and
final memory and runs the lifted original once with another fill
(`driver.cpp`: `check_fill`),
and fails where the two runs end otherwise: in how they ended, the
registers (as compared), the values the function left on the x87 stack and
the x87 control and condition bits, or a byte of memory either run changed
or the state wrote (the call log among them), but for the dead frame below
the stack. A byte that both runs left as their fill is no outcome; one that
each run holds from the same other place of its fill is a copy (a struct
copied whole with its padding, a buffer copied as it is), which decides
nothing and fails nothing: four differing bytes or more at one shift, or
fewer at a shift found so in the same state; the bytes left, Unicorn's traced run of the original on the first fill tells a copy of: where the last read of the fill before a byte's last write took both runs' values of the byte (a local's padding copied into each element of an array it fills, which a dword read takes with the fields beside it). Nor does a byte of new heap memory that a reader the heap audit lists as masked (`tools/recomp/data/heap-reads.toml`, `docs/re/heap.md`, "Classes") read of the fill: a field whose bits the code changes some of and keeps the rest of as the heap held them, which the game masks out of every decision (a new terrain record's flags); Unicorn's traced run on the first fill says which reader read it (the spec's `Z` line has their places in the copies), and the report counts such states apart ("masked only"). So does a byte that a reader of an unset stack byte copied into a field nothing reads (`tools/recomp/data/stack-reads.toml`, each with its documentation: the replay entry's last bytes, `docs/re/saves.md`), whose write the trace finds after that reader's read. Where the game's own outcome depends on what the heap or the stack held before (implode's
reads past its input, a record cut short whose flavours the reader ORs into a field nothing
set, a tally of players[-1] that a race no player plays adds to, which is another global's),
the state writes those stale bytes itself, so that they are part of the state and no
fill (`gen_overrides.STALE_HEAP`, `STALE_STACK` and `STALE_BELOW_PLAYERS`, and the DCL test's
work buffer). The lifted code stands for the
original here: it was just found to run the state as the original does, the
other suites test it instruction by instruction, and it is native, so the
check takes no run of Unicorn's (and keeps none: the switch is not part of
the tests' keys). With `--fill-traces N` (or `DIFFTEST_FILL_TRACES`; none by
default, as a trace runs Unicorn twice with a hook on every instruction and
can take a run from minutes to an hour), for the first N failing states of
each test Unicorn runs the original on both fills with a trace, which gives where its runs went apart and the last
read of the fill before (or the last write of the first differing byte and
the read before it), and says where Unicorn's run on the second fill ends
otherwise than the lifted one. The report sums the failing states by group,
by what differs and by those places. The check is part of every run.
There are no fill exceptions (`fill.EXCEPTIONS` is empty). A failure needs
a reachable state with its constructor fields and the bytes legitimately
left stale supplied by the generator; an impossible state must be removed.

Invariants that every state of the game keeps are checked as each state is
made (`invariants.py`, at the end of `gen_overrides.make_args`), from the
state's own writes and its layout's placements (a byte the state leaves to
the fill is unknown): the scenario's section counts are never negative
(RACE's at most 32) and each array is null or holds its count's records; a
player in the game has its index as its id, one played by a person is in
the game, its civilization, government and difficulty index records and
its research is a tech, the future techs' (the count) or none; no player is
at war or has a treaty with itself, and wars, contact (bit 1) and treaties
(bits 1, 2 and 4) are the same both ways; treasuries are never negative,
and the game's difficulty is a record's; the map's tiles are its count's,
placed, with a resource of the GOOD records or none and a territory of a
player; the city and unit lists' slots reach their last (within their
capacity), each empty or an object whose id is its slot (none holds the
list-item base alone, an object at 0), a city's or a unit's owner a player
and a unit's type and civilization records'; a player has at least the
cities that the list holds of it and that the worlds name, and its capital
is none or a city of its own in the list. A
pointer counts as placed where it reaches into a placement of the layout
or bytes the state wrote (a record of which the code reads some fields can
be those fields alone, `unit_queries.place_strided`), or lies in the image,
the code, the output region or the stacks. The worlds name the objects
they place away from the globals for the code to read as a player, a unit,
a city or a tile (`invariants.register`: the query and record kinds'
players, the record kinds' units and cities, the moves' cities), which are
checked as those at the globals. A state that breaks one fails its generation with
`InvalidState`, naming the invariant (its `invariant`) and the field (its
`at`), rather than crashing the original in the driver. Generators make
by-other fields both ways with `invariants.mutual`, `wars`, `contacts` and
`row_both_ways`; where kinds write the parts of an invariant apart (a
world's players in the game, an entry's globals' people, a world's cities
and the counts and capitals that the worlds over it choose), the state is
settled to keep it after they all have run (`invariants.settle`), which
keeps every choice that already keeps it.
Invariants of one world's objects stay with the world that makes them: a
unit is in no chain of armies that comes back to it
(`unit_queries.make_world`).

The stubs of game functions answer what the real function can return,
not what the queue of results gives, which is any dword (#270). Each game
stub whose function's callers read its result (the recompiler's analysis
of the callers' reads, registers.py: a known read of al, as a value or
by a push; reads of the bits above it alone are merges, what a function
that returns nothing leaves under a byte its caller writes) declares the
range of that result (`answers.py`: a bool in al, a span, some values, a
record's index below the scenario's count of them, an object of the
state, with the reason), and the tester refuses one that does not
(`gen_overrides.check_answers`, and for a test's own stubs `prepare`).
A body that takes its answer from the queue maps it into the range
before each return (`answers.fit`), keeping one in it; every declared
stub checks its answer at its returns and traps (ud2) outside the range,
which the report names as the stub's check, so that a body that answers
beyond its range fails its tests. The callbacks that stand for one game
method each declare theirs too (`answers.CALLBACK_RETURNS`); the generic
thiscall ones (`thiscall1`, ...) stand for any method of their convention
and answer a bool, 0 or 1, which a caller that reads al alone takes, as
MSVC's callers of a C++ bool do: one called from an indirect call of the
original whose caller reads more of eax (each overrides test's table of
those calls' return addresses in its copies, `ANSWER_SITES`) faults, and
the state fails, so that a slot whose result the code reads takes a
callback of its own with the method's answer; the report lists those
calls by their game addresses. The C runtime's indirect calls are left
out, and its cdecl and stdcall callbacks keep the queue's results, as
its tests' callbacks and import stubs stand for the runtime's and
Win32's behaviour.

The guard sees only crashes: a generator that misses reachable
cases without crashing passes it, and what covers that is the planted
bugs of the self-check (below), each of which a reachable state must
catch, and the coverage of the originals.

A function high in the call graph (a turn, a player's start of turn)
reads most of the game, and a world for it is mostly made-up state that
fills the data region and reaches what no game reaches. Such a function is
checked in the states of real games too, by the shadow check
(`docs/ARCHITECTURE.md`, "Testing aids", `tools/tests/shadow.sh`), which
runs it beside its original at each call in the golden master's sessions;
its tests here are then for the paths that no session takes.

## Coverage of the originals

Every run reports what the states reach of each hand-written function's
original under Unicorn (`report.function_coverage`): of its blocks (the
recompiler's), those a translation block Unicorn ran covers the start
of, of its conditional branches those taken both ways and one way, how
many blocks it never reaches and where the states stop (each block never
reached that a reached one leads to, in game addresses), the least
reached functions first. A function's tests are those of the groups that
have it hand-written: an override's own, and the dedicated tests (dcl,
text, flc, pcx, heap, sequence) for each function they drive. The driver
notes the blocks of the overrides tests' code that each state's Unicorn
run runs (`opt_cover`) and keeps them with the state's result, so a
state whose result is kept counts as one run anew.

A test whose states never reach the original's interesting paths passes
as well as one that covers them, so a function whose states reach less
than `coverage.FLOOR` of its original's blocks fails. `coverage.EXCEPTIONS`
lists the blocks of a function that no state can reach, with the reason
(a path no caller in the game takes, an error path that no state can make):
the function's other blocks must then reach the floor, and a state that
reaches a listed block, or a listed address that starts none of its blocks,
fails the entry. A reason rests on the code and on what the readers and
the editor allow, not on what the install's files happen to hold. The fix
for one under the floor is its generator's, not the list. A run of all the
overrides tests fails an entry that its function no longer needs. The floor is enforced in
every run, including filtered runs; `--coverage-floor` remains accepted
for existing scripts.

## Real values

What the generators give a function is checked against what real games
give it (`ranges.py`): `tools/tests/ranges.sh` plays the golden master's
sessions on a shadow build (`-DCIV3_SHADOW=ON`, every hand-written call of
which goes through `civ3/state/shadow.cpp`) with `CIV3R_RANGES`, which
records at each call of a hand-written function its registers eax, ecx and
edx, its first 12 stack dwords and the globals that overrides.toml has the
tester set for it, and at each value hash and every 200000 calls (up to
200 times a session) every field that the value hash's walk reaches
(`civ3/state/value_hash.cpp`), by its base: a static object (`players`),
an element of an array in one (`players[]`), or an object elsewhere that
the walk reaches (`units[]`, `scenario.map.tiles[]`,
`scenario.buildings[]`). The sessions' records are merged into
`tools/recomp/data/ranges.json`, the values of the user's own
runs, nothing of the game's files:

```sh
CIV3_DIR=$PWD/game_gog tools/tests/ranges.sh build-shadow /tmp/ranges
```

An input's record is how often it was null, a pointer (an address of guest
memory or of an image) or another value, the least and greatest of those,
and what the pointers pointed into, of the last walk's objects
(`units[]+0x0`); a field's, its type, size and place, how often a pointer
was null, how often an integer held an address (a vtable's), and the least
and greatest of its other values.

Each state of an overrides test is checked as it is made, after the
invariants, on what it writes after the image's globals: its function's
arguments and globals (null where the games never had them null, a pointer
where they never passed one, another value outside theirs), the fields of
the object a pointer argument points to where the games' pointers all
pointed to one kind at one offset, the static objects' fields, and the
objects those lead to: the units and cities of the lists by id, a city's
citizens, the map's tiles and the arrays that pointer fields point to.
What the record has nothing of (a function no session calls, a field no
walk reached) is not checked; the report lists the functions. The report
counts the states with a value outside the record by group, and each
group's by input, apart for the random states and the edge states, and
fails their tests.

When placing only some fields of a record array, give `place_strided` or
`place_records` its base in `ranges.json` (`base="scenario.worker_jobs[]"`,
for example). An unused record address can coincide with another
allocation; the base keeps the check from combining their fields.

Pointers and kinds are strict: an input or field that is null where the
games never had it null, a number where they always had a pointer (a
vtable, a pointer field), or a pointer argument to an object of another
kind than the games passed fails. A number passes inside its record or
inside the game's own limit of it, `tools/recomp/data/limits.toml`: the
range the game's code allows, each with where (a reader's or a reset's
clamp, the editor's limits that the resets give, the code that makes the
value), such as a map's width and height, which the new game's setup
clamps to 16..362 and makes even. A limit needs the game's evidence; none
is added only to pass a generator's values. The sessions all play the
default rules, so a field of a scenario's records (`scenario.governments[]`,
`scenario.unit_types[]`) and the scenario's count of them also pass inside
what the install's own scenario files hold (`real_biq.field_values`,
`real_biq.counts`): a game that loads one of them holds those values.

A value outside the record that the game reaches all the same is an edge
case, which its generator marks with `ranges.reached(state, where, why)`,
`where` an address of the state or an input's name in the record (`ecx`,
`s0` for the first stack dword, `g:<global>`), and `why` how the game
reaches it, as "Reachable states" asks; the check passes it.

## Known differences

Where the recompiled code differs from the CPU by design (x87 values as
doubles, libm transcendentals, untranslated `shld r16`, a few game functions),
`known.py` says exactly how much: each entry matches tests by group and
description and allows only certain differences, checked by the driver in
every state. Most allow one x87 stack register to differ by a tolerance:
the reference rounded to the nearest double (`fild m64` above 2^53, the
constants), a number of ulps (rounding and precision control, `fpatan`,
`fyl2x`), ulps plus `|x| * 2^-64` for the trigonometric instructions, whose
argument reduction differs, or the reference converted to a double for
results outside the double exponent range. Others allow a float in memory
to differ by ulps, a float or double stored in the subnormal range to differ
by one step (the x87 rounds such results twice; x87 game blocks), the
status-word bits of `fprem` quotients (and for partial remainders C2 and
ST(0)), or a trap on one side (`shld r16`). An entry may allow a call of a
stub, with its arguments, to be in the call log more or fewer times,
anywhere (`known.Call`): the logs compare as the same
with every such call left out and as many others, where neither ran out
of room, and the stub takes no result from the queue, so that the calls
after it get the same results. An entry may name the registers and the memory
that may differ (`known.Range`: from 0, from a register's value in the state,
from a pointer that Unicorn's run left at an address or in a field of a
register's object, or in any object of a class, by its vtable), and may hold
only in the states whose original run shows a game bug's precondition
(`known.Ran`: Unicorn ran some of the original's addresses and none of
others, or a block of its run started at one, which a jump to it gives and
running on from the code before does not; the captive's way home,
docs/re/units.md, "The fleet's AI"); in every other state
the test compares exactly. TOP, the control word, the other status bits and
registers, and all other memory stay exact. A state that differs
otherwise fails its test, whatever its group shows otherwise.

An allowance can also require exact initial input bytes (`known.InitialBytes`),
through a register pointer or a pointer stored at an offset from an initial
register, such as a stack argument. Every byte condition must match in addition
to a `Ran` alternative. Include the NUL when matching one particular string:
its longer prefix-sharing versions must still compare exactly. The driver
captures these conditions before either implementation can modify the inputs.
For an original unset read that decides an output, `Allow.known_fill` can
explicitly classify its fill difference too. This requires exact initial bytes
and a `Ran` path, allows only the listed registers and exact memory ranges,
and still fails on every other differing output. It does not change the fill
behavior of existing allowances; the report counts these departures separately.

Each entry records how many states show the difference in the default run
(`python -m recomp.tests` with no options other than `--game`, `--filter`, `-j`
and the report options); more fail the run, and so do none, except for entries
recorded with 0, which only larger runs need. The counts were taken on an
AMD Zen 5 with glibc's libm: on another CPU or C library the host-CPU and
libm results can differ, and `--ignore-known-counts` skips the comparison.

```sh
.venv/bin/python -m recomp.tests.selfcheck
```

checks this bookkeeping, the known-difference tolerances, which NaNs in
memory compare equal and both time limits (with a lifted function replaced
by an endless loop) on tests with known outcomes (which give the same
output with Unicorn's results kept from a run before), which lifter warnings
fail a run, that an object is rebuilt when a header it includes changes,
that the flag-passing edge cases fail when bugs are planted in the
lifter's flag passing (tail jumps, or only conditional ones, that do not
publish entry flags, flag returns not passed on to tail-jump targets,
entry flags not passed on through calls), also with Unicorn's results all
kept from the run without a bug, that the `overrides` suite fails
hand-written functions with planted bugs (an off-by-one, a comparator
called with its arguments swapped, an argument slot the original writes
left alone, unsigned compares, predicates of a global true or false in one
state too many or reading it as a byte or a word, a block another thread's
lock made unneeded not freed, the last error lost, another ecx on return, a
call's return address pushed as the call's own address, a random step that
takes the bits from the state before it, a float-to-integer conversion
that rounds to nearest or leaves ST(0) on the stack, random numbers multiplied
whatever the precision control or of the limit's high word too, a tile
lookup that reads the tile count as a dword or rejects tile zero, a
tile index with x not halved or the full width as its row stride, a
coordinate left unwrapped at the far edge or wrapped by the other axis's flag, a
coordinate on the far edge taken as in bounds, an arena that compares sizes
unsigned, grows when fixed or shows the size asked for as its free bytes,
an `operator new` that clears `object_arena` when `malloc` fails or shows
its message with the caption for the text, a DataIO constructor that leaves
its reserved field, a `set_block` that leaves the last element's size out, a `serialize` that
swaps reading and writing, a record written with the header in its size, read
with only the FOURCCs' low bytes compared, a byte past the block from a
longer record, the bytes it copied returned, or copied as `memmove` does
over an overlapping block, an error message that takes the code without
`has_code`, an import called with another lock or its result dropped
(`_unlock_fhandle`), a Win32 error at the end of the EACCES range taken for
EINVAL, a text-mode read that keeps the CR of a CR LF, the end of a file
taken for an error, an append that seeks to the start, SEEK_END refused,
a CRC-32 inverted before,
repetitions extended only from 12 bytes, data that ends right after the
end code refused, a frame with ebp where the bit reader saves edi
(the DCL's, with its edge cases only), a DELTA_FLC count of -128 that
fills 128 words,
every direction below one counted rather than the mask's, a direction's
first frame decoded into the player's sprite rather than the target's (the
FLC decoder's, with its edge cases only), a text reader's open whose search does not go round from the
start, that compares keys with their case, a reader's constructor that returns with another ecx or edx, a
read_line that keeps the white space around a line, a
trim that stops at the string's start, a search path without its last
folder, a mapped file that keeps its size less one, made without being
emptied, or closed with its mapping kept (the text test's, with its edge
cases only), a PCX run one pixel longer, a negative palette entry
loaded at its low byte, a try level left at 0 around a destructor, a 16-bit
line converted through the other format's table or pushing its last call's
own address as the return address (the PCX decoders', the same way), a
release that leaves the blocks it frees in the surface, an init that keeps
the surface's jgl flags when given others, a create that pushes its first
call's return address for the delegate's, a reader that adds the extension
to a name with a dot or gives the jgl surface the list's palette without a
palette mode (the engine surface's, the same way),
an array's destructors run from its first element, an array
iterator that pops no arguments,
an atexit table grown by one entry rather than 4, a `_nh_malloc` that gives up after the new handler
freed something, an `operator new` without the new handler, a free that
frees nothing, a realloc that leaves the size unrounded, a calloc whose
memory is not zeroed, an `_msize` that passes HeapSize a flag, a
`_heap_init` that keeps another choice (the heap's, with the heap test),
an integer with a precision padded with zeros,
and in the test-only overrides a virtual method called twice or with
another `this`, a COM method with its arguments swapped and another global
read) while their recompiled
originals pass, and the
static checks below on small programs with known answers. The planted-bug
check needs the game, from `CIV3_DIR` or `game_gog/`.
Its common code is generated and compiled once with all CPUs, then forked
workers share those objects and link only their own planted changes.
Their executables, specs and image files stay in separate directories.
Rounds keep native C++ callers apart from the functions they call too:
the harmless change that halves on-map x before truncating it must pass
without inheriting a planted bug in its tile lookup. The terrain writer's
states include the reader's default of zero for a missing `unknown_80`,
which the writer must replace with 3.
Its PRTO writer mutation skips the first item of each list; omitting the
length check changes nothing on the writer's streams, which take every byte.
Like the main tester, selfcheck requires `--long` for explicit tracing or
rounds whose measured work exceeds the 20-minute estimate. Cold guesses
alone only warn.

Useful options: `--suites forms,edge,sweep,x87,blocks,funcs,overrides`, `--states N` (random
initial states per test, default 48), `--seed N`, `--blocks N`, `--funcs N`,
`--instances N`, `--filter REGEX` (on test group or description; `^dcl$` runs
the DCL's test, `^flc$` the FLC decoder's, `^pcx$` the PCX decoders',
`^text$` the text reader's, `^override NAME$` an override's; the overrides
suite makes only the tests the filter can pick, which are the same as in a
run of all of them), `--again` (after the run, each line read from standard
input rebuilds the hand-written code that changed and runs the same tests
again, without making them anew: for work on a hand-written file), `--corpus PATH` (repeatable: the dcl, flc, pcx
and text tests' files and directories instead of the default ones), `-j N`
(compile and run jobs, default: the number of CPUs), `--all-failures` (also show states with
known differences in the report), `--ignore-known-counts`, `-D NAME=VALUE` (a
preprocessor definition for all compiled code; `-D RC_HOST_ALIGNED_ATOMICS_ONLY=1`
runs ARM64's unaligned-atomic code, see `runtime/include/rc/guest.h`).

## Suites

- `forms` (`gen_forms.py`): every distinct instruction form in the code the
  recompiler discovers in `Civ3Conquests.exe` and `jgl.dll` (iced `Code`,
  operand classes, addressing shape, prefixes), using up to six of the game's
  own encodings per form. Memory operands are pointed into a scratch area,
  absolute ones relocated into it. Shift/rotate counts in CL run in count
  classes (0, 1, below/at/above the operand width, 32 and up).
- `edge` (`gen_edge.py`): hand-written edge cases (counts, multiply/divide
  overflow and #DE, bit tests with far offsets, string instructions with
  `rep` and DF=1, atomics, also on unaligned addresses, high-byte registers,
  lazy flags whose operands change before use, calls, `ret n`, loops, switch tables, also ones whose
  bounding compare does not hold on every path to the jump, flags passed
  between functions, `popfd` of the system flags IF, IOPL, NT, AC and ID,
  the CPU probes' ID and AC toggles, jumps that resume a running function:
  `longjmp`, SEH `__except` blocks and C++ catch continuations, and returns
  that pop another return address than the caller's call pushed, like jgl's
  CRT `exp` helper). Flags pass between functions in
  `c.rflags`: returned by a callee, also through a tail jump, a chain of
  two or a conditional tail jump, and to a target that leaves some of them
  alone; and read on entry by a callee, reached by a call, a tail jump or a
  conditional tail jump, also through functions that pass them on without
  writing them (`emit.analyze_flags`' fixed point). The lifted side starts
  every state with random flags in `c.rflags`, so a missing publish reads
  wrong flags instead of the all-clear default.
- `sweep` (`gen_sweep.py`): every integer instruction the lifter translates
  in every operand size and kind, including encodings the game never uses,
  with register operands that repeat or share a register (`xadd eax, eax`,
  `add ah, al`).
- `x87` (`gen_x87.py`): every load/store format, arithmetic in all operand
  forms, compares feeding `fnstsw`/`sahf`/`test ah`, `fist`/`frndint` in all
  rounding modes, constants, transcendentals, control/environment
  instructions, compiled-code sequences (`_ftol`, the CRT's `exp()` core),
  NaN bit patterns (propagation, real indefinite, signs) compared exactly.
  Special values come in two groups: NaN, infinities and zeros, which the
  double model handles exactly, and values at the ends of the double range,
  whose arithmetic results the x87 keeps in its wider exponent range.
  `fscale` and `fxtract` also run with explicit operands, one test for each
  pairing of zeros, infinities, NaNs and a few finite values.
- `blocks` (`gen_blocks.py`): straight-line runs of real game basic blocks,
  ending before `fprem`, `fprem1`, `fyl2x` and `fyl2xp1`, which QEMU computes
  in double precision (the forms and x87 suites check them against the host
  CPU). AF, which is not modelled, is masked where `pushf; pop` moves it into
  a register, and in the registers, stack slots and PF/ZF it reaches. A
  float or double that Unicorn stored with `fst`/`fstp` (and nothing wrote
  over afterwards) compares equal where it is a NaN on both sides: random
  memory operands hold NaNs, whose bits QEMU does not always handle like the
  x87 (it does not quiet the signalling NaNs `fld` loads). All other memory is compared exactly.
- `funcs` (`gen_funcs.py`): whole game functions (with every function they
  call or tail-jump to) that need no imports, switch tables or indirect calls, run with their
  real control flow.
- `overrides` (`gen_overrides.py`): every hand-written function of
  `civ3/overrides.toml` (`docs/ARCHITECTURE.md`, "Hand-written functions"),
  compiled from `civ3/` into the driver, and its recompiled original, each
  against the original's bytes under Unicorn, in two tests from the same
  states and the same run of the original: the recompiled function's test
  calls the original through a slot (`harness.SLOT_CALL`), and the
  hand-written one's is its variant (`Test.variant_of`, the driver's `D`
  lines), whose lifted code's calls through it go to the hand-written
  function instead, so the original runs under Unicorn once for both, and
  the states are made and sent once; but not the entries of dropped libraries (`dropped = true`), which
  leave the original's work out (`docs/ARCHITECTURE.md`, "Dropped
  libraries"). Compared is what the calling convention makes visible: eax (edx
  for 64-bit results, the x87 stack for ST(0) results), esp after the return, the callee-saved registers and
  memory, but not the called function's dead frame below the esp it returns
  with, nor ecx, edx otherwise or the flags. Of that dead frame, which
  holds the frames of the function's callees too, each byte is compared
  where the code that wrote it last in Unicorn's run keeps it (`B ...
  writers`): the driver follows the frames of the copies of the originals
  there (their entries and code are in the `O` lines) and notes, for each
  write to the dead frame, the copy it comes from and the offset from that
  copy's entry esp. A copy of a hand-written function's original keeps what
  the entry's `keeps` lists, `keeps = { frame = [[offset, length], ...],
  registers = ["ecx[16:31]", ...] }`, the frame's bytes by offset from its
  entry esp (`docs/ARCHITECTURE.md`, "What a hand-written function keeps"),
  and, for the copy that the test's own code calls, what it writes above
  the arguments its `ret` pops, its callers' memory, which they read: a
  cdecl function's arguments, which it may use as variables, and what it
  writes through pointers (where its frame ends is in the `O` line). What
  the copies and stubs below it write into the frames of their callers is
  read, if at all, by code of the test, whose results show it; an inner
  copy's argument slots that its callers elsewhere use as variables are
  compared in that function's own test, where it is the outermost. A copy of
  a recompiled function, which runs as its
  copy on the lifted side too, keeps what the stack audit's runs read of
  its frames (`kept.json`'s `"recompiled"`, `docs/re/stack.md`),
  nothing for one whose frames they never read, as a hand-written
  function's `keeps` holds what they read of it; one whose `ret`s pop
  different sizes keeps its whole frame, as does code that is no copy,
  but for the frames of the stubs and callbacks below the esp a copy calls
  them with (what they push is the tester's: the HLE's imports
  they stand for leave nothing below the guest's esp, and what game code
  that the stubs stand for saves, where it matters, the call log has,
  below); so
  would the copy of an entry with `frame = true`, which no entry has. So a
  hand-written function that drops a byte that later code reads, or calls
  its callees at other depths than the original, fails where later code
  would read something else, and one that calls a stub whose frames later
  code reads at another depth fails by the esp in the call log. The
  registers: the parts
  of ecx and edx that an entry's `keeps` lists are compared (`G` lines with
  their bits), all of them with `frame = true`, here and in the dedicated
  tests' drivers (below). The suite refuses an entry without `frame = true`
  whose `keeps` lacks what later code reads of the function's frame and
  registers, which `tools/recomp/data/kept.json` lists
  (`docs/re/stack.md`; `tools/tests/kept.sh` writes it).
  The call log (below) holds each stub's callee and arguments, never a
  return address, and no kept byte holds one that a hand-written
  function's call pushes, so those push none of the game's. Recompiled
  code pushes the game's return addresses and the copies of the originals
  their own, and a dword that differs is the same where
  the reference holds a copy's address and the lifted code the game address
  it stands for (the `O` lines), in the bytes of it that neither side has
  overwritten since (a text buffer's bytes written over a return
  address). A function that hand-written code passes by its game entry
  (`civ3::entries`) for others to call through the pointer, and the
  original by its address, the DCL's callbacks that compress and
  decompress give implode and explode (`gen_overrides.BY_GAME_ENTRY`), is
  its copy on both sides: the copies of the originals take its copy's entry
  instead of the game's (`gen_funcs.function_info`'s `pointers`), and the
  tester's `civ3::entries` has it too (`gen_overrides.copy_entries`), so
  that both sides keep the same pointers (which a heap whose blocks
  overlap can write over) and call the original's copy, whose hand-written
  function has tests of its own. An entry's `heap` sets the stubs' heap's bytes, for a
  function that allocates more than the suite's 0x2000 (the DCL's work
  buffers). A test whose states run long by design has limits of its own
  (`gen_overrides.LIMITS`: the map generation's land step, whose noise
  maps take some 10^5 of Unicorn's blocks each). Where the code uses the
  x87, the states start with a few registers in use, as in `funcs`, and the
  x87 stack, control word and condition codes C0, C2 and C3 are compared
  too. The states start with 53-bit precision, Windows', and an
  entry's `precision` can list others (24 and 64 bits), with a pair of
  tests for each: the game's random numbers, whose product of the step and
  the limit 24-bit precision rounds. There are no demand pages, so a read
  past the end of the data region faults, as one into unmapped memory
  would in the game.
  Arguments come from the kinds each entry lists (strings and buffers at
  every alignment and ending at the last dword of the data region, counts
  around their lengths, enumerations through all their values, counts of records
  from none to their most, characters also above 255 and negative with a letter,
  digit or space in the low byte, arrays of elements of any size, sorted,
  reversed, all equal or laid out for qsort's pivot, and pointers to their
  elements, constructors and destructors for them that log `this`, the
  game's random number generator with states whose next step
  gives its edge results and limits around 16 bits, and the C runtime's
  `rand` with states whose next number is a multiple of n in half of them
  (`rand-hit:<n>`, for a draw of one in n), maps with edge widths,
  heights, wrap flags and tile counts, with and without their tiles, and
  coordinates and tile indices around them, the engine's arenas with edge
  sizes, free bytes and flags and sizes asked of them around their free
  bytes, DataIO objects of edge sizes, with and without a block, and
  records of their FOURCC or another, shorter, longer and overlapping the
  block, tiles (`world.py` describes the game's objects by field name) and
  their four records, of the versions that change how they read, each
  shorter, longer, empty or of another FOURCC, objects of a given size and
  vtables in globals whose slots are callbacks, for the virtual calls of the
  code under test, small worlds (a map whose tiles call copies of the
  game's tile methods, and players), a map of a few tiles whose methods
  are callbacks, a few landmasses, a lookup of the GOOD count in its own
  vtable and as many resources' counts (`map-tiles`, for the TILE
  section's reader and the map's sections' and records' writes), flags and choices among a few values
  whose edge cases meet every other argument's, players (`players.py`) with
  their lists, arrays and records, the buffer their write writes and the
  record their read reads, made for each save format and with each part
  failing, short or empty in an edge state, units with their escorters'
  ids and UNIT records of every save format's size, of version 2, 1 and
  others, in the unit list with escorters of their own there, cities whose
  parts and citizens have callbacks for their record methods (the parts'
  read copies the record into the part), and their records of every
  version and format, the citizens in each order and a failure at each
  record (`cities.py`), cities of a world with what their turn reads
  (`city_turn.py`, over `city_queries.py`'s), the scenario's
  records and objects (`biq.py`, `rules.py`, `sections.py`) in files that
  streams read (`files.read_stream`), whole, cut short at each field or
  past the file's end, of each count, and its arrays of them, the
  scenario's fields of each version their readers tell apart, the
  scenario's folders, search folders and fantasy flag with names whose
  candidates are files (`paths.py`), saved games of each format,
  compressed or not, among the files, the temporary file that compress and
  decompress write through and the DCL callbacks' streams (`saves.py`),
  the autosaves' folder, names and labels with files at the paths they
  make and in the folder (`autosaves.py`), the start-up's language, the
  popups' labels and the default font with files at the folders it makes
  and the stale font file it removes (`startup.py`), BIQ files of sections in any
  order, cut at a section's end or in a record, with the files of the
  default rules and conquests.mb, the scenario they load into, the
  scenario that the writer writes, with every section's count small or
  negative and as many records, in the BIG region too, with a world whose
  files have room for them, and the request masks, and for the scenario in a saved game
  the temporary files' names with the world's files of them, there or
  not, read-only or directories, a scenario's BIQ data of sizes around
  its file's capacity, and a scenario and its "BIC " record, whole,
  short, long, empty or of another FOURCC, whose folder is the
  scenario's, the same but for its case, or another (`scenario_file.py`),
  the campaigns' record with a few entries of the world's files' names and
  room for more or none, its file there, empty, a directory or read-only,
  the campaigns' labels that are prefixes of the scenarios a listing finds,
  Labels.txt with its section or without, the scenario's civilizations and
  difficulties, the Campaigns screen and the Hall of Fame's lists, and
  HighScores.cv3, none or lines as the game writes them, with a stream and
  a handle free for the writer's fopen and nothing failing that the game
  would crash on (`hall_of_fame.py`; the record's tests' FindFirstFileA and
  FindClose are the text test's for a name without a wildcard, the search
  path's, and `files.py`'s for a pattern with them, the create's listing),
  the scenario screen with its folders' flag and its list box, the
  screen's name lists empty or as the fill leaves them (sorted names of
  the world's scenario files, ids of the listings' order, the tags of
  their folders' games), Conquests!' search's list made or not and keeping
  earlier searches' files, the scenario's folders set or empty, a
  campaign's name and the list box's choice, and Latest Scenario in the
  preferences' table, a listed file's path in either case, another or none
  (`scenario_list.py`; the name lists' vtable holds copies of the game's
  item fill and name free, and nothing fails that would leave an item
  without a name), the engine's INI files, their folder, name and section
  null, empty or set, and folders and names around the 0x200 bytes of the
  path (`ini_file.py`; GetCurrentDirectoryA gives the game's folder),
  the engine's Windows file box, its file to start at, filter, extension
  and folder, and the dialog's answer, cancelled, a path or a name
  (`file_dialog.py`; GetSaveFileNameA and GetOpenFileNameA, and the
  tester's definition of the platform's dialog, `platform/dialog.cpp`,
  give it), the file browser, open or as the Save and Load screens open
  it, with its window, text field and list box of the world's names, and
  the folders it moves to (`file_browser.py`; the stubs keep the original's
  current directory where the hand-written browser keeps its folder:
  GetCurrentDirectoryA gives it, SetCurrentDirectoryA resolves a path from
  it and sets it, and the tester's definitions of the platform's file
  functions take a path in it by its name in it),
  doubles on the stack or in ST(0) (`st0=double`: zeros, halves,
  values at and next to integers and the integer limits, denormals,
  infinities and NaNs, but no signalling NaNs on the stack, which QEMU's
  `fld` does not quiet) and the rounding control
  (`cw=rounding`), each double under every rounding control, null pointers, and the
  file functions' handles, streams, file names, fopen modes, open flags,
  byte counts, offsets, seek origins, Win32 errors, the C runtime's atexit
  table of function pointers (none to more than 32 entries, never without
  one), whose callbacks the call log tells apart so that their order shows,
  printf formats of MSVC 6's syntax, the formats the game passes first,
  with the arguments that go with them (`formats.py`: every conversion with
  flags, widths, precisions and `*`, integers at their limits, doubles at
  the edges of each conversion's rounding, infinities, NaNs and
  denormals); the list is in
  `gen_overrides.py`): the first states of each test go through the edge
  cases, the others are random. States in which the original traps
  (#DE on a zero divisor) must trap the same way. A copy holds a
  function's bytes from its first to its last, up to 32 KiB, and a function that the copies only jump to
  may return through the slot of its source's return address. A recompiled function that hand-written code calls
  (`recompiled = true`) is copied like the others and lifted under its
  name. A hand-written function whose address a copy pushes (the scenario's
  records' constructors and destructors, which the array iterators call) is
  copied too: the copies push its game entry as it is, as hand-written code
  passes it, and the iterators' stubs (below) call its copy. What the copies
  would need the rest of the process for is stubbed on both sides: the Win32 functions they import (through their relocated
  IAT slots, whether a copy calls through the slot or loads it into a
  register first) and the game functions of `gen_overrides.STUBS`, by entry
  (the C runtime's `calloc`, `malloc`, `realloc` (a new block,
  nothing copied) and `free`, whose heap is set up at startup, and
  `operator new` and `delete`, which are `malloc`'s and `free`'s,
  `_heap_init`, `_msize`, whose heap the stubs' is not, `sprintf`, whose call the log keeps (DataIO's
  error message) and which formats only the temporary file's names that
  compress and decompress try ("%s%d%s" of two strings and a digit), the
  records' writer and reader and the sizes of the objects' records that a
  save adds up (the save's size for save_game, a small one), what a load
  calls of the screen, the sound and the main screen, the Save dialog and
  save_game for the dialog's saver and the autosave, whose popup is a
  saves-popup's, the autosaves' formatters of a date, which add a letter of
  two to the path by the date's year or the queue's result, the readers of
  the scenario's sections that its loader does not read itself, which read
  nothing, so that the loader skips their sections, and the swap of two
  players, which works on the game's scenario, what the readers of the
  map's sections call of the map, its tiles and its landmasses (the
  records' readers, the map's reset of its WMAP fields and allocation of
  its tiles, and the landmasses' constructor, reset, clear, addition and
  completion, the clear setting the map's 0x150 to -1 as the game's does),
  the section writers that the scenario's writer calls, which have tests of
  their own,
  the removal of a tile's animated effect, which works on a
  list of the game's, the queries of who holds a tile and how many units
  are on it, which search the game's lists and answer from the queue (-1 or
  a small player index, small counts), the units'
  escorters' reset, the animation's constructor (units' and cities') and
  `add_escorter`, which work on other objects, a city's animation's set-up,
  which works on the game's animations, the deferred deletion of an object
  a list held, which works on a list of the game's, the game's error
  message, a dialog box, the C runtime's iterators over arrays of objects,
  which call the copies of the constructors and destructors the code passes
  by their game entries (from a table of the test's, as the copies push the
  game's addresses too) and zero an element whose constructor is not a
  copy, the popup and error box of an unexpected count in a scenario and
  the text labels' check, the popup of a choice of transports (its text, a
  choice, and its showing, whose choice is the queue's), what the cities'
  queries call that works on the game's trade, the players' abilities to
  build and the map's water, a city's resisting citizens, a tile's resource
  as a player sees it and a hash table's look-up (results from the queue,
  -1 or a small index where they give a landmass or a resource), what the
  city's turn calls on the rest of the game (the map's yields of a tile,
  tourism, wealth, the citizens' moods and their changes, war's effects on
  happiness, the buildings of a continent, the trade network's update for a
  road and a city's leaving a tile, the costs of its orders, the screens,
  popups and messages of its production, the players' counts, economy and
  techs, the wonders, the replay and the citizens' list; a player's new
  unit is none or the world's, the game's popup the world's, and a date of
  a turn has the queue's year) and the recomputation of a city's yields
  for the tile's methods, what the campaigns' record and the high
  scores call of the rest of the game (the resolver, which finds a file as
  it is named, the Campaigns screen's surface, sprites, window and
  buttons, whose PCX read gives the surface the image of a slot of the
  world's, and a player's leader's name, a slot's), what the scenario
  list calls of the screen (the list box's clear, rows and selection, its
  window's bounds, font and colour, a font, the scenario's load for a
  description and the screen's description), and `exit`, `_exit` and
  `_amsg_exit` (the C runtime's runtime errors, such as an allocation that
  the per-thread data does not check failing), which end
  the process: their stubs load from an
  unmapped address, and the driver compares the states of runs that both
  stop there as those of a return, but for the registers, esp among them,
  which nothing sees once the process ends);
  hand-written code that calls one of those calls its stub. Those that are hand-written (the allocator's, which the heap
  test runs) are copied for their own tests,
  where other copies that call one reach its stub, as hand-written code
  does: the tester builds `civ3/` with weak definitions, so
  that the stubs take their names (`civ3_<name>`) for the other functions'
  tests, and each hand-written function's tests call it as
  `civ3_tested_<name>`, an entry that `override.h`'s macros add for the
  tester (`CIV3_TESTER`). A copy that ends in a call that does not return
  (`_exit`) ends in a jump to itself: the tester's lifter does
  not know that the call does not return, and would lift on into the
  padding after the copy. The stubs keep one thread's TLS slot, last error and id, and a
  small heap, which starts again at its start when it is full (so that a
  function can allocate more than it holds). The national language functions'
  stubs work on the strings as Windows' do where the C runtime sees it,
  and fail when the queue's next result is 0: GetCPInfo gives the lead
  bytes of the double-byte code pages, MultiByteToWideChar,
  LCMapStringA and LCMapStringW convert and copy as many units as fit
  (a count of -1 counts the terminator; with no room they give the size),
  GetStringTypeA and GetStringTypeW classify each unit by its low two bits,
  and CompareStringA and CompareStringW compare without ASCII case;
  WideCharToMultiByte gives the queue's result. GetCursor, LoadCursorA,
  SetCursor and GetTickCount give the queue's results, and CoCreateGuid a
  GUID of four of them. lstrcpynA copies as
  Windows' does, and the registry's stubs, for the tests that read the
  folders, answer Install_Path as the HLE does; neither is logged, as
  hand-written code copies the string and asks the platform itself. The slot is either empty, so that the C runtime
  allocates the thread's data block on the first call, or holds a block,
  whose fields an entry's `thread` can set like arguments. In some states
  an allocation or `TlsSetValue` fails, so that the runtime's error paths
  run: in the C runtime's tests a third of the edge states and 15% of the
  others, in the game's, which meets them only when memory runs out, the
  thread's own edge states and 3% of the others, but not where the slot is
  empty: the game's code runs on a thread whose block the runtime made at
  start-up, which no failure ends ("Reachable states").

  The copies' references to game data are relocated into the ABS region,
  the image's address A to ABS + A - 0x400000 (`harness.game_place`):
  absolute memory operands, tables indexed by registers and addresses
  taken as 32-bit immediates, wherever they point into a section of the
  image that is not code. Every address keeps its distance from every
  other there, as the code needs: it reaches a field from its object's
  address (the scenario's BLDG count at `scenario + 0x878`, the map's
  continents at `map + 0x214`) as well as at the field's own global, a
  table's end from its start, and the network object's queue of animations
  from the object and from its arrays. The region holds the whole image,
  9 MiB, filled only where a test touches it. The hand-written side is
  compiled with a `civ3_names.h` of the relocated places (`civ3::globals`,
  and in `civ3::imports` the relocated IAT slots), so both sides use the
  same memory. An entry's
  `globals` sets named globals in every state to a value of a kind, like an
  argument, in the order it lists them, and a dword in one as
  `<global>+<offset>` (the lock-table lock's entry, which must not be null);
  globals have nine kinds of their own: `table:<n>:<kind>` fills a table,
  `vtable:<guest>@<offset>,...` makes the global a vtable of callbacks (for
  a constructor that stores its address and calls through it),
  `image:<lo>:<hi>` keeps a pointer into the image's data and the bytes
  around where it points (the ctype table), `image` keeps the global's
  bytes as the image has them (the locale handles, which a copy can reach
  through `lea` and an offset rather than an absolute operand, whose global
  keeps the image's value anyway), `stdio-world` sets nothing itself but
  gives the states the stdio world (below), and `cfltcvt-table` fills
  printf's and scanf's table of conversions (`_cfltcvt_tab`) with the
  copies of the functions `_cfltcvt_init` puts there, which the test then
  copies too: the code reaches them only through the table. The other two
  are `image:strings`, like `image` with the strings its dwords point to,
  and `onexit`, the C runtime's atexit table. The tests keep the C runtime in the C
  locale, which the game never leaves: the stubs of the other locales'
  functions are never called, and a test that called one would fail by the
  call log. The stubs (`IMPORT_STUBS`, by name, `TEST_IMPORT_STUBS`, which
  replace some of them for one override's tests, such as `_lock`'s
  `EnterCriticalSection`, which fills the empty entries of the lock table as
  other threads would while `_lock` waits for the lock-table lock, and
  `GAME_STUBS`) and the
  callbacks that
  arguments and globals point to (`CALLBACKS`: `callback:<name>`,
  `callback-or-null:<name>`, and `object:<name>@<offset>,...` for an object
  whose vtable has them at those offsets; `compare` is a comparator for
  arrays) are guest functions that append each call to a call log in the
  data region: a tag for the function, ecx for thiscall ones and the stack
  arguments, with the number of calls and a hash of all of them. The
  game functions' stubs whose function, or a function it calls, has a
  frame that later code reads, as `kept.json` lists the stack audit's
  reads that matter (the save class's frames, `docs/re/stack.md`, none
  since #131, which made the date's reads don't-care), would also
  note the esp they are called with, which those frames are below, and
  the callee-saved registers that the function or its callees save there
  while they still hold its caller's values (`frame.Exposure`, none
  today; calls through pointers are not followed, nor calls of the
  functions that end the process, after which nothing reads a frame). So
  a caller that calls them at another depth fails. Elsewhere a hand-written
  function may call higher than the original and hold any values in the
  callee-saved registers: what the stubs and callbacks stand for would
  save them in bytes that only don't-care reads read, whose values change
  neither the game's course nor its saves (the poison run,
  `docs/re/stack.md`, "What the reads change"), and the self-check has a
  hand-written function that calls higher, with another value held, which
  passes. Nor does it matter where it calls lower than the original's run
  writes, as where an original tail-jumps to a callee with its
  arguments in place: the dead bytes that the run never wrote hold what
  earlier code left there, which a read that mattered would read as its
  writer's kept bytes, whose writer's calls the log has at their depths
  (above), so they are not compared. A stub's argument that
  points into a stack, whose place depends on the depths of the calls
  that lead to it, is logged as one (`STACK_ARGUMENT`); what the stub
  writes through it shows where code of the test reads it. But one that
  points into the game popup on a stack that `popup_construct`'s stub was
  given last (`POPUP_ANCHOR`), while that popup's frame lives and until the
  stubs of its destructor's last steps drop it, is logged by its offset in
  the popup (`POPUP_ARGUMENT` plus it), which the depths leave alone, so
  that a pointer to the wrong member of a popup on the stack fails (as the
  debug key's choices once were, 8 bytes off). The anchor is each side's
  own popup's address, which memory does not compare. The compiler
  inlines a popup's destructor and its text's setters to different depths,
  so the stubs of the destructor and its parts are not
  logged and take no result, `popup_construct`'s stub gives the popup a
  vtable whose slot 0x170 (the text's) is the `popup_text` callback, which
  the stubs of `popup_set_text_key` and `popup_form_set_text` call too, and
  it makes the arena of the popup's name lists the object arena of the
  moment, which their destruction gives back (`gen_overrides.POPUP_PARTS`). The calls through
  pointers that the stubbed functions reach are mostly virtual methods,
  whose slots give no useful bound (slot 0x18 holds 124 methods), and the
  callbacks stand for such code; the stack audit's runs reached none
  that reads a frame that matters. The new handler, the one pointer the
  heap's functions call,
  is never set (`docs/re/crt.md`, "The heap"). The
  stubs that end the process note their calls too, before they stop the
  run. The log is
  memory, so both sides compare it: a callback called with other arguments,
  another `this` or more often, an import called with another handle, or
  an allocation of another size, fails the state. Callbacks, and stubs that
  need to, return the next value of a queue of results that the first
  states start with edge values (0, 1, 10, 0xFFFF, -1, INT_MIN) and that
  wraps around. Indirect calls in the copies reach whatever the state
  points them to. A copy's switch tables follow it, of its own case
  labels, and its jumps read them (`gen_funcs.function_info`: the entries
  of the game's table, as far as they are the targets the CFG resolved,
  also those before the table's address and after entries that are not
  targets, for jumps that index back from a table's end or never take its
  first entry, as `memcpy`'s do), and the byte tables that a sparse
  switch's index is loaded from before its jump (`mov cl, [eax+table]`, a
  terrain's `default_landmark`), as far as their bytes are indexes of the
  jump's table; the lifter gets the jumps' targets from the copy, as the
  game's build gets them from the metadata. A tail jump
  to an import (`jmp [slot]`, `getSystemCP`'s) reaches its stub, one
  through a pointer in an object (`jmp [edx+0x114]`, a vtable's slot) what
  the state points it to, as an indirect call does, and other indirect
  jumps (through a global) are refused.
  A copy may restore esp from ebp with `lea esp, [ebp-n]`, the epilogue of
  a frame with an exception registration (the C runtime's `__try` blocks,
  whose `__except` blocks the copies never enter).

  The C runtime's file functions run over an in-memory file system
  (`files.py`), guest memory that the stubs of the Win32 file functions
  (CreateFileA, ReadFile, WriteFile, SetFilePointer, SetEndOfFile,
  CloseHandle, DeleteFileA, GetFileAttributesA and SetFileAttributesA,
  MoveFileA, CreateDirectoryA, FindFirstFileA, FindNextFileA and FindClose,
  GetFileType, FlushFileBuffers, and the time's: GetTimeZoneInformation,
  FileTimeToLocalFileTime, FileTimeToSystemTime, GetSystemTime and
  GetLocalTime) work on, so that both sides see the same files and the
  files are compared with the rest of memory. Hand-written code that calls
  the platform's file API (`platform/file.h`) reaches the same file system
  through the tester's definitions of it (`tests/platform/file.cpp`), which
  work on the stubs' file and handle records and failure countdown as the
  stubs do, without calling them (a platform handle is a handle record), and
  give the stubs' last error the Win32 error of each failure, which they
  turn into the platform's in one place; the stubs whose work the platform
  does, and GetLastError, are left out of the call log, so the records show
  what was done. The file system keeps the platform's rules, which are
  Windows' where the C runtime sees them but for those the HLE does not
  keep: the dispositions of CreateFileA, read-only files that cannot be
  opened for writing, directories that cannot be opened or deleted, reads
  at and past the end, writes past the end that fill the gap with zeros and
  past the capacity that fail as a full disk, negative seeks, and the last
  error of each failure; but files are disk files only, new files are never
  read-only, open or read-only files can be deleted and renamed, and
  SetFileAttributesA does nothing; the INI file is a table of keys and
  their values, which the stubs of the profile functions and the tester's
  definitions of the platform's INI files (`tests/platform/ini.cpp`) share,
  with values that the preferences' `atoi` and the text reader's field
  read otherwise than a plain parse, and Max Autosaves and a few of the
  new-game setup's keys among its keys (whose writer's setup,
  `prefs-setup`, has texts that fill their fields without a NUL); the files of the tests of where the game's files are take the
  names of the candidates of their scenario (`paths.py`), and copies of
  a file its bytes; a saved game's tests make some of the files saved
  games (`saves.py`), and an entry with a `heap` larger than the suite's
  (compress's, for implode's work buffer) gets small files only, whose
  room the heap takes; the autosaves' tests name files at the paths of
  their autosaves and in their folder (`autosaves.py`), the start-up's at
  its folders and its stale font file, as directories or files
  (`startup.py`); the scenario file's
  make some BIQ files, in their records' room or in blocks of their own
  (`scenario_file.py`); a file's name is its bytes and NULs to the record's
  end, as Windows keeps it, whatever the string it was made from holds
  past its NUL (`files.copy_name`); and now and then a ReadFile or WriteFile
  fails, with an error the platform has, so that the error paths run (but
  not in the scenario file's loads, whose loader does not check its reads). A
  test whose arguments name a handle, a stream or a file
  (or whose globals say `stdio-world`) gets a whole "stdio world" in each
  state: the file system (files of text with CR LF, LF, lone CRs and Ctrl-Z,
  some large enough to cross the C runtime's buffer, read-only ones,
  directories, directory searches under way, and the deterministic mode's
  time zone, UTC, which the C runtime has set up already), the C runtime's
  handle table over it
  (open entries with every mix of the osfile bits, closed ones, every entry
  open, all 64 blocks full), its lock table (every lock with its critical
  section) and its streams (`_iob` and those
  beyond it, reading, writing or both on an open handle, with a buffer of
  their own, the program's or none, part read or written, and those not in
  use as `_getstream` and `fclose` leave them). Such states are laid out one
  after another in the data region, which they fill. The call sequence
  (`sequence`) runs the hand-written file functions together, and the
  recompiled ones, from the same states and runs of the originals (a test
  and its variant, as above): random sequences of fopen, fread,
  fwrite, fseek, ftell, fclose and the others, mostly on the streams the
  fopens before them returned, each call noted in the call log with its
  result, errno, `_doserrno` and a hash of `_iob`, the handle table's first
  block and the file system.

  The DCL's functions (`civ3/dcl/dcl.cpp`, `docs/re/dcl.md`; `test = "dcl"`
  in `overrides.toml`) have a test of their own instead of states of their
  arguments (`dcl.py`): implode and explode stream their data through
  callbacks, which random states would not feed with anything to
  decompress. The `dcl` test runs them over every compressed save,
  scenario and `Civ3XInf.dat` under the `--corpus` paths (by default the
  game, the checkout's `game_gog/` and its saves), each
  content once: explode
  over the file, and implode over what it decompresses to (`dcl.decode`,
  from the image's code tables), with the file's mode and dictionary. And
  over edge cases, with reads split into several sizes: implode over empty,
  one- to three-byte, incompressible and run-length data, the block
  boundaries, repetitions at the largest distance of each dictionary and
  one beyond, of the longest length and one more, and text, in both modes
  and every dictionary size, and with modes and sizes that are not valid;
  explode over streams `dcl.encode` makes of literals of every byte and
  repetitions of every length group (both ends of its extra bits) and
  distance code, in both modes and every dictionary size, reaching before
  the start of the output, long enough for several writes, ending right
  after the end code (which explode accepts) or truncated by one to three
  bytes or by half, with bytes after the end, random bytes after a valid
  header, and headers too short, of no mode or of dictionaries of 0, 3, 7 and 255
  bits; and random data and streams, some corrupt. Its tests use the BIG
  region (`harness.BIG`, 16 MiB, in driver processes of their own whose
  layout has it): the stream, a call log, the work buffer (random, at every
  alignment), the input (a file in the build directory that the driver
  reads, `F` lines, when it is large) and the output. The callbacks, guest
  functions like the game's, copy at most a state's `chunk` bytes a read,
  keep the count in their param's slot and run `crc32` over every buffer
  (the game's skip an empty one; the hand-written `crc32` in the
  hand-written tests), and log each call with the arguments (a stack
  address as a constant) and `*size`; the output, the return code, the
  work buffer, the CRCs, the log and the dead frames by their writers'
  keeps are compared.

  The FLC decoder's functions (`civ3/engine/flc.cpp`, `docs/re/engine.md`;
  `test = "flc"`) have a test of their own too (`flc.py`): they work on
  the engine's objects through their vtables, which random states would
  not make. The test builds a world in the BIG region: the FLC object, its
  file's bytes (a link in the build directory to the install's file, which
  the driver reads), jgl sprites with their pixels and a jgl palette with
  its entries, whose methods are guest functions, the engine's palettes,
  objects that the FLC owns, the palette list (empty or not, with an arena
  or its virtual base's), and its own stubs of the game functions around
  the decoder, which only its tests reach (`prepare`'s `own`): operator new
  (which can fail any one allocation) and delete, the palette's constructor
  and destructor, the player's constructor, its setup after open (the
  world's sprite, and with the cache flag the world's cache) and the
  sprite's copy from the cache. The mapped file, which the text test tests,
  maps the world's file, which a file system of `files.py`'s holds
  (`files.one_file`), there or not, found by its whole name with the text
  test's stub of FindFirstFileA; its vtable's slot 0, which the FLC's close
  calls, is a callback. A driver runs a script of
  calls, the constructor, open, decode_frame and close, with writes of
  dwords between them, and notes each call's result and a hash of the FLC
  or of the player it played, and leaves of ecx and edx only the parts
  that the function's `keeps` lists, as the end of the state compares
  them. The jgl sprite's slot 0x24, which the handlers call after writing,
  notes a hash of its pixels, and the jgl palette's SetRGB one of its
  entries. The scripts open and decode every FLC under the `--corpus`
  paths, each
  content once (1576 in the install), frame by frame and each direction
  through its ring frame, with a copy of the bytes, the cache or neither
  as the file's hash picks; and edge cases: FLCs made of every chunk type
  in sizes and creators that give their own header or a made-up one, odd
  widths and direction masks, open's flags and palette modes, its failures
  (the file not found, not FLC, not 8 bits, each allocation failing),
  opening again and without a path, decode_frame out of range, with a
  target sprite, another player and the cache, close with the objects the
  FLC owns, headers without directions or frames (which divide by zero),
  corrupt chunk sizes, counts and lines, chunks cut short, and files cut
  after a frame, followed by empty frames that the decoder reads on into.
  Their states leave the SSE2 flag at 0, as the game does now that the
  CPU-info library that set it is dropped (`docs/re/exe-os.md`, 11).

  The C runtime's heap (`civ3/crt/heap.cpp`, `docs/re/crt.md`, "The heap";
  `test = "heap"`) has a test of its own too (`heap.py`): the heap keeps its
  state from call to call, which random states of one call's arguments
  would not make. Each state is a script of calls that a driver runs from
  `_heap_init` on: malloc, operator new, `_nh_malloc`, calloc, realloc,
  free, operator delete and `_msize`, mostly on the blocks earlier calls
  returned (a block free or delete used up, or realloc moved, is null
  afterwards), with sizes around the small-block heap's threshold and the
  16-byte rounding, frees in every order, reallocs that grow in place and
  move, zero sizes, null blocks, sizes near 0xFFFFFFE0 and products that
  wrap, and writes of `_newmode`, the stubs' failures and the new handler's
  answers between them. The world is in the BIG region: a process heap and
  an address space for VirtualAlloc, whose stubs (HeapCreate, HeapAlloc,
  HeapReAlloc, HeapFree, HeapSize, HeapDestroy, VirtualAlloc and
  VirtualFree, `heap.import_stubs`) carve blocks one after another, move a
  block that grows, reserve 64 KiB aligned and give zeroed pages on commit;
  the allocations among their calls fail where the state's 64-bit mask has
  the bit of their count. The new handler is a guest function that says it
  freed something as many times as the state says. After each call the driver notes its
  index, eax, ebx, esi, edi and esp, the parts of ecx and edx that the
  function's `keeps` lists, and a hash of the heap's bookkeeping (the stubs'
  state) in the call
  log, and the last 63 calls run on stacks of their own in BIG, whose dead
  bytes are compared by their writers' keeps (`dead`), so that what each
  call leaves below its stack is compared too. realloc's calls of
  malloc and free and operator delete's of free reach `GAME_STUBS`' stubs,
  as everywhere in the tester (they take those functions' names), so the
  scripts free blocks with free. The states never reach the small-block
  heaps: GetVersionExA's stub reports Windows XP, as the HLE's does, and
  `__heap_select` chooses the process heap.

  The PCX decoders and the dotted lines (`civ3/engine/pcx.cpp`,
  `docs/re/engine.md`; `test = "pcx"`), and the engine's surface with its
  PCX reader (`civ3/engine/surface.cpp`), have a test of their own in the
  same way (`pcx.py`): a world in the BIG region of the engine's surfaces,
  jgl's object (which makes the world's jgl surface, its owner the surface,
  and destroys it, clearing the owner's pointer as jgl's destructor does),
  the jgl surface (its creation, which sizes it or fails, pixels, pixel
  addresses, pitch, format, clip RECT, LockBits and unlock, which notes a
  hash of the pixels), a delegate whose slot 3 sizes the jgl surface,
  palettes with a jgl palette and its lookup tables (SetRGB notes a hash of
  the colours), the default font, the engine's palette list as the flc
  test's (empty or not, with an arena or its virtual base's), the file's
  bytes, and stubs of the tables the surface holds. operator new and
  delete, and the palette's constructor and destructor are the flc
  test's stubs, as stubs are shared by entry: the world keeps that test's
  places for them, and the constructor gives the palette the jgl palette of
  a world dword, none in the flc test, as the game's does. The mapped file
  maps the world's file as in the flc test, there or not, its mapping or
  its view failing as the world says. A driver runs a script of the front end, the decoders, the lines,
  the surface's methods and the reader, noting after each call eax, the
  parts of ecx and edx that the function's `keeps` lists, and hashes of
  two areas, the jgl surface's fields and the engine's surface; a call
  writes over the frame of the one before, so most states make one. The
  states read every PCX under the `--corpus` paths, each
  content once (3347 in the install, in tests of about 4 MiB of files
  each), through the reader with the surface's own palette, a new one of
  the list or the one given (or none), into 8 bits or (for one in four, by
  the file's hash) into 16 through the delegate; and edge cases: made-up files of runs of every count,
  literal bytes and runs across lines and the image's end, in sizes and
  pitches and both formats, the prefix, headers of other manufacturers,
  encodings, versions, bits and planes, palettes loaded at offsets that
  wrap around or are negative, the surface's creation and its pixels
  failing (also with the game's local palette, which has no lookup table),
  files cut short; and lines of both depths around and across clip RECTs
  inside and beyond the surface, of both formats or another, through the
  default palette or none, and without a jgl surface; the surface
  constructed over random bytes, released, destroyed and deleted with and
  without its jgl surface, own palette and blocks of the heap, while
  surface_create is making a jgl surface or not, init's flags, kinds and
  failures, create through init or the delegate; and the reader's palette
  modes and other flags, with a palette given or not, the own palette made,
  kept or deleted and its allocation failing, names with and without a
  dot, a dot first or in a folder, none, the file missing, its mapping or
  view failing, the decoder failing, files read one after another into the
  same surface and into one without a jgl surface. Lines whose clipped
  ends are one pixel are left out, as the original writes on until it
  faults; so are palettes loaded from entries whose load would read a
  return address in the frame, the copy's in the test: those past 255,
  those from -40 and a negative count, whose load hands jgl's palette a
  buffer it left unfilled.

  The text reader's, the search path's and the mapped file's functions, and
  the string functions that trim the reader's lines (`civ3/engine/files.cpp`,
  `docs/re/engine.md`; `test = "text"`), have a test of their own as well
  (`text.py`): they open files, which random states have none of. Its
  states are made by make_args (the thread, the stubs' heap, the call log),
  and then a world: the in-memory file system of the stdio world with the
  test's files, their bytes in the BIG region (a link in the build
  directory to an install's file, which the driver reads), the C runtime's
  handle table and streams, all free, the search path's folders, the key
  indexes, a reader of the stack in a random state, the global reader at
  its relocated place, the readers' buffers with the bytes before them that
  trimming an empty line reads, and two mapped files. Its own stubs of
  FindFirstFileA (whether the file whose name is the whole path is there,
  as the search path asks, without a handle record, as the platform's
  attributes tell it) and FindClose work on that file system, and so do
  `files.py`'s of the files and their mappings (the file's bytes where the
  file system keeps them, also the mapping's handle, or a failure as the
  state says) and the platform's file API in the tester. A driver runs a
  script of calls (the reader's constructor, open, read_line and close, the
  global reader's thunks, the search path's find and fopen, the mapped
  file's constructor, destructor, open, create and close), with writes of
  dwords
  between them, and notes each call's result, hashes of the object it
  worked on and of the reader's line, and of the ecx and edx it returns
  with the parts its `keeps` lists; a read is skipped when the reader has
  no file, which would read through a null stream. The scripts read every
  text file under the `--corpus` paths, each content once (101 in the
  install), whole through the global reader, then look up its keys out of
  order, as many as about 6 MiB of searching allows, with a few lines read
  after each, through both readers; and edge cases, each a test of its own:
  keys in other case, as prefixes of others, with white space around them
  or after the `#`, duplicated, on the last line without a newline, after a
  Ctrl-Z; blank lines with white space before the buffer; lines of 0x1fe
  bytes and longer, lone CRs, NULs and bytes from 0x80 up; names with and
  without a dot, in other case, a prefix of the open file's, none, not
  found, in each of the search path's folders, with a drive, the search
  buffer itself, and a folder that the name runs past the buffer from; the
  key indexes' offsets, also wrong ones; reads that fail short of the end
  and streams without a buffer; keys as long as their
  buffer holds; and the mapped files opened, not
  found, their mappings and views failing, opened again and closed twice,
  and made new, over a file, empty, past the file system's room and failing
  to be made.

  The test-only overrides of `tests/overrides/overrides.toml`, with sources
  beside it, are tested the same way but built into the tester only: small
  game functions that use parts of the mechanism no hand-written game
  function uses yet (a COM call through a global's vtable, a thiscall
  virtual call). A function with a hand-written game override has no
  test-only one; the suite refuses one in both lists.

## Unit tests

```sh
.venv/bin/python -m recomp.tests.unit
```

checks function discovery, switch-table bounds and the tester's copies of
switch tables and their byte tables of indexes, resume points (`setjmp`
returns, `__except` blocks, catch continuations), returns past the caller
(which `ret`s return far and which calls they can leave), the recompiler's
diagnostics (warnings and metadata errors), the checks on flags passed
between functions, and hand-written functions (what is emitted for them,
which ones the recompiler refuses, the errors in `civ3/overrides.toml` it
reports, and the named globals and imports it resolves, and
the `overrides` suite's checks of the argument kinds, of the test-only
list and of relocated places, and the states it makes) on small synthetic
images; it needs no game files.

Native mode also checks imports in fresh interpreters, including a generator
imported before `accelerate.prepare`, and requires the native build toolchain.
Use `DIFFTEST_PYTHON=1` to run the source checks without building extensions
(the vector-fill oracle still needs a C++ compiler).

```sh
.venv/bin/python -m recomp.tests.cache_test
```

checks that interrupted runs reuse completed reference results, including
alongside an existing cache. It builds a small driver and runs Unicorn under
the heavy-work lock; it needs the toolchain but no game files.

## Static checks

```sh
.venv/bin/python -m recomp.tests.assumptions
```

lists game code that breaks the recompiler's design assumptions: functions
that return through a stack slot other than the one their caller's `call`
wrote (handled with `rc::return_far` when the function is called directly,
`stack.py`), functions that read flags on entry and consumers of undefined flags
(with the flag liveness of `emit.analyze_flags`, so flags read on entry by
a callee, or its callee, count), and x87 precision-control changes. The
control words `fldcw`, `fldenv` and `frstor` load are mostly computed (from
the saved one, or from the arguments of `_control87`), so each function
that loads one runs under Unicorn from random states with different initial
precisions; where what it loads depends on the inputs, or is not reached,
its callers run instead, up to three levels up. Sites still unresolved are
listed as not known statically (with a precision an `or` before them sets,
if any).

## Debugging a failure

The report shows the snippet, the lifted C++ and the initial state of each
failing case. `DIFFTEST_TRACE=1 <build dir>/difftest <spec>` traces
Unicorn (running it for every state, whatever results were kept, each from
an `uc state <test> <n>` line), and
`DIFFTEST_SHOW=<n>` shows up to n differing memory words of a state (4 by
default), and `DIFFTEST_DUMP=<lo>:<hi>` prints both sides' words in that range
after each state whose final states are compared. A run
with `--keep-specs` keeps a copy of each spec, `<build dir>/spec_<n>.bin`
(text lines, but the bytes of the `H` and `W` lines raw after their line);
with `--filter`, the specs hold only the tests it picks, as the same seed
makes the same states (a test whose states are split over several specs
numbers its first state in its `T` line), and `--keep-specs <regex>` keeps
only the specs that hold a test the pattern matches. A filtered run lays
the tester's code out otherwise, so where the original reads what earlier
code left (a known difference's stale local, which can hold the code's
addresses) its states can go another way than the full run's: to see the
full run's, keep its specs by a pattern. Tracing installs a
code hook, under which Unicorn loses CF across `rep` string instructions, so
a traced state can differ where the untraced one passes; for the same
reason Unicorn's limit counts blocks, not instructions.
