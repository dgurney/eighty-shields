# Civ3Conquests.exe: the OS boundary

Scope: the Win32 and third-party API usage of `Civ3Conquests.exe` (MSVC6, base 0x400000).
The internals of jgl.dll and sound.dll are out of scope. This document only records which
jgl/sound entry points the exe calls. The install's files are in `docs/re/install.md`.

Conventions
- Addresses are VAs. `FUN_xxxxxxxx` is the Ghidra name in `re/exports/Civ3Conquests.exe.c`.
  "@X" is the address of the call instruction, or of the code being described.
- `jgl+0xNN` is a virtual call through the jgl object pointer `DAT_00cab2cc`, which
  `get_graphsy_object_ptr` returns. Its vtable is at jgl `0x100685f8`. See Appendix A.
- `INI(key, default)` is a `[Conquests]` value in `.\conquests.ini` (section 4).
- The resolver `FUN_00598580` is the central data-file path resolver (section 3.2).

---

## 0. Summary

- **The registry gives the install paths.** The exe reads the Civilization III and Play
  the World folders from `Install_Path` under `HKLM\SOFTWARE\Infogrames Interactive\Civilization III`
  and `HKLM\SOFTWARE\Infogrames\Civ3PTW` (3.1), and one DWORD,
  `HKLM\SOFTWARE\Infogrames Interactive\Civilization III\Min_Install`, which only redirects
  movies and music to a CD (2). The emulated answers are the install root and "key not found".
- **Paths are relative to the CWD**, which must be `<root>\Conquests`, or absolute under the
  two registry folders (`C:\Civ3\civ3PTW\`, `C:\Civ3\`; on disk `civ3PTW`, so lookups
  must be case-insensitive). Paths in the exe mix case (`Art\`, `art\`, `text\`, `Text\`)
  and always use backslashes.
- **Window creation and the message pump live entirely in jgl.dll.** The exe imports no
  `GetMessage`, `PeekMessage`, `DispatchMessage` or `RegisterClass`. It pumps through jgl
  vtable slots `+0x124..+0x150`. The game is event-driven: it blocks in `WaitMessage` (inside
  jgl) and is woken by input or by timer messages (`WM_USER+1`).
- **Timers:** a period of 50 ms or more uses `SetTimer`, below 50 ms uses `timeSetEvent`.
  Either way the callback only does `PostMessageA(jglHwnd, 0x401, timerObj, 0)`. The
  handler runs on the main thread via jgl's wndproc, which calls exe sink vtbl+0x30
  (`FUN_00630620`).
- **The exe creates no threads.** The other threads are DirectPlay8 worker threads
  (multiplayer only), the timeSetEvent thread, and threads inside jgl/sound/Bink.
- **DPLAYX.dll and MSVFW32.dll are not used.** Their names are orphaned strings in the
  import-name area with no import descriptor. Multiplayer uses **DirectPlay 8** (dpnet,
  via CoCreateInstance) plus GameSpy (WSOCK32).
- **OpenGL** draws only 2-D antialiased lines into a jgl surface's HDC: city label
  outlines, Foreign Advisor relation lines (some stippled), wonder frames and a mini-map
  crosshair (`docs/opengl.md` lists them; the GoTo path is not GL). It is generic software
  GL (`PFD_DRAW_TO_BITMAP`).
- **Bink:** two call sites, the intro (`Art\Movies\CivComplete.bik`) and the victory or
  space-race movies. Frames are presented through **BinkBuffer** directly to the HWND, not
  through jgl. Audio goes through `BinkOpenDirectSound`, using the DirectSound object
  from sound.dll.
- **C++ exceptions:** there is only one `catch(...)` in the whole exe (std::string
  allocation retry). Every throw is fatal in practice, so guest exceptions are fatal: the
  HLE's `RaiseException` reports the thrown type and stops (`docs/ARCHITECTURE.md`,
  "Exceptions"). SEH `__try` appears only in the CRT and in the CPU-detection code.
- **CPU detection** (cpuid, plus `SetProcessAffinityMask` for hyper-threading
  detection) runs once. Only its SSE2 flag is read, by the FLC palette loader's one SIMD
  path (11).
- **Start-up checks** are limited to: the install folders (fatal
  `INSTALLATION_ERROR_CIV3` where the registry has none), the single-instance mutex, the
  sound.dll version (warning only), and missing data files (fatal `LOADNOTFOUND`). There
  is no CD check at start-up, no memory check (GlobalMemoryStatus is not imported) and no
  disk-space check. The CPU probe is informational. Display
  capability checks happen inside jgl (`jgl+0x58/0x5c/0x60` fail, then WinMain exits).
- **Static constructors use the file system before WinMain runs.** They read
  `text\Labels.txt` (fatal if missing) and `.\CampaignRecord.hof`.

---

## 1. Startup sequence

### 1.1 CRT entry `entry` @0064c9f0 (MSVC6 `WinMainCRTStartup`)

| step | call site | what |
|---|---|---|
| GetVersion | @0064ca16 | stores OS version in `_osver`/`_winmajor` |
| heap init `FUN_0064e3c5` | @0064ca49 | HeapCreate (CRT small-block heap, which also uses VirtualAlloc/VirtualFree) |
| `_mtinit` `FUN_0064dc2c` | @0064ca5b | TlsAlloc/TlsSetValue, InitializeCriticalSection for CRT locks |
| `_ioinit` `FUN_00651310` | @0064ca71 | GetStartupInfoA, GetStdHandle, GetFileType, SetHandleCount |
| GetCommandLineA, `__crtGetEnvironmentStringsA` `FUN_0065342b` | @0064ca76, @0064ca81 | GetEnvironmentStrings(W), WideCharToMultiByte, FreeEnvironmentStrings(A/W) |
| `_setargv` `FUN_006531de`, `_setenvp` `FUN_00653125` | @0064ca8b, @0064ca90 | GetModuleFileNameA(NULL) |
| `_cinit` `FUN_0064a0e1` | @0064ca95 | runs the C init table 006803c8..006803e0 and the C++ static constructors 00680000..006803c4 (see 1.2). Also `_ms_p5_test_fdiv` `FUN_0064de01` (GetModuleHandleA("KERNEL32") / GetProcAddress("IsProcessorFeaturePresent")) |
| GetStartupInfoA, `_wincmdln` `FUN_006530cd`, GetModuleHandleA(NULL) | @0064caa1, @0064caa7, @0064cac4 | nShowCmd = wShowWindow or SW_SHOWDEFAULT(10) |
| WinMain | @0064cacb | `FUN_0056bf90(GetModuleHandleA(0), 0, lpCmdLine, nShow)` |
| exit | @0064cad4 `FUN_0064a10e` | atexit table, then ExitProcess |

The C runtime's part of this is recompiled but for the heap's set-up
(`_heap_init`, `civ3/crt/heap.cpp`), which the hand-written heap depends on
(`docs/re/crt.md`, "What is hand-written, and why"). Details found on the
way:

- The entry registers an `_except_handler3` frame (scope table 00672de0, handler 0064d2a4) and links it into fs:[0]; the try
  level becomes 0 after `_mtinit`. Its 0x58 bytes of locals hold the
  STARTUPINFO (ebp-0x5c), lpCmdLine (ebp-0x64) and WinMain's result
  (ebp-0x60). `exit` is not marked noreturn, so the code after the call is
  the filter's (0064cad9, `_XcptFilter(GetExceptionCode(), ...)`).
- GetVersion is split into `_winminor` (00ccf3b4), `_winmajor`
  (00ccf3b0), `_winver` (00ccf3ac) and `_osver`
  (00ccf3a8).
- `_cinit` calls `_FPinit` (0073a8fc, which holds `_fpmath`),
  then `_initterm` over `__xi_a..__xi_z` (006803c8..006803e0) and `__xc_a..__xc_z`
  (00680000..006803c4).
  The slots 006803d0 and 006803dc of section 1.2 are in `__xi`, not
  `__xc`.
- `_fpmath` calls `_cfltcvt_init` (00649e86) first, stores the
  FDIV result in `_adjust_fdiv` (00ccf3a0), sets 53-bit
  precision and clears the x87 exceptions (`fnclex`). The empty function 00649e85 is in
  `_FPmtinit`/`_FPmtterm` **[names: guess]** (0073a900 and 0073a904). Nothing calls
  either pointer.
- `_control87` keeps the x87 word in a local that `push ecx` reserves, so
  the word it passes `_abstract_cw` has ecx's high half, and it writes the
  new x87 word over its own `mask` argument to `fldcw` it; `_controlfp`'s
  `pop ecx` then takes that word.
- `parse_cmdline` keeps its locals in its argument slots: copychar in
  `cmdstart`'s, inquote in `numchars`'s, and argv as it advances in its own.
- `__crtGetEnvironmentStringsA` remembers in 00ccf5cc which
  environment function works (1 GetEnvironmentStringsW, 2
  GetEnvironmentStrings).
- The thread's data block (0x74 bytes, `calloc`ed): `_tid` at 0, `_thandle`
  -1 at 4, `_holdrand` at 0x14, the exception action table (`_XcptActTab`,
  0073d300, 10 entries of 12 bytes) at 0x50, the exception
  pointers at 0x54 and the FPE code at 0x58.
- Game code reads stack memory below esp that earlier calls left there: the
  golden master changed when hand-written `_lock` and `_unlock` did not
  write the original's saved registers and return addresses, through bytes
  at 009f1770, 00b456b0, 00b456cc and 00ca6044. Three static
  constructors copy them from an uninitialised byte of their frames into
  the one-byte allocators of MSVC 6's `std::vector`s, which the stack
  audit found (`docs/re/stack.md`).

### 1.2 Static constructors with OS side effects (they run before WinMain)

Found by scanning the `__xc_a` table at 00680000.

| table slot | init fn | effect |
|---|---|---|
| 006803d0 | 0064cea2 | GetSystemTimeAsFileTime (CRT `__inittime`) |
| 006803dc | 0065058a | **SetUnhandledExceptionFilter**(00650544), the CRT C++ unhandled-exception filter |
| 006800bc | 004a8450 -> `campaign_record_construct` (obj 009b9c08) | **file I/O before WinMain**: resolver(`text\Labels.txt`, fatal), reads the `#CAMPAIGN_RECORD` section, and opens `.\CampaignRecord.hof` through the mapped file (`mapped_file_open`), making it where that fails (3.9; hand-written, `civ3/game/hall_of_fame.cpp`) |
| 0068016c | 00537dc0 -> `FUN_0062b110` | GetVersionExA (GL line object: sets a flag if `dwMajorVersion > 4`, which selects the glOrtho Y orientation) |
| 006802b4 | 0058a870 | GetCommandLineA (debug "remark group" parser) |
| 00680378 | 0060cb90 | GetSystemMetrics (SM_CYHSCROLL=3, UI scrollbar size) |
| many | (004680d0, 004c8d70, 004d77e0, 0052e200, ...) | mmioStringToFOURCCA(tag, MMIO_TOUPPER) to build 4CC constants |

### 1.3 WinMain `FUN_0056bf90`

| # | call site | action | notes |
|---|---|---|---|
| 1 | @0056bfb3 | `CreateMutexA(NULL, TRUE, "smciv3PTW21030")`. If GetLastError()==ERROR_ALREADY_EXISTS (0xb7), it calls ReleaseMutex and returns 0 (single instance). | |
| 2 | @0056bfe3, @0056bff4 | `_chmod("conquests.biq", _S_IREAD)`, `_chmod("conquests.mb", _S_IREAD)` (`FUN_0064bfd7`: GetFileAttributesA/SetFileAttributesA, sets FILE_ATTRIBUTE_READONLY) | Writes to the install dir. Can be a no-op. |
| 3 | @0056c000 | `FUN_0062ce00(0, &DAT_00b42998)`: Intel CPU-info library (cpuid, HT detection with Get/SetProcessAffinityMask). Only its SSE2 flag is read (section 11); the library is dropped. | |
| 4 | @0056c008..0056c1dd | Command-line parse (GetCommandLineA): the words after a `+`. `host` -> `DAT_00b42930=0x0101`; `connect <addr>` -> `DAT_00b42620` and `DAT_00b42930=0x0100`; `name <s>` -> `DAT_00b42724`; `room <s>` -> `DAT_00b42828`; `type <n>` -> `DAT_00b4292c`. Quotes are stripped. These are GameSpy Arcade's launch options. | |
| 5 | @0056c1f0, @0056c1f7, @0056c1fa | `timeGetTime()` -> `DAT_00a526b4`; `srand(timeGetTime())` (`FUN_0064a201`) | |
| 6 | @0056c217..0056c29c | INI reads: `Video Mode`, `KeepRes`, `QuickStart`, `NoSound`, `Refresh`, `Yumbo` (==907 sets `DAT_00b42994`, which nothing reads), `NoForceFeedback`, `NoAIPatrol`(default 1) | Ghidra drops the QuickStart result. It actually goes to `[esp+0x18]` and becomes the 3rd argument of `FUN_004c9170`. |
| 7 | @0056c2ab | `FUN_004406e0`: INI `FlavorRelationType`(4), `FlavorRelationPortion`(90), `FlavorTechBasePortion`(30) | |
| 8 | @0056c2be/@0056c2cb | INI `Voice Quality` read, then written back (this creates the ini key) | |
| 9 | 0056c2d3..0056c3f0 (around step 10) | Resolution: default 1024x768. If `KeepRes`: when `Video Mode`==0, use GetSystemMetrics(SM_CXSCREEN/SM_CYSCREEN) clamped to [1024..8192]x[768..8192]; otherwise map `Video Mode` to 1600x1200 (>=1600), 1280x1024 (>=1280), 1152x864 (>=1152), else 1024x768. | |
| 10 | @0056c31a | `FUN_00620310("jgl.dll", "Sid Meier's Civilization III: Complete", 0x9a87, 0x8b)`: LoadLibraryA("jgl.dll") + GetProcAddress("get_graphsy_object_ptr") (`FUN_006343d0`). Then, by flag bit: 0x8000 `jgl+0x04(&sink 00cacd70, title, &primarySurface 00cad030, 0x8b)` (jgl creates the window); 0x1 debug-log init `FUN_006069c0`; 0x2 surface/palette init (`FUN_005fc140` -> `jgl+0xc0`, `FUN_005fc000` -> `jgl+0x78`); 0x80 font system (`jgl+0xbc`, `jgl+0xb8`, default font "Times New Roman" 12 via `jgl+0x74`); 0x200 `FUN_0062adc0` (reads the `#FILEWIN` section of `jackal.txt` in the CWD; `.txt` is appended by `FUN_0060e870`); 0x800 `GetSystemMetrics(SM_CXCURSOR/SM_CYCURSOR)`; 0x1000 counter. | If this fails, WinMain returns 0 silently. |
| 11 | @0056c3f9 / @0056c423 / @0056c43a | Video mode: if `KeepRes && Video Mode`: `jgl+0x60(w,h,16,1)`; else if `Refresh`: `jgl+0x5c(w,h,16,0,Refresh)`; else `jgl+0x58(w,h,16)`. Always 16 bpp. | Nonzero means failure, and WinMain exits. |
| 12 | @0056c463 | `jgl+0xb4()` == 1 means RGB565, which sets the colour key `DAT_0072fed8` = 0x8000f81f (565 magenta); otherwise 0x80007c1f (555). `jgl+0xb4` is called about 760 times in the exe. | |
| 13 | @0056c495 | unless `NoSound`: `FUN_005f9c50(jgl+0x20()=HWND, 2)`. This loads `.\sound.dll` (LoadLibraryA, GetProcAddress ordinals 1..11, `FUN_005f9d80`) and checks the sound.dll version (expects major 0x0d, otherwise a "Sound Version Warning" box). | |
| 14 | @0056c4bb | unless `NoForceFeedback`: `FUN_0060bad0(jgl+0x24()=HINSTANCE, HWND)`: `CImmDevice::CreateDevice`. If it succeeds: `CImmProject::OpenFile("ifeel.ifr" or "other.ifr")` and CreateEffect x8. | IFC23.dll is a **static import**. Stub CreateDevice to return NULL. |
| 15 | @0056c4cb | `jgl+0x10()` (show/activate the window) | |
| 16 | @0056c4e8 | `FUN_00405f90` (this=0073da40, rect {0,0,w,h}) | |
| 17 | @0056c4fe | **`FUN_004c9170(w, h, QuickStart)`** (this = the game object 009c3508). Game init, then the outer loop (1.4). | |
| 18 | after return | `FUN_0060bcd0` (FF shutdown); `FUN_005f9cd0` (sound unload); `FUN_006204b0` (jgl unload: `jgl+0x0c`, FreeLibrary); ReleaseMutex | |

### 1.4 Game init and loops

`FUN_004c9170` stores w/h, calls `FUN_004c8da0` (init), then `FUN_004f61b0(QuickStart)`
(the outer loop), then teardown.

`FUN_004c8da0` @004c8da0:
1. `startup_init` (0x00550760) @004c8da3, with `fonts_init` (0x0054d3e0) at its end, both hand-written (`civ3/game/install.cpp`, #168,
   `native`):
   - `_mkdir("Saves")`, `_mkdir("Saves\\Auto")`, `_mkdir("Scenarios")` (the C runtime's, on
     the platform's `make_directory`); the flag that no game runs (0072c2c4) set.
   - resolver(`text\version.txt`, fatal), section `#LANGUAGE`, its first line's number; then
     INI `Language` with it as the default, which `language_set` (0x00628af0)
     keeps (00cc3e20).
   - `labels_load` (0x005506a0): resolver(`Text\labels.txt`), `#labels`;
     `startup_init` returns true (al) where it fails, else false.
   - The popups' Cancel and OK (labels 222 and 221: the labels' table's 0x378 and 0x374),
     in the game's temporary
     string and in upper case through CharUpperA, Cancel only where the language is not 2,
     given to 0x00610aa0 and 0x00610a10, which keep copies.
   - `explosion_palette_load` (0x0054b9a0): `Art\ExplosionPalette.pcx`.
   - `fonts_init`: resolver(`text\script.txt`), the popups' script file (0x00613760); the default font (00cc3f20) given as the default of three kinds of
     control before it is made (where it is still 0, they refuse it); `_chmod("LSANS.fot",
     0x180)` and `remove("LSANS.fot")` (deletes a stale font resource file, which jgl.dll
     makes again); the font table (00b421d0) made from `LSANS.TTF` "Lucida
     Sans", 6 to 42 pixels (`0x0062bbb0`, `docs/re/jgl.md`), whose failure is the fatal
     `FONT_ERROR`. Then the interface's fonts by size and style (bit 1 bold, 2 italic, 4
     underlined), from the table (0x0062bd60): the default font and 25 slots
     (00b421ec): four groups of 16 pixels in each style, three more of 16
     pixels (12 on an 800-pixel screen), four of 12, one of 24 and a bold one of 20, and a
     font of 14 (00cadfd4); the buttons' default fonts; colours by jgl's pixel format
     (`jgl+0xb4`, 1 for RGB565); the text's colours (0x006031b0, from a table
     of 11 pointers at 0072bec0); and 0x0054cc30, the rest of the
     controls' defaults, which it tail-jumps to.
