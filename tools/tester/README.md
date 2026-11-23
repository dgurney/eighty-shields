# The differential tester

`civ3-tester` tests the recompiler and the hand-written game code against the
original machine code. It runs x86 code through the real recompiler
(`Program::build_function`, `FunctionLifter`, `emit::analyze_flags`), compiles
the generated C++ with the game's code-generation flags, and compares every
result against the reference, the original bytes running on the host CPU from
the same initial state: registers, flags (observed through `setcc`, `jcc`,
`adc`/`sbb`/`rcr` and `pushfd`, in the same block and in a successor block;
after `pushfd` every EFLAGS bit but AF, which is not modelled), memory, and the
x87 stack, TOP, control word and the condition codes each instruction defines.

This file is its specification: what it compares, and what tests must hold to.
What a suite tests of the instruction set, the bugs it found and the differences
that remain are in `docs/recomp-verification.md`.

## Running

```sh
cd tools/tester
cargo build --release --locked -p civ3-tester
CIV3_DIR=$PWD/../../game_gog target/release/civ3-tester   # all suites
```

One program, `crates/tester`: the generators and the recompiler run in its
process, and the only others it starts are GNU `as`, `ld`, `objcopy` and `nm`
for the test code and `g++` (or `$CXX`) for the code under test. It reads the
game from `CIV3_DIR` (or `--game`, default `game_gog/`), whose binaries must be
the ones `tools/tester/data/` has metadata for, and the repository it was built
from (or `$CIV3_REPO`). It needs an x86-64 host ("The reference").

| Command | What it does |
|---|---|
| `civ3-tester [options]` | The differential tests (below). |
| `civ3-tester selfcheck [--game DIR] [--build-dir DIR] [-j N] [--long] [-v]` | Checks the tester itself ("Self-check"). |
| `civ3-tester all --scratch DIR [--game DIR] [--cxx COMPILER] [--fresh-ffmpeg] [--dependencies DIR] [--keep] [--skip PHASE,...]` | The whole suite from this program's tree, with nothing kept between runs, in phases `differential`, `selfcheck`, `configure`, `build`, `ctest`, `golden` and `unit` (`docs/testing.md`, "The gate"); a pass leaves a receipt for its inputs ("Receipts"). |
| `civ3-tester golden check [<build> \| <build with overrides> <build without>...]` | The golden master, on a build and a `-DCIV3_OVERRIDES=OFF` build; `golden`, `stop`, `resume`, `savediff`, `savedebug` and `control` are `crates/golden`'s commands (`USAGE` in its `lib.rs`). |
| `civ3-tester assumptions [--game DIR] [--limit N]` | Lists game code that breaks the recompiler's design assumptions ("Static checks"). |
| `civ3-tester stubs [REASON]... [--body] [--recompiled]` | Lists the stubs of hand-written functions with their reasons and where they are declared ("Stubs, callbacks and the call log"). |
| `civ3-tester draws [--all] [--paths] [--tree] [--why] [--without NAME,...]` | Lists the stubs whose function can draw from a generator of random numbers where a tested function draws from it after a call of the stub, with what each stub does for those draws ("Stubs, callbacks and the call log"). |
| `civ3-tester waivers [--write]` | The waiver tables' counts beside `data/waivers.txt`'s; `--write` writes them ("The waiver tables"). |
| `civ3-tester replay <spec> <shared object> [max failures printed per test]` | Runs a kept spec again ("Debugging a failure"). |

Options of the differential tests:

- `--suites forms,edge,sweep,x87,blocks,funcs,overrides`
- `--states N`: random initial states per test (default 48); `--seed N`
  (default 1); `--blocks N` (default 4000); `--funcs N` (default 3000);
  `--instances N` (encodings per form, default 6).
- `--filter REGEX`, on a test's group or description: `^dcl$` runs the DCL's
  test, `^flc$` the FLC decoder's, `^pcx$` the PCX decoders', `^text$` the text
  reader's, `^override NAME$` an override's. The overrides suite makes only the
  tests the filter can pick, which are the same as in a run of all of them.
- `--again`: after the run, each line read from standard input rebuilds the
  hand-written code that changed and runs the same tests again, without making
  them anew, for work on a hand-written file. It lets go of the lock while it
  waits for the line.
- `--corpus PATH` (repeatable): the dcl, flc, pcx and text tests' files and
  directories instead of the default ones.
- `-j N`: compile and run jobs (default: `CIV3R_JOBS`, or one per CPU).
- `--build-dir DIR`, `-v`.
- `--all-failures` (also show states with known differences in the report),
  `--max-print N`, `--ignore-known-counts`.
- `-D NAME=VALUE`: a preprocessor definition for all compiled code;
  `-D RC_HOST_ALIGNED_ATOMICS_ONLY=1` runs ARM64's unaligned-atomic code
  (`runtime/include/rc/guest.h`).
- `--fill-traces N`, `--long`, `--keep-specs [REGEX]`: "Reachable states",
  "Debugging a failure".
- `--profile=DIR`, `--profile-every=N`: `docs/testing.md`, "Profiling and
  equivalence checks".

Everything it builds is outside the checkout, in
`~/.cache/civ3-difftest/<checkout>-<hash>/tester/` (`$XDG_CACHE_HOME` if set;
`--build-dir` chooses another; the run prints it): the lifted functions, the
hand-written game code and `crates/engine/cpp/lifted.cpp` become
`under-test.so`, which the program opens, so that cargo's build knows nothing of
them. Cached objects require the same preprocessed inputs, flags, compiler,
compiler helpers and libraries, and intact object bytes. Directive-only preprocessing
keeps macro definitions and unexpanded code, evaluates include decisions, and
checks system/transitive headers even when an edit keeps its timestamp. Header
times are keyed for `__TIMESTAMP__` and PCH validation. Compiler dates use
SOURCE_DATE_EPOCH=0; unsupported compiler
wrappers compile fresh. Hand-written sources and planted variants each use a precompiled
prefix with their own exact flags; a changed transitive header rebuilds the prefix
and every consuming object. Planted objects use the same dependency checks and
are relinked against the current host libraries on every run. Nothing else is kept between runs: no state is made or run from
an earlier run's results, and nothing estimates a run from earlier ones.

Every run, filtered or not, takes the machine's lock for heavy work before it
does anything (`docs/testing.md`, "The heavy lock"). Suite instruction tracing
(any `DIFFTEST_TRACE` mode, including `auto`) or fill tracing (`--fill-traces N` or `DIFFTEST_FILL_TRACES=N`,
with N above zero) needs `--long`, which the program checks before it waits for
the lock.

The tests run in `-j` workers, forked once the tests exist, each with its guest
memory. A worker takes the next test from a counter in shared memory, makes its
states one at a time and runs each as it is made: a test can have thousands of
states of a world each, which are never held together. It leaves what it finds in
shared memory, in a binary form; no text is read back. Which worker runs a test
changes nothing in its outcome. The sums of generation and driver spans are worker
elapsed time, including descheduling; CPU time is measured separately with one
`getrusage` per worker.

The detailed report is `report.txt` in the build directory. A failing state's
differences read the compiled code's value / the reference's, and an address in
the overrides suite is followed by the named global or the tester's dword it is
in (`temp_str+0x8`, `tester.LOG_COUNT`: a call made on one side only). The exit
status is 1 if any test has a state that differs beyond its known difference
(below) or compares no state, if an overrides state breaks a rule below
("Reachable states", "Coverage of the originals", "Real values"), if in the
default run a known difference with an invariant count shows up in more states than recorded, or in none,
or if the lifter warns about anything but the expected (below).

Profiling, state proofs, prefix replay and verified checkpoints:
`docs/testing.md`.

## The reference

The reference is the original's bytes running on the host CPU
(`crates/engine/src/dbt/`). A small translator copies x86-32 instructions to
x86-64 almost unchanged as control reaches them: the eight guest registers stay in
their own host registers (with their upper halves zero), and memory operands get a
GS prefix and 32-bit addressing, so that an address wraps at 4 GiB and lands in the
guest's reservation, which GS's base points to. What 64-bit mode lacks or does
otherwise (the stack instructions, control flow, string instructions, whose
destination takes no segment) is rewritten without touching the flags, using the
eight registers the guest cannot name. Everything else is the CPU's own: its
integer results, its flags, its x87. It needs an x86-64 Linux host whose kernel
allows `wrgsbase`, and the host's x87 decides what the known differences' counts
are ("Known differences").

What the guest sees:

- User mode with Windows' selectors: `mov` from a segment register gives 0x23 for
  CS, 0x53 for FS and 0x2B for the others, and FS's base goes into the memory
  operand's displacement. Loading a segment register is an unsupported
  instruction.
- `popfd` changes the arithmetic flags, DF, NT, AC and ID, but neither IF nor IOPL.
  NT, AC and ID are held aside from the hardware's EFLAGS, where AC would fault on
  unaligned accesses and returning from a signal does not restore the others, and
  `pushfd` shows them. A popped TF stops the run with vector 1 after the next
  instruction.
- The x87 and SSE control words it sets, which `fnstcw`, `fnstenv`, `fnsave` and
  `stmxcsr` show. The hardware's keep every exception masked, so no x87 or SSE
  exception stops a run.
- `cpuid` answers the same on every host, an Intel Core (Haswell), by leaf
  (`cpuid` in `dbt/run.rs`), so that no test depends on the machine in what guest
  code finds out about it.
- Privileged instructions raise #GP. An instruction that nothing rewrites
  (`aaa`, `les`, `bound`, ...) stops the run with the status `unsupported@<eip>`,
  so a state that gets there fails rather than passes by accident.

A block is the unit its coverage and limit count, and what `known::Ran`'s starts
mean. It starts where control jumps to, runs on over any address that other jumps
go to, and ends at a control transfer, a `rep` string instruction, `popf`, a
privileged instruction, or after 512 instructions or 4064 bytes. So blocks overlap,
and code that runs on into another block's start has a copy of it. A `rep` string
instruction's first iteration belongs to the block before it, and each other
iteration, and the one that finds ecx zero and leaves, is a block of its own.

The limit counts blocks. Each block advances a pointer and loads through it from
read-only memory, which a guard page ends after the limit (`spec::MAX_BLOCKS`, 2
million, unless the test has limits of its own): a load dirties nothing however
long a run is.

Translated code records what its test asks, in one of `dbt::Mode`'s combinations,
each with its own translations and jump table, so that a test pays only for what it
asks:

- `cover`: each block that runs, its address and size, in a map indexed by the
  guest's address: the coverage of the originals and `known::Ran`.
- `log_blocks`: each block with the esp it starts with: whether a function returned
  to its caller, the frames of the dead stack's writers, `DIFFTEST_REACHES`.
- `log_writes`: each memory write, its address and size, marking those of `fst` and
  `fstp` of a float or double; a string instruction's as the range it covered.
- `trace`: each read too, each access by itself and with its instruction's address:
  the fill check's traces.
