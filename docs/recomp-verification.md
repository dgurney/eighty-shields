# Recompiler verification

The recompiler (`tools/recomp`) must reproduce every instruction exactly:
results, flags (lazy and fused paths), memory effects and x87 behaviour.
`tools/recomp/tests` checks this differentially: x86 code goes through the
real lifter, the generated C++ is compiled with the game's flags, and the
result is compared with Unicorn running the original bytes from the same
random initial state. Register-only x87 instructions also run on the host
CPU (an AMD Zen 5, in 64-bit mode, where these encodings behave the same),
which is the reference where QEMU's x87 emulation is inexact. See
`tools/recomp/tests/README.md` for how to run it; `python -m recomp.tests`
runs everything in about two minutes on eight cores.

## What is compared

- All eight registers, all scratch memory (data, relocated globals, stack,
  TEB area), every byte the snippet scaffolding writes, and every other page
  either side touched: memory outside these regions is mapped on demand,
  filled from the state's seed and the page address, so wild pointers read
  the same values on both sides instead of faulting.
- Flags, through several consumers, because the lifter evaluates them in
  several ways: `setcc` on all 16 conditions right after the code (lazy
  expressions, compare fusion in `setcc`), `pushfd` (full materialisation),
  `jcc` on each condition directly after the code (fused compare-and-branch),
  `adc`/`sbb`/`rcr` (CF consumers), and `setcc` + `pushfd` in a successor
  block (flags live across blocks, liveness). Flags an instruction leaves
  undefined are masked per instruction and, for shifts and rotates, per count
  class; AF is never compared (not modelled). After `pushfd` every other
  EFLAGS bit is compared: Unicorn runs the code in user mode with Windows'
  segment selectors, so `popfd` changes NT, AC and ID but neither IF nor
  IOPL, as for the game.
- x87: TOP, the stack registers Unicorn reports non-empty (exactly, as 80-bit
  values), the control word, and the status-word condition codes the
  instruction defines (C0-C3 after compares, `fxam` and `fprem`; C2 after
  `fsin`/`fcos`/`fptan`/`fsincos`). C1 is compared only against the host
  CPU, because QEMU leaves it unchanged where the x87 clears it. Unicorn
  runs with precision control 53 bits (control word 0x027F, Windows'
  default).