2. `FUN_00585bc0(0)`: loads all game-setup preferences from the INI (section 4).
3. INI `MapZoom`.
4. **`GetAsyncKeyState(VK_SHIFT)` @004c8ddd**: holding Shift at start-up skips sound
   init. Otherwise, unless `NoSound`: `FUN_00537540` (menu music
   `Sounds\menu\menu1.mp3`, `sounds\Credit Music mix.mp3` through sound.dll; INI volumes).
5. `FUN_004e2b00`: map view init (INI `ScrollSpeed`; **OpenGL context creation**
   `FUN_0062b1a0` @004e2b7f, section 6).
6. Many game-object allocations. No further OS calls.

`FUN_004f61b0` (outer loop):
```
if QuickStart==0: FUN_004e26a0()            // intro movie, if INI PlayIntro==1 and no +connect/+host
elif QuickStart==0x521: QuickStart=0         // skip the intro only
FUN_00626920(); FUN_005508c0(); FUN_00626a20()   // flush paint / flush key+mouse queues
r = FUN_0054f5d0(QuickStart!=0)              // MAIN MENU (modal; returns 0 when a game starts)
while r==0:
    ... set up the game, FUN_006205d0(timer 0xa26864, cb 004ee790, 30 s)   // @004f6700
    while DAT_00cc37bc==0:                   // "quit game" flag
        do FUN_004f5550() while DAT_00a26899 // human player's turn (interactive, modal loops inside)
        FUN_004f5ef0()                       // AI turns: LoadCursorA(IDC_WAIT), FUN_006268c0 paint-only pumps
        FUN_00626860()                       // drain the whole message queue
    ...
    if !DAT_00a283dc: break                  // "return to main menu" flag
    r = FUN_0054f5d0(...)
```

The interactive parts are **modal loops** that look like
`while (flag) { FUN_00626a30(); FUN_00626830(); }`, i.e. flush key messages and then
pump-or-`WaitMessage` (`FUN_00626830` = `jgl+0x124`). Examples: `FUN_004d7810`,
`FUN_00494630`, `FUN_004dbd70`, `FUN_004dfb90`, `FUN_00605400`. The game sleeps in
`WaitMessage` until input or a timer message arrives.

### 1.5 Message pumping (all inside jgl; the exe only selects a filter)

The exe-side wrappers (00626830..00626a80) set `DAT_00cc3afc` (a "pump mask") and loop
`while (jgl+slot()) ;`. Each `jgl+slot` does one PeekMessage(PM_REMOVE) with a filter,
then TranslateMessage/DispatchMessage, and returns nonzero if a message was handled.
While `DAT_00cc3afc != 0`, timer dispatch is suppressed (see 5.1).

| exe wrapper | mask | jgl slot | jgl behaviour (from jgl disasm) |
|---|---|---|---|
| `FUN_00626830` | - | +0x124 | `if (!this->+0x128()) WaitMessage()` (blocking idle) |
| `FUN_00626840` / loop `FUN_00626860` | 0x3f | +0x128 | PeekMessage(all). 0x402 is special-cased to sink vtbl+0x34. |
| `FUN_006268a0` / `FUN_006268c0` | 0x20 | +0x12c | multi-pass PeekMessage over 0..0xff (PM_NOREMOVE scan, then remove; used during AI turns). Details belong to the jgl doc. |
| `FUN_00626900` / `FUN_00626920` | 0x01 | +0x130 | PeekMessage(WM_PAINT only) |
| `FUN_00626960` / `FUN_00626980` | 0x02 | +0x134 | PeekMessage(WM_KEYFIRST..0x108) |
| `FUN_006269c0` / `FUN_006269e0` | 0x08 | +0x13c | PeekMessage(WM_MOUSEFIRST..0x20a) |
| `FUN_00626a30` | - | +0x148 | discard pending keyboard messages |
| `FUN_00626a50` | - | +0x14c | discard pending mouse messages, and clear 00cad3b0/00cad3b4 |
| `FUN_00626a80` | - | +0x150 | discard pending 0x401 (timer) messages |

The pump wrappers also call `FUN_0063a5a0`.

jgl calls back into the exe through the sink object `DAT_00cacd70` (vtable 0067138c).
Slots seen: +0x0c `FUN_00630280` (key event: adds Shift/Ctrl/Alt state via
`GetKeyState(0x10/0x11/0x12)`), +0x2c `FUN_006305e0` (activate/deactivate: releases or
re-applies ClipCursor), +0x30 `FUN_00630620` (**timer message 0x401**), +0x34
`FUN_00630690` (message 0x402, a dead legacy network layer, 5.2).

`PostMessageA` is also used to **re-inject a key** after a popup closes:
`PostMessageA(hwnd, WM_KEYDOWN, vk, 0)` @00421ca0, @0049d229, @004fd210, @00545fa6,
@00557b6c, @0057c976, @005a3a52, @005d0927.

### 1.6 Frame pacing and time sources

- No fixed frame loop exists. Redraws are driven by input, by timers (5.1), and by
  explicit `jgl` blits.
- `timeGetTime` (138 functions): animation timing and UI delays.
- `QueryPerformanceCounter`/`QueryPerformanceFrequency`: `FUN_004dd740` and the 66 ms
  timer callback `LAB_004de5c0` toggle the active-unit blink every >= 0.5 s (float
  constant at 006653b4). `FUN_004eec40`/`FUN_004ee9f0`/`FUN_004f0010` do smooth map
  scrolling. `FUN_005babb0` is an animation.
- `GetTickCount` (10 functions): network timeouts (0049ae60, 0049b290, ...), GameSpy,
  save GUID seeds (00591bb0/005920e0).
- `Sleep`:

