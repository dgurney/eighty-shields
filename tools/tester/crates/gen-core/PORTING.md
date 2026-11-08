# Porting a module of the overrides suite

Read `crates/gen/PORTING.md` first: it is the rule book for turning Python into
Rust that draws the same numbers. This file says where a module of the overrides
suite goes and how to prove it. `crates/gen-rules` (`dates.py`, `tile_rules.py`) is
a worked example, proven; read it next to the Python.

## Where things are

```
civ3-gen          foundation: pyrandom, state, harness, layout, args, toml, cli, known
gen-config        overrides.toml, kept.toml, register and frame analyses
gen-stubs         Guest, the stub and callback tables, answers, consts, marks
gen-checks        invariants, ranges (ranges.bin), real_biq
gen-world         Ctx and Cx, world, files, formats, cities, players, paths, objects
gen-core          kinds, make_args, generate, heap, the call sequence, the registry
gen-rules, gen-maps, gen-files, gen-dedicated, gen-units, gen-cities, gen-moves,
gen-engine, gen-controls, gen-ui      module crates, one above another
gen-all           the program: `civ3-gen-all`, with every module crate's `modules()`
```

Each module crate is already in the workspace and in `gen-all`: only its `src/` is
yours. Its `lib.rs` says which Python modules go there, and its `modules()` returns
what you port. You touch no other crate; a small additive change to `gen-core` or
`civ3-gen` is fine where one is really missing, but say so in your report.

Python's modules import `gen_overrides` for constants and it imports them for kinds.
Here it goes one way: a module crate depends on core, and core reaches it through
the `Module` it hands over.

- A Python constant of gen_overrides' (`RESULT`, `TEXT_LINES`, `LOG_HASH`) is in
  `civ3_gen_stubs::consts`; `Guest`, `g`, `RESULT`, `alloc` in `guest` and `helpers`.
- A constant of your module that core's stubs need (`tile_rules.RECORD`,
  `unit_move.TRANSPORT`) was moved down: `civ3_gen_stubs::marks::<module>`. Use it from
  there; don't define it again.
- A Python import that goes up the crate graph (`from . import city_turn` inside a
  function of unit_queries) is nearly always a constant or a small helper: move that to
  the lowest crate that needs it. For a real call upward, give `Ctx` a `fn` pointer that
  the higher crate's hook sets.
- Python's `ctx` is `Cx::ctx`. The keys several crates use are `Ctx`'s fields; add a field
  there for a new one. A key only your crate reads is your own type:
  `ctx.set(MyWorld { .. })`, `ctx.get::<MyWorld>()`, and `"key" in ctx` is
  `ctx.get::<T>().is_some()`.
- `ctx["record"]` is `ranges::record()`. `ranges.reached(st, a, why)` is
  `st.mark_reached(Where::Address(a), why, 4)`; `invariants.register` is
  `invariants::register`.
- `rng`, `lay` and `st` are apart: `cx.lay.place(cx.rng, n, align)?`. Everything that can
  place returns `Result<_, GenError>`; NoRoom flows up through `?`.

## What a module gives core

```rust
pub fn module() -> Module {
    Module {
        name: "tile_rules",                  // the Python module's name
        kinds: vec![KindDecl::new("rule-map", 1).guests(&[("rule_terrain_record", None)])],
        looping: Some(Loop::First(&[])),
        value: Some(value),
        ..Module::default()
    }
}
```

