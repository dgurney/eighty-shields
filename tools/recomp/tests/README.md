# Recompiler differential tests

Runs x86 code through the real recompiler (`cfg.Program.build_function`,
`lift.FunctionLifter`, `emit.analyze_flags`), compiles the generated C++
with the game's code-generation flags, and compares every result against
[Unicorn](https://www.unicorn-engine.org/) running the original bytes from
the same initial state: registers, flags (observed through `setcc`, `jcc`,
`adc`/`sbb`/`rcr` and `pushfd`, in the same block and in a successor block),
memory, and the x87 stack, TOP, control word and the condition codes each
instruction defines. Register-only x87 instructions also run on the host CPU,
which is the reference where QEMU's x87 emulation is inexact.

## Running

```sh
cd tools
uv sync --frozen --extra test                       # once; Unicorn provides libunicorn and its headers
.venv/bin/python -m recomp.tests                     # all suites, about 2 minutes on 8 cores
```

Needs `g++`, and binutils with 32-bit x86 support (`as --32`, `ld -m elf_i386`,
`objcopy`). The game is read from `CIV3_DIR` (or `--game`, default `game/`).
Everything is built in `build/difftest/`; the detailed report is
`build/difftest/report.txt`. The exit status is 1 if any test fails in a way
not listed as a known difference (`report.py`, `KNOWN`), or compares no state.

## What counts as compared

Each state ends one of three ways, counted separately in the summary:

- compared: both sides finished and their final states were compared (or
  their statuses differed, which fails the state);
- trapped: both sides trapped the same way (#DE, a fault), so only the kind
  of trap was compared;
- inconclusive: nothing was compared: Unicorn hit its instruction limit, or
  a whole function returned through a slot that did not hold its return
  address, ran out of demand pages (below) on a load, or over/underflowed
  the x87 stack.

A test whose states were all trapped or inconclusive fails ("compared no
state"), unless it expects every state to trap (`Test.traps`, the `#DE`
cases), where trapped states count as compared.

Memory outside the fixed regions (data, relocated globals, scratch slots,
stack, code) is mapped on demand: the first access to such a page maps it on
that side, filled from the state's seed and the page address, so wild
pointers read the same values on both sides instead of faulting, and every
page either side touched is compared. Page 0 is also mapped after 4 GiB on
the lifted side, which does not wrap addresses. Each side gets up to 256 such
pages per state; after that, accesses fault. Writes to the code still fault.

Function tests run 24 states and up to 72 reserve states while none has been
compared, and in about one state in four fill memory with small values, so
that loops over counts and lists read from memory end. Functions the wrapper
cannot call (code that pops its return address, loads `esp` from memory or
returns through another stack slot, mostly case labels and epilogues found by
the code-pointer scan), and a few whose loops no random state ends
(`gen_funcs.NEEDS_RELATED_INPUTS`), are only tested as callees; the summary
counts them.

```sh
.venv/bin/python -m recomp.tests.selfcheck
```

checks this bookkeeping on tests with known outcomes.

Useful options: `--suites forms,edge,sweep,x87,blocks,funcs`, `--states N` (random
initial states per test, default 48), `--seed N`, `--blocks N`, `--funcs N`,
`--instances N`, `--filter REGEX` (on test group or description), `-j N`
(compile and run jobs, default 8).

## Suites

- `forms` (`gen_forms.py`): every distinct instruction form in the code the
  recompiler discovers in `Civ3Conquests.exe` and `jgl.dll` (iced `Code`,
  operand classes, addressing shape, prefixes), using up to six of the game's
  own encodings per form. Memory operands are pointed into a scratch area,
  absolute ones relocated into it. Shift/rotate counts in CL run in count
  classes (0, 1, below/at/above the operand width, 32 and up).
- `edge` (`gen_edge.py`): hand-written edge cases (counts, multiply/divide
  overflow and #DE, bit tests with far offsets, string instructions with
  `rep` and DF=1, atomics, high-byte registers, lazy flags whose operands
  change before use, calls, `ret n`, loops, switch tables, flags returned by
  or passed into callees).
- `sweep` (`gen_sweep.py`): every integer instruction the lifter translates
  in every operand size and kind, including encodings the game never uses,
  with register operands that repeat or share a register (`xadd eax, eax`,
  `add ah, al`).
- `x87` (`gen_x87.py`): every load/store format, arithmetic in all operand
  forms, compares feeding `fnstsw`/`sahf`/`test ah`, `fist`/`frndint` in all
  rounding modes, constants, transcendentals, control/environment
  instructions, compiled-code sequences (`_ftol`, the CRT's `exp()` core).
- `blocks` (`gen_blocks.py`): straight-line runs of real game basic blocks.
- `funcs` (`gen_funcs.py`): whole game functions (with every function they
  call) that need no imports, switch tables or indirect calls, run with their
  real control flow.

## Static checks

```sh
.venv/bin/python -m recomp.tests.assumptions
```

lists game code that breaks the recompiler's design assumptions: functions
that return through a stack slot other than the one their caller's `call`
wrote, functions that read flags on entry, consumers of undefined flags, and
x87 precision-control changes.

## Debugging a failure

The report shows the snippet, the lifted C++ and the initial state of each
failing case. `DIFFTEST_TRACE=1 build/difftest/difftest <spec>` traces
Unicorn; a spec file with one test can be cut from `build/difftest/spec_*.txt`
(the `L` line plus the test's `T` ... `E` lines).