- Status: both sides finish, or both trap the same way (#DE, faults). A
  state where both trap only compares the kind of trap; one where a whole
  function runs into Unicorn's limit (2 million translation blocks),
  returns through a slot that did not hold its return address or runs out
  of demand pages on a load (which the compiled code may have dropped),
  compares nothing. Every state is time-limited on both sides: lifted code
  that runs for 2 s of CPU time fails the state, and so does a snippet
  (anything but a whole function) that runs into Unicorn's limit.
  These are counted separately, and a test that compares no state fails
  unless it expects a trap (`tools/recomp/tests/README.md`).
- Lifter warnings: the diagnostics the game build writes to
  `*_warnings.txt`, for the test code. Flags read after a `div` (undefined,
  and masked) and lift errors whose trap the test's known difference allows
  are expected; any other warning fails the run.
- Known differences (`tools/recomp/tests/known.py`): where the double model
  or the lifter differs by design, the test's entry allows exactly that
  difference and the driver checks it in every state: one x87 register
  within a tolerance (the reference rounded to the nearest double for
  `fild m64` above 2^53 and the constants; 1 or 2 ulps for directed
  rounding, precision control 64 and `fpatan`/`fyl2x`/`fyl2xp1`; 1 ulp plus
  `|x| * 2^-64` for `fsin`/`fcos`/`fptan`/`fsincos`, whose argument
  reduction uses the x87's own pi; 1 ulp plus 1 ulp of 1.0 for `f2xm1`;
  the reference converted to a double for results outside the double
  exponent range), a float in memory within 1 ulp (`fst m32` under
  directed rounding), a float or double stored in the subnormal range one
  step from the reference (rounded twice on the x87; game blocks), the
  `fprem` quotient bits (for partial remainders also C2 and ST(0)), or a
  trap on one side (`shld r16`). TOP, the control word, the other status-word bits, the
  other registers, `fptan`'s 1.0 and all other memory stay exact, and each
  test is classified on its own: a state that differs otherwise fails it. The number of states with each
  known difference in the default run is recorded, and a run where it
  grows (or drops to none) fails.

## Coverage

| Suite | What | Tests | States compared | Not compared |
|---|---|---|---|---|
| forms | every instruction form in the discovered code of both binaries, up to 6 of the game's encodings each | 19,669 | 681,265 | 143 |
| edge | hand-written edge cases | 16,512 | 619,431 | 153 |
| sweep | every lifted integer instruction, all sizes and operand kinds, repeated/overlapping registers | 9,998 | 417,670 | 794 |
| x87 | every x87 format, operand form, rounding mode; compare idioms; transcendentals; environment | 2,593 | 75,404 | 0 |
| blocks | real game basic blocks (4,000 sampled per default run) | 5,423 | 173,516 | 20 |
| funcs | whole game functions with their callees and tail-jump targets (1,916 of the 1,977 that qualify; 2 of the other 61 run as callees, 59 are not tested) | 1,916 | 44,525 | 1,471 |
| total | default run (`python -m recomp.tests`, seed 1, 48 states per test, fewer for branch variants) | 56,111 | 2,011,811 | 2,581 |

"Not compared" counts states that trapped the same way on both sides
(2,091, such as the #DE cases) or were inconclusive (490, all in funcs).
Every test compares at least one state. Of the compared states, 8,383
differ within a known difference's bound (`known.py`): 6,624 are the
untranslated `shld`/`shrd r16` in the sweep, 1,715 x87 values held as
doubles in the x87 and forms suites, and 44 in five game functions (the
Cyrix check, two parts of jgl's CRT `exp()` and the FDIV workaround, see
below).

The table is for the Steam release. On GOG's binaries
(`python -m recomp.tests --game ../game_gog`) the default run has 56,205
tests and compares 2,017,840 states, 8,338 of them within known differences
(47 in the GOG counterparts of the same five functions), and every test
passes; the release's own code adds `movdqu` to the forms (`docs/re/gog.md`).

The sweep draws its random registers from the same random stream as the
forms, so its test count moves slightly when the set of forms changes.

Before demand-mapped memory, wild pointers faulted on both sides and such
states counted as passes: in funcs 415 of 1,751 tests compared no state
(24,076 of 42,024 states), in blocks 211 of 5,384 (27,110 of 172,288). A bug
planted in the runtime's 32-bit loads below 0x10000000 passed that tester
and fails 1,397 groups of the edge, blocks and funcs suites in this one.

Before the known differences were bounded, the list matched whole groups
by name, and bugs planted in `fild m64` sign handling (read as unsigned),
the constants (`fldl2e`/`fldl2t` swapped), `fxam` (infinity classified as
NaN), the `fsin`/`fcos` range check, `fptan` (no 1.0 pushed), `fsincos`
(sin and cos swapped) and entry-flag publishing at tail and conditional
tail jumps all passed; NaN compares reported as equal and `f2xm1` without
the -1 failed only by chance. Each of these now fails the run.

Flags passed between functions in `c.rflags` were tested only in part: with
the entry-flag publishes at tail jumps deleted, 6 of the 14 tail-jump tests
still passed (the lifted side started with `c.rflags` all clear, and `jb`,
`jl` and `jo` jump only when ZF, the flag the target reads, is clear anyway;
after `test`, `jb` and `jo` never jump), and nothing tested flags returned
through tail jumps or passed on by a function that does not write them; the
funcs suite left out functions with tail jumps. The lifted side now starts
with random `c.rflags`, and bugs planted in the tail-jump publishes (all,
or only those at conditional tail jumps), in passing flag returns on to
tail-jump targets, in revisiting a function's callers when its entry flags
change, or in counting a callee's entry flags as read by its call fail 40,
28, 78, 16 and 14 of the 158 flag-passing tests (`python -m
recomp.tests.selfcheck` plants all but the fourth).
The funcs suite now includes the 230 functions whose call trees have tail
jumps (219 tail jumps and 12 conditional ones in their lifted code).

In x87 game blocks, any memory word that was part of a float or double NaN
on both sides compared equal, whatever stored it: random memory holds many
small negative integers, which are NaNs as floats, so a bug planted in the
runtime's 32-bit stores of 0xFF800002 and above failed only 116 of 1,044
x87 blocks (314 without the rule). Now only a float or double that Unicorn
stored with `fst`/`fstp`, and nothing wrote over, may hold another NaN, also
at unaligned addresses; the same bug fails 311. Such stores in the subnormal
range, which the x87 rounds twice, may also differ by one step (a known
difference of the blocks, which only larger runs show).

Most seeds but 1 failed the funcs suite for reasons of the tester's own: a
wild store into the page with the descriptors Unicorn enters user mode with
made every later state #GP in Unicorn (183 to 243 failing tests with seed
3, depending on how `-j` splits the tests); a function whose stores moved
its return address to another instruction in the code returned there in
Unicorn but not in the lifted code; and functions that loop over element
ranges compared no state when no random state ended their loops. With the
descriptor page reset for every state, such returns inconclusive and
related arguments for range loops, funcs runs with seeds 2 to 31 compare a
state in every test but 0050a670 (a list walk) with seed 30, and fail only
with seed 10, in 005f19a0, whose x87 products of random memory operands
exceed the double range.

Besides the default run, two longer campaigns ran with 160 states per test,
with the first round's lifter and function discovery: seed 2 (forms, edge,
sweep, x87 and 60,000 sampled blocks: 130,780 tests, 7.35 million states)
and seed 3 (60,000 other sampled blocks, all functions, x87: 85,268 tests,
2.75 million states). With that round's default run, that is about 272,000
tests and 12.1 million executed states. The campaigns found no further
lifter bugs, only more instances of the known differences below. The exe
now has 118,745 basic blocks and jgl.dll 15,426.

**Instruction forms.** `cfg.Program.discover()` finds 10,995 functions
(807,848 instructions, 799,546 distinct) in `Civ3Conquests.exe` and 916
(130,944; 130,348 distinct) in `jgl.dll`; their 929,894 distinct
instructions fall into 707 forms (iced `Code`, operand classes, addressing
shape, prefixes, same-register flag).

- 657 forms (762,833 instructions, 82%) are tested directly; `fnsave` and
  `frstor` (one instruction each) through the x87 round-trip tests.
- 41 control-flow forms (166,930 instructions: `call`, `jcc`, `jmp`,
  `ret n`, `loop*`, `jecxz`, indirect calls and jumps) are exercised by the
  templates (every flag producer is followed by every `jcc`), the edge cases
  (calls through every operand kind, `ret n`, loops, a switch table, flags
  returned by and passed into callees) and the block and function suites.
