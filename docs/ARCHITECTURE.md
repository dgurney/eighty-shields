# Civilization III remaster: architecture

## Goal

Run Civilization III Complete (Conquests 1.22, GOG's release) natively on
Linux and macOS, with a modern platform layer. Arbitrary resolutions,
HiDPI scaling, uncapped or vsynced presentation and a new audio engine come
from that layer. **Game logic must be exactly the original's**, bugs
included, as far as the game is concerned: not its memory layout, nor the
bytes it never sets (`docs/ROADMAP.md`, goal 1).

## Native branch

On `native`, the game and JGL use host pointers, native function calls and
the platform services in `platform/`. CMake reads the source symbol identities
from each module's `overrides.toml`. The binders associate those identities
with native globals, literals and virtual tables. At startup
`src/game_start.cpp` calls the static constructors in their original order.
The game reads its art, rules and sounds from the install at run time.

The static recompiler and guest-machine descriptions below apply to the
reference build on `main`. See the native backing below and
`docs/testing.md`, “Comparing the native branch with main”, for how the
two builds are compared.

## Approach: static recompilation

A static recompiler (`tools/tester/crates/recomp`, Rust) translates every function
of `Civ3Conquests.exe` and `jgl.dll` (the game's graphics/window library) into
C++, which calls a small runtime and a reimplementation of the Win32 API
("HLE", high-level emulation). Because the generated code performs exactly
the original instructions, game rules, AI, RNG and save files behave like
the original. That includes the bugs: warts and all.

The translation is the reference. Every function of both modules is hand-written
or dropped ("Hand-written functions", "Dropped libraries") and checked against it,
so the game's build (`Civ3Remaster`) compiles no translated function body: from the
recompiler it takes only the thunks that reach hand-written code by address, the
import thunks, the traps of what nothing reaches, the dispatch tables and the
names. The tester, the build without overrides (`Civ3RemasterWithout`) and the shadow
check's build run the translation.

```
 Civ3Conquests.exe ─┐  crates/recomp    ┌─> build/gen/civ3/*.cpp ─┐
 jgl.dll ───────────┘  (Rust, iced-x86) └─> build/gen/jgl/*.cpp ──┤
                                                                   ├─> Civ3Remaster
 civ3/, jgl/ hand-written game code (civ3::, jgl::) ───────────────┤
 runtime/  guest memory, loader, dispatch, threads (rc::) ─────────┤
 hle/      Win32 import adapters and replacement DLLs (hle::) ─────┤
 platform/ host services on SDL3, FreeType, miniaudio and FFmpeg ──┘
```

The generated code is derived from the user's own game files at build time
and is never committed. At runtime, `Civ3Remaster` maps the original
`Civ3Conquests.exe` and `jgl.dll` data sections from the install directory,
after checking that they are exactly the translated files.

The install is GOG's (`docs/re/install.md`): configuring checks the MD5 of
its `Civ3Conquests.exe` against the recompiler metadata in `tools/tester/data/`,
which was made from it. Platform code doesn't hard-code addresses of the exe
or jgl.dll where it can read them from the mapped images (the PE headers, for
example), as `platform/src/autotest.cpp` does for the `.data` section.

## Repository layout

| Path | What |
|---|---|
| `tools/tester/crates/recomp/` | The recompiler: `pe.rs` (PE loader), `cfg.rs` (function discovery, CFGs), `lift.rs` (x86 to C++), `emit.rs` (output). Configure builds it with cargo and runs it; `tools/tests/recomp.sh` runs its other commands. |
| `tools/tester/` | `civ3-tester`, the differential tester and the golden master's tool, and its reference, the original code run on the host CPU (`crates/engine/src/dbt/`); `README.md` says how they work. |
| `tools/tester/data/` | The recompiler's data. `*.meta` holds trimmed Ghidra metadata (function entries, switch tables), so builds don't need Ghidra; `recomp dump` prints it and the other binary files. |
| `tools/ghidra/` | Headless Ghidra scripts used for reverse engineering. |
| `tools/gdb/` | gdb pretty-printers for the typed views. |
| `tools/extract-gog.sh` | Extracts GOG's offline installer (innoextract) into `game_gog/`. |
| `runtime/` | `rc::` runtime. `include/rc/guest.h` is included by the generated code: the CPU context, memory accessors, flag helpers, string ops, x87. |
| `hle/` | Win32 import adapters and the replacement DLL entry points. |
| `platform/` | Host implementations shared by the HLE and hand-written game code. The platform owns the windows, drawing contexts, input queue, timers, heaps, locks and files. The differential tester supplies its own platform implementations in `tools/tester/platform/`. |
| `civ3/` | The game's hand-written code, which takes the place of the original's functions (`overrides.toml`, see below), the typed views of the game's structures (`include/civ3/game/`), and the guest backing that they stand on (`include/civ3/guest/`, "The guest backing"). |
| `jgl/` | Hand-written code of jgl.dll, the same way (`overrides.toml`, "jgl.dll's hand-written functions"). |
| `src/main.cpp`, `src/game_start.cpp` | Launcher, and the game's start-up in the build with overrides: the heap, the static objects' constructors in their original order, and WinMain. |
| `docs/testing.md` | Running the checks: the gate a change must pass, the instruments, the machine's lock for heavy work, profiling, prefix replay, verified checkpoints, Boat and containers. |
| `docs/re/` | `departures.md` (where the rewrite deliberately differs from the original), `stack.md` and `heap.md` (the audits of reads of dead stack, scratch registers and heap), `install.md` (the install's files). The game's systems are not documented (AGENTS.md, "The code is the only account of the game"). |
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
  tests, among them `guest_test`, pass; `civ3-tester golden` gives the same hashes on
  every run and with `-DCIV3_OVERRIDES=OFF`; and the game plays the benchmark
  save for several turns, saving and autosaving, with its threads and timers
  running in real time as well as deterministically. The runtime rounds guest
  page operations to host pages (`runtime/src/memory.cpp`), which is what 16
  KiB pages exercise. The hashes can't be compared with Linux ones: the game's
  memory holds text that FreeType rendered, the libraries' versions differ, and
  the x87 transcendentals use the host libm (Apple's, not glibc's).
  Before that, ARM64 had run on aarch64 Linux under qemu-user only
  (`tools/tests/container.sh arm64 ...`, Fedora 45 containers): `guest_test`
  and the golden master, whose hashes match x86-64's, also on a CPU without
  LSE and LSE2 (`QEMU_CPU=cortex-a72`).
  The recompiler's x86 decoder is iced-x86 1.21.0 (pinned in
  `tools/tester/Cargo.toml`). qemu-user on an x86-64 host keeps x86's
  memory ordering, so it cannot show ordering bugs: guest memory is accessed
  with plain loads and stores, and guest threads that synchronised through
  x86's strongly ordered memory alone could see stale data on ARM64; the game
  synchronises through Win32 objects and locked instructions.
  Apple silicon is weakly ordered, and a few
  turns of real-time play showed nothing, which is little evidence for so
  rare a failure. The tester needs x86-64 Linux: its reference runs the
  original code on the CPU, and it uses `memfd_create`, ELF binutils and
  4 KiB pages. Linux ARM64's unsigned `char` makes no difference: the x86-64
  game built with `-funsigned-char` gives the same hashes. x86-64 Macs are
  untested.

  iOS and iPadOS (the `ios` presets, README "iPhone and iPad") are the same
  ARM64 code, with three differences in the launcher (`src/main.cpp`): SDL's
  `main` starts UIKit and calls ours on the main thread, where UIKit wants
  the window and its events; that thread's stack is 1 MiB, which no setting
  enlarges, so the game runs there on a stack of its own (the size
  `platform::sync::host_stack_for` gives other guest threads); and what the game writes
  goes to the app's Documents. The 4 GiB reservation needs no entitlement:
  an iPad Pro (M1, iPadOS 27) and an iPhone 18 Pro (iOS 27.3) give it at
  0x7000000000 to a development-signed app, though Xcode refuses the
  extended-virtual-addressing capability to individual teams. A simulator
  gives SDL_GPU no device, so it presents with SDL_Renderer.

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
  `_beginthreadex` for thread stacks (`platform/src/host_win32.cpp`, apart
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
  (`tools/tester/crates/recomp/src/stack.rs`) and calls `rc::return_far`, which throws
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
HLE_CDECL("user32", wsprintfA) { ... }                        // caller pops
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
code calls it directly, not the Win32 file functions (#146); those are adapters on it for
the original's code (the build without overrides, jgl.dll's C runtime among it), and keep only the
rules of Windows that the platform leaves to its callers (dispositions, last errors,
the find data, and file mappings with their offsets and sizes, which the platform's views
of whole files do not have). A file's handle is the platform's, which no HLE
kernel object shares, so the Win32 functions take one that hand-written code opened.
The standard handles are the HLE's, as only
the C runtime's startup and its runtime-error message use them. New HLE code that needs
a file the guest names uses the platform too. Guest paths and buffers are guest addresses
(`uint32_t`, as `rc::rd32` takes them), so a hand-written caller passes the game's own.

A network session is the platform's too (`platform/include/platform/net.h`, #266): hosting
with a description and the local player's information, finding hosts, joining, sending to a
player or to everyone, the players and their information, the session's description,
leaving, and a queue of events (a player created or destroyed, a message received, the
description changed, a host found, a join's result, the session ended) that reaches one
listener. It keeps DirectPlay 8's rules that the game can tell apart: hosting delivers the
local player's creation and leaving every player's destruction before they return, and a
message to everyone reaches its sender unless it asks for no loopback. The rest of the events
wait for the message pump, which delivers them on the game's thread
(`platform/src/window.cpp`), so that in deterministic mode a scripted session replays the
same, as the timers do; a failed join's result comes when DirectPlay's connect would give up.
The backend is the local one (`platform/src/net.cpp`): a session on this machine alone, which
is what hot seat and play by e-mail use. It finds no hosts and fails every join, as a machine
without a network does. A socket backend for LAN and Direct IP (#88) is to come behind the
same calls. DirectPlay 8's COM objects (`hle/src/dplay8.cpp`: the peer, its addresses, and a
lobbied application that no lobby launched) are adapters on it for the build without
overrides: they turn its events into the handler's messages and its results
into HRESULTs, and keep the guest's receive buffers until the game returns them. The slots
the game never calls trap with their names. DirectPlay Voice's classes stay unregistered,
and the game goes on without voice.

## Hand-written functions

Readable source takes the place of the recompiled functions (`docs/ROADMAP.md`):
every function of the game's code is hand-written or dropped.
`civ3/overrides.toml` lists the functions of `Civ3Conquests.exe` that are
hand-written, by name, with the entry of each. For those the recompiler emits no body, only a
dispatch-table entry for `civ3_<name>` and, where the body would have been,
a thunk `civ3_<address>` that calls it: recompiled code calls every
function by its address, so direct calls, tail jumps and
`rc::call_indirect` all reach the hand-written definition
(`tools/tester/crates/recomp/src/overrides.rs`), and a new one changes only the generated
file that held the original (`tools/tester/crates/recomp/src/emit.rs`; the files are split
by the instructions of every function, with a body or not, for the same
reason). It is defined with a macro from
`civ3/include/civ3/guest/override.h`, in the manner of `HLE_API`:

```cpp
CIV3_CDECL(rand) { ... return state >> 16 & 0x7FFF; }                  // result in eax, caller pops
CIV3_STDCALL(name, 4) { ... }                                           // pops 4 dwords, result in eax
CIV3_REGISTERS(name) { ... c.eax, c.edx ...; }                          // registers in and out
CIV3_THISCALL(biq_building_read, 1) { ... c.ecx ... A(0) ...; }        // this in ecx, pops 1 dword
CIV3_ADAPTER(map_tile, civ3::map::tile);                                 // a native function's adapter
```

The body sees `c` at the call, with the return address at esp; the
wrapper sets the result and pops what the original's `ret` pops. A
function with a C++ signature instead (`native`, "Native functions" below)
gets its wrapper from `CIV3_ADAPTER`.
Hand-written code reads guest memory through `c.mem` (`civ3::ptr`,
`civ3::addr`) and includes nothing but `rc/guest.h` and the log
(`rc/log.h`), because it also runs in the tester, which has guest memory
of its own and no HLE. A divide error
goes through `civ3::divide_error`, which traps like a recompiled `div`.

Hand-written code calls a hand-written function of another file by name, not by
address: `CIV3_HAND_WRITTEN(_flsbuf)` declares it, and `civ3::call(c, civ3__flsbuf,
{args})` pushes the arguments and a return address as the original's `call` does,
calls it, and pops the arguments again. It calls no recompiled function, as the build
with overrides compiles none. `recompiled = true` in `overrides.toml` names a
function that the build with overrides leaves out but tools know by name (the audits'
string functions and heap functions, the tester's copies of the float conversions and
its stubs of the C runtime's): the builds that compile it give its body the name
`civ3_<name>`, which the dispatch table uses too, and in the tester its stub takes that
name, which the tester's layer of the platform calls for `_CxxThrowException` and
`_amsg_exit` ("Exceptions"; `tools/tester/platform/process.cpp` declares the two). The
recompiler refuses a recompiled function that reads or returns flags, or does not always
return to its caller.

A call returns to its C++ caller, never to the return address, so
the address only matters as what the call leaves on the stack. What a
function leaves below its esp is dead, but game code that later runs on
the same stack reads some of it, through an uninitialised local or a local
that `push ecx` reserves (`docs/re/stack.md` has all such reads). None of those reads matters ("What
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
too, where they are (`tools/tester/README.md`).

Game globals have names too: `[globals]` in `civ3/overrides.toml` gives
each its address, and the recompiler writes them to `civ3_names.h` in its
output, which `override.h` includes, as `civ3::globals::<name>`. The code
reads and writes them in guest memory like any other address:

```cpp
const uint32_t s = rc::rd32(c.mem, civ3::globals::multiplayer_state);
```

The recompiler refuses a global outside the image's data, and two whose
bytes overlap: one thing has one name. A global whose parts are named too
says so (`container = true`), and a second name for the same bytes, a vtable
or string the linker folded, names the first and why (`alias = { of, why }`).
A function and a global have names of their own, and so do the checkout's
other names of an address: the tester's tables
of the game's functions and the hand-written code's constants of an address
take overrides.toml's name of it, and no name is two addresses' (`recomp
names`, a ctest test, and the tester at its start: `crates/recomp/src/unique.rs`).
A container whose C++ layout is known gives it (`container = { type, header,
prefix }`): each global it holds is then the field its name gives (after the
prefix), and the recompiler writes a `static_assert` of that field's offset and
size for each (`civ3_layout_ties.h`, which `civ3/engine/layout_ties.cpp`
compiles), so a global and a field of other names, offsets or sizes stop the
build. A container of no layout (a table, an array of objects, `ui_defaults`,
whose cells `window_state` names from their globals) is not checked so.

Callbacks, function tables and virtual calls hold guest addresses, which
`civ3::call_indirect(c, target, {args}, ret)` calls as the original's `call
eax` or `call [mem]` does: through `rc::call_indirect`, which reaches
recompiled and hand-written functions and the HLE's thunks alike, with the
arguments and a return address pushed and then popped as `civ3::call`
does.
`civ3::call_thiscall(c, target, self, {args})` sets ecx first, and
`civ3::call_virtual(c, self, slot, {args})` calls the method at byte offset
`slot` of the vtable `self` starts with. Typed function pointers and a view's
named virtual methods ("The guest backing") make the same calls.

Win32 imports are called the same way, through the import table, as the
original's `call [import]` is: `[imports]` lists those that hand-written code and
the tester's layer of the platform (`tools/tester/platform/`) call, by DLL, the
recompiler finds each one's IAT slot in the exe's import table
(`civ3::imports::<name>`; one that is missing is an error), and `civ3::call_import(c, civ3::imports::LeaveCriticalSection, {lock})`
calls what the slot holds, the HLE's implementation in the game. The
hand-written code never calls the HLE directly, as the tester has none.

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
(`tools/tester/README.md`, `overrides`).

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
run, and the hand-written function leaves its `__try` blocks out. The build
with overrides compiles no copy of those filters. Nor does code past a
call to a function that `overrides.toml` says never returns (`noreturn =
true`, the C runtime's `exit`, hand-written or recompiled): the CFG runs on
past the call, into the next function where nothing else follows (the arena
allocation), but the original never gets there; so too where another
function's CFG runs on so into the hand-written one (`error_message`'s into
`save_read_magic`). Nor does code shared with
a function that is hand-written too, which keeps no recompiled copy, or one
that nothing can reach (`overrides.rs`'s `reachable`: no entry, export, code
pointer or switch table leads to it, nor a call or jump from code that one
does), whose copy never runs. The generated code is the same either way.

Configuring with `-DCIV3_OVERRIDES=OFF` builds every function from the
recompiled code, without `civ3/`: the reference that a golden-master
difference can be bisected against. Every override is checked twice:

- the tester's `overrides` suite runs the hand-written function and the
  recompiled original from the same states against the original code under
  its reference (`tools/tester/README.md`);
- `civ3-tester golden` gives the same hashes and saved games with
  overrides on and off (or against a baseline from before the override), on
  the same machine. `civ3-tester golden check [<build>]` brings a build tree's
  `Civ3Remaster` and `Civ3RemasterWithout` up to date, plays each one's sessions
  side by side and compares them: the value hashes and screen hashes ("Testing
  aids") and the saves without the bytes the game never set (`docs/re/heap.md`).
  The executable with overrides plays with the call guard on
  (`CIV3R_CALL_SCRIBBLE=1`, "What a hand-written function keeps"; `--no-scribble`
  leaves it off): the fill reaches only stack below the calls' esp, which the
  value hashes and those saves leave out, so a difference is a hand-written
  function that reads it.
  `Civ3RemasterWithout`, which `ninja` builds only when named, shares with the
  game every object that doesn't depend on the overrides: the generated code that
  both have alike, the exe's and jgl's (the import thunks: `recomp` writes it apart
  from the originals and the thunks of hand-written functions,
  `tools/tester/crates/recomp/src/emit.rs`), the HLE's and the platform's. Two trees, one with `-DCIV3_OVERRIDES=OFF`, can be named instead:
  `civ3-tester golden check <build> <build-off>`.

The finished program keeps only the original's game logic, not its memory,
so a change must give the same value hashes and saves, and the memory
hashes and `CIV3R_STATE_DUMP` are aids for finding where two runs differ.
The memory hashes aren't computed unless asked for: `golden check --by-memory`
compares them and the whole saves too, and fails a pair
whose memory and value hashes disagree: the check for a change that should
leave memory as it was. The switch came with #102: hand-written code no
longer keeps the bytes of the original's frames that only don't-care reads
read ("What a hand-written function keeps"). What a heap with another
layout has to keep of the original's is in `docs/re/heap.md`, "What the game
reads". The `overrides` suite compares guest state under its reference, which
holds until whole subsystems are native.

### jgl.dll's hand-written functions

jgl.dll's native functions are listed in `jgl/overrides.toml` with the same keys
as `civ3/overrides.toml`. `JGL_NATIVE` declares their calling conventions and
`JGL_ADAPTER` defines their `jgl_<name>` entry points. The backing uses
`jgl_names.h`, which the recompiler writes, to resolve globals, imports and entries.
jgl's code uses the same typed views, named virtual methods, frame locals and
buffer accessors as the exe ("The guest backing"). A name is one
function's in both modules, which the recompiler checks of jgl's, so the shadow check's
`CIV3R_SHADOW` and the data files that name functions (`kept.toml`, `limits.toml`) need no
module, nor those keyed by address (`dead-copies.toml`, `ranges.bin`), as the two images'
addresses are apart. `Civ3RemasterWithout` runs jgl's recompiled originals, so `golden
check` compares jgl's hand-written functions as it does the exe's, and the shadow check
compares them with their originals at their calls. The tester's `overrides` suite tests
them as it does the exe's, in a place of jgl's own image in its memory, with worlds of jgl's
objects (`tools/tester/crates/gen-jgl`; `tools/tester/README.md`, "Copies and their places").

Nothing of the debug C runtime that jgl.dll links runs in the hand-written build
(#379). The entry that the HLE calls when the exe loads the library,
`_DllMainCRTStartup` (0x10050260), is `jgl/start.cpp`'s: of what the original starts,
later code reads only the display-mode arrays' growth, which it sets. The heap's four
functions and `exit` are the platform's (`jgl/crt.cpp`): a TLSF heap of jgl's own
(`platform/heap.h`), whose blocks are zeros until written where the debug heap filled
them with 0xcd (`docs/re/heap.md`, "jgl.dll's debug heap"; `docs/re/departures.md`,
"jgl.dll's new blocks"), and the process's end as `ExitProcess` makes it, without the
game's static destructors. The rest of the runtime is dropped ("Dropped libraries").

What jgl.dll does through Windows (its window and its procedure, the message pumps, the
display's modes, Present's copy to the window, its fonts and their measures) is the
platform's in its hand-written code (#377): `platform/window.h`, `display.h` and `text.h`,
which the HLE implements, and on which its Win32 functions are adapters, so that the build
without hand-written code shares the same window, queue, display and fonts and gets the
same results. A platform call stands for a Win32 sequence where the
sequence is Windows' bookkeeping (a font selected into a DC to be measured and deselected,
a class registered for the one window made of it), and for one call where the call takes in
the host's events, advances the virtual clock or pays a modelled cost: a peek is
`PeekMessageA`'s, a presentation a `BitBlt` to the window's, so that the pumps and Present
keep the clock's sequence. What jgl.dll keeps in its own memory stays there: the DEVMODEA
records of the modes it saves, which `platform::display`'s record functions write and read
as `EnumDisplaySettingsA` and `ChangeDisplaySettingsA` do, the font resource's name, and the
global palette's LOGPALETTE.

### Dropped libraries

Statically linked third-party code that the game doesn't need is dropped rather than
rewritten (`docs/ROADMAP.md`, goal 1): Intel's CPU-info library (#86) and the GameSpy
SDK (#87). `tools/tester/data/areas.toml` lists each with its issue and its entries,
and its code where that is not just what the entries reach (GameSpy's has code that
nothing reaches, in runs between the game's objects). `civ3/libs/`
hand-writes each entry that game code reaches as what the original does on Windows
today, without the library's work, and the entries that only a test that never
passes reaches (GameSpy's behind a peer that never connects) are `unreachable` in
`areas.toml`, for which the recompiler emits a body that traps: the CPU-info library's entry returns what the original
returns, and keeps only its two calls of `Sleep(0)`, as each advances the
deterministic mode's virtual clock, which saved games' play time is read from;
GameSpy's entries fail to connect as the
original does without GameSpy's servers. An entry is hand-written: with
`dropped = true` in `overrides.toml` where it does none of the library's work,
`platform = true` where it is a C runtime function on the platform's (jgl.dll's heap,
below), or rewritten (the DCL's `crc32`, `implode` and `explode`, `civ3/dcl/`). The
recompiler (`tools/tester/crates/recomp/src/libraries.rs`):

- leaves out the library's other functions once each of its entries is hand-written
  or `unreachable`: what the entries reach by calls, tail jumps and the code addresses
  they take, short of the C runtime, or its code. A hand-written function in the
  library's code is one of its entries whether `entries` names it or not, and is kept
  (the C runtime's run of code holds those that hand-written callers or the platform
  need). It refuses a library that recompiled
  code outside it calls past its entries, or whose functions' addresses that code
  takes. A hand-written function's original may: it is not compiled into the build that
  drops the library, and the builds that compile it keep what it calls (the build
  without overrides all of the library, the shadow check's build what the originals
  call);
- has `recomp report --check` fail on a function it leaves out that a data slot
  holds, unless the library's `waivers` in `areas.toml` give the reason nothing reaches
  it: by its address (`at`), or by the runs of data that hold every slot of it (`held`,
  as the exception funclets' waiver gives the `FuncInfo` records' unwind maps). A
  waiver that waives nothing fails too;
- writes the library's `output` in `areas.toml`, what its original code writes that
  the game doesn't need, to the module's descriptor (`rc::ModuleDesc::unhashed`),
  with hand-written code or without. The golden master's state hash takes those bytes
  for zeros, as they are where the library doesn't run, so the hashes of a build that
  drops it and of one that runs it (`-DCIV3_OVERRIDES=OFF`) can be compared. A list of
  addresses hides a difference there, as "What a hand-written function keeps" says,
  but nothing else refers to them.

jgl.dll's debug C runtime is dropped so (#379, `tools/tester/data/jgl-areas.toml`),
with the C++ static objects' initializers and destructors and DllMain, which only its
start-up and exit run, and the compiler's exception funclets, which only exception
dispatch would ("Exceptions"). Its entries are the platform's heap and exit and the
DLL's entry ("jgl.dll's hand-written functions"); what only data holds of it (its
tables of initializers and terminators, the scope tables of its `__try` blocks, the
interfaces' `_purecall`) traps. The KERNEL32 functions that only that runtime calls
stay in the HLE, as `Civ3RemasterWithout` and the `-DCIV3_OVERRIDES=OFF` build run it,
and one HLE serves every build.

The exe's C runtime is dropped so too (#441, `libraries.crt` in `areas.toml`). The
build keeps only its hand-written functions (`civ3/crt/`), each of which the platform
or a hand-written caller needs (`needed_by`, "Native functions"), and starts at its
own start-up (`src/game_start.cpp`) rather than the runtime's entry point; what only
the runtime's own tables hold is no function of the build, so a call through them
traps. Unlike jgl.dll's, the exe's `_purecall` is
hand-written, as the vtables of the game's abstract classes hold it: a pure virtual
call ends the process with the runtime's fatal error R6025
(`platform::process::runtime_error`). The compiler's exception funclets are a dropped
library of their own (`libraries.funclets`), and the DCL is dropped too, its entries
rewritten (`civ3/dcl/`), as only their originals call its internal functions.

The scan of the drives for the game's CD (#167) is in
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

The evidence, from the exe's 554 `FuncInfo` records (each the operand of a
stub that jumps to `__CxxFrameHandler`): there is one try block,
`basic_string::_Copy`'s `catch(...)` (0x004269e0), and its `try` holds only
a call of `operator new`, which cannot throw: MSVC 6's returns null when
the allocation fails, and nothing sets a new handler. Every other record only unwinds (destructors). The throws,
the 12 call sites of `_CxxThrowException`:

| What is thrown | Function: call site | Where |
|---|---|---|
| `out_of_range("invalid vector<T> subscript")` | 0x00425ee0: 0x00425fb0, 0x004edbe0: 0x004edcb0, 0x004f72e0: 0x004f73b0, 0x00576cd0: 0x00576da0, 0x005771d0: 0x005772a0, 0x0058c250: 0x0058c320, 0x005b2590: 0x005b265e | the standard library's `_Xran` and `at` copies |
| a copy of a `logic_error` or an `out_of_range` | 0x00426130: 0x00426147, 0x004261c0: 0x004261d7 | `_Doraise`, the third slot of their vtables, which nothing calls directly |
| `int -1` | 0x004997f0: 0x00499803 | `_Xlen`: a string too long |
| `int 1`, `int 0` | 0x0052ccc0: 0x0052cd79, 0x0052d2c0: 0x0052d31d | the scenario loader (0x00594290): a section's version is not 1 |

None of them is caught: the exception reaches the C runtime's filter
around WinMain (`_XcptFilter`, which passes on codes it does not know),
then its unhandled-exception filter, which calls `terminate()`. In the
game's build each throw ends the process on the platform's
(`platform::process::uncaught_throw`), which the hand-written throwers call
where the original calls `_CxxThrowException`: it reports the thrown type
(from the ThrowInfo's first catchable type) and, for an `int`, its value, or
for an `exception`, its message, and traps at the throw. The HLE's
`RaiseException` ends a throw of recompiled code (the build without
overrides) the same way. In the tester, the platform's layer calls
`_CxxThrowException`'s stub instead, which ends the state as the original's
call does (`tools/tester/platform/process.cpp`).

So none of the C++ runtime is hand-written, and the build with overrides
leaves all of it out with the rest of the C runtime ("Dropped libraries"):
`_CxxThrowException`, which builds the exception record and calls
`RaiseException`, and the members of `exception` and `type_info`, which run
only on the way to a fatal throw (the hand-written range errors make no
`exception` base, which only a catch would read), and the handlers,
unwinders and filters (`__CxxFrameHandler` and what it calls,
`_except_handler3`, `__global_unwind2`, `__local_unwind2`, the array
iterators' `__ArrayUnwind`, `__CxxUnhandledExceptionFilter`, `terminate`),
which are unreachable: they switch `fs:[0]` frames, call funclets with
another function's ebp, take register arguments and jump without
returning, which an override cannot do, and none of it can run.
Hand-written functions with a `__try` leave it out but keep their
exception registrations (above).

### Typed views of game structures

Game code works with structures: the map, cities, units, the rules data. Hand-written
code sees them through typed views (`civ3/include/civ3/guest/view.h`), so that it reads
`map.width()`, not `rc::rd32(c.mem, map + 0x168)`. On the native branch each view refers to the host
storage for its layout. Embedded objects and pointer arrays use their native
sizes and alignment.

The save codec walks named fields in file order for the city, unit, player, tile and
world records. Its reader accepts a prefix ending inside a field. Its writer zeroes
the gaps between fields. The legacy UNIT and LEAD readers use the same field walk for
their headerless ranges (`civ3/include/civ3/engine/dataio.h`, `saved_fields.h`).

- **Views.** A view is a handle on a structure, as a reference is: `the_map(c)`, `*city.tile()`,
  `City(c, p)` for a `gaddr<City> p`. It holds no global, so the code runs in the tester as
  in the game, and views copy, compare (`==`) and test (`if (city)`) like pointers. A view
  of the same place as another type is a cast: `form.as<Window>()` (a structure that begins
  with another, or a class's base in a flat layout), `civ3::cast<U>(c, x)` for what any view,
  proxy or pointer refers to, `civ3::containing<Outer>(part, offsetof(...))` for the
  structure that embeds a part (the original's subtraction of the part's offset), and
  `view.member_at<U>(offset)` for a part that no field names.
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
  (`map.tiles()[i]`). Every proxy's `ptr()` is its own place, as `&field`, the
  pointer to pass on. A fixed array is an `Array<P, N>`, with the element size taken from
  the proxy, and a structure in place (`embed<V>`) is its view, returned `const`, so that
  assigning to it, which would rebind a temporary, does not compile. `char[N]` is a
  `Text<N>`: a `std::string_view` up to the NUL, and `set()`, which copies and pads like
  the original's `strncpy`. A pointer to a structure that has no layout yet (a view only
  declared) can be declared and its address read.
- **One `Layout` struct per structure is the one declaration of its layout.** It is a
  plain struct with explicit padding, `static_assert`ed field by field against the
  documented offsets (`offsetof`) and in size. No code reads memory through it. It is
  what the view's accessors are derived from, by one `CIV3_FIELDS(name, ...)` of its fields; the type
  to cast to in a debugger; and the real structure once the game's state leaves guest
  memory (#440).
  MSVC 6 aligns fields naturally, as the hosts' compilers do, and the asserts catch any
  difference.
- **Text labels** are read by their byte offset in the labels' table, which
  `civ3/include/civ3/game/labels.h` names.
- **C++ classes** are declared flat, as MSVC laid them out: the vfptr and any vbptr are
  fields, never C++ inheritance in a layout: `vptr`, whose proxy takes and gives a
  `Vtable`. A view's named virtual
  methods (`CIV3_VIRTUAL`, "The guest backing") and its `call_virtual(c, slot, {args})`
  call through the vtable as `civ3::call_virtual` does. Bitfields are the containing
  integer with named masks, as the machine code tests them.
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
(`civ3/include/civ3/game/map.h`, `engine/dataio.h`). They declare the map's fields that its coordinate helpers use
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
tester's state kinds.

`ctest`'s `view_test` checks the views on a small guest memory, with every field
unaligned on the host (`civ3/test/view_test.cpp`); the `_arm64_paths` variants do the
same with ARM64's NaN code paths. In gdb, `source
tools/gdb/civ3_views.py` prints a proxy as the value it refers to and a view as its
layout's fields in guest memory; by hand, `p *(civ3::MapLayout *)(map.mem + map.addr)`.

### Levels of hand-written code

A hand-written function replaces the original, but it can still be little easier
to read than the translation: one that keeps the original's frame, registers and return addresses
is a transcription. So each one in
`civ3/overrides.toml` has a `level`, which the recompiler requires of every
hand-written function and refuses on a recompiled one:

| Level | The code | What it still keeps of the original |
|---|---|---|
| `faithful` | the frame and locals in guest memory (`civ3::push`), register by register where the original is | the frame, the scratch registers, the return addresses its calls push |
| `readable` | C++ locals, plain control flow, typed views; in guest memory only the locals whose addresses it passes on | its results, its writes to guest memory (the argument slots the original uses as variables among them), its calls in order with their arguments, and only the frame bytes and the parts of ecx and edx that `tools/tester/data/kept.toml` lists for it ("What a hand-written function keeps") |
| `native` | a C++ signature (views, integers, `bool`, guest pointers) that hand-written callers call directly (#83, "Native functions") | the guest ABI only in the adapter that indirect calls, the tester and the shadow check's originals use |

A function moves up to `readable` when it keeps only what the next section says it has
to, and to `native` when it also has a C++ signature ("Native functions" below): the
map's coordinate and tile helpers, the random generator's constructor and the C
runtime's functions that hand-written code outside `civ3/crt/` calls are. A
function's level is the lowest that describes its code. No override of the game's is
`faithful` any more; the DCL's internal functions, which are not overrides, are
written that way. The level says how the code is written, not what
the tester compares: it compares every function by its `keeps`.

### Native functions

A `native` function (#84) is a C++ function in a namespace, with C++ parameters and
result, which hand-written callers call directly. Only its adapter, `civ3_<name>`, has
the guest ABI, and indirect calls, the tester and the shadow check's recompiled
originals reach the function through the adapter. `civ3/include/civ3/guest/native.h` has the mechanism:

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
  guest code through it, and it runs with c.esp at a return address, whether it is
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
  of the process (the allocator and the array iterators, `tools/tester/crates/gen-stubs`), and a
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
  pointer, because the callees it is passed on to take guest addresses: a `gaddr<T>`
  (`civ3/guest/view.h`), the layouts' guest pointer, with `const` for what the function only
  reads (`gaddr<const char>` for a C string, `gaddr<void>` for bytes, `gaddr<CrtFile>`
  for a stream), which converts to `gaddr<void>` and to its `const` form as a C pointer
  does, casts with `as<U>()`, steps by elements with `plus(n)` (byte pointers also with
  `+` and `-`), and is never made from an integer or given back as one ("The guest
  backing").
  `std::string_view` is allowed only for read-only input that never goes back to the
  guest. A guest function's address is a `Code` (`civ3/guest/code.h`): the array
  iterators take any class's constructor or destructor as a `crt::ElementFunction`,
  which a `Code` of a function of views converts to. A structure that the original passes by value is a `by_value<V>`: its
  bytes take its dwords of the argument slots, and the function sees the view `in`
  at their place, its own copy, as the original does; a hand-written caller passes
  the view of the structure, which `civ3::direct` copies there (the new game's
  start takes the custom leader so). The adapter takes no other parameter of more
  than one dword, so `sprintf`, whose arguments after the format are a guest
  va_list that the compatibility formatting walks in guest memory, keeps its guest ABI
  (`civ3/crt/output.cpp`). Native callers with fixed formats use the typed
  host-library helper in `civ3/include/civ3/crt/format.h`.
- **Overrides that only hand-written code calls** keep their address in
  `overrides.toml` as the link to the original, and their adapter only for the dispatch
  table. The City View's are such (`civ3/ui/aerial_view*.cpp`): its art's lookups and
  loaders, its plan's size, its constructor and destructor.

The self-check's planted bugs in native functions are native functions with adapters
too, so it checks the adapters' conversions.

Hand-written callers of the C runtime's string, memory, character and number
functions call the host's C library instead (#102, #286, #441): such as `std::memset`,
`std::strchr` and `std::strrchr`, the typed views' `Text::set` (the original's
`strncpy(field, s, N - 1); field[N - 1] = 0`) and `Text::strncpy`,
`civ3/include/civ3/crt/strings.h`'s case folding, case-blind comparisons, decimal
conversions and character classes, and `scan.h`'s readers of the formats that the
game's `sscanf` and `fscanf` calls give. For the arguments these callers pass (the C
locale, strings that don't overlap, comparisons only tested for zero) they do what
the runtime's do; where an MSVC 6 quirk reaches game state or a file, such as the
character classes of a signed byte from 0x80 up, the helper keeps the original's
behaviour and says why. What the original's calls leave on the stack only don't-care
reads read. The build has no other runtime code to fall back on: of the C runtime it
compiles only the hand-written functions of `civ3/crt/` ("Dropped libraries"), each
needed by the platform or by hand-written callers (`needed_by`). The streams are the
host's C library's (`fopen`, `fread`, `fgets` and the others: "The C runtime's
streams"), called with `civ3::direct`. Allocation adapters call the platform's TLSF
heap directly; there is no hand-written copy of the CRT's allocator, retries, locks or
exit table. The launcher enters WinMain through native start-up
(`src/game_start.cpp`), which makes the heap's handle and constructs the game objects
in their original order. Host `std::atexit` owns their static lifetimes
(`platform/lifetime.h`); CRT lock bridges use host recursive mutexes. Nothing of the
runtime's own start-up runs (its command line and environment, initializer walker,
exit table and teardown, the thread data block's TLS index, the multibyte tables and
the float conversions' table), as no code of the build reads what it sets. The build
without overrides runs the original entry point and teardown.
Fixed formatting calls use the host C library with host pointers and the integer
types their formats expect (`civ3/include/civ3/crt/format.h`). The formats that are
not fixed use the compatibility formatting (`civ3/crt/output.cpp`): the battle log's
templates from `script.txt`, the victory status screen's graph labels, the network screens'
labels, the debug remarks and the Direct IP log; its code and its callers' record why
their conversions cannot be bounded. The other compatibility code records its
observable callers: random draws, the ordering of equal sort keys and overlapping
string copies. `_ftol` adapts the runtime's x87 conversion, and the array iterators
(that of classes with virtual bases among them) call guest constructors and
destructors; native arrays need neither guest ABI.

### The guest backing

On the native branch these interfaces refer to host memory. A `gaddr<V>`
holds a native pointer, a `Code` invokes a function, and a virtual table
contains callable entries. A virtual-base entry gives the offset in the
native layout. Locals whose addresses escape have ordinary C++ storage
for the duration of the call. The empty `rc::Cpu` parameter remains part
of the hand-written call signatures.

Window messages keep their numeric codes, handles, packed coordinates and
scalar parameters at 32 bits. `platform::window::Message` carries the timer
callback and its user pointer, the window timer's object, and the creation
and copy-data payloads separately at host width. Window creation delivers
its payload synchronously while the creation parameters are alive.

The following describes the reference implementation on `main`.

Hand-written code is to stop saying how its memory is kept (#442, step 2 of #440), so
that a native build can replace the guest machine under it (#443) without rewriting
the callers. Only the backing directory, `civ3/include/civ3/guest/`, touches guest
memory, the guest's registers and calling convention and the guest addresses of the
game's names; everything else goes through its interfaces, which are implemented on
guest memory here and are what step 4 implements natively.

No integer holds an address outside it (#481). A pointer is a view, a `gaddr<V>`, a
`Code`, a `Vtable` or a `Bytes` from where it is made to where it is used, so that the
native build can make pointers 64 bits wide without rewriting the callers. Every one of
them keeps its 32-bit address private, with its constructor from an address: the compiler
refuses any other code that reads a pointer's address or makes a pointer of an integer.
The one door is `civ3::detail::Backing`, which the backing's own templates use (the
views' accessors, the adapters, `civ3::direct`, the tester's and shadow check's entry
points) and which `guest_boundary` counts everywhere else (kind `integer`, at 0). What
code did with addresses has typed forms: a view's cast (`as<U>()`, `civ3::cast<U>`), the
structure that holds a part (`civ3::containing`), a part at an offset (`member_at`),
bytes at an offset (`Bytes`, `civ3::bytes_of`), pointer steps (`plus`, and `+` and `-` of
byte pointers only, so that no byte offset of the original's is read as a count of
elements), a comparison of places of two types (`civ3::same_place`), a pointer read
from a structure (`at_address`) and a function pointer's cast (`Code::as`). A dword that
holds an integer on some paths and a pointer on others, as the original's eax and
variadic arguments do, is a `Word` (`civ3/guest/word.h`), and the few places where the
original passes on a pointer's bits as an integer (an alignment test, a register's upper
half) say so with `civ3::pointer_bits`. The file and stream services take host paths
and buffers. Critical sections use the address of the lock. JGL registers its window
procedure by function pointer, and engine timers register their tick function with
the timer object as its context. Interfaces that still take guest addresses use
`civ3::to_platform` and `civ3::from_platform` (`civ3/guest/platform.h`).

CNSL keeps the loaded timer vtable word as file data. The timer constructor supplies
the live vtable. RPLE stores its text in the trailing string and writes zero for the
pointer fragment (`civ3/ui/main_screen_ends.cpp`, `civ3/game/replay.cpp`).

| Header | What it gives |
|---|---|
| `view.h` | Typed views and their proxies ("Typed views of game structures"), guest pointers (`gaddr<V>`, with `as<U>()` for a cast and `plus(n)` for a step), the casts and offsets of places (`as<U>()`, `civ3::cast`, `civ3::containing`, `member_at`, `at_address`, `civ3::same_place`), `civ3::detail::Backing`, the one door to an address as an integer, and vtables: a vfptr or vbptr field is a `vptr`, whose proxy is assigned and compared a `Vtable`, which `CIV3_VTABLE(name)` (`override.h`) and `JGL_VTABLE(name)` name by `[globals]` name; a vbptr's `virtual_base<B>(entry)` is the virtual base at the offset that entry of its vbtable gives |
| `native.h` | Native functions and their adapters ("Native functions") |
| `virtual.h` | Named virtual methods: `CIV3_VIRTUAL(tile_xy, tile_xy_slot, Tile(int32_t, int32_t))` in a view's body declares `map.tile_xy(c, x, y)` and `map.tile_xy_at(c, depth, x, y)`, whose parameters and result convert as a native function's |
| `code.h` | Guest function pointers: `Code<Sig, Convention>` is called as `f(c, args...)` or `f.at(c, depth, args...)`, is a layout field type, and `code_of<&fn>()` is a native function's entry, which `CIV3_ADAPTER` resolves where the module's names are, so that code passes a function, not `civ3::entries::<name>` |
| `frame.h` | Locals whose addresses a function passes on: `Frame(c).local<T>(at)`, at the original's place `at` bytes below the entry esp, and `arg<T>(i)`, a stack argument's slot; a scalar is a `Local<T>`, a `Field<T>` whose `ptr()` is its address to pass on |
| `global.h` | The game's mutable globals by name: `CIV3_GLOBAL(the_map, map, Map)` (`override.h`) or `JGL_GLOBAL` in a header defines `the_map(c)`, the global's view or proxy as a layout field of its type gives it (a view, `Field<T>`, `Array`, `Text`, `Ptr`), so that code names the global, not `civ3::globals::<name>`. `CIV3_GLOBAL_INIT` and `JGL_GLOBAL_INIT` carry a non-zero global's initial image value for `--check-literals` (#482), and `global_ptr<&accessor>()` gives a pointer to another global for initializers |
| `literal.h` | The images' strings and constants in source: `CIV3_STRING(str_x, "text")`, `CIV3_LITERAL(days_per_year, float, 365.25f)` and their `JGL_` forms define a `Literal` of the `[globals]` entry, whose `get()` is the value and `ptr()` the image's copy, the address the original passes on. `Civ3Remaster --check-literals` (ctest's `source_literals`) maps both images, compares each literal, global initial value and vtable/vbtable with them, and fails on any declared mutable global whose non-zero image bytes have no initial value in source |
| `vtable.h` | The images' vtables and vbtables in source (`civ3/engine/vtables.cpp`, `jgl/vtables.cpp`, #483): `CIV3_VTABLE_DEF` / `JGL_VTABLE_DEF` list each slot as a hand-written function (`CIV3_VSLOT` / `JGL_VSLOT`), pure virtual trap (`CIV3_VPURE` / `JGL_VPURE`) or dropped trap (`CIV3_VDROPPED` / `JGL_VDROPPED`), and `CIV3_VBTABLE_DEF` lists virtual-base offsets; `--check-literals` checks completeness, slot counts and every entry against both images |
| `word.h` | `Word`, a dword of either kind, its field proxy, `pointer_bits` and `above_signed` (the original's signed comparison of two addresses) |
| `platform.h` | `civ3::to_platform` and `civ3::from_platform`, the conversion between typed game pointers and the numeric addresses used by guest platform calls |
| `bytes.h` | Bytes that no view describes: a buffer, a record's byte format or a C string behind a guest pointer (`Bytes(c, p)`, `Bytes(ptr_field)`), with `at<T>(offset)`, `str()`, `ptr<V>()`, the audited copies (`copy`, `fill`, `strcpy`, `strcat`, `copy_forward`), and `deref(c, p)` for `*p` |
| `hand_written.h`, `override.h`, `jgl_override.h`, `call_guard.h`, `shadow_run.h` | The guest ABI's definitions and calls (`CIV3_CDECL` and the others, `civ3::call` and the others, `A(i)`), the call guard and the shadow check's entry |

On guest memory each interface makes the same guest reads, writes and calls as the
code it replaces: a named virtual method or a `Code` call goes through the same
`rc::call_indirect` with the same arguments at the same depth, a frame's local is the
original's frame slot and a `Bytes` write is the audited helper's. So the call guard,
the tester's call log (stack addresses as constants, `POPUP_ANCHOR`'s offsets), its
`ANSWER_SITES` and the kept bytes see what they saw before, and a file moves to them
under today's tester. A literal's `ptr()` is the image's address, and every tester
state holds the image's bytes there (`tools/tester/README.md`, "Reachable states"),
so reading the value from source instead of guest memory changes no comparison. The
exe's one large picture, the fog of war's (`fog_pixels`, 0xa2000 bytes), is not a
literal: it is `Art/Terrain/FogOfWar.pcx` of the base install byte for byte, which
the native build loads instead (#449).

`ctest`'s `guest_boundary` holds each file of `civ3/` and `jgl/` outside the backing
directory to its count in `tools/tests/guest_boundary.baseline` of what is left of the
guest machine (`tools/tests/guest_boundary.cpp` says what counts): an `rc/` include, an
`rc::` name but `rc::Cpu`, a member of `c`, `A(i)`, `civ3::ptr` and `civ3::addr`, the
raw copies, the guest ABI's calls, `civ3::globals`, `civ3::entries` and
`civ3::imports`, the guest ABI's definitions (`CIV3_CDECL` and the others, below
level `native` whatever `overrides.toml` says), and `civ3::detail::Backing`. A count may only fall, in the commit
that lowers it (`build/guest_boundary_test . --write`), and each area's migration takes
its files to 0 (#446, #447, #448, #450, #455). The `rc::Cpu& c` parameter and the
stack depths stay until the guest machine is stripped (#445), as the tester compares
the addresses of stack locals. The shadow check (`civ3/state/shadow*`) and the views'
unit test (`civ3/test/`) are guest-only and go with the tester, so they are not
counted.

### The C runtime's streams

The game's files go through the C runtime's streams, which are the host C library's
buffered files (`civ3/crt/streams.cpp`, on `platform/stream.h`): opened by the guest's
paths through the platform's file system (`platform/file.h`), and in Windows' text
mode where the game opens a stream in text mode, as its text files are written for
it (CR LF read as LF, a Ctrl-Z ending what is read, LF written as CR LF). A `FILE` stays
in guest memory, owned by the stream adapter, as the game's handle on its
stream: the game reads its end-of-file flag and its `_file`, and the formatted
output and input (`fprintf`'s and `fscanf`'s work in hand-written code) call
`_flsbuf`, `_filbuf` and `_ungetc_lk` for each byte, as its buffer stays empty. That
work locks the critical section after the `FILE` (`civ3::crt::lock_stream`). The
adapter creates and releases it with the file; neither the CRT's stream table nor its
global stream allocator needs initialization.

These functions have `platform = true` in `overrides.toml`: the recompiler takes them
as hand-written, and the tester runs the original in their place, as a `recompiled =
true` entry's ("Copies and their places", `tools/tester/README.md`), since what it
compares is the original's guest memory, which the host's streams don't keep. So do
`rand` and `srand`, whose state is the host thread's (`civ3/crt/rand.cpp`), and the file
system's functions (`civ3/crt/fileops.cpp`), which set no errno, as nothing reads it.
The golden master checks them. Without the original's buffers, the heap's blocks after a
stream's open land elsewhere than the original's, which only a read of memory that no
object of its own set can see (`docs/re/departures.md`, "The culture of a player not
started").

### Spins waited out

Where the original spins on the clock between the ticks of a loop, a hand-written
function may wait instead (#58): the spin keeps a core busy and does nothing else. It
is one of the two changes of the original's timing that hand-written game code makes on
purpose, with the repeated rounds below (the other departures, `docs/re/departures.md`,
are reads of memory that nothing set), and it is allowed only on these terms:

- **A cycle the recompiler proved.** The function's entry in `overrides.toml` declares
  the wait: `waits.<name> = { spin = [<block>, ...], clock = "<import>", why = "..." }`,
  the cycle's blocks in order, the import it polls, and what can change the memory the
  cycle reads while it spins, with the addresses of that code. The recompiler proves
  the cycle against the original's CFG (`overrides::check_waits`): the function is
  hand-written, each block has an edge to the next and the last to the first, the
  cycle's one call is of the clock's IAT slot (`call [slot]`, or a register whose every
  write that reaches the call loads the slot), and nothing in it writes memory but that
  call's return address, nor is a string, I/O, interrupt or x87 store instruction.
  Nor does it carry anything from round to round in the registers or the flags: in
  one round, walked in the declared order, no part of a register that the cycle
  writes, nor any flag it writes, is read before the round has written it (the call
  writes eax, ecx and edx); nothing but the call writes esp; and it uses no register
  but the general-purpose ones and the flags (a memory operand's default segment
  read) and leaves the x87 stack alone. One round is enough: what the cycle writes
  is not live into its first block, so each round is a function of the clock's
  answer alone, and a loop that counts its rounds (`inc ebx; cmp ebx, 400`) is
  refused. It is strict on purpose: a cycle that needs more is a new decision. For each proven
  wait it writes a token into `civ3_names.h`, `civ3::spins::Proven::<function>_<name>`,
  which only `Proven` can make (`platform::timer::Spin`, `platform/timer.h`), and
  `platform::timer::wait_until` takes one. A function without a proven wait has no
  token, and its call does not compile. `recomp report --check` (ctest's
  `report_check`) fails where `civ3/` names a token other than once, or outside the file
  that defines its function, where a statement names `wait_until` without a token, and
  where anything names `Spin`. The check is of files, not of the function's body:
  finding a native function's body in its file would need a parse of C++ that could
  misfire, and the token's one naming and its file bound the misuse enough. jgl.dll's code has no tokens: the recompiler refuses a
  wait of `jgl/overrides.toml`.
- **Every other call unchanged, and the original's condition deciding each tick.** The
  loop keeps the original's statements and every one of its clock queries, and adds
  one call where the original goes round again at once:

  ```cpp
  last = timeGetTime();
  while (!done) {
      if (timeGetTime() - last > 50) { last = timeGetTime(); draw; drains; }
      else wait_until(c, spins::Proven::credits_run_tick, last + 51);
  }
  ```

  The wait may return at any time, and its caller tests the original's condition again
  after it. It does nothing the guest sees: no guest memory, messages or timers. In
  real time it sleeps until the clock reads the due. In deterministic mode it moves
  the virtual clock on by what the spin's queries before its last would have
  (`platform::clock::skip_queries_until_us`, of a clock at any microsecond), so that
  the caller's next query reads what the original's last one does and the session
  stays the same as `Civ3RemasterWithout`'s, which spins; a due not ahead of the
  clock traps there, as it is not the condition's. `CIV3R_WAITS=spin` makes every
  wait return at once ("Testing aids").
- **The checks.** The token; the golden check, with no hash waivers, which the
  deterministic clock's exact skip makes possible; the tester's two models of the wait,
  a jump to the spin's last read and an early wake, against which the original is
  compared on everything, the clock included (`tools/tester/README.md`, "Stubs,
  callbacks and the call log"); the self-check's plants, a due a millisecond late or
  early and a tick taken after the wait without the test; and the count of waits in
  `tools/tester/data/waivers.txt`, so that a new one changes that file in the same
  commit.

It is not a licence to pace a loop that does work each round: a loop that counts
passes changes what it does with its pace and needs an analysis of its own, and one
that redraws is paced only as "Repeated rounds waited out" (below) allows.
`platform::timer::sleep` stays the original's `Sleep` and nothing else: the tester's
call log fails a sleep the original does not make. The original itself sleeps out what
is left of an interval, after measuring it with `timeGetTime`, in a button's release
(`button_release`, 0x0060b58d) and a scroll bar arrow's repeat
(`scroll_bar_arrow_repeat`, 0x0060df67).

### Repeated rounds waited out

Where the original redraws a screen as fast as it can until the input ends it, a
round of its loop may repeat the one before it exactly: the same picture, memory,
sound and input (#60). The victory screen's run (`victory_screen_show`, 0x005ce750)
and the Historical Ranking's (`rank_view_show`, 0x00589610) did so at 60 rounds a
second, the blit charge's pace (docs/presentation.md, "The cost of a blit to the
window"), most of the time they showed. A hand-written function may drop such
rounds, and only them, on these terms:

- **A cycle the recompiler proved.** The function's entry in `overrides.toml`
  declares the round: `waits.<name> = { round = [<block>, ...], why = "..." }`, the
  cycle's blocks in order and what can end a still, the time and the input, with the
  addresses of the code that reads them (a wait has either `spin` and `clock` or
  `round`). The recompiler proves the cycle against the original's CFG
  (`overrides::check_round`): the function is hand-written and the blocks a cycle, as
  for a spin; no instruction of it writes memory but a push at the new top of the stack
  and a call's return address, nor is a string, I/O, interrupt or x87 store
  instruction, nor reads memory below esp, and nothing in it jumps away but calls that
  return; esp at the end of a round is where it was at its start and never above it,
  followed through its pushes, calls (a direct call's callee and an import pop what
  their returns pop, refused where that is not known; a call through a pointer is
  taken only with no arguments pushed for it, which pops none, as the hand-written
  calls check at run time, `detail::check_pops`) and `add esp`, and nothing else
  writes esp; and it carries nothing between rounds in the registers or the flags
  (`carried`, as for a spin, but every call, direct or indirect, writes eax, ecx, edx
  and the arithmetic flags: callee-saved registers survive a call, the convention the
  proof relies on). The original may also go round another way between two of its
  rounds (the ranking's phases' loop, 0x005896b9 to 0x00589673, around its cycle), so
  the proof covers the loops the cycle is in, every block reachable from it from which
  it is reachable (`overrides::check_loops`): their other blocks may write memory and
  call, but have no string, I/O or interrupt instruction, no x87 instruction that
  moves the x87 stack or stores, no register but the general-purpose ones and the
  flags, and nothing that jumps away but calls that return; esp at the cycle's first
  block is the same on every way round (a block reached at two depths is refused);
  and of W, every register part and flag that an instruction of the loops writes,
  nothing is live at the cycle's first block along the ways that stay in the loops (a
  liveness to its fixed point; an exit out of the loops does not count, as what the
  code after the loop reads is not carried between rounds). The repeat check compares
  memory, the screen and the effects, not the registers; with this, at two
  consecutive waits with the same memory the registers outside W hold what they held,
  as the loops never write them, and those in W are dead, so the machine is in the
  same state and the next pass repeats the last whichever way it went round. A loop
  that counts its passes, in a register (`inc ebx; cmp ebx, 400`, also in an outer
  loop: `inc ebp; cmp ebp, 3`) or in memory of its cycle (`inc dword ptr [esp+10h]`),
  is refused. For each proven round it writes a
  token into `civ3_names.h`, `civ3::rounds::Proven::<function>_<name>`
  (`platform::window::Round`, `platform/window.h`), a type apart from a spin's, which
  only `Proven` can make; `platform::window::frame_wait` takes one. `recomp report
  --check` holds the round tokens to the spins' rules: named once, in the file that
  defines their function, no statement naming `frame_wait` without one, and nothing
  naming `Round`. jgl.dll's code has none.
- **One call added, and the loop otherwise the original's.** At the end of each
  round, where the original goes round again at once (after its pumps), the loop
  calls `frame_wait` with the token and a still: given a reading of the clock that the
  round made, the reading until which the round's draw stays the same, or none while
  it animates, from the draw's own compares (`remark_still`, `blink_still`). It
  returns nothing, so that the loop cannot learn why it woke, and does nothing the
  guest sees: no guest memory, no clock query, no message dispatched.
- **What the platform sleeps on.** The platform keeps, for the round since the last
  call (main thread): its readings of `milliseconds()` and `ticks()`, the first and
  the last; whether it read another clock (the performance counter, the calendar);
  whether the platform ran guest code (a window procedure for any message, a timer's
  callback, on any thread); and a count of effects, what guest code asks of the
  platform besides drawing, reading the clock and peeking at messages (sound.dll's
  calls that change what sounds, files and settings written, the pointer and the
  windows changed, timers and messages started, movies). In real time the wait
  sleeps only after a round of the same loop (the same token and esp as the call
  before) that made a reading and no other clock's, ran no guest code by the
  platform, leaves no input waiting (a key's or the mouse's message, or an
  activation), and whose still at its first reading has an end that its last reading
  and the clock are both before (`platform/rounds.h`, `would_sleep`); then until that
  end, a touch's long press, a host event (handled as the pumps' peeks handle it, its
  input queued for the next round) or a timer's callback on its own thread. Every
  other round it holds to a slot of its own of 1/`UpdateRate` seconds, which with the
  blit charge in place costs about nothing. `CIV3R_WAITS=spin` makes it return at
  once ("Testing aids"). A timer's callback that runs between the round's end and
  the sleep's start ends the sleep before it begins.
- **A sleep is followed by a round of the cycle.** The wait sits before the loop's
  test, so a still may not be claimed for a round after which the loop leaves
  without the platform having run guest code: real time would delay the exit. The
  two loops leave only through input (done, the close, the result's phase's end, all
  from the input's handlers) or through a draw outside any still (the wait's and the
  strike's ends of their phases). A round that reads the clock first before the
  still's end counts as one that real time drops however late its later readings
  are (`platform/rounds.h`, `dropped`): in the original it began before the end. So a
  still claimed where a phase ends fails at the round that comes back to the cycle,
  which reads the next phase's start first, and the tester fails a run that ends
  with a wait armed.
- **Deterministic mode runs every round.** It never sleeps, moves the clock or
  queries it, so the session is the same as `Civ3RemasterWithout`'s by construction;
  a skip as the spins' is not possible, as a drawing round's cost on the virtual clock
  is no constant that the recompiler can prove (its callees query clocks, and the blit
  charge depends on the work since the last blit), and the session script's steps are
  taken at the pumps of the rounds a skip would remove. Instead it checks the rounds
  that real time drops: where real time would sleep it records a hash of guest memory
  (`platform::host::rounds::memory_hash`: every committed page of the address space but
  the host's thunks and the stack below esp), the screen's hash and the count of
  effects; a round after it of the same token and esp that ran no guest code by the
  platform and whose first reading (if any) is before the still's end must leave all three as they
  were, or the game traps, naming the cycle and what changed. So every golden session
  that passes these screens checks every round that real time drops
  (`CIV3R_ROUNDS_LOG=1` logs each round armed and compared).
- **The checks.** The proof and its token; the golden check, with the repeat check
  on and no hash waivers; the tester, whose `frame_wait`
  (`tools/tester/platform/frame_wait.cpp`) returns at once and runs the repeat check
  on the tester's world of rounds (`tools/tester/README.md`, "Stubs, callbacks and
  the call log"); the self-check's plants, a still that ends a millisecond late,
  stills that take a fade or the next blink's cycle for steady, and the wait before
  the round's pumps, whose harmless twin, the wait left out, is the original's
  rounds, and a still claimed in every phase of the ranking; and the count of rounds
  in `tools/tester/data/waivers.txt`, so that a new one changes that file in the same
  commit.
- **What the stills are checked against.** The tester's states of the runs draw
  with models of the draws (callbacks whose compares are the original's, citing its
  addresses), so the stills' exact edges, a millisecond before, at and after each,
  are checked against the models; against the real draws they are checked only by
  the golden sessions' repeat check, at the rounds' own cadence of about 1/60 s. An
  edge off by a millisecond cannot matter in real time: the original itself looks at
  the clock once a round, 1/60 s apart, so where within that frame a change shows is
  not the game's. A missed branch, a fade or an animation taken as still, is a whole
  span of rounds that change, which the sessions' repeat check catches wherever their
  rounds fall in it.

It does not cover loops that count their passes, pump input every Nth pass or scroll
in fixed steps, nor rounds whose picture depends on the time continuously (the
remark's fade, the ranking's bulbs, strike and blink's fade), which run as before.

The map's animation loops are the first kind, and each was analysed and left as the
original's, paced by the blit charge (#427, where each loop's decision is): the
animator's plays (`animator_run`, `animator_wait`, `animator_play_unit`), the waits for
pending moves (`unit_animate_move`, `unit_animate_moves_together`,
`unit_animate_strike_flight`, `main_screen_end_human_turn`) and the battle's slide
(`unit_animate_battle_move`). None of their passes repeats another: each steps the
animations by the time since the pass before, and a move's pixels are cut to whole
ones each pass (docs/presentation.md, "The cost of a blit to the window"), so dropping
or delaying a pass changes how long a move and an animation last, where the 400-pass
cap cuts an animation off, and when the input is pumped. With the charge they already
sleep between passes. Neither rule above may be stretched to them; a loop of theirs is
paced only by a new rule of the same strength, decided on its own issue.

### What a hand-written function keeps

What a function leaves below its esp and in ecx and edx is read later: by
uninitialised locals and slots that `push ecx` reserves in code that runs later on
the same stack, and by callers (`docs/re/stack.md`). The stack audit and
`registers.rs` find those reads, and the stack audit's poison experiment what they
change: of the dead stack, the bytes that a stack temporary carries into the
game's date, which every save holds, and which nothing reads, in the game or in a
save loaded again (#131), and the great leader's order, an unset local whose
reading the rewrite does not reproduce (a departure, `docs/re/departures.md`, #329);
of the registers' merges, nothing. The reads' classes are
in `docs/re/stack.md`, "Classes". Decisions:

- **Don't-care bytes are not kept.** They change neither the game's course nor its
  saves, so a function need not write them. Some reach memory that the memory
  hashes cover, at addresses that move (heap objects), which is why the golden
  master compares by value (above). Until #102 they were kept, about 1100 bytes of
  57 functions, mostly saved registers and locals of the
  engine's decoders and the C runtime at the depths an uninitialised local higher
  up finds (#72). `tools/tester/data/kept.toml` (`recomp audit --kept`, which `tools/tests/kept.sh` runs)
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
  code leaves in them. A callee may write anything below the esp it is called
  from, and the call guard makes that so on every call from hand-written code
  (`detail::scribble` in `civ3/include/civ3/guest/hand_written.h`): the stack below that
  esp is filled with the stack poison's byte, 0xa5, before the call and after it,
  so a local kept there and read after the call, or handed to the callee, reads
  the fill whatever the callee of the day pushes. A local left below a plain call
  once worked only while its callee pushed too little to reach it. The tester's
  builds always fill 0x8000 bytes (the deepest kept local is at 0x62e4); the
  game's fill 0x200 where `CIV3R_CALL_SCRIBBLE=1` ("Testing aids") and nothing
  otherwise. The tester's platform layer stands for host code, which writes
  nothing on the guest stack, so its calls of the import stubs take no guard
  (`civ3::platform_import`). The tester compares each dead byte by its last writer's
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
  site: `holder_at`). A local whose address the original passes on
  (a buffer, a structure a callee fills, a count) stays in guest memory at the
  original's place in the frame, for the callees that reach past it (the text
  reader's long key, the 8-bit decoder's palette load); the tester checks it only
  through what they read and write. The other locals are C++ locals.
- **Bytes that matter** (the date's) are kept, as the runs read them.
- **Registers**: a function leaves in ecx and edx what its callers read as a
  result or by convention, and what they push to a slot that a run reads
  (`kept.toml`, from `registers.rs`'s known reads and the runs'), as part of its
  convention. Merges, pushes that only reserve a slot, the CPU-info library's
  `cpuid`, `or r, -1` and unreachable code need nothing. Nor do the reads
  that native code took the place of, which the audit builds still run: a
  native function's read after its own call of the function that left the
  register (it takes the result as C++ and reads nothing else of ecx and
  edx after a call), a slot of a native function's own, and an argument of
  a function that only native callers call, whose pushes are values of their
  own (`audit.rs`'s `replaced`). A read of what a native function's caller
  left, on its entry, still counts, as do reads in code of a lower level,
  which may read `c.ecx` or `c.edx` after a call. That merges change
  nothing is known for those the runs reach; the others are merges by the
  same rule (`registers.rs`).
- **The evidence may be dynamic only.** A function may drop the frame bytes no run
  reads, and the register parts its callers may read only through a pointer
  (`maybe`) when no run reads them, though the runs do not cover all its callers'
  paths (coverage, "Testing aids", says which functions they reach, though not
  which paths). What an uncovered path reads is what
  happens to be at that depth, as for the reads the runs saw, which change nothing
  but the date; the golden master's sessions would show a difference in what they
  cover; and when the sessions grow, rerunning the audit adds to `kept.toml` what
  they read, which the tester then requires. The static candidates
  (`docs/re/stack.md`) list the reads no run reaches, to look at where a function's
  callers have such paths.

The report of how far this has got is a subcommand of the recompiler, as it needs the
call graph:

```sh
tools/tests/recomp.sh report game_gog/Conquests/Civ3Conquests.exe \
    [--out out.bin] [--functions out.tsv] [--coverage <session>.tsv ...] [--check]
```

It counts functions and instruction bytes by level (and recompiled, which no function
of the build with overrides is) and by area (`--out` has the report's data; `recomp
dump` prints it). Import thunks are not counted, nor the strays of a hand-written
function (its `stray` in `overrides.toml`): places inside it that the scan for code
pointers takes for entries from data that holds no pointer. Nothing calls a stray, so
the build with overrides compiles none of a hand-written function's, as it compiles
none of its original; the builds that compile the originals keep them. Code that two
functions share counts in both. The areas (`tools/tester/data/areas.toml`):

- **the C runtime**: its run of code, from operator delete to the import thunks after
  it, which `areas.toml` also gives a dropped library (`libraries.crt`), listed apart;
- **the engine**: its run of code after the game's (#275), from the arena to the last
  function before the GameSpy SDK's last run, but the libraries' code in it, hand-written
  functions included;
- **the engine** and **the game** elsewhere: for hand-written functions, the folder of
  `civ3/` that defines them (`engine/`; `game/`, `net/` and `ui/`). A few of the engine's
  objects (DataIO, the ini file's path) are among the game's, so the rest, which no folder
  of `civ3/` defines, is one area, **game or engine**;
- **third party**: the statically linked libraries that no issue drops. There are
  none: PKWARE's DCL, the functions that its entries (`crc32`, `implode`, `explode`)
  reach, short of the C runtime, and the libraries whose entries `civ3/libs/` has are
  dropped, and the report lists them apart;
- the exception-handling funclets after everything else (`.text$x`), which are a dropped
  library too (`libraries.funclets`), listed apart. A funclet outside a library would
  count in its function's area: the one whose C++ exception frame registers the handler
  stub whose FuncInfo lists it.

The game's code, the game and the game or engine, is also counted by subsystem (#112):
the map, units, players, cities, the cities' founding, capture and loss, the player's
turn, the trade network and the path search, combat, and the scenario data (the
records of the rules and their readers). A subsystem is given by its seeds in `areas.toml`: names of
`overrides.toml` (patterns), addresses, and its classes' vtables. A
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
funclets go with their function. The rest is "shared" where every path to it goes through
some subsystem's code, if through no one subsystem's seeds (a helper that two subsystems
call), and in "none" otherwise: code that something outside the subsystems reaches.
The rows add up to the two areas' rows; with `--coverage` the report also gives what the sessions reach of each
subsystem.

`--functions <file>` writes every function, a line each: its address, name, bytes,
state (its level, `recompiled`, `dropped`, `trap`, `thunk` or `stray`), the function of
a funclet, its area, subsystem, and its callers, the functions that take its address,
the data slots that hold it and its callees.

jgl.dll has a report of its own (`recomp report game_gog/Conquests/jgl.dll`), from its
areas file `tools/tester/data/jgl-areas.toml` and the hand-written code of `jgl/`
(`tools/tester/crates/recomp/src/module.rs` has each module's files and prefixes): its
areas are the C runtime's run of code, libpng and zlib, which are third party, and jgl's
own code, the rest. Its subsystems are the parts of #369's inventory, each given by its
runs of code (`code`) rather than by seeds: a function is the part's whose runs hold its
entry, a funclet included, and every function is in one part, so there are no shared or
none rows. `--coverage` counts what the sessions run of it from the same `.tsv` files,
which count every module's calls.

`recomp report --check`, which ctest runs for both modules (`report_check`,
`report_check_jgl`), fails on every recompiled function, naming each, as the build with
overrides compiles none: a function that is neither hand-written nor dropped would be
compiled from its original. It also fails on a dropped function or trap that data holds
without a waiver, and on a needless waiver ("Dropped libraries").

Intel's CPU-info library and the GameSpy SDK are dropped rather than rewritten (#86,
#87, "Dropped libraries"): the report lists them apart, out of the totals. A library is what its
entries reach by calls, tail jumps and the code addresses it takes, or the code
`areas.toml` gives it, and the report counts the functions of it that code
outside it calls past them: entries that `areas.toml` lacks, or library code that
they reach only through tables of functions. With `--coverage` and the counts of a coverage build's
sessions ("Testing aids"), it also says what the golden master's sessions run. The report lists, for each function still at `faithful`,
the frame bytes and parts of ecx and edx that `kept.toml` says later code reads, which
a `readable` version would have to write too, and counts those that keep nothing and
those the stack audit predates (`--out` names them). And from the analysis of the next section, for each
hand-written function whose callers read ecx or edx after it returns, the parts they
read and how many instructions read them in the end, by how (`--out` has the
instructions).

The report also gives the platform boundary (#149): each import of the exe, by DLL and
name, with the files of `civ3/` whose hand-written code calls it through its slot
(`civ3::imports::<name>`, which `civ3::call_import` and `civ3::import_at` take, and
which a few functions read to call it themselves), and apart the imports that it does
not call, which the HLE keeps for `-DCIV3_OVERRIDES=OFF` and jgl.dll. It is what tells
how far the HLE can be stripped. The callers are read from the source.

### Callers' reads of scratch registers

MSVC treats eax, ecx and edx as clobbered by a call, so a caller that reads one of them
after a call, before writing it, reads what the callee left there: its result, or
whatever its code paths happen to leave, which a hand-written function must leave too
(`civ3/game/map.cpp`'s `map_wrap_y` sets ecx and edx as the original's paths do). The
recompiler finds those reads in the original code of each module
(`tools/tester/crates/recomp/src/registers.rs`) and writes them next to the generated code, as
`build/gen/civ3/civ3_registers.bin` (and `jgl_registers.bin`; `recomp dump` prints them). It
is a liveness of the three registers in the parts that `lift.rs`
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

So the file says, for each function that a caller reads a register of or that is
reachable through a pointer (`indirect`), what its callers read after it returns
(`known`, `maybe`, `pushed` or `maybe_pushed`, each part under the strongest), and
which call sites and tail jumps read it; and for each call site with reads, the first
instructions that read them, how (`use`, `store`, `push`, `call` for a callee's entry,
`ret` for the caller's callers, `tail`). `Analysis::trace` follows `ret`, `call`
and `tail` to the instructions that read the value in the end, which is what the report
counts. A module's indirect calls into another module (the exe's of jgl's interfaces,
jgl's of the exe's callbacks) and into the HLE's host functions, whose ecx and edx are
not Windows', count as calls of its own functions whose addresses it takes. The exe calls
all of jgl through its objects' vtables, so jgl's analysis takes what the exe's code
reads after its indirect calls as maybe for each of jgl's functions that a pointer
reaches (`registers::analyze_across`, `callers_reads`). jgl's calls into the exe reach
hand-written functions (the event sink, the palette holders), and what jgl reads after
them is not added to the exe's.

The reads are the original's, whatever the caller is: a hand-written caller that keeps
the original's registers passes them on as the original does. They are of three kinds
(#71): an upper half that a 16-bit load leaves (`mov cx, [esp+4]; add eax, ecx`, in
`tile_at`, whose callers call it back to back, so that it reads the upper half
of the ecx it left itself) and whose result is truncated later; a private convention
(`_chkstk` keeps ecx, and the methods with large frames that call it keep `this` in
ecx past it); and a result (edx of the 64-bit helpers). `cargo test -p civ3-recomp
--release --locked`, from `tools/tester`, has the rules on small images, and hand-picked
functions and sites of the game's exe.

## Display and presentation

- The game renders entirely in software into GDI DIB sections (16-bit
  RGB555) in guest memory. jgl presents by copying the primary surface
  (`platform::window::present`, `BitBlt`'s for the build without overrides)
  to its window DC.
- `platform/src/surface.cpp`: a window DC draws into the virtual display's screen
  buffer (`display::screen()`, XRGB8888, current display mode sized).
- `platform/src/display.cpp`: the virtual monitor the game sees (modes,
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

## Network sessions

Multiplayer goes through the platform's network session
(`platform/include/platform/net.h`); net.h's head gives the rules of DirectPlay's
peer that it keeps. The hand-written network layer (`civ3/net/layer.cpp`,
`civ3/include/civ3/net/layer.h`) calls it directly, and its handler takes the
session's events where the original's took DirectPlay's messages. The HLE's
DirectPlay 8 objects adapt the session for the builds without hand-written code
(`Civ3RemasterWithout`, `-DCIV3_OVERRIDES=OFF`), and the layer calls what the
adapter calls in the same order, so that the two play the same game together.
The layer's functions that call the session are `platform = true`: the tester
runs their originals in their place, and the multiplayer harness and the golden
master check them. Its backend (`platform/src/net_node.cpp`) serves hot seat and play by e-mail
on this machine alone, and LAN and Direct IP games with other machines that run the
same build of the remaster, never original installs (#88). It speaks a protocol of
its own over UDP: ENet's reliable, ordered channel for a session's links, and
datagrams on the same socket for searches, which go by broadcast to the ports from
2302 on the local network and to an address for Direct IP. A session is a star
around its host: every other machine has one link, to the host, whose transport
thread passes messages on without waiting for its game and so decides the order in
which every machine hears of joins, departures and messages. The game's session
asks for host migration, so when the host leaves, each machine picks the player
that joined first of those left as the new host and the others go to it. Sockets
run on a thread of their own; what arrives reaches the game on its own thread
through `net::dispatch()` in the message pump.

A build's identity is the protocol's version, the gate's inputs key of the source
tree it was built from (`tools/hooks/inputs-tree.sh --worktree`, taken by a step of
every build, `cmake/BuildIdentity.cmake`, whose header changes only with the key)
and the MD5s of `Civ3Conquests.exe` and `jgl.dll`, and nothing of the host: players
on other platforms and CPUs play together. A host's transport refuses a machine
whose identity differs, and both players are told what differs in plain words (a
message box, or the log in a scripted or headless run). Where the key can't be
taken (no bash or git, as on a Windows machine without Git for Windows) it is
`unknown`, and two such builds can't be told apart: the host refuses one as well,
saying so, unless both players set `AllowUncomparedBuilds=1` in `[Network]` of
`civ3remaster.ini`.

Every machine of a network game runs the whole game for itself from the host's
seed, in lockstep (the steps of `0x00484260`, the desync check of `0x0046f020`), so
the machines must compute the same results. The one place the remaster's results
depend on the host is the x87 transcendentals ("The guest machine"); the game's
code executes them only to draw the Historical Ranking (`fsin` at `0x00589c82`)
and in an engine sine table that the engine's start builds only for a flag
(0x4000) its one call never passes (`0x00634102`, `0x0062045c`, `0x0056c30b`),
and jgl.dll only in its C runtime's `pow`, which libpng's gamma correction alone
calls: none decides game state.

## Testing aids

- `CIV3_DIR=<install> ./build/Civ3Remaster`, or put the binary in `Conquests/`.
  `./run.sh` builds and runs against the checkout's `game_gog/` (in `build/`).
- `CIV3R_LOG=debug|trace` for more logging.
- The debug overlay (`platform/include/platform/host/overlay.h`, Dear ImGui; the build option
  `CIV3_DEBUG_OVERLAY`, on by default and off in `CIV3_RELEASE` builds) opens with the key left of 1 (` or §):
  presentation and runtime figures, the guest heaps, the random generators'
  draws, the state hashes, the game's own debug mode, the value walk as a tree
  to browse and search, the log, and with `CIV3_COVERAGE` the calls per second.
  It only reads, but for the debug mode, which it leaves alone in deterministic
  mode; there it keeps the host's input while open, and the script's input is
  always the game's, so a session plays the same game with it open.
- `CIV3R_SCRIPT="5000 shot /tmp/a.png; 6000 click 300 400; 7000 key RETURN; 9000 quit"`
  for scripted input and screenshots (game-screen coordinates, ms since
  start), or `CIV3R_SCRIPT=@<file>` with one step per line. The commands are
  listed at the top of `platform/src/autotest.cpp`. Steps run one after another;
  a time is optional and makes the step also wait until then. Input steps
  only queue input; waits let the game run: `wait <ms>`, `wait idle
  [timeout]`, `wait change [timeout]` (until the screen differs from the
  last `shot`) and `wait stable [ms [timeout]]`. F12 saves a screenshot in
  the Conquests folder.
  `mouse down|up <x> <y> [right|middle]` holds or releases a button for dragging
  (`click` takes the same buttons),
  `wheel <notches>` scrolls (positive up), and `keydown`/`keyup` hold a key
  across steps (`shift`, `ctrl` and `alt` name the left modifier keys).
  Keep a modifier down through a wait when the control queries its
  asynchronous state; `key shift+END` queues its release with the key.
  `focus lost|gained` queues activation messages through the host input's
  handler, keeping a replay's lock keys independent of the host keyboard.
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
  `civ3-tester control -s <path> -t <s> 'click 1 2' 'wait idle' 'shot /tmp/a.png'`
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
- On Windows there is no `CIV3R_CONTROL`; `CIV3R_SCRIPT` works.
- macOS limits Unix socket paths to 103 bytes (Linux to 107), so a
  `CIV3R_CONTROL` socket in a deep temporary directory is refused at startup;
  a relative path works (the socket is made in the working directory).
- Network sessions in deterministic mode: what other machines send waits apart
  until a step begins, and a step ends only once what it sent has reached the
  transports of the machines it went to (`platform/include/platform/host/net.h`), so a
  session of several games stepped in turn by `CIV3R_CONTROL` depends on its steps
  alone; `net wait <players> [timeout]` waits, without game time passing, until the
  transport has noticed departures. `CIV3R_NET_PORT` moves the ports from 2302,
  `CIV3R_NET_LAN=<dir>` makes a search ask the hosts that write their port there
  (deterministic mode asks no other), `CIV3R_NET_TIMEOUT_MS` sets how long a link
  goes unanswered before it is lost, and `CIV3R_NET_BUILD_KEY` puts another inputs
  key in the build's identity. The multiplayer harness (`civ3-tester golden mp`,
  `docs/testing.md`, "The instruments") plays `tools/tests/mp-sessions.txt` so.
- `CIV3R_HEADLESS=1` makes no presenter, so no GPU device or software renderer:
  a test run that shows nothing. The game draws into the screen's memory as ever,
  which is what `hash` and `shot` read; `pshot` has nothing to capture.
  `CIV3R_NO_MEMORY_HASH=1` leaves the memory hash out of `hash`, a debugging aid
  that takes a large part of a short session. `civ3-tester golden` sets both,
  the second unless `--memory` asks for those hashes, and keeps each session's
  overlay under `CIV3R_GOLDEN_WORK` (the system's temporary directory by default)
  until it has hashed what the session left.
- `CIV3R_CALL_SCRIBBLE=1`, read at startup, turns the call guard on
  ("What a hand-written function keeps"): each call from hand-written code fills
  the 0x200 bytes below its esp with 0xa5 before and after it. Off, it costs a
  branch per call. `golden check` sets it for the executable with overrides.
- `CIV3R_OVERLAY=<dir>` sends every file the game writes (saves, autosaves,
  `conquests.ini`, its temporary files) to `<dir>` instead of the install, so
  tests never modify the install and each run starts from the same files.
  `CIV3R_OVERLAY_HIDE=<folder>,...` (relative to the install) leaves what the
  install holds in those folders out of the game's view, as if the overlay had
  deleted it; `civ3-tester golden` hides `Conquests/Saves`, so that the Save
  dialog and the autosaves' rotation see only a session's own saves.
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
  `civ3-tester golden` replays sessions this way (golden-master testing,
  see `docs/ROADMAP.md`; how to run it: `docs/testing.md`, "The
  instruments"). It hashes the game's autosaves too, the saves made through the
  Save dialog, and the Hall of Fame's high
  scores and the campaigns' record that a session leaves, from empty files that hide
  the install's. The sessions are defined in `tools/tests/golden-sessions.txt`, whose
  comments say what each plays and why;
  `civ3-tester golden --sessions=<session>,...` plays only those, and `golden list`
  prints each one's definition and the files it depends on. `civ3-tester savediff` shows
  where two such saves differ, by record,
  and leaves out the bytes the game saves without having set them with
  `--unset`, as `civ3-tester golden` hashes the saves with `--unset`.
  It reads the saves the game compresses too, which it explodes.
  `civ3-tester savedebug [--off] save.SAV` turns the game's debug mode on
  or off in a save (the game object's `debug_bits`), keeping the file it
  replaces as `save.SAV.bak`. Debug mode can create units, give
  gold and techs, add buildings to any city and work a foreign city's
  screen; its see-everything bit changes the AI's
  choices too, so a save set up in it is saved again with `--off`.
- `civ3-tester golden seeds [--seeds=<n>] [--first=<k>]` checks map
  generation beyond the golden master's six maps: it generates a map for
  each of many seeds (60 by default), each with other World Setup settings
  drawn from it, with each pair of builds with and without overrides, as
  `golden check` pairs them, and compares the value hash after the start
  and the start's autosave without its unset bytes, seed by seed.
- `CIV3R_WATCH=1`, with `CIV3R_DETERMINISTIC=1` in a window, is for watching
  a scripted session: the virtual clock sleeps rather than run ahead of the
  host's (time it fell behind is not made up), the sound it renders plays,
  and the window's input and focus are ignored, so the session is the one it
  replays. `civ3-tester golden --watch[=<session>,...]` plays its sessions this way,
  one at a time, with `CIV3R_SETTINGS=<file>` (settings read from that file
  instead of `civ3remaster.ini`) holding the game at 1024x768.
- `CIV3R_WAITS=spin`, read at the first wait, makes the waits that take the
  place of the original's spins return at once, in every mode ("Spins waited
  out"), and the frame waits return at once in real time, without their
  slots ("Repeated rounds waited out"): the loops go round as the original's
  do, for bisecting a golden-master difference and for comparing the
  processor time a screen takes.
- `CIV3R_ROUNDS_LOG=1` logs each round that the deterministic repeat check
  arms on and each it compares, with the time its hashes took ("Repeated
  rounds waited out").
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
  with their paths to `<n>_values.txt`, and `civ3-tester golden` keeps them per
  session with `VALUE_DUMP_DIR`. `CIV3R_VALUE_COVERAGE=<dir>` writes what
  each hash's walk read (`<n>_covered.txt`), the HLE's allocations
  (`<n>_hle.txt`) and, in a stack audit build with the heap audit on, the C
  runtime's heap blocks (`<n>_blocks.txt`); with the memory dumps,
  `recomp value-coverage` lists what changes between hashes that
  the walk leaves out, by heap allocation site, global or page
  (its `VALUE_COVERAGE_DIR` runs the sessions so). What the views
  don't declare is not in it:
  of the exe's data (0x00680000 to 0x00cd0b04) it walks the game object
  (0x00a52658, 0x518 bytes), the unit and city lists (0x00a52e80 and
  0x00a52e68), the players (0x00a52e98, 0x41c80 bytes), the scenario up to
  its map's first 0x1f4 bytes (0x009c3508, 0x4058 bytes), the units on each
  tile (0x00a52dd4), the trade network (0x00b72888) and the replay log
  (0x00c88588), and what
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
  recompiler (`--stack-audit`) gives each guest access and each of the
  audit's hooks the address of its instruction (`rd32_at`; the helpers of
  `rc/guest.h` that access memory, such as `rep movs`, take it from a store
  before them, `rc::audit::at`), gives the hooks the register parts each
  instruction reads and writes (`registers.rs`), and kills what is below
  esp every time esp may have risen: inline for a pop, a return or an `add
  esp` of up to 32 bytes (`rc::audit::freed_by`). `rc/audit.h` keeps a shadow of the guest
  address space, a byte per guest byte that is 0 where the audit has nothing
  to say: a stack byte's kind (dead since esp rose above it, or stale: a push
  of a register a returned function left; live is 0) and the heap audit's
  states. A guest read through `rc/guest.h` tests its bytes' shadow inline
  and calls the audit only where it is not 0; a write clears it, inline on
  the thread's own stack and elsewhere through the audit where it is not
  0. The detail
  that only the log needs, per stack byte the instruction that wrote it, the
  frame it did so in and the instruction at which it died, is kept only with
  a log, where the writes to the stack and the small kills store it inline
  too. Each part of eax, ecx and edx is in one of three masks relative to
  the frame on top (its own, left by a returned callee, or by host code). A
  recompiled function holds in locals the parts it has written since it last
  told the audit, and their writers, across its blocks and loops: it tests
  only the reads of the other parts, inline, and tells its writes before
  each call, return or jump out of the function (`rc::audit::flush`).
  Without a log or the registers' poison nothing reads what the register
  hooks find, and they do nothing (`rc::audit::track_registers`). The HLE's code counts
  as host code, whose reads are not checked and whose writes are live.
  `CIV3R_STACK_AUDIT=<file>` writes the reads at exit, by reading
  instruction and function, frame offset, writer (with the byte's offset in
  the writer's frame) and death, and the register parts read with their
  kind and writer, among them those kept through a call that did not write
  them. Only with it does the audit count reads or note what each call
  kept; each thread counts in a memo of its own, which takes a lock only
  where a read is not the one its entry last counted;
  `CIV3R_STACK_AUDIT_WATCH=<hex address>,...` (up to four) adds the
  instructions that write those addresses. `CIV3R_STACK_AUDIT_POISON` changes
  what reads get, to find out which reads change the game:
  `stack:<byte>` fills the dead bytes a read gets with the byte, and
  `registers:<byte>` the parts of a merge (the first read of a register part
  that a returned function left, together with a part below it that the code
  replaced: `mov cx, [m]; add eax, ecx`); `CIV3R_STACK_AUDIT_POISON_AT=<from>-<to>` limits it
  to the reading instructions in that range. Without `CIV3R_STACK_AUDIT` the
  poison needs only the kinds, and so plays fastest. The audit's sessions, the
  cache of their logs, the tables of their reads, the poison experiment
  (`tools/tests/stack-poison.sh`) and the search for the reads that change a
  session (`tools/tests/stack-bisect.sh`) are `docs/re/stack.md`'s ("The runs",
  "What the reads change"). The audit only watches: the golden master gives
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
  in `CIV3R_HEAP_AUDIT_POISON_SITES=<from>-<to>` (all by default). The
  logs, the tables of their reads and the poison's experiment are
  `docs/re/heap.md`'s ("The audit", "What the reads change"), and the search
  for the allocating calls whose blocks change a session `docs/re/stack.md`'s
  ("The runs").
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
  `civ3-tester golden` keeps each session's counts there as `<session>.tsv`;
  `tools/tests/coverage.sh <build> <out>` does that and runs the progress
  report of each module with them (`--coverage`, "Toward readable source"), which sums up
  what the sessions run: functions and instruction bytes reached by area and
  by session (with what no other session reaches), and the hand-written
  functions that no session reaches, which the golden master doesn't check.
  The `overrides` suite tests those all the same.
- The shadow check: a build configured with `-DCIV3_SHADOW=ON` (Linux and
  macOS: it needs `fork`) also recompiles the hand-written functions'
  originals (the recompiler's `--shadow`: `civ3_orig_<name>`, and a table of
  them with where each leaves its result and what later code reads of its
  registers and frame, `rc::ShadowDesc`), and each call of the functions
  that `CIV3R_SHADOW` names (`all` for every one) runs both from the same
  state in the game being played (`civ3/state/shadow.cpp`). The game forks
  at the call, and the copy, which has the host's state as well as the
  guest's (the HLE's objects and handles, the virtual clock, the script's
  position, the open files), runs the original, with its callees as they
  are, while the game waits; it leaves what it left in memory the two
  share. On Linux, where the kernel's pagemap tells which pages each
  process wrote since the fork, the copy waits instead and the game reads
  from it only those pages, of the guest's memory and the screen, so that a
  shadowed call costs a few milliseconds. The game then runs the
  hand-written function once and goes on with its outcome, so a session
  plays as the overrides build plays it. With `CIV3R_CALL_SCRIBBLE=1`, which
  `tools/tests/shadow.sh` sets unless told otherwise, the hand-written run
  plays with the call guard on and the copy without it; but the copy
  inherits the stack that the game's earlier calls filled, so originals that
  read or copy stack nothing set see the fill (the great leader's order,
  `docs/re/departures.md`; empty classes' allocators): the frame sets and the
  notes of dead-stack copies take those bytes for known differences.
  The copy reaches nothing outside itself (`rc::in_shadow_copy`): its open
  files get positions of their own and its outputs go nowhere, it presents
  nothing, takes no step from the control socket, writes no screenshot,
  dump or lock file, and ends without the exit functions; at its first
  change of the files the guest sees, it copies the overlay and changes the
  copy. So the check needs `CIV3R_OVERLAY`, `CIV3R_DETERMINISTIC=1`, which
  gives both runs the same time and no other thread, and
  `SDL_VIDEO_DRIVER=offscreen`, all of which `civ3-tester golden` sets. What
  the two leave is compared: the memory the game state lives in (the
  modules' writable data, the heaps, VirtualAlloc's memory and the stack)
  but for the stack below the esp the function returns with, the arguments
  of a function with `dead_args` and the dropped libraries' bytes; the
  callee-saved registers, the result and what `kept.toml` says later code
  reads; the screen; the state the HLE and the platform hold of the game
  (the open files with their positions, the directory searches, the files
  the overlay hides, USER32's windows, messages and timers, GDI's objects
  and the sound engine's); and where
  either run changed files, the overlay's files and those removed while
  open. The bytes of `civ3/state/shadow_known.cpp`'s table, each with its
  evidence, are known differences (a call's range, or a field of every object
  of a class, by its vtable): a call that differs in them alone is the
  same but for known differences, as are two kinds of bytes that differ where
  the runs call their callees at other depths, as a hand-written function may:
  a dword that holds in both a pointer into the stack below the call's entry
  esp, dead once it returns, at a place where nothing reads it as a pointer
  (`shadow_known.cpp`'s frame places, each with its writers and readers, the
  heaps' free blocks, and the places their writers note,
  `civ3::frame_pointer_left`), and the bytes that both runs copied from stack
  that nothing set (an empty class's allocator, a record's padding, a date's
  text past its end: `docs/re/stack.md`, "What the reads change"), which each
  run notes with what it copied (`civ3::dead_stack_copied`, and
  `tools/tester/data/dead-copies.toml`'s stores of recompiled code, which the
  recompiler's `--shadow` gives a note). Its apart table holds the functions
  whose originals cannot run on what the hand-written functions keep (another
  representation of the same state, the platform's, which no other code reads in the
  original's form), each with that evidence, and so are the C runtime's
  functions on the platform's (`platform = true`, "The C runtime's streams"): `all`
  leaves them out and the report lists them, and naming one is refused. A shadowed call in another's
  hand-written run is compared too. `CIV3R_SHADOW_LOG=<file>` takes a line
  per call that does not compare the same, with its bytes, registers and
  files, and a summary by function at exit: the calls the same, the same but
  for known differences, that differ, whose original's run did not finish
  within `CIV3R_SHADOW_TIMEOUT=<ms>` (60000) of its processor time, or
  crashed (with the copy's last words, without its host backtrace), and that
  were still running when the process ended (a session's quit while the
  hand-written run waits for input), of how many calls, and the longest run of the original. Of each
  function's calls it compares the first `CIV3R_SHADOW_DENSE=<n>`, then those
  whose indexes grow `CIV3R_SHADOW_GROWTH=<x>` (1.5) times each, so that the
  whole session is looked at, `CIV3R_SHADOW_LIMIT=<n>` (1000) at most. The
  dense calls are 16 whether a run names its functions or is `all`, so that
  a function called millions of times in a session (a pixel accessor) costs
  forks that grow with the logarithm of its calls (57 for 200 million), not
  up to the limit's; a larger `CIV3R_SHADOW_DENSE` asks for more. With `SHADOW_DIR` set,
  `civ3-tester golden` keeps each session's report there as
  `<session>.txt`; `tools/tests/shadow.sh <build> <out> <function>,...
  [--sessions=...]` does that, sums up the reports and fails where a call
  differs or was not compared. Where the `overrides` suite's states are
  made up and so are the worlds of the functions high in the call graph
  (the turn, a player's start of turn), these are the states of real games,
  in which a function runs on the whole game it reads; a path that no
  session reaches stays the suite's alone. With `CIV3R_RANGES=<file>`, a shadow build also
  records the values that each call gives its hand-written function (its
  registers, stack dwords and the globals of `CIV3R_RANGES_PROBES`) and,
  at each value hash and every `CIV3R_RANGES_EVERY` calls, those of every
  field the value walk reaches; `tools/tests/ranges.sh` makes the
  overrides suite's record of them from the golden master's sessions
  (`tools/tester/README.md`, "Real values").
- Guest traps print the guest address, registers, stack and a host
  backtrace. Generated function names (`civ3_00412345`) map directly to
  addresses in the Ghidra project.
- `ctest --test-dir build` runs the unit tests, among them
  `runtime/test/guest_test.cpp` (NaN bit patterns and unaligned atomics, also
  with ARM64's code paths forced).
- `civ3-tester` (`tools/tester/target/release/civ3-tester`, built as
  `tools/tester/README.md`, "Running", says) checks the
  recompiler instruction by instruction against its reference, the original
  code run on the host CPU by a small x86-32 to x86-64 translator
  (`tools/tester/crates/engine/src/dbt/`): `tools/tester/README.md`,
  `docs/recomp-verification.md`. `civ3-tester selfcheck` checks that it
  catches the bugs it plants.