- `print`: each instruction with the registers (`DIFFTEST_TRACE`).

Events go through a log that `crates/engine/src/folds.rs` folds as they come: a run
can make billions. `dbt::Watch` runs a hook before chosen instructions, for
`civ3-tester assumptions`.

A run ends as a return to the magic address that the state's stack holds (`ok`), an
exception or `int n` (`de`, `invalid instruction`, `int<n>`), a fault (`fault`, with
the address and whether it was a read), control leaving the code (`wild`), the limit
(`timeout`), or an unsupported instruction. Faults reach the driver's signal handler,
which fills or maps the page and retries, or else ends the run.

## Lifter warnings

The lifter's diagnostics for the test code (the ones the game build writes
to `*_warnings.txt`) are checked: two kinds are expected and counted in the
summary, flags read after a `div`, which leaves them undefined (the tests
mask them), and lift errors in tests whose known difference allows the trap
they cause (`shld r16`). Any other warning, such as flags read after a call
whose callee does not return them, means the lifted code is not what the
test meant to check, and fails the run; the report lists each with the
tests it is in. A stub's check of its answer ("Reachable states") is a third
expected kind.

## What counts as compared

Each state ends one of three ways, counted separately in the summary:

- compared: both sides finished and their final states were compared (or
  their statuses differed, which fails the state); a compared state passes,
  fails, or differs only as its test's known difference allows;
