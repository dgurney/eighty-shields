# Adding a kind or a test module

A kind is what `overrides.toml` calls an argument (`map-x`, `city`, `popup-texts`); a
module is a `Module` value that gives core its kinds and whatever else they need. The
overrides suite turns each override's arguments into states and each state into a run
of the hand-written function against its original.

## Where things are

```
civ3-gen       (crates/gen)   random, state, harness, layout, args, toml, known
gen-config     overrides.toml, kept.toml, what the suite asks of the recompiler's analyses
gen-stubs      Guest, the stub and callback tables, answers, consts, marks
gen-checks     invariants, ranges (ranges.bin), real_biq
gen-world      Ctx and Cx, world, files, formats, cities, players, paths, objects
gen-core       kinds, make_args, generate, heap, the call sequence, the registry
gen-rules, gen-maps, gen-files, gen-dedicated, gen-units, gen-cities, gen-moves,
gen-engine, gen-controls, gen-ui      module crates, one above another
gen-jgl        the worlds of jgl.dll's objects, for jgl/overrides.toml's functions
tester         the program: its `modules()` takes every module crate's
```

A new module goes in the module crate of its subject, listed in that crate's
`modules()`. Module crates depend on core; core reaches them only through the `Module`.
What core's own stubs need of a module lives lower, in `civ3_gen_stubs::marks::<module>`:
use it from there. For a call up the crate graph, move the constant or helper to the
lowest crate that needs it, or give `Ctx` a `fn` pointer that the higher crate's hook sets.

A state being made is `Cx`: `rng`, `lay` and `st` apart, so `cx.lay.place(cx.rng, n,
align)?`. Keys several crates use are `Ctx`'s fields. One only your crate reads is your
own type: `ctx.set(MyWorld { .. })`, `ctx.get::<MyWorld>()`.

## What a module gives core

```rust
pub fn module() -> Module {
    Module {
        name: "tile_rules",
        kinds: vec![KindDecl::new("rule-map", 1).guests(&[("rule_terrain_record", None)])],
        looping: Some(Loop::First(&[])),
        value: Some(value),
        ..Module::default()
    }
}
```

`crates/gen-rules/src/dates.rs` is a small whole one; `tile_rules.rs` shares its slot.

- `kinds`: each with its count of edge cases. `.guests(..)` the guests it needs,
  `.wide()` its tests take the wide layout, `.files()` it needs the stdio world,
  `.param()` it takes a parameter (`section-file:...`). `kind_guests` is for guests that
  depend on the parameter.
- `value`: `fn(&mut Cx, &Kind, Option<usize>) -> Result<Val, GenError>`, the maker of a
  kind's value. The `Option` is the edge case in an edge state, `None` in a random one.
- `looping`: how `make_args` goes through the kinds. `Loop::First(FIRST)`: the arguments
  in order, those in `FIRST` first (`&[]` for plain order). `Loop::Order(ORDER)`: kind by
  kind. `Loop::None`: a hook does it.
- `slot`: the name in `registry::SLOTS` where it runs; by default the module's `name`.
  Modules that share one loop through the arguments share a slot.
- `hooks`: `Hook { slot, when, run }`, work of a slot that is no kind's maker. `when`
  decides once per test from the function's name and the arguments' bases; `run` gets a
  `Phase`.
- `numeric`, `numeric_fn`: kinds with edge values, and their random draw.
- `copies`: `CopyRule { slot, names, bases }`, the copies of game methods that a kind's
  objects call through their vtables. The slot's place is `registry::COPY_SLOTS`.
- `dedicated`: `Dedicated { group, names, make }`, tests of their own that are no
  override's states. `make` gets `&mut Gen` (`prepare`, `guest`, `root_copy`,
  `closure_copies`, `init_of`, `slots_of`). `gen-dedicated`'s `src/dcl.rs` is one. The
  group's place is `registry::DEDICATED`.
- `stubs`: `fn() -> Contribution`, the guests the module adds, under a label such as
  `"ui.engine_lines"`. The label is a key of the tables' fixed order: `Tables::finish`
  joins each list at its label's place, so a new label needs its joins there, and it panics
  on a list it doesn't join. A guest carries its own `.returns(..)`. Whether a function is
  stubbed or copied decides every test's closure: an entry is stubbed in `gen-stubs`'
  tables (`Tables::stub`, `stubs_list`), with its reason (`why.rs`), never by a module.
- `init`: what `generate()` does first for the module, given the game's directory and a
  directory for its data.

## What keeps states reproducible

A test's states come from its own stream, so each draw's place decides every later draw
of the test, whether or not its value is used. A change of order changes the states, and
with them the default run's recorded known-difference counts and the coverage.

- **`registry::SLOTS` is the order of a state's work.** `make_args` runs each slot's makers
  and hooks at its `slot!` between core's own statements, whichever order crates register
  in. A new slot goes in both, where its work has what it needs; one that draws only for
  the new kinds leaves other tests' states as they were.
- **Draw only what the state uses.** Choose first and draw what the choice needs:
  `match rng.randrange_to(2) { 0 => 0, _ => rng.randint(1, 9) }`. A value that is overwritten
  or never read costs a place in the stream and misleads the reader.
- **No order from hash maps.** Don't iterate a `HashMap` or `HashSet` where the order can
  reach a draw, a write, a test or a label: use `util::OrdMap`, a `Vec`, or sort first.
  Writes' order matters as the later one wins.
- **Floats are the same operations in the same order:** no `mul_add`, no reassociation.
- **Failure.** Everything that places returns `Result<_, GenError>`. `GenError::NoRoom`
  flows up through `?`, and the state is made again from the numbers drawn after it.
  `GenError::Invalid` stops the run, naming the test and state. A panic ends the whole
  run with its message and status 101 (`civ3_golden::panics`), so nothing recoverable
  may panic.
- **Tests are made sequentially,** as assembler-local labels (`templates::label`) count up
  globally. A stub's labels are local (`1f`).

## Checking it

States must be ones the game can make: `tools/tester/README.md`, "Reachable states" and
"Real values". Every run checks the fill, the coverage floor and real games' values, and
fails on a finding that `crates/tester/src/coverage_table.rs`, `data/limits.toml` or a
`tools/tester/data/reached.toml` doesn't allow. Each such allowance rests on the game's code and call
sites, and is as narrow as that evidence allows (`AGENTS.md`, "What tests must hold to").

A tester run takes the machine's lock and every CPU, so run the groups you touch:

```sh
cd tools/tester
cargo build --release -p civ3-tester
CIV3_DIR=$PWD/../../game_gog CIV3R_OVERLAY=<scratch> target/release/civ3-tester --suites overrides \
    --filter '^override (date_set_turn|history_years)$'
```

A new kind's tests should compare states, not traps (the README, "What counts as
compared"). A new world's objects join the invariants through `invariants::register`; a
value outside the record that the game does reach is marked with
`st.mark_reached(Where::Address(a), Placed("<name>"), 4)`, with the mark `placed:<name>`
of `tools/tester/data/reached.toml` that gives its evidence; a value of an input that
callers pass gets a mark of the input there, with a test of its values. Before pushing, the whole
suite and `civ3-tester selfcheck` run from a frozen copy (`AGENTS.md`, "Checkpoints").