| call site | purpose |
|---|---|
| @0060b58d `FUN_0060b530` | Sleep(remaining delay) in jackal UI animation |
| @0060df67 `FUN_0060de20` | frame limiter for a jackal scrolling/animation control (`1000/fps - elapsed`) |
| @004a579d, @004a5b2c | Sleep(250) in combat animation (`FUN_004a53a0`) |
| @00499a01 | Sleep(100) during multiplayer shutdown |
| @0062d2a9, @0062d34c | Sleep(0) after SetProcessAffinityMask (HT detection) |
| @006308e9 | Sleep(0) in dead network-layer teardown |
| @006374a5 | GameSpy `msleep` (dropped, #87) |

- `GetLocalTime`: date-based easter eggs only. `FUN_00598a90`/`FUN_00598e60` swap unit
  art on Jan 8 ("The King"), Mar 17 (Leprechaun), Oct 31 (Zombie) and Dec 25 (Santa).
  `FUN_0042a9b0` shows the "TIMESLEEP" advisor message between 23:00 and 06:59.

### 1.7 Threads (see 5.2 for details)

| thread | created by | runs | when |
|---|---|---|---|
| main | OS | everything: UI, game logic, file I/O, rendering via jgl | always |
| WINMM timer thread | `timeSetEvent` | `FUN_006207e0`, which only does PostMessage | any timer with period < 50 ms |
| DirectPlay8 workers | dpnet.dll | message handler `LAB_0049b9c0` (takes the CS 009afc98 etc.) | multiplayer only |
| DirectPlay Voice | dpvoice.dll | voice client and server | multiplayer voice |
| jgl / sound.dll / Bink internal | other DLLs | | |

---

## 2. Registry

Besides the install folders (3.1), the exe reads one value, in `min_install` (0x0054c8c0):

```
RegOpenKeyExA(HKEY_LOCAL_MACHINE, "SOFTWARE\\Infogrames Interactive\\Civilization III",
              0, KEY_READ (0x20019), &hk)                          @0054c8f8
RegQueryValueExA(hk, "Min_Install", 0, 0, &dw, &cb=4)              @0054c91a
RegCloseKey(hk)
return (status==0 && dw!=0)
```

Callers: `FUN_004e2820` (victory / space-race movie) and `FUN_00536080` (in-game era music).
When it returns true, the CD scan (0x0054c950) scans drives A..Z with
`GetDriveTypeA` (it looks for `DRIVE_CDROM`(5) and `_access("X:\\Civ3Cqst.ico")`) and
prefixes the movie/music path with the CD root. If no CD is found, the movie or music is
silently skipped.

**What the platform answers:** the remaster is never a minimal install, so the
hand-written `min_install` (`civ3/game/install.cpp`, #167, `native`) returns false without
the registry. The CD scan stays recompiled, and with overrides it is marked unreachable
(`tools/recomp/data/areas.toml`, `cd_scan`), as the dropped libraries' code nothing reaches
is: only the original's `min_install` could reach it. For the build without overrides the
HLE answers as the installer leaves the registry: the key has no `Min_Install`
(RegQueryValueExA returns `ERROR_FILE_NOT_FOUND`), so the original's returns false too, and
everything loads from local paths. `GetDriveTypeA` answers `C:` as fixed and every other
drive as absent.

The Civ3 and PTW locations are the registry's `Install_Path` values (3.1), which the
hand-written folders answer from the platform instead. There is no CDPath or other
registry lookup. (jgl.dll and sound.dll may have their own registry use. That is not
covered here.)

---

## 3. Files and paths

### 3.1 Base directories

- **CWD must be the Conquests directory.** The exe never calls SetCurrentDirectoryA at
  start-up. It relies on its launcher starting it with CWD = exe dir. SetCurrentDirectoryA is
  used only by the jackal in-game file browser (3.5), which restores the CWD afterwards;
  the hand-written browser keeps its folder to itself (`docs/re/interface.md`, "The file
  browser"), so nothing changes it now.
- The base paths are fields of the **scenario object** 009c3508
  (`docs/re/bic.md`), and the resolver and its helpers are its methods. They are
  hand-written on the platform (`civ3/game/paths.cpp`, #156), all `native`; the fields
  stay where recompiled code reads them (`civ3/include/civ3/game/scenario.h`):

  | Address | Name | What |
  |---|---|---|
  | 0x0054ca10 | `civ3_folder(buffer, size)` | cdecl: reads `HKLM\SOFTWARE\Infogrames Interactive\Civilization III\Install_Path` into `size` bytes; true, or false where the read fails |
  | 0x0054ca70 | `ptw_folder(buffer, size)` | the same for Play the World: `HKLM\SOFTWARE\Infogrames\Civ3PTW\Install_Path` |
  | 0x00597e20 | `scenario_civ3_folder()` | `+0x333`, set by `civ3_folder` when empty (`INSTALLATION_ERROR_CIV3`, fatal, where it fails), then given a `\` at its end |
  | 0x00597e90 | `scenario_ptw_folder()` | `+0x437`, the same with `ptw_folder` |
  | 0x00597f00 | `scenario_set_folder(biq)` | `+0x128` from a BIQ's path (below) |
  | 0x00597fe0 | `scenario_find_folder(biq)` | finds the scenario folder of a copy of a BIQ (below) |
  | 0x00598580 | `scenario_resolve(name, fatal)` | the resolver (3.2) |

  - `+0x128` the scenario folder (`path`), `+0x22c` its file (`file`), `+0x330`
    `path_changed`. `scenario_set_folder(biq)` copies at most 0x103 bytes of the path
    (`lstrcpynA`) and, unless it ends in `\`, cuts it at its last `.` and adds a `\`
    where it is shorter than 0x103 bytes (for example `Conquests\1 Mesopotamia\`).
    It compares that with the folder (`_strnicmp`, 0x104) and sets `path_changed` if
    they differ, and only then copies it to `+0x128` and the path to `+0x22c`. The real
    art folder comes from the BIQ's ';'-separated search-folder list (the GAME section's
    `search_folders`, 009c4184), resolved relative to the parent of +0x128 (so
    `Conquests\` + `Mesopotamia`; see 3.2 step 1).
  - `scenario_find_folder(biq)` sets the folder from where the scenario of a file is,
    found by the file's contents: it takes the Adler-32 (0x0059b4a0) of the
    file, read 0x1000 bytes at a time with `fopen(.., "rb")` and `fread`, then looks for
    a file of the same name with the same sum at the path itself, `Scenarios\<name>`,
    `<PTW root>Scenarios\<name>` and `<Civ3 root>Scenarios\<name>`, testing each with
    `_access` first, and calls `scenario_set_folder` with the first, or with `""`. A file
    that cannot be opened and an empty one both sum to 1. The scenario loader
    0x0059b030 calls it instead of `scenario_set_folder` when its last
    argument is set and `+0x332` is not; the golden master's sessions never do.
  - `+0x333` Civ3 root, `+0x437` PTW root, each 0x104 bytes: what the installer leaves in
    the registry, absolute, so the exe's file paths are too (`C:\Civ3\Sounds\...`).
    Without the Civ3 folder the exe stops with `INSTALLATION_ERROR_CIV3` (its own error
    popup, 0x005cdac0). The hand-written folders take the platform's install root
    (`platform::vfs::kInstallRoot`, `C:\Civ3`, and `C:\Civ3\civ3PTW`), without the
    registry, and fail only where the value does not fit in `size`, as RegQueryValueExA
    does; the size's slot, where the registry read leaves the value's size, no caller
    reads (`dead_args`). The HLE answers both keys with the same folders
    (`hle/src/services.cpp`), for the build without hand-written code, which still reads
    them.
  - `+0x743` is the resolver's static result buffer (`found`, 260 bytes). The byte
    before it, the last of `+0x63f` (`load_path`), is what the resolver tests for a `\`
    after an empty search folder (3.2).
  - 0072c2c4 is not a string: it is a dword "no game running" flag, which the 66 ms
    blink timer checks.
- **Install layout:** CWD `<root>/Conquests`, PTW = `<root>/civ3PTW`, Civ3 = `<root>`
  (`docs/re/install.md`). Paths mix case, so path lookup must be case-insensitive per
  component.

### 3.2 The resolver `scenario_resolve(name, fatal)`, about 607 call sites

`scenario_resolve` (0x00598580, thiscall on the scenario, `ret 8`)
returns `+0x743`, holding the first candidate that `_access(path, 4)` finds (the C
runtime's, on the platform's attributes), in this order:
1. If a scenario is loaded (`+0x128` non-empty): for each `;`-separated entry of the
   search-folder list (009c4184; an empty entry between two `;` or before the first
   counts, one after the last does not): the parent of `+0x128` (cut after its last `\`
   but one; nothing where it does not end in `\` or has no other), the entry, a `\` where
   that does not end in one, and `name`. Where parent and entry are both empty, the byte
   tested for the `\` is the one before the buffer (`+0x742`).
2. `<+0x128>`, a `\` where it has none at its end, and `name` (the scenario folder).
3. The resolver clears the GAME section's `search_path` (009c5d74, 0x1450 bytes) and,
   where the GAME flag `unknown_b0` (009c4180) is 1, a fantasy scenario, sets it to
   `Fantasy`: then `Fantasy\<name>`.
4. `<name>` (CWD, i.e. Conquests).
5. `scenario_ptw_folder()` + `name` (`C:\Civ3\civ3PTW\<name>`).
6. `scenario_civ3_folder()` + `name` (`C:\Civ3\<name>`).
7. Otherwise `name` itself, and with `fatal` the error popup `LOADNOTFOUND`
   (`FUN_005cdac0`, fatal) with the name as its first text parameter (0x0061c5a0).

The hand-written resolver builds each candidate on the host and writes it into the
buffer before `_access` tests it, which takes a guest path, and for the search folders
first the folder and its cuts as the original's string copies leave them: the buffer
holds the same bytes past its NUL too, which the tester compares (nothing reads them).
The `;` that the original writes over with a NUL while it tries an entry, and puts
back, it never touches. `_access` sets errno for each candidate that is not there, as
the original's does; it is called directly, so there is no frame of it below the
resolver's, and the stack audit finds no read of the resolver's frames
(`tools/recomp/data/kept.json`). The golden master's sessions (20,205 calls) have
neither a fantasy scenario nor a list of search folders: those steps only the tester's
states reach (`tools/recomp/tests/paths.py`).

Relpaths are always backslash-separated with inconsistent case, for example
`Art\Terrain\xtgc.pcx`, `art\city view\...`, `Art\City View\...`, `text\labels.txt`,
`Text\labels.txt`, `text\Labels.txt`, `Saves\` vs `saves\auto\`. **The emulated FS must
translate `\` to `/` and match each component case-insensitively** (cache directory
listings). The exe never uses forward slashes.

A second lookup used by jackal (the mapped-file reader and the text reader) is
`FUN_0062e6f0`, the search path (`docs/re/engine.md`, "Text files, search paths and
mapped files"). If the name has a drive letter it is used as is. Otherwise it tries
`<DAT_00ccc5f0><name>`, `<DAT_00ccc7f0><name>` (empty, so CWD) and `<DAT_00ccc4f0><name>`
via `FindFirstFileA` (existence test). `FUN_0062e660` sets `DAT_00ccc5f0`.

### 3.3 Files opened at start-up (in order)

1. (static init) `text\Labels.txt` (resolver), `.\CampaignRecord.hof` (mapped read).
2. `conquests.biq`, `conquests.mb`: chmod read-only only.
3. `.\conquests.ini` (GetPrivateProfileString, many keys).
4. `jgl.dll` (then jgl's own files), `jackal.txt` (`#FILEWIN`, CWD), `.\sound.dll`,
   `ifeel.ifr`/`other.ifr` (IFC23, only if a device exists).
5. `text\version.txt`, `Text\labels.txt`, `Art\ExplosionPalette.pcx`, `text\script.txt`,
   `LSANS.fot` (deleted), `LSANS.TTF`.
6. `Sounds\menu\menu1.mp3`, `sounds\Credit Music mix.mp3` (through sound.dll).
7. `Art\Movies\CivComplete.bik` (resolver, non-fatal; only if `PlayIntro`).
8. Main menu: `conquests.biq` (the scenario's load sequence, 0x0059ab50, exploded into
   `save0.tmp` and read by the loader, 0x00594290, with CRT `fopen/fread/fseek`;
   `docs/re/bic.md`, "Loading and writing"), `conquests.mb` (the sum of its data),
   `text\Civilopedia.txt`, `text\PediaIcons.txt`, many `Art\*.pcx`, `Art\Animations\*\*.ini`.

### 3.4 Writes

| file | where | API |
|---|---|---|
| `.\conquests.ini` | many | WritePrivateProfileStringA |
| `Saves\`, `Saves\Auto\`, `Scenarios\` | `startup_init` (1.4) | `_mkdir`, on the platform's `make_directory` |
| `Saves\*.SAV`, `saves\auto\Conquests *.SAV` | save code (the mapped file), the autosave `FUN_00593c30` | autosave rotation by INI `Max Autosaves` (5): the autosave of the turn that many turns back removed by its name with `remove()`/DeleteFileA (`docs/re/saves.md`, "Autosaves") |
| `bic__in_.tmp`, `bic__out.tmp` | `FUN_0059a440`/`FUN_0059a5e0` | CreateFileA + SetEndOfFile + CreateFileMappingA/MapViewOfFile. Scenario (BIC) data is round-tripped through these temp files (embedding the scenario in a save). Left behind by a load and a save; deleted by the scenario's constructor (`FUN_00593f40`, inlined) and its destructors (`FUN_0059a240`). Hand-written on the platform's files (`civ3/game/biq/saved_scenario.cpp`, `docs/re/bic.md`, "Loading and writing"). |
| `.\CampaignRecord.hof` | `campaign_record_create`, `campaign_record_add` (3.9) | the mapped file's create (CREATE_ALWAYS, size, then memset 0), the whole record written into its view |
| `HighScores.cv3` | `high_scores_write` (3.9) | CRT, `fopen("a")` and `fprintf`, a line per game ended |
| `MPSave.tmp`, `MPScenario.tmp`, `MPRules.tmp`, `TempRulesResynch.sav`, `Saves\resynch.sav`, `IPLogfile.txt` ("a+"), `iskeuvha.tmp` | multiplayer | CRT |
| `LSANS.fot` | removed at start, `fonts_init` (1.4) | `_chmod` and `remove`, on the platform's |

For a Linux build, redirect writes (and reads of written files) to a per-user overlay
directory.

### 3.5 Directory enumeration (FindFirstFileA patterns)

- **The scenario list**, the screen that Civ-Content's Load Scenario and Conquests!
  open, and the search of Conquests!' folder for the Campaigns screen's Next button:
  hand-written on the platform's directory search (`civ3/game/scenario_list.cpp`,
  `civ3/include/civ3/game/scenario_list.h`, #166), all `native`.

  | Function | Address | Convention | What |
  |---|---|---|---|
  | `scenario_lists_fill` | 0x0059dd50 | thiscall | the screen's three lists made from the folders (its 10 FindFirstFileA calls) |
  | `conquests_scenario_find(name)` | 0x0059e840 | thiscall, `ret 4`, `al` | the first of Conquests!' BIQ files whose name has `name` in it (one call) |
  | `scenario_screen_list` | 0x0059d220 | thiscall | the list box set up and given the lists' files, Latest Scenario selected |
  | `scenario_screen_choose(id)` | 0x0059f6a0 | thiscall, `ret 4` | the list box's choice of a file: its path, and the scenario loaded for its description |

  The compiler inlines the copies of `"*."` as a three-byte move.

  **The screen** (constructor 0x0059cc90, on the stack of whoever opens
  it) is what the scenario loader (0x0059b030, `docs/re/bic.md`) runs when its path
  is null or empty (0x0059ec50: the screen's texts
  0x0059eb70, its art 0x0059dab0, the fill, the list box's set-up, then the screen
  until it closes), with the loader's second argument as the screen's folders' flag
  (+0x2908): Conquests! passes 0, Civ-Content's Load Scenario another; the loader then saves the chosen file's path (+0x854) as
  `Latest Scenario` (`prefs_write_string`) and loads it. Its files are three static
  name lists (0x00c8e2fc, 0x00c8e330, 0x00c8e360): a list template's instance, 0x30 bytes with a cursor, whose add
  (0x00401130) makes a node of an id and an item that the list's vtable
  (0x00666224) fills with a copy of the list's name and its tag; the
  screen's destructor (0x0059cd50) empties them.

  - **The fill** builds each pattern in the game's temporary string: a root, the
    folder (`Conquests\` for a flag of 0, 0x00593f30's, else
    `Scenarios\`, 0x00593f20's), `*.` and an extension (the pointers
    0x0072e57c to "BIC", "BIX", "BIQ"). With a flag of 0 it lists
    `Conquests\*.BIQ` into the first list; otherwise, in this order: the current
    folder's, Play the World's and Civilization III's BIQs, their BIXs (Play the
    World's, Civilization III's, the current folder's) and BICs (Civilization III's,
    Play the World's, the current folder's), the roots being the scenario's folders
    (3.1, asked for before each listing). The current folder's BIQs go to the first
    list, every BIC to the third and the rest to the second. Each file that is not a
    directory is added with the id of its place in the order of all the listings (from
    0, across them) and the tag of the game whose folder had it: "BICQ" for the
    current folder's, "BICX" for Play the World's, "BIC " for Civilization III's, the
    magic of each game's own scenario files, which the file's own magic need not be
    (`docs/re/bic.md`). Then the lists are sorted by name (0x0061b990
    with 1: `_stricmp`; 0 sorts with `strcmp`), the third first: a selection sort
    that swaps nodes' ids and items, so not stable.
  - **The order of the listings.** The HLE's listing (`platform::file::find_first`,
    which its FindFirstFileA is) gives a folder's entries in the order of their names
    in upper case (cp1252's, compared as Unicode code points), as NTFS's directory
    index orders them; for the installs' files, whose names are ASCII, that is
    Windows' order on NTFS (FAT's would be the order the files were made in). The
    list box shows each list sorted, which for distinct names does not depend on the
    listings' order: the installs have no name in two folders of a list, the sort's
    only ties. The order shows only in the ids: the list box selects the file of id
    0, the first that the first listing finds, where Latest Scenario finds none, which
    is `1 MP Mesopotamia.biq` in Load Scenario and `1 Mesopotamia.biq` in Conquests!,
    each also its list's first by name.
  - **The set-up** gives the list box its frame (the nine sprites of
    `Art\Scenario Mgmt\SCENARIO_POP_UP.pcx`, 0x0059dab0's, at +0x574), its bounds
    (0x49, 0x73, 400 by 540), its rows' draw (0x0059fa80, which picks the
    BIQ, BIX or BIC icon of `Art\file.pcx` by the list a row's id is in), a row
    height of 1.5 times the wider of the BIC and BIX icons (24), its font (0x0054cad0, size 0x12) and colours by jgl's pixel format (`jgl+0xb4`, 1 for
    RGB565). It adds the files list by list, in their order, each with its id, then
    compares `Latest Scenario` (at most 0x103 bytes, lstrcpynA's) without case
    (`_stricmp`) with each file's path as the choice makes it, list by list, until
    one matches (the cursors of all three back at their first); the list box selects
    that file, else the file of id 0 where it has rows. A Latest Scenario's root is
    absolute (`C:\Civ3\Scenarios\Earth (Standard).bic`, the HLE's install root).
  - **The choice** (the list box's callback, the screen's vtable slot 0x104,
    0x0066ebb4) looks for the id in the three lists, its cursor
    left on it, and makes the screen's path (+0x854) of the root of its tag
    (Civilization III's for "BIC ", Play the World's for "BICX", none for "BICQ"), the
    folder and the name, or an empty one for an id none has. It then clears the
    scenario and loads that file (0x0059b480: 0x005940f0 and the load
    sequence, `docs/re/bic.md`) with a request mask of five -1 dwords, for its
    description; where that succeeds (0), it sets +0x1484, redraws the screen (its
    vtable's 0x124 and 0x128) and shows the description (0x0059ed20).
  - **The search** (`conquests_scenario_find`) has a static name list of its own
    (0x00c8e2c8, made at its first call, the flag's bit 0 at 0x00c8e2f8, and destroyed at exit by 0x0059eb50). It clears the
    screen's path, lists `Conquests\*.BIQ` (the folder by the screen's flag) into
    the list (ids from 0) and takes the first file whose name has `name` in it
    (`strstr`): its path, the folder and the name, into the temporary string and then
    the screen's path (strcpy's), and true; else the list is emptied (each item's
    name freed by the list's vtable's slot 4, the item and its node deleted through
    their virtual bases) and false. A list that found its file keeps it, and the next
    search appends to it, so that it finds an earlier listing's file first, even one
    removed since. The Campaigns screen's draw [guess] (0x004aa390)
    asks 0x004aaa70 for the first campaign not won yet (its weighed
    score below 1): a screen of flag 0 on its stack, and the search for the
    campaign's name, whose path the Campaigns screen keeps for its Next button (+0x1aa8),
    which the main menu then loads (0x005504a0).

- Load/Save game: `FUN_00592d90` (load) builds `saves\*.` + ext. If INI
  `WindowsFileBox`(0) is nonzero, it uses comdlg32 (3.6). Otherwise it uses the
  **jackal file browser** (`file_browser_save`, `file_browser_load`, `file_browser_list`,
  `file_browser_accept`, `file_browser_clicked`; `docs/re/interface.md`, "The file
  browser"). The original does GetCurrentDirectoryA, SetCurrentDirectoryA(dir or `..`),
  lists `FindFirstFileA(".\*")`/FindNextFileA while skipping `.` and `..`, and restores
  the CWD on exit; the hand-written one keeps its folder in the object and searches
  paths in it.
- The removal of the autosaves at a new game's start `FUN_00593ac0`: CRT
  `_findfirst("saves\\auto\\*.*")` (`FUN_0064c0df`, FindFirstFileA +
  FileTimeToLocalFileTime/FileTimeToSystemTime) and `_findnext`, every file
  found removed (`docs/re/saves.md`, "Autosaves"). The rotation lists
  nothing.
- `campaign_record_create` (`FUN_004a9050`, 3.9): `Conquests\*.BIQ`, from the folder
  of Conquests!' scenarios; `FUN_00473040` (multiplayer, with CoCreateGuid).
- Existence tests via FindFirstFileA in `FUN_0062e6f0`.

### 3.6 Common dialogs (comdlg32)

The engine's Windows file box: `file_dialog_save` (0x0062e250,
`GetSaveFileNameA` @0062e32b, called @00592703 from the save dialog `FUN_00592380`) and
`file_dialog_open` (0x0062e360, `GetOpenFileNameA` @0062e43b, called
@00593044 from the load dialog `FUN_00592d90`), thiscall, `ret 8`, the second argument
unread. They are used **only when INI `WindowsFileBox` != 0** (default 0). The save
dialog's flags are 0xe
(OFN_OVERWRITEPROMPT | OFN_HIDEREADONLY | OFN_NOCHANGEDIR), the load dialog's 0x180e
(also OFN_PATHMUSTEXIST | OFN_FILEMUSTEXIST); hwndOwner NULL. The object
(`civ3/include/civ3/engine/file_dialog.h`): +0x004 lpstrFile (0x104 bytes), +0x108
lpstrFileTitle (0x104), +0x310 lpstrFilter, +0x418 lpstrDefExt and +0x41c
lpstrInitialDir, the last two null where empty. A file title to start at is copied
into the file first. The result is the file (`al` of the first argument 0) or its
title, or null for a dialog cancelled. The load dialog gives the dialog `Latest Save`
to start at, and the dialogs' choice becomes `Latest Save`; the game never opens that
path itself, and a file that cannot be opened makes `load_game` return 1 and the
dialog show its error.

The object's constructor (0x0062e1e0, vtable 0x0067268c) clears the strings and points
+0x414, the filter's end, at the filter; its setters, hand-written with it, are the
title's (0x0062e5f0) and the extension's (0x0062e580), which clear the field for a null
string and refuse one longer than 0x104 and 3 bytes with 3, and the filter's
(0x0062e470, its arguments the patterns and then the description), which appends the
description and the patterns after the last pair, each
with its NUL and an empty string after it, and refuses a null with 3 and a pair that
`0x104 - strlen(description) - strlen(patterns)` has no room for after the filter's
bytes so far with 4. That bound lets the pair's last NUL reach +0x417, over the end
pointer, which the setter reads again after each copy, as the original does. Each
screen adds one pair, to a new object: `save_extension` (0x0072d844, "SAV", which no
code writes) is the only extension. The load screen also sets the search folder
(`search_path_set_folder`, 0x0062e660, `docs/re/engine.md`).

Both are hand-written on the host's dialogs (`civ3/engine/file_dialog.cpp`,
`platform/dialog.h`, #170, `native`): SDL3's, which ask before replacing a file and
choose only files that are there, as the flags ask, and give a name without an
extension the default one, as Windows' do. Any folder works, as on Windows: the
guest names the host's files outside the install as Wine does, below `Z:\` for the
host's root (on Windows, at their own paths; `platform/vfs.h`), and writes there go to
the host's file itself, the overlay applying only to the install. A file whose path
has a character that code page 1252 lacks, or is MAX_PATH bytes or more with its NUL,
is refused with a message, as the ANSI dialog cannot return it, and the dialog is
shown again. A rename onto another file system (the save's temporary file onto the
chosen one) copies, as MoveFileA does. For scripted sessions the script command
`dialog <host path>` or `dialog cancel` answers the next dialog (`hle/src/autotest.cpp`);
without an answer and without a display, a dialog is cancelled. The HLE's
GetSaveFileNameA and GetOpenFileNameA still answer cancel, for the build without
hand-written code.

### 3.7 File mapping summary

| function | mode | users |
|---|---|---|
| `FUN_0062aee0(name, seq)` read | CreateFileA(GENERIC_READ, FILE_SHARE_READ, OPEN_EXISTING, NORMAL\|SEQUENTIAL_SCAN or RANDOM_ACCESS) -> CreateFileMappingA(PAGE_READONLY) -> MapViewOfFile(FILE_MAP_READ) + GetFileSize | CampaignRecord.hof (004a89d0, 004a9560, 004a97a0, 004a9df0, 3.9), save/scenario readers 005920e0, 005fc820, 006003f0, 006010c0 (jackal PCX/FLC readers) |
| `FUN_0062afa0(name, size, seq)` write | CreateFileA(RW, 0, CREATE_ALWAYS) -> SetFilePointer(size)+SetEndOfFile -> PAGE_READWRITE -> FILE_MAP_ALL_ACCESS -> memset 0 | CampaignRecord.hof (004a9050, 004a97a0, 3.9), saves |
| `FUN_0062b0c0` | UnmapViewOfFile/CloseHandle | |
| `FUN_0059a440` / `FUN_0059a5e0` | as above, on `bic__in_.tmp`/`bic__out.tmp`, mapped themselves (hand-written on the platform's views, `civ3/game/biq/saved_scenario.cpp`) | scenario round-trip |

Mappings are read-only or write-all, never shared between processes, so they can be
emulated as read-whole-file into a buffer plus write-back on unmap.

### 3.8 CRT file layer

The statically linked MSVC6 CRT (`fopen`=`FUN_0064b09f`/`FUN_0064b06e`, `_sopen`
@00654f30, `_read_lk` @00651fba, `_write_lk` @0065163c, `_lseek_lk` @0065129d, `_commit`
@00652dda, `_chsize_lk` @00655fcd, `_access` @0064be95, `_chmod` @0064bfd7, `_mkdir`
@0064c016, `remove` @0064b0b2, `rename` @0064c9c2, `_findfirst` @0064c0df,
`_findnext` @0064c1ac) uses CreateFileA, ReadFile, WriteFile, SetFilePointer,
CloseHandle, GetFileType, FlushFileBuffers, SetEndOfFile, SetStdHandle,
GetFileAttributesA, SetFileAttributesA, CreateDirectoryA, DeleteFileA, MoveFileA,
FindFirstFileA/FindNextFileA/FindClose. Implementing these Win32 calls on a
case-insensitive VFS covers both the CRT and the direct callers. Replacing the CRT
functions with host libc wrappers would also work.
The functions from `fopen`, `fread` and `fwrite` down are hand-written now,
on the HLE's Win32 functions (`docs/re/crt.md`, "Files and streams").

### 3.9 The campaigns' record and the high scores

Two files keep a player's best games: `.\CampaignRecord.hof`, the best win of each of
Conquests!' nine campaigns, which the Campaigns screen shows, and `HighScores.cv3`, a
line per game ended, which the Hall of Fame shows. Both are hand-written
(`civ3/game/hall_of_fame.cpp`, `civ3/include/civ3/game/hall_of_fame.h`, #165), on the
mapped file and the C runtime's streams, which are the platform's.

| Function | Address | Convention | What |
|---|---|---|---|
| `campaign_record_construct` | 0x004a89d0 | thiscall, returns this | the record's constructor (the static object 0x009b9c08, before WinMain) |
| `campaign_record_create` | 0x004a9050 | thiscall, `al` | the file made from the folder of Conquests!' scenarios |
| `campaign_record_reload` | 0x004a9560 | thiscall, `al` 1 | the entries cleared and the file read again (or made) |
| `campaign_record_add` | 0x004a97a0 | thiscall, `ret 0x1c`, `al` | a campaign's win |
| `campaign_screen_init` | 0x004a9df0 | thiscall, `ret 4`, `al` 1 | the Campaigns screen's set-up (0x009b9c40) |
| `high_scores_write` | 0x00540710 | thiscall, `ret 8` | a line appended to HighScores.cv3 |
| `high_scores_read` | 0x00540820 | thiscall | the Hall of Fame's list read from it |

The compiler inlines the string copies of the record's create and its win as byte loops
and `"*."` as a three-byte move.

**The record** is a DataIO (`docs/re/saves.md`, "Records"), FOURCC "CMRC", of 0x34
bytes: `unknown_1c` (0 from its clear) and `count` (the entries in use), each a block of
its own, and a `std::vector` of entries of 0x348 bytes, ten of them at least. An entry
is a DataIO of FOURCC "GMRC" of three blocks: `unknown_1c` (1 from its clear), the
dwords from the campaign's name (0x104 bytes, the scenario's file name without its
folder and extension) to `race` (`campaign`, `score`, `unknown_12c`, `civilization`,
`difficulty`, `victory`, `race`, 0x120 bytes), and the civilization's noun and the
difficulty's name (0x104 bytes each). An entry not won yet has a score of -1, which the
screen shows as "Not Yet Victorious". The file is the record's records one after the
other (`CMRC 4 unknown_1c`, `CMRC 4 count`, then for each entry in use `GMRC 4`,
`GMRC 0x120`, `GMRC 0x208`), made 1.1 times their size (the float 1.1 times the int,
truncated: 7548 bytes of records for the nine campaigns make the installs' file of
8302) and zeros after them. The record's virtual methods (vtable 0x00668dac:
write at 8, read at 0xc, size at 0x10) and its vector's stay recompiled.

- **The constructor** makes the vector ten cleared entries, reads the labels of
  Labels.txt's `#CAMPAIGN_RECORD` into 19 strings of 0x104 bytes (0x009bb7f0; lstrcpynA's, once: the flag after them), the screen's texts and from
  the tenth the campaigns' names ("1 Mesopotamia" to "9 WWII in the Pacific"), sets
  `count` to 0 and opens the file only to see whether it maps: it does not read it.
  Where it does not (no file, or an empty one, which Windows maps no view of), create
  makes it.
- **Create** lists `Conquests\*.BIQ` (the folder of 0x00593f30, "*." and
  the extension of the pointer 0x00686048, in the game's temporary string)
  with FindFirstFileA. For each file whose name no entry in use has (compared whole,
  with its extension, which the entries' names never have, so every file passes),
  an entry is made, named the file without its folder and its last extension; where the
  name starts with one of the nine campaigns' names (an empty one starts every name),
  it is added at `count` (the vector grown to `count + 10` where it has no room), with
  `campaign` 1 and score -1, and the whole file written again. The result is whether it
  added any. The install's CampaignRecord.hof is what create makes, byte for byte, of a
  Conquests folder with all nine campaigns, though the install's lacks "2 Rise of Rome".
- **Reload** erases the entries, makes ten cleared ones, sets `count` to 0 and reads
  the file through the record's read, or makes it.
- **A win** (`campaign_record_add(campaign, name, civilization, score, difficulty,
  victory, race)`): an entry of the win, the difficulty's name and the civilization's
  noun (its vtable's 0x18); the record cleared (its vector reset to ten) and read
  again, or made; then the first entry in use of the name, if any, takes the win where
  its own score weighed by its own difficulty is not above the win's, weighed the same
  way (0x004a8480, inlined for the win's): twice the score for the 8th
  difficulty, then 1.8, 1.6, 1.4, 1.2, as it is and 0.8 times it down to the 2nd, 0.6
  times it for the 1st and any other, as floats in the x87, truncated. It takes the
  score, the civilization, the race, the victory's kind and the difficulty, and the
  names, where the scenario's are empty asked again (the difficulty's by the entry of
  the win's own, which its clear left 0); the whole file is written again. The result
  is whether it took it; the caller then shows the Campaigns screen, and before it
  0x004e2820 where every entry in use has a weighed score above 0 (0x004a96c0, which reloads the record first).
- **The Campaigns screen** (0x004aa190 runs it) resets the vector, reads
  the file (or makes it), and sets up the background (`art\Advisors\CampRecBG.pcx`), the
  Exit button and, where its argument is non-zero, the Hall of Fame and Next buttons
  (`art\interface\campRec.pcx`). The end of a game shows it with 0; the main menu's
  choice 6 (0x00550466) with 1.

**The end of a game** (`game_end`, 0x004f0e60; its sequence is in
`docs/re/players.md`, "The end of the game") writes a high score where the game's
rules are the default rules (0x00539290(2) false: not a scenario of rules of its own),
with the game's end's kind (Game+0x48, 6 for retiring) and whether the screen player
won (Game+0x4c, a player's index [likely: the winner's], is the screen player and the kind is
not 6). It adds a
campaign's win where the screen player won and the scenario's GAME `unknown_1b94`
(`docs/re/bic.md`; 1 in conquests 1 and 3, read at 0x009c5c64) is not 0: the
scenario's file name without its folder and extension, the player's race (twice), its
score (its victory points under Game::flags 0x26000, else its float score truncated),
its difficulty and the kind.

**The high scores** are a text file: `high_scores_write(kind, won)` opens it to append
(fopen "a", without checking the stream) and writes
`"%s %d %d %d %d %d\n"` of the screen player's leader's name (0x0055a270:
the custom name, or the civilization's leader's), each space a `_`, its race, score
(as above), difficulty, the kind and `won`. The Hall of Fame (0x0053f730,
on the object 0x00b2c678) reads it with `high_scores_read`: it empties its
two lists (+0x252c and +0x2538, a field, the first node and a cursor; each node deleted
through its vtable), opens the file to read and, until its stream's end-of-file flag,
fscanf's the same format into its frame's locals, makes each `_` a space and inserts a
node of 0x11c bytes in the first list by score (0x00540b70). It never
closes the file. A line that fscanf cannot read (an empty file's first) leaves the
locals as the stack had them, which the node then takes; no session reads an empty
file.

---

## 4. INI / configuration

- **File** `.\conquests.ini` (0072d0c8, pointed to by `PTR_s___conquests_ini_0072d0b4`).
  **Section** `[Conquests]` (0072d0bc). Nothing else is read with the profile API.
  `Civ3.opt` in the install dir is **not referenced** by the exe.
- The functions, hand-written on the platform's INI files (`civ3/game/prefs.cpp`,
  `platform/ini.h`, #155), all cdecl:

  | Address | Name | What |
  |---|---|---|
  | 0x00585b00 | `prefs_read_int(key, default, flag)` | `_itoa(default)` into `temp_str`, then GetPrivateProfileStringA(..., the buffer `prefs_value` points to, 0x100) or with `flag` a copy of the default; returns `atoi` of the global text reader's line |
  | 0x00585a30 | `prefs_read_string(key, default, flag)` | the key's text where `Prefs Format` (default "0") is 2 and `flag` is 0, else the default, into the same buffer; returns the reader's line |
  | 0x00586fd0 | `prefs_write_int(key, value, bits)` | `_itoa(value)`, or with `bits` its 32 bits as "1"/"0" from the highest, into `temp_str`, then WritePrivateProfileStringA; returns its result |
  | 0x00586fb0 | `prefs_write_string(key, value)` | WritePrivateProfileStringA |
  | 0x0047b3e0 | `prefs_read_and_write_int(key, default)` | read, then write back what it read |

  The buffer pointer `prefs_value` (0x00cad74c) follows the global
  text reader, and in the game points to the reader's line, whose `next` the readers
  reset to it: what callers read after a read is that line. The readers parse the line
  with the C runtime's `atoi` (white space, a sign, digits, wrapping at 32 bits:
  "12abc" is 12, "4294967296" is 0), which the hand-written ones do the same way on the
  line in guest memory, so a key's text gives what it gave; the default goes through
  `_itoa` and back, which gives it unchanged. A value is cut to 0xff bytes and a default
  loses the spaces at its end, as GetPrivateProfileStringA's are. The remaster answers
  `KeepRes`, `Video Mode` and `Refresh` itself (`ForceKeepRes`, `hle/src/config.cpp`,
  through `platform::ini::answer`), whatever the file holds.
- The new-game setup's keys (the setup is 0x00a52b70, right after the
  game object: `NewGame` in `civ3/include/civ3/game/game.h`), hand-written on the functions
  above (`civ3/game/prefs.cpp`, #164), both cdecl:

  | Address | Name | What |
  |---|---|---|
  | 0x00585bc0 | `prefs_read_setup(reset)` | every key below in order, each its default with `reset`; then the game's `preferences` \|= the setup's. Called at 0x004c8db4, 0x00471024, 0x004868c8 and the main menu's 0x0054f64b and 0x0054f76c |
  | 0x00587090 | `prefs_write_setup()` | the setup's `preferences` = the game's, "Prefs Format" 2, then every key below in order. Ten call sites |

  Both go through the keys in the same order, which `prefs.cpp` has as one table (split where the format goes), but for
  "Prefs Format": the reader reads it after the first three (always from the file, whatever
  `reset`, default 2) and a value of 1 makes `top_menu` one more; the writer writes it first.
  A number is read with `prefs_read_int`, a text or a dword of bits with `prefs_read_string`
  (so from the file only where "Prefs Format" is 2), and the value is then the global text
  reader's field of the line (up to a comma, trimmed: `text_read_field`, 0x0060e6f0): a number by `text_read_number` (0x0060e710: after "0x",
  "0b" or "0d" in hex, bits or decimal, otherwise `atoi`), bits by `text_read_bits`
  (0x0060e720: "0" and "1" from the highest, up to another byte), a text
  `strncpy`'d. A dword of bits' default is its 32 bits as "1" and "0" in `temp_str`; a
  number written goes in decimal, bits as 32 "1"/"0", a text as it is. The originals inline
  many of the reads and writes (in the reader the numbers up to the turn limit, the volumes
  and CustomLeaderName's, in the writer the numbers up to "holding vp locations"), which do
  what the functions do.

  | Key | Field (offset) | Kind | Default |
  |---|---|---|---|
  | Difficulty | `difficulty` (0x008) | number | 0 |
  | Aggression | `aggression` (0x0c4) | number | 2 |
  | Top Menu | `top_menu` (0x000) | number | 1 |
  | Prefs Format | (none) | number | 2, written as 2 |
  | Faction0 to Faction30 | `factions` (0x010, 31 dwords) | number | -1 |
  | num cities to eliminate | `cities_to_eliminate` (0x094) | number | 1 |
  | one city culture to win | `one_city_culture` (0x098) | number | 20000 |
  | all cities culture to win | `all_cities_culture` (0x09c) | number | 100000 |
  | domination pct terrain | `domination_terrain` (0x0a0) | number | 66 |
  | domination % pop | `domination_population` (0x0a4) | number | 66 |
  | building wonders | `points_wonders` (0x0a8) | number | 10 |
  | killing units | `points_kills` (0x0ac) | number | 10 |
  | researching advances | `points_advances` (0x0b0) | number | 5 |
  | capture cities | `points_cities` (0x0b4) | number | 100 |
  | holding vp locations | `points_locations` (0x0b8) | number | 25 |
  | capturing princess | `points_princess` (0x0bc) | number | 1000 |
  | Victory Point Limit | `victory_point_limit` (0x090) | number | 50000 |
  | Turn Limit | `turn_limit` (0x08c) | number | 540 |
  | Preferences | `preferences` (0x004) | bits | 0x0198a7fe |
  | Rules | `rules` (0x00c) | bits | 0x000481df |
  | Main Volume | `main_volume` (0x0c8) | number | 127 |
  | Sound Volume | `sound_volume` (0x0cc) | number | 127 |
  | Music Volume | `music_volume` (0x0d0) | number | 127 |
  | CleanMap | `clean_map` (0x0d4) | bits | 0x0001ae80 |
  | Governor | `governor` (0x0d8) | bits | 0 |
  | Gov Prod Never | `governor_never` (0x0dc) | bits | 0x00000018 |
  | Gov Prod Often | `governor_often` (0x0e0) | bits | 0 |
  | CustomLeaderName | `leader_name` (0x0e4, 0x20 bytes) | text | "" |
  | CustomLeaderTitle | `leader_title` (0x104, 0x18 bytes) | text | "" |
  | CustomFormalName | `formal_name` (0x11c, 0x28 bytes) | text | "" |
  | CustomNoun | `noun` (0x144, 0x28 bytes) | text | "" |
  | CustomAdjective | `adjective` (0x16c, 0x28 bytes) | text | "" |
  | CustomGender | `gender` (0x194) | number | 0 |
  | WorldAridity | `aridity` (0x19c) | number | the map's `aridity` |
  | BarbarianActivity | `barbarian_activity` (0x1a0) | number | the map's `chosen_barbarian_activity` |
  | WorldLandmass | `landmass` (0x1a4) | number | the map's `landmass` |
  | WorldOceanCoverage | `ocean_coverage` (0x1a8) | number | the map's `ocean_coverage` |
  | WorldTemperature | `temperature` (0x1ac) | number | the map's `temperature` |
  | WorldAge | `age` (0x1b0) | number | the map's `age` |
  | WorldSize | `world_size` (0x1b4) | number | the map's `world_size` |
  | WorldSeed | `seed` (0x1b8) | number | 0 |
  | WorldSeedName | `seed_name` (0x1bc, 10 bytes) | text | "0" |
  | ActualWorldAridity | `final_aridity` (0x1c8) | number | the map's `final_aridity` |
  | ActualBarbarianActivity | `final_barbarian_activity` (0x1cc) | number | the map's `barbarian_activity` |
  | ActualWorldLandmass | `final_landmass` (0x1d0) | number | the map's `final_landmass` |
  | ActualWorldOceanCoverage | `final_ocean_coverage` (0x1d4) | number | the map's `final_ocean_coverage` |
  | ActualWorldTemperature | `final_temperature` (0x1d8) | number | the map's `final_temperature` |
  | ActualWorldAge | `final_age` (0x1dc) | number | the map's `final_age` |
  | ActualWorldSize | `final_world_size` (0x1e0) | number | the map's `world_size` (the chosen one, as for WorldSize) |
  | ActualCiv0 to ActualCiv30 | `final_civs` (0x1e4, 31 dwords) | number | -1 |
  | Seafaring | `seafaring` (0x260) | number | 0 |

  The map's settings are its WCHR record's (`docs/re/map.md`), read as each key is. A text
  is cut to its field's size less one with a NUL after, but the seed's name, a plain
  `strncpy` of 10 bytes: one of 10 bytes or more has no NUL, and the writer's value then
  runs on into the padding and `final_aridity` after it, as the original's does. The
  setup's dwords at 0x0c0 and 0x198 are not keys. At a new game, 0x0054e140
  copies `rules` to the game's `flags`, `difficulty`, the victory point limit (to 0x268),
  the turn limit (between 1 and 1000, to `turn_limit`) and the eleven victory conditions
  from `cities_to_eliminate` on (to 0x340).

| key | default | read @ | write @ | controls |
|---|---|---|---|---|
| Video Mode | 0 | 56c217 | | target width with KeepRes (1024/1152/1280/1600) |
| KeepRes | 0 | 56c227 | | 0: 1024x768 mode switch; 1: desktop res or Video Mode (1.3 #9, #11) |
| QuickStart | 0 | 56c237 | | !=0 skips the intro and sets a main-menu "quick start" flag; 0x521 skips the intro only |
| NoSound | 0 | 56c249, 4c8dee, 54fdff | | skip sound.dll and music |
| Refresh | 0 | 56c25b | | refresh rate passed to `jgl+0x5c` |
| Yumbo | 0 | 56c26e | | ==907 sets an unused flag |
| NoForceFeedback | 0 | 56c28a | | skip IFC23 init |
| NoAIPatrol | 1 | 56c29c | | `DAT_00a52b6c = (val==0)` |
| Voice Quality | 0 | 56c2be, 499d00 (via 47b3e0) | 56c2cb | voice-chat quality (multiplayer) |
| FlavorRelationType / FlavorRelationPortion / FlavorTechBasePortion | 4 / 90 / 30 | 4406ea / 44070e / 440730 | | AI flavour tuning |
| Language | from text\version.txt | 5507c1 | | language id `DAT_00cc3e20` |
| MapZoom | 0 | 4c8dc0, 4e158f, 4e2ac2 | 4e1df2, 4e23dc | map zoom state |
| ScrollSpeed | 1 | 4e2b0e | 4e2aee | map scroll speed |
| GridOn | | 54e95b | 4c39ba, 4c39ca | map grid toggle |
| PlayIntro | 1 | 4e26d4 | | play CivComplete.bik |
| MainFontSize | 16 | 56c82b, 56c9f0 | | main-menu font size |
| Main Volume / Music Volume / SFX Volume | 127 | 54f54c... | 58773a (Main), 587760 (Music) | volumes (writer also writes `Sound Volume`) |
| GrandChoice | 0 | 54f613 | | main menu |
| WindowsFileBox | 0 | 5926bb, 59301e | 5926c9, 59302d | use comdlg32 instead of the jackal file browser |
| Latest Save | "" | 592f20 | 592d07, 593161, 5a1ba4 | last save path (default directory for Load) |
| Latest Scenario | "" | 59d55a | 59b0a9 | last scenario |
| Max Autosaves | 5 | 593c61 | | autosave rotation |
| FDTPrefs | 0 | 5dee19 | | advisor prefs bitmask |
| Net Name, Password, DirectIP, Location, Mpquick, TypeFilters, PlayerFilters, RulesFilters, StateFilters, PingFilters(2) | | 47eed7, 47ebec, 4839ec, 47e7c9, 550014, 47eb8b.. | 47eff5, 4819ef, 483a8a.. | multiplayer lobby UI |
| Prefs Format | "0" (2 in the setup's reader) | 585a30, 585bc0 | 587090 | prefs version: the strings are read only where it is 2 |
| the new-game setup's keys, above | | 585bc0 | 587090 | the new-game setup |

The shipped `conquests.ini` contains only `Voice Quality=0`, so every other key falls back
to its default. Missing file means defaults for everything. Emulation needs
GetPrivateProfileStringA and WritePrivateProfileStringA over a simple INI parser
(case-insensitive keys, `\r\n` line endings), against an overlay copy of the file.

Other text config files are read with CRT I/O through the resolver: `text\*.txt`
(jackal `#SECTION` format, `FUN_0060e870`), `Art\Animations\*\*.ini` and `Civ3XInf.dat`.

---

## 5. Timers, threads, synchronisation

### 5.1 Timer service (jackal `Timer` object, vtable 00671f94)

- Setup: `FUN_00620560(fn, ctx, period, res)` or `FUN_00620590(method, obj, arg, period, res)`.
  Start periodic: `FUN_00620660` (wrappers `FUN_006205d0`/`FUN_00620600`). Start one-shot:
  `FUN_006206e0` (wrapper `FUN_00620630`). Kill: `FUN_00620760`.
- If **period < 50 ms**: `timeSetEvent(period, res, FUN_006207e0, timerObj, TIME_PERIODIC or TIME_ONESHOT)`
  @00620696 / @0062070d. Kill with `timeKillEvent` @0062077a.
- If **period >= 50 ms**: `SetTimer(jgl+0x20()=HWND, (UINT_PTR)timerObj, period, FUN_00620830)`.
  SetTimer is @006206bd / @00620740. Kill with `KillTimer` @00620793. A one-shot SetTimer is marked with flag bit 0 and is killed by the
  dispatcher after it fires once.
- Both callbacks do only `PostMessageA(hwnd, 0x401 /*WM_USER+1*/, timerObj, 0)` and set
  `obj+0x24=1` (pending). `FUN_006207e0` would call `obj+4` directly on the multimedia
  thread if it were set, but no code sets it.
- Dispatch: jgl wndproc on 0x401 calls sink vtbl+0x30 = **`FUN_00630620(timer)`**. It clears
  pending. It does nothing if `DAT_00cc3afc != 0` (inside a filtered pump), or if a
  "modal" timer `DAT_00cc37cc` is set and this timer is not it. Otherwise it calls
  `fn(ctx)` or `method(obj, arg)`.
- Known timers:

| start site | object | callback | period | kind | purpose |
|---|---|---|---|---|---|
| @004952ec, @004de6d0 | 009f6500 | `LAB_004de5c0` | 66 ms | periodic | active-unit blink (QPC, toggles every 0.5 s) |
| @004d7a0d | popup+0x38 | `LAB_004ee500` | 1000 ms | periodic | the script popup `FUN_004d7810` spins `while(obj+4) pump`. The first tick clears obj+4, which ends the modal wait, then re-arms a 4000 ms timer (`LAB_004ee4e0`: kill + timeGetTime stamp) @004ee51c |
| @004d7f84, @004f6700 | 00a26864 / map+0x2e164 | `LAB_004ee790` -> `FUN_004d7ec0` | 30000 ms | re-armed | ambient map sound: plays a random-pan, random-pitch ambient effect via sound.dll, then re-arms itself for 30-60 s |
| @004eb469 | map+0x4d88 | `LAB_004ee590` | 250 ms | one-shot | map mouse-move handler `FUN_004eab10`: hover delay (tile info) |
| @004eb6d7 | map+0x4e24 | `LAB_004ee6b0` | 500 ms | one-shot | same handler: hover effect (calls IFC23 force-feedback `FUN_0060bd20`) |
| @0060acc0, @0060b48e, @0060b508, @0060b777, @0060b9ea | jackal widgets | `LAB_0060b8e0` | widget field (+0x630, +0x5ac) | one-shot/periodic | button auto-repeat, tooltips |
| @0060f502 | jackal widget | `LAB_0060f390` | +0x5c | one-shot | widget delay |

**Emulation:** use one timer service, for example a thread or SDL timers that push an
event into the game's own queue, delivered as 0x401 to the sink on the main thread. The
50 ms split does not need to be kept.

`timeBeginPeriod`/`timeEndPeriod`/`timeGetDevCaps` exist only in the CPU-speed routine
`FUN_0062d500`, which is never called (section 11).

### 5.2 Threads

- The exe creates no threads: it imports no `CreateThread`. Its code runs on the main
  thread, but for the WINMM timer callback (5.1) and the DirectPlay8 and DirectPlay Voice
  callbacks.
- Synchronisation objects:
  - CRITICAL_SECTIONs 009afcb0/009afc98/009afc80 (network receive/send queues, initialised
    by the layer's setup `FUN_00499d00`, shared by the main thread and the DirectPlay8
    callbacks) and 009af9d0 (the voice setup `FUN_0049c130`).
    00990370 is used during the main-menu multiplayer connect.
  - Mutex `smciv3PTW21030` (single instance).
  - The CRT's own locks.
  - Legacy network object `FUN_00630870`/`FUN_00630ac0` (events +0x14/+0x18,
    WaitForMultipleObjects, CS +0x38): dead, because `DAT_00cccbc8`/`DAT_00cccbc0` are never
    assigned a non-null value.

---

## 6. OpenGL

- Object vtable 006724b4, ctor `FUN_0062b110` (static init; GetVersionExA picks the Y
  orientation). Init `FUN_0062b1a0(surface)`:
  1. HDC = surface->vtbl+0x28 (a jgl surface's memory DC).
  2. Unless already done for this surface (a flag at +0x28 of the surface):
     `ChoosePixelFormat(hdc, {PFD_DRAW_TO_BITMAP|PFD_SUPPORT_OPENGL, RGBA, 16-bit})` and
     `SetPixelFormat`. This is Microsoft's **generic software OpenGL rendering into a DIB**.
  3. `wglCreateContext`, `wglMakeCurrent`.
  4. `FUN_0062b400`: `glHint(GL_PERSPECTIVE_CORRECTION_HINT, GL_FASTEST)`,
     `glEnable(GL_LINE_SMOOTH)`, `glHint(GL_LINE_SMOOTH_HINT, GL_NICEST)`,
     `glEnable(GL_BLEND)`, `glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA)`.
  5. Projection: `glOrtho` with pixel coordinates, with the Y flip chosen by the
     Windows-version flag.

  Teardown is `FUN_0062b3d0` (wglMakeCurrent(0,0), wglDeleteContext).
- Primitives: `FUN_0062b450(x1,y1,x2,y2)` = `glBegin(GL_LINES); glVertex2i(x1,y1); glVertex2i(x2,y2); glEnd; glFlush`.
  `FUN_0062b490(color16)` / `FUN_0062b570(alpha)` = glColor4f. `FUN_0062b5b0(w)` =
  glLineWidth. `FUN_0062b5d0` = `glEnable(GL_LINE_STIPPLE); glLineStipple(5, 0xAAAA)`.
  `FUN_0062b5f0` = disable stipple.
- **Init sites** (13): map view `FUN_004e2b00` @004e2b7f (at start-up), 004aa21d,
  004dd8d6 (main map draw `FUN_004dd800`), 004e48fb/004e55fc (map overlays), 004f94cf,
  004fd287 (demographics), 0053408e (Foreign Advisor `FUN_00533290`), 0053fbc7, 005736ea,
  0058d089 (replay screen), 005b1b16, 005d095b.
- **Line users**: about 75 call sites. They draw the outlines of city name labels on the
  map (004de1a9), map overlays (004e4f63..004e5e87), Foreign Advisor relation lines between leader heads
  (0052ef0e..0053203c; stippled at @0052ef18, @00530f17, @00531d28), the replay map and
  graphs (0058e6cc), and advisor charts (004fb268, 004fd692, 00540339, 00570178,
  005d0ef2...).
- Essential? **No for booting. Yes for full fidelity.** The return value of
  `FUN_0062b1a0` is ignored, and with no current context the gl* calls are no-ops. The
  remaster's implementation is described in `docs/opengl.md`.
- Related: `StretchBlt(surfDC, dx, dy, w, h, surfDC, 0, 0, w, h, SRCCOPY)` @004f0660 is a
  screen-shake effect (random +/-2 px self-blit on the main map surface's HDC from
  surface vtbl+0x28).

---

## 7. Bink

Player object (vtable 006724c4): ctor `FUN_0062b990`, close `FUN_0062b9e0`/`FUN_0062b9d0`;
setting the HWND is inlined.

`FUN_0062ba10(path, x, y, lpDirectSound)`:
```
if (lpDS) BinkSetSoundSystem(BinkOpenDirectSound, lpDS)   // lpDS = FUN_005f9170() = sound.dll's IDirectSound*
BinkSetIOSize(0x9C4000)                                     // 10,240,000-byte IO buffer
bink = BinkOpen(path, BINKIOSIZE (0x01000000))
fail if !bink || bink->ReadError(+0x1c)
buf  = BinkBufferOpen(hwnd, bink->Width, bink->Height, 0 /*BINKBUFFERAUTO*/)
BinkBufferSetOffset(buf, x, y)
"playing" flag DAT_00cad40c = 1 (an input handler clears it to abort)
ShowCursor(FALSE)
do {
   while (BinkWait(bink)) { FUN_00626980(); FUN_006269e0(); }   // pump key+mouse while waiting
} while (DAT_00cad40c && FUN_0062bb00())
ShowCursor(TRUE)
```
`FUN_0062bb00` (frame): `BinkDoFrame`. If `BinkBufferLock(buf)`:
`BinkCopyToBuffer(bink, buf->Buffer(+0x14), buf->BufferPitch(+0x18), buf->Height(+4),
0, 0, buf->SurfaceType(+0x10))`, then `BinkBufferUnlock`. Then
`n = BinkGetRects(bink, buf->SurfaceType)`, `BinkBufferBlit(buf, bink->FrameRects(+0x34), n)`.
If `FrameNum != Frames`: `BinkNextFrame`. The pixel format is **whatever BinkBuffer
selected** (`SurfaceType`, typically DirectDraw overlay/off-screen or DIB 16/24/32-bit).
The exe passes it through unchanged. Presentation **bypasses jgl**: BinkBuffer draws
straight onto the HWND.

Movies:
- Intro `FUN_004e26a0` (from `FUN_004f61b0` when QuickStart==0, if INI `PlayIntro`==1 and
  not launched with +connect/+host): resolver(`Art\Movies\CivComplete.bik`, non-fatal)
  (exists in `Conquests\Art\Movies`). It first tries `jgl+0x6c(640,480)` (temporary 640x480
  mode). On success it plays at (0,60) and then calls `jgl+0x70` (restore). Otherwise it
  plays centred at ((W-640)/2, (H-360)/2).
- Victory / space race `FUN_004e2820(param)` (called @004f180e with 0 from `FUN_004f0e60`, and
  @004f340b with 1 from `FUN_004f1b60`, both game-end code): `Art\Movies\victory_movie.bik` (param==0) or
  `Art\Movies\race.bik`, from the CD if Min_Install, otherwise via the resolver.
  `race.bik` exists only in `<root>\Art\Movies`, so it is found through the `..\`
  fallback. `victory_movie.bik` is in `Conquests\Art\Movies`.
- `intro.bik` in `<root>` is not referenced by this exe.

The only BinkBuffer fields the exe reads are +0x04 (Height), +0x10 (SurfaceType),
+0x14 (Buffer) and +0x18 (Pitch). The remaster's implementation is described in
`docs/movies.md`.

---

## 8. Services

### 8.1 DirectPlay, GameSpy, COM

- **DPLAYX.dll and MSVFW32.dll**: only orphaned name strings at 0067e95c/0067e8ec. The
  import directory has no descriptor for them, and no LoadLibrary references them. They
  are never loaded.
- **COM** (ole32 CoCreateInstance, CLSCTX_INPROC_SERVER). There is no CoInitialize in the
  exe; sound.dll calls CoInitialize on the main thread.

| site | CLSID | IID | purpose |
|---|---|---|---|
| @00499d3b `FUN_00499d00` | {286F484D-375E-4458-A272-B138E2F80A6A} CLSID_DirectPlay8Peer | {5102DACF-241B-11D3-AEA7-006097B01411} IID_IDirectPlay8Peer | multiplayer transport (Initialize with handler `LAB_0049b9c0`) |
| @00499d75 | {667955AD-6B3B-43CA-B949-BC69B5BAFF7F} CLSID_DirectPlay8LobbiedApplication | {819074A3-016C-11D3-AE14-006097B01411} | lobby launch detection |
| @0049a4fb, @0049a602 | {934A9523-A3CA-4BC5-ADA0-D6D95D979421} CLSID_DirectPlay8Address | {83783300-4063-4C8A-9DB3-82830A7FEB31} IID_IDirectPlay8Address | host/device addresses |
| @0049bf9f | {0F0F094B-B01C-4091-A14D-DD0CD807711A} CLSID_DirectPlayVoiceTest | {D26AF734-208B-41DA-8224-E0CE79810BE1} | voice setup wizard (if `Voice Quality`) |
| @0049c1be | {D3F5B8E6-9B78-4A4C-94EA-CA2397B663D3} CLSID_DirectPlayVoiceServer | {FAA1C173-0468-43B6-8A2A-EA8A4F2076C9} IID_IDirectPlayVoiceServer | voice server on the host (`FUN_0049c130`, where `multiplayer_state` is 4 or 2) |
| @0049c2e8 | {B9F3EB85-B781-4AC1-8D90-93A05EE37D7D} CLSID_DirectPlayVoiceClient | {1DFDC8EA-BCF7-41D6-B295-AB64B3B23306} IID_IDirectPlayVoiceClient | voice client (`FUN_0049c130`) |

  The application GUID passed to DirectPlay8 is {886188F0-F89C-46C2-95F4-9834AFC4B8C6}
  (0072c2b4, @0054ff4b). All of this is reached only from the multiplayer menu
  (`FUN_0047b560` @0054ff55). Emulation: CoCreateInstance returns `REGDB_E_CLASSNOTREG`,
  and the game shows its multiplayer-init error.
  The network layer's state (0 to 6, at 009afd74) and what game code asks of it:
  `docs/re/multiplayer.md`.
- **CoCreateGuid**: `FUN_00473040`, `FUN_00591bb0`, `FUN_005920e0` (unique ids for
  multiplayer and saves). Map it to random bytes.
- **WSOCK32** (by ordinal: 115 WSAStartup, 23 socket, 2 bind, 20 sendto, 17 recvfrom,
  18 select, 52 gethostbyname, `connect`, `ioctlsocket`, `setsockopt`, ...), used only by
  the **GameSpy SDK**, seven runs of code between the game's objects (`master.gamespy.com`,
  `\heartbeat\%d\gamename\%s`, query-reporting with secret key "h4D8Wc" on UDP port
  26900, `qr_init` = `FUN_00626aa0`, called from the staging screen `FUN_004971c0`). The SDK is **dropped**
  (#87): LAN games are DirectPlay's, and what the exe does with GameSpy is in
  `docs/re/multiplayer.md`, "LAN games and GameSpy". The HLE's Winsock, where every call
  fails, stays for the build without hand-written code. "IPLogfile.txt" (0x0047aea0) is
  game code, not GameSpy's.

### 8.2 Comdlg, clipboard, process, IFC23

- comdlg32: only with `WindowsFileBox`=1 (3.6).
- Clipboard: the jackal edit-box key handler `FUN_00624b50`. Ctrl+C / Ctrl+X: OpenClipboard(0),
  EmptyClipboard, GlobalAlloc(GMEM_DDESHARE=0x2000, len+1), GlobalLock/Unlock,
  `SetClipboardData(CF_TEXT)`, CloseClipboard. Ctrl+V: `GetClipboardData(CF_TEXT)` and
  insert the text. `MessageBeep(0)` on invalid input or overflow (`FUN_00624b50`,
  `FUN_006250f0`). Map to SDL_SetClipboardText/SDL_GetClipboardText.
- TerminateProcess: only the CRT abort path (GetCurrentProcess + TerminateProcess @0064a14c).
- Get/SetProcessAffinityMask: only the HT detection in the CPU-info library (11), which is
  dropped. The original mask is restored. Emulate as mask=1 and success.
- IFC23 (Immersion TouchSense / Logitech iFeel): static import; init at 1.3 #14.
  `CImmProject::Start(effect,...)` (`FUN_0060bd20`) on mouse-over events ("mouseoverleft",
  "mouseoverright", "mousescroll", ...), and `Stop` (`FUN_0060bd60`). Stub
  `CImmDevice::CreateDevice` to return NULL; nothing else is then reached.
- CreateWindowExA @0062905f (`FUN_00628db0`, jackal file browser): an invisible "LISTBOX"
  (style 0x40000040, never shown). No SendMessage is imported, so it is unused. Return a
  dummy non-null HWND. DestroyWindow in `FUN_00628cf0`.
- GetFocus + GetWindowLongA(GWL_HINSTANCE) == `jgl+0x24()`: an "our window has focus" check
  (`FUN_004de430`). GetForegroundWindow == `jgl+0x20()` gates ClipCursor (`FUN_006033e0`).
- `MessageBoxA` sites: `FUN_00401130`/`FUN_00633090`/`FUN_004017e0`
  (debug asserts), `FUN_0049bf80` (voice test), 004ce910..004d4b10 (debug/"remark" boxes),
  004fcc10 (DataIO errors: "Fourcc mismatch", "past End of File", "Out of sync"), and the
  CRT's `__crtMessageBoxA` (`FUN_00655638`, which does LoadLibraryA("user32.dll") and
  resolves MessageBoxA/GetActiveWindow/GetLastActivePopup).
- `OutputDebugStringA` (38 functions): debug log. Route it to stderr.

---

## 9. Input (exe side; jgl delivers the actual key and mouse messages)

| API | sites | use |
|---|---|---|
| GetAsyncKeyState(VK_SHIFT) | 31 sites (0041bef1, 0041f793, 0046a45e, 0046a6b6, 004c8ddd, 004de3c7, 004e07b9, 004e7463, 004e9a10, 004ea34d, 004fa456, 0051fc2e, 00532451, 0053580a, 00546e2f, 00575fae, 005a94e5, 005a99a7, 005b97ad, 005bac11, 005c49bc, 00616d44, 0062594a...) | Shift-modified actions (multi-select, alternate orders, skip sound at boot) |
| GetAsyncKeyState(VK_CONTROL) | 004e746f (`FUN_004e6db0`), 00616caf (`FUN_00616b30`) | Ctrl-modified actions |
| GetAsyncKeyState(VK_LBUTTON) ^ GetSystemMetrics(SM_SWAPBUTTON) | `FUN_00604570` @00604573 | "left button physically down" (drag) |
| GetKeyState(VK_SHIFT/VK_CONTROL/VK_ALT) | `FUN_00630280` @0063028a/@0063029c/@006302aa | modifier bits 0x10000/0x20000/0x40000 added to key events |
| GetKeyState(VK_CAPITAL) | 005b979f, 005bac03, 005c49b4 | Caps Lock toggle |
| GetKeyState(VK_NUMLOCK) | 004e0c58 | NumLock toggle selects keypad movement |
| MapVirtualKeyA(vk, MAPVK_VK_TO_CHAR) | `FUN_00606060` (six inlined copies of the lookup), @006173b3 | VK to character for hotkeys (numpad VKs are excluded) |
| ClipCursor(rect / NULL) | `FUN_006033e0`, `FUN_00603480`, `FUN_006305e0` | confine the mouse to the game rect when foreground (fullscreen), release on deactivate |
| LoadCursorA(NULL, IDC_ARROW/IDC_WAIT/IDC_SIZENWSE..SIZENS) + SetCursor/GetCursor | 14 functions (004f5ef0, 005584f0, 005694d0, 00591bb0, 0059a760, 005a0050, 005a1b20, 005d16f0...) | wait cursor during AI turns, saves and loads; resize arrows. The game cursor `DAT_00a0e17c` (from jgl, Art\Animations\Cursor) is restored with SetCursor. |
| ShowCursor(FALSE/TRUE) | 004f7d80, 004f8a00, 00606b70, 0062ba10 (Bink) | hide during movies and some screens (counted loops) |
| GetSystemMetrics | SM_CXSCREEN/SM_CYSCREEN (KeepRes), SM_CXCURSOR/SM_CYCURSOR (`FUN_006340d0`), SM_CYHSCROLL (`FUN_0060cb90`), SM_SWAPBUTTON | |

---

## 10. Errors and exceptions

- **Only one C++ try/catch exists.** Parsing all 568 FuncInfo records finds a single try
  block: `FUN_004269e0` with `Catch@00426a39` (`catch(...)`). This is the STL
  `basic_string::_Copy` allocation retry (`try { new(n|31) } catch(...) { new(n) }`). All
  other FuncInfos are unwind-only (destructor cleanup).
- Throw sites (`__CxxThrowException@8` @0064aa07 -> RaiseException 0xE06D7363):
  - `std::out_of_range("invalid vector<T> subscript")` (ThrowInfo 0067414c):
    `FUN_00425ee0`, `FUN_004edbe0`, `FUN_004f72e0`, `FUN_00576cd0`, `FUN_005771d0`,
    `FUN_0058c250`, `FUN_005b2590` (`vector::at` / `_Xran` copies).
  - `throw int` (ThrowInfo 006755ac):
    - `FUN_004997f0` (`_Xlen`, from string ops 00425fd0/004261e0/00426380/005b2670).
    - `FUN_0052ccc0`/`FUN_0052d2c0` (a FLAV section's version other than 1, its flavours'
      and its own reader, called from the scenario loader `FUN_00594290`).
  - None of these are caught. They reach the CRT unhandled filter (00650544, installed by
    the static init `SetUnhandledExceptionFilter` @0065058f) and end in `terminate()`.
    `docs/ARCHITECTURE.md`, "Exceptions", lists every throw site and what was decided: guest
    exceptions are fatal, `_CxxThrowException` raises as the original does and the HLE's
    `RaiseException` reports the type and traps. The `fs:[0]` registrations stay, as
    code below them saves the links.
- SEH `__try/__except` (`__except_handler3` = `LAB_0064d2a4`): CRT only (entry, `_XcptFilter`
  via UnhandledExceptionFilter @00653089, locale and heap helpers), plus the CPU-detection
  functions `FUN_00642210` and `FUN_00642290` (they probe SSE/SSE2 OS support by executing
  `orps`/`xorpd` and catching #UD), which are dropped with the library (11).
- `RtlUnwind`: only in the EH runtime (00649adb, 00649d80, 0065681a).
- `IsBadReadPtr`/`IsBadWritePtr`/`IsBadCodePtr`: only in the C++ EH runtime validation helpers
  (`FUN_00653f31`/`FUN_00653f4d`/`FUN_00653f69`, called only from the EH runtime functions `FUN_0064d459` and `FUN_0064d987`). The game itself does
  not rely on them. Return "not bad".
- Game-level error reporting is `FUN_005cdac0(textKey, fatal)` (LOADNOTFOUND,
  INSTALLATION_ERROR_CIV3, FONT_ERROR, ...). It shows a jackal popup, not a MessageBox.

---

## 11. CPU-specific code

- `cpuid` sites: 0062d16f/0062d184 (`FUN_0062d160`), 0062d481..0062d4c4 (`FUN_0062d460`,
  brand string), 0062d6eb, 0062e08f..0062e1be (`FUN_0062e080`/`FUN_0062e0a0`,
  logical-processor count and APIC id), 00641fbe (vendor "GenuineIntel"/"AuthenticAMD",
  `FUN_00641f60`), 006420f6/0064212a (`FUN_006420a0`) and 006421bc/006421f0
  (`FUN_00642170`, feature flags), 00642499/006424cd (`FUN_00642450`). `FUN_00642010`
  tests EFLAGS.ID (cpuid supported).
- `rdtsc`: 0062d538, 0062d551 in `FUN_0062d500` (clock-speed measurement with
  timeBeginPeriod). **Not reached**: `FUN_0062ce00` is called with `param_1=0` @0056c000,
  and `FUN_0062d9a0`/`FUN_0062d6d0` need `param_2[0x24]`, which is zero.
- All of it belongs to Intel's sample CPU-info/HT-detection code, called once from
  WinMain. Its output (`DAT_00b42998`, 0x98 bytes) is read in one place: the FLC palette
  loader (`flc_color`, 00601870) copies 16 bytes at a time with `movdqu` (0060193b,
  00601940) when the SSE2 flag at 0x00b429ac is set. The library sets it when its probe
  (`FUN_00642290`: `xorpd xmm0, xmm0` inside `__try`) does not fault, even though the
  runtime's `cpuid` reports no SSE2. Both paths give the same palette. Nothing else in the
  game is gated on it.
- SIMD: the palette copy above, and the two probes in `FUN_00642210` (`orps`) and
  `FUN_00642290` (`xorpd`). There are no MMX instructions. The x87 FPU is used normally
  (`_ms_p5_test_fdiv` via IsProcessorFeaturePresent).
- **Dropped** (#86): the entry is hand-written as what it returns, 1 for any result to fill
  (`civ3/libs/cpu_info.cpp`), with the two `Sleep(0)` calls that the HT detection
  (`FUN_0062d210`) makes on the HLE's one processor, as each advances the deterministic
  clock, from which saved games take their play time; and the rest of the library is not
  recompiled (`docs/ARCHITECTURE.md`, "Dropped libraries"). The probes' `__except`
  filters (0064226a and 006422e2, the second slot of the scope tables 00672b58 and
  00672b68, which their `_except_handler3` registrations push) are no code's callees:
  only those tables hold their addresses, and only exception dispatch, which the runtime
  never does (`docs/ARCHITECTURE.md`, "Exceptions"), reads the tables. `areas.toml` lists
  them as the library's entries that nothing reaches, which trap. What it wrote, the result at
  `DAT_00b42998`, its own block of `.bss` (00cc3fd8..00ccc4f0) and 00ccf768, the golden
  master's state hash takes for zeros (`tools/recomp/data/areas.toml`). So the SSE2 flag
  stays 0, and the loader, hand-written too (`civ3/engine/flc.cpp`, `docs/re/engine.md`,
  "FLC animations"), takes the plain path, as the original does on a CPU without SSE2.
  The two paths leave different values in one slot of the loader's frame, `[esp+0Ch]`:
  each packet stores its byte count there (`count*3`, 006018ed), and the SSE2 path, when
  the count is at least 16, overwrites it with what is left after the 16-byte blocks
  (`count*3 & 0xF`, 0060192d). The hand-written loader leaves the count, the plain path's.
  The SSE2 path also left its last block in xmm0, which nothing else reads: the only other
  code with xmm registers is the library's own probes, which run before any FLC is loaded.
  The runtime's `cpuid` and `rdtsc` and the lifter's SSE forms (`op_movdqu` in
  `tools/recomp/lift.py`) stay for the build without hand-written code, which still runs
  the library and the loader.

---

## 12. Prioritised API list

### A. Required to reach the main menu

| group | APIs |
|---|---|
| CRT bootstrap | GetVersion, GetVersionExA, HeapCreate/HeapAlloc/HeapReAlloc/HeapFree/HeapSize/HeapDestroy, VirtualAlloc/VirtualFree, TlsAlloc/TlsGetValue/TlsSetValue/TlsFree, GetCommandLineA, GetEnvironmentStrings(W)/FreeEnvironmentStrings(A/W), GetStartupInfoA, GetStdHandle, GetFileType, SetHandleCount, GetModuleFileNameA, GetModuleHandleA, GetProcAddress, GetACP/GetOEMCP/GetCPInfo, MultiByteToWideChar/WideCharToMultiByte, LCMapStringA/W, GetStringTypeA/W, CompareStringA/W, Initialize/Enter/Leave/DeleteCriticalSection, InterlockedIncrement/Decrement, GetSystemTimeAsFileTime, GetTimeZoneInformation, SetUnhandledExceptionFilter, GetLastError/SetLastError, SetEnvironmentVariableA, ExitProcess |
| process | CreateMutexA/ReleaseMutex, CloseHandle, GetCurrentProcess, Get/SetProcessAffinityMask, Sleep, IsProcessorFeaturePresent (via GetProcAddress) |
| files | CreateFileA, ReadFile, WriteFile, SetFilePointer, SetEndOfFile, GetFileSize, FlushFileBuffers, GetFileAttributesA, SetFileAttributesA, CreateDirectoryA, DeleteFileA, MoveFileA, FindFirstFileA/FindNextFileA/FindClose, FileTimeToLocalFileTime/FileTimeToSystemTime, CreateFileMappingA/MapViewOfFile/UnmapViewOfFile, GetCurrentDirectoryA, lstrcpynA, CharUpperA. All of these run on a **case-insensitive, backslash-translating VFS** with a write overlay. |
| config | GetPrivateProfileStringA, WritePrivateProfileStringA |
| registry | RegOpenKeyExA, RegQueryValueExA (`Install_Path` answered with the install root, `Min_Install` ERROR_FILE_NOT_FOUND), RegCloseKey; RegCreateKeyExA/RegSetValueExA refused (GameSpy only) |
| modules | LoadLibraryA("jgl.dll" / ".\\sound.dll" / "user32.dll"), GetProcAddress(by name and by ordinal), FreeLibrary. Map them to the reimplemented jgl/sound objects. |
| time | timeGetTime, GetTickCount, QueryPerformanceCounter/Frequency, GetLocalTime |
| timers and messages | SetTimer/KillTimer, timeSetEvent/timeKillEvent, PostMessageA (WM_USER+1 and WM_KEYDOWN reinjection into the jgl queue) |
| input and cursor | GetAsyncKeyState, GetKeyState, MapVirtualKeyA, GetSystemMetrics(0,1,3,0xd,0xe,0x17), LoadCursorA/SetCursor/GetCursor/ShowCursor, ClipCursor, GetForegroundWindow, GetFocus/GetWindowLongA, SetRectEmpty/IsRectEmpty/UnionRect/IntersectRect/InflateRect/OffsetRect/PtInRect, ReleaseCapture |
| IFC23 (stub) | CImmDevice::CreateDevice returns NULL (the other 6 exports are then unreachable) |
| GL | ChoosePixelFormat, SetPixelFormat, wglCreateContext, wglMakeCurrent, wglDeleteContext, glHint, glEnable, glDisable, glBlendFunc, glMatrixMode, glOrtho, glLoadIdentity (map init calls these at boot). The line calls (glBegin/glVertex2i/glEnd/glFlush/glColor4f/glLineWidth/glLineStipple) run when the map is drawn. |
| misc | mmioStringToFOURCCA (trivial), OutputDebugStringA, MessageBoxA (asserts) |
| Bink (skippable) | Only if PlayIntro=1: BinkSetSoundSystem/BinkOpenDirectSound, BinkSetIOSize, BinkOpen, BinkBufferOpen/SetOffset/Lock/Unlock/Blit/Close, BinkDoFrame, BinkCopyToBuffer, BinkGetRects, BinkNextFrame, BinkWait, BinkClose. A NULL from BinkOpen skips a movie cleanly. |

### B. Additionally needed to play a loaded save

- The same set, plus heavier use of the file layer: the jackal load browser
  (FindFirstFileA of its folder, hand-written on the platform's search), CRT
  fopen/fread/fseek on `.SAV`, the `bic__in_.tmp`/`bic__out.tmp` file mappings,
  autosave writing, `_findfirst`, `remove`, `rename`.
- GL line rendering (city label outlines, advisor screens).
- StretchBlt (screen shake: the main surface blitted onto itself).
- Clipboard (OpenClipboard/EmptyClipboard/SetClipboardData/GetClipboardData/CloseClipboard,
  GlobalAlloc/GlobalLock/GlobalUnlock) and MessageBeep for text boxes (city names, chat).
- GetLocalTime (easter eggs, late-night message).
- Bink for the victory and space-race movies (end of game only).

### C. Optional or multiplayer only (stub returning failure)

- comdlg32 GetOpenFileNameA/GetSaveFileNameA (`WindowsFileBox`=1 only).
- ole32 CoCreateInstance (DirectPlay8 Peer/Address/LobbiedApplication, DirectPlayVoiceTest,
  DirectPlay Voice server and client) and CoCreateGuid.
- WSOCK32 (GameSpy).
- SetEvent/ResetEvent/WaitForMultipleObjects (the dead legacy network object, 5.2).
- GetDriveTypeA (Min_Install only).
- CreateWindowExA("LISTBOX") / DestroyWindow (dummy handle).
- IFC23 Start/Stop/CreateEffect/OpenFile/CImmProject ctor/dtor.
- mmioRead/mmioDescend/mmioAscend (`FUN_0063a600`/`FUN_0063a850`, a RIFF "advance_frame"
  player that cannot be reached: no mmioOpen import), timeBeginPeriod/timeEndPeriod/
  timeGetDevCaps (unreached CPU-speed code), IsBad*Ptr, RaiseException/RtlUnwind
  (EH runtime only), UnhandledExceptionFilter.
- DPLAYX.dll and MSVFW32.dll: not imported at all.

---

## Appendix A: jgl vtable slots called by the exe

Observed from the exe side only. Exact semantics belong to the jgl doc.

| slot | jgl fn | exe usage |
|---|---|---|
| +0x04 | 1003b400 | init(sink 00cacd70, title, primary surface 00cad030, 0x8b): creates the window |
| +0x0c | 1003b2c0 | release (in `FUN_00634390` before FreeLibrary) |
| +0x10 | 1003bea0 | called once after init (show or activate) |
| +0x20 | 1003be80 | returns **HWND** (`[this+0x144]`): SetTimer, KillTimer, PostMessage, sound/Bink HWND |
| +0x24 | 1003be90 | returns **HINSTANCE** (`[this+0x140]`): IFC23, CreateWindowEx, focus check |
| +0x28, +0x2c, +0x30, +0x38 | | screen and dirty-rect operations (00604500, 00604e80, 00605010, 00602650...) |
| +0x58 / +0x5c / +0x60 | 1003b870 / 1003b900 / 1003b810 | set video mode (w,h,16) / (w,h,16,0,refresh) / (w,h,16,1) |
| +0x6c / +0x70 | 1003bc40 / 1003bcb0 | temporary 640x480 mode for the intro / restore |
| +0x74, +0x88 | | fonts (`FUN_00634150`, `FUN_0062b710`) |
| +0x78, +0x7c, +0x80, +0x8c..+0x94 | | surface create and destroy (005fc000, 005fc710, 005f8af0...) |
| +0x9c / +0xa0 | | set/get the sprite scale (005f8130, 005f84b0, 005f8630...) |
| +0xa4, +0xa8, +0xac | | Present from 00606780; the width and height in 13 functions (00604cb0 popup centring, 00611530 popup show, 0061a480, 00558650...) |
| +0xb4 | 1003bf10 | pixel format query (1 = 565), about 760 calls |
| +0xb8, +0xbc, +0xc0, +0xc4 | | font/palette system init and term |
| +0x124..+0x150 | 1003d430..1003d8a0 | message pump variants (1.5) |

## Appendix B: key global addresses

`DAT_00cab2cc` jgl object; `DAT_00cacd70` exe event sink; `DAT_009c3508` game object
(path resolver `this`); `DAT_00b42990` instance mutex;
`DAT_00cc3afc` pump mask; `DAT_00cc37bc` quit-game flag; `DAT_00a283dc` back-to-menu flag;
`DAT_009c7338`/`DAT_009c733c` screen width/height; `DAT_0072fed8` colour key;
`DAT_00cad74c` INI value buffer; `DAT_00cab2d8` scratch string
buffer (shared by many path builders, not thread-safe).