- `kinds`: its `KINDS`, each with its edge count. `.guests(..)` is `GUESTS.get(base, ())`,
  `.wide()` is its entry in `gen_overrides.WIDE_KINDS` (lines 643-710: read which of yours
  are there), `.files()` that it needs the stdio world (the module's `WORLD`,
  `rules.STREAM_KINDS`; generate()'s `process`, line 8429), `.param()` that it takes a
  parameter (`biq.check`'s, `sections`').
- `kind_guests`: where a kind's guests depend on its parameter (`biq.guests(text)`, with
  `biq.check(text)`'s refusals): `fn(&str) -> Vec<(&'static str, Option<i64>)>`, over the
  declarations' `guests`.
- `value`: its `value()`: `fn(&mut Cx, &Kind, Option<usize>) -> Result<Val, GenError>`. The
  `Option` is `picks[j]`, the edge case; `k.base` the base and `k.text` the kind with its
  parameter. `{g: guests[g].entry for g, _ in k.guests}` is `cx.guests[g].entry()`.
- `looping`: how `make_args` goes through its kinds. `Loop::First(FIRST)` for
  `sorted(enumerate(args), key=base not in FIRST)`, with `&[]` for plain `enumerate(args)`;
  `Loop::Order(ORDER)` for `for base in ORDER: for j, k in enumerate(args)`.
- `slot`: where in `make_args` it runs: see below. By default the slot named as the module.
- `hooks`: a statement of `make_args` that is no kind's maker, as a `Hook { slot, when, run }`:
  `path_search.finish`, `unit_commands.make_world`, `ui.map_cities`. `when` decides once per
  test from (function's name, args' bases). `run` gets a `Phase`: `cx`, `args`, `vals`,
  `picks`, `index`, `edge`, `name`.
- `numeric`, `numeric_fn`: its `NUMERIC` (`rules.NUMERIC`) and random draw.
- `copies`: its `COPIED` and `COPYING`, the `*_methods` of generate() (lines 8318-8349), as
  `CopyRule { slot, names, bases }`. The slot's order among the others is `COPY_SLOTS`.
- `dedicated`: a dedicated test's builder (`dcl_tests`...): `Dedicated { group, names, make }`.
  `make` gets `&mut Gen`: `gen.prepare(roots, name, globals, own)` is Python's `prepare`, with
  `gen.copies`, `gen.guest`, `gen.root_copy`, `gen.closure_copies`, `gen.init_of`,
  `gen.slots_of`, `gen.hand_written`, `gen.keeps`. `crates/gen-core/src/heap.rs` is one, and
  `sequence.rs` shows the variant form (`Test.clone()`, `variant_of` as an index into the
  list it returns).
- `stubs`: `fn() -> Contribution`, the guests your module adds:
  - `Contribution { module: "ui.engine_lines", game_stubs, callbacks, import_stubs,
    test_import_stubs }`, by the Python module's dotted name. `stubs()`, `callbacks()` and
    `list_callbacks()`, `imports()`, `loader_imports()` go there.
  - You choose no order: `Tables::finish` replays Python's statements and takes each list at
    its Python line. It panics on a list Python doesn't join for that module.
  - The answers are applied before the joins, so your `Guest` carries its own `.returns(..)`
    where Python's has it. `generic_check` runs after them all: don't apply it.
  - `STUBS`' addresses are complete in `gen_stubs::owners` already, also yours: whether a
    function is stubbed or copied decides every test's closure. `STUB_ENTRIES` need no porting.
  - If your Python's guests were moved to `marks` (`text.import_stub_bodies`,
    `file_dialog.stub`) use them from there.
- `reached_args`: `REACHED_ARGS` entries your Python module owns
  (`ui.engine_controls.REACHED_ARGS`). The others are in `gen-core/src/reached.rs`.
- `init`: what `generate()` does first for your module (`bombard.keep_zeros`,
  `front_end.pedia_text`, `script_text`).

`gen_overrides.TESTER_SLOTS` (the report's names for a state's slots) isn't ported yet: it
goes with the report.

## How Python's order is kept

Three things decide the bytes, and core owns each of them:

- **The draws within a state: `SLOTS`.** `registry::SLOTS` is `make_args`' order of
  statements. `make_args` runs each slot's makers and hooks at its place between core's own
  statements, so what your module draws comes where Python's does whichever order the crates
  register in. Your slot is your Python's statement in `make_args` (gen_overrides.py lines
  6188-6480). Where one Python loop goes through two modules, one `for j` with an `if` each
  (`tile_rules` and `dates`, `ini_file` and `file_dialog`), give them the same `slot`: core
  then goes through the arguments once and calls whichever owns each.
- **The tests: `generate()`.** Overrides in entry order, then the sequence, then `DEDICATED`
  (dcl, heap, flc, text, pcx): core calls your builder at its place.
- **Each test's stubs and callbacks.** Sorted, as Python's are; `Tables` keeps dict order where
  a later statement replaces an entry.

Label counters: `T.label` isn't used by this suite's snippets. A stub's labels are local
(`1f`), copies' come from addresses, so a module's order of registration reaches no label.

A kind named nowhere is `owners.rs`' job: `parse_kind` says `Waits(module)` for a kind of
`KIND_OWNERS` no registered module has. Registration takes precedence, so you need not remove
your module's entries, though a last sweep may delete the file.

## A worked module: dates and tile_rules

`crates/gen-rules/src/dates.rs` against `recomp/tests/dates.py`:

- `KINDS` becomes `kinds: vec![KindDecl::new("date", 12), ...]`, `FIRST = ()` is
  `Loop::First(&[])`, and since gen_overrides' loop handles `tile_rules` and `dates` in one `for
  j`, both have `slot: Some("tile_rules")`. That slot is SLOTS' place of that loop.
- `value()` keeps Python's shape. `Sparse.pack_into("<iiii", at, ...)` is `put_u32`s, drawn first
  in their order. Where Python builds a list and then picks (`rng.choice((-4000, -4000,
  rng.randrange(..), rng.randrange(..)))`), the inner draws are pulled out above it, with a
  comment.
- A tuple's items are drawn before any is used (`timescale`'s last loop): drawn first, then
  written. PORTING.md's "What changes the draws" lists more of those.
- `tile_rules.names()` is what Python recomputes per state from the install's file: once, in a
  `OnceLock`. A dict literal's draws (`terrains`' `values`) are locals in the literal's order,
  so that the writes that follow are a plain table of offsets.
- `RECORD` is core's already (`marks::tile_rules`): core's stub `rule_terrain_record` uses it.

## Proving a module

From `tools/tester/`, with a commit of your work (it proves HEAD, from a frozen copy):

```sh
./prove.sh <scratch dir> <repo>/tools/.venv/bin/python <game dir>            # all that can be made
./prove.sh <scratch dir> <python> <game> <filter file>                       # your tests only
./prove.sh <scratch dir> <python> <game> --seed 7                            # another run
```

It builds `civ3-gen-all`, asks `plan` what can be made, runs the Python oracle and the Rust with
one filter, and compares `digest.bin`, `snippets.s`, `code.bin` and `lifted.bin`. The filter is
needed on both sides: a filtered run lays code out otherwise than a full one. `plan` writes
`<scratch>/filter.txt`, the filter of everything that can be made, and `filter.txt.waits`, each
function that can't with the modules it waits on; a filter of your own is a file holding a
regex such as `^override (date_set_turn|history_years)$`.

While working, compare one test's states without the tester's lock:

```sh
civ3-gen-all --programs <dump> --digest <dir> --suites overrides --filter '^override foo$' --dump-state TID:K
DIFFTEST_ORACLE_STATE=TID:K ...     # on the Python side (crates/gen/PORTING.md, "Running the oracle")
civ3-gen-all diff-state <python file> <rust file>
```

Function-level comparisons catch most errors faster than a whole test: a short Python
script under your scratch dir that calls your module's maker on fixed seeds and prints each
state's wire bytes, and an example in your crate that prints the same (`crates/gen-world/examples/compare.rs`,
`crates/gen-checks/examples/replay_checks.rs`). They need no lock.

Done means, for your tests: `compare` says 0 tests differ and the `cmp`s are silent, at the default
arguments and one other `--seed`; `plan` no longer lists your module; no warnings; the count of tests
proven in your report. What Python's states may reach but no run of the oracle does is ported from
reading, and said so.

Filtered runs prove only what they hold: a function's head hash in a full run depends on all the
others' code. That is proven once every module exists, with no filter.

## Module groups, in dependency order

Python lines; each group is one agent's. Groups on one line can run at the same time.

| Order | Crate | Modules | Lines | Tests waiting first on it |
| --- | --- | --- | --- | --- |
| 1 | gen-rules | rules, biq, sections | 1658 | 242 |
| 1 | gen-maps | map_generation, map_placement, map_terrain, map_rivers | 1289 | 82 |
| 1 | gen-dedicated | dcl, text, flc, pcx | 3102 | 3904 (flc 3154, dcl 352, text 288, pcx 110) and 14 by pcx's stubs |
| 2 | gen-files | saves, autosaves, scenario_list, hall_of_fame, file_dialog, ini_file, startup, replay | 1735 | 92 |
| 2 | gen-engine | drawing, engine_windows and window parts, control parts, fonts, audio, menus, movies, surface text... | 7081 | 120 by their stubs alone, and most of ui's |
| 3 | gen-units | player_queries, unit_queries, city_queries, path_search, unit_commands | 3086 | 168 |
| 3 | gen-controls | check box, choice draw, drop list, edit field, list box, picker, text fields | 2415 | part of ui's |
| 4 | gen-cities | city_turn, territory, city_sites | 3605 | 468 |
| 5 | gen-moves | unit_move, bombard, map_scenario, scenario_file | 4682 | 440 |
| 6 | gen-ui | ui, advisors, city_screen, diplomacy_screen, front_end, map_view, file_browser | 3623 | 2128 |

gen-engine at 7081 lines is two agents' work (windows and their parts; drawing, fonts, audio, surface
text and movies), in one crate, working in separate files. city_turn alone is 3130 lines. ui's 2100
tests are mostly the engine's functions, whose kinds its `KINDS` list: gen-ui's `ui.py` should come as
soon as engine and controls have what it asks of them, as it unlocks the most.
