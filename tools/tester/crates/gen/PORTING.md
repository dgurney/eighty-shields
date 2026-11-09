# Porting a Python generator to Rust

The overrides suite's modules: this file, then `crates/gen-core/PORTING.md`.

A port is done when it makes the same tests and states, byte for byte, as the
Python: the `T` line, snippet and head hash of each test and the hash of each
state's wire bytes. Read `src/gen_edge.rs` next to `tools/recomp/tests/gen_edge.py`
for the style; `gen_funcs.rs` for what uses game code.

## Python to Rust

| Python | Rust |
| --- | --- |
| int | `i64` (`i128` past 63 bits); `& ~ >> <<` then act as on Python's infinite two's complement. Masks stay in: `v & M32`. |
| `//`, `%` with a negative left side | `div_euclid`, `rem_euclid` (positive right side). They differ from `/` and `%`. |
| `st.regs[r]`, `st.eflags` | `i64`, as in Python; a negative one keeps its 64 bits on the wire. |
| `rng.getrandbits(k)` | `getrandbits` (k up to 63, `i64`), `getrandbits_u64`, `getrandbits_u128`. |
| `rng.randrange(a)`, `(a, b)`, `(a, b, s)` | `randrange_to`, `randrange`, `randrange_step`. A stop of `1 << 63` doesn't fit: `randbelow`. |
| `rng.choice(tuple)` | `rng.choice(&[...])`, for `Copy` items; `choice_ref` else. |
| `rng.sample(xs, k)`, `choices`, weights | `sample` or `sample_indices`, `choices`, `choices_weighted`. |
| `st.write(a, bytes)` | `write`; `write_le(a, v, n)` for `v.to_bytes(n, "little")`; `write32`. |
| `struct.pack`, `pack_into`, `unpack_from` | `pack::pack`, `pack_into`, `unpack1`, `State::write_packed`, with the same format strings. |
| small packed bytes | `values::Le`, not a `Vec`. Fill big ones in place: `st.reserve(a, n)`. |
| large immutable bytes | `st.write_shared(a, Arc<[u8]>)`, not a copy per state. |
| `Sparse` | `state::Sparse`: `put`, `put_le`, `pack_into`, `get` (panics on an unset byte, as Python's KeyError ends the run). |
| dict | `util::OrdMap` where its order reaches anything; insertion keeps the first's place, as a dict does. |
| set | Only if its order reaches nothing. See below. |
| a closure over a `state` | `con(move \|rng, st\| ...)`; `Arc<dyn Fn>` with `?` where it can fail (`Con`). |
| `Snippet` object | `Snippet` until it is complete, then `.share()` to a `Snip` (`Arc`). Identity is the `Arc`'s. |
| `s.entry` in a state | `s.entry()`, set by assembly, so a closure holds the `Snip`. |
| `T.label`, stub counters | Module-level atomics, in the same order of calls. Make tests sequentially. |
| `f"{v:x}"` of what may be negative | `state::signed_hex` (`-10`, not two's complement). |
| `repr(float)` | `util::float_repr`. |
| `math.ldexp` | `util::ldexp`. |
| `re` | `regex::Regex` (`search`). It is Python's subset the patterns use; add to it when a pattern needs more. |

## What changes the draws

Each of these has already bitten. A port with one differs in the first state it reaches.

- **Evaluation order is Python's, left to right.** Arguments, tuples and operands
  are all drawn before the call: `rng.choice((0, rng.randint(1, 9)))` draws the
  randint, then the choice. Rust evaluates a slice literal in order too, but
  pull the inner draw out so that it reads so.
- **An assignment's right side comes before its subscript**:
  `regs[(top + rng.randrange(n)) & 7] = nan_bits(rng)` draws the NaN first.
- **`and`/`or` short-circuit, and `x or y` tests truth**: `rand_double(rng) or 1.0`
  replaces `-0.0` too, not NaN.
- **`randrange(n)` rejects by `n.bit_length()` bits**: 8 takes 4 bits and half
  are thrown away, `randrange(1)` still draws. `randint(lo, hi)` of 2^64 values
  takes 65 bits, 2 words. Never reduce a range by hand.
- **Late binding.** A Python closure sees a variable's last value unless a
  default argument binds it. A `MemOp` a closure holds is read when the state is
  made: an `esp_delta` set after the closure's creation counts, so in Rust set
  it first.
- **Shared objects.** Tests share a `StateGen`, and `tests[-1].gen.x87 = ...`
  changes all that share it. Pass the value in where the generator is made.
- **`dict.update` and dict order** decide write order: `globals_init` writes in
  first-insertion order with the last value.
- **Set order.** A set of strs has no fixed order, so Python can't depend on it.
  One of small ints does, by value: below the table size it iterates ascending
  (`gen_blocks`' `index_regs`). A `sorted()` or a `min()` makes it irrelevant; a
  plain `for` over a set of larger ints, whose order depends on hashes and
  history, must be read closely and reproduced or shown not to matter.
- **`x in list` and `list.index(x)`** use `==`: iced's `Instruction` equality
  ignores the address, so `insns.index(i)` can find an earlier equal one.
- **`is`** means position in a list: keep indices (`gen_blocks`' `seg`).
- **`img.read` out of range** is a Python slice: `Image::read` does the same,
  negative offsets too.
- **Floats** are the same operations, in the same order; no `mul_add`, no
  reassociation. `(float)x` of a NaN is `as f32`.

## Exceptions

- `NoRoom`: `Err(GenError::NoRoom(..))`; `StateGen::make` makes the state again
  from the numbers drawn after it, as Python's retries do. Use `?` through a
  closure's helpers; a `Con` from `con()` can't fail, so one that can is built
  as `Arc::new(move |rng, st| { ...; Ok(()) })`.
- `InvalidState`, `ValueError`, `OverflowError`: Python's run ends naming the test
  and state. `Err(GenError::Invalid(..))` panics the same way in `States::next`.
- `struct.error` and other crashes in a state maker never fire in a run that
  finishes, so they need no port; a value they would refuse would be a bug in
  your port, which the hash finds.
- A `KeyError` caught as control flow (`maybe_written32`) is an `Option`.
- The release profile aborts on panic: there's no `catch_unwind`. All recoverable
  flow is `Result`.

## Running the oracle

The Python side, from a frozen copy (`git archive HEAD tools | tar -x -C <dir>`),
with `<venv>` the interpreter of `tools/.venv`. It takes the heavy lock itself.

```sh
cd <dir>/tools
CIV3_DIR=<game> CIV3R_OVERLAY=<scratch>/overlay XDG_CACHE_HOME=<scratch>/cache DIFFTEST_PYTHON=1 \
  DIFFTEST_ORACLE=<out>/py DIFFTEST_ORACLE_LIFT=1 \
  <venv> -m recomp.tests --suites <suites> --build-dir <out>/py/build [--filter REGEX]
```

`DIFFTEST_PYTHON=1` needs no Cython build; without it the compiled modules make
the same bytes. The Rust side, with the same arguments:

```sh
<venv> -m recomp dump-programs <game> <out>/programs.bin     # from tools/
export CARGO_TARGET_DIR=<yours>
cargo build --offline --release -p civ3-gen                  # from tools/tester/
civ3-gen --programs <out>/programs.bin --digest <out>/rs --data <out>/py/build --suites <suites> \
  [--filter REGEX] [--lift --python <venv> --tools <dir>/tools]            # from <dir>/tools
civ3-gen compare <out>/py/digest.bin <out>/rs/digest.bin
cmp <out>/py/digest.bin <out>/rs/digest.bin
cmp <out>/py/build/snippets.s <out>/rs/build/snippets.s
cmp <out>/py/build/code.bin <out>/rs/build/code.bin
cmp <out>/py/lifted.bin <out>/rs/lifted.bin                  # with the lift options
```

Both from Python's directory and with its data directory, as the overrides suite's states
name their files under that one, and text.py's tests take their names and seeds from paths
relative to the current one. `--game <game> --python <venv> --tools <dir>/tools` in place of
`--programs` runs the dump itself. `--make-only` makes all the states and does nothing with them, to
measure that. `civ3-gen` takes no lock: a run is seconds long.
`compare` names the first test and state that differ and what to run next:
`DIFFTEST_ORACLE_STATE=<tid>:<k>` on the Python side, `--dump-state <tid>:<k>` on
this one, then `civ3-gen diff-state <python> <rust>`, which shows the first record
that differs. A `--filter` makes all the suite's tests and then filters, as
Python's does, so one group's proof needs no other's to be right, but for the
global draws and labels that come before it. Port in the order the suite makes them.

What the suites read of the recompiler is `recomp/testlift.py`'s dump, read by
`program.rs`, and decoded there. A port that needs more of a `Program` or an `Image`
(`relocs`, `exports`, a function's name) adds it to both.

## Definition of done

- `civ3-gen compare` says 0 tests differ, and all the `cmp`s above are silent,
  for the whole of your module's suite with no `--filter`, at the default
  arguments. Say the exact test and state counts in your report.
- At least one other run with other arguments (`--seed`, `--states`) also matches:
  a port that hardcodes what the default run happens to draw fails it.
- `cargo build -p civ3-gen` has no warnings, and the unit tests pass.
- What the Python's states may reach but no run of the oracle does is ported from
  reading it, and said to be unproved in your report.

## How the driver takes states

`Test::states(seed, nstates)` gives a `States`; `next()` returns the next `&mut
State`, reusing its buffers, in whatever thread calls it. `States::in_reserve` tells
a reserve state apart, so the driver stops asking once a state has been compared.
A test owns its stream (`Test::state_rng`), so run tests in parallel freely, and
`Snip::entry` is readable once `build::assemble` has run. `State::encode` is the
wire format, for the oracle only. The driver reads `regs`, `eflags`, `x87`, `files`,
`zeros` and `writes()` directly; only `regs`' low 32 bits and `seed` matter to it. A
file's `bytes`, where the generator holds them, take the place of reading its `path`, which
is then a name only, for the wire: nothing is written there.

`Test::head` gives the spec's lines for a test. The overrides suite adds its `Z`
line (`Build.masked_readers`) and `build::link_variants`' work: `recomp/tests/oracle.py`
hashes both already.