- trapped: both sides trapped the same way (#DE, a fault), so only the kind
  of trap was compared;
- inconclusive: nothing was compared: a whole function ran into the reference's
  limit (below), returned anywhere but to its caller in the reference (through a
  stack slot that no longer held its return address; the lifted code
  returns structurally), ran out of demand pages (below) on a load, called
  through a pointer to no function (a state's garbage vtable, which the reference
  runs from wherever it lands in the tests' code until that faults, so that
  the place of each test's code decides what happens), or over/underflowed
  the x87 stack.

A test whose states were all trapped or inconclusive fails ("compared no
state"), unless it expects every state to trap (`Test::traps`, the `#DE`
cases), where trapped states count as compared. An `overrides` state that traps
or is inconclusive fails its test ("Reachable states", below).

Every state runs under two limits, so that code that does not end cannot
hang the run: the reference stops at its block limit, and the lifted code at a
limit of CPU time (status `timeout`), the test's (2 s by default), or where the
reference ran to its end 50 ms plus 50 times the reference's time if that is less (`lifted_limit` in
`crates/engine/src/driver.rs`): both sides are native, so a state that hangs
needn't use up the test's limit. A lifted side that times out where the reference
finished fails the state. Where the reference runs into its limit, the lifted code
is not run: in a whole function the state is inconclusive (a random state may never
end it), in any other test it fails (snippets end by construction, so the test is
broken). A test that runs much longer by design has limits of its own
(`Test::limits`), with its reason: the dcl test's, which compress whole saved games,
the flc test's, which decode whole animations, the pcx test's, which decode the
largest images, and `limits_of` in `crates/gen-core/src/generate.rs`.

The fixed regions (data, relocated globals, scratch slots, stack, and the
BIG region of the tests that have it) start every state filled from the
state's seed, a page at a time as either side first touches it, with the
words a fill of the whole region would put there. A page that neither side
touched holds the same words on both and is not compared. Code is read-only on
both sides: stores fault, so its unchanged bytes need no comparison after each
state.

Memory outside the fixed regions (and the code) is mapped on demand: the first
access to such a page maps it on that side, filled from the state's seed and the
page address, so wild pointers read the same values on both sides instead of
faulting, and every page either side touched is compared. Page 0 also shows past
4 GiB, so that an access across the end of the address space wraps. Each side gets
up to 256 such pages per state; after that, accesses fault. Writes to the code
still fault. The two pages the driver itself uses (the return address that stops the
reference, and its descriptors) start every state afresh on both sides and are
compared too, so a wild store into them cannot break later states.

Function tests run 24 states and up to 72 reserve states while none has been
compared, and in about one state in four fill memory with small values, so
that loops over counts and lists read from memory end. Some loops end only
for related arguments, mostly over element ranges (`std::vector` erase,
copies and fills): the functions in `gen_funcs::RELATED_INPUTS` get such
arguments in every state, and the reserve states of all others give their
first stack arguments and the object in `ecx` the shape of element ranges,
with a step that most element sizes divide. Functions the wrapper cannot call (code that pops its
return address, loads `esp` from memory or returns through another stack
slot, mostly case labels and epilogues found by the code-pointer scan), and
two whose loops no random state ends (`gen_funcs::NEEDS_RELATED_INPUTS`), have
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
rather than being left random or capped: the tests of the wide kinds
(`KindDecl::wide`: the scenario that the writer writes, with up
to three records of every section) also place into the first
`layout::WIDE_ROOM` bytes of the BIG region (`Test::big`, `layout::Layout`),
and their world's files have room for what is written to them
(`files::ROOMY_CAP`). Their layout also has the deep stack
(`harness::DEEP_STACK`) right below the stack, so that a frame larger than
the stack holds, the new game's setup's of 0x6cc20 bytes, reaches memory
there; their dead stack starts at it, and the call log masks addresses in
it as it does the stack's.

Every state starts with the images' initialised data, as the game's
memory does from its start (`relocation::ImageData`, `OPT_IMAGE`): the raw data of
each image's sections but code, resources and relocations, at its relocated place in
ABS or JGL, each dword that points into the image's data (aligned in the exe's, as its
relocations list them in jgl's) relocated as the copies' references are, which the
driver is given once and overlays on the fill of the pages it fills. What a state writes takes their place. The uninitialised data after a
section's raw data (the globals the game sets at run time) is the generators' and
the fill's, but for a short reviewed list of its globals that the game never writes
(`relocation::UNWRITTEN`, each with its evidence), which keep the loader's zeros. A
buffer that the game holds cleared and that is too large for the state (a surface's
pixels) is a state's zero span (`State::write_zeros`).

A state that the original does not run to its end (trapped on both
sides, or inconclusive) is one that no game makes: the game's code does
not crash on what the game gives it. Such a state fails its test, in
every run: a generator that broke an invariant of the game (an id without
its record, a count without its array, a pointer to garbage, an object a
stub never built) is to be fixed, not tolerated. The report counts them by
group and sums them by where the original stopped (the game address, from
the copies' places), with the groups they are in. A test whose states all
trap (`Test::traps`, a #DE that it checks, or an entry's crash test of a crash the
original has: `crash_args`, below) compares the trap's kind, and its states count as
compared.

### The fill check

A state whose outcome depends on the bytes it does not write reads garbage, which no
game gives the code, whether or not the original crashes on it. So each state that
the test compared (the original's lifted code against the reference's run of the
original) keeps that lifted run's initial and final memory and runs the lifted
original once with another fill (`crates/engine/src/fillcheck.rs`), and fails where
the two runs end otherwise: in how they ended, the registers (as compared), the
values the function left on the x87 stack and the x87 control and condition bits, or
a byte of memory either run changed or the state wrote (the call log among them), but
for the dead frame below the stack. The lifted code stands for the original here: it
was just found to run the state as the original does, the other suites test it
instruction by instruction, and it is native, so the check adds one lifted run and no
run of the reference's. The check is part of every run.

What fails nothing:

- A byte that both runs left as their fill is no outcome.
- A byte that each run holds from the same other place of its fill is a copy (a
  struct copied whole with its padding, a buffer copied as it is): four differing
  bytes or more at one shift, or fewer at a shift found so
  in the same state. For the bytes left, the reference's traced run of the original
  on the first fill tells a copy of: where the last read of the fill before a byte's
  last write took both runs' values of the byte (a local's padding copied into each
  element of an array it fills, which a dword read takes with the fields beside it).
  Copies from unset stack locals need the stack audit's evidence below, even when
  all their bytes match: a value copied into a live field can decide a later action (#351).
  The traced check removes ordinary copies before checking the audited bytes, so
  one state may contain both kinds.
- A byte of new heap memory that a reader the heap audit lists as masked
  (`tools/tester/data/heap-reads.toml`, `docs/re/heap.md`, "Classes") read of the
  fill: a field whose bits the code changes some of and keeps the rest of as the heap
  held them, which the game masks out of every decision (a new terrain record's
  flags). The reference's traced run on the first fill says which reader read it, and
  the report counts such states apart ("masked only").
- A byte that a reader of an unset stack byte copied into a field nothing reads
  (`tools/tester/data/stack-reads.toml`, each with its evidence), whose write the
  trace finds after that reader's read.

Where the game's own outcome depends on what the heap or the stack held before
(implode's reads past its input, a record cut short whose flavours the reader ORs
into a field nothing set, a tally of players[-1] that a race no player plays adds to,
its culture total that an assimilation compares, or its id, cities and capital that
a flag's unit at its capital asks, which are another global's), the state writes
those stale bytes itself, so that they are part of the state and no fill (`STALE_HEAP`,
`STALE_STACK`, `STALE_BELOW_PLAYERS`, `STALE_CULTURE_BELOW_PLAYERS` and
`stale_below_players` in `crates/gen-core/src/make_args.rs`, and the DCL test's work
buffer).

What the game always has and a test's code reads where no world made it is made after
the worlds, from what they wrote, so that their own draws stay as they were: the slots
of the stubs' world objects, none (`stub_objects`); where a unit's move runs, the
scenario's governments and the game's popup form (`default_governments` in
`crates/gen-units/src/unit_queries.rs`, `move_popup` in
`crates/gen-moves/src/unit_move.rs`); where a move or a despawn runs, the units'
fields as their constructor leaves them and, for a despawn, the players' counts of
units and armies (`default_units`); the cities' citizens where a city stops a citizen
working a tile (`move_citizens`); the players' arrays by landmass and counts of
orders where the AI moves a worker, a city is taken or a tech unlocked (`player_arrays`);
what a city's taking and a tech's unlock read (`take_answers`, `take_world` and
`unlock_world` in `crates/gen-moves/src/unit_move.rs`); and what a goody hut, a move and a flag's unit at its
capital read, where a hut's taking or that spawn runs: the civilizations, the players'
races and their capitals (`crates/gen-units/src/finds.rs`).

There are no fill exceptions. A failure needs a reachable state with its constructor
fields and the bytes legitimately left stale supplied by the generator; an impossible
state must be removed. An original's unset read that decides an output is a departure
(`docs/re/departures.md`), which a known difference's `known_fill` classifies
("Known differences").

With `--fill-traces N` (or `DIFFTEST_FILL_TRACES`; none by default, and it needs
`--long`), for the first N failing states of each test the reference runs the
original on both fills with a trace, which gives where its runs went apart and the
last read of the fill before (or the last write of the first differing byte and the
read before it), and says where the reference's run on the second fill ends otherwise
than the lifted one. The report sums the failing states by group, by what differs and
by those places.

### Invariants

Invariants that every state of the game keeps are checked as each state is
made (`crates/gen-checks/src/invariants.rs`, at the end of `make_args`), from the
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
be those fields alone, `unit_queries::place_strided`), or lies in the image,
the code, the output region or the stacks. The worlds name the objects
they place away from the globals for the code to read as a player, a unit,
a city or a tile (`invariants::register`: the query and record kinds'
players, the record kinds' units and cities, the moves' cities), which are
checked as those at the globals. A state that breaks one fails its generation
(`GenError::Invalid`), naming the invariant and the field, rather than crashing
the original in the driver. Generators make by-other fields both ways with
`invariants::mutual`, `wars`, `contacts` and `row_both_ways`; where kinds write the
parts of an invariant apart (a world's players in the game, an entry's globals'
people, a world's cities and the counts and capitals that the worlds over it
choose), the state is settled to keep it after they all have run
(`invariants::settle`), which keeps every choice that already keeps it.
Invariants of one world's objects stay with the world that makes them: a
unit is in no chain of armies that comes back to it
(`unit_queries::make_world`).

### The stubs' answers

The stubs of game functions answer what the real function can return,
not what the queue of results gives, which is any dword (#270). Each game
stub whose function's callers read its result (the recompiler's analysis
of the callers' reads, `crates/recomp/src/registers.rs`: a known read of al, as a
value or by a push; reads of the bits above it alone are merges, what a function
that returns nothing leaves under a byte its caller writes) declares the
range of that result (`crates/gen-stubs/src/answers.rs`: a bool in al, a span, some
values, a record's index below the scenario's count of them, an object of the
state, with the reason), and the tester refuses one that does not
(`check_answers` in `generate.rs`, and for a test's own stubs `Gen::prepare`).
A body that takes its answer from the queue maps it into the range
before each return (`answers::fit`), keeping one in it; every declared
stub checks its answer at its returns and traps (ud2) outside the range,
which the report names as the stub's check, so that a body that answers
beyond its range fails its tests. The callbacks that stand for one game
method each declare theirs too (`answers::callback_returns`); the generic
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

A stub that takes its answer from the queue gives a new one at each call,
so a caller that asks the same question twice in a state would see two
answers, which no game gives where nothing between the calls changes what
the function reads (#407). The stubs of `consistent::CONSISTENT`
(`crates/gen-stubs/src/consistent.rs`) keep their answers in the state's
memo: a question's first call takes the queue's next result, as before,
and later calls of the same question give that answer while still taking
their own result, unread, so that the other stubs' answers stay where they
were. A question is the stub, its object, its arguments (stack addresses
as the call log records them) and the state the function reads that its
callers change between the calls (each entry's terms, with its reason).
The memo lies after the state's other placements, placed without a draw,
and the comparisons leave it out, as the call log already compares the
calls it follows. `consistent::QUEUED` lists the stubs whose repeated calls
see the state change in what a stub cannot take (a text rewritten in place,
a tile's units, what the worlds leave to the fill), each with the code
that changes it; `waivers.txt` counts it.

### What the guard does not see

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
original under the reference (`report::function_coverage`): of its blocks (the
recompiler's), those a block the reference ran starts at or runs through, of its
conditional branches those taken both ways and one way, how many blocks it never
reaches and where the states stop (each block never reached that a reached one leads
to, in game addresses), the least reached functions first. A function's tests are
those of the groups that have it hand-written: an override's own, and the dedicated
tests (dcl, text, flc, pcx) for each function they drive.

A test whose states never reach the original's interesting paths passes
as well as one that covers them, so a function whose states reach less
than `coverage::FLOOR` (80%) of its original's blocks fails.
`coverage::EXCEPTIONS` (`crates/tester/src/coverage_table.rs`)
lists the blocks of a function that no state can reach, with the reason
(a path no caller in the game takes, an error path that no state can make):
the function's other blocks must then reach the floor, and a state that
reaches a listed block, or a listed address that starts none of its blocks,
fails the entry. A reason rests on the code and on what the readers and
the editor allow, not on what the install's files happen to hold. The fix
for one under the floor is its generator's, not the list. A run of all the
overrides tests fails an entry that its function no longer needs. The floor is enforced in
every run, including filtered runs.

The summary's "overrides coverage" line gives the default run's figure. A change to
a generator's draws changes every state after it, so this figure moves with the
recorded known-difference counts ("Known differences"); a drop is states that stopped
reaching something.

## Real values

What the generators give a function is checked against what real games
give it (`crates/gen-checks/src/ranges.rs`): `tools/tests/ranges.sh` plays the golden master's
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
`tools/tester/data/ranges.bin` (`recomp ranges merge --onto`), which they add to, as
how many walks a session gets decides what it sees: the values of the user's own runs,
nothing of the game's files. The file is sealed, and git merges two branches' records
(`docs/testing.md`, "Generated data files"):

```sh
CIV3_DIR=$PWD/game_gog tools/tests/ranges.sh build-shadow <scratch dir>/ranges
```

An input's record is how often it was null, a pointer (an address of guest
memory or of an image) or another value, the least and greatest of those,
and what the pointers pointed into, of the last walk's objects
(`units[]+0x0`); a field's, its type, size and place, how often a pointer
was null, how often an integer held an address (a vtable's), and the least
and greatest of its other values. A field that the walk declares a number
(a FOURCC, a random state, a bit set: `as_numbers` in
`civ3/state/value_hash.cpp`, types `I` and `U`) counts no addresses: each of
its values is a value, wherever it falls in memory.

The recorder checks the heap allocation's identity and current bounds before
naming a dynamic object, including buffers without a vtable. Freeing and reusing
an address revokes the old identity. Vtables are checked too, including on cached
answers; an object without a provable lifetime is recorded as unknown. Static
objects and their embedded fields keep their fixed identity.

The record keeps pointee observations in recorder-version cohorts. Unversioned
records are retained as historical evidence, together with all their numeric
bounds, but cannot establish a pointer's object type. New recordings replace
that input's active pointee cohort; unknown pointers count in its denominator,
so partial identification cannot establish a unique type. `recomp dump` retains
the historical cohorts for inspection.

The file (`CIV3RNG3`, `crates/gen-checks/src/record.rs`) keys a function by its
module and entry and a global input by the address of the global its
overrides.toml key names and the offset in it (`crates/recomp/src/keys.rs`):
renaming either in overrides.toml changes nothing in the file, and its values
are found under the new name. Everything that reads it names them as today's
overrides.toml does: the merge, the check and `recomp dump`, which prints a key
that no name has as its address (`g:@0x009fd850`). The sessions' records name
them, as the game knows them, and the merge resolves those names at once with
the same checkout's overrides.toml. The file is a list of tagged sections, of
which a reader leaves out those it does not know, so a later format adds one.
`recomp ranges convert <old> <new> [--older <module>=<overrides.toml>]...` writes
a record of the formats before (`CIV3RNG2`, `CIV3RNG1`), which keyed them by
name, in this one: its names resolve through today's overrides.toml, then
through the older ones given (`git show <commit>:civ3/overrides.toml`), and two
names of one address (a global renamed since) become one input, their values
summed as a merge sums sessions.

Each state of an overrides test is checked as it is made, after the
invariants, on what it writes after the image's globals: its function's
arguments and globals (null where the games never had them null, a pointer
where they never passed one, another value outside theirs), the fields of
the object a pointer argument points to where the games' pointers all
pointed to one kind at one offset, the static objects' fields, and the
objects those lead to: the units and cities of the lists by id, a city's
citizens, the map's tiles and the arrays that pointer fields point to.
What the record has nothing of (a field no walk reached, a function no
session calls) is not checked. The report counts the states with a value
outside the record by group, and each group's by input, apart for the
random states and the edge states, and fails their tests.

A function under test that the record has no values of fails the run,
unless it is explained (#392). Each session's record carries a stamp, the
names of the shadow build's hand-written functions (`stamp` lines, from
the tables the recompiler emits for the shadow check), and the merge keeps,
for every session of `tools/tests/golden-sessions.txt`, the set it was last
recorded against, in a section of `ranges.bin` of its own
(`crates/recomp/src/stamp.rs`): a session recorded again replaces its set,
and a session the list no longer has drops out. A function that some
session of the list was not recorded against fails as one the record is
stale for: run `tools/tests/ranges.sh`, all sessions or those named. One
that every session was recorded against, and that the record still has no
values of, is one no session calls, and fails unless
`data/unrecorded.toml` has it: an entry's `why` says what state of the game
its callers need that the sessions do not play, and its `evidence` lists
every call site, tail jump, taker and slot of it that the call graph has,
which `recomp evidence` checks (`Claim::Unreached`). An entry whose
function the record has values of, or that is no longer hand-written,
fails too. The functions without an entry from before the table are
lines of `evidence-baseline.txt`. A filtered run judges only the functions
it runs; without a `ranges.bin` none is judged. `recomp ranges unrecorded`
prints the verdict of every hand-written function with a world without
running any states, and `recomp dump ranges.bin` prints the stamp's sets
and the sessions of each.

When placing only some fields of a record array, give `place_strided` or
`place_records` its base in the record (`"scenario.worker_jobs[]"`,
for example). An unused record address can coincide with another
allocation; the base keeps the check from combining their fields.

Pointers and kinds are strict: an input or field that is null where the
games never had it null, a number where they always had a pointer (a
vtable, a pointer field), or a pointer argument to an object of another
kind than the games passed fails. A number passes inside its record or
inside the game's own limit of it, `tools/tester/data/limits.toml`: the
range the game's code allows, each with where (a reader's or a reset's
clamp, the editor's limits that the resets give, the code that makes the
value), such as a map's width and height, which the new game's setup
clamps to 16..362 and makes even. A limit needs the game's evidence; none
is added only to pass a generator's values. Each limit, and each input that
overrides.toml narrows with a kind (`only-of`, `one-of`, `span`, `enum`,
`records` and jgl's ranges), cites that evidence as addresses of the original
binary (`evidence`), which `recomp evidence` checks before every overrides
run and in ctest (`crates/recomp/src/evidence.rs`): each address starts an
instruction of a function or is a slot that holds one, and one of them is in
code that bears on the claim (the function, a caller or a taker of its address
for an argument, an operand on the global, the field's offset). A limit whose
why rests on the record, the sessions or the install's files fails, as those
are samples. The claims from before the check pass as
`data/evidence-baseline.txt` lists them, a list that only shrinks
(`recomp evidence <exe> <jgl> --prune`): a new or changed one needs its
evidence. The sessions all play the
default rules, so a field of a scenario's records (`scenario.governments[]`,
`scenario.unit_types[]`) and the scenario's count of them also pass inside
what the install's own scenario files hold (`real_biq::field_values`,
`real_biq::counts`): a game that loads one of them holds those values.

A value outside the record that the game reaches all the same is an edge
case, which a mark of `data/reached.toml` passes (its header says what a mark
holds). A mark of an input (`<function>:<input>`, `g:<global>`,
`kind:<kind>`) gives a test of its values as data (`values`, `lo` and `hi`,
`mask`, `except`, ...), which make_args applies to each state
(`crates/gen-core/src/reached.rs`); a generator that makes such a value
itself marks it with `ranges::reached(state, at, Placed("<name>"), size)`,
`at` an address of the state or an input's name in the record (`ecx`, `s0`
for the first stack dword, `g:<global>`), and the mark `placed:<name>` says
what it is about. Each mark gives how the game reaches its values (`why`)
and the addresses of the original's code that do (`evidence`), which `recomp
evidence` checks as it does limits.toml's, with no baseline; a unit test
holds the generators' `Placed` names to the table's. A mark is an edge case
of the game, never a defect of the check: a value that is a recorded one's
bytes at another width or sign is the check's to compare right.

## The waiver tables

`data/waivers.txt` counts the entries of every table that lets a difference,
an untested path or a value outside the record pass: `known::KNOWN`,
`coverage::EXCEPTIONS` and `JGL_EXCEPTIONS` (and their blocks), limits.toml,
reached.toml, heap-reads.toml, stack-reads.toml, reads.toml,
dead-copies.toml, kept.toml's hand-written functions that keep something,
the overrides.toml functions that keep the original's frame (`frame`,
`keeps`), the spins of the original that its functions wait out (`waits`),
the rounds of the original that they wait out where they repeat (`rounds`),
the areas' libraries' unreachable functions, waivers and unhashed
output, the golden master's unset bytes of the saves
(`crates/golden/src/save.rs`, `UNSET`), evidence-baseline.txt's lines of
each table, and the stubs of hand-written functions by their reason
(`gen-stubs:hand-written:<reason>`, "Stubs, callbacks and the call log"),
which rise with a new stub of one, or a stubbed function made hand-written. Every run, before anything else, and the unit tests fail while a
count differs from the file, up or down, so an addition changes the file in
the same commit, where it shows in review: a rise is a new waiver, which
needs its evidence and its reviewer's eye. `civ3-tester waivers` prints the
counts beside the file's, and `--write` writes them and names each table
whose count rose. A new table is a line of `TABLES` in
`crates/tester/src/waivers.rs` and one of the file. The selfcheck's planted
bugs (each a check that must fail or pass) and `tools/tests/guest_offsets.baseline`
(a count of raw offsets in hand-written code that only falls) are no waivers.

## Known differences

Where the recompiled code differs from the CPU by design (x87 values as
doubles, libm transcendentals, untranslated `shld r16`, a few game functions),
`crates/gen/src/known/table.rs` says exactly how much (`known.rs` has its types):
each entry matches tests by group and description and allows only certain
differences, checked by the driver in every state. Most allow one x87 stack register
to differ by a tolerance: the reference rounded to the nearest double (`fild m64`
above 2^53, the constants), a number of ulps (rounding and precision control, `fpatan`,
`fyl2x`), ulps plus `|x| * 2^-64` for the trigonometric instructions, whose
argument reduction differs, or the reference converted to a double for
results outside the double exponent range. Others allow a float in memory
to differ by ulps, a float or double stored in the subnormal range to differ
by one step (the x87 rounds such results twice; x87 game blocks), the
status-word bits of `fprem` quotients (and for partial remainders C2 and
ST(0)), or a trap on one side (`shld r16`).

An entry may allow a call of a stub, with its arguments, to be in the call log more
or fewer times, anywhere (`known::Call`): the logs compare as the same with every
such call left out and as many others, where neither ran out of room, and the stub
takes no result from the queue, so that the calls after it get the same results.

An entry may name the registers and the memory that may differ (`known::Range`: from
0, from a register's value in the state, from a pointer that the reference's run left
at an address or in a field of a register's object, in any object of a class, by its
vtable, in any object of a game global's id list as the reference's run left it,
`Base::Items`, or in any element of an MSVC 6 vector, a global's or a register's object,
`Base::Elements`), and may hold only in the states whose original run shows a game bug's
precondition (`known::Ran`: the reference ran some of the original's addresses and
none of others, or a block of its run started at one, which a jump to it gives and
running on from the code before does not; the captive's way home,
`docs/re/departures.md`, "The captive's victory location"); in every other state the
test compares exactly. TOP, the control word, the other status bits and registers,
and all other memory stay exact. A state that differs otherwise fails its test,
whatever its group shows otherwise.

A test has the first entry that matches it, and besides it every entry of `known::ALSO`
that matches: each allows memory ranges alone, in the states where its own `Ran`
conditions hold (the spec's `g`, `gm` and `gc` lines), added to those of the test's own
entry, or to none. They are for the bytes of an object that the functions of many tests
make, whichever entry each test has (a founded city's teleports and its timers'
allocator: `docs/re/departures.md`, "A new city's teleports"). A test without an
entry of its own counts its known states under its first ALSO entry, whose counts are
`Count::Unset`.

An allowance can also require exact initial input bytes (`known::InitialBytes`),
through a register pointer or a pointer stored at an offset from an initial
register, such as a stack argument. Every byte condition must match in addition
to a `Ran` alternative. Include the NUL when matching one particular string:
its longer prefix-sharing versions must still compare exactly. The driver
captures these conditions before either implementation can modify the inputs.
For an original unset read that decides an output, `Allow::known_fill` can
explicitly classify its fill difference too. This requires a positive `Ran`
path condition and allows only the listed registers and exact memory ranges.
Where the read's path alone does not establish its precondition, also require
exact initial bytes or a global's range (`Allow::within`: a dword of a named
global from one value to another). The check
still fails on every other differing output. It does not change the fill
behavior of existing allowances; the report counts these departures separately.
Where the path itself proves the read ran without its setters, `fill_stores`
can instead name its exact output instructions. Both reference fills are traced:
each differing byte must come from a listed store, with the other fill either
using one too or leaving that byte at its initial value. This also narrows an
allowance over an object list to the bytes those stores actually wrote; another
unset write even inside the same field range still fails.

Each entry records how many states show the difference in the default run (`states`:
a run whose `--suites`, `--states`, `--instances`, `--blocks`, `--funcs` and `--seed`
are their defaults); more fail the run, and in an unfiltered run so do none, except
for entries recorded with 0, which only larger runs need. `Count::Unset` entries name
why their count is not invariant: an unset value can equal the replacement by accident,
and code/stack layout changes that coincidence. Their recorded counts remain visible
as samples; their exact path/input predicates and output ranges still hold for every
state. All other entries retain the count check. The counts were taken on an
AMD Zen 5 with glibc's libm: on another CPU or C library the reference's x87 and
libm's results can differ, and `--ignore-known-counts` skips the comparison.

## Self-check

```sh
target/release/civ3-tester selfcheck
```

checks the tester itself, on tests with known outcomes:

- Bookkeeping (`crates/tester/src/selfcheck/cases.rs`): which states count as compared,
  and that a test that compares nothing fails; the known-difference tolerances, each
  allowing exactly what its entry says, including the conditions on what ran and on
  exact initial bytes; that a signalling NaN stored again compares equal; both limits
  (the reference's on an endless loop, the lifted side's with a lifted function
  replaced by one); reserve states; a load that wraps around 4 GiB; a store into the
  driver's pages.
- Which lifter warnings fail a run, and that flags read after an indirect call are a
  recompiler error.
- That an object is rebuilt when a header it includes or its flags change.
- The fill check, on tests whose outcome is known to depend on the fill or not, and
  `known_fill`, which stays strict for anything but its exact input, path and outputs.
- That the flag-passing edge cases fail when bugs are planted in the lifter's flag
  passing (`cfg::FlagBug`: tail jumps, or only conditional ones, that do not publish
  entry flags, flag returns not passed on to tail-jump targets, entry flags not passed
  on through calls), each in the tests it must fail.
- That the `overrides` suite fails hand-written functions with planted bugs while
  their recompiled originals pass, and passes harmless changes
  (`crates/tester/src/selfcheck/plants.rs`, which lists each with its function: `fails`
  says which it is). Bugs of the kinds a hand-written function could have: an
  off-by-one, unsigned compares, an argument slot the original writes left alone,
  another ecx on return, a call's return address pushed as the call's own address,
  a call made from the entry esp while a local kept below it is live (which the
  call guard, `docs/ARCHITECTURE.md`, "What a hand-written function keeps",
  catches, and its harmless twin, whose local is written only after the call),
  a global read as a byte or a word, an edge case's path dropped. A function that waits out
  a spin of the original (`credits_run`) has a due a millisecond late, one a millisecond
  early and a tick taken after the wait without the original's test, which the wait's
  models must catch, and its harmless twin, the wait left out, which is the original's
  spin. The functions that wait out their repeated rounds (`victory_screen_show`,
  `rank_view_show`) have a still that ends a millisecond past the next remark's time,
  stills that take the remark's fade, the blink's fade or the blink's next cycle for
  steady, the blink's stills claimed in every phase (one where the strike ends its
  phase, which the round that comes back to the cycle must fail), and the wait placed
  before the round's pumps, which the tester's `frame_wait` must catch, and their harmless twins, the wait left out, which are the original's
  rounds.
- The static checks below, on small programs with known answers
  (`assumptions::self_check`).

A planted bug the states stop catching is fixed by reaching its path again, not by
swapping the bug, unless that path is shown unreachable.

The planted-bug check needs the game, from `CIV3_DIR` or `game_gog/`. It runs the
planted functions' tests with 4 states each and the dedicated tests' edge cases only.
Its common code is generated and compiled once with all CPUs, in
`<build dir>/selfcheck/` but for the hand-written objects, which it shares with a
run of the tester from the same build directory. A round is the bugs that can be on
together. It is a small shared object that the rounds' workers write over the common
build at each function it defines (`selfcheck/patch.rs`), as a link of it ahead of the
common objects would have it, so that no round links anything; all rounds' runs of
their functions' tests take one queue of the one set of workers. Nothing is kept
between runs.

Rounds keep native C++ callers apart from the functions they call too:
the harmless change that halves on-map x before truncating it must pass
without inheriting a planted bug in its tile lookup. The terrain writer's
states include the reader's default of zero for a missing `unknown_80`,
which the writer must replace with 3.
Its PRTO writer mutation skips the first item of each list; omitting the
length check changes nothing on the writer's streams, which take every byte.
Like the main tester, the self-check requires `--long` for explicit tracing.

## Suites

- `forms` (`crates/gen/src/gen_forms.rs`): every distinct instruction form in the code
  the recompiler discovers in `Civ3Conquests.exe` and `jgl.dll` (iced `Code`,
  operand classes, addressing shape, prefixes), using up to six of the game's
  own encodings per form. Memory operands are pointed into a scratch area,
  absolute ones relocated into it. Shift/rotate counts in CL run in count
  classes (0, 1, below/at/above the operand width, 32 and up).
- `edge` (`crates/gen/src/gen_edge.rs`): hand-written edge cases (counts, multiply/divide
  overflow and #DE, bit tests with far offsets, string instructions with
  `rep` and DF=1, atomics, also on unaligned addresses, high-byte registers,
  lazy flags whose operands change before use, calls, `ret n`, loops, a jump to itself after a call that ends the state, switch tables, also ones whose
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
  writing them (`emit::analyze_flags`' fixed point). The lifted side starts
  every state with random flags in `c.rflags`, so a missing publish reads
  wrong flags instead of the all-clear default.
- `sweep` (`crates/gen/src/gen_sweep.rs`): every integer instruction the lifter translates
  in every operand size and kind, including encodings the game never uses,
  with register operands that repeat or share a register (`xadd eax, eax`,
  `add ah, al`).
- `x87` (`crates/gen/src/gen_x87.rs`): every load/store format, arithmetic in all operand
  forms, compares feeding `fnstsw`/`sahf`/`test ah`, `fist`/`frndint` in all
  rounding modes, constants, transcendentals, control/environment
  instructions, compiled-code sequences (`_ftol`, the CRT's `exp()` core),
  NaN bit patterns (propagation, real indefinite, signs) compared exactly.
  Special values come in two groups: NaN, infinities and zeros, which the
  double model handles exactly, and values at the ends of the double range,
  whose arithmetic results the x87 keeps in its wider exponent range.
  `fscale` and `fxtract` also run with explicit operands, one test for each
  pairing of zeros, infinities, NaNs and a few finite values.
- `blocks` (`crates/gen/src/gen_blocks.rs`): straight-line runs of real game basic
  blocks. AF, which is not modelled, is masked where `pushf; pop` moves it
  into a register, and in the registers, stack slots and PF/ZF it reaches. All memory
  is compared exactly; x87 registers that hold a NaN on both sides compare equal,
  whichever NaN.
- `funcs` (`crates/gen/src/gen_funcs.rs`): whole game functions (with every function they
  call or tail-jump to) that need no imports, switch tables or indirect calls, run with their
  real control flow.
- `overrides`: below.

## overrides

`crates/gen-core/src/generate.rs` and the module crates over it (`gen-rules`,
`gen-maps`, `gen-files`, `gen-dedicated`, `gen-units`, `gen-cities`, `gen-moves`,
`gen-engine`, `gen-controls`, `gen-ui`, `gen-jgl`, on `gen-stubs`, `gen-world` and `gen-checks`).
`crates/gen-core/ADDING.md` is the guide to adding a kind or a test module.

### What is compared

Every hand-written function of `civ3/overrides.toml` and of `jgl/overrides.toml`
(`docs/ARCHITECTURE.md`, "Hand-written functions"), compiled from `civ3/` and `jgl/` into
the code under test, and its recompiled original, each against the original's bytes under the reference, in two
tests from the same states and the same run of the original (but for those of jgl's that
have `untested`, why the suite has no world of them yet, which the report lists and the
shadow check and the golden master check meanwhile): the recompiled function's
test calls the original through a slot (`harness::SLOT_CALL`), and the hand-written
one's is its variant (`Test::variant_of`), whose lifted code's calls through it go to
the hand-written function instead, so the original runs under the reference once for
both, and the states are made once; but not the entries of dropped libraries
(`dropped = true`), which leave the original's work out (`docs/ARCHITECTURE.md`,
"Dropped libraries").

Compared is what the calling convention makes visible: eax (edx for 64-bit results,
the x87 stack for ST(0) results), esp after the return, the callee-saved registers and
memory, but not the called function's dead frame below the esp it returns with, nor
ecx, edx otherwise or the flags.

Of that dead frame, which holds the frames of the function's callees too, each byte is
compared where the code that wrote it last in the reference's run keeps it: the driver
follows the frames of the copies of the originals there and notes, for each write to
the dead frame, the copy it comes from and the offset from that copy's entry esp.

- A copy of a hand-written function's original keeps what the entry's `keeps` lists,
  `keeps = { frame = [[offset, length], ...], registers = ["ecx[16:31]", ...] }`, the
  frame's bytes by offset from its entry esp (`docs/ARCHITECTURE.md`, "What a
  hand-written function keeps"), and, for the copy that the test's own code calls, what
  it writes above the arguments its `ret` pops, its callers' memory, which they read: a
  cdecl function's arguments, which it may use as variables, and what it writes through
  pointers. What the copies and stubs below it write into the frames of their callers
  is read, if at all, by code of the test, whose results show it; an inner copy's
  argument slots that its callers elsewhere use as variables are compared in that
  function's own test, where it is the outermost.
- A copy of a recompiled function, which runs as its copy on the lifted side too, keeps
  what the stack audit's runs read of its frames (`tools/tester/data/kept.toml`'s
  `[recompiled]`, `docs/re/stack.md`), nothing for one whose frames they never read, as
  a hand-written function's `keeps` holds what they read of it.
- One whose `ret`s pop different sizes keeps its whole frame, as does code that is no
  copy, but for the frames of the stubs and callbacks below the esp a copy calls them
  with (what they push is the tester's: the HLE's imports they stand for leave nothing
  below the guest's esp, and what game code that the stubs stand for saves, where it
  matters, the call log has, below); so would the copy of an entry with `frame = true`,
  which no entry has.

So a hand-written function that drops a byte that later code reads, or calls its
callees at other depths than the original, fails where later code would read something
else, and one that calls a stub whose frames later code reads at another depth fails by
the esp in the call log.

The hand-written side runs with the call guard on (`docs/ARCHITECTURE.md`, "What a
hand-written function keeps"): each of its calls fills the 0x8000 bytes below the esp it
is made from with 0xa5, before the call and after it, down to the bottom of the test's
stack regions (`LiftedIn::stack_floor`). So a function that keeps a local below a call's
esp and reads it after the call, or hands it to the callee, fails whatever the stub it
calls pushes, which is little. The fill is dead frame, compared only where the bytes'
writers keep them, which no function does today. The tester's platform layer
(`tools/tester/platform/`) calls the import stubs without the guard
(`civ3::platform_import`): it stands for host code, which writes nothing on the guest
stack.

The registers: the parts of ecx and edx that an entry's `keeps` lists are compared, all
of them with `frame = true`, here and in the dedicated tests' drivers. The suite refuses
an entry without `frame = true` whose `keeps` lacks what later code reads of the
function's frame and registers, which `tools/tester/data/kept.toml` lists
(`docs/re/stack.md`; `tools/tests/kept.sh` writes it).

The call log (below) holds each stub's callee and arguments, never a return address, and
no kept byte holds one that a hand-written function's call pushes, so those push none of
the game's. Recompiled code pushes the game's return addresses and the copies of the
originals their own, and a dword that differs is the same where the reference holds a
copy's address and the lifted code the game address it stands for, in the bytes of it
that neither side has overwritten since (a text buffer's bytes written over a return
address).

A function that hand-written code passes by its game entry (`civ3::entries`) for others
to call through the pointer, and the original by its address, the DCL's callbacks that
compress and decompress give implode and explode and the city screen's queue's choice of
a row that its fill gives the queue's list box (`BY_GAME_ENTRY` in
`crates/gen-stubs/src/consts.rs`), is its copy on both sides: a copy that pushes or stores
its address takes it into the test (`generate::pointed`), the copies of the originals
take its copy's entry instead of the game's (`gen_funcs::function_info`'s `pointers`), and
the tester's `civ3::entries` has it too (`generate::copy_entries`), so that both sides keep
the same pointers and call the original's copy, whose hand-written function has tests of its own.

An entry's `heap` sets the stubs' heap's bytes, for a function that allocates more than
the suite's 0x2000 (the DCL's work buffers). Where the code uses the x87, the states start
with a few registers in use, as in `funcs`, and the x87 stack, control word and condition
codes C0, C2 and C3 are compared too. The states start with 53-bit precision, Windows',
and an entry's `precision` can list others (24 and 64 bits), with a pair of tests for each:
the game's random numbers, whose product of the step and the limit 24-bit precision rounds.
There are no demand pages, so a read past the end of the data region faults, as one into
unmapped memory would in the game.

An entry's `crash_args` gives the argument kinds of a crash test besides its tests: states
of a corner that the game reaches and the original crashes on, a bug the rewrite keeps
(`player_peace_value`'s war between two players without cities, `fighter_odds`' attacker
without an attack against a defender without a defence). Every one of its states must trap
the same way on both sides (`Test::traps`), and one that runs to its end fails it. The
other worlds keep that corner out, by a hook where a test copies the function, so that
their states compare outcomes ("Reachable states").

### Arguments

Arguments come from the kinds each entry lists (`crates/gen-core/src/kinds.rs`,
`make_args.rs`, and each module crate's `KindDecl`s): the first states of each test go
through the edge cases, the others are random. States in which the original traps (#DE on a
zero divisor) must trap the same way. The kinds' code is the list; in outline:

- plain values: strings and buffers at every alignment and ending at the last dword of the
  data region, counts around their lengths, enumerations through all their values, counts of
  records from none to their most, characters also above 255 and negative with a letter, digit
  or space in the low byte, flags and choices among a few values whose edge cases meet every
  other argument's, null pointers;
- arrays of elements of any size, sorted, reversed, all equal or laid out for qsort's pivot,
  pointers to their elements, and constructors and destructors for them that log `this`;
- the random number generators' states, whose next step gives its edge results
  (`rand-hit:<n>` for a draw of one in n);
- doubles on the stack or in ST(0) (`st0=double`: zeros, halves, values at and next to integers
  and the integer limits, denormals, infinities and NaNs, but no signalling NaNs on the stack)
  and the rounding control (`cw=rounding`), each double under every rounding control;
- the C runtime's file functions' handles, streams, file names, fopen modes, open flags, byte
  counts, offsets, seek origins and Win32 errors, its atexit table (none to more than 32
  entries, never without one), whose callbacks the call log tells apart so that their order
  shows, and printf formats of MSVC 6's syntax, with the arguments that go with them
  (`crates/gen-world/src/formats.rs`);
- the game's objects by field name (`crates/gen-world/src/world.rs`): maps with edge widths,
  heights, wrap flags and tile counts, arenas, DataIO objects and records, tiles, players
  (`players.rs`), units, cities (`cities.rs`), the records of every save format's and version's
  size, each shorter, longer, empty, of another FOURCC or failing at each part, objects whose
  vtables' slots are callbacks for the virtual calls of the code under test;
- small worlds, for the function high up: the module crates', such as the scenario's records in
  files that streams read, whole, cut short at each field or past the file's end
  (`crates/gen-rules/`), saved games, autosaves, the start-up's folders, the scenario list, the
  Hall of Fame, INI files and the file dialogs (`crates/gen-files/`), BIQ files of sections in
  any order (`crates/gen-moves/src/scenario_file.rs`), a city's turn
  (`crates/gen-cities/src/city_turn.rs`), the file browser and the screens (`crates/gen-ui/`).
  Their comments say what they make and how the game reaches it.

An entry's `globals` sets named globals in every state to a value of a kind, like an argument,
in the order it lists them, and a dword in one as `<global>+<offset>` (the lock-table lock's
entry, which must not be null). Globals have kinds of their own:

- `table:<n>:<kind>` fills a table;
- `vtable:<guest>@<offset>,...` makes the global a vtable of callbacks (for a constructor that
  stores its address and calls through it);
- `image:<lo>:<hi>` keeps a pointer into the image's data and the bytes around where it points
  (the ctype table); `image` keeps the global's bytes as the image has them (the locale handles,
  which a copy can reach through `lea` and an offset rather than an absolute operand, whose
  global keeps the image's value anyway); `image:strings` is `image` with the strings its dwords
  point to;
- `stdio-world` sets nothing itself but gives the states the stdio world (below);
- `cfltcvt-table` fills the original printf's and scanf's table of conversions (`_cfltcvt_tab`)
  with the copies of the functions that the runtime's start-up (`_cfltcvt_init`) puts there in the
  original's run, which the test then copies too: the original code reaches them only through the
  table, and the hand-written `_output` converts floats itself;
- `onexit`, the C runtime's atexit table.

An entry's `world` lists kinds whose values the state makes as an argument's, in their
module's slot, but passes nowhere (`Where::World`): the worlds of a callee's own tests, for a
function that finds their objects itself, such as a network message's handler, which looks its
units up by id. Each value goes to `Ctx::world_args` as its slot makes it, from which a later
slot's kind takes the world's objects (`crates/gen-ui/src/net_handlers.rs`); the kinds count as
the test's bases, so their modules' hooks and copies come with them.

The tests keep the C runtime in the C locale, which the game never leaves: the stubs of the
other locales' functions are never called, and a test that called one would fail by the call
log.

### Copies and their places

A copy holds a function's bytes from its first to its last, up to 64 KiB, and a function that
the copies only jump to may return through the slot of its source's return address. A
recompiled function that the tester's platform layer calls or that tools know by name (`recompiled =
true`) is copied like the others and lifted under its name, and so is one that is the platform's in the game
(`platform = true`: the C runtime's streams on the host's, `civ3/crt/streams.cpp`, the allocation adapters on
TLSF, `rand` and `srand`, whose state is the host thread's, and the file system's functions,
`civ3/crt/fileops.cpp`): the tester runs the original in its place, and the golden master checks the
platform's. A hand-written function whose address a copy pushes (the scenario's
records' constructors and destructors, which the array iterators call) is copied too: the copies
push its game entry as it is, as hand-written code passes it, and the iterators' stubs call its
copy.

The copies' references to game data are relocated into the ABS region, the image's address A to
ABS + A - 0x400000 (`harness::game_place`): absolute memory operands, tables indexed by registers
and addresses taken as 32-bit immediates, wherever they point into a section of the image that is
not code. Every address keeps its distance from every other there, as the code needs: it reaches a
field from its object's address (the scenario's BLDG count at `scenario + 0x878`, the map's
continents at `map + 0x214`) as well as at the field's own global, a table's end from its start,
and the network object's queue of animations from the object and from its arrays. The region holds
the whole image, 9 MiB, filled only where a test touches it. The hand-written side is compiled with
a `civ3_names.h` of the relocated places (`civ3::globals`, and in `civ3::imports` the relocated IAT
slots), so both sides use the same memory.

jgl.dll's functions are copied from its image the same way, its address A to JGL + A - 0x10000000
(`harness::image_place`), in a region after all the others, so that their fills are what they were
before it (`harness::layouts`), and its hand-written side is compiled with a `jgl_names.h` of its
places (`jgl::globals`, `jgl::imports`). Its relocations say which dwords of its data and which
fields of an instruction are addresses (`relocation::data_refs`), where the exe's are found by their
values. Each module's tests are made from its own program, overrides, names and analyses
(`generate`'s `module_gen`; the callers' reads of jgl's functions include the exe's after its
indirect calls), the exe's first, so that jgl's tests change none of the exe's states.

A copy's switch tables follow it, of its own case labels, and its jumps read them
(`gen_funcs::function_info`: the entries of the game's table, as far as they are the targets the CFG
resolved, also those before the table's address and after entries that are not targets, for jumps
that index back from a table's end or never take its first entry, as `memcpy`'s do), and the byte
tables that a sparse switch's index is loaded from before its jump (`mov cl, [eax+table]`, a
terrain's `default_landmark`), as far as their bytes are indexes of the jump's table; the lifter gets
the jumps' targets from the copy, as the game's build gets them from the metadata. A tail jump to an
import (`jmp [slot]`, `getSystemCP`'s) reaches its stub, one through a pointer in an object
(`jmp [edx+0x114]`, a vtable's slot) what the state points it to, as an indirect call does, and other
indirect jumps (through a global) are refused. A copy may restore esp from ebp with
`lea esp, [ebp-n]`, the epilogue of a frame with an exception registration (the C runtime's `__try`
blocks, whose `__except` blocks the copies never enter). A copy that ends in a call that does not
return (`_exit`) ends in a jump to itself: the tester's lifter does not know that the call does not
return, and would lift on into the padding after the copy.

### Stubs, callbacks and the call log

What the copies would need the rest of the process for is stubbed on both sides: the Win32 functions
they import (through their relocated IAT slots, whether a copy calls through the slot or loads it into
a register first; `IMPORT_STUBS` by name, and `TEST_IMPORT_STUBS`, which replace some of them for one
override's tests) and game functions by entry (`GAME_STUBS`, `crates/gen-stubs/src/game_stubs_*.rs`).
A stub stands for code that works on other objects or the rest of the game; its comment says what it
does and what it answers. A stub of a function that draws from the game's random numbers or the C runtime's
rand, which the tests run for real, makes the draws the function makes (`helpers.rs`'s `game_draws` and
`rand_draw`), where the arguments or the state decide them, or as its answer says where the callers' worlds
lack what decides them: none or one by a bit of the answer, or, for a function that can draw more than once,
none or one to as many as its entry allows (at most 256), by that bit and eight more of the answer that no stub
tests, so that the later draws see the state a game has. `crates/gen-stubs/src/draws.rs`
says for each such stub how, or why its function makes none in its callers' states, and puts the draws into
the stubs' bodies. `civ3-tester draws` finds the stubs it needs from the recompiler's call graph: those whose
function's original can draw from the game's generator, rand or jgl.dll's (through every function it calls),
where a tested function's original can draw from the same generator after a call of the stub (a draw in a
block that the call's block reaches, or in the callee after its own call of the stub; its copies stop at the
stubs, and a stub's own draws, whose values nothing reads, do not count). It prints, a line each, the stub's
reason, entry and name, whether it is hand-written or recompiled, the generator, whether its body draws, its
entry's kind in draws.rs (`unaccounted` without one) and the tested functions, then the counts; it fails
where a stub has no entry, or an entry no such draw, and so does every overrides run, at its start. `--all` adds the stubs whose function draws with no
tested function drawing after it, `--why` each entry's reason, `--paths` a shortest chain of calls from the
stub to a draw, `--tree` each function of its call tree that draws, and `--without NAME,...` leaves functions
out of the graph (as if nothing called them), to see what is left once a path is accounted for. Conditions
are not read: a pair says that some path draws after the stub, and the stub's function's code decides its
entry. The tables stub a function by its entry, for every test but its own (one stub
an entry, which every test shares), and each entry takes the reason it is stubbed where it is declared
(`Tables::stub`, a row of `stubs_list` or of a table such as `UI_STUBS`): a `Why` of
`crates/gen-stubs/src/why.rs`, whose variants say what qualifies and what the stub must still do. A stub of
a hand-written function keeps it from running in its callers' tests, so every run checks at its start, and
a unit test, that each has a reason, naming any that has none; `data/waivers.txt` counts them by reason
("The waiver tables"). `civ3-tester stubs [REASON]... [--body] [--recompiled]` lists them, one a line in
why.rs's order as reason, entry, name and where gen-stubs declares it (the line of the `stub` or
`stubs_list`, or of the loop over a table), of the reasons named or all; `--body` adds what each stub does
(its arguments, its answers and its code, with the queue's read as `RESULT`), `--recompiled` adds the
stubs of recompiled functions, marked so. Where the real function can run in its callers' worlds, it is
better not stubbed:
the report's section of these stubs (below) shows the groups whose tests reach each. Among them the C runtime's `calloc`, `malloc`, `realloc` (a new block, nothing
copied) and `free`, whose heap is set up at startup, `operator new` and `delete`, which are `malloc`'s
and `free`'s, `_heap_init` and `_msize`.

`exit`, `_exit` and `_amsg_exit` end the process: their stubs load from an unmapped address (`EXIT`),
and the driver compares the states of runs that both stop there as those of a return, but for the
registers, esp among them, and the thread's exception list (fs:0, where the original leaves a handler's
frame that it registered), which nothing sees once the process ends. They note their calls before they
stop the run. So do the stubs of the game's functions that end it: `error_message`, and the range errors
that throw what the game never catches (`vector_out_of_range` and its copies). Hand-written code that
calls one of those calls its stub. A throw or a fatal error of the hand-written code is the platform's end
of the process (`platform::process::uncaught_throw` and `runtime_error`), which the tester's platform layer
(`tools/tester/platform/process.cpp`) turns into a call of `_CxxThrowException`'s or `_amsg_exit`'s stub,
as the originals call them there, so both runs stop at the same call. The stub of `exception`'s constructor
(`exception_construct`), which the originals of the range errors call, leaves its call out of the call
log, as the hand-written range errors make no exception base.

The network game's send of a message (`mp_message_send`, `crates/gen-stubs/src/messages.rs`) records the
message it is given as well as its arguments: the head's size and kind and every byte past the head up to the
size, a dword at a time, into the call log and its hash, so that a sender's state fails where the message it
builds differs from the original's, whatever frame or block holds it. The rest of the head is the send's own
or `mp_message_make`'s, which its own tests compare. Bytes that a sender leaves unset and its receiver never
reads (a flag's padding, a name's bytes past its NUL, the byte that the files' messages carry past their
file) are left out by kind (`messages::UNSET`, `messages::TEXTS`, `messages::LAST_BYTES`), each with the
receiver's code that shows it, and counted as waivers; any other unset byte fails the fill check. The network
game's worlds for its senders are `crates/gen-ui/src/net.rs`'s kinds (`mp-object` and the others), and those
of its setup and the files it transfers `crates/gen-ui/src/mp_setup.rs`'s.

Those stubs that are hand-written functions are copied for their own tests, where other copies
that call one reach its stub, as hand-written code does: the tester
builds `civ3/` with weak definitions, so that the stubs take their names (`civ3_<name>`) for the other
functions' tests, and each hand-written function's tests call it as `civ3_tested_<name>`, an entry that
`override.h`'s macros add for the tester (`CIV3_TESTER`).

The report's summary has a line of the stubs of hand-written functions by reason, and its body a section
that lists them once by reason, then, by overrides group, those that the tested function calls itself
(the recompiler's direct calls and tail jumps of it), which are the ones that matter, and those that only
its copies reach.

The stubs keep one thread's TLS slot, last error and id, and a small bump heap, which fails
the state as `out-of-heap` (`HEAP_OVERFLOW`) if sequential allocations pass its end rather than
wrapping to `HEAP_START` and overwriting live blocks (while a single request larger than its
capacity or past `ALLOC_LEFT` returns `0`, and `realloc` on the most recent block reuses its
tail unless called with size `0`, which frees it and returns `0`). The national language
functions' stubs (`crates/gen-stubs/src/import_stubs.rs`) work on the strings as Windows' do where the C runtime
sees it, and fail when the queue's next result is 0. `lstrcpynA` copies as Windows' does, and the registry's stubs, for the tests that read
the folders, answer Install_Path as the HLE does; neither is logged, as hand-written code copies the string
and asks the platform itself. The slot is either empty, so that the C runtime allocates the thread's data
block on the first call, or holds a block, whose fields an entry's `thread` can set like arguments.

In some states an allocation or `TlsSetValue` fails, so that the runtime's error paths run: in the C
runtime's tests in the edge states, which go through nothing failing and each of those, and 15% of the others,
in the game's, which meets them only when memory runs out, the thread's own edge states and 3% of the others,
but not where the slot is empty: in the original's run the game's code runs on a thread whose block the
runtime made at start-up, which no failure ends ("Reachable states"). Nor in the states of a kind that says the game would crash on one,
nor in the game's code over the stdio world, whose files' code allocates its buffers and copies unchecked.

The stubs and the callbacks that arguments and globals point to (`CALLBACKS`: `callback:<name>`,
`callback-or-null:<name>`, and `object:<name>@<offset>,...` for an object whose vtable has them at those
offsets; `compare` is a comparator for arrays) are guest functions that append each call to a call log in the
data region: a tag for the function, ecx for thiscall ones and the stack arguments, with the number of calls
and a hash of all of them. The log is memory, so both sides compare it: a callback called with other
arguments, another `this` or more often, an import called with another handle, or an allocation of another
size, fails the state. Callbacks, and stubs that need to, return the next value of a queue of results that the
first states start with edge values (0, 1, 10, 0xFFFF, -1, INT_MIN) and that wraps around, within what the
function can return ("Reachable states"). Indirect calls in the copies reach whatever the state points them
to.

The game functions' stubs whose function, or a function it calls, has a frame that later code reads, as
`kept.toml` lists the stack audit's reads that matter (the save class's frames, `docs/re/stack.md`, none since
#131, which made the date's reads don't-care), would also note the esp they are called with, which those frames
are below, and the callee-saved registers that the function or its callees save there while they still hold its
caller's values (`civ3_recomp::frame::Exposure`, none today; calls through pointers are not followed, nor
calls of the functions that end the process, after which nothing reads a frame). So a caller that calls them at
another depth fails. Elsewhere a hand-written function may call higher than the original and hold any values in
the callee-saved registers: what the stubs and callbacks stand for would save them in bytes that only don't-care
reads read, whose values change neither the game's course nor its saves (the poison run, `docs/re/stack.md`,
"What the reads change"), and the self-check has a hand-written function that calls higher, with another value
held, which passes. Nor does it matter where it calls lower than the original's run writes, as where an original
tail-jumps to a callee with its arguments in place: the dead bytes that the run never wrote hold what earlier code
left there, which a read that mattered would read as its writer's kept bytes, whose writer's calls the log has at
their depths, so they are not compared.

A stub's argument that points into a stack, whose place depends on the depths of the calls that lead to it, is
logged as one (`STACK_ARGUMENT`); what the stub writes through it shows where code of the test reads it. But one
that points into the game popup on a stack that `popup_construct`'s stub was given last (`POPUP_ANCHOR`), while
that popup's frame lives and until the stubs of its destructor's last steps drop it, is logged by its offset in
the popup (`POPUP_ARGUMENT` plus it), which the depths leave alone, so that a pointer to the wrong member of a
popup on the stack fails. The anchor is each side's own popup's address, which memory does not compare. The
destructors of a popup's parts, which other objects' destructors call too (`POPUP_PARTS`), are logged with
their objects as any stub is, so that a missing, extra or misplaced destruction fails, and take no result: the
originals inline a popup's destructor to different depths, which hand-written code follows
(`GamePopupInlines`, `civ3/include/civ3/ui/game_popup.h`). The compiler inlines its text's setters to different
depths too, so `popup_construct`'s stub gives the popup a vtable whose slot 0x170 (the text's) is the
`popup_text` callback, which the stubs of `popup_set_text_key` and `popup_form_set_text` call too, and it makes
the arena of the popup's name lists the object arena of the moment, which their destruction gives back.

The calls through pointers that the stubbed functions reach are mostly virtual methods, whose slots give no useful
bound (slot 0x18 holds 124 methods), and the callbacks stand for such code; the stack audit's runs reached none
that reads a frame that matters. The new handler, the one pointer the heap's functions call, is never set
(`_pnhHeap`, 0x00ccf484).

A hand-written function that waits out a spin of the original (`docs/ARCHITECTURE.md`, "Spins
waited out") calls `platform::timer::wait_until`, which the tester's platform layer
(`tools/tester/platform/platform_timer.cpp`) works on the test's clock: the cell `CLOCK` of
`gen-stubs`' `marks`, which the test's own timeGetTime stub moves on by the state's step
(`marks::waits::WAIT_STEP`, a fixed number of milliseconds a read, so that where the spin
leaves is determined) before each read, and which the comparison covers. The clock's reads
are left out of the call log (`Guest::unrecorded`), as their number is what the wait changes.
A dword of the state (`marks::waits::WAIT_MODEL`), which the generator draws, gives the wait's
model: the jump, which moves the clock on to just before the read at which the original's
spin leaves (the skip arithmetic of the game's deterministic clock,
`platform::clock::queries_before`), and the early wake, which returns at once, as an
interrupted sleep may. In both a due not ahead of the clock traps (`rc::trap`), which the
original's run never does. Both must compare equal to the original on everything: the jump
fails a due that is late or early, and the final clock equals the original's only if every
query outside the spin is still made; the early wake fails a loop that ticks without testing
the original's condition again, and anything that came to depend on the wait. The places
and models reach the C++ as `tester_clock.h`. The credits' run is the one such function
(`gen-ui`'s `credits_draw.rs`, the `credits-run` kind).

A hand-written function that waits out its loop's repeated rounds (`docs/ARCHITECTURE.md`,
"Repeated rounds waited out") calls `platform::window::frame_wait`, which the tester's
platform layer (`tools/tester/platform/frame_wait.cpp`) makes return at once, changing nothing,
so that the loop must match the original on everything, the clock's cell included. It runs
the game's deterministic repeat check on the test's world of rounds (`gen-stubs`' `marks::rounds`,
which the end screens' runs' states make, `gen-ui`'s `end_screens.rs`): each read of the clock,
the run's timeGetTime stub's and the draw's in the screen's refresh, which is a callback that
draws as the screen's draw does by the time (its compares the original's, its writes the
remark's times and the bulb last sounded, what it drew left in a dword of the world), takes the
next of a schedule of readings, each relative to the clock or to a field of the screen (the
remark's times, the phase's start), never going back. So the states go through every edge of
each still, a millisecond before it, at it and after it, with rounds inside the stills, the
clock starting anywhere, its signed and unsigned turns among them. Past the schedule a read
moves the clock on and makes the person's input wait, which the pump of its kind takes as the
window procedure's handler would (`pump_mouse`'s and `pump_keyboard`'s stubs, `engine_movies.rs`),
counting it as guest code that the platform ran. The tester's `frame_wait` follows the world's
reads (the readings, their first and last) and its dispatches as the platform follows its
own, takes the same decisions (`platform/rounds.h`), and for a round that the real wait would
drop requires the memory that the round's pages hold (the touched pages of the state's regions,
which the driver gives it, `lifted::LiftedIn`, but the stack below esp, the clock's cell and the
world's record of its reads, the call log's cells and entries and the queue of results' place)
to equal what the round before left, nothing touched anew, and the round's calls to be as many
as the round before's and, where the log holds them, the same entries. It also fails input that
waits at the wait, which in this world, where time moves only at the reads and the pumps follow
the draw's read, means a wait that is not at the round's end, and a run that ends with a wait
armed: a sleep must be followed by a round (`lifted.cpp` calls `civ3_tester_run_end` as the run
returns, still inside it, so that it can trap). Each failure traps (`rc::trap`) and names the
cycle and the address. The draws here are models, so these states check the stills' exact edges
against the models' compares, which are the original's; against the real draws the stills are
checked by the golden sessions' repeat check alone, at the rounds' cadence (`docs/ARCHITECTURE.md`,
"Repeated rounds waited out", says why that is enough).

### The file system and the stdio world

The C runtime's file functions run over an in-memory file system (`crates/gen-world/src/files.rs`,
`crates/gen-stubs/src/files_stubs.rs`), guest memory that the stubs of the Win32 file functions work on, so that
both sides see the same files and the files are compared with the rest of memory. Hand-written code that calls the
platform's file API (`platform/file.h`) reaches the same file system through the tester's definitions of it
(`tools/tester/platform/file.cpp`), which work on the stubs' file and handle records and failure countdown as the
stubs do, without calling them (a platform handle is a handle record), and give the stubs' last error the Win32
error of each failure, which they turn into the platform's in one place; the stubs whose work the platform does,
and GetLastError, are left out of the call log, so the records show what was done.

The file system keeps the platform's rules, which are Windows' where the C runtime sees them but for those the HLE
does not keep: the dispositions of CreateFileA, read-only files that cannot be opened for writing, directories that
cannot be opened or deleted, reads at and past the end, writes past the end that fill the gap with zeros and past
the capacity that fail as a full disk, negative seeks, and the last error of each failure; but files are disk files
only, new files are never read-only, open or read-only files can be deleted and renamed, and SetFileAttributesA does
nothing. A file's name is its bytes and NULs to the record's end, as Windows keeps it, whatever the string it was
made from holds past its NUL (`copy_name`). The INI file is a table of keys and their values, which the stubs of the
profile functions and the tester's definitions of the platform's INI files (`tools/tester/platform/ini.cpp`) share.
Now and then a ReadFile or WriteFile fails, with an error the platform has, so that the error paths run (but not in
the scenario file's loads, whose loader does not check its reads). What a world's files hold is each world's: its
generator names them at the paths the code makes, and an entry with a `heap` larger than the suite's gets small files
only, whose room the heap takes.

A test whose arguments name a handle, a stream or a file (or whose globals say `stdio-world`) gets a whole "stdio
world" in each state (`files::make_world`): the file system (files of text with CR LF, LF, lone CRs and Ctrl-Z, some
large enough to cross the C runtime's buffer, read-only ones, directories, directory searches under way, and the
deterministic mode's time zone, UTC, which the C runtime has set up already), the C runtime's handle table over it
(open entries with every mix of the osfile bits, closed ones, every entry open, all 64 blocks full), its lock table
(every lock with its critical section) and its streams (`_iob` and those beyond it, reading, writing or both on an
open handle, with a buffer of their own, the program's or none, part read or written, and those not in use as
`_getstream` and `fclose` leave them). Such states are laid out one after another in the data region, which they fill.

### Dedicated tests

Some functions have a test of their own instead of states of their arguments (`test = "..."` in `overrides.toml`,
`crates/gen-dedicated/`), because random states of one call's arguments would not make
what they work on. They use the BIG region (`harness::BIG`, 16 MiB, for their worlds), and most run a script of calls
through a driver in the guest, which notes after each call what its results are (as much of eax as its `returns` gives),
the parts of ecx and edx that the function's `keeps` lists, and hashes of what it worked on. Their files are those under the `--corpus` paths (by default the game,
the checkout's `game_gog/` and the saves in its root), each content once. Each module's comment lists its edge cases.

- `dcl` (`civ3/dcl/dcl.cpp`, `dcl.rs`): implode and explode stream their data through callbacks, which random states
  would not feed with anything to decompress. Explode over every compressed save, scenario and `Civ3XInf.dat`, and
  implode over what it decompresses to (`dcl::decode`, from the image's code tables), with the file's mode and
  dictionary; edge cases with reads split into several sizes: implode over empty, short, incompressible and run-length
  data, block boundaries, repetitions at the largest distance and one beyond, of the longest length and one more, in
  both modes and every dictionary size, and with modes and sizes that are not valid; explode over streams `dcl::encode`
  makes, of every length group and distance code, reaching before the start of the output, ending right after the end
  code (which explode accepts) or truncated, with bytes after the end and bad headers; and random data and streams, some
  corrupt. The callbacks, guest functions like the game's, copy at most a state's `chunk` bytes a read, keep the count in
  their param's slot, run `crc32` over every buffer (the game's skip an empty one; the hand-written `crc32` in the
  hand-written tests) and log each call with the arguments (a stack address as a constant) and `*size`; the output, the
  return code, the work buffer (random, at every alignment), the CRCs, the log and the dead frames by their writers'
  keeps are compared.
- `flc` (`civ3/engine/flc.cpp`, `flc.rs`): the FLC decoder works on the engine's objects through their vtables. The
  world has the FLC object, its file's bytes, jgl sprites and a jgl palette whose methods are guest functions, the
  engine's palettes, the objects the FLC owns, the palette list, and its own stubs of the game functions around the
  decoder, which only its tests reach (`Gen::prepare`'s `own`): operator new (which can fail any one allocation) and
  delete, the palette's constructor and destructor, the player's constructor, its setup after open and the sprite's copy
  from the cache. The mapped file, which the text test tests, maps the world's file (`files::one_file`). Scripts of the
  constructor, open, decode_frame and close, with writes of dwords between them, open and decode every FLC, frame by
  frame and each direction through its ring frame, with the callers' zero load/cache flags (#302); non-Civ3
  creators still exercise the copied-file path; edge cases are FLCs made of every chunk type, odd widths and direction masks, palette modes and
  failures, decode_frame out of range, headers without directions or frames (which divide by zero), corrupt sizes and
  counts, and files cut short. The states leave the SSE2 flag at 0, as the game does now that the CPU-info library that
  set it is dropped.
- `pcx` (`civ3/engine/pcx.cpp`, `civ3/engine/surface.cpp`, `pcx.rs`): the PCX decoders, the dotted lines and the engine's
  surface with its PCX reader. The world has the engine's surfaces, jgl's object, the jgl surface (its creation, which sizes
  it or fails, pixels, pixel addresses, pitch, format, clip RECT, LockBits and unlock, which notes a hash of the pixels), a
  delegate, palettes with a jgl palette and its lookup tables, the default font, the palette list as the flc test's, the
  file's bytes and stubs of the tables the surface holds; operator new and delete and the palette's constructor and
  destructor are the flc test's stubs, as stubs are shared by entry. A call writes over the frame of the one before, so most
  states make one. The states read every PCX through the reader with the surface's own palette, a new one of the list or the
  one given (or none), into 8 bits or (for one in four, by the file's hash) into 16 through the delegate; edge cases are
  made-up files of runs of every count, literal bytes and runs across lines and the image's end, other headers, palettes
  loaded at offsets that wrap around or are negative, the surface's creation and its pixels failing, files cut short; lines
  of both depths around and across clip RECTs; the surface constructed, released, destroyed and deleted; the reader's palette
  modes, flags and names. Lines whose clipped ends are one pixel are left out, as the original writes on until it faults; so
  are palettes loaded from entries whose load would read a return address in the frame, the copy's in the test: those past
  255, those from -40 and a negative count, whose load hands jgl's palette a buffer it left unfilled.
- `text` (`civ3/engine/files.cpp`, `text.rs`): the text reader's, the search path's and the mapped file's functions, and the
  string functions that trim the reader's lines, open files, which random states have none of. Its states are made by
  `make_args` (the thread, the stubs' heap, the call log), and then a world: the in-memory file system with the test's files,
  the C runtime's handle table and streams, all free, the search path's folders, the key indexes, a reader of the stack in a
  random state, the global reader at its relocated place, the readers' buffers with the bytes before them that trimming an
  empty line reads, and two mapped files. A script of the reader's, the search path's and the mapped file's calls notes each
  call's result, hashes of the object it worked on and of the reader's line, and the kept parts of ecx and edx; a read is
  skipped when the reader has no file, which would read through a null stream. The scripts read every text file whole through
  the global reader, then look up its keys out of order, with a few lines read after each, through both readers; edge cases,
  each a test of its own: keys in other case, as prefixes of others, with white space, duplicated, on the last line without a
  newline, after a Ctrl-Z; lines of 0x1fe bytes and longer, lone CRs, NULs and bytes from 0x80 up; names not found, in each of
  the search path's folders, with a drive, the search buffer itself; wrong key indexes; reads that fail short of the end and
  streams without a buffer; mapped files opened, not found, failing, opened again and closed twice, and made new.

A file a test's driver reads whole (a link in the build directory to the install's file, when it is large) is part of the
state on both sides.

### Test-only overrides

The test-only overrides of `tools/tester/overrides/overrides.toml`, with sources beside it, are tested the same way but built
into the tester only: small game functions that use parts of the mechanism no hand-written game function uses yet; none
is left of the exe's (the last, a COM call through a global's vtable, became the network layer's hand-written
`dplay_cancel_connect`). A function with a hand-written game override has no test-only one; the
suite refuses one in both lists. jgl.dll's are in `tools/tester/overrides/jgl/` (its globals, an import through its own import
table and the thread world of a test that calls one), whose names are no exe function's.

## Unit tests

```sh
cd tools/tester
cargo test --workspace --release --locked
```

covers the recompiler's (`crates/recomp/tests/unit.rs`; `cargo test -p civ3-recomp --release --locked` for those alone) and the
tester's own. The recompiler's check function discovery, switch-table bounds, resume points (`setjmp` returns, `__except`
blocks, catch continuations), returns past the caller (which `ret`s return far and which calls they can leave), its diagnostics
(warnings and metadata errors), the checks on flags passed between functions, and hand-written functions (what is emitted for
them, which ones it refuses, the errors in `civ3/overrides.toml` it reports, and the named globals and imports it resolves) and
the evidence check of the tables (`recomp evidence`) and reached.toml's tests of values, on small synthetic images; they need no game files. The tester's check its generators' copies of switch tables and their byte tables
of indexes, the states' bytes and draws, the checks of overrides.toml, of kinds, of relocated places, real values, answers and
invariants, the waiver tables' counts against `data/waivers.txt` and the generators' reached marks against `data/reached.toml`. The answers' tests run code on the CPU, built with GNU `as` and `ld`.

## Static checks

```sh
target/release/civ3-tester assumptions
```

lists game code that breaks the recompiler's design assumptions: functions
that return through a stack slot other than the one their caller's `call`
wrote (handled with `rc::return_far` when the function is called directly,
`crates/recomp/src/stack.rs`), functions that read flags on entry and consumers of undefined
flags (with the flag liveness of `emit::analyze_flags`, so flags read on entry by
a callee, or its callee, count), and x87 precision-control changes. The
control words `fldcw`, `fldenv` and `frstor` load are mostly computed (from
the saved one, or from the arguments of `_control87`), so each function
that loads one runs under the reference from random states with different initial
precisions; where what it loads depends on the inputs, or is not reached,
its callers run instead, up to three levels up. Sites still unresolved are
listed as not known statically (with a precision an `or` before them sets,
if any).

## Debugging a failure

The report shows the snippet, the lifted C++ and the initial state of each
failing case. `DIFFTEST_SHOW=<n>` shows up to n differing memory words of a
state (4 by default), and `DIFFTEST_DUMP=<lo>:<hi>` prints both sides' words in
that range after each state whose final states are compared. `DIFFTEST_REACHES`
(addresses) notes the states whose reference reached one. `DIFFTEST_MISSED=1` lists each
function's blocks that no state reached in the coverage section, for a coverage
exception's list. A run with
`--keep-specs` keeps each test's spec, `<build dir>/spec_<id>.bin`, its canonical
text (lines, but the bytes of the `W` lines raw after their line; it checks that
the lines say what the driver's typed test holds), and `civ3-tester replay <spec>
<build dir>/under-test.so` runs one again, where `DIFFTEST_TRACE=1` prints each
instruction the reference runs with the registers, after a line that names each
state. With `DIFFTEST_TRACE=auto`, a state that counts as a comparison or fill
failure gets a second reference run with instruction output. Each test traces
up to the replay's print limit (default four). Known differences, matching
traps and inconclusive states leave the budget available for later failures.
For specific states use hexadecimal numbers, e.g. `DIFFTEST_TRACE=6d7,6e2`.
Use `0x0` or `0x1` to select state zero or one individually. A bare `0` or
`1` retains its historical meaning of all states. Every mode runs the usual
comparisons. A handled fatal host signal or panic dumps pending records from
the traced thread. Other termination paths, including Ctrl-C, `SIGTERM`,
`SIGKILL`, and a direct `abort()`, can discard the final partial batch. Full text can exceed disk throughput even with batched writes.
To retain every instruction in a smaller file, stream stderr through
zstd while keeping the replay report in its own file:

```sh
set -o pipefail
DIFFTEST_TRACE=1 civ3-tester replay spec_0.bin ./under-test.so 3 2>&1 >report.txt | zstd -T4 --fast=1 -o trace.zst
```

`--keep-specs <regex>` keeps only the specs that hold a test the pattern
matches. A filtered run lays the tester's code out otherwise, so where the original
reads what earlier code left (a known difference's stale local, which can hold the
code's addresses) its states can go another way than the full run's: to see the
full run's, keep its specs by a pattern.
