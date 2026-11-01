# Civilization III remaster: architecture

## Goal

Run Civilization III Complete (Conquests 1.22, Steam or GOG release) natively on
Linux and macOS, with a modern platform layer. Arbitrary resolutions,
HiDPI scaling, uncapped or vsynced presentation and a new audio engine come
from that layer. **Game logic must be exactly the original's**, bugs
included, as far as the game is concerned: not its memory layout, nor the
bytes it never sets (`docs/ROADMAP.md`, goal 1).

## Approach: static recompilation

The original x86 machine code is not rewritten by hand. A static recompiler
(`tools/recomp`, Python) translates every function of `Civ3Conquests.exe`
and `jgl.dll` (the game's graphics/window library) into C++. The generated
code calls a small runtime and a reimplementation of the Win32 API
("HLE", high-level emulation). Because the generated code performs exactly
the original instructions, game rules, AI, RNG and save files behave like
the original. That includes the bugs: warts and all.

```
 Civ3Conquests.exe ─┐   tools/recomp    ┌─> build/gen/civ3/*.cpp ─┐
 jgl.dll ───────────┘ (Python, iced-x86) └─> build/gen/jgl/*.cpp ──┤
                                                                   ├─> Civ3Remaster
 runtime/  guest memory, loader, dispatch, threads (rc::) ─────────┤
 hle/      Win32 API on SDL3, FreeType, miniaudio, FFmpeg (hle::) ─┤
 platform/ the file system on the host's files (platform::) ───────┘
```

The generated code is derived from the user's own game files at build time
and is never committed. At runtime, `Civ3Remaster` maps the original
`Civ3Conquests.exe` and `jgl.dll` data sections from the install directory,
after checking that they are exactly the translated files.

The Steam and GOG releases are different builds of the game, with different
addresses throughout (`docs/re/gog.md`). Each has its recompiler metadata in
`tools/recomp/data/<release>/`; configuring picks the release whose metadata
was made from the install's `Civ3Conquests.exe` (by MD5), so a build is for
one release. Platform code must not hard-code addresses of either release's
exe or jgl.dll; it reads what it needs from the mapped images (the PE
headers, for example), as `hle/src/autotest.cpp` does for the `.data` section.

## Repository layout

| Path | What |
|---|---|
| `tools/recomp/` | The recompiler: `pe.py` (PE loader), `cfg.py` (function discovery, CFGs), `lift.py` (x86 to C++), `emit.py` (output). `data/<release>/*.json` holds trimmed Ghidra metadata (function entries, switch tables) per release (`steam`, `gog`; `variants.py`), so builds don't need Ghidra. `match.py` compares the two releases function by function. |
| `tools/ghidra/` | Headless Ghidra scripts used for reverse engineering. |
| `tools/gdb/` | gdb pretty-printers for the typed views. |
| `tools/extract-gog.sh` | Extracts GOG's offline installer (innoextract) into `game_gog/`. |
| `runtime/` | `rc::` runtime. `include/rc/guest.h` is included by the generated code: the CPU context, memory accessors, flag helpers, string ops, x87. |
| `hle/` | `hle::` Win32 reimplementation, one file per DLL area, plus the platform layer (`display.cpp`, `config.cpp`). |
| `platform/` | `platform::`, what the HLE and the hand-written code both stand on: the guest's paths on the host's (`vfs.h`), code page 1252 (`cp1252.h`) and the file system (`file.h`). |
| `civ3/` | Hand-written game code that takes the place of recompiled functions (`overrides.toml`, see below), and the typed views of the game's structures (`include/civ3/game/`). |
| `src/main.cpp` | Launcher. |
| `docs/re/` | Reverse-engineering specifications: `jgl.md`, `sound.md`, `exe-os.md` (Steam addresses), `gog.md` (the GOG release), `rand.md`, `multiplayer.md`, `crt.md`, `engine.md` (the engine's memory, FLC and PCX decoders, files and surface), `dcl.md` (the saves' compression), `stack.md` (reads of dead stack and of scratch registers, with the tables of `stack-sites.md`), and the game's structures: `map.md`, `bic.md` (the scenario), `saves.md`. |
| `re/` (ignored) | Ghidra project and exports. Regenerate with the scripts in `tools/ghidra`. |

## The guest machine

- **Memory.** A 4 GiB host reservation; guest address `A` is host address
  `rc::mem() + A`. Use `hle::rd32/wr32/...`, `rc::gptr<T>(a)`,
  `rc::read_cstr`. The exe is mapped at 0x400000 and jgl.dll at 0x10000000.
  Heaps, stacks and other allocations go above 0x20000000. Host code that
  hands memory to the guest uses `hle::galloc` (never freed by the guest) or
  the guest's own heap.
- **CPU.** `rc::Cpu` holds the registers, x87 state and `fs_base`. Every
  guest thread has its own `Cpu`, guest stack and TEB. Generated functions
  keep registers in C++ locals and sync with the `Cpu` around calls.
- **x87.** Modelled with doubles. Under Windows' default 53-bit precision
  control, x87 addition, subtraction, multiplication, division and square
  root round exactly like double arithmetic, and loads and stores of the
  game's formats are exact. The model differs from the x87:
  - for results outside the double exponent range (the x87 has 15 exponent
    bits), which overflow, underflow or are rounded twice as denormals;
  - in rounding mode: only `fist` and `frndint` honour the rounding control,
    arithmetic and `fst m32` always round to nearest (the game changes the
    rounding control only around `fistp` and `frndint`);
  - in the 64-bit precision control, which is not modelled (the runtime
    warns);
  - for `fild m64` of integers beyond 2^53 and for the `fldpi`-style
    constants, which the x87 holds with 64-bit precision;
  - in the transcendentals (`fsin`, `fcos`, `fptan`, `fpatan`, `fyl2x`,
    `fyl2xp1`, `f2xm1`), which use the host libm in double precision, so
    results can also differ between host C libraries;
  - in NaN payloads, which are a double's: 80-bit stores keep only a NaN's
    sign.
  NaNs otherwise follow the x87, on every host: loads quiet signalling
  NaNs, and between two NaN operands the larger significand wins, then the
  positive one (`rc::fnan`; host arithmetic would pick by operand position,
  and the compiler may swap operands). `fsin`, `fcos`, `fptan` and
  `fsincos` rely on the host libm returning a NaN operand unchanged, as
  glibc and musl do. `docs/recomp-verification.md` has the measured
  differences.
- **Host CPU.** x86-64 and ARM64; `CMakeLists.txt` refuses other hosts.
  `rc/guest.h` handles where ARM64 differs (`RC_HOST_*` there):
  - The model computes with host doubles, so an invalid operation (0/0,
    `sqrt(-1)`) gives the host's default NaN: negative on x86, like the
    x87's "real indefinite", but positive on ARM64. There the model keeps
    every NaN with its sign bit inverted (`rc::nan_flip`), and x87 loads,
    stores, `fabs` and `fxam` convert, so the guest still sees real
    indefinite and propagated NaNs keep their sign.
  - x86 allows locked instructions on unaligned addresses; ARM64 faults on
    unaligned atomics. There `rc::atomic_*` update an unaligned operand by
    compare-and-swap on the aligned 8-byte word that holds it, or under a
    lock when it straddles two words. A straddling operand is then atomic
    only against other locked instructions whose operands also straddle: an
    overlapping aligned or in-word operand does not take the lock, and its
    update can be lost. The game's locked instructions and `Interlocked*`
    calls use aligned counters.

  ARM64 runs natively on Apple silicon under macOS (16 KiB pages): the unit
  tests, among them `guest_test`, pass; `golden.sh` gives the same hashes on
  every run and with `-DCIV3_OVERRIDES=OFF`; and the game plays the benchmark
  save for several turns, saving and autosaving, with its threads and timers
  running in real time as well as deterministically. The runtime rounds guest
  page operations to host pages (`runtime/src/memory.cpp`), which is what 16
  KiB pages exercise. The hashes can't be compared with Linux ones: the game's
  memory holds text that FreeType rendered, the libraries' versions differ, and
  the x87 transcendentals use the host libm (Apple's, not glibc's).
  Before that, ARM64 had run on aarch64 Linux under qemu-user only
  (`tools/tests/container.sh arm64 ...`, Fedora 45 containers): `guest_test`,
  the recompiler's difftest (without the x87 tests in which Unicorn is
  wrong, `tools/recomp/tests/README.md`) and `golden.sh`, whose hashes
  match x86-64's, also on a CPU without LSE and LSE2 (`QEMU_CPU=cortex-a72`).
  The recompiler's x86 decoder, iced-x86 1.21.0 (pinned in `tools/uv.lock`),
  has no ARM64 wheels, so `uv sync` builds it from its source package, which
  needs a Rust toolchain (`cargo`). qemu-user on an x86-64 host keeps x86's
  memory ordering, so it cannot show ordering bugs: guest memory is accessed
  with plain loads and stores, and guest threads that synchronised through
  x86's strongly ordered memory alone could see stale data on ARM64; the game
  synchronises through Win32 objects and locked instructions
  (`docs/re/exe-os.md`, section 5). Apple silicon is weakly ordered, and a few
  turns of real-time play showed nothing, which is little evidence for so
  rare a failure. The difftest's driver is Linux-only (`memfd_create`, ELF
  binutils, a `long double` wider than a double, 4 KiB pages), so it needs
  Linux. Linux ARM64's unsigned `char` makes no difference: the x86-64 game
  built with `-funsigned-char` gives the same hashes. x86-64 Macs are
  untested.

  iPadOS (the `ipad` presets, README "iPad") is the same ARM64 code, with
  three differences in the launcher (`src/main.cpp`): SDL's `main` starts
  UIKit and calls ours on the main thread, where UIKit wants the window and
  its events; that thread's stack is 1 MiB, which no setting enlarges, so the
  game runs there on a stack of its own (the size `hle::host_stack_for` gives
  other guest threads); and what the game writes goes to the app's Documents.
  The 4 GiB reservation needs no entitlement: an iPad Pro (M1, iPadOS 27)
  gives it at 0x7000000000 to a development-signed app, though Xcode refuses
  the extended-virtual-addressing capability to individual teams. A
  simulator gives SDL_GPU no device, so it presents with SDL_Renderer.

  Windows on ARM64 (Snapdragon X Elite, Visual Studio's clang with the MSVC
  ABI, `CMakePresets.json`) builds, passes the unit tests, loads the benchmark
  save and plays its AI turns, and presents with SDL_GPU's Vulkan; nothing
  more has been checked there, and x86-64 Windows is unbuilt. The UCRT's
  maths functions return x86's real indefinite for invalid operations
  where ARM64's arithmetic gives its own default NaN, so on Windows ARM64
  `rc::flib` makes a NaN they create the model's (`RC_HOST_LIBM_X86_NAN`),
  and `-fno-math-errno` makes `std::sqrt` the CPU's instruction rather than
  the UCRT's function. The host layer's Windows parts: `VirtualAlloc` for
  guest memory, an unhandled-exception filter for fault reports
  (`runtime/src/thread.cpp`), the UCRT's file calls
  (`hle/src/k32_file.cpp`), named mutexes for named objects and
  `_beginthreadex` for thread stacks (`hle/src/host_win32.cpp`, apart
  because `<windows.h>` clashes with the HLE's names), and a manifest that
  makes narrow strings UTF-8 (`src/win32/civ3remaster.manifest`).
- **Calls.** Direct calls are C++ calls. Indirect calls go through
  `rc::call_indirect`, a hash table from guest address to host function.
  Host functions get guest addresses ("thunks") from `rc::make_thunk`, which
  is how the IAT, `GetProcAddress` results and host vtables work. A guest
  `ret` returns to the C++ caller, with one exception below. Jumps that
  resume a function further up the call stack go to resume points, which
  the recompiler finds: the return addresses of `setjmp` calls (for `longjmp`), the
  `__except` blocks of `_except_handler3` scope tables and the
  continuations of C++ catch blocks (from the frame the function's prologue
  registers). A function with resume points runs through
  `rc::run_resumable`; an indirect jump or call to one of them while the
  function is running throws `rc::Resume`, which unwinds the host stack to
  that call, and the function continues there with the registers the
  jumping code left. The call is the one whose entry esp is 4 bytes above
  ebp in functions that start with `push ebp; mov ebp, esp` (the jumping
  code restores ebp), otherwise the one whose entry esp is above esp by the
  stack depth the recompiler found at that `setjmp` return (`longjmp`
  restores esp to its value after the call). Resume points are not
  functions of their own, so a jump to one that resumes no running call
  traps. The HLE does not dispatch guest
  exceptions (`RaiseException` and `RtlUnwind` trap), so in the game only
  `longjmp` (libpng errors) gets there. A `ret` that pops another return
  address than its caller's call pushed (jgl's CRT `exp` helper pops its
  own for huge arguments) is found by the recompiler's stack-depth analysis
  (`tools/recomp/stack.py`) and calls `rc::return_far`, which throws
  `rc::Return` to the running call whose return address it pops; the
  calls it can leave also run through `rc::run_resumable`, as does the
  function itself when the same `ret` is an ordinary return on other paths.
- **Flags.** Generated code evaluates flags lazily and assumes they are
  dead across calls. Hand-written CRT code that passes flags into or out of
  a function is detected by the recompiler and handled through `c.rflags`;
  a function that reads flags on entry and can also be reached indirectly,
  or a flag read after an indirect call, is a recompiler error.
- **Host to guest.** `rc::guest_call(addr, {args...}, CallConv)` runs guest
  code (window procedures, thread entry points, timer callbacks) on the
  calling host thread, which must have guest state (`rc::attach_thread`).

## Writing HLE code

An API is a host function registered under its DLL and symbol name:

```cpp
HLE_API("kernel32", GetTickCount, 0) { return ...; }          // stdcall, 0 args
HLE_API("user32", SetRect, 5) { ... A(0) ... A(4) ...; }      // A(i): i-th stack arg
HLE_CDECL("steam_api", SteamAPI_Init) { return 1; }           // caller pops
HLE_API_AS("binkw32", "_BinkOpen@8", BinkOpen, 2) { ... }     // decorated names
```