- 7 forms (129 instructions) are not tested on purpose: `int3` (padding and
  debug-CRT breakpoints) and `int 6` (the cases for impossible operand
  encodings in jgl's `_adj_fdiv_r` dispatch table, 0x1005d017), which trap;
  `cpuid`/`rdtsc`, which the runtime emulates as a specific CPU; and
  `fxsave` (not translated), `orps` and `xorpd` in the CPU-feature probes
  0x650a70, 0x659240 and 0x6592a0, behind a `cpuid` check the runtime
  answers with "no". All of these but the traps are the CPU-info library's,
  which only the build without hand-written code still runs: the others
  drop it (`docs/re/exe-os.md`, section 11). The other forms excluded before (`in`, `out`, `iretd`,
  `retf`, `into`, `sti`, `str`, `aam`, `salc`) only occurred in data decoded
  as code, which the stricter code-pointer scan (fix 10) no longer finds.

**Edge cases** (`gen_edge.py`): shift and rotate counts 0, 1, 2, 7-9, 15-17,
31-33 and CL ranges for 8/16/32-bit registers, high-byte registers and memory;
`shld`/`shrd`; `mul`/`imul` (1-3 operands) with edge values; `div`/`idiv`
of every size including overflow and division by zero (both sides must trap);
`bt*` with register, immediate and memory operands and offsets up to +-2^18;
`bsf`/`bsr` with zero; every string instruction with no prefix, `rep`,
`repe`, `repne`, DF=0/1, overlapping `movs`; `xadd`/`cmpxchg`/`xchg`,
locked and unlocked, and every locked instruction on unaligned operands
(inside an 8-byte word, straddling two, straddling a page; with
`--define RC_HOST_ALIGNED_ATOMICS_ONLY=1` through ARM64's fallback); high-byte arithmetic; `movzx`/`movsx`; `lea`
wraparound; `cbw`/`cwde`/`cwd`/`cdq`; `sahf`/`lahf`; `clc`/`stc`/`cmc`;
16-bit `pushf`/`popf`; `popfd`/`popf` of IF, IOPL, NT, AC and ID, and
the CPU probes' ID and AC toggles; `pushad`/`popad`; `enter`/`leave`; `xlat`;
`bswap`; lazily evaluated flags whose operands are overwritten before the
consumer; two consumers of one compare in different blocks; `sbb`/`adc`
idioms; `cmov`; `loop`/`loope`/`loopne`/`jecxz`; direct, register, memory
and stack-relative indirect calls; `ret n`; a switch table; callees that
return flags (the `flag_call_sites` mechanism), also through a tail jump, a
chain of two, a conditional tail jump or to a target that leaves some flags
alone, and callees that read the caller's flags, also when reached by a tail
jump or conditional tail jump, or through a function that passes them on
without writing them, also a recursive one;
`longjmp` back to `setjmp` (with and without a frame
pointer, and into an outer call of a recursive function), an SEH `__except`
block and a C++ catch continuation reached the way MSVC's CRT reaches them.

**x87** (`gen_x87.py`): `fld`/`fst`/`fstp` of m32/m64/m80 (also with
NaN, infinities and zeros, and with values at the ends of the double
range), `fild` m16/m32/m64 (m64 also above 2^53), `fist`/`fistp`
m16/m32/m64 and `frndint` in all four rounding modes on ties and range
limits, `fst m32` in all modes;
`fadd`/`fsub`/`fsubr`/`fmul`/`fdiv`/`fdivr` with m32, m64, `st,st(i)`,
`st(i),st`, popping and implicit forms, and the `fi*` m16/m32 forms;
arithmetic in directed rounding modes and precision controls 24 and 64, on
NaN, infinities and zeros, and beyond the double exponent range;
`fcom`/`fcomp`/`fcompp`/`fucom*`/`ficom*`/`ftst`/`fxam` with equal, ordered
and unordered operands, followed by `fnstsw ax` + `sahf` or `test ah,`
0x01/0x05/0x40/0x41/0x44/0x45 or `and ah,`/`cmp ah,` and every branch;
`fchs`/`fabs`/`fsqrt`/`fxch`/`fld st(i)`/`fstp st(i)`; the constants;
`fsin`/`fcos`/`fptan`/`fsincos`/`fpatan`/`fyl2x`/`fyl2xp1`/`f2xm1`/
`fscale`/`fprem`/`fprem1`/`fxtract` (with the host CPU as reference),
`fscale` with every pairing of zeros, infinities, NaNs and finite values
and `fxtract` of each, out-of-range trigonometric operands, `fprem` with
small and large quotients, partial remainders and loops; `fldcw`/`fnstcw`/
`fnstsw`/`fnclex`/`fninit`/`ffree`/`fincstp`/`fdecstp`, `fnstenv`/`fldenv` and
`fnsave`/`frstor` round trips; compiled sequences (`_ftol`, an expression,
80-bit spills, the CRT `exp()` core); NaN bit patterns compared exactly
(two NaN operands with tied and different significands, real indefinite
from invalid operations, signs and payloads through loads, stores, `fchs`,
`fabs`, `fxam` and the transcendentals). `runtime/test/guest_test.cpp`
(ctest) adds the cases QEMU gets wrong (below) and runs the NaN and atomic
checks with ARM64's code paths too.

**Game code** (`gen_blocks.py`, `gen_funcs.py`): straight-line runs of real
basic blocks (absolute operands relocated, base registers pointed into
memory filled with a mix of pointers and random values, the block's own
conditional branch as the final consumer), and whole functions: the 1,977
functions whose call trees (callees and tail-jump targets) need no imports,
switch tables or indirect calls, copied byte for byte with their callees and
run with their real control flow
(loops, flags across blocks, x87 code with the globals' real initial values).
61 of them have no test of their own: 59 cannot be called from the test
wrapper (they pop their return address, load `esp` from memory or return
through another stack slot: case labels, epilogues and SEH helpers found by
the code-pointer scan), and 2 loop over tables that no random state ends
(`gen_funcs.NEEDS_RELATED_INPUTS`). Only 2 of these 61 (exe 0x4450d0 and
jgl 0x1005d00e) are in the call tree of a tested function. The other 59 are
not tested at all: exe 0x4e5552, 0x667790, 0x668459, 0x6685b7 and 0x6686f0;
jgl 0x1004d7cc, 0x1004d98c, 0x1004daf8, 0x1005258b, 0x10052d30 and
0x1005798e; and 48 fragments of
jgl's `_adj_fdiv` dispatch table (0x1005d024 to 0x1005d4a2). The summary
counts them and the report lists them. 14 whose loops end only for related
arguments (13 over element ranges, and jgl's Huffman table builder) get
them in every state (`gen_funcs.RELATED_INPUTS`), and the reserve states of
the others get arguments in the shape of element ranges.

**Static checks** (`python -m recomp.tests.assumptions`): game code that
returns through a stack slot other than the one its caller's `call` wrote,
functions that read flags on entry and consumers of undefined flags (with
the recompiler's own flag liveness, `emit.analyze_flags`, so flags read
through callees count), and precision-control changes. Most control words
the game loads are computed, from the saved one or from the arguments of
the CRT's `_control87`, so the check runs each function that loads one
under Unicorn from random states, and its callers where the result depends
on the inputs. Results are under "Game code and the design assumptions"
below.

## Bugs found and fixed

Fixes 1-7 and 24 came from the tests, 8-23 and 25 from a code review, 26-28
from the NaN tests added for ARM64 hosts. Each fix was confirmed by re-running
the tests (the repro tests fail with the original lifter and runtime and pass
with the fixes), and the full game rebuilds with the final lifter. The
golden-master check (`tools/tests/golden.sh`) gives the same hashes before and
after fixes 8-28, and a headless session on the final
build loads the benchmark save, opens every advisor (F1-F11) and plays five
turns without a trap.

1. **Flags read on function entry were lost** (`tools/recomp/lift.py`,
   `tools/recomp/emit.py`). Flags are assumed dead across calls, but some
   hand-written CRT code reads, at a function's entry, flags its caller set.
   The lifted function started with all flags false. Minimal repro:

   ```asm
       cmp eax, ebx
       call chk
       ...
   chk: jne fail     ; ZF from the caller
       ret
   ```

   In the game: jgl's `__chkesp` (0x10050180, called after `cmp esi, esp`
   or `cmp ebp, esp` from 73 sites in 68 functions between 0x1003d810 and
   0x1004d400) always took its failure path: the debug CRT's
   `_CrtDbgReport` (0x10050e50) with "The value of ESP was not properly saved
   across a function call", which reports through `OutputDebugStringA` and a
   `MessageBoxA` it loads at run time; and the exe's CRT math dispatchers
   0x66b22d, 0x66b2ed and 0x66b39d (used by `sqrt` and the trigonometric
   functions), which test the ZF that the CRT helpers 0x6717a8 and
   `__fload_withFB` (0x671765) return for NaN/infinity arguments, never took
   their special-value paths. Fix: `emit.analyze_flags` computes
   `prog.flag_entry_funcs` (functions whose entry block reads flags;
   `pushfd` alone does not count); a direct call or tail jump to such a
   function materialises the flags and stores them in `c.rflags`, and the
   function loads them on entry. Calls into these functions count as flag
   readers in the liveness analysis, so a preceding call whose callee returns
   flags (those two helpers) becomes a `flag_call_site`. See also fix 9.

2. **`fsin`/`fcos` left C2 unchanged; out-of-range operands were evaluated**
   (`runtime/include/rc/guest.h`, `tools/recomp/lift.py`). The x87 clears
   C2 when the operand is in range and, for |x| >= 2^63, leaves the operand
   alone and sets C2. The CRT's `sin`/`cos` test exactly that
   (`fcos; fnstsw ax; sahf; jp reduce`, e.g. at 0x66b3b2), so a C2 left set
   by an earlier instruction sent them through the `fprem1` argument
   reduction. Repro: `fxam` on a normal number (sets C2), then
   `fcos; fnstsw ax; sahf; jp`. Fix: `rc::fsin`/`fcos`/`fptan`/`fsincos`
   with the x87's range check (the host CPU confirms that +-2^63 itself is out
   of range).

3. **16-bit `idiv` overflow crashed the host** (`runtime/include/rc/guest.h`).
   `rc::idiv16` divided in 32 bits, so DX:AX = 0x80000000 / -1 raised SIGFPE
   in the host process instead of returning failure (the guest #DE trap).
   Repro: `mov dx, 0x8000; xor ax, ax; mov bx, -1; idiv bx`. The game has no
   16-bit `idiv`; fixed with 64-bit arithmetic like `idiv32`.

4. **`xadd` with the same register for both operands** (`tools/recomp/lift.py`).
   The source was written after the destination, so `xadd eax, eax` left the
   old value instead of the sum. Not used by the game; fixed by writing the
   source first.

5. **`fscale` converted huge or NaN scale factors to int** (undefined
   behaviour in the generated code) (`runtime/include/rc/guest.h`,
   `tools/recomp/lift.py`). Now `rc::fscale`: NaN propagates, the factor is
   clamped to +-65536 (beyond which every double overflows or underflows).

6. **`fxam` classified double subnormals as denormals**
   (`runtime/include/rc/guest.h`). In an x87 register they are normal
   numbers (C3=0, C2=1). The game does not use `fxam`.

7. **`fsqrt` ignored precision control 24** (`tools/recomp/lift.py`), unlike
   the other arithmetic (`rc::fprec`). The game never selects 24-bit
   precision.

8. **Flag-returning functions published stale flags** (`lift.py`). A
   function in `flag_return_funcs` stores its flags in `c.rflags` at `ret`,
   but the liveness analysis did not count that `ret` as a flag read, so
   flags computed in an earlier block were never materialised and the `ret`
   published the initial `false`s. `__fload_withFB` (exe 0x671765, jgl
   0x10057935) returned CF=PF=SF=0 instead of 1 on its normal path (its
   callers only test ZF). A `ret` in such a function now reads all flags. A
   tail jump needs nothing extra: its target is then a flag-returning
   function too, and any flag it does not set itself it reads on entry,
   which makes the jump pass the flags in `c.rflags` (fix 1).

9. **Flags read on entry, the remaining cases** (`emit.py`). Flag-entry
   functions, flag call sites and flag-returning functions are now computed
   together to one fixed point (`emit.analyze_flags`, which also keeps each
   function's liveness for the lifter instead of computing it twice). A
   flag-entry function that is also reached indirectly (a scanned code
   pointer, an export, the entry point or a jump-table target) is a
   recompiler error, because an indirect call cannot pass the flags. Neither
   binary has one. See also fix 18.

10. **The code-pointer scan split real functions** (`cfg.py`, `pe.py`).
    The exe has no relocations, so every dword in its data sections that
    points into `.text` is a candidate, and any address ever decoded was
    accepted, also in resources and text. Such entries became tail-call
    boundaries in the functions they fell into: the string "PASSWORD" holds
    0x0044524f, which turned `je 0x0044524f` in 0x004450d0, and five other
    branches, into tail calls. Now `.rsrc` is not scanned; a dword whose
    first three bytes and the four bytes before it are printable is text; a
    candidate is accepted only at an instruction start of a function not
    found by the scan, or as a plausible head outside every function; and
    scan-derived entries (`Program.scanned`) are only reached through
    indirect calls, never splitting another function's code
    (`Program.is_boundary`). Calls out of scan-derived functions are still
    followed, because 24 exe and 3 jgl functions (e.g. jgl's `exp` helper
    0x1005760e and `_adj_fdiv` 0x1005cf00) are only reached that way, but
    their targets count as scan-derived too. Ghidra's computed-jump targets
    that are not code (the IAT slots of `jmp [import]` thunks) are dropped.
    The exe goes from 11,295 to 10,995 functions (2,018 of them
    scan-derived) and jgl.dll stays at 916 (245). None of the 300 dropped
    exe entries is a Ghidra function: 296 lie inside the bytes of remaining
    functions (misaligned decodes, text) and 4 in padding. They held 96,386
    instruction copies but only 506 addresses that nothing else decodes.

11. **Locked read-modify-write flags came from a separate read** (`lift.py`,
    `guest.h`). `lock add/sub/and/or/xor/inc/dec [m]` derived the flags from
    a plain load before the atomic operation, so `lock dec [n]; jz free`
    could see a stale value. They now use the value `__atomic_fetch_*`
    returns. The game's 12 locked instructions (`lock inc`/`lock dec` of the
    CRT lock counters at 0xcf3128 and 0x1006c34c) do not read the flags.

12. **Compares left C1 unchanged** (`guest.h`). The x87 clears it; now so
    does the runtime.

13. **`fprem`/`fprem1` quotient bits were wrong** (`guest.h`). The quotient
    was `trunc(a / b)` with a rounded division: 1.0 / 0.1 gave 10 where the
    true quotient is 9. Now `remquo` for `fprem1` and
    `nearbyint((a - fmod(a, b)) / b)` for `fprem`, which are exact while the
    quotient is below 2^52. Nothing in the game reads these bits.

14. **`fyl2xp1` lost precision for small x** (`lift.py`): now
    `y * log1p(x) / ln 2` instead of `y * log2(x + 1)`. Not used by the game.

15. **Switch-table bounds could come from unrelated code** (`cfg.py`).
    `resolve_switch` walked backwards in address order, across `ret` and
    `jmp`, to any `cmp reg, imm`. It now stops at any instruction other than
    straight-line code or a conditional branch and accepts only a compare of
    the index register, or of a register or stack slot it was copied from.
    Of the 423 exe switches, 168 lost a wrong bound: two-level switches,
    whose `cmp` bounds the byte table that indexes the dword table, and the
    `memcpy` tail dispatch (`and eax, 3`). Their tables are read up to the
    first entry that is not code, as tables without a bound already were.
    11 exe switches gained a bound and one got a different one; in jgl, 28
    lost one and 15 gained or changed one, mostly debug-build compares of
    the spilled index. The "switch table shorter than its bound" warnings
    (168 exe, 29 jgl) are gone. Ghidra's targets are still added.

16. **Diagnostics were dropped** (`emit.py`, `lift.py`). CFG warnings and
    each function's trap reasons now go to `*_warnings.txt` (exe: 6, the
    Cyrix check and the `fxsave` probe; jgl: 100, the `int3` and `int 6`
    above). A lift-error trap now syncs the registers first, and a jump
    outside the code traps as "jmp outside code". Conditional branches and
    direct calls outside the code also reach the warnings files ("jcc
    outside code", "call to unknown target"; none in the game), and
    metadata that contradicts the image (a function entry outside the code,
    a computed-jump target that is neither code nor an IAT slot) is a
    recompiler error instead of being skipped. `python -m recomp.tests.unit`
    checks these.

17. **Precision-control warning** (`cpu.cpp`). The warn-once flag is now
    atomic (guest threads call `fldcw` concurrently), and `fnsave` resets
    the FPU directly instead of through `fldcw`, which warned about 64-bit
    precision although code that saves the state restores it right away.

18. **Flag passing between functions, latent gaps** (`lift.py`, `emit.py`,
    `cfg.py`; none occur in the game, whose generated code is unchanged).
    A flag-entry function that calls itself could publish stale flags: the
    liveness analysis counted `call self` as reading none, an exclusion
    meant for jumps to the function's own entry, which stay internal. It now
    applies only to jumps (edge test "call recursive jne-stub"). Flags read after an indirect
    call are a recompiler error instead of a warning, like their mirror case
    in fix 9; after a direct call outside the code they are ignored, since
    that call traps. Passing undefined flags (after a call or `div`) into a
    flag-entry function now warns ("passes flag zf to ... after call/div").
    Dwords in data that point into the code but follow text, which the scan
    does not take as entries, now count as code pointers for fix 9's check
    (158 exe values, none a flag-entry function), so a real pointer in a
    `{char name[4]; fn}` table is seen. `python -m recomp.tests.unit` covers
    the error, the warning and the text-like pointer.

19. **Switch-table bounds could still come from another path or slot**
    (`cfg.py`; the game's generated code is unchanged). After fix 15,
    `resolve_switch` still walked back across join points, so a compare on
    one path bounded every path: exe 0x00518b3f (in 0x005188b0) is entered
    from four other blocks and took its bound from the `cmp esi, 0Ah; ja` on
    one of them. And the tracked slot survived writes other than `mov` from
    a location (`inc [slot]`, `add [slot], 1`, `pop [slot]`,
    `mov [slot], imm`) and changes to its address registers (a `push`
    between `cmp [esp+8], N` and `mov ecx, [esp+8]`). A bound that is too
    small drops real cases, which trap at run time. The search now stops at
    any branch target and at the function entry, and at any memory write
    (it could alias the slot) or write to the slot's address registers while
    a memory slot is tracked. Switch tables are resolved once the rest of
    the function is decoded and again whenever new targets appear, since a
    switch target is a join point for another switch. Two exe switches lost
    their bound (0x518b3f and 0x5ee4fa, whose loop back to the jump also
    compares); both tables end after their last entry, so neither gained a
    target. `gen_edge.py` has a differential test for each case (all fail
    with the old search), and `python -m recomp.tests.unit` checks that
    valid bounds are still found.

20. **Jumps back into a running function** (`cfg.py`, `lift.py`,
    `guest.h`, `dispatch.cpp`). Lifted functions could only be entered at
    their entry. jgl's `_longjmp` (0x100508a0) jumps to the return address
    of `__setjmp3` in LoadPNG (0x10007b10) and png_create_read_struct
    (0x1003d630), which trapped, so a libpng error stopped the game instead
    of making LoadPNG return 1. `_except_handler3` calls an `__except`
    block and `_JumpToContinuation` (exe 0x6683ef, jgl 0x1004d740) jumps to
    a catch block's continuation; the code-pointer scan had made those
    addresses functions of their own, whose `ret` would return to the
    exception runtime. The recompiler now finds these resume points: the
    return addresses of calls to functions named `setjmp`, the `__except`
    blocks of the scope table an `_except_handler3` prologue registers (not
    the `__finally` blocks or filters, which are called and return), and
    the `mov eax, offset continuation` before each `ret` of the catch blocks
    listed in a C++ frame's FuncInfo. They are decoded as part of their
    function (14 exe and 11 jgl functions), which runs through
    `rc::run_resumable`; an indirect jump or call to a resume point of a
    running call throws `rc::Resume` to it (`docs/ARCHITECTURE.md`,
    "Calls"). Only these functions' generated code changed; the warnings
    and the golden-master hashes did not. A temporary call of LoadPNG on
    a file that is not a PNG now logs libpng's error and returns 1 (it
    trapped at 0x10007bbd before). The `gen_edge.py` tests "non-local jump"
    all fail without the runtime's resume, the recursive one also when the
    running call is picked by esp alone, the SEH one when `__finally`
    blocks are resume points too; `python -m recomp.tests.unit` covers
    finding the resume points. Resume points are entered from outside the
    function's own code, so a switch-bound search (fix 19) stops at them
    too; in the game the instruction before each one is a call or jump,
    which already ends the search, and nothing changed.

21. **Returns past the caller** (`stack.py`, `emit.py`, `lift.py`,
    `guest.h`). jgl's CRT `exp()` helper 0x1005760e handles
    |x * log2(e)| > 32767.5 by popping its own return address (`pop eax` at
    0x100575c0) and returning from 0x100575e2 or 0x100577ca, i.e. to its
    caller's caller. The lifted `ret` returned to the C++ caller 0x100574c1,
    which carried on after the call (`fld1; faddp; ...`) with esp 4 bytes
    too high and a different x87 stack. The stack-depth analysis of
    `tests/assumptions.py` moved into the recompiler (`stack.py`, which the
    check now uses too; since fix 22 it follows every path, and also lists
    the infeasible paths described under "Game code and the design
    assumptions"). A `ret` of a directly called
    function at a known depth other than its entry's becomes
    `rc::return_far`, which throws `rc::Return` to the running call whose
    return address is in the popped slot; the calls that can own that slot
    (callers and tail-jump sources, as far up as the depth reaches) run
    through `rc::run_resumable`. A `ret` below the entry depth pops an
    address the function pushed itself and traps with a build warning; one
    that would leave a call whose callers read the flags it returns is a
    recompiler error. In the game only those two `ret`s change and only
    0x100574c1 gets a frame (functions share code, so the `ret` at
    0x100577ca stays ordinary in 0x10057601, where its depth is 0); the
    warnings and the golden-master hashes did not change. The game does not
    reach this code: 0x100574c1 is listed only in the CRT's `exp` dispatch
    table (0x10069dfa), which no code or data in jgl.dll refers to, and
    jgl's `pow` calls the `exp()` core 0x100578f0 directly. The `gen_edge.py`
    tests "far return" (to the caller's caller, two calls up, with `ret 4`,
    and after a tail jump) all fail without `rc::return_far`, the last one
    also when a tail jump counts like a call in the search for the calls
    to register; `python -m recomp.tests.unit` covers the analysis.

22. **A `ret` reached at several depths** (`stack.py`, `emit.py`,
    `lift.py`). The depth analysis of fix 21 kept the depth of the first
    path it found to each block. When a function pops its own return
    address on one path and both paths reach the same `ret`, either that
    `ret` stayed ordinary (own path found first: the popping path returned
    to the direct caller with esp 4 bytes too high, silently) or it became
    `rc::return_far` on every path (popping path first: the ordinary return
    found no running call owning the function's own slot and trapped). The
    analysis now follows every path, up to 8 depths per block before a
    block's depth counts as unknown (a loop that moves esp). A `ret` with a
    depth other than 0 on some path is `rc::return_far` as before; if it is
    also reached at depth 0 or an unknown one, the function runs in a frame
    of its own and the `ret` compares the popped slot with that frame's
    entry esp, returning normally when they match. The generated code, the
    warnings and the golden-master hashes did not change (no called
    function in the game has such a `ret` as the recompiler sees it); the
    unit tests (both path orders, a loop pushing on every pass) and the
    `gen_edge.py` tests "far return: shared ret" fail without it.

23. **Resume points that resume no running call** (`cfg.py`, `lift.py`,
    `stack.py`, `guest.h`). After fix 20 the code-pointer scan still made
    every `__except` block and catch continuation a function of its own (16
    in the exe, 10 in jgl; the two `setjmp` returns are not in any table).
    A jump there that matched no running call ran that function, whose
    `ret` returned into `_except_handler3` or `_JumpToContinuation`,
    silently. Resume points are no longer functions, so such a jump traps.
    In a function without a frame pointer, the running call was the
    innermost one with its entry esp at or above esp, which in a recursive
    function can be an activation called after the `setjmp` arguments were
    popped: its entry esp is above the esp `setjmp` saved. Each resume point
    now carries the depth below the entry esp that ebp (with a frame
    pointer) or esp has there, from the stack-depth analysis, and the call
    must match it exactly; a `setjmp` return at an unknown depth in a
    function without a frame pointer is a recompiler error. All 25 functions
    with resume points in the game have frame pointers, so only the
    function table and the resume tables changed; the warnings and the
    golden-master hashes did not. The `gen_edge.py` test "non-local jump:
    longjmp to an outer activation of a recursive function without a frame
    pointer" fails with the old esp rule; `python -m recomp.tests.unit`
    covers the scan and the depths.

24. **`popfd` changed IF and dropped NT** (`runtime/include/rc/guest.h`).
    In user mode `popfd` leaves IF set and IOPL 0, and changes NT, AC and
    ID; the runtime took IF from the popped value and dropped NT. Found once
    the tester compared every EFLAGS bit with Unicorn in user mode (it ran
    in ring 0, where `popfd` may clear IF, and compared only the arithmetic
    flags and DF). In the game, the 286 check 0x6593e0 sets bits 12-15 with
    `popf` and sees a 286 where none stick, which the runtime made it do;
    it is part of the CPU-info code whose output nothing reads, which is
    dropped now (`docs/re/exe-os.md`, section 11).

25. **`fscale` and `fxtract` special values** (`runtime/include/rc/guest.h`).
    `fscale(+-0, +inf)` and `fscale(+-inf, -inf)` gave +-0 and +-inf where
    the x87 gives its default NaN (invalid operation), and `fxtract` of an
    infinity or a NaN gave the exponent -1 where the x87 gives +inf or the
    NaN. The tester had no such operands; now each pairing has its own test.
    The game cannot reach these: it has no `fxtract`, and its only `fscale`
    (the CRT's `exp()` core) has finite operands.

26. **Two NaN operands gave the host's choice** (`guest.h`). Arithmetic,
    `fscale`, `fprem`/`fprem1`, `fpatan`, `fyl2x` and `fyl2xp1` returned
    whichever NaN the host instruction picked, by operand position (and the
    compiler may swap the operands of `+` and `*`); ARM64 picks differently
    again. The x87 takes the larger significand, then the positive NaN, and
    prefers a quiet NaN to a signalling memory operand. Now `rc::fnan`.

27. **`fxtract` and `fptan` of NaNs and infinities** (`guest.h`).
    `fxtract` of a NaN gave the NaN as the exponent but did not quiet a
    signalling one (fix 25 covers the exponents of infinities and NaNs). `fptan` of an infinity pushed 1.0; the x87 pushes the NaN
    result.

28. **Loads kept signalling NaNs** (`guest.h`, `lift.py`). `fld m64` copied
    a signalling NaN into the register, and `fld m32` relied on the
    float-to-double conversion, which the compiler may drop together with a
    later double-to-float store; the x87 quiets both. Now `rc::ldf64` and
    `rc::ldf32`.

Not a bug, but a measured choice: `f2xm1` is `pow(2, x) - 1`
(`tools/recomp/lift.py`). Its only use in the game is the CRT's `exp()` core
(jgl 0x100578f0: `frndint`, `f2xm1`, `fld1; faddp`, `fscale`), where the
result differed from the host CPU in the last bit for 19 of 20,000 random
arguments with `exp2(x) - 1` and 11 with `pow(2, x) - 1`. `expm1(x * ln 2)`
is more accurate for `f2xm1` alone, but there it differed in about 10% of
the arguments (601 of 6,000 over three seeds, against 5 with `pow`): the
CRT adds 1 right away, and for |x| <= 0.5 `pow(2, x) - 1` is exact, so the
sum gives back `pow(2, x)`, which is what the x87's 64-bit result rounds to,
while `expm1` carries the rounding error of `x * ln 2` into the sum.

## Game code and the design assumptions

From `python -m recomp.tests.assumptions` and the function tests:

- **A function that returns to its caller's caller.** jgl's CRT `exp()`
  helper 0x1005760e (called from 0x100574c1) pops its own return address for
  |x * log2(e)| > 32767.5; its two `ret`s there return from 0x100574c1
  through `rc::return_far` (fix 21). No other directly called function
  returns at another depth than its entry's on a path the game can take.
  The check, which knows the HLE imports' argument bytes, also lists rets
  of 0x401210, 0x4019d0 and 0x401f70 at -4 and -8: those paths run on
  after `push 3; call 0x668917`, the CRT's `exit`, which Ghidra does not
  mark as not returning. Returns of functions entered
  only by tail jumps are not analysed by the recompiler; the check finds
  none at a depth that does not match the jump's.
- **Other non-local control transfers.** `longjmp`, SEH `__except` blocks
  and C++ catch continuations resume their function (fix 20). In the game
  only jgl's `longjmp` from libpng errors gets there (the stock assets have
  no PNG files): the HLE does not dispatch guest exceptions
  (`RaiseException` and `RtlUnwind` trap). A catch block nested in a catch
  block would continue inside the outer catch block's function, which is
  not supported; the game has no such code (one try block in the exe, none
  in jgl).
- **Undefined flags.** Exactly one consumer in the game: the Cyrix check at
  0x659350 tests ZF after `div cx`. The lifter treats flags after `div` as
  unknown (false), so the check reports a non-Cyrix CPU, matching the
  Pentium III the runtime's `cpuid` describes.
- **Flags on function entry.** 0x66b22d, 0x66b2ed, 0x66b39d and jgl's
  0x10050180 (fix 1, handled for direct calls and tail jumps; reaching one
  indirectly would be a recompiler error, fix 9). The other
  functions that read flags on entry only save them with `pushfd` (CPU
  feature probes toggling EFLAGS.ID and AC, which are preserved).
- **x87 precision control.** The CRT's `floor`/`ceil` (0x66a5d8/0x66babe)
  load 0x173F/0x1B3F (64-bit precision, round down/up) through `_control87`
  (0x670a9d) around `frndint`, compares, loads and stores, which are exact
  in any precision; the runtime warns once. jgl's `fabs` (0x10050270) loads
  0x133F (64-bit precision) through its `_control87` (0x100573f0) around
  clearing the sign bit with integer instructions, and its NaN handling.
  jgl's `_adj_fdiv` (0x1005cf00, MSVC's Pentium FDIV workaround) selects
  64-bit precision but only runs on CPUs with the FDIV bug. The other
  `fldcw`/`frstor` sites restore a control word saved before (`_ftol`, the
  CRT math functions' error paths, `fnsave`/`frstor` in jgl); where random
  states do not reach them (the error paths) the check lists them as not
  known statically. The rounding mode changes only around `fistp` (`_ftol`)
  and `frndint`.
- **Faults.** The compiler drops loads whose value is unused or cannot
  affect the result (the stack probes of `__chkstk`, 0x669020 and jgl
  0x10059ce0; `test [mem], reg` with a zero register), a shift or rotate of
  memory by an immediate 0 does not touch memory, and independent loads may be
  reordered, so a faulting access in the original may not fault, or fault at
  another address, in the recompiled code. Harmless as long as the game does
  not rely on access violations (guest stacks are fully committed).

## Remaining known differences

All by design (doubles for x87, AF not modelled, flags dead across calls
except where handled). The test report lists them as "known", each bounded
as `tools/recomp/tests/known.py` says:

- x87 values outside the double exponent range overflow, underflow or lose
  subnormal precision (the x87 has a 15-bit exponent).
- `fild m64` of integers beyond 2^53 rounds (43 `fild m64` sites in the
  game; values that large are not expected).
- `fldpi`/`fldl2e`/... load 53-bit constants; the x87's have 64 bits. The
  exe only stores pi to a double (identical); jgl's `exp` multiplies by
  log2(e), where the last bit can differ.
- Arithmetic and `fst m32` round to nearest whatever the rounding control;
  precision control 64 is not modelled (see above for where the game sets
  them).
- Transcendentals (`fsin`, `fcos`, `fptan`, `fsincos`, `fpatan`, `fyl2x`,
  `fyl2xp1`, `f2xm1`) use libm in double precision; the x87 keeps 64-bit
  results and does its own argument reduction, which for large arguments
  (near 2^63) differs from libm in the leading digits. Real x87s also differ
  between vendors here. The game uses `fsin` 3 times, `fcos` twice, `fyl2x`
  once and `f2xm1` twice (CRT `sin`, `cos`, `log`, `exp`); the CRT `exp()`
  differs from the host CPU in the last bit for about 0.05% of arguments.
- `fprem`/`fprem1` always return the complete remainder (the x87 stops after
  63 bits of exponent with C2=1; the CRT loops until C2 is clear, which gives
  the same result); their quotient bits C0/C3/C1 are exact while the
  quotient is below 2^52 (nothing in the game reads them).
- The x87 exception flags, the busy bit, C1 except after compares, `fxam`
  and `fprem`, and the tag word are not modelled (stack overflow/underflow
  is not detected).
- Segment registers read as Windows' flat-model selectors; writes are
  ignored. `enter` with a nesting level and 16-bit `shld`/`shrd` are not
  translated (lift error, traps); the game has no `enter`.
- Flags the architecture leaves undefined may differ from any particular CPU
  (they are masked in the comparison; see the undefined-flag consumer above).
- NaN payloads are a double's: 80-bit stores keep only a NaN's sign, and a
  signalling NaN in an m32 memory operand is quiet before an operation picks
  between two NaNs (the x87 prefers the other, quiet one).
- ARM64's NaN and unaligned-atomic code paths are tested on x86-64 (forced,
  see above), not on ARM64 hardware.

## Unicorn/QEMU limitations met on the way

Unicorn 2.1 (QEMU 5.0) was the reference everywhere except where noted:
`fprem`/`fprem1` are computed in double precision (wrong for large exponent
differences), `fsin`/`fcos` treat exactly +-2^63 as in range,
`f2xm1`/`fyl2x` use double-precision libm, `fyl2x` of a negative number
leaves the stack unchanged, `fscale` of +-0 by +inf or of +-inf by -inf
returns its operand instead of a NaN, `fxtract` of an infinity or a NaN
gives the exponent 16384, and compares leave C1 unchanged (the x87 clears
it); these are checked against the host CPU instead. QEMU also keeps
signalling NaNs on `fld m32`/`fld m64` and quiets a signalling memory
operand before choosing between two NaNs, where the x87 quiets on load and
prefers the quiet operand (checked on the host CPU; the NaN tests use quiet
memory operands, and `guest_test` covers these cases). Game blocks, which
only run under Unicorn, end before `fprem`, `fprem1`, `fyl2x` and `fyl2xp1`,
their x87 registers never start at +-2^63, and a NaN that `fst`/`fstp`
stores compares equal to any NaN, for QEMU's NaN handling above.
`idiv` of INT64_MIN by -1 raises SIGFPE in the host (the driver recovers and
counts it as #DE); an exception that stops emulation makes the next one a
double fault unless the CPU context is restored; EFLAGS cannot be read back
reliably after `uc_emu_start` (the snippets observe flags with `pushfd`);
32-bit mode has no FS base register (FS is loaded from a GDT); Unicorn
starts in ring 0, where `popfd` can clear IF, and QEMU takes the privilege
level from SS, which a register write cannot load with a ring-3 selector,
so the driver enters each snippet with an `iretd`; with a code
hook installed (which Unicorn's own instruction limit uses), CF is lost
across `rep` string instructions, so the driver's limit counts translation
blocks instead.