The body sees `c` (the guest `rc::Cpu` at the call) and returns eax. Imports
with no implementation get a stub that traps with the API's name, so
missing pieces show up immediately.

Guest-visible C++ objects implemented on the host (sound objects, for
example) use `hle::make_vtable({thiscall<method, nargs>, ...}, "name")` and
methods of the form `uint32_t method(rc::Cpu& c)` that read `this` from
`c.ecx`. `hle::register_host_dll("sound.dll", {{"#1", fn}, ...})` makes
`LoadLibraryA`/`GetProcAddress` (by name or ordinal) return host functions.

Paths: the install is presented as `C:\Civ3` (`platform::vfs`). Host lookups
are case-insensitive. Guest names are code page 1252, host names UTF-8; the
VFS converts between them. Code that opens a file the guest names goes
through the platform's file API (below); `vfs::to_host(guest_path)` is for
host libraries that open files themselves (fonts, movies, sounds).

Files are the platform's (`platform/include/platform/file.h`, #146): opened by the
guest's paths, read and written to guest memory by address or to host buffers, with
errors as a small enum, and the directories they are in (attributes, removal, renames,
new directories, listings with the guest's wildcards in Windows' order). Hand-written
code is to call it directly, not the Win32 file functions (#146); those are adapters on it for
recompiled code, the build without overrides and jgl.dll's C runtime, and keep only the
rules of Windows that the platform leaves to its callers (dispositions, last errors,
the find data, and file mappings with their offsets and sizes, which the platform's views
of whole files do not have). A file's handle is the platform's, which no HLE
kernel object shares, so the Win32 functions take one whether recompiled code or
hand-written code opened it (GOG's recompiled code asks GetFileSize of the mapped file's
handle that the hand-written open made). The standard handles are the HLE's, as only
the C runtime's startup and its runtime-error message use them. New HLE code that needs
a file the guest names uses the platform too. Guest paths and buffers are guest addresses
(`uint32_t`, as `rc::rd32` takes them), so a hand-written caller passes the game's own.

## Hand-written functions

Readable source replaces recompiled functions one at a time (`docs/ROADMAP.md`).
`civ3/overrides.toml` lists the functions of `Civ3Conquests.exe` that are
hand-written, by name, with the entry of each in each release (a release
that lacks one, because its compiler inlined it, has no address and keeps
nothing to override). For those the recompiler emits no body, only a
dispatch-table entry for `civ3_<name>` and, where the body would have been,
a thunk `civ3_<address>` that calls it: recompiled code calls every
function by its address, so direct calls, tail jumps and
`rc::call_indirect` all reach the hand-written definition
(`tools/recomp/overrides.py`), and a new one changes only the generated
file that held the original (`tools/recomp/emit.py`; the files are split
by the instructions of every function, with a body or not, for the same
reason). It is defined with a macro from
`civ3/include/civ3/override.h`, in the manner of `HLE_API`:

```cpp
CIV3_CDECL(strcmp) { return sign(std::strcmp(civ3::ptr(c, A(0)), ...)); } // result in eax, caller pops
CIV3_STDCALL(eh_vector_destructor_iterator, 4) { ... }                  // pops 4 dwords, result in eax
CIV3_STDCALL64(_alldiv, 4) { ... A64(0) ... A64(2) ...; }              // pops 4 dwords, result in edx:eax
CIV3_REGISTERS(_ftol) { ... c.eax, c.edx ...; }                         // registers in and out
CIV3_ESP(_chkstk) { ... c.esp = ...; }                                  // esp too: the body returns
CIV3_THISCALL(biq_building_read, 1) { ... c.ecx ... A(0) ...; }        // this in ecx, pops 1 dword
CIV3_CDECL_X87(atof) { ... rc::fpush(c, ...) ...; }                      // result left on the x87 stack
CIV3_ADAPTER(map_tile, civ3::map::tile);                                 // a native function's adapter
```

The body sees `c` at the call, with the return address at esp; the
wrapper sets the result and pops what the original's `ret` pops. A result
in ST(0) is pushed onto the x87 model's stack, rounded by the body as the
original's arithmetic rounds it, under the guest's precision control
(`rc::fprec`, or the model's own operations such as `rc::farith`). A
function with a C++ signature instead (`native`, "Native functions" below)
gets its wrapper from `CIV3_ADAPTER`.
Hand-written code reads guest memory through `c.mem` (`civ3::ptr`,
`civ3::addr`) and includes nothing but `rc/guest.h` and the log
(`rc/log.h`), because it also runs in the tester, which has guest memory
of its own and no HLE. A divide error
goes through `civ3::divide_error`, which traps like a recompiled `div`.

Hand-written code calls recompiled functions by name, not by address, so
that it builds for both releases: `civ3/overrides.toml` lists each one it
calls with `recompiled = true`, and the recompiler emits that function's
body under the name `civ3_<name>` (the dispatch table uses it too, and
recompiled callers reach it through its address's thunk). `CIV3_RECOMPILED(calloc)` declares it, and
`civ3::call(c, civ3_calloc, {args})` pushes the arguments and a return
address as the original's `call` does, calls it, and pops the arguments
again. A hand-written function of another file is called the same way
(`CIV3_HAND_WRITTEN(_getptd)` declares it). The recompiler refuses a
recompiled function that reads or returns flags, or does not always return
to its caller.

Recompiled code returns to its C++ caller, never to the return address, so
the address only matters as what the call leaves on the stack. What a
function leaves below its esp is dead, but game code that later runs on
the same stack reads some of it, through an uninitialised local or a local
that `push ecx` reserves (`docs/re/exe-os.md` section 1.1, and
`docs/re/stack.md` for all such reads). None of those reads matters ("What
a hand-written function keeps"), so a hand-written function keeps no frame
of its own and calls from its entry esp. Where it passes on the address of
a local (a buffer, a structure a callee fills), the local stays where the
original's frame has it, and the calls go below it, with
`civ3::call_at(c, depth, fn, {args})` and its variants for imports, methods
and virtual methods (`civ3::import_at`, `civ3::method_at`,
`civ3::virtual_at`). Whatever the level, `keeps` in
`overrides.toml` lists the frame bytes and register parts that the tester
compares, which must hold what later code reads (`frame = true`, which no
entry has, would compare the whole frame and all of ecx and edx). The
tester compares each byte of the dead stack by what its last writer in the
original's run keeps, so a caller's test compares its callees' kept bytes
too, where they are (`tools/recomp/tests/README.md`).

Game globals have other addresses in the two releases, so they have names
too: `[globals]` in `civ3/overrides.toml` gives each its address in each
release (a release without one has no key, like an inlined function), and
the recompiler writes the release's addresses to `civ3_names.h` in its
output, which `override.h` includes, as `civ3::globals::<name>`. The code
reads and writes them in guest memory like any other address:

```cpp
const uint32_t s = rc::rd32(c.mem, civ3::globals::multiplayer_state);
```

Unlike a function a release inlined, which simply keeps no override there,
a global a release lacks has no constant in that release's `civ3_names.h`,
so code that uses it does not compile for that release. The recompiler
refuses a global outside the image's data.

Callbacks, function tables and virtual calls hold guest addresses, which
`civ3::call_indirect(c, target, {args}, ret)` calls as the original's `call
eax` or `call [mem]` does: through `rc::call_indirect`, which reaches
recompiled and hand-written functions and the HLE's thunks alike, with the
arguments and a return address pushed and then popped as `civ3::call`
does.
`civ3::call_thiscall(c, target, self, {args})` sets ecx first, and
`civ3::call_virtual(c, self, slot, {args})` calls the method at byte offset
`slot` of the vtable `self` starts with.

Win32 imports are called the same way, through the import table, as the
original's `call [import]` is: `[imports]` lists them by DLL, the
recompiler finds each one's IAT slot in the release's import table
(`civ3::imports::<name>`; both releases import the same functions, so one
that is missing is an error, but for those `[imports.<release>]` lists for
one release's own code, such as GOG's `time`), and `civ3::call_import(c, civ3::imports::LeaveCriticalSection, {lock})`
calls what the slot holds, the HLE's implementation in the game. The
hand-written code never calls the HLE directly, as the tester has none.
The C runtime's `qsort` calls its comparator this way, and its locks and
startup call imports.

In the tester, the same names resolve to the tester's places: it relocates
the copied original's references to game data (absolute operands, tables
and addresses taken as immediates) into its ABS region, compiles the
hand-written side with a `civ3_names.h` of the relocated addresses, and
puts its stubs' entries in the relocated IAT slots. Its stubs (of the
imports, and of game functions that need the rest of the process, such as
the C runtime's allocator) and the callbacks that states point to record
every call (the function, ecx for thiscall ones and the stack arguments) in
a log in guest memory, which both sides compare, so a callback called with
other arguments or more often, or an import called with another handle,
fails. An argument that points into a stack is logged as a constant, as
its place depends on the depths of the calls before. Those that stand for
game code whose frame a read that matters finds (none today) would also log
the esp they are called with and the callee-saved registers that the game
code saves in its frame, so that a call of one at another depth fails too
(`tools/recomp/tests/README.md`, `overrides`). Functions that use
parts of the mechanism that no hand-written game function uses yet have
test-only overrides there, built into the tester only.

The recompiler refuses (with an error) an override that a function which
only reads and writes the `Cpu` at its entry and return cannot implement:
one that reads flags on entry or returns a result in them (`analyze_flags`),
returns through another stack slot or can be left by a callee that does
(`analyze_returns`), has resume points that `longjmp` enters (`setjmp`
returns), or shares code with another function's CFG, which would keep a
recompiled copy of it. Resume points that only exception dispatch enters
(`__except` blocks and catch continuations) do not count, nor does code
shared with the filters of the function's own scope table: guest
exceptions are never dispatched ("Calls" above), so none of them can
run, and the hand-written function leaves its `__try` blocks out. The
recompiled copies of those filters stay, unreachable. Nor does code past a
call to a function that `overrides.toml` says never returns (`noreturn =
true`, the C runtime's `exit`, hand-written or recompiled): the CFG runs on
past the call, into the next function where nothing else follows (GOG's arena
allocation), but the original never gets there. Nor does code shared with
a function that is hand-written too, which keeps no recompiled copy, or one
that nothing can reach (`overrides.reachable`: no entry, export, code
pointer or switch table leads to it, nor a call or jump from code that one
does), whose copy never runs: Steam's `sin` falls into the body that the C
runtime's `_CIsin` calls, and nothing calls `_CIsin`. The generated code is
the same either way.

Configuring with `-DCIV3_OVERRIDES=OFF` builds every function from the
recompiled code, without `civ3/`: the reference that a golden-master
difference can be bisected against. Every override is checked twice:

- `tools/recomp/tests`' `overrides` suite runs the hand-written function
  and the recompiled original from the same states against the original
  code under Unicorn (`tools/recomp/tests/README.md`);
- `tools/tests/golden.sh` gives the same hashes and saved games with
  overrides on and off (or against a baseline from before the override), on
  the same machine, for each release. `tools/tests/golden-check.sh` brings
  both releases' builds with and without overrides of one source tree up to
  date, plays each one's sessions as soon as it is built and compares them:
  the value hashes ("Testing aids") and the saves without the bytes the game
  never set (`docs/re/heap.md`). A build whose executable, install and the
  rest that its results depend on are as in an earlier check takes that
  check's results (`tools/tests/golden_key.py`), as a build without
  overrides does after a change to hand-written code alone.

The finished program keeps only the original's game logic, not its memory,
so a change must give the same value hashes and saves, and the memory
hashes and `CIV3R_STATE_DUMP` are aids for finding where two runs differ.
`golden-check.sh` reports a pair whose memory hashes differ, and with
`GOLDEN_BY=memory` compares them and the whole saves too, and fails a pair
whose memory and value hashes disagree: the check for a change that should
leave memory as it was. The switch came with #102: hand-written code no
longer keeps the bytes of the original's frames that only don't-care reads
read ("What a hand-written function keeps"). What a heap with another
layout has to keep of the original's is in `docs/re/heap.md`, "What the game
reads". The `overrides` suite compares guest state under Unicorn, which
holds until whole subsystems are native.

The first overrides are the statically linked C runtime's string functions
and 64-bit arithmetic helpers (`civ3/crt/`), on the host's C library but
for those that follow the originals' loops (below). They return what MSVC 6's
return: comparisons give -1, 0 or 1, comparing bytes as unsigned, `strncpy` pads
with NULs and copies forwards a dword at a time as the original does, so that a
destination that overlaps its source gets the original's bytes, and the 64-bit
helpers give 0 for shift counts from 64 on, divide the magnitudes (INT64_MIN / -1
is INT64_MIN, as in the original) and trap on a zero divisor. The originals read a
dword at a time past a terminator but never across a page, and so does the host's
C library. They leave in edx only what later code reads
(`tools/recomp/data/kept.json`): the 64-bit helpers' results in edx:eax.

The C runtime's `rand` and `srand` call `_getptd`. Their state is in the
calling thread's data block, which `_getptd` returns (and allocates on the
thread's first call), so it stays in guest memory where the original
keeps it (`docs/re/rand.md`). `_getptd`, `_initptd` and the locks
(`_lock`, `_unlock`, `_mtinitlocks`, and `_mtinit`, which makes the
startup thread's block) are in `civ3/crt/mt.cpp`. They are `readable`
(below). The floating-point initialisation (`civ3/crt/fp.cpp`)
writes the x87 control word through the model (`rc::fldcw`), as the
recompiled `fldcw` does, and runs the Pentium FDIV check with the model's
x87 operations, so the x87 registers and status word are the recompiled
code's. The command line and environment (`_setargv`,
`_setenvp`, `_wincmdln`, `__crtGetEnvironmentStringsA`,
`civ3/crt/cmdline.cpp`) allocate their copies in the guest heap in the
original's order.

The rest of the startup is in `civ3/crt/startup.cpp`, the entry
(`WinMainCRTStartup`) among it: `src/main.cpp` starts the entry's address
as before, which with overrides reaches the hand-written entry and with
`-DCIV3_OVERRIDES=OFF` the recompiled one. It takes the original's steps in
the original's order and calls WinMain, then `exit`, which ends the
process. Its `__try` around WinMain is gone with its `__except` (above), but
its frame keeps the original's exception registration, linked into
`fs:[0]`: the frames that later `__try` blocks register below it (the CPU
probes') save that link.
Of their frames, the startup's functions keep only that and the locals
whose addresses they pass (the STARTUPINFO, `_setargv`'s counts), and the
entry calls WinMain below the STARTUPINFO (`readable`, below).

The C runtime's character, conversion and sorting functions (`ctype.cpp`,
`convert.cpp`, `qsort.cpp` and more of `string.cpp` in `civ3/crt/`) show
what else a caller can see (`docs/re/crt.md`):

- Some originals use their own argument slots as variables (`qsort` its
  stack pointers, `shortsort` its first pointer). For a cdecl function those slots are in
  the caller's frame, above the esp it returns with, so the hand-written
  function writes the same values there.
- A function that returns nothing still leaves something in eax, which the
  tester compares: `qsort` and its helpers return what the originals leave.
- The C runtime runs in the C locale only, as nothing in the game changes
  the locale, so the hand-written functions have only that path. They read
  the ctype table in guest memory through its pointer
  (`civ3::globals::_pctype`), not the host's `<cctype>`
  (`civ3/crt/c_locale.h`).
- `qsort` calls the game's comparator with `civ3::call_indirect` in the
  original's order, which decides the order of equal elements. `_itoa`
  calls the recompiled `xtoa` by name.

The C runtime's other number functions (`_itoa`, `atol` and `atoi`,
`docs/re/crt.md`) and its other string and memory functions (`memcpy`,
`memmove`, `strcpy`, `strcat`, `strncat`, `strchr`, `strstr` and `_stricmp`)
keep only what later code reads too. Those that copy as they read
(`strcpy`, `strcat` and `strncat`) follow the originals' loops; `memcpy` and
`memmove`, which are the same code and copy backwards over an overlapping
destination above its source, copy with the host's `memmove` (never the
host's `memcpy`, whose overlapping copies are undefined). `strcpy` jumps into `strcat`'s copy, and `strstr` into
`strchr` for a needle of one character, so each pair is hand-written
together (the recompiler's check allows code shared with a hand-written
function, above). The tester's copies
of `memcpy` and `memmove` hold their switch tables, which some of their jumps
index back from the table's end or past an entry they never take, with the
targets the game's metadata gives (`tools/recomp/tests/README.md`).

The first game code is the integer clamp (`civ3/game/`) and the network
layer's predicates (`civ3/net/`): whether a multiplayer game is on, and
whether this machine hosts it. The predicates read a global of the game's
own, the layer's state from 0 to 6 (`docs/re/multiplayer.md`). The
golden master's benchmark is single player, so it only sees state 0; the
`overrides` suite gives the global all seven states and values outside
them. Most callers reach two of the predicates through one-`jmp` functions,
which keep their recompiled tail call.

The game's own random number generator (`civ3/game/random.cpp`,
`docs/re/rand.md`) is the first thiscall game code and the first with an
x87 result: its step pushes a fraction on the x87 stack, and `rand_int`
multiplies it by the limit with the model's `fmul`, which rounds the
product to the guest's precision control, then truncates it with `_ftol`.
Steam's functions are compiled without optimisation
and GOG's with it, which compute the same. Its tests run under 24-,
53- and 64-bit precision (`precision` in `overrides.toml`); the game
itself runs under 53 bits.

`_ftol` (`civ3/crt/fp.cpp`, `docs/re/crt.md`), the float-to-integer
conversion that MSVC 6 compiles every cast to, is the first override with
an x87 argument: ST(0), which it truncates and pops, with the result in
edx:eax. It is a `CIV3_REGISTERS` function that pops the model's stack
itself (`rc::fpop`) and converts with the model's truncating `fistp`
(`rc::fist_trunc`), so it gives what the recompiled `fistp` gives under the
chop rounding the original sets around it: the integer indefinite for NaNs,
infinities and values outside int64, without the exception flags or an
unmasked exception, which the model does not have. Its
tests (`st0=double`, `cw=rounding`) go through doubles around integers and
the integer limits, denormals, infinities and NaNs under every rounding and
precision control.

The C runtime's file functions, from `fopen`, `fread`, `fwrite`, `fseek`
and `fclose` down to the low-level handles and errno (`civ3/crt/stdio.cpp`,
`stdbuf.cpp`, `lowio.cpp` and `osfhandle.cpp`, `docs/re/crt.md`, "Files and
streams"), carry the game's file I/O: saves, the scenario, text and art
files. Their state stays where the original keeps it, in guest memory: the
streams (`_iob` and those `__piob` points to), their buffers from the guest
heap, and the handle table's blocks. The low-level I/O (`lowio.cpp`, `native`)
works on the platform's files (`platform/file.h`), whose handles the handle
table holds, and its errors are Windows' for errno (`docs/re/crt.md`, "The
handles on the platform"). The buffers the others pass on stay at the
original's places on the stack, and so do the argument slots that `fread`,
`fwrite`, `_read_lk`, `_write_lk`, `_sopen`, `_chsize_lk` and `_flsbuf` use
as variables. They are tested
over an in-memory file system written in guest code, whose stubs of
CreateFileA, ReadFile, WriteFile, SetFilePointer and the others keep
the platform's rules, and which the tester's definitions of the platform's
file API work on too (`tools/recomp/tests/files.py`):
each function from states of a whole "stdio world" (files, a handle table,
streams in every state of buffering), and all of them together in random
call sequences, which note each call's result, errno and a hash of the
streams, the handle table and the files.

The file system's functions (`civ3/crt/fileops.cpp`, `docs/re/crt.md`,
"File system, directory search and time"): `rewind`, `fgets`, `fflush`,
and on the platform's file API `_chmod`, `_mkdir`, `rename`, the directory
search (`_findfirst`, `_findnext`, `_findclose`) and its time conversion
(`__timet_from_ft`, without the local time, which the deterministic mode's
zone makes the same), with `remove` and `_access` of `stdio.cpp`. The tester runs them
over the same in-memory file system, with the deterministic mode's time
zone.

The game's preferences in `conquests.ini` (`civ3/game/prefs.cpp`,
`docs/re/exe-os.md`, 4, #155) read and write a key at a time on the
platform's INI files (`platform/ini.h`), which the HLE's profile functions
are adapters on too. They keep the original's buffers: a value goes into the
buffer the game's pointer gives, the global text reader's line, which the
readers return or parse as the originals' `atoi` does in the C locale, the
only one the game has (`setlocale` is not linked). The
tester's INI file is a table of its file system's. The new-game setup's
reader and writer (#164) go through one table of its keys (name, field,
default, number, bits or text), in the originals' order, which is the same
for both but for the format's key; the key names are host strings, the
values go through the same buffers and the recompiled text reader's field
functions, and the setup is a typed view (`NewGame` in `game.h`).

Where the game's files are (`civ3/game/paths.cpp`, `docs/re/exe-os.md`, 3.1 and 3.2,
#156): the resolver that nearly every file name goes through, the scenario's folder
and the folders of Civilization III and Play the World, fields of the scenario that
recompiled code reads. The resolver builds its candidates on the host and tests each
with the C runtime's `_access`, which takes it in the scenario's result buffer, so the
buffer holds what the original leaves there. The folders keep each release's form, a
real difference (`docs/re/gog.md`, 3.1): Steam's relative ones, and GOG's absolute
ones, which its exe reads from the registry and the hand-written ones take from the
platform's install root. In the tester the scenario is one of its own, with files of
its file system at the candidates' places (`tools/recomp/tests/paths.py`), and its
stubs of the registry answer as the HLE does.

Saved games written and read (`civ3/game/save.cpp`, `docs/re/saves.md`, "Writing and
reading", #157): the save and its size, the load, the check of a save's GUID, the Save
dialog's saver, and the files compressed and decompressed through a temporary
`save<N>.tmp` with the DCL, whose callbacks are native functions that implode and explode
reach by their game entries (`civ3::entries`). The play time and the GUID stay the
original's GetTickCount and CoCreateGuid; the DCL's work buffers are allocated as the
original allocates them, as the heap's later blocks depend on it. What the originals keep
in their frames and nothing reads is dropped: the temporary file's bytes past its name,
the loader's copy of the magic (whose overrun of a file without a NUL in its first 0x100
bytes the hand-written loader does not repeat) and the dialog's dropped strrchr results.
In the tester the files are the stdio world's, saved games of each format among them
(`tools/recomp/tests/saves.py`), and both sides pass implode and explode the copies of
the original callbacks, which the copies of the originals take instead of the game's
entries and the tester's `civ3::entries` names, so that they keep the same pointers; the
hand-written callbacks have tests of their own.

The autosaves (`civ3/game/save.cpp`, `docs/re/saves.md`, "Autosaves", #158): the
autosave, which removes the autosave of the turn `Max Autosaves` turns back by its name
(built from the date, as the original does, without looking at the folder), and the
removal of all of them at a new game's start, which lists the folder with the C
runtime's `_findfirst` and `_findnext` and removes every name: the order of the
platform's listing changes only the order of the removes, and of the find data only the
name is read. The date and the search's pattern and find data stay in guest memory where
the original's frames have them, as their addresses go to the callees. In the tester
the paths are short strings of the states' own with files of the stdio world at them
(`tools/recomp/tests/autosaves.py`), and the date's formatters are stubs; the golden
master's rotation session starts with five autosaves in its overlay and removes the
oldest, and the newgame session removes the same five.

The scenario file read (`civ3/game/biq/scenario_file.cpp`, `docs/re/bic.md`, "Loading and
writing", #159): the load sequence, the loader, VER#'s reset and reader and the sum of a file, on
the C runtime's streams (`ftell` is native now too). The loader reads the sections it inlines
itself and gives the others to their readers (#160, `civ3/include/civ3/game/biq/section_readers.h`),
native functions of the scenario and the stream that it calls directly, and skips a section its
reader leaves where it was. The map's readers (WCHR, WMAP, TILE, CONT,
`civ3/game/biq/map_sections.cpp`) read into the game's map, as the originals do, through its
records' readers, which stay recompiled; CONT's keeps its local landmass in the frame, for the
methods it passes it to. The locals that `fread` fills stay where the original's frame has
them, as a file that ends inside a count leaves the bytes that were there for the count; so do
the sequence's copies of the title, the path, the name and the description, one after another
below the temporary file, which a string without its NUL runs on into. The sequence calls
decompress, the loader and itself from where each release's original does, which differ by a
dword. In the tester the scenario is the section readers' and the files are BIQ files of the
stdio world with the default rules' and conquests.mb (`tools/recomp/tests/scenario_file.py`);
the section readers that the loader calls and the swap of two players are stubs, and so is what
the map's readers call of the map, its tiles and landmasses, whose tiles' methods are callbacks
(`map-tiles`). The golden master's scenario session starts a scenario with a map, units and
players, the only one whose load runs the map's readers.

The scenario file written (`civ3/game/biq/scenario_writer.cpp`, `docs/re/bic.md`, "Loading and
writing", #161): the writer, VER#'s writer and the fifteen section writers it calls
(`civ3/include/civ3/game/biq/section_writers.h`), native, on the C runtime's streams (`fflush` is
native now too). Every save runs the writer, as a saved game holds the scenario. A section is
its tag and count, then each record by its write; the writer writes the rules' sections up to
PRTO, FLAV's tag and RULE itself, as the original inlines them. The tags and counts that
`fwrite` gets the addresses of stay where the originals have them: in the frame, and in an
argument's slot that the original no longer reads (the writer's magic in its path's, a section
writer's count and VER#'s length in their file's). The records' writes (#162) share one shape,
`biq::RecordWriter` (`civ3/include/civ3/game/biq/writer.h`): the length as 0 from the file's
slot, the fields, then the length at its place as the sum of what `fwrite` gave; those that
are hand-written (#247: CTZN, CULT, DIFF, ERAS, ESPN, EXPR, GOOD, TECH, TFRM, WSIZ and VER#;
#248: BLDG, GOVT, RULE, PRTO, RACE and TERR, with their arrays and lists after their counts)
are `native`, each beside its reader (`<record>::write`); FLAV's object (#249,
`civ3/game/biq/flavor.cpp`) writes its count and nested records without a length, and makes
its vector as many flavours as its count first, through the vectors' recompiled methods, as
the original does. The map's WCHR, WMAP, TILE and CONT (#250,
`civ3/game/biq/map_records.cpp`) have the shared shape, WMAP's count of the resources asked of
the map's vtable as the original asks it, and so do the map's objects' SLOC, CITY, UNIT and CLNY
(#251, `civ3/game/biq/map_objects.cpp`, beside their readers), CITY's buildings after their
count; no session runs these eight, as no caller in the game writes the map's sections. GAME's
object and LEAD's records (#252, beside their readers) close the set, GAME's always in the newer
format. The writer and the section writers call every record's write directly (`write_record`
in `scenario_writer.cpp`). In the tester the scenario has every section's count small or
negative, with as many records of random bytes (`biqfile-written`, those with arrays and lists
of their own as their writes' tests make them, a city's buildings and a leader's start units
and techs among them, the GAME and RULE objects' arrays, and FLAV's object), the map a few
landmasses, a lookup of the GOOD count and resources' counts (`map-tiles`), and the section
writers are stubs in the writer's tests.

The scenario in a saved game (`civ3/game/biq/saved_scenario.cpp`, `docs/re/bic.md`, "Loading
and writing", #163): the "BIC " record's write and read, the save that has the writer write
the scenario to `bic__out.tmp` and copies the file into the saved game, the load that copies the
BIQ data out to `bic__in_.tmp` and has the scenario loader (recompiled) load it, and the
removal of both files at the exit, native, on the platform's files (`platform/file.h`) where the
originals call `CreateFileA` and map the files themselves: opened, sized, mapped and closed as
theirs, with the platform's views. Neither the save nor the load removes its file, as in the
original: each stays in the game's folder, the overlay's, until the scenario's destructor at
the exit (or its constructor at the next start). The masks the writer and the loader get stay
where the originals' frames have them. In the tester the temporary files are the stdio world's,
there or not, read-only or directories (`biqfile-in-name`, `biqfile-out-name`), the save's
scenario is the writer's (`biqfile-written`), and the load's has a size around its file's
capacity (`biqfile-embedded`); the scenario loader is a stub, as are the save and the load in
the record's tests.

The campaigns' record and the high scores (`civ3/game/hall_of_fame.cpp`,
`docs/re/exe-os.md`, 3.9, #165): the record's constructor (before WinMain), its
create from the folder of Conquests!' scenarios, its reload, a campaign's win, the
Campaigns screen's set-up, and the high scores' write at a game's end and read for
the Hall of Fame, `native`, on the mapped file and the C runtime's streams; the
create lists the folder with the platform's directory search, as the original
does with FindFirstFileA. The record's virtual methods, which write and read its
DataIO records, its vector's methods, the screens' functions, fprintf and fscanf
stay recompiled. The originals' locals whose addresses go to the callees (the
entries, the mapped files, the text reader, the surface, fscanf's targets) stay
where their frames have them, and the calls go from their depths, which differ
by a dword or two in GOG's create and high scores. In the tester the record's
virtual methods are callbacks, its read one that fills a few entries, its
vector a few real entries, the files the stdio world's (the record's file, the
scenarios a listing finds, Labels.txt, HighScores.cv3), and the screens'
functions stubs; the high scores' write writes its line into the world's file
through the copies of fprintf and fclose, so that the file's bytes are compared
(`tools/recomp/tests/hall_of_fame.py`). The golden master's campaign session wins
a campaign, and every session starts with an empty record, which the
constructor makes anew, and an empty Hall of Fame; `golden.sh` hashes both files
where a session leaves them.

The scenario list (`civ3/game/scenario_list.cpp`, `docs/re/exe-os.md`, 3.5,
#166): the fill of the scenario screen's three name lists from the folders, the
list box's set-up from them with Latest Scenario selected, its choice of a file,
and the search of Conquests!' folder for the Campaigns screen's Next button,
`native`, on the platform's directory search, as the originals list the folders
with FindFirstFileA. Of the find data the lists' add reads the name, through the
list's own field, which points where the originals' frames have the data's
cFileName; the attributes tell the directories, which are left out. The lists'
add, sort and constructor, the list box's and its window's methods and the
scenario's load for a file's description stay recompiled; the cursor's moves,
which the originals inline or call, are the view's. In the tester the lists are
empty, or filled as the fill leaves them with the world's names, their vtable of
copies of the game's item fill and free, the files the listings find the stdio
world's, whose listing matches a pattern's last component only, Latest Scenario
the preferences' table's, and the list box's methods stubs
(`tools/recomp/tests/scenario_list.py`). The golden master's scenariolist session
opens Load Scenario, chooses a file of each of the three games' folders, and
starts Earth (Standard).bic from Latest Scenario.

What the game asks of its install and the files it sees to at its start
(`civ3/game/install.cpp`, `docs/re/exe-os.md`, 1.4 and 2, #167 and #168): whether it is
a minimal install, which the original reads from the registry and the hand-written
one says it never is, and the start-up's folders, language, labels and fonts,
`native`. The folders and the stale font file go through the C runtime's `_mkdir`,
`_chmod` and `remove`, on the platform, which leave errno as the originals' do (the
tester logs the thread data's imports that set it). The text reader, the labels, the
popups' defaults, the palette and the font table stay recompiled. In the tester the
folders and the font file are files of the stdio world, or not, the labels' table has
OK and Cancel at both releases' offsets, and the rest are stubs
(`tools/recomp/tests/startup.py`).

The engine's Windows file box (`civ3/engine/file_dialog.cpp`, `docs/re/exe-os.md`, 3.6,
#170), which the Save and Load screens show where conquests.ini has WindowsFileBox, is
`native` on the platform's file dialogs (`platform/dialog.h`), SDL3's, in the place of
Windows' common dialogs. A dialog may choose a file anywhere: the guest names the host's
files outside the install below `Z:\` for the host's root, as Wine does (on Windows, at
their own paths), and writes there go to the host's files, the overlay applying only to
the install (`platform/vfs.h`). Scripted sessions answer the dialogs with the `dialog`
command. In the tester GetSaveFileNameA, GetOpenFileNameA and the tester's definition
of the platform's dialog give the same answer (`tools/recomp/tests/file_dialog.py`).

The map's coordinate and tile helpers (`civ3/game/map.cpp`,
`docs/re/map.md`), the game's most called functions, are the first that
work through typed views (below): the map's width, height, wrap flags and
tiles. The `overrides` suite gives them maps of edge sizes, flags and tile
counts, with coordinates and indices around them.

The engine's memory arena and `operator new(size, arena)`
(`civ3/engine/memory.cpp`, `docs/re/engine.md`) serve objects all over
the game, and Steam's wrappers of `malloc`, `realloc`, `free` and `strcat`
go with them (GOG's compiler inlined those). They are `readable`. Where
the arena cannot grow, they show its message and call `exit`; GOG's builds
the message with inlined string instructions and passes `_itoa` a buffer of
its frame, which stays where the original has it. The `overrides` suite gives
them arenas of edge sizes and flags, with sizes around their free bytes,
and a `realloc` that fails in some states.

PKWARE's Data Compression Library, which compresses the saves and
scenarios (`civ3/dcl/dcl.cpp`, `docs/re/dcl.md`), is the first library
hand-written whole: `implode`, `explode` and the `crc32` that the game's
callbacks run are the overrides, which are `readable` and keep none of
their frames, and the library's other functions are C++ functions of the
file that keep the frames of the originals, whose return addresses are
their offsets from `crc32` (the code is the same in both releases). The library keeps all of its state in the caller's work
buffer, which the code reads and writes through typed views
(`civ3/include/civ3/dcl/dcl.h`) as the original does, so that the heap
holds the same bytes afterwards. StormLib's `pklib`, a reconstruction of
it, is not used: its state holds host pointers and is laid out otherwise
on 64-bit hosts, and the game's callbacks run on the guest stack below the
library's frames, which only code that follows the original's machine
code keeps (`docs/re/dcl.md`). Their test is the `overrides` suite's
dcl test (`test = "dcl"` in `overrides.toml`): the callbacks stream data
that random states of the arguments could not make, the compressed saves
and scenarios of both installs among it.

The engine's FLC decoder (`civ3/engine/flc.cpp`, `docs/re/engine.md`,
"FLC animations") reads the animations' files and decodes their frames into
jgl's sprites: the FLC's constructor, open and close, the functions open
calls to load and index the file, the frame decoder, the chunk dispatcher
and its handlers. It keeps the original's quirks (COLOR_64 palettes not
scaled to 8 bits, DELTA_FLI chunks ignored, frames written without the
sprite's pitch) and works on the engine's objects through their vtables
(the sprites, the palettes, the mapped file) and through recompiled
functions (the player's setup, the palette list's `add` in Steam), whose
code runs on the decoder's stack: so the functions are `readable`, with
what GOG's compiler inlined (the list's `add` among it, and the palette
copy's SSE2 path, `docs/re/gog.md`, 3.3). Its test is the `overrides` suite's flc test
(`test = "flc"`): a world of guest objects and stubs around the FLC, in
which a driver opens and decodes every FLC of both installs frame by
frame, and made-up and corrupt ones (`tools/recomp/tests/README.md`).
The tester copies the dispatcher's switch table with it.

How the engine finds and reads its files (`civ3/engine/files.cpp`,
`docs/re/engine.md`, "Text files, search paths and mapped files"): the
search path, the mapped file, and the text reader, whose
open finds a `#KEY` section of a text file and whose read_line gives its
lines, trimmed, with the string functions that trim them and the thunks of
the global reader that the static constructors use before WinMain. Players'
mods depend on these files parsing exactly as before, so the reader keeps
every quirk: the prefix comparison of names, lines split at 0x1fe bytes,
the trim that reads before the buffer of an empty line, the search that
goes round only for a file open already or a key whose offset the key
indexes give, and Steam's open that reads its locals back from its frame,
where a long key runs into them. They read
through the hand-written C runtime's streams, and the search path and the
mapped file work on the platform's files (`platform/file.h`): the search path
asks whether a file is there, and the mapped file reads the file whole into
a view of the platform's, which for a file it makes it writes back when it
closes, with no file mapping of its own (#154). The mapped file's methods are
`native`; the others are `readable`: Steam's open keeps its locals in its
frame for the long key, and GOG's the key's buffer, where the originals have
them.
Their test
is the `overrides` suite's text test (`test = "text"`): the C runtime's
streams over the in-memory file system, with every text file of both
installs and their scenarios read whole and searched for its keys, and
made-up files for the edge cases (`tools/recomp/tests/README.md`).

The engine's PCX decoders (`civ3/engine/pcx.cpp`, `docs/re/engine.md`, "PCX
images") decode the game's 8-bit PCX art into the engine's surfaces: the
front end, which skips the files' optional prefix and picks a decoder, and
the decoders into 8 and 16 bits, with the dotted lines that the engine
draws on the same surfaces. They work on jgl's surfaces and palettes
through their vtables and call the engine's small methods, recompiled in
Steam and inlined in GOG. They are `readable`: of their frames they keep
the decoders' header copies, the colours that the 8-bit decoder loads and the
locals after them that its palette's load reads, where the originals have
them. Steam's 8-bit decoder restores ebx, esi and edi from
where it saves them, which palette entries -27 to -29 write over, as the
original does. The 16-bit decoder's palette lookup is the original's, through a
table that its own local palette never has, which would read the guest's
page 0; the golden master's sessions decode into 8 bits only. Its test is
the `overrides` suite's pcx test (`test = "pcx"`): a world of guest
objects and stubs around the decoders, in which a driver decodes every PCX
of both installs through the front end, into 8 bits or 16, and made-up,
malformed and cut files, and draws lines around and across the clip RECT
(`tools/recomp/tests/README.md`).

The engine's surface (`civ3/engine/surface.cpp`, `docs/re/engine.md`, "The
engine's surface"), which holds one of jgl's surfaces, and its PCX reader,
through which the game loads most of its art: the constructor, the
destructors and release, the making of the jgl surface through jgl's
object (`surface_init`, and `surface_create`, which the decoders call), and
the reader, which maps the file, gives the decoders the palette that its
flags pick (the surface's own, a new one of the engine's palette list or the
one it is given) and has the jgl surface take it. The surface owns its jgl
surface and its own palette, which release lets go of, but for the palette
while `surface_create` is making the jgl surface, so a second read replaces
the jgl surface and keeps the palette. Allocations go through the
hand-written heap in the original's order. The functions are `readable`.
Its test is the pcx test's: the world gains jgl's object and
the delegate, the palette list and the mapped file's file, which a file
system of the tester's holds, found by its whole name, and the states read
every PCX of both installs through the reader with each palette mode, and
run the surface's methods and the reader's failures
(`tools/recomp/tests/README.md`).

The helpers that the compiler calls on its own (`civ3/crt/helpers.cpp`,
`docs/re/crt.md`, "Compiler helpers") are the iterators that construct and
destroy arrays of objects and the stack probe `_chkstk`. The
iterators are stdcall functions (`CIV3_STDCALL`) that call each element's
constructor or destructor, the destructors from the last element to the
first. They leave out their `__try` and its `__finally`, which destroys
what was built only when a constructor throws, which guest exceptions
never do. `_chkstk` returns with esp lowered by the
size it is asked for, its return address moved to the new top, so its body
sets esp itself (`CIV3_ESP`, whose wrapper pops nothing); it reads the
pages it touches as the original does, and its callers' stack depths are
followed by its first bytes in the image (`tools/recomp/stack.py`), which
the override does not change. The tester gives the iterators arrays of 0 to 40
elements, also of sizes that are not multiples of 4, with constructors and
destructors that log ecx at each call, and `_chkstk` sizes around a page
and as large as its stack holds or larger.

The C runtime's start and end tables (`civ3/crt/onexit.cpp`,
`docs/re/crt.md`, "The end"): `_initterm`, which runs the C initialisers and
the 244 C++ static constructors at startup, and the atexit table, which
those constructors fill with their destructors. The table stays in the
guest heap, grown with `realloc` and `_msize` as the original grows it, so
later blocks land where they do in the original; the functions in the
initialisers' tables are guest code, called through `civ3::call_indirect`.
They are `readable`. `exit` and the
runtime errors stay recompiled: the process ends in the imported
`ExitProcess`, which the HLE never returns from (`rc::process_exit` ends
the host process without unwinding the host's stack), so the hand-written
code that calls them traps after the call, as after any call that cannot
return. The tester's
`overrides` suite keeps stubbing `exit`, `_exit`, `fast_error_exit` and
`_amsg_exit` for their callers' tests: it builds `civ3/` with weak
definitions, so that the stubs take their names, and each hand-written
function's own tests call it as `civ3_tested_<name>`, an entry that the
tester's build of `override.h`'s macros adds (`CIV3_TESTER`).

The C runtime's code page tables (`civ3/crt/mbctype.cpp`) and its wrappers of
Windows' national language support (`civ3/crt/nls.cpp`, `docs/re/crt.md`,
"Code pages, national language support and the environment") run at startup: `_setmbcp` sets up `_mbctype` for the code
page GetACP reports, and asks `__crtGetStringTypeA` and `__crtLCMapStringA`
for each byte's case. The wrappers allocate their buffers with `_alloca` in
a `__try` whose `__except` only a stack overflow enters; the hand-written
functions leave the `__try` out (above), and with it the exception
registration, of which later code reads nothing. `getSystemCP` tail-jumps to GetACP: it
calls the import with esp at its own return address, so that the import
returns as if called by `getSystemCP`'s caller. Their tests run over stubs of the code page and national
language functions that convert and copy the strings, classify them and
compare them without ASCII case, give code pages of one byte and of two
(GetCPInfo's lead bytes), and fail now and then.

The serialisation base class, DataIO (`civ3/engine/dataio.cpp`,
`docs/re/saves.md`, "Records"), writes and reads every record of a saved
game and of a scenario: its constructor and destructor, `set_block`, the
record's `write` and `read`, `serialize`, which calls them through the
vtable, the record's size and the error message box. They work on the
objects through the DataIO view (`civ3/include/civ3/engine/dataio.h`) and
are `readable`: of the original's frames they keep the error's buffer,
which `sprintf` fills in the frame. A record copies as `rep movsd` and `rep movsb` do, forwards,
which differs from `memmove` only where the destination is
above an overlapping source. Their tests give DataIO objects of edge sizes,
with and without a block, and records of their FOURCC or another, shorter,
longer and overlapping the block; the tester stubs `sprintf`, whose call the
call log keeps.

The C runtime's heap (`civ3/crt/heap.cpp`, `docs/re/crt.md`, "The heap"):
`operator new` and `delete`, `malloc`, `calloc`, `realloc`, `free` and
`_msize`, through which everything the game allocates goes. The golden
master hashes guest memory, and the game may read what a reused block still
holds, so the heap keeps the original's algorithms and its bookkeeping in
guest memory, where every block lands where it lands in the original:
Steam's small-block heap, of regions reserved and groups committed with
VirtualAlloc, with typed views of its region headers, regions, groups and
blocks (`civ3/include/civ3/crt/heap.h`), and blocks above its threshold
from the process heap, which the HLE's HeapAlloc serves. GOG's runtime
chooses its heap at startup by the Windows version, and the HLE's Windows
XP gets the process heap alone: its small-block heaps never run, and the
hand-written functions keep only the process heap's paths, with a trap in
`_heap_init` should that choice ever change. The functions are
`readable`, and keep values in their argument slots where the originals
do. Their test is the `overrides` suite's
heap test (`test = "heap"`): random and made-up sequences of calls over a
heap of its own, with stubs of the heap's imports, compared after every
call (`tools/recomp/tests/README.md`).

The C runtime's formatted output and input (`civ3/crt/output.cpp`,
`input.cpp`, `cvt.cpp` and `ld12.cpp`, `docs/re/crt.md`, "Formatted output
and input"): `sprintf` and `sscanf`, their engines `_output` and `_input`,
the conversion of text to doubles, and the 12-byte arithmetic it is made
of. MSVC 6 formats
differently from the hosts' C libraries (three-digit exponents, 17
significant digits and zeros after them, `1.#INF` and `-1.#IND`, `%p` as
eight upper-case digits, `_vsnprintf`'s -1 without a terminator), so
nothing here calls the host's printf, strtod or `std::to_chars`: the
numbers read come from `__strgtold12` with its tables of powers of ten, as
in the original, and the conversions of doubles to text stay recompiled. The
arguments are the guest's va_list, which the engines walk in guest memory.
The floating-point conversions are reached only through `_cfltcvt_tab`,
which `_cfltcvt_init` fills, and are called through it with
`civ3::call_indirect`. Their tests make formats of MSVC 6's syntax with
arguments to match, and scanf's input, beginning with the formats the game
passes, and give `_cfltcvt_tab` the copies of the conversions
(`tools/recomp/tests/README.md`).

GOG's `write_multi_char` shares its code with an entry that the function
discovery took from a code-pointer scan: two units of the UTF-16 text
L"hostname" read as 0x0065006D, an address inside it. The scan now takes
dwords of UTF-16 text next to more of it for text (`cfg.py`, `_wide_printable`),
as it already did for ASCII text, which drops that entry and two more like
it (Steam's 0x0065006C, GOG's 0x00620069), none of which anything calls.

### Dropped libraries

Statically linked third-party code that the game doesn't need is dropped rather than
rewritten (`docs/ROADMAP.md`, goal 1): Intel's CPU-info library (#86) and the GameSpy
SDK (#87). `tools/recomp/data/areas.toml` lists each with its issue and its entries,
and its code where that is not just what the entries reach (GameSpy's has code that
nothing reaches, and GOG's is in runs between the game's objects). `civ3/libs/`
hand-writes each entry that game code reaches as what the original does on Windows
today, without the library's work, and the entries that only a test that never
passes reaches (GameSpy's behind a peer that never connects) are `unreachable` in
`areas.toml`, for which the recompiler emits a body that traps: the CPU-info library's entry returns what the original
returns, and keeps only its two calls of `Sleep(0)`, as each advances the
deterministic mode's virtual clock, which saved games' play time is read from
(`docs/re/exe-os.md`, section 11); GameSpy's entries fail to connect as the
original does without GameSpy's servers (`docs/re/multiplayer.md`). An entry has
`dropped = true` in `overrides.toml`, and the recompiler (`tools/recomp/libraries.py`):

- leaves out the library's other functions once each of its entries has it or is
  `unreachable`: what the entries reach by calls, tail jumps and the code addresses
  they take, short of the C runtime, or its code. It refuses a library that code outside it calls past its entries, or whose
  functions' addresses that code takes;
- writes the library's `output` in `areas.toml`, what its original code writes that
  the game doesn't need, to the module's descriptor (`rc::ModuleDesc::unhashed`),
  with hand-written code or without. The golden master's state hash takes those bytes
  for zeros, as they are where the library doesn't run, so the hashes of a build that
  drops it and of one that runs it (`-DCIV3_OVERRIDES=OFF`) can be compared. A list of
  addresses hides a difference there, as "What a hand-written function keeps" says,
  but nothing else refers to them.

The scan of the drives for the game's CD (#167, `docs/re/exe-os.md`, 2) is in
`areas.toml` the same way, an entry nothing reaches and nothing else: only the
original's `min_install` reaches it, which reads the registry's `Min_Install`, and the
hand-written one (`civ3/game/install.cpp`) says the install is never a minimal one.

The tester doesn't call such an entry, as it doesn't do the original's work; the
golden master's saved games check it, as the roadmap says of online-service code. The
recompiler, runtime and HLE keep what the libraries' code needs (`cpuid`, `rdtsc`,
SSE forms, Winsock), as the build without hand-written code still runs it.

### Exceptions

Guest exceptions are fatal: the runtime never dispatches one, and the
HLE's `RaiseException` reports what was raised and traps, as does
`RtlUnwind` (issue #47). The original game catches nothing it throws, so
an uncaught throw ends it either way; real dispatch (walking `fs:[0]`,
unwinding, the C++ runtime's handlers on top) is only worth writing if a
throw that is meant to be caught turns up.

The evidence, from both releases' `FuncInfo` records (566 in Steam's exe,
554 in GOG's, each the operand of a stub that jumps to
`__CxxFrameHandler`): there is one try block, `basic_string::_Copy`'s
`catch(...)` (Steam 0x00428110, GOG 0x004269e0), and its `try` holds only
a call of `operator new`, which cannot throw: MSVC 6's returns null when
the allocation fails, and nothing sets a new handler (`docs/re/crt.md`,
"The heap"). Every other record only unwinds (destructors). The throws,
Steam's 15 call sites of `_CxxThrowException` and GOG's 12:

| What is thrown | Steam (function: call site) | GOG | Where |
|---|---|---|---|
| `out_of_range("invalid vector<T> subscript")` | 0x00427620: 0x004276f4, 0x004f6b20: 0x004f6bf4, 0x00500930: 0x00500a04, 0x00583ba0: 0x00583c74, 0x005840b0: 0x00584184, 0x00599680: 0x00599754, 0x005c0ea0: 0x005c0f5d | 0x00425ee0, 0x004edbe0, 0x004f72e0, 0x00576cd0, 0x005771d0, 0x0058c250, 0x005b2590 | the standard library's `_Xran` and `at` copies |
| a copy of a `logic_error` or an `out_of_range` | 0x00427870: 0x00427887, 0x004278e0: 0x004278f7 | 0x00426130, 0x004261c0 | `_Doraise`, the third slot of their vtables, which nothing calls directly |
| `int -1` | 0x0049f170: 0x0049f183 | 0x004997f0 | `_Xlen`: a string too long |
| `int -1` | 0x004a2670: 0x004a26a1, 0x004a2830: 0x004a28ad, 0x004a28ed | none | Steam's lobby events and threads: CreateEventA or CreateThread failed |
| `int 1`, `int 0` | 0x00537150: 0x00537209, 0x00537750: 0x005377ad | 0x0052ccc0, 0x0052d2c0 | the scenario loader (0x005a1ab0, GOG 0x00594290): a section's version is not 1 |

None of them is caught: the exception reaches the C runtime's filter
around WinMain (`_XcptFilter`, which passes on codes it does not know),
then its unhandled-exception filter, which calls `terminate()`. The
HLE reports the thrown type (from the ThrowInfo's first catchable type)
and, for an `int`, its value, or for an `exception`, its message.

So none of the C++ runtime is hand-written. `_CxxThrowException`, which
builds the exception record and calls `RaiseException`, and the members of
`exception` and `type_info` (`docs/re/crt.md`, "C++ exceptions") run only
on the way to a fatal throw, and stay recompiled. The handlers, unwinders and filters (`__CxxFrameHandler` and what it calls,
`_except_handler3`, `__global_unwind2`, `__local_unwind2`, the array
iterators' `__ArrayUnwind`, `__CxxUnhandledExceptionFilter`, `terminate`)
are unreachable and stay recompiled: they switch `fs:[0]` frames, call
funclets with another function's ebp, take register arguments and jump
without returning, which an override cannot do, and none of it can run.
Hand-written functions with a `__try` leave it out but keep their
exception registrations (above).

### Typed views of game structures

Game code works with structures: the map, cities, units, the rules data. Hand-written
code sees them through typed views (`civ3/include/civ3/view.h`), so that it reads
`map.width()`, not `rc::rd32(c.mem, map + 0x168)`. Guest memory stays what it is
elsewhere: bytewise little-endian, with no unaligned host access and no
`reinterpret_cast` of guest memory to a structure.

- **Views.** A view is a handle, a guest address and `c.mem`: `Map map(c, civ3::globals::map)`.
  It holds no global, so the code runs in the tester as in the game, and views copy,
  compare (`==`, by address) and test (`if (city)`) like pointers.
- **Fields** are member functions that return proxies: `map.width()` is a `Field<int32_t>`,
  which converts to the value (`get()`), and `= v`, `+=`, `-=`, `*=`, `&=`, `|=`, `^=`,
  `++` and `--` write it. Integer arithmetic wraps, as the original's; division and shifts
  are written out, so that the code says what a zero divisor or a large count does. Floats
  and doubles are read and written as the x87 model's (`rc::rdf32`, `rc::wrf64`), so
  ARM64's NaN model is kept; they have no arithmetic here, as the original's goes through
  the x87 and its precision control. Assigning one proxy to another assigns the value and
  never rebinds. Fields aren't data members, which would need storage per field per view,
  or to recover the view from `this` with `offsetof`, which is undefined behaviour.
- **Other fields.** A pointer (`gaddr<V>` in a layout) is a `Ptr<V>`, whose `*`, `->` and
  `[i]` are what it points to, as a C pointer's, and whose `get()` is the address it holds;
  so an array behind a pointer, such as the map's tile pointers, is indexed through it
  (`map.tiles()[i]`). A fixed array is an `Array<P, N>`, with the element size taken from
  the proxy, and a structure in place (`embed<V>`) is its view, returned `const`, so that
  assigning to it, which would rebind a temporary, does not compile. `char[N]` is a
  `Text<N>`: a `std::string_view` up to the NUL, and `set()`, which copies and pads like
  the original's `strncpy`. A pointer to a structure that has no layout yet (a view only
  declared) can be declared and its address read.
- **One `Layout` struct per structure is the one declaration of its layout.** It is a
  plain struct with explicit padding, `static_assert`ed field by field against the
  documented offsets (`offsetof`) and in size. No code reads memory through it. It is
  what the view's accessors are derived from, by one `CIV3_FIELDS(name, ...)` of its fields; the type
  to cast to in a debugger; and the real structure once no recompiled code is left.
  MSVC 6 aligns fields naturally, as the hosts' compilers do, and the asserts catch any
  difference.
- **Releases.** Field offsets differ between the releases in some structures (`docs/re/gog.md`).
  They are chosen at compile time inside the layout, with `off(steam, gog)` for a pad or
  an array size, or `#ifdef CIV3_RELEASE_GOG` for a field or pad one release lacks, so
  the view and the code that uses it are the same for both. The hand-written code's target defines `CIV3_RELEASE_STEAM` or
  `CIV3_RELEASE_GOG`, as does the tester's build of it. Only the layouts and `view.h` use
  them: function bodies never test the release, and `tools/tests/releases.py` (the
  `release_branches` test) rejects `off()`, `release_is_gog` and the macros elsewhere in
  `civ3/` but for its reviewed exceptions (#259). A text label's offset that differs is
  one of `civ3/include/civ3/game/labels.h`; a frame's layout is one for both releases.
- **C++ classes** are declared flat, as MSVC laid them out: the vfptr and any vbptr are
  `uint32_t` fields, never C++ inheritance in a layout. A view's `call_virtual(c, slot,
  {args})` calls through the vtable as `civ3::call_virtual` does. Bitfields are the
  containing integer with named masks, as the machine code tests them.
- **Copying a structure in and out** (`std::memcpy` of its bytes into a host struct) is
  allowed only as a local idiom for tiny value structures (a RECT, a file's record
  header) within one function with no guest call in between. It is never how a game
  object is represented.

Two rules for code that uses views:

- No `auto` deduced from a field: `auto h = map.height();` holds a proxy, a reference into
  guest memory that later writes show through, and would quietly change meaning once the
  views become real structs. Write the type (`const int32_t h = map.height();`), or use
  `.get()`.
- Use `.get()` where a proxy meets varargs (`printf`), template deduction (`std::min`, `?:`
  with mixed types) or a `T&` parameter. Nor use `std::swap` or the standard algorithms on
  proxies: they copy through temporaries, which would be proxies too. `swap(a, b)`, found by
  argument-dependent lookup, exchanges two fields' values.

The structures live in one header per subsystem next to the hand-written code
(`civ3/include/civ3/game/map.h`, `engine/dataio.h`), and each is documented in `docs/re/`
(`map.md`, `bic.md`, `saves.md`, `units.md`, `cities.md`, `players.md`), with the
evidence for each field. They declare the map's fields that its coordinate helpers use
(`civ3/game/map.cpp`), the saved game's and the scenario's file headers, the serialisation
base class that every saved object derives from, the game and scenario objects as far as
their loaders read them, and the objects that game logic works on: tiles (`map.h`),
units (`unit.h`), cities and their citizens (`city.h`), the animation that units and cities
hold (`engine/animation.h`), the players (`player.h`), the
game's lists of objects by id (`id_list.h`) and every section's record of the scenario
(`biq/`). The classes among them declare their vtables' slots as enums. Their
constructors and saved records' read, write and size, and the scenario records' readers
and resizes, are hand-written, and their docs say what is not. Each global object has an
accessor (`the_map(c)`, `the_game(c)`, `the_scenario(c)`, `the_players(c)`,
`the_unit_list(c)`, `the_city_list(c)`) from its `[globals]` name, and a list's objects
are found by id the game's way (`find_unit(list, id)`, `find_city(list, id)`). A layout that declares a structure only up to its last known field
says `static constexpr bool partial = true;` and asserts its size as at most the
structure's: an array of it does not compile, as its size is not the structure's stride,
and another layout embeds it only as its last field. Once the shape has settled, the same
code is to be generated from a schema next to `overrides.toml`, which can also write the
`docs/re/` tables and the tester's state kinds.

`ctest`'s `view_test_steam` and `view_test_gog` check the views on a small guest memory,
with every field unaligned on the host, and compile the game's layouts for both releases
whatever the build's own (`civ3/test/view_test.cpp`); the `_arm64_paths` variants do the
same with ARM64's NaN code paths. In gdb, `source
tools/gdb/civ3_views.py` prints a proxy as the value it refers to and a view as its
layout's fields in guest memory; by hand, `p *(civ3::MapLayout *)(map.mem + map.addr)`.

### Levels of hand-written code

A hand-written function replaces the recompiled one, but it can still be little easier
to read than it: one that keeps the original's frame, registers and return addresses
is a transcription. So each one in
`civ3/overrides.toml` has a `level`, which the recompiler requires of every
hand-written function and refuses on a recompiled one:

| Level | The code | What it still keeps of the original |
|---|---|---|
| `faithful` | the frame and locals in guest memory (`civ3::push`), register by register where the original is | the frame, the scratch registers, the return addresses its calls push |
| `readable` | C++ locals, plain control flow, typed views; in guest memory only the locals whose addresses it passes on | its results, its writes to guest memory (the argument slots the original uses as variables among them), its calls in order with their arguments, and only the frame bytes and the parts of ecx and edx that `tools/recomp/data/kept.json` lists for it ("What a hand-written function keeps") |
| `native` | a C++ signature (views, integers, `bool`, guest pointers) that hand-written callers call directly (#83, "Native functions") | the guest ABI only in the adapter that recompiled callers and indirect calls use |

A function moves up to `readable` when it keeps only what the next section says it has
to, and to `native` when it also has a C++ signature ("Native functions" below): the
map's coordinate and tile helpers, the random generator's constructor and the C
runtime's functions that hand-written code outside `civ3/crt/` calls are. A
function's level is the lowest that describes its code. No override of the game's is
`faithful` any more; the DCL's internal functions, which are not overrides, are
written that way (`docs/re/dcl.md`). The level says how the code is written, not what
the tester compares: it compares every function by its `keeps`.

### Native functions

A `native` function (#84) is a C++ function in a namespace, with C++ parameters and
result, which hand-written callers call directly. Only its adapter, `civ3_<name>`, has
the guest ABI, and recompiled callers, indirect calls and the tester reach the function
through the adapter. `civ3/include/civ3/native.h` has the mechanism:

```cpp
// civ3/include/civ3/game/map.h
namespace civ3::map {
Tile tile(rc::Cpu& c, Map map, int32_t index);
}
CIV3_NATIVE(thiscall, civ3::map::tile, map_tile);  // the guest convention, and overrides.toml's name

// civ3/game/map.cpp
CIV3_ADAPTER(map_tile, civ3::map::tile);           // civ3_map_tile, for overrides.toml's map_tile

// a hand-written caller
const Tile t = civ3::direct<civ3::map::tile>(c, map, index);
```

- **Adapters are templates**, not generated by the recompiler. They are deduced from the
  C++ signature and the convention that `CIV3_NATIVE` declares next to it, so the types
  are written only once, in C++. The adapter reads each parameter from ecx (`this`) or
  its stack slot and converts it: an integer or an enum keeps the low bytes, `bool` is
  the low byte, as MSVC tests one, a view is the structure at the address and a `gaddr`
  is the address. Then it
  calls the function, puts the result where the convention puts it (eax, edx:eax for 64
  bits, ST(0) for a double) and pops what the original's `ret` pops. `overrides.toml`
  keeps its `args`, which are the tester's argument kinds, not C++ types.
- **The first parameter is `rc::Cpu& c`.** The function works on guest memory and calls
  recompiled code through it, and it runs with c.esp at a return address, whether it is
  reached through its adapter or directly. So it keeps what a `readable` function
  keeps, in the same places: the locals whose addresses it passes on, and the registers
  its callers read (`map::wrap_y` still sets ecx and edx as the original's paths leave
  them).
- **A direct call is a call through the guest stack.** `civ3::direct<fn>(c, args...)`
  writes the stack arguments and a return address where a call pushes them, below
  c.esp (`civ3::direct_at<fn>(c, depth, args...)` below a local whose address the
  caller passes on, as `civ3::call_at`), and sets ecx to `this` for thiscall. Then it
  calls the function as C++ and returns its result as C++, which it also leaves in eax
  (edx:eax for 64 bits) as the adapter does. A switch from `civ3::call` or
  `civ3::call_method` to `civ3::direct` changes no guest byte and no register: the map
  helpers leave the upper halves of ecx and edx that their callers read either way. A
  function without a result leaves eax as its code leaves it, and callers that pass
  that on read `c.eax` (operator delete's, which free's path sets).
- **In the tester a direct call goes through the adapter**, `civ3_<name>`, which
  `CIV3_NATIVE` names: there a stub takes the place of a function that needs the rest
  of the process (the allocator and the array iterators, `gen_overrides.STUBS`), and a
  planted bug the place of the function it is planted in, for its callers as for its
  own tests. The adapter leaves the call as a direct call does, so the two paths give
  the same state. The coverage build counts direct calls as calls of the adapter.
- **Exceptions and `longjmp`** need nothing new. A direct call is a C++ call, as
  `civ3::call` is: guest exceptions are fatal ("Exceptions" above), and `rc::Resume` and
  `rc::Return` unwind through a native function as they unwind through any hand-written
  one. The exe has no `setjmp` (only jgl's libpng does), and the recompiler refuses an
  override with a `setjmp` return.
- **Parameter types.** Game objects are views, integers are the original's widths,
  `bool` is used only where the original's eax is 0 or 1 (`map::in_bounds`), and a view
  is returned by its address. A guest string or buffer stays a guest address, not a host
  pointer, because a recompiled callee needs the address: a `gaddr<T>`
  (`civ3/view.h`), the layouts' guest pointer, with `const` for what the function only
  reads (`gaddr<const char>` for a C string, `gaddr<void>` for bytes, `gaddr<CrtFile>`
  for a stream), which converts from a `uint32_t` address and gives it back as `.addr`.
  `std::string_view` is allowed only for read-only input that never goes back to the
  guest. A guest function's address (a constructor that an iterator calls) is a
  `uint32_t`. A structure that the original passes by value is a `by_value<V>`: its
  bytes take its dwords of the argument slots, and the function sees the view `in`
  at their place, its own copy, as the original does; a hand-written caller passes
  the view of the structure, which `civ3::direct` copies there (the new game's
  start takes the custom leader so). The adapter takes no other parameter of more
  than one dword, so `sprintf`, whose arguments after the format are a guest
  va_list that the formatting walks in guest memory, keeps its guest ABI
  (`civ3/crt/output.cpp`).
- **Overrides that only hand-written code calls** keep their address in
  `overrides.toml` as the link to the original, and their adapter only for the dispatch
  table. None of today's does: recompiled code calls all of them.

The self-check's planted bugs in native functions are native functions with adapters
too, so it checks the adapters' conversions.

Hand-written callers of the C runtime's string, memory and character functions call
the host's C library instead (#102): such as `std::memset`, `std::strchr` and
`strcasecmp`, and the typed views' `Text::set` (the original's `strncpy(field, s, N -
1); field[N - 1] = 0`) and `Text::strncpy`. For the arguments these callers pass (the
C locale, strings that don't overlap, comparisons only tested for zero, `_itoa` in
decimal) they do what the runtime's do; what the original's calls leave on the stack
only don't-care reads read. Those runtime functions are `readable` again, with their
guest ABI, for recompiled callers. The heap, the streams (which go through the HLE's
file system and the runtime's `FILE` in guest memory), `_ftol` (the x87 stack, and
its edx, which callers read), the array iterators (which call guest constructors)
and `sprintf` stay the original's, called with `civ3::direct`.

### What a hand-written function keeps

What a function leaves below its esp and in ecx and edx is read later: by
uninitialised locals and slots that `push ecx` reserves in code that runs later on
the same stack, and by callers (`docs/re/stack.md`). The stack audit and
`registers.py` find those reads, and the stack audit's poison experiment what they
change: of the dead stack, only the bytes that a stack temporary carries into the
game's date, which every save holds, and which nothing reads, in the game or in a
save loaded again (#131); of the registers' merges, nothing. The reads' classes are
in `docs/re/stack.md`, "Classes". Decisions:

- **Don't-care bytes are not kept.** They change neither the game's course nor its
  saves, so a function need not write them. Some reach memory that the memory
  hashes cover, at addresses that move (heap objects), which is why the golden
  master compares by value (above). Until #102 they were kept, about 1100 bytes of
  72 functions in Steam and 57 in GOG, mostly saved registers and locals of the
  engine's decoders and the C runtime at the depths an uninitialised local higher
  up finds (#72). `tools/recomp/data/kept.json` (`python -m recomp audit --kept`, which `tools/tests/kept.sh` runs)
  lists the bytes of the reads that matter, the save class's, and the tester
  compares just those: none since #131, which made the date's reads don't-care
  (from #116 to then, four units' queries wrote the bytes of their frames that
  the date carries, and their callers called at the original's depths with the
  original's registers). Since #107 no hand-written function writes don't-care
  bytes, places its calls or holds registers for its callees for their sake.
- **Calls where the stack is.** A function calls from its entry esp, or below the
  locals whose addresses it passes on (`civ3::call_at`, `civ3::import_at`,
  `civ3::method_at`, `civ3::virtual_at` and `civ3::direct_at`), and its calls push a
  return address that nothing reads. Its callee-saved registers hold what its own
  code leaves in them. The tester compares each dead byte by its last writer's
  keeps, and the stubs and callbacks that stand for game code log what is called,
  in order, with its arguments (one that points into a stack as a constant); for
  game code whose frames the save class's reads find they would also log the esp
  they are called with and the registers that code saves (`frame.Exposure`), so a
  call into one of those at another depth fails. No such reads remain (#131).
- **Memory that is not the frame's.** A cdecl function's argument slots are its
  caller's memory, above the esp it returns with: where the original uses them as
  variables, the hand-written function writes the same values there, and the tester
  compares them as the caller's memory, unless no caller reads them after the call
  (`dead_args` in `civ3/overrides.toml`, which the recompiler checks of each call
  site: `holder_at`, whose releases keep different values there). A local whose address the original passes on
  (a buffer, a structure a callee fills, a count) stays in guest memory at the
  original's place in the frame, for the callees that reach past it (the text
  reader's long key, the 8-bit decoder's palette load); the tester checks it only
  through what they read and write. The other locals are C++ locals.
- **Bytes that matter** (the date's) are kept, as the runs read them.
- **Registers**: a function leaves in ecx and edx what its callers read as a
  result or by convention, and what they push to a slot that a run reads
  (`kept.json`, from `registers.py`'s known reads and the runs'), as part of its
  convention. Merges, pushes that only reserve a slot, the CPU-info library's
  `cpuid`, `or r, -1` and unreachable code need nothing. Nor do the reads
  that native code took the place of, which the audit builds still run: a
  native function's read after its own call of the function that left the
  register (it takes the result as C++ and reads nothing else of ecx and
  edx after a call), a slot of a native function's own, and an argument of
  a function that only native callers call, whose pushes are values of their
  own (`audit.py`'s `replaced`). A read of what a native function's caller
  left, on its entry, still counts, as do reads in code of a lower level,
  which may read `c.ecx` or `c.edx` after a call. That merges change
  nothing is known for those the runs reach; the others are merges by the
  same rule (`registers.py`).
- **The evidence may be dynamic only.** A function may drop the frame bytes no run
  reads, and the register parts its callers may read only through a pointer
  (`maybe`) when no run reads them, though the runs do not cover all its callers'
  paths (coverage, "Testing aids", says which functions they reach, though not
  which paths). What an uncovered path reads is what
  happens to be at that depth, as for the reads the runs saw, which change nothing
  but the date; the golden master's sessions would show a difference in what they
  cover; and when the sessions grow, rerunning the audit adds to `kept.json` what
  they read, which the tester then requires. The static candidates
  (`docs/re/stack.md`) list the reads no run reaches, to look at where a function's
  callers have such paths.

The report of how far this has got is a subcommand of the recompiler, as it needs the
call graph of each release:

```sh
cd tools && .venv/bin/python -m recomp report ../game_steam/Conquests/Civ3Conquests.exe \
    ../game_gog/Conquests/Civ3Conquests.exe [--frontier N] [--json out.json] \
    [--coverage <session>.tsv ...]
```

For each release given, it counts functions and instruction bytes by level (and
recompiled) and by area, and lists the frontier: the recompiled functions whose
direct callees are all hand-written, the largest first, marking those with
indirect calls, whose callees are not known (`--json` has all of them).
Import thunks are not counted, and code that two functions share counts in
both. The areas (`tools/recomp/data/areas.toml`):

- **the C runtime**: its run of code, from operator delete to the import thunks after it;
- **the engine** and **the game**: for hand-written functions, the folder of `civ3/` that
  defines them (`engine/`; `game/` and `net/`). The linker interleaved the two, so
  the recompiled rest is one area, **game or engine**;
- **third party**: PKWARE's DCL, the functions that its entries (`crc32`, `implode`,
  `explode`) reach, short of the C runtime, and `civ3/libs/`, the dropped libraries'
  entries, which the report lists apart;
- the exception-handling funclets after everything else (`.text$x`) count in their
  function's area: the one whose C++ exception frame registers the handler stub whose
  FuncInfo lists them.

The game's code, the game and the game or engine, is also counted by subsystem (#112):
the map, units, players, cities, the cities' founding, capture and loss, the player's
turn, the trade network and the path search, combat, and the scenario data (the
records of the rules and their readers). A subsystem is given by its seeds in `areas.toml`: names of
`overrides.toml` (patterns), addresses in each release, and its classes' vtables. A
function is in the subsystem of the nearest seed that dominates it, that is, that
every path to it from the program's roots goes through, by calls, tail jumps and the
code addresses code takes. The roots are the entry point, the functions whose
addresses data holds (vtables' slots, tables of callbacks) and those nothing calls. So
a helper that two subsystems call is in neither, and the code below a seed stays its
subsystem's even where another subsystem calls the seed: what the battle's functions
call is combat's, though the AI's turn, which a player's vtable holds, calls them. A
function that one subsystem's entries name, rather than match by a pattern, is that
one's, whatever other subsystems' patterns, addresses or vtables list it (the cities'
founding, capture and loss and the player's turn, which the cities' `city_*` and the
players' `player_*` would take too). Otherwise a function that several subsystems list as a seed, such as
DataIO's slots in every object's vtable, or one that two name, is none of them, and
funclets go with their function. The rest is in "none". The rows add up to the two
areas' rows; with `--coverage` the report also gives what the sessions reach of each
subsystem, and the frontier gives each function's subsystem.

Intel's CPU-info library and the GameSpy SDK are dropped rather than rewritten (#86,
#87, "Dropped libraries"): the report lists them apart, out of the totals, and as
dropped once their entries are all hand-written or unreachable. A library is what its
entries reach by calls, tail jumps and the code addresses it takes, or the code
`areas.toml` gives it, and the report counts the functions of it that code
outside it calls past them: entries that `areas.toml` lacks, or library code that
they reach only through tables of functions. With `--coverage` and the counts of a coverage build's
sessions ("Testing aids"), it also says what the golden master's sessions run. The report lists, for each function still at `faithful`,
the frame bytes and parts of ecx and edx that `kept.json` says later code reads, which
a `readable` version would have to write too, and counts those that keep nothing and
those the stack audit predates (`--json` names them). And from the analysis of the next section, for each
hand-written function whose callers read ecx or edx after it returns, the parts they
read and how many instructions read them in the end, by how (`--json` has the
instructions).

The report also gives the platform boundary (#149): each import of the exe, by DLL and
name, with the recompiled functions that call it in the hand-written build (through its
IAT slot, by a call, a tail jump or a load of the slot into a register, or through an
import thunk) and the files of `civ3/` whose hand-written code for the release calls it
through its slot (`civ3::imports::<name>`, which `civ3::call_import` and
`civ3::import_at` take, and which a few functions read to call it themselves), and apart
the imports that nothing calls there, which the HLE keeps only for
`-DCIV3_OVERRIDES=OFF` and jgl.dll. The text names the first callers of each, and
`--json` all of them; with `--coverage` it also gives the calls the sessions make of each
import's recompiled callers. It is what tells how far the HLE can be stripped. The
hand-written column is read from the source, without the other release's side of each
`#ifdef CIV3_RELEASE_STEAM`.

### Callers' reads of scratch registers

MSVC treats eax, ecx and edx as clobbered by a call, so a caller that reads one of them
after a call, before writing it, reads what the callee left there: its result, or
whatever its code paths happen to leave, which a hand-written function must leave too
(`civ3/game/map.cpp`'s `map_wrap_y` sets ecx and edx as the original's paths do). The
recompiler finds those reads in the original code of each module
(`tools/recomp/registers.py`) and writes them next to the generated code, as
`build/gen/civ3/civ3_registers.json` (and `jgl_registers.json`); it takes about 3 s of
the recompile. It is a liveness of the three registers in the parts that `lift.py`
writes (the low byte, the high byte and the upper half), backwards over each function's
CFG and across calls:

- an instruction reads and writes what iced-x86 says it does, but for the idioms whose
  result does not depend on the register (`xor r, r`, `sbb r, r`, `and r, 0`), the
  parts of a register that `and`, `test` or `or` with an immediate masks off or sets
  (`and ecx, 0FFFFh` does not read the upper half), and the rep string instructions,
  which always leave ecx;
- a `push` of a register is a read of its own kind, as it only puts the value on the
  stack, where it matters if something reads the slot before writing it: MSVC reserves
  a local with `push ecx` (#70);
- a direct call is its callee's summary: the parts the callee reads on entry, and the
  parts it may leave as it found them (it writes them on no path to a return), through
  which a read after the call reaches back past it. An import reads and leaves none;
- a return passes on what the function's callers read after their calls of it, and a
  tail jump what the jumping function's callers read;
- an indirect call can reach any function whose address the code takes (a code pointer
  of the function discovery, the image's entry, an export, or a switch target that is
  another function's entry). It is not bounded further: the targets may read what any of them reads on
  entry and leave what any of them leaves, and every one of them has the reads after
  every indirect call. Those reads are `maybe`, kept apart from the `known` ones.

So the JSON says, for each function that a caller reads a register of or that is
reachable through a pointer (`indirect`), what its callers read after it returns
(`known`, `maybe`, `pushed` or `maybe_pushed`, each part under the strongest), and
which call sites and tail jumps read it; and for each call site with reads, the first
instructions that read them, how (`use`, `store`, `push`, `call` for a callee's entry,
`ret` for the caller's callers, `tail`). `registers.Result.trace` follows `ret`, `call`
and `tail` to the instructions that read the value in the end, which is what the report
counts. Each module is analysed alone: its indirect calls into another module (the
exe's of jgl's interfaces, jgl's of the exe's callbacks) and into the HLE's host
functions, whose ecx and edx are not Windows', count as calls of its own functions whose
addresses it takes, and what another module's code reads after calling one of its
functions is not seen.

The reads are the original's, whatever the caller is: a hand-written caller that keeps
the original's registers passes them on as the original does. They are of three kinds
(#71): an upper half that a 16-bit load leaves (`mov cx, [esp+4]; add eax, ecx`, in
Steam's `tile_at`, whose callers call it back to back, so that it reads the upper half
of the ecx it left itself) and whose result is truncated later; a private convention
(`_chkstk` keeps ecx, and the methods with large frames that call it keep `this` in
ecx past it); and a result (edx of the 64-bit helpers). `python -m recomp.tests.unit`
has the rules on small images, and `python -m recomp.tests.registers` hand-picked
functions and sites of both releases.

## Display and presentation

- The game renders entirely in software into GDI DIB sections (16-bit
  RGB555) in guest memory. jgl presents by `BitBlt`ing the primary surface
  to its window DC.
- `hle/src/gdi32.cpp`: a window DC draws into the virtual display's screen
  buffer (`display::screen()`, XRGB8888, current display mode sized).
- `hle/src/display.cpp`: the virtual monitor the game sees (modes,
  `ChangeDisplaySettings`), the SDL window, and presentation scaled to the
  window. By default the game resolution is the window's pixel size divided
  by the desktop scale factor, and `force_keep_res` makes the game use it.
  Settings live in `civ3remaster.ini` next to the executable, or in the
  user's folder for the macOS app (below).
- Presentation does not wait for vblank or for frames in flight (remaining
  stalls: `docs/presentation.md`), so the display never makes the game wait.
  The game's blit to its window has a modelled cost instead, 1/60 s for the
  whole window, because some of its loops count passes rather than time
  (`docs/presentation.md`, "The cost of a blit to the window"). Its timers and
  `timeGetTime` are untouched.
- The main menu waits for input by polling `PeekMessage` back to back,
  hundreds of thousands of times a second, and each poll pumps the host's
  events. Outside deterministic mode an empty poll for keyboard or mouse
  input that comes within 100 µs of the previous one first waits up to 1 ms
  for host events (`pace_empty_poll` in `user32.cpp`), so the menu idles at
  a few percent of a core instead of a whole one. Loops that work between
  polls run at full speed.
- SDL_GPU backend, scaling filters, pacing, settings and the `pshot` test
  command: `docs/presentation.md`.

## Testing aids

- `CIV3_DIR=<install> ./build/Civ3Remaster`, or put the binary in `Conquests/`.
  `./run.sh [--steam|--gog]` builds and runs against the checkout's `game_steam/`
  link (in `build/`) or `game_gog/` (in `build-gog/`).
- `CIV3R_LOG=debug|trace` for more logging.
- The debug overlay (`hle/include/hle/overlay.h`, Dear ImGui; the build option
  `CIV3_DEBUG_OVERLAY`, on by default) opens with the key left of 1 (` or §):
  presentation and runtime figures, the guest heaps, the random generators'
  draws, the state hashes, the game's own debug mode, the value walk as a tree
  to browse and search, the log, and with `CIV3_COVERAGE` the calls per second.
  It only reads, but for the debug mode, which it leaves alone in deterministic
  mode; there it keeps the host's input while open, and the script's input is
  always the game's, so a session plays the same game with it open.
- `CIV3R_SCRIPT="5000 shot /tmp/a.png; 6000 click 300 400; 7000 key RETURN; 9000 quit"`
  for scripted input and screenshots (game-screen coordinates, ms since
  start), or `CIV3R_SCRIPT=@<file>` with one step per line. The commands are
  listed at the top of `hle/src/autotest.cpp`. Steps run one after another;
  a time is optional and makes the step also wait until then. Input steps
  only queue input; waits let the game run: `wait <ms>`, `wait idle
  [timeout]`, `wait change [timeout]` (until the screen differs from the
  last `shot`) and `wait stable [ms [timeout]]`. F12 saves a screenshot in
  the Conquests folder.
- `wait idle` returns once the game has been waiting for input for 500 ms of
  game time. The main thread waits for input when it blocks in `WaitMessage`
  with nothing queued (the modal loops) or polls `PeekMessage` over key or
  mouse messages and finds none (the main menu, the animated end-of-game
  screens). Waits less than 20 ms of work apart are one stretch, and the
  stretch only counts while the cursor isn't the wait cursor: AI turns pump
  only other messages, and the map messages shown during them, which wait
  for input or a few seconds, show the wait cursor. A screen that animates
  while it waits for input is idle even so, and may ignore input until its
  animation ends: the Historical Ranking at the end of a game takes about 6 s
  of game time, and its background never stops moving, so `wait stable`
  can't tell; a plain `wait 10000` before clicking can.
- `CIV3R_CONTROL=<path>` takes steps from a Unix socket, one per line, and
  answers each when it is done (`ok [result]` or `error: ...`), so an agent
  can look at a screenshot and decide what to do next in the same session.
  `tools/control.py -s <path> -t <s> 'click 1 2' 'wait idle' 'shot /tmp/a.png'`
  sends steps and prints the answers. Past its time limit (wall clock, 300 s
  by default) it sends `cancel`, which ends the running wait (the wait fails
  with the game's state). It gives up if the game doesn't answer even that.
  Every step's log line, `state` and the answers of the waits report the
  game time, whether the game is idle and where it waits (the functions of
  the waiting code, innermost first, from the exe's frame-pointer chain: the
  screen's modal loop and the code that opened it) or how long it has been
  busy, and the cursor. In deterministic mode the game stops between steps,
  so a session depends on its steps alone. `CIV3R_CONTROL_LOG=<file>` writes
  each step that ran with its start time; replayed as
  `CIV3R_SCRIPT=@<file>` it repeats the session exactly (a cancelled or
  timed-out wait is logged as the plain `wait` it amounted to). A script and
  the socket combine: the socket's steps run after the script's.
- `SDL_VIDEO_DRIVER=offscreen` runs without a visible window; screenshots
  still work. On macOS its windows can't take Metal, so it presents with
  SDL_Renderer's software driver; `pshot` of the Metal path needs a real
  window.
- On Windows there is no `CIV3R_CONTROL` (Python has no Unix sockets there,
  so `tools/control.py` couldn't connect); `CIV3R_SCRIPT` works.
- macOS limits Unix socket paths to 103 bytes (Linux to 107), so a
  `CIV3R_CONTROL` socket in a deep temporary directory is refused at startup;
  a relative path works (the socket is made in the working directory).
- `CIV3R_OVERLAY=<dir>` sends every file the game writes (saves, autosaves,
  `conquests.ini`, its temporary files) to `<dir>` instead of the install, so
  tests never modify the install and each run starts from the same files.
- The macOS app (`ninja app`, `tools/bundle-macos.sh`) carries the install in
  `Contents/Resources/game`, which `src/main.cpp` uses when neither
  `--game-dir` nor `CIV3_DIR` names one. The bundle is signed and may be
  read-only, so the overlay is then `~/Library/Application Support/Civ3Remaster`
  (`SDL_GetPrefPath`), with `civ3remaster.ini` at its top; `CIV3R_OVERLAY`
  still takes its place for tests. The bundle leaves out everything the game
  writes (saves, `conquests.ini`, the Hall of Fame, temporary files), which
  would otherwise be the builder's, and would come back at every start after
  the game deleted it (the overlay's deletions last for the session).
- `CIV3R_DETERMINISTIC=1` replaces the clock with a virtual one (advanced by
  time queries, Sleep and idle waits), runs timers on the main thread and seeds
  everything else, so a scripted session is exactly reproducible. The script
  command `hash` logs a hash of the game state (exe data + guest heaps, but for
  what the dropped libraries wrote, "Dropped libraries"), and
  `CIV3R_STATE_DUMP=<dir>` also writes the hashed memory for diffing, a file
  per hash (`<n>_memory.bin`, a record of address, size and bytes per run of
  contiguous memory). `hash` also logs a hash of the game screen, the image
  that `shot` saves: what the game drew, which neither the value hash nor a
  save holds, so that the golden master can check the interface's code
  (#240). Its text is drawn with FreeType, so it is of one machine and its
  library versions, as the memory hashes are.
  `tools/tests/golden.sh` replays sessions this way (golden-master testing,
  see `docs/ROADMAP.md`): an AI turn of the benchmark and of a war of large
  stacks, a new game from Quick Start with the city screen, the path search
  of idle automated workers, a win and a defeat with the end-of-game screens,
  human combat and diplomacy, a revolution, a palace's upgrade and the
  end of anarchy, the start of a scenario with a map, a campaign's win with the
  Campaigns screen, the start of a scenario from Load Scenario's list, borders
  that take buildings, the air missions, transports, great leaders and
  armies, cities raided, flipped, razed, sold from and erupted on with
  the ends of players, cities with wonders captured, razed and flipped,
  and traded, the plague, resources running out and the history book, three
  players entering a new era, the revolutions a person starts, and golden
  ages from a wonder and from a battle, maps generated from every world size
  and value of the World Setup's settings, the start of a scenario that
  places cities and colonies, and the game's end in each of its kinds (by
  alliance too), retirement among them, the setup screens, the Civilopedia,
  the advisors and the end-of-game screens of a new game (`menus`), and the
  main screen's controls that the others don't use: a unit's button, the
  status panel, a tile's info and the upgrade of all units (`interface`). It hashes the game's autosaves too, and the Hall of Fame's high
  scores and the campaigns' record that a session leaves, from empty files that hide
  the install's. The sessions are defined in `tools/tests/golden-sessions.sh`;
  `golden.sh --sessions=<session>,...` plays only those, and `--list` prints each
  one's definition and the files it depends on. `tools/tests/savediff.py` shows
  where two such saves differ, by record (`docs/re/saves.md`, "What varies"),
  and leaves out the bytes the game saves without having set them with
  `--unset`, as `golden.sh` hashes the saves with `GOLDEN_UNSET=ignore`.
  It reads the saves the game compresses too, which it explodes.
  `tools/tests/savedebug.py [--off] save.SAV` turns the game's debug mode on
  or off in a save (the game object's `debug_bits`), keeping the file it
  replaces as `save.SAV.bak`. What debug mode can do (create units, give
  gold and techs, add buildings to any city and work a foreign city's
  screen) is in `docs/re/debug.md`; its see-everything bit changes the AI's
  choices too, so a save set up in it is saved again with `--off`.
- `tools/tests/seed-check.sh [--seeds=<n>] [--first=<k>]` checks map
  generation beyond the golden master's six maps: it generates a map for
  each of many seeds (60 by default), each with other World Setup settings
  drawn from it, with each pair of builds with and without overrides, as
  `golden-check.sh` pairs them, and compares the value hash after the start
  and the start's autosave without its unset bytes, seed by seed.
- `CIV3R_WATCH=1`, with `CIV3R_DETERMINISTIC=1` in a window, is for watching
  a scripted session: the virtual clock sleeps rather than run ahead of the
  host's (time it fell behind is not made up), the sound it renders plays,
  and the window's input and focus are ignored, so the session is the one it
  replays. `golden.sh --watch[=<session>,...]` plays its sessions this way,
  one at a time, with `CIV3R_SETTINGS=<file>` (settings read from that file
  instead of `civ3remaster.ini`) holding the game at 1024x768.
- The value hash: `hash` also logs a hash of the game's state by value
  (`civ3/state/value_hash.cpp`), which does not depend on where memory is,
  so that the golden master can check a change that leaves memory otherwise
  than the original (#103). It walks the typed views from the game's static
  objects (the game, the scenario with its sections and map, the players,
  the unit and city lists and their objects, the C runtime's `rand`), each
  view's fields in order (`CIV3_FIELDS` gives every view `for_each_field`):
  integers and floats as their bytes, strings up to their NUL, arrays as
  their elements; the layouts' padding is left out. A pointer hashes as
  null, an address in an image, or the object of the walk it points into by
  kind, index and offset (`unit[12]+0x1c`); any other only as not null, and
  the log counts those. The containers that own heap blocks (the map's
  tiles, the lists by id, the vectors, the scenario's sections, the players'
  arrays) hash as their elements. The fields that hold what the heap held
  where the game made the object, which nothing writes (`docs/re/heap.md`),
  are left out: those that the heap audit finds unset in the golden
  master's sessions (a stack audit build marks them `(unset)` in the dump),
  among them every DataIO's `last_error` and a unit's path past its length.
  `CIV3R_VALUE_DUMP=<dir>` (or `CIV3R_STATE_DUMP`) writes each hash's values
  with their paths to `<n>_values.txt`, and `golden.sh` keeps them per
  session with `VALUE_DUMP_DIR`. `CIV3R_VALUE_COVERAGE=<dir>` writes what
  each hash's walk read (`<n>_covered.txt`), the HLE's allocations
  (`<n>_hle.txt`) and, in a stack audit build with the heap audit on, the C
  runtime's heap blocks (`<n>_blocks.txt`); with the memory dumps,
  `python -m recomp value-coverage` lists what changes between hashes that
  the walk leaves out, by heap allocation site, global or page
  (`golden.sh`'s `VALUE_COVERAGE_DIR` runs the sessions so). What the views
  don't declare is not in it:
  of the exe's data (Steam 0x0069d000 to 0x00cf315c, GOG 0x00680000 to
  0x00cd0b04) it walks the game object (Steam 0x00a74e50, GOG 0x00a52658,
  0x518 bytes), the unit and city lists (0x00a75680 and 0x00a75668, GOG
  0x00a52e80 and 0x00a52e68), the players (0x00a75698, GOG 0x00a52e98,
  0x41c80 bytes), the scenario up to its map's first 0x1f4 bytes
  (0x009e5d08, GOG 0x009c3508, 0x4058 bytes), the units on each tile
  (0x00a755d0, GOG 0x00a52dd4), the trade network (0x00b950a8, GOG
  0x00b72888) and the replay log (0x00caada8, GOG 0x00c88588), and what
  they point to; the rest stays under the memory hash. Of what changes in
  the golden master's sessions, the walk leaves out only the platform's,
  the media's and the interface's state, freed memory and the scratch and
  never-set bytes that `value_hash.cpp` lists with their reasons (#106). `CIV3R_DYNAMIC_BASE=<hex>` places the
  allocations without a fixed address higher (from 0x20000000 by
  default), which moves the heaps and stacks: every memory hash of the
  golden master changes with it, and no value hash or save (but for its
  unset bytes) does. Changes to hand-written code that the golden master
  should catch change it too: a unit's field off by one after its read, in
  each session that loads a save, and a player's lists' first two items
  swapped.
- The stack audit: a build configured with `-DCIV3_STACK_AUDIT=ON` (best with
  `-DCIV3_OVERRIDES=OFF`, so that only the original's code runs) finds where
  recompiled code reads stack that nothing wrote since it was freed, and
  scratch registers that another function left (`docs/re/stack.md`). The
  recompiler (`--stack-audit`) makes each instruction tell the runtime its
  address and the register parts it reads and writes (`registers.py`), and
  every time esp may have risen; `rc/audit.h` keeps a shadow of each guest
  stack, a state per byte (live, dead since esp rose above it, or stale: a
  push of a register a returned function left) with the instruction that wrote
  it and the one at which it died, and the frame that wrote each part of eax,
  ecx and edx. Every guest memory access checks or updates the shadow
  (`rc/guest.h`); the HLE's code counts as host code, whose reads are not
  checked and whose writes are live. `CIV3R_STACK_AUDIT=<file>` writes the
  reads at exit, by reading instruction and function, frame offset, writer
  (with the byte's offset in the writer's frame) and death;
  `CIV3R_STACK_AUDIT_WATCH=<hex address>,...` (up to four) adds the
  instructions that write those addresses. `CIV3R_STACK_AUDIT_POISON` changes
  what reads get, to find out which reads change the game:
  `stack:<byte>` fills the dead bytes a read gets with the byte, and
  `registers:<byte>` the parts of a merge (the first read of a register part
  that a returned function left, together with a part below it that the code
  replaced: `mov cx, [m]; add eax, ecx`); `CIV3R_STACK_AUDIT_POISON_AT=<from>-<to>` limits it
  to the reading instructions in that range. `tools/tests/stack-poison.sh`
  runs the audit's sessions with and without poison and compares their
  hashes and saved games. `tools/tests/stack-audit.sh`
  runs its sessions and `python -m recomp audit` makes the tables of
  `docs/re/stack-sites.md`; it keeps each session's logs in a cache by a key
  of what that session depends on (`docs/re/stack.md`, "The runs"), so that a
  session or a save added plays only that one again. The audit only watches: the golden master gives
  the same hashes with it. The HLE writes guest memory past `rc/guest.h` too
  (`ReadFile` reads into it), so around each call of host code the dead bytes
  of the calling frame and of the 0x40 bytes above it are compared, and those
  that changed are live; further up the stack, only what the HLE tells of
  (`hle::written`, `hle::gw`) is. With overrides, hand-written functions run
  as host code too.
- The heap audit, in a stack audit build without overrides: with
  `CIV3R_HEAP_AUDIT=<file>`, it finds where code reads bytes of the C
  runtime's heap blocks that nothing wrote since the heap handed them out or
  took them back (`docs/re/heap.md`). The recompiler gives the exe's heap
  functions a hook (`rc::audit::HeapScope`, by their names in
  `civ3/overrides.toml`), which marks the bytes they hand out unset and those
  `free` takes back freed in a shadow of the address space; writes through
  the accessors and `hle::written` clear the marks, `rep movs`, `memcpy` and
  `memmove` copy them, and reads of marked bytes are logged at exit by reading
  instruction, with the block's size, offset and the return address of the
  call that allocated it. `hle::reading` tells it what the HLE writes to a
  file from guest memory. `CIV3R_HEAP_AUDIT_POISON=<byte>` (or
  `alloc:<byte>`, `free:<byte>`) fills what the heap hands out and takes back
  with the byte, for the blocks allocated by calls whose return addresses are
  in `CIV3R_HEAP_AUDIT_POISON_SITES=<from>-<to>` (all by default);
  `tools/tests/stack-poison.sh <build> <out> heap:<byte>` compares the audit's
  sessions with and without it. `tools/tests/stack-audit.sh` writes each
  session's log to `<out>/heap/`, and `python -m recomp heap-audit` makes the
  tables of `docs/re/heap-sites.md`.
- Coverage: a build configured with `-DCIV3_COVERAGE=ON` counts the calls of
  every function of the recompiled modules, and `CIV3R_COVERAGE=<file>` writes
  the counts at exit, with each called function's address and name
  (`rc/coverage.h`). The recompiler (`--coverage`) gives each module an array
  of counters, one per entry of its function table, which each recompiled
  function adds to on entry (a function that `rc::run_resumable` runs, in its
  wrapper, which a resume doesn't enter again); a hand-written function's
  `CIV3_*` wrapper finds its counter by its host function the first time it
  runs. A call counts where it reaches `civ3_<name>`: calls, tail jumps and
  indirect calls alike. The counters are host memory, so the golden master
  gives the same hashes and saves with them. With `COVERAGE_DIR` set,
  `golden.sh` keeps each session's counts there as `<session>.tsv`;
  `tools/tests/coverage.sh <build> <out>` does that and runs the progress
  report with them (`--coverage`, "Toward readable source"), which sums up
  what the sessions run: functions and instruction bytes reached by area and
  by session (with what no other session reaches), how much of the frontier
  they run, with each listed frontier function's calls, and the hand-written
  functions that no session reaches, which the golden master doesn't check.
  The `overrides` suite tests those all the same.
- The shadow check: a build configured with `-DCIV3_SHADOW=ON` also
  recompiles the hand-written functions' originals (the recompiler's
  `--shadow`: `civ3_orig_<name>`, and a table of them with where each leaves
  its result and what later code reads of its registers and frame,
  `rc::ShadowDesc`), and each call of the functions that `CIV3R_SHADOW`
  names (`all` for every one) runs both from the same state in the game
  being played (`civ3/state/shadow.cpp`): the hand-written function first,
  whose outcome the game goes on with, then from a snapshot of the memory
  the game state lives in (the exe's data, the heaps, VirtualAlloc's memory
  and the stack) the original, and what they leave is compared: that
  memory but for the stack below the esp the function returns with and the
  dropped libraries' bytes, and the callee-saved registers, the result and
  what `kept.json` says later code reads. A call in which the hand-written
  function calls a host function with effects outside guest memory
  (`rc::host_calls`, which leaves out the heaps, critical sections,
  thread-local slots and the last error) is not compared, so that nothing
  outside happens twice; a call that grows the memory is not compared
  either. A shadowed call in another's hand-written run is compared too; in
  an original's run the callees run as they are. `CIV3R_SHADOW_LOG=<file>`
  takes a line per call that differs, with its bytes and registers, and a
  summary by function at exit; `CIV3R_SHADOW_LIMIT=<n>` compares n calls of
  each at most (1000). With `SHADOW_DIR` set, `golden.sh` keeps each
  session's report there as `<session>.txt`; `tools/tests/shadow.sh <build>
  <out> <function>,... [--sessions=...]` does that, sums up the reports
  and fails where a call differs. Where the `overrides` suite's states are
  made up and so are the worlds of the functions high in the call graph
  (the turn, a player's start of turn), these are the states of real games,
  in which a function runs on the whole game it reads; a path that no
  session reaches stays the suite's alone. With `CIV3R_RANGES=<file>`, a shadow build also
  records the values that each call gives its hand-written function (its
  registers, stack dwords and the globals of `CIV3R_RANGES_PROBES`) and,
  at each value hash and every `CIV3R_RANGES_EVERY` calls, those of every
  field the value walk reaches; `tools/tests/ranges.sh` makes the
  overrides suite's record of them from the golden master's sessions
  (`tools/recomp/tests/README.md`, "Real values").
- Guest traps print the guest address, registers, stack and a host
  backtrace. Generated function names (`civ3_00412345`) map directly to
  addresses in the Ghidra project.
- `ctest --test-dir build` runs the unit tests, among them
  `runtime/test/guest_test.cpp` (NaN bit patterns and unaligned atomics, also
  with ARM64's code paths forced).
- `cd tools && .venv/bin/python -m recomp.tests` checks the recompiler
  instruction by instruction against Unicorn (`tools/recomp/tests/README.md`,
  `docs/recomp-verification.md`).
