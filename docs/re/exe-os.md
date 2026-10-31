# Civ3Conquests.exe: the OS boundary

Scope: the Win32 and third-party API usage of `Civ3Conquests.exe` (Steam build, MSVC6,
base 0x400000). GOG's exe is another build with other addresses; `docs/re/gog.md` has how it
differs and how to map the addresses here to it. The internals of jgl.dll and sound.dll are out of scope. This document only
records which jgl/sound entry points the exe calls.

Conventions
- Addresses are VAs. `FUN_xxxxxxxx` is the Ghidra name in `re/exports/Civ3Conquests.exe.c`.
  "@X" is the address of the call instruction, or of the code being described.
- `jgl+0xNN` is a virtual call through the jgl object pointer `DAT_00ccdb7c`, which
  `get_graphsy_object_ptr` returns. Its vtable is at jgl `0x100655f0`. See Appendix A.
- `INI(key, default)` is a `[Conquests]` value in `.\conquests.ini` (section 4).
- The resolver `FUN_005a5e30` is the central data-file path resolver (section 3.2).

---

## 0. Summary

- **No registry install paths.** The only registry access is one DWORD:
  `HKLM\SOFTWARE\Infogrames Interactive\Civilization III\Min_Install`. It only redirects
  movies and music to a CD. The emulated answer is "key not found".
- **Paths are all relative to the CWD**, which must be `<root>\Conquests`. The fallbacks are
  `..\Civ3PTW\` (on disk this is `civ3PTW`, so lookups must be case-insensitive) and `..\`
  (Civ3 base). Paths in the exe mix case (`Art\`, `art\`, `text\`, `Text\`) and always use
  backslashes.
- **Window creation and the message pump live entirely in jgl.dll.** The exe imports no
  `GetMessage`, `PeekMessage`, `DispatchMessage` or `RegisterClass`. It pumps through jgl
  vtable slots `+0x124..+0x150`, and those slots also run an idle hook that calls
  `SteamAPI_RunCallbacks`. The game is event-driven: it blocks in `WaitMessage` (inside
  jgl) and is woken by input or by timer messages (`WM_USER+1`).
- **Timers:** a period of 50 ms or more uses `SetTimer`, below 50 ms uses `timeSetEvent`.
  Either way the callback only does `PostMessageA(jglHwnd, 0x401, timerObj, 0)`. The
  handler runs on the main thread via jgl's wndproc, which calls exe sink vtbl+0x30
  (`FUN_006548b0`).
- **Threads created by the exe itself:** only one, a Steam voice-chat capture thread
  (multiplayer only, busy loop). The other threads are DirectPlay8 worker threads
  (multiplayer only), the timeSetEvent thread, and threads inside jgl/sound/Bink.
- **Steam:** if `SteamAPI_Init` fails, the exe shows a MessageBox but **continues**. If
  `RestartAppIfNecessary` returns true, it only logs. Steam is needed only for
  multiplayer (lobbies, P2P, voice) and lobby-invite restarts.
- **DPLAYX.dll and MSVFW32.dll are not used.** Their names are orphaned strings in the
  import-name area with no import descriptor. Multiplayer uses **DirectPlay 8** (dpnet,
  via CoCreateInstance) plus GameSpy (WSOCK32) plus Steam.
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
  detection) runs once. Its results are **never read**. There are no MMX/SSE code paths
  in the exe.
- **Start-up checks** are limited to: Steam (non-fatal), the single-instance mutex,
  the sound.dll version (warning only), and missing data files (fatal `LOADNOTFOUND`).
  There is no CD check at start-up, no memory check (GlobalMemoryStatus is not imported),
  no disk-space check and no registry check. The CPU probe is informational. Display
  capability checks happen inside jgl (`jgl+0x58/0x5c/0x60` fail, then WinMain exits).
- **Static constructors use the file system before WinMain runs.** They read
  `text\Labels.txt` (fatal if missing) and `.\CampaignRecord.hof`, and they register Steam
  callbacks. They run before `SteamAPI_Init`.

---

## 1. Startup sequence

### 1.1 CRT entry `entry` @0066b0a9 (MSVC6 `WinMainCRTStartup`)

| step | call site | what |
|---|---|---|
| GetVersion | @0066b0cf | stores OS version in `_osver`/`_winmajor` |
| heap init `FUN_0066cec0` | @0066b102 | HeapCreate (CRT small-block heap, which also uses VirtualAlloc/VirtualFree in `FUN_0066d638`/`FUN_0066d004`) |
| `_mtinit` `FUN_0066c89c` | @0066b114 | TlsAlloc/TlsSetValue, InitializeCriticalSection for CRT locks |
| `_ioinit` `FUN_0066f44c` | @0066b12a | GetStartupInfoA, GetStdHandle, GetFileType, SetHandleCount |
| GetCommandLineA, `__crtGetEnvironmentStringsA` `FUN_0067122b` | @0066b12f, @0066b13a | GetEnvironmentStrings(W), WideCharToMultiByte, FreeEnvironmentStrings(A/W) |
| `_setargv` `FUN_00670fde`, `_setenvp` `FUN_00670f25` | @0066b144, @0066b149 | GetModuleFileNameA(NULL) |
| `_cinit` `FUN_006688ea` | @0066b14e | runs the C init table 0069d3d8..0069d3f0 and the C++ static constructors 0069d000..0069d3d4 (see 1.2). Also `_ms_p5_test_fdiv` `FUN_0066ca71` (GetModuleHandleA("KERNEL32") / GetProcAddress("IsProcessorFeaturePresent")) |
| GetStartupInfoA, `_wincmdln` `FUN_00670ecd`, GetModuleHandleA(NULL) | @0066b15a, @0066b160, @0066b17d | nShowCmd = wShowWindow or SW_SHOWDEFAULT(10) |
| WinMain | @0066b184 | `FUN_005786f0(GetModuleHandleA(0), 0, lpCmdLine, nShow)` |
| exit | @0066b18d `FUN_00668917` | atexit table, then ExitProcess |

The C runtime's part of this is hand-written (`civ3/crt/startup.cpp`,
`mt.cpp`, `fp.cpp`, `cmdline.cpp` and `onexit.cpp`) but for `exit`, which
stays recompiled (`docs/re/crt.md`, "The end"). Details found on the way (Steam, then GOG):

- The entry registers an `_except_handler3` frame (scope table 00690368 /
  00672de0, handler 0066bc44 / 0064d2a4) and links it into fs:[0]; the try
  level becomes 0 after `_mtinit`. Its 0x58 bytes of locals hold the
  STARTUPINFO (ebp-0x5c), lpCmdLine (ebp-0x64) and WinMain's result
  (ebp-0x60). `exit` is not marked noreturn, so the code after the call is
  the filter's (0066b192 / 0064cad9, `_XcptFilter(GetExceptionCode(), ...)`).
- GetVersion is split into `_winminor` (00cf1a18 / 00ccf3b4), `_winmajor`
  (00cf1a14 / 00ccf3b0), `_winver` (00cf1a10 / 00ccf3ac) and `_osver`
  (00cf1a0c / 00ccf3a8).
- `_cinit` calls `_FPinit` (00756c74 / 0073a8fc, which holds `_fpmath`),
  then `_initterm` over `__xi_a..__xi_z` (0069d3d8..0069d3f0 / 006803c8..
  006803e0) and `__xc_a..__xc_z` (0069d000..0069d3d4 / 00680000..006803c4).
  The slots 0069d3e0 and 0069d3ec of section 1.2 are in `__xi`, not
  `__xc`.
- `_fpmath` calls `_cfltcvt_init` (006687de / 00649e86) first, stores the
  FDIV result in `_adjust_fdiv` (00cf1a04 / 00ccf3a0), sets 53-bit
  precision and clears the x87 exceptions (`fnclex`). The empty function in
  `_FPmtinit`/`_FPmtterm` **[names: guess]** (00756c78, 00756c7c) is in
  GOG too: 00649e85,
  in 0073a900 and 0073a904. Nothing calls either pointer.
- `_control87` keeps the x87 word in a local that `push ecx` reserves, so
  the word it passes `_abstract_cw` has ecx's high half, and it writes the
  new x87 word over its own `mask` argument to `fldcw` it; `_controlfp`'s
  `pop ecx` then takes that word.
- `parse_cmdline` keeps its locals in its argument slots: copychar in
  `cmdstart`'s, inquote in `numchars`'s, and argv as it advances in its own.
- `__crtGetEnvironmentStringsA` remembers in 00cf1c24 / 00ccf5cc which
  environment function works (1 GetEnvironmentStringsW, 2
  GetEnvironmentStrings).
- The thread's data block (0x74 bytes, `calloc`ed): `_tid` at 0, `_thandle`
  -1 at 4, `_holdrand` at 0x14, the exception action table (`_XcptActTab`,
  00757660 / 0073d300, 10 entries of 12 bytes) at 0x50, the exception
  pointers at 0x54 and the FPE code at 0x58.
- Game code reads stack memory below esp that earlier calls left there: the
  golden master changed when hand-written `_lock` and `_unlock` did not
  write the original's saved registers and return addresses, through bytes
  at 00a13f70, 00b67ed0, 00b67eec and 00cc88a8 (Steam). Three static
  constructors copy them from an uninitialised byte of their frames into
  the one-byte allocators of MSVC 6's `std::vector`s, which the stack
  audit found (`docs/re/stack.md`).

### 1.2 Static constructors with OS side effects (they run before WinMain)

Found by scanning the `__xc_a` table at 0069d000.

| table slot | init fn | effect |
|---|---|---|
| 0069d3e0 | 0066bdf0 | GetSystemTimeAsFileTime (CRT `__inittime`) |
| 0069d3ec | 0066e6c6 | **SetUnhandledExceptionFilter**(0066e680), the CRT C++ unhandled-exception filter |
| 0069d030 | 00481680 -> `FUN_004816b0` (obj 007e77e0) | **SteamAPI_RegisterCallback** x5: 507 LobbyChatMsg_t, 1202 P2PSessionRequest_t, 101 SteamServersConnected_t, 103 SteamServersDisconnected_t, 333 GameLobbyJoinRequested_t (registration helpers 00488590..004886d0). These run **before SteamAPI_Init**. |
| 0069d034 / 0069d044 | 00488f80 / 0049b710 | more SteamAPI_RegisterCallback (506 LobbyChatUpdate_t) |
| 0069d04c / 0069d050 | 0049f1b0 / 0049f1e0 | CreateEventA (manual-reset events used by the network layer; the ctor `FUN_004a2670` throws `int -1` on failure) |
| 0069d05c | 004a27c0 | TlsAlloc -> `DAT_009d2534` (TLS slot for the "current CThread" object) |
| 0069d0c8 | 004af120 -> `campaign_record_construct` (obj 009dc400) | **file I/O before WinMain**: resolver(`text\Labels.txt`, fatal), reads the `#CAMPAIGN_RECORD` section, and opens `.\CampaignRecord.hof` through the mapped file (`mapped_file_open`), making it where that fails (3.9; hand-written, `civ3/game/hall_of_fame.cpp`) |
| 0069d178 | 005423f0 -> `FUN_0064e130` | GetVersionExA (GL line object: sets a flag if `dwMajorVersion > 4`, which selects the glOrtho Y orientation) |
| 0069d2c4 | 00597e10 | GetCommandLineA (debug "remark group" parser `FUN_00598070`) |
| 0069d388 | 00627470 | GetSystemMetrics (SM_CYHSCROLL=3, UI scrollbar size) |
| many | (0046a840, 004d0990, 004e0140, 00538500, ...) | mmioStringToFOURCCA(tag, MMIO_TOUPPER) to build 4CC constants |

### 1.3 WinMain `FUN_005786f0`

| # | call site | action | notes |
|---|---|---|---|
| 1 | @0057870c | `SteamAPI_RestartAppIfNecessary(0)` | If it returns true, the exe only does OutputDebugStringA("...RestarAppIfNecessary... failed") and **continues**. |
| 2 | @00578726 | `SteamAPI_Init()` | On failure: `DAT_00b651b4=0`, OutputDebugString, `MessageBoxA(0,"Steam must be running to play this game(SteamAPI_Init() failed).","Fatal Error",0)` @0057874a, then **continues** (the message says "Fatal" but nothing exits). On success: `SteamUser()->BLoggedOn()` (vtbl+4) @0057875c sets `DAT_00b651b4` ("Steam available") to 1. |
| 3 | @0057876a | `FUN_0049f380`: InitializeCriticalSection x4 (009d2400/009d2418/009d23e8/009d23d0, the network queues) | |
| 4 | @00578778 | `CreateMutexA(NULL, TRUE, "smciv3PTW21030")`. If GetLastError()==ERROR_ALREADY_EXISTS (0xb7), it calls ReleaseMutex and returns 0 (single instance). | |
| 5 | @005787b9, @005787ca | `_chmod("conquests.biq", _S_IREAD)`, `_chmod("conquests.mb", _S_IREAD)` (`FUN_0066a6a7`: GetFileAttributesA/SetFileAttributesA, sets FILE_ATTRIBUTE_READONLY) | Writes to the install dir. Can be a no-op. |
| 6 | @005787d6 | `FUN_00650770(0, &DAT_00b651b8)`: Intel CPU-info library (cpuid, HT detection with Get/SetProcessAffinityMask). The **result is never used**, and the library is dropped (section 11). | |
| 7 | @005787de..00578b29 | Command-line parse (GetCommandLineA). `+connect_lobby <u64>` -> `DAT_00b64e38/3c` (Steam lobby id, `_atoi64`), `DAT_00b651b6=1`. Otherwise `+host` -> `DAT_00b65150=0x0101`; `+connect <addr>` -> `DAT_00b64e40` and `DAT_00b65150=0x0100`; `+name <s>` -> `DAT_00b64f44`; `+room <s>` -> `DAT_00b65048`; `+type <n>` -> `DAT_00b6514c`. Quotes are stripped. These are GameSpy-Arcade and Steam-invite launch options. | |
| 8 | @00578b2f, @00578b36 | `timeGetTime()` -> `DAT_00a74eac`; `srand(timeGetTime())` (`FUN_00668a0a`) | |
| 9 | @00578b56..00578bdb | INI reads: `Video Mode`, `KeepRes`, `QuickStart`, `NoSound`, `Refresh`, `Yumbo` (==907 sets `DAT_00b651b7`, which nothing reads), `NoForceFeedback`, `NoAIPatrol`(default 1) | Ghidra drops the QuickStart result. It actually goes to `[esp+0x18]` and becomes the 3rd argument of `FUN_004d0d90`. |
| 10 | @00578beb | `FUN_004424b0`: INI `FlavorRelationType`(4), `FlavorRelationPortion`(90), `FlavorTechBasePortion`(30) | |
| 11 | @00578bfe/@00578c0b | INI `Voice Quality` read, then written back (this creates the ini key) | |
| 12 | 00578c13..00578d43 | Resolution: default 1024x768. If `KeepRes`: when `Video Mode`==0, use GetSystemMetrics(SM_CXSCREEN/SM_CYSCREEN) clamped to [1024..8192]x[768..8192]; otherwise map `Video Mode` to 1600x1200 (>=1600), 1280x1024 (>=1280), 1152x864 (>=1152), else 1024x768. | |
| 13 | @00578c5a | `FUN_00644760("jgl.dll", "Sid Meier's Civilization III: Complete", 0x9a87, 0x8b)`: LoadLibraryA("jgl.dll") + GetProcAddress("get_graphsy_object_ptr") (`FUN_00658430`). Then, by flag bit: 0x8000 `jgl+0x04(&sink 00ccf640, title, &primarySurface 00ccf900, 0x8b)` (jgl creates the window); 0x1 debug-log init `FUN_0061e8e0`; 0x2 surface/palette init (`FUN_0060f8f0` -> `jgl+0xc0`, `FUN_0060f670` -> `jgl+0x78`); 0x80 font system (`jgl+0xbc`, `jgl+0xb8`, default font "Times New Roman" 12 via `jgl+0x74`); 0x200 `FUN_0064db30` (reads the `#FILEWIN` section of `jackal.txt` in the CWD; `.txt` is appended by `FUN_0062a010`); 0x800 `GetSystemMetrics(SM_CXCURSOR/SM_CYCURSOR)`; 0x1000 counter. | If this fails, WinMain returns 0 silently. |
| 14 | @00578c8c / @00578d5f / @00578d6c | Video mode: if `KeepRes && Video Mode`: `jgl+0x60(w,h,16,1)`; else if `Refresh`: `jgl+0x5c(w,h,16,0,Refresh)`; else `jgl+0x58(w,h,16)`. Always 16 bpp. | Nonzero means failure, and WinMain exits. |
| 15 | @00578dac | `jgl+0xb4()` == 1 means RGB565, which sets the colour key `DAT_0074ce50` = 0x8000f81f (565 magenta); otherwise 0x80007c1f (555). `jgl+0xb4` is called about 750 times in the exe. | |
| 16 | @00578dde | unless `NoSound`: `FUN_0060b350(jgl+0x20()=HWND, 2)`. This loads `.\sound.dll` (LoadLibraryA, GetProcAddress ordinals 1..11, `FUN_0060b510`) and checks the sound.dll version (expects major 0x0d, otherwise a "Sound Version Warning" box). | |
| 17 | @00578e04 | unless `NoForceFeedback`: `FUN_006264a0(jgl+0x24()=HINSTANCE, HWND)`: `CImmDevice::CreateDevice`. If it succeeds: `CImmProject::OpenFile("ifeel.ifr" or "other.ifr")` and CreateEffect x8. | IFC23.dll is a **static import**. Stub CreateDevice to return NULL. |
| 18 | @00578e14 | `jgl+0x10()` (show/activate the window) | |
| 19 | @00578e24 | `jgl+0x158(&LAB_004a1e40)`: installs the **idle hook** that jgl calls on every pump iteration. The hook is `FUN_004a1b80()` (Steam P2P packet poll) + `SteamAPI_RunCallbacks()` + `FUN_004a1b80()`. | |
| 20 | @00578e44 | `FUN_004065a0` (this=00757de8, rect {0,0,w,h}) | |
| 21 | @00578e5a | **`FUN_004d0d90(w, h, QuickStart)`** (this = the game object 009e5d08). Game init, then the outer loop (1.4). | |
| 22 | after return | `jgl+0x158(0)`; `FUN_006266e0` (FF shutdown); `FUN_0060b410` (sound unload); `FUN_006449f0` (jgl unload: `jgl+0x0c`, FreeLibrary); ReleaseMutex; `FUN_0049f3b0` (DeleteCriticalSection x4); if Steam: `SteamController()->Shutdown()` (vtbl+4), `SteamAPI_Shutdown()` | |

### 1.4 Game init and loops

`FUN_004d0d90` stores w/h, calls `FUN_004d09c0` (init), then `FUN_004ff550(QuickStart)`
(the outer loop), then teardown.

`FUN_004d09c0` @004d09c0:
1. `startup_init` (Steam 0x0055b890, GOG 0x00550760) @004d09c3, with `fonts_init` (Steam
   0x00558290, GOG 0x0054d3e0) at its end, both hand-written (`civ3/game/install.cpp`, #168,
   `native`):
   - `_mkdir("Saves")`, `_mkdir("Saves\\Auto")`, `_mkdir("Scenarios")` (the C runtime's, on
     the platform's `make_directory`); the flag that no game runs (00749260) set.
   - resolver(`text\version.txt`, fatal), section `#LANGUAGE`, its first line's number; then
     INI `Language` with it as the default, which `language_set` (0x0064b6d0 / 0x00628af0)
     keeps (00ce6144 / 00cc3e20).
   - `labels_load` (0x0055b7c0 / 0x005506a0): resolver(`Text\labels.txt`), `#labels`;
     `startup_init` returns true (al) where it fails, else false.
   - The popups' Cancel and OK (labels 223 and 222: the labels' table's 0x37c and 0x378 in
     Steam's, 0x378 and 0x374 in GOG's, which number them apart), in the game's temporary
     string and in upper case through CharUpperA, Cancel only where the language is not 2,
     given to 0x0062cd70 / 0x00610aa0 and 0x0062cce0 / 0x00610a10, which keep copies.
   - `explosion_palette_load` (0x00556770 / 0x0054b9a0): `Art\ExplosionPalette.pcx`.
   - `fonts_init`: resolver(`text\script.txt`), the popups' script file (0x006309f0 /
     0x00613760); the default font (00ce6254) given as the default of three kinds of
     control before it is made (where it is still 0, they refuse it); `_chmod("LSANS.fot",
     0x180)` and `remove("LSANS.fot")` (deletes a stale font resource file, which jgl.dll
     makes again); the font table (00b649e8 / 00b421d0) made from `LSANS.TTF` "Lucida
     Sans", 6 to 42 pixels (`0x0064f050`, `docs/re/jgl.md`), whose failure is the fatal
     `FONT_ERROR`. Then the interface's fonts by size and style (bit 1 bold, 2 italic, 4
     underlined), from the table (0x0064f300 / 0x0062bd60): the default font and 25 slots
     (00b64a04 / 00b421ec): four groups of 16 pixels in each style, three more of 16
     pixels (12 on an 800-pixel screen), four of 12, one of 24 and a bold one of 20, and a
     font of 14 (00cd08dc); the buttons' default fonts; colours by jgl's pixel format
     (`jgl+0xb4`, 1 for RGB565); the text's colours (0x00619a00 / 0x006031b0, from a table
     of 11 pointers at 00748e58 / 0072bec0); and 0x00557ae0 / 0x0054cc30, the rest of the
     controls' defaults, which GOG's tail-jumps to.
2. `FUN_00592e10(0)`: loads all game-setup preferences from the INI (section 4).
3. INI `MapZoom`.
4. **`GetAsyncKeyState(VK_SHIFT)` @004d09fd**: holding Shift at start-up skips sound
   init. Otherwise, unless `NoSound`: `FUN_00541b70` (menu music
   `Sounds\menu\menu1.mp3`, `sounds\Credit Music mix.mp3` through sound.dll; INI volumes).
5. `FUN_004eb2f0`: map view init (INI `ScrollSpeed`; **OpenGL context creation**
   `FUN_0064e220` @004eb377, section 6).
6. Many game-object allocations. No further OS calls.

`FUN_004ff550` (outer loop):
```
if QuickStart==0: FUN_004eae30()            // intro movie, if INI PlayIntro==1 and no +connect/+host
elif QuickStart==0x521: QuickStart=0         // skip the intro only
FUN_0064b4e0(); FUN_0055b9f0(); FUN_0064b600()   // flush paint / flush key+mouse queues
r = FUN_0055a5e0(QuickStart!=0)              // MAIN MENU (modal; returns 0 when a game starts)
while r==0:
    ... set up the game, FUN_00644c50(timer 0xa49064, cb 004f7720, 30 s)   // @004ffac9
    while DAT_00ce60f4==0:                   // "quit game" flag
        do FUN_004fe8c0() while DAT_00a49099 // human player's turn (interactive, modal loops inside)
        FUN_004ff290()                       // AI turns: LoadCursorA(IDC_WAIT), FUN_0064b450 paint-only pumps
        FUN_0064b3d0()                       // drain the whole message queue
    ...
    if !DAT_00a4abe0: break                  // "return to main menu" flag
    r = FUN_0055a5e0(...)
```

The interactive parts are **modal loops** that look like
`while (flag) { FUN_0064b620(); FUN_0064b360(); }`, i.e. flush key messages and then
pump-or-`WaitMessage` (`FUN_0064b360` = `jgl+0x124`). Examples: `FUN_004e0170`,
`FUN_00499010`, `FUN_004e4740`, `FUN_004e8540`, `FUN_0061cc50`. The game sleeps in
`WaitMessage` until input or a timer message arrives.

### 1.5 Message pumping (all inside jgl; the exe only selects a filter)

The exe-side wrappers (0064b360..0064b6a0) set `DAT_00ce613c` (a "pump mask") and loop
`while (jgl+slot()) ;`. Each `jgl+slot` does one PeekMessage(PM_REMOVE) with a filter,
then TranslateMessage/DispatchMessage, and returns nonzero if a message was handled.
While `DAT_00ce613c != 0`, timer dispatch is suppressed (see 5.1).

| exe wrapper | mask | jgl slot | jgl behaviour (from jgl disasm) |
|---|---|---|---|
| `FUN_0064b360` | - | +0x124 | `if (!this->+0x128()) WaitMessage()` (blocking idle) |
| `FUN_0064b390` / loop `FUN_0064b3d0` | 0x3f | +0x128 | call the idle hook (+0x15c, set by +0x158), then PeekMessage(all). 0x402 is special-cased to sink vtbl+0x34. |
| `FUN_0064b410` / `FUN_0064b450` | 0x20 | +0x12c | multi-pass PeekMessage over 0..0xff (PM_NOREMOVE scan, then remove; used during AI turns). Details belong to the jgl doc. |
| `FUN_0064b4a0` / `FUN_0064b4e0` | 0x01 | +0x130 | PeekMessage(WM_PAINT only) |
| `FUN_0064b520` / `FUN_0064b550` | 0x02 | +0x134 | PeekMessage(WM_KEYFIRST..0x108) |
| `FUN_0064b590` / `FUN_0064b5c0` | 0x08 | +0x13c | PeekMessage(WM_MOUSEFIRST..0x20a) |
| `FUN_0064b620` | - | +0x148 | discard pending keyboard messages |
| `FUN_0064b660` | - | +0x14c | discard pending mouse messages (+ `FUN_00621050`) |
| `FUN_0064b6a0` | - | +0x150 | discard pending 0x401 (timer) messages |

The pump wrappers also call `FUN_006584b0` and `FUN_006549a0` (the latter is a no-op
because `DAT_00ceef18` is never assigned).

jgl calls back into the exe through the sink object `DAT_00ccf640` (vtable 0068e4d0).
Slots seen: +0x0c `FUN_00654390` (key event: adds Shift/Ctrl/Alt state via
`GetKeyState(0x10/0x11/0x12)`), +0x2c `FUN_00654860` (activate/deactivate: releases or
re-applies ClipCursor), +0x30 `FUN_006548b0` (**timer message 0x401**), +0x34
`FUN_00654970` (message 0x402, a dead legacy network layer).

`PostMessageA` is also used to **re-inject a key** after a popup closes:
`PostMessageA(hwnd, WM_KEYDOWN, vk, 0)` @00423214, @004a3ca9, @00506be0, @00550ab6,
@0056396b, @005896a6, @005b1b32, @005dfa67.

### 1.6 Frame pacing and time sources

- No fixed frame loop exists. Redraws are driven by input, by timers (5.1), and by
  explicit `jgl` blits.
- `timeGetTime` (113 functions): animation timing and UI delays. `FUN_0060f970` is the
  jackal wrapper around it.
- `QueryPerformanceCounter`/`QueryPerformanceFrequency`: `FUN_004e6120` and the 66 ms
  timer callback `LAB_004e6fa0` toggle the active-unit blink every >= 0.5 s (float
  constant at 00682414). `FUN_004f7be0`/`FUN_004f7990`/`FUN_004f9020` do smooth map
  scrolling. `FUN_005c96e0` is an animation.
- `GetTickCount` (26 functions): network timeouts (004a08a0, 004a0d00, ...), GameSpy
  (0065xxxx), save GUID seeds (0059f1d0/0059f710).
- `Sleep`:

| call site | purpose |
|---|---|
| @00625bbf `FUN_00625b60` | Sleep(remaining delay) in jackal UI animation |
| @00629228 `FUN_00628fe0` | frame limiter for a jackal scrolling/animation control (`1000/fps - elapsed`) |
| @004ac44f, @004ac7cc | Sleep(250) in combat animation (`FUN_004ac060`) |
| @0049f521 | Sleep(100) during multiplayer shutdown |
| @00650c19, @00650cbc | Sleep(0) after SetProcessAffinityMask (HT detection) |
| @00654d6a | Sleep(0) in dead network-layer teardown |
| @0065cc95 | GameSpy `msleep` (dropped, #87) |

- `GetLocalTime`: date-based easter eggs only. `FUN_005a63a0`/`FUN_005a6810` swap unit
  art on Jan 8 ("The King"), Mar 17 (Leprechaun), Oct 31 (Zombie) and Dec 25 (Santa).
  `FUN_0042c4d0` shows the "TIMESLEEP" advisor message between 23:00 and 06:59.

### 1.7 Threads (see 5.2 for details)

| thread | created by | runs | when |
|---|---|---|---|
| main | OS | everything: UI, game logic, file I/O, rendering via jgl | always |
| voice capture | `FUN_004a2830` CreateThread @004a28c1 (start `004a2db0`, run method `FUN_004a3330`) | SteamUser GetAvailableVoice/GetVoice, then sends packets | multiplayer, Steam logged on (`FUN_004a1f20`) |
| WINMM timer thread | `timeSetEvent` | `FUN_00645000`, which only does PostMessage | any timer with period < 50 ms |
| DirectPlay8 workers | dpnet.dll | message handler `LAB_004a1620` (takes the CS 009d2400 etc.) | multiplayer only |
| XAudio2 | xaudio2_7 | voice playback | multiplayer voice |
| jgl / sound.dll / Bink internal | other DLLs | | |

---

## 2. Registry

Both releases read one value of their own for the game, in `min_install` (Steam
0x005577b0, GOG 0x0054c8c0):

```
RegOpenKeyExA(HKEY_LOCAL_MACHINE, "SOFTWARE\\Infogrames Interactive\\Civilization III",
              0, KEY_READ (0x20019), &hk)                          @005577ff
RegQueryValueExA(hk, "Min_Install", 0, 0, &dw, &cb=4)              @00557821
RegCloseKey(hk)
return (status==0 && dw!=0)
```

Callers: `FUN_004eafc0` (victory / space-race movie) and `FUN_00540670` (in-game era music).
When it returns true, the CD scan (Steam 0x00557850, GOG 0x0054c950) scans drives A..Z with
`GetDriveTypeA` (it looks for `DRIVE_CDROM`(5) and `_access("X:\\Civ3Cqst.ico")`) and
prefixes the movie/music path with the CD root. If no CD is found, the movie or music is
silently skipped.

**What the platform answers:** the remaster is never a minimal install, so the
hand-written `min_install` (`civ3/game/install.cpp`, #167, `native`) returns false without
the registry. The CD scan stays recompiled, and with overrides it is marked unreachable
(`tools/recomp/data/areas.toml`, `cd_scan`), as the dropped libraries' code nothing reaches
is: only the original's `min_install` could reach it. For the build without overrides the
HLE answers as a Steam or GOG install leaves the registry: the key has no `Min_Install`
(RegQueryValueExA returns `ERROR_FILE_NOT_FOUND`), so the original's returns false too, and
everything loads from local paths. `GetDriveTypeA` answers `C:` as fixed and every other
drive as absent.

There is **no** InstallPath, CDPath, PTW-path or other registry lookup in Steam's exe. The
Civ3 and PTW locations are hard-coded relative paths (section 3.1); GOG's exe reads them
from the registry, which the hand-written folders answer from the platform instead
(`docs/re/gog.md`, 3.1). (jgl.dll and sound.dll may have their own registry use. That is
not covered here.)

---

## 3. Files and paths

### 3.1 Base directories

- **CWD must be the Conquests directory.** The exe never calls SetCurrentDirectoryA at
  start-up. It relies on Steam launching it with CWD = exe dir. SetCurrentDirectoryA is
  used only by the jackal in-game file browser (3.5), which restores the CWD afterwards;
  the hand-written browser keeps its folder to itself (`docs/re/interface.md`, "The file
  browser"), so nothing changes it now.
- The base paths are fields of the **scenario object** 009e5d08 / 009c3508
  (`docs/re/bic.md`), and the resolver and its helpers are its methods. They are
  hand-written on the platform (`civ3/game/paths.cpp`, #156), all `native`; the fields
  stay where recompiled code reads them (`civ3/include/civ3/game/scenario.h`):

  | Steam | GOG | Name | What |
  |---|---|---|---|
  | 0x00557920 | 0x0054ca10 | `civ3_folder(buffer, size)` | cdecl: Steam's copies `".."` (0074926c), GOG's reads `HKLM\SOFTWARE\Infogrames Interactive\Civilization III\Install_Path` into `size` bytes; true, or false where GOG's read fails |
  | 0x00557950 | 0x0054ca70 | `ptw_folder(buffer, size)` | the same for Play the World: `"..\Civ3PTW"` (00749270), or `HKLM\SOFTWARE\Infogrames\Civ3PTW\Install_Path` |
  | 0x005a56e0 | 0x00597e20 | `scenario_civ3_folder()` | `+0x333`, set by `civ3_folder` when empty (`INSTALLATION_ERROR_CIV3`, fatal, where it fails), then given a `\` at its end |
  | 0x005a5750 | 0x00597e90 | `scenario_ptw_folder()` | `+0x437`, the same with `ptw_folder` |
  | 0x005a57c0 | 0x00597f00 | `scenario_set_folder(biq)` | `+0x128` from a BIQ's path (below) |
  | 0x005a58b0 | 0x00597fe0 | `scenario_find_folder(biq)` | finds the scenario folder of a copy of a BIQ (below) |
  | 0x005a5e30 | 0x00598580 | `scenario_resolve(name, fatal)` | the resolver (3.2) |

  - `+0x128` the scenario folder (`path`), `+0x22c` its file (`file`), `+0x330`
    `path_changed`. `scenario_set_folder(biq)` copies at most 0x103 bytes of the path
    (`lstrcpynA`) and, unless it ends in `\`, cuts it at its last `.` and adds a `\`
    where it is shorter than 0x103 bytes (for example `Conquests\1 Mesopotamia\`).
    It compares that with the folder (`_strnicmp`, 0x104) and sets `path_changed` if
    they differ, and only then copies it to `+0x128` and the path to `+0x22c`. The real
    art folder comes from the BIQ's ';'-separated search-folder list (the GAME section's
    `search_folders`, 009e6984), resolved relative to the parent of +0x128 (so
    `Conquests\` + `Mesopotamia`; see 3.2 step 1).
  - `scenario_find_folder(biq)` sets the folder from where the scenario of a file is,
    found by the file's contents: it takes the Adler-32 (0x005a8fe0 / 0x0059b4a0) of the
    file, read 0x1000 bytes at a time with `fopen(.., "rb")` and `fread`, then looks for
    a file of the same name with the same sum at the path itself, `Scenarios\<name>`,
    `<PTW root>Scenarios\<name>` and `<Civ3 root>Scenarios\<name>`, testing each with
    `_access` first, and calls `scenario_set_folder` with the first, or with `""`. A file
    that cannot be opened and an empty one both sum to 1. The scenario loader
    0x005a8b60 / 0x0059b030 calls it instead of `scenario_set_folder` when its last
    argument is set and `+0x332` is not; the golden master's sessions never do.
  - `+0x333` Civ3 root, `+0x437` PTW root, each 0x104 bytes. Steam's are relative
    (`..\`, `..\Civ3PTW\`); GOG's are what its installer leaves in the registry, absolute
    (`docs/re/gog.md`, 3.1), and its exe shows `INSTALLATION_ERROR_CIV3` without them. The
    hand-written GOG folders take the platform's install root (`platform::vfs::kInstallRoot`,
    `C:\Civ3`, and `C:\Civ3\civ3PTW`), which is what the HLE answers the registry with,
    and fail only where the value does not fit in `size`, as RegQueryValueExA does; the
    size's slot, where the registry read leaves the value's size, no caller reads
    (`dead_args`).
  - `+0x743` is the resolver's static result buffer (`found`, 260 bytes). The byte
    before it, the last of `+0x63f` (`load_path`), is what the resolver tests for a `\`
    after an empty search folder (3.2).
  - 00749260 is not a string: it is a dword "no game running" flag, which the 66 ms
    blink timer checks.
- **Steam "Civ3 Complete" layout:** CWD `<root>/Conquests`, PTW = `<root>/civ3PTW`,
  Civ3 = `<root>`. The on-disk directory is `civ3PTW` but the exe asks for `..\Civ3PTW`,
  so path lookup must be case-insensitive per component.

### 3.2 The resolver `scenario_resolve(name, fatal)`, about 607 call sites

`scenario_resolve` (Steam 0x005a5e30, GOG 0x00598580, thiscall on the scenario, `ret 8`)
returns `+0x743`, holding the first candidate that `_access(path, 4)` finds (the C
runtime's, on the platform's attributes), in this order:
1. If a scenario is loaded (`+0x128` non-empty): for each `;`-separated entry of the
   search-folder list (009e6984; an empty entry between two `;` or before the first
   counts, one after the last does not): the parent of `+0x128` (cut after its last `\`
   but one; nothing where it does not end in `\` or has no other), the entry, a `\` where
   that does not end in one, and `name`. Where parent and entry are both empty, the byte
   tested for the `\` is the one before the buffer (`+0x742`).
2. `<+0x128>`, a `\` where it has none at its end, and `name` (the scenario folder).
3. The resolver clears the GAME section's `search_path` (009e8574, 0x1450 bytes) and,
   where the GAME flag `unknown_b0` (009e6980) is 1, a fantasy scenario, sets it to
   `Fantasy`: then `Fantasy\<name>`.
4. `<name>` (CWD, i.e. Conquests).
5. `scenario_ptw_folder()` + `name` (`..\Civ3PTW\<name>`).
6. `scenario_civ3_folder()` + `name` (`..\<name>`).
7. Otherwise `name` itself, and with `fatal` the error popup `LOADNOTFOUND`
   (`FUN_005dcab0`, fatal) with the name as its first text parameter (0x0063e390).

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
`FUN_006521a0`, the search path (`docs/re/engine.md`, "Text files, search paths and
mapped files"). If the name has a drive letter it is used as is. Otherwise it tries
`<DAT_00cee930><name>`, `<DAT_00ceeb30><name>` (empty, so CWD) and `<DAT_00cee830><name>`
via `FindFirstFileA` (existence test). `FUN_00652130` sets `DAT_00cee930`.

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
8. Main menu: `conquests.biq` (the scenario's load sequence, 0x005a8660, exploded into
   `save0.tmp` and read by the loader, 0x005a1ab0, with CRT `fopen/fread/fseek`;
   `docs/re/bic.md`, "Loading and writing"), `conquests.mb` (the sum of its data),
   `text\Civilopedia.txt`, `text\PediaIcons.txt`, many `Art\*.pcx`, `Art\Animations\*\*.ini`.

### 3.4 Writes

| file | where | API |
|---|---|---|
| `.\conquests.ini` | many | WritePrivateProfileStringA |
| `Saves\`, `Saves\Auto\`, `Scenarios\` | `startup_init` (1.4) | `_mkdir`, on the platform's `make_directory` |
| `Saves\*.SAV`, `saves\auto\Conquests *.SAV` | save code (the mapped file), the autosave `FUN_005a13f0` | autosave rotation by INI `Max Autosaves` (5): the autosave of the turn that many turns back removed by its name with `remove()`/DeleteFileA (`docs/re/saves.md`, "Autosaves") |
| `bic__in_.tmp`, `bic__out.tmp` | `FUN_005a7f40`/`FUN_005a80e0` | CreateFileA + SetEndOfFile + CreateFileMappingA/MapViewOfFile. Scenario (BIC) data is round-tripped through these temp files (embedding the scenario in a save). Left behind by a load and a save; deleted by the scenario's constructor (`FUN_005a1760`, inlined) and its destructors (`FUN_005a7d30`). Hand-written on the platform's files (`civ3/game/biq/saved_scenario.cpp`, `docs/re/bic.md`, "Loading and writing"). |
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

  | Function | Steam | GOG | Convention | What |
  |---|---|---|---|---|
  | `scenario_lists_fill` | 0x005aba10 | 0x0059dd50 | thiscall | the screen's three lists made from the folders (its 10 FindFirstFileA calls) |
  | `conquests_scenario_find(name)` | 0x005ac570 | 0x0059e840 | thiscall, `ret 4`, `al` | the first of Conquests!' BIQ files whose name has `name` in it (one call) |
  | `scenario_screen_list` | 0x005aaee0 | 0x0059d220 | thiscall | the list box set up and given the lists' files, Latest Scenario selected |
  | `scenario_screen_choose(id)` | 0x005ad490 | 0x0059f6a0 | thiscall, `ret 4` | the list box's choice of a file: its path, and the scenario loaded for its description |

  The two releases' code is the same, but for GOG's compiler inlining the copies of
  `"*."` as a three-byte move.

  **The screen** (constructor 0x005aa950 / 0x0059cc90, on the stack of whoever opens
  it) is what the scenario loader (0x005a8b60, `docs/re/bic.md`) runs when its path
  is null or empty (0x005ac9a0 / 0x0059ec50: the screen's texts
  0x005ac8c0, its art 0x005ab770, the fill, the list box's set-up, then the screen
  until it closes), with the loader's second argument as the screen's folders' flag
  (+0x2908): Conquests! passes 0, Civ-Content's Load Scenario another; the loader then saves the chosen file's path (+0x854) as
  `Latest Scenario` (`prefs_write_string`) and loads it. Its files are three static
  name lists (0x00cb0b28, 0x00cb0b60, 0x00cb0b90 / 0x00c8e2fc, 0x00c8e330,
  0x00c8e360): a list template's instance, 0x30 bytes with a cursor, whose add
  (0x00401210 / 0x00401130) makes a node of an id and an item that the list's vtable
  (0x0068327c / 0x00666224) fills with a copy of the list's name and its tag; the
  screen's destructor (0x005aaa10 / 0x0059cd50) empties them.

  - **The fill** builds each pattern in the game's temporary string: a root, the
    folder (`Conquests\` for a flag of 0, 0x005a1750 / 0x00593f30's, else
    `Scenarios\`, 0x005a1740 / 0x00593f20's), `*.` and an extension (the pointers
    0x0074b5c8 / 0x0072e57c to "BIC", "BIX", "BIQ"). With a flag of 0 it lists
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
    (`docs/re/bic.md`). Then the lists are sorted by name (0x0063d500 / 0x0061b990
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
    `Art\Scenario Mgmt\SCENARIO_POP_UP.pcx`, 0x005ab770's, at +0x574), its bounds
    (0x49, 0x73, 400 by 540), its rows' draw (0x005ad870 / 0x0059fa80, which picks the
    BIQ, BIX or BIC icon of `Art\file.pcx` by the list a row's id is in), a row
    height of 1.5 times the wider of the BIC and BIX icons (24), its font (0x00557980
    / 0x0054cad0, size 0x12) and colours by jgl's pixel format (`jgl+0xb4`, 1 for
    RGB565). It adds the files list by list, in their order, each with its id, then
    compares `Latest Scenario` (at most 0x103 bytes, lstrcpynA's) without case
    (`_stricmp`) with each file's path as the choice makes it, list by list, until
    one matches (the cursors of all three back at their first); the list box selects
    that file, else the file of id 0 where it has rows. A Latest Scenario is the
    release's: Steam's roots are relative (`..\Scenarios\Earth (Standard).bic`), GOG's
    absolute (`C:\Civ3\Scenarios\Earth (Standard).bic`, the HLE's install root), so one
    written by the other release matches nothing.
  - **The choice** (the list box's callback, the screen's vtable slot 0x104,
    0x0068bc80 / 0x0066ebb4) looks for the id in the three lists, its cursor
    left on it, and makes the screen's path (+0x854) of the root of its tag
    (Civilization III's for "BIC ", Play the World's for "BICX", none for "BICQ"), the
    folder and the name, or an empty one for an id none has. It then clears the
    scenario and loads that file (0x005a8fc0 / 0x0059b480: 0x005a1910 and the load
    sequence, `docs/re/bic.md`) with a request mask of five -1 dwords, for its
    description; where that succeeds (0), it sets +0x1484, redraws the screen (its
    vtable's 0x124 and 0x128) and shows the description (0x005aca70 / 0x0059ed20).
  - **The search** (`conquests_scenario_find`) has a static name list of its own
    (0x00cb0af0 / 0x00c8e2c8, made at its first call, the flag's bit 0 at 0x00cb0b20
    / 0x00c8e2f8, and destroyed at exit by 0x005ac8a0 / 0x0059eb50). It clears the
    screen's path, lists `Conquests\*.BIQ` (the folder by the screen's flag) into
    the list (ids from 0) and takes the first file whose name has `name` in it
    (`strstr`): its path, the folder and the name, into the temporary string and then
    the screen's path (strcpy's), and true; else the list is emptied (each item's
    name freed by the list's vtable's slot 4, the item and its node deleted through
    their virtual bases) and false. A list that found its file keeps it, and the next
    search appends to it, so that it finds an earlier listing's file first, even one
    removed since. The Campaigns screen's draw [guess] (0x004b1140 / 0x004aa390)
    asks 0x004b1880 / 0x004aaa70 for the first campaign not won yet (its weighed
    score below 1): a screen of flag 0 on its stack, and the search for the
    campaign's name, whose path the Campaigns screen keeps for its Next button (+0x1aa8),
    which the main menu then loads (0x0055b5af).

- Load/Save game: `FUN_005a0490` (load) builds `saves\*.` + ext. If INI
  `WindowsFileBox`(0) is nonzero, it uses comdlg32 (3.6). Otherwise it uses the
  **jackal file browser** (`file_browser_save`, `file_browser_load`, `file_browser_list`,
  `file_browser_accept`, `file_browser_clicked`; `docs/re/interface.md`, "The file
  browser"). The original does GetCurrentDirectoryA, SetCurrentDirectoryA(dir or `..`),
  lists `FindFirstFileA(".\*")`/FindNextFileA while skipping `.` and `..`, and restores
  the CWD on exit; the hand-written one keeps its folder in the object and searches
  paths in it.
- The removal of the autosaves at a new game's start `FUN_005a1250`: CRT
  `_findfirst("saves\\auto\\*.*")` (`FUN_0066a7af`, FindFirstFileA +
  FileTimeToLocalFileTime/FileTimeToSystemTime) and `_findnext`, every file
  found removed (`docs/re/saves.md`, "Autosaves"). The rotation lists
  nothing.
- `campaign_record_create` (`FUN_004afd50`, 3.9): `Conquests\*.BIQ`, from the folder
  of Conquests!' scenarios; `FUN_00475e20` (multiplayer, with CoCreateGuid).
- Existence tests via FindFirstFileA in `FUN_006521a0`.

### 3.6 Common dialogs (comdlg32)

The engine's Windows file box: `file_dialog_save` (Steam 0x00651c60, GOG 0x0062e250,
`GetSaveFileNameA` @00651d6f, called @0059fdc7 from the save dialog `FUN_0059f9d0`) and
`file_dialog_open` (Steam 0x00651db0, GOG 0x0062e360, `GetOpenFileNameA` @00651ebf, called
@005a077a from the load dialog `FUN_005a0490`), thiscall, `ret 8`, the second argument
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
| `FUN_0064de20(name, seq)` read | CreateFileA(GENERIC_READ, FILE_SHARE_READ, OPEN_EXISTING, NORMAL\|SEQUENTIAL_SCAN or RANDOM_ACCESS) -> CreateFileMappingA(PAGE_READONLY) -> MapViewOfFile(FILE_MAP_READ) + GetFileSize | CampaignRecord.hof (004af6e0, 004b0290, 004b04d0, 004b0ba0, 3.9), save/scenario readers 0059f710, 00610360, 00615a70, 00617220 (jackal PCX/FLC readers) |
| `FUN_0064df40(name, size, seq)` write | CreateFileA(RW, 0, CREATE_ALWAYS) -> SetFilePointer(size)+SetEndOfFile -> PAGE_READWRITE -> FILE_MAP_ALL_ACCESS -> memset 0 | CampaignRecord.hof (004afd50, 004b04d0, 3.9), saves |
| `FUN_0064e0b0` | UnmapViewOfFile/CloseHandle | |
| `FUN_005a7f40` / `FUN_005a80e0` | as above, on `bic__in_.tmp`/`bic__out.tmp`, mapped themselves (hand-written on the platform's views, `civ3/game/biq/saved_scenario.cpp`) | scenario round-trip |

Mappings are read-only or write-all, never shared between processes, so they can be
emulated as read-whole-file into a buffer plus write-back on unmap.

### 3.8 CRT file layer

The statically linked MSVC6 CRT (`fopen`=`FUN_006698bf`/`FUN_0066988e`, `_sopen`
@00672fe0, `_read_lk` @0066fdb8, `_write_lk` @0066f778, `_lseek_lk` @0066f3d9, `_commit`
@00670bd8, `_chsize_lk` @0067414d, `_access` @0066a565, `_chmod` @0066a6a7, `_mkdir`
@0066a6e6, `remove` @006698d2, `rename` @0066b07b, `_findfirst` @0066a7af,
`_findnext` @0066a87c) uses CreateFileA, ReadFile, WriteFile, SetFilePointer,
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

| Function | Steam | GOG | Convention | What |
|---|---|---|---|---|
| `campaign_record_construct` | 0x004af6e0 | 0x004a89d0 | thiscall, returns this | the record's constructor (the static object 0x009dc400 / 0x009b9c08, before WinMain) |
| `campaign_record_create` | 0x004afd50 | 0x004a9050 | thiscall, `al` | the file made from the folder of Conquests!' scenarios |
| `campaign_record_reload` | 0x004b0290 | 0x004a9560 | thiscall, `al` 1 | the entries cleared and the file read again (or made) |
| `campaign_record_add` | 0x004b04d0 | 0x004a97a0 | thiscall, `ret 0x1c`, `al` | a campaign's win |
| `campaign_screen_init` | 0x004b0ba0 | 0x004a9df0 | thiscall, `ret 4`, `al` 1 | the Campaigns screen's set-up (0x009dc438 / 0x009b9c40) |
| `high_scores_write` | 0x0054ae20 | 0x00540710 | thiscall, `ret 8` | a line appended to HighScores.cv3 |
| `high_scores_read` | 0x0054af40 | 0x00540820 | thiscall | the Hall of Fame's list read from it |

The GOG partners of the record's create and its win, which `recomp.match` paired at a low
similarity, were checked by hand: the same calls in the same order, the record's
vtable and fields, the same strings and the same entries' copy, with GOG's compiler
inlining the string copies as byte loops and `"*."` as a three-byte move.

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
8302) and zeros after them. The record's virtual methods (vtable 0x00685ecc /
0x00668dac: write at 8, read at 0xc, size at 0x10) and its vector's stay recompiled.

- **The constructor** makes the vector ten cleared entries, reads the labels of
  Labels.txt's `#CAMPAIGN_RECORD` into 19 strings of 0x104 bytes (0x009ddfe4 /
  0x009bb7f0; lstrcpynA's, once: the flag after them), the screen's texts and from
  the tenth the campaigns' names ("1 Mesopotamia" to "9 WWII in the Pacific"), sets
  `count` to 0 and opens the file only to see whether it maps: it does not read it.
  Where it does not (no file, or an empty one, which Windows maps no view of), create
  makes it.
- **Create** lists `Conquests\*.BIQ` (the folder of 0x005a1750 / 0x00593f30, "*." and
  the extension of the pointer 0x006a3040 / 0x00686048, in the game's temporary string)
  with FindFirstFileA. For each file whose name no entry in use has (compared whole,
  with its extension, which the entries' names never have, so every file passes),
  an entry is made, named the file without its folder and its last extension; where the
  name starts with one of the nine campaigns' names (an empty one starts every name),
  it is added at `count` (the vector grown to `count + 10` where it has no room), with
  `campaign` 1 and score -1, and the whole file written again. The result is whether it
  added any. The installs' CampaignRecord.hof is what create makes of the installs'
  Conquests folder (byte for byte with Steam's, whose folder has all nine; GOG's lacks
  "2 Rise of Rome").
- **Reload** erases the entries, makes ten cleared ones, sets `count` to 0 and reads
  the file through the record's read, or makes it.
- **A win** (`campaign_record_add(campaign, name, civilization, score, difficulty,
  victory, race)`): an entry of the win, the difficulty's name and the civilization's
  noun (its vtable's 0x18); the record cleared (its vector reset to ten) and read
  again, or made; then the first entry in use of the name, if any, takes the win where
  its own score weighed by its own difficulty is not above the win's, weighed the same
  way (0x004af150 / 0x004a8480, inlined for the win's): twice the score for the 8th
  difficulty, then 1.8, 1.6, 1.4, 1.2, as it is and 0.8 times it down to the 2nd, 0.6
  times it for the 1st and any other, as floats in the x87, truncated. It takes the
  score, the civilization, the race, the victory's kind and the difficulty, and the
  names, where the scenario's are empty asked again (the difficulty's by the entry of
  the win's own, which its clear left 0); the whole file is written again. The result
  is whether it took it; the caller then shows the Campaigns screen, and before it
  0x004eafc0 where every entry in use has a weighed score above 0 (0x004b03f0 /
  0x004a96c0, which reloads the record first).
- **The Campaigns screen** (0x004b0f50 / 0x004aa190 runs it) resets the vector, reads
  the file (or makes it), and sets up the background (`art\Advisors\CampRecBG.pcx`), the
  Exit button and, where its argument is non-zero, the Hall of Fame and Next buttons
  (`art\interface\campRec.pcx`). The end of a game shows it with 0; the main menu's
  choice 6 (0x0055b575) with 1.

**The end of a game** (`game_end`, 0x004f9fb0 / 0x004f0e60; its sequence is in
`docs/re/players.md`, "The end of the game") writes a high score where the game's
rules are the default rules (0x005438b0(2) false: not a scenario of rules of its own),
with the game's end's kind (Game+0x48, 6 for retiring) and whether the screen player
won (Game+0x4c, a player's index [likely: the winner's], is the screen player and the kind is
not 6). It adds a
campaign's win where the screen player won and the scenario's GAME `unknown_1b94`
(`docs/re/bic.md`; 1 in conquests 1 and 3, read at 0x009e8464) is not 0: the
scenario's file name without its folder and extension, the player's race (twice), its
score (its victory points under Game::flags 0x26000, else its float score truncated),
its difficulty and the kind.

**The high scores** are a text file: `high_scores_write(kind, won)` opens it to append
(fopen "a", without checking the stream) and writes
`"%s %d %d %d %d %d\n"` of the screen player's leader's name (0x00566180 / 0x0055a270:
the custom name, or the civilization's leader's), each space a `_`, its race, score
(as above), difficulty, the kind and `won`. The Hall of Fame (0x00549d60 / 0x0053f730,
on the object 0x00b4ee78 / 0x00b2c678) reads it with `high_scores_read`: it empties its
two lists (+0x252c and +0x2538, a field, the first node and a cursor; each node deleted
through its vtable), opens the file to read and, until its stream's end-of-file flag,
fscanf's the same format into its frame's locals, makes each `_` a space and inserts a
node of 0x11c bytes in the first list by score (0x0054b2a0 / 0x00540b70). It never
closes the file. A line that fscanf cannot read (an empty file's first) leaves the
locals as the stack had them, which the node then takes; no session reads an empty
file.

---

## 4. INI / configuration

- **File** `.\conquests.ini` (0074a124, pointed to by `PTR_s___conquests_ini_0074a110`).
  **Section** `[Conquests]` (0074a118). Nothing else is read with the profile API.
  `Civ3.opt` in the install dir is **not referenced** by the exe.
- The functions, hand-written on the platform's INI files (`civ3/game/prefs.cpp`,
  `platform/ini.h`, #155), all cdecl:

  | Steam | GOG | Name | What |
  |---|---|---|---|
  | 0x00592d50 | 0x00585b00 | `prefs_read_int(key, default, flag)` | `_itoa(default)` into `temp_str`, then GetPrivateProfileStringA(..., the buffer `prefs_value` points to, 0x100) or with `flag` a copy of the default; returns `atoi` of the global text reader's line |
  | 0x00592c60 | 0x00585a30 | `prefs_read_string(key, default, flag)` | the key's text where `Prefs Format` (default "0") is 2 and `flag` is 0, else the default, into the same buffer; returns the reader's line |
  | 0x00594410 | 0x00586fd0 | `prefs_write_int(key, value, bits)` | `_itoa(value)`, or with `bits` its 32 bits as "1"/"0" from the highest, into `temp_str`, then WritePrivateProfileStringA; returns its result |
  | 0x005943f0 | 0x00586fb0 | `prefs_write_string(key, value)` | WritePrivateProfileStringA |
  | 0x0047e760 | 0x0047b3e0 | `prefs_read_and_write_int(key, default)` | read, then write back what it read |

  The buffer pointer `prefs_value` (Steam 0x00cd0034, GOG 0x00cad74c) follows the global
  text reader, and in the game points to the reader's line, whose `next` the readers
  reset to it: what callers read after a read is that line. The readers parse the line
  with the C runtime's `atoi` (white space, a sign, digits, wrapping at 32 bits:
  "12abc" is 12, "4294967296" is 0), which the hand-written ones do the same way on the
  line in guest memory, so a key's text gives what it gave; the default goes through
  `_itoa` and back, which gives it unchanged. A value is cut to 0xff bytes and a default
  loses the spaces at its end, as GetPrivateProfileStringA's are. The remaster answers
  `KeepRes`, `Video Mode` and `Refresh` itself (`ForceKeepRes`, `hle/src/config.cpp`,
  through `platform::ini::answer`), whatever the file holds.
- The new-game setup's keys (the setup is Steam 0x00a75368, GOG 0x00a52b70, right after the
  game object: `NewGame` in `civ3/include/civ3/game/game.h`), hand-written on the functions
  above (`civ3/game/prefs.cpp`, #164), both cdecl:

  | Steam | GOG | Name | What |
  |---|---|---|---|
  | 0x00592e10 | 0x00585bc0 | `prefs_read_setup(reset)` | every key below in order, each its default with `reset`; then the game's `preferences` \|= the setup's. Called at 0x004d09d4, 0x00473b1a, 0x0048b5b7 and the main menu's 0x0055a65b and 0x0055a77c |
  | 0x005944e0 | 0x00587090 | `prefs_write_setup()` | the setup's `preferences` = the game's, "Prefs Format" 2, then every key below in order. Ten call sites |

  Both go through the keys in the same order, which `prefs.cpp` has as one table (split where the format goes), but for
  "Prefs Format": the reader reads it after the first three (always from the file, whatever
  `reset`, default 2) and a value of 1 makes `top_menu` one more; the writer writes it first.
  A number is read with `prefs_read_int`, a text or a dword of bits with `prefs_read_string`
  (so from the file only where "Prefs Format" is 2), and the value is then the global text
  reader's field of the line (up to a comma, trimmed: `text_read_field`, Steam 0x00629d90,
  GOG 0x0060e6f0): a number by `text_read_number` (0x00629dd0 / 0x0060e710: after "0x",
  "0b" or "0d" in hex, bits or decimal, otherwise `atoi`), bits by `text_read_bits`
  (0x00629df0 / 0x0060e720: "0" and "1" from the highest, up to another byte), a text
  `strncpy`'d. A dword of bits' default is its 32 bits as "1" and "0" in `temp_str`; a
  number written goes in decimal, bits as 32 "1"/"0", a text as it is. The originals inline
  many of the reads and writes (in the reader the numbers up to the turn limit, the volumes
  and CustomLeaderName's, in the writer the numbers up to "holding vp locations"), which do
  what the functions do; the code is the same in both releases.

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
  setup's dwords at 0x0c0 and 0x198 are not keys. At a new game, 0x005590c0 / 0x0054e140
  copies `rules` to the game's `flags`, `difficulty`, the victory point limit (to 0x268),
  the turn limit (between 1 and 1000, to `turn_limit`) and the eleven victory conditions
  from `cities_to_eliminate` on (to 0x340).

| key | default | read @ | write @ | controls |
|---|---|---|---|---|
| Video Mode | 0 | 578b56 | | target width with KeepRes (1024/1152/1280/1600) |
| KeepRes | 0 | 578b66 | | 0: 1024x768 mode switch; 1: desktop res or Video Mode (1.3 #12, #14) |
| QuickStart | 0 | 578b76 | | !=0 skips the intro and sets a main-menu "quick start" flag; 0x521 skips the intro only |
| NoSound | 0 | 578b88, 4d0a0f, 55ae57 | | skip sound.dll and music |
| Refresh | 0 | 578b9a | | refresh rate passed to `jgl+0x5c` |
| Yumbo | 0 | 578bad | | ==907 sets an unused flag |
| NoForceFeedback | 0 | 578bc9 | | skip IFC23 init |
| NoAIPatrol | 1 | 578bdb | | `DAT_00a75364 = (val==0)` |
| Voice Quality | 0 | 578bfe, 49f730 (via 47e760) | 578c0b | voice-chat quality (multiplayer) |
| FlavorRelationType / FlavorRelationPortion / FlavorTechBasePortion | 4 / 90 / 30 | 4424ba / 4424de / 442500 | | AI flavour tuning |
| Language | from text\version.txt | 55b8f1 | | language id `DAT_00ce6144` |
| MapZoom | 0 | 4d09e0, 4e9ecd, 4eb2b2 | 4ea589, 4eab68 | map zoom state |
| ScrollSpeed | 1 | 4eb2fe | 4eb2de | map scroll speed |
| GridOn | | 55990a | 4cb25a, 4cb26a | map grid toggle |
| PlayIntro | 1 | 4eae64 | | play CivComplete.bik |
| MainFontSize | 16 | 57919b, 579370 | | main-menu font size |
| Main Volume / Music Volume / SFX Volume | 127 | 55a55c... | 594ba8 (Main), 594bce (Music) | volumes (writer also writes `Sound Volume`) |
| GrandChoice | 0 | 55a623 | | main menu |
| WindowsFileBox | 0 | 59fd7f, 5a0756 | 59fd8d, 5a0764 | use comdlg32 instead of the jackal file browser |
| Latest Save | "" | 5a062d | 5a0411, 5a08b7, 5afad4 | last save path (default directory for Load) |
| Latest Scenario | "" | 5ab21a | 5a8be2 | last scenario |
| Max Autosaves | 5 | 5a1421 | | autosave rotation |
| FDTPrefs | 0 | 5ee499 | | advisor prefs bitmask |
| Net Name, Password, DirectIP, Location, Mpquick, TypeFilters, PlayerFilters, RulesFilters, StateFilters, PingFilters(2) | | 48278f, 482665, 487cbe, 482222, 55b0b6, 482603.. | 4828c7, 485402, 487d76, 48501e.. | multiplayer lobby UI |
| Prefs Format | "0" (2 in the setup's reader) | 592c60, 592e10 | 5944e0 | prefs version: the strings are read only where it is 2 |
| the new-game setup's keys, above | | 592e10 | 5944e0 | the new-game setup |

The shipped `conquests.ini` contains only `Voice Quality=0`, so every other key falls back
to its default. Missing file means defaults for everything. Emulation needs
GetPrivateProfileStringA and WritePrivateProfileStringA over a simple INI parser
(case-insensitive keys, `\r\n` line endings), against an overlay copy of the file.

Other text config files are read with CRT I/O through the resolver: `text\*.txt`
(jackal `#SECTION` format, `FUN_0062a010`), `Art\Animations\*\*.ini` and `Civ3XInf.dat`.

---

## 5. Timers, threads, synchronisation

### 5.1 Timer service (jackal `Timer` object, vtable 0068f2d4)

- Setup: `FUN_00644b90(fn, ctx, period, res)` or `FUN_00644bf0(method, obj, arg, period, res)`.
  Start periodic: `FUN_00644d10` (wrappers `FUN_00644c50`/`FUN_00644c90`). Start one-shot:
  `FUN_00644dc0` (wrapper `FUN_00644cd0`). Kill: `FUN_00644e80`.
- If **period < 50 ms**: `timeSetEvent(period, res, FUN_00645000, timerObj, TIME_PERIODIC or TIME_ONESHOT)`
  @00644d65 / @00644e0a. Kill with `timeKillEvent` @00644eb6.
- If **period >= 50 ms**: `SetTimer(jgl+0x20()=HWND, (UINT_PTR)timerObj, period, FUN_00644f90)`.
  SetTimer is @00644d94 / @00644e57. Kill with `KillTimer` @00644ee0. A one-shot SetTimer is marked with flag bit 0 and is killed by the
  dispatcher after it fires once.
- Both callbacks do only `PostMessageA(hwnd, 0x401 /*WM_USER+1*/, timerObj, 0)` and set
  `obj+0x24=1` (pending). `FUN_00645000` would call `obj+4` directly on the multimedia
  thread if it were set, but no code sets it.
- Dispatch: jgl wndproc on 0x401 calls sink vtbl+0x30 = **`FUN_006548b0(timer)`**. It clears
  pending. It does nothing if `DAT_00ce613c != 0` (inside a filtered pump), or if a
  "modal" timer `DAT_00ce6108` is set and this timer is not it. Otherwise it calls
  `fn(ctx)` or `method(obj, arg)`.
- Known timers:

| start site | object | callback | period | kind | purpose |
|---|---|---|---|---|---|
| @00499c6b, @004e70b0 | 00a18d00 | `LAB_004e6fa0` | 66 ms | periodic | active-unit blink (QPC, toggles every 0.5 s) |
| @004e036d | popup+0x38 | `LAB_004f7450` | 1000 ms | periodic | the script popup `FUN_004e0170` spins `while(obj+4) pump`. The first tick clears obj+4, which ends the modal wait, then re-arms a 4000 ms timer (`LAB_004f7430`: kill + timeGetTime stamp) @004f746c |
| @004e0904, @004ffac9 | 00a49064 / map+0x2e164 | `LAB_004f7720` -> `FUN_004e0840` | 30000 ms | re-armed | ambient map sound: plays a random-pan, random-pitch ambient effect via sound.dll, then re-arms itself for 30-60 s |
| @004f42db | map+0x4d88 | `LAB_004f74e0` | 250 ms | one-shot | map mouse-move handler `FUN_004f3940`: hover delay (tile info) |
| @004f4545 | map+0x4e24 | `LAB_004f7620` | 500 ms | one-shot | same handler: hover effect (calls IFC23 force-feedback `FUN_006267b0`) |
| @00624e46/54, @006259fb, @00625aca, @00625b24, @00625e95, @00626212 | jackal widgets | `LAB_00626100` | widget field (+0x630, +0x5ac) | one-shot/periodic | button auto-repeat, tooltips |
| @0062b1b3/be | jackal widget | `LAB_0062afc0` | +0x5c | one-shot | widget delay |

**Emulation:** use one timer service, for example a thread or SDL timers that push an
event into the game's own queue, delivered as 0x401 to the sink on the main thread. The
50 ms split does not need to be kept.

`timeBeginPeriod`/`timeEndPeriod`/`timeGetDevCaps` exist only in the CPU-speed routine
`FUN_00650e70`, which is never called (section 11).

### 5.2 Threads

- Generic thread class (vtable 0068492c). Ctor `FUN_004a2830(priority, stackSize)`:
  CreateSemaphoreA (`FUN_004a2730`), CreateEventA (manual reset, "exited"),
  `CreateThread(NULL, stack, 004a2db0, this, CREATE_SUSPENDED, &tid)` @004a28c1, then
  SetThreadPriority(-2/0/2). It uses the TLS slot `DAT_009d2534` (TlsSetValue/TlsGetValue)
  to find the current thread object. Start with `FUN_004a2ad0` (ResumeThread). Stop and
  join with `FUN_004a2b00` (sets stop flag +0x1c, WaitForSingleObject(exitEvent, 5000),
  WaitForSingleObject(thread, INFINITE), CloseHandle). Exit with `FUN_004a2bb0`/
  `FUN_004a2c30` (ReleaseSemaphore, SetEvent, ExitThread). Interruptible wait
  `FUN_004a2ca0` uses WaitForMultipleObjects({stopEvent, h}).
- **The only subclass is the voice chat thread** (vtable 00684948, `FUN_004a3000`). It is
  created in `FUN_004a1f20` only when `DAT_00b651b4` (Steam logged on) is set; callers are
  the multiplayer session functions 004a0340/004a05c0/004a07c0. Run loop `FUN_004a3330`:
  `while(!stop) if(recording) { SteamUser()->GetAvailableVoice(...); SteamUser()->GetVoice(...);
  FUN_004a1e50(send) }`. **It is a busy loop with no Sleep.** Playback `FUN_004a3270`:
  `SteamUser()->DecompressVoice(..., 88000)`, then an XAudio2 source voice
  `SubmitSourceBuffer` (WAVEFORMATEX: PCM, mono, 11000 Hz, 16-bit, 22000 B/s). The
  XAudio2 2.7 vtable slots used are IXAudio2 +0x14 Initialize, +0x20 CreateSourceVoice,
  +0x28 CreateMasteringVoice, and source voice +0x48 DestroyVoice, +0x4c Start, +0x50 Stop,
  +0x54 SubmitSourceBuffer, +0x64 GetState.
  Start/stop recording: `FUN_004a3220` (`SteamUser()->StartVoiceRecording`/`StopVoiceRecording`).
- Synchronisation objects:
  - CRITICAL_SECTIONs 009d2400/009d2418/009d23e8/009d23d0 (network receive/send queues,
    shared by the main thread, DirectPlay8 callbacks and the Steam P2P poll `FUN_004a1b80`).
    009b2a60 is used during the main-menu multiplayer connect.
  - Events from static init (0049f1b0/0049f1e0, objects 009d24f0/...).
  - Mutex `smciv3PTW21030` (single instance).
  - The CRT's own locks.
  - Legacy network object `FUN_00654ca0`/`FUN_006550b0` (events +0x14/+0x18,
    WaitForMultipleObjects, CS +0x38): dead, because `DAT_00ceef10`/`DAT_00ceef18` are never
    assigned a non-null value.

---

## 6. OpenGL

- Object vtable 0068f850, ctor `FUN_0064e130` (static init; GetVersionExA picks the Y
  orientation). Init `FUN_0064e220(surface)`:
  1. HDC = surface->vtbl+0x28 (a jgl surface's memory DC).
  2. Unless already done for this surface (`FUN_006169d0`):
     `ChoosePixelFormat(hdc, {PFD_DRAW_TO_BITMAP|PFD_SUPPORT_OPENGL, RGBA, 16-bit})` and
     `SetPixelFormat`. This is Microsoft's **generic software OpenGL rendering into a DIB**.
  3. `wglCreateContext`, `wglMakeCurrent`.
  4. `FUN_0064e4a0`: `glHint(GL_PERSPECTIVE_CORRECTION_HINT, GL_FASTEST)`,
     `glEnable(GL_LINE_SMOOTH)`, `glHint(GL_LINE_SMOOTH_HINT, GL_NICEST)`,
     `glEnable(GL_BLEND)`, `glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA)`.
  5. Projection: `glOrtho` with pixel coordinates, with the Y flip chosen by the
     Windows-version flag.

  Teardown is `FUN_0064e450` (wglMakeCurrent(0,0), wglDeleteContext).
- Primitives: `FUN_0064e510(x1,y1,x2,y2)` = `glBegin(GL_LINES); glVertex2i(x1,y1); glVertex2i(x2,y2); glEnd; glFlush`.
  `FUN_0064e560(color16)` / `FUN_0064e600(alpha)` = glColor4f. `FUN_0064e660(w)` =
  glLineWidth. `FUN_0064e690` = `glEnable(GL_LINE_STIPPLE); glLineStipple(5, 0xAAAA)`.
  `FUN_0064e6c0` = disable stipple.
- **Init sites** (13): map view `FUN_004eb2f0` @004eb377 (at start-up), 004b0fe5,
  004e62c4 (main map draw `FUN_004e61e0`), 004ed1cb/004edf15 (map overlays), 00502c51,
  00506c57 (demographics), 0053e4d0 (Foreign Advisor `FUN_0053d6b0`), 0054a1f7, 0058043a,
  0059a4b8 (replay screen), 005c0426, 005dfa9b.
- **Line users**: about 75 call sites. They draw the outlines of city name labels on the
  map (004e6b8b), map overlays (004ed5cb..004ee943), Foreign Advisor relation lines between leader heads
  (00539292..0053c44f; stippled at @0053929c, @0053b31e, @0053c129), the replay map and
  graphs (0059bb9c), and advisor charts (00504bed, 00507052, 0054a9f2, 0057cced,
  005e006b...).
- Essential? **No for booting. Yes for full fidelity.** The return value of
  `FUN_0064e220` is ignored, and with no current context the gl* calls are no-ops. The
  remaster's implementation is described in `docs/opengl.md`.
- Related: `StretchBlt(surfDC, dx, dy, w, h, surfDC, 0, 0, w, h, SRCCOPY)` @004f9740 is a
  screen-shake effect (random +/-2 px self-blit on the main map surface's HDC from
  surface vtbl+0x28).

---

## 7. Bink

Player object (vtable 0068f86c): ctor `FUN_0064ec40`, set HWND `FUN_0064ed10`, close
`FUN_0064ed30`/`FUN_0064ece0`.

`FUN_0064ed90(path, x, y, lpDirectSound)`:
```
if (lpDS) BinkSetSoundSystem(BinkOpenDirectSound, lpDS)   // lpDS = FUN_00609dd0() = sound.dll's IDirectSound*
BinkSetIOSize(0x9C4000)                                     // 10,240,000-byte IO buffer
bink = BinkOpen(path, BINKIOSIZE (0x01000000))
fail if !bink || bink->ReadError(+0x1c)
buf  = BinkBufferOpen(hwnd, bink->Width, bink->Height, 0 /*BINKBUFFERAUTO*/)
BinkBufferSetOffset(buf, x, y)
"playing" flag DAT_00ccfce4 = 1 (an input handler clears it to abort)
ShowCursor(FALSE)
do {
   while (BinkWait(bink)) { FUN_0064b550(); FUN_0064b5c0(); }   // pump key+mouse while waiting
} while (DAT_00ccfce4 && FUN_0064ef00())
ShowCursor(TRUE)
```
`FUN_0064ef00` (frame): `BinkDoFrame`. If `BinkBufferLock(buf)`:
`BinkCopyToBuffer(bink, buf->Buffer(+0x14), buf->BufferPitch(+0x18), buf->Height(+4),
0, 0, buf->SurfaceType(+0x10))`, then `BinkBufferUnlock`. Then
`n = BinkGetRects(bink, buf->SurfaceType)`, `BinkBufferBlit(buf, bink->FrameRects(+0x34), n)`.
If `FrameNum != Frames`: `BinkNextFrame`. The pixel format is **whatever BinkBuffer
selected** (`SurfaceType`, typically DirectDraw overlay/off-screen or DIB 16/24/32-bit).
The exe passes it through unchanged. Presentation **bypasses jgl**: BinkBuffer draws
straight onto the HWND.

Movies:
- Intro `FUN_004eae30` (from `FUN_004ff550` when QuickStart==0, if INI `PlayIntro`==1 and
  not launched with +connect/+host): resolver(`Art\Movies\CivComplete.bik`, non-fatal)
  (exists in `Conquests\Art\Movies`). It first tries `jgl+0x6c(640,480)` (temporary 640x480
  mode). On success it plays at (0,60) and then calls `jgl+0x70` (restore). Otherwise it
  plays centred at ((W-640)/2, (H-360)/2).
- Victory / space race `FUN_004eafc0(param)` (called @004faa20 with 0 from `FUN_004f9fb0`, and
  @004fc6e4 with 1 from `FUN_004fad70`, both game-end code): `Art\Movies\victory_movie.bik` (param==0) or
  `Art\Movies\race.bik`, from the CD if Min_Install, otherwise via the resolver.
  `race.bik` exists only in `<root>\Art\Movies`, so it is found through the `..\`
  fallback. `victory_movie.bik` is in `Conquests\Art\Movies`.
- `intro.bik` in `<root>` is not referenced by this exe.

The only BinkBuffer fields the exe reads are +0x04 (Height), +0x10 (SurfaceType),
+0x14 (Buffer) and +0x18 (Pitch). The remaster's implementation is described in
`docs/movies.md`.

---

## 8. Steam and other services

### 8.1 Steam (steam_api.dll, old flat API with interface accessors)

- Required for start-up: none. The exe tolerates `SteamAPI_Init` failure (MessageBox, then
  it continues with `DAT_00b651b4=0`). `SteamAPI_RegisterCallback` is called from static
  constructors **before Init**, and `SteamAPI_RunCallbacks` is called from the idle hook
  on every message pump. Both must be safe no-ops without Steam. The Steam networking poll
  `FUN_004a1b80` checks `SteamNetworking()!=NULL`.
- Used at start-up when available: `RestartAppIfNecessary(0)` (k_uAppIdInvalid; ignored),
  `Init`, `SteamUser()->BLoggedOn()` (vtbl+4).
- Callback handlers: 0x4882a0.. (SteamServersConnected: logged-on flag = 1),
  0x4882d0 (SteamServersDisconnected: flag = 0, "Game got logged out of Steam"), and
  **0x4882f0 (GameLobbyJoinRequested_t)**. The last one stores the lobby id and calls
  **`FUN_005783f0`**, which restarts the game into the lobby:
  1. GetCurrentDirectoryA, GetModuleFileNameA.
  2. `CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS)` + Process32First/Next to find its own
     process by exe name, then `OpenProcess(PROCESS_TERMINATE)`.
  3. `ShellExecuteA(NULL, "open", "<cwd>\\Civ3Restarter.exe", "... +connect_lobby <id>", NULL, SW_HIDE)` @005786b6.
  4. `TerminateProcess(self, 1)` @005786de. If ShellExecute fails, it only closes the handle.

  This is the **only** use of Toolhelp, OpenProcess, TerminateProcess and ShellExecuteA
  (`TerminateProcess` also appears in the CRT abort path @00668939).
- Multiplayer features: SteamMatchmaking (19 functions: lobby create/list/join/chat/data,
  0047e830..00496170), SteamNetworking (P2P send/read, 004a0d00, 004a1b80), SteamFriends
  (persona names, 00485550, 0048a950, 00490340, 0049dcf0), SteamUser (voice, steamid),
  SteamAPI_RegisterCallResult/UnregisterCallResult (lobby calls).
  `SteamController()` is only called at shutdown.
- Emulation: a stub steam_api where `Init` returns true or false (either works),
  `SteamUser()->BLoggedOn` returns false, and every interface accessor returns NULL
  (callers of the multiplayer paths check for NULL), or a full replacement for online play.

### 8.2 DirectPlay, GameSpy, COM

- **DPLAYX.dll and MSVFW32.dll**: only orphaned name strings at 0069c308/0069c2a0. The
  import directory has no descriptor for them, and no LoadLibrary references them. They
  are never loaded.
- **COM** (ole32 CoCreateInstance, CLSCTX_INPROC_SERVER). There is no CoInitialize in the
  exe; sound.dll calls CoInitialize on the main thread.

| site | CLSID | IID | purpose |
|---|---|---|---|
| @0049f750 `FUN_0049f730` | {286F484D-375E-4458-A272-B138E2F80A6A} CLSID_DirectPlay8Peer | {5102DACF-241B-11D3-AEA7-006097B01411} IID_IDirectPlay8Peer | multiplayer transport (Initialize with handler `LAB_004a1620`) |
| @0049f78a | {667955AD-6B3B-43CA-B949-BC69B5BAFF7F} CLSID_DirectPlay8LobbiedApplication | {819074A3-016C-11D3-AE14-006097B01411} | lobby launch detection |
| @0049ff0b, @004a0012 | {934A9523-A3CA-4BC5-ADA0-D6D95D979421} CLSID_DirectPlay8Address | {83783300-4063-4C8A-9DB3-82830A7FEB31} IID_IDirectPlay8Address | host/device addresses |
| @004a19ff | {0F0F094B-B01C-4091-A14D-DD0CD807711A} CLSID_DirectPlayVoiceTest | {D26AF734-208B-41DA-8224-E0CE79810BE1} | voice setup wizard (if `Voice Quality`) |
| @004a1fbb | {5A508685-A254-4FBA-9B82-9A24B00306AF} CLSID_XAudio2 (2.7) | {8BCF1F58-9FE7-4583-8AC6-E2ADC465C8BB} IID_IXAudio2 | Steam voice playback (Initialize, CreateMasteringVoice(…,11000 Hz), CreateSourceVoice) |

  The application GUID passed to DirectPlay8 is {886188F0-F89C-46C2-95F4-9834AFC4B8C6}
  (00749250, @0055af97). All of this is reached only from the multiplayer menu
  (`FUN_0047e9e0` @0055afa1). Emulation: CoCreateInstance returns `REGDB_E_CLASSNOTREG`,
  and the game shows its multiplayer-init error.
  The network layer's state (0 to 6, at 009d24e4) and what game code asks of it:
  `docs/re/multiplayer.md`.
- **CoCreateGuid**: `FUN_00475e20`, `FUN_0059f1d0`, `FUN_0059f710` (unique ids for
  multiplayer and saves). Map it to random bytes.
- **WSOCK32** (by ordinal: 115 WSAStartup, 23 socket, 2 bind, 20 sendto, 17 recvfrom,
  18 select, 52 gethostbyname, ...; GOG's adds `connect`, `ioctlsocket` and `setsockopt`),
  used only by the **GameSpy SDK**, code at 00659b40..00667230 (`master.gamespy.com`,
  `\heartbeat\%d\gamename\%s`, query-reporting with secret key "h4D8Wc" on UDP port
  26900, `qr_init` = `FUN_0065a600`, called from `FUN_0049c140`). The SDK is **dropped**
  (#87): LAN games are DirectPlay's, and what each release does with GameSpy is in
  `docs/re/multiplayer.md`, "LAN games and GameSpy". The HLE's Winsock, where every call
  fails, stays for the build without hand-written code. "IPLogfile.txt" (0x0047aea0) is
  game code, not GameSpy's.

### 8.3 Shell, comdlg, clipboard, process, IFC23

- ShellExecuteA: only the Civ3Restarter launch (8.1).
- comdlg32: only with `WindowsFileBox`=1 (3.6).
- Clipboard: the jackal edit-box key handler `FUN_00649350`. Ctrl+C / Ctrl+X: OpenClipboard(0),
  EmptyClipboard, GlobalAlloc(GMEM_DDESHARE=0x2000, len+1), GlobalLock/Unlock,
  `SetClipboardData(CF_TEXT)`, CloseClipboard. Ctrl+V: `GetClipboardData(CF_TEXT)` and
  insert the text. `MessageBeep(0)` on invalid input or overflow (`FUN_00649350`,
  `FUN_00649d50`). Map to SDL_SetClipboardText/SDL_GetClipboardText.
- CreateToolhelp32Snapshot/Process32First/Next/OpenProcess/TerminateProcess: only the
  restarter (8.1). The CRT abort path uses GetCurrentProcess + TerminateProcess.
- Get/SetProcessAffinityMask: only the HT detection in the CPU-info library (11), which is
  dropped. The original mask is restored. Emulate as mask=1 and success.
- IFC23 (Immersion TouchSense / Logitech iFeel): static import; init at 1.3 #17.
  `CImmProject::Start(effect,...)` (`FUN_006267b0`) on mouse-over events ("mouseoverleft",
  "mouseoverright", "mousescroll", ...), and `Stop` (`FUN_00626820`). Stub
  `CImmDevice::CreateDevice` to return NULL; nothing else is then reached.
- CreateWindowExA @0064be34 (`FUN_0064bb20`, jackal file browser): an invisible "LISTBOX"
  (style 0x40000040, never shown). No SendMessage is imported, so it is unused. Return a
  dummy non-null HWND. DestroyWindow in `FUN_0064ba00`.
- GetFocus + GetWindowLongA(GWL_HINSTANCE) == `jgl+0x24()`: an "our window has focus" check
  (`FUN_004e6e10`). GetForegroundWindow == `jgl+0x20()` gates ClipCursor (`FUN_0061a360`).
- `MessageBoxA` sites: WinMain (Steam), `FUN_00401210`/`FUN_004019d0`/`FUN_00401f70`
  (debug asserts), `FUN_004a19e0` (voice test), 004d6b80..004dd2b0 (debug/"remark" boxes),
  005065d0 (DataIO errors: "Fourcc mismatch", "past End of File", "Out of sync"), and the
  CRT's `__crtMessageBoxA` (`FUN_006736e8`, which does LoadLibraryA("user32.dll") and
  resolves MessageBoxA/GetActiveWindow/GetLastActivePopup).
- `OutputDebugStringA` (38 functions): debug log. Route it to stderr.

---

## 9. Input (exe side; jgl delivers the actual key and mouse messages)

| API | sites | use |
|---|---|---|
| GetAsyncKeyState(VK_SHIFT) | 23 sites (0041d131, 00420bce, 0046cc5e, 004d09fd, 004e6da7, 004e9159, 004efef9, 004f280e, 004f3146, 00503cd6, 00529c4a, 0053c861, 0053fdd0, 00551bb5, 0055223d, 00552537, 00582e5e, 005b7a67, 005b7f67, 005c8251, 005c9741, 005d3691, 0063956e...) | Shift-modified actions (multi-select, alternate orders, skip sound at boot) |
| GetAsyncKeyState(VK_CONTROL) | 004eff04 (`FUN_004ef820`), 0063959e (`FUN_00639590`) | Ctrl-modified actions |
| GetAsyncKeyState(VK_LBUTTON) ^ GetSystemMetrics(SM_SWAPBUTTON) | `FUN_0061bcd0` @0061bce8 | "left button physically down" (drag) |
| GetKeyState(VK_SHIFT/VK_CONTROL/VK_ALT) | `FUN_00654390` @0065439e/@006543be/@006543de | modifier bits 0x10000/0x20000/0x40000 added to key events |
| GetKeyState(VK_CAPITAL) | 005c8243, 005c9733, 005d3689 | Caps Lock toggle |
| GetKeyState(VK_NUMLOCK) | 004e95fc | NumLock toggle selects keypad movement |
| MapVirtualKeyA(vk, MAPVK_VK_TO_CHAR) | `FUN_006206d0` @00620710 | VK to character for hotkeys (numpad VKs are excluded) |
| ClipCursor(rect / NULL) | `FUN_0061a360`, `FUN_0061a400`, `FUN_00654860` | confine the mouse to the game rect when foreground (fullscreen), release on deactivate |
| LoadCursorA(NULL, IDC_ARROW/IDC_WAIT/IDC_SIZENWSE..SIZENS) + SetCursor/GetCursor | 12 functions (004ff290, 00564380, 00575900, 0059f1d0, 005a8270, 005ade30, 005afa50, 005e0950...) | wait cursor during AI turns, saves and loads; resize arrows. The game cursor `DAT_00a3097c` (from jgl, Art\Animations\Cursor) is restored with SetCursor. |
| ShowCursor(FALSE/TRUE) | 00501470, 00502170, 0061eb70, 0064ed90 (Bink) | hide during movies and some screens (counted loops) |
| GetSystemMetrics | SM_CXSCREEN/SM_CYSCREEN (KeepRes), SM_CXCURSOR/SM_CYCURSOR (`FUN_00657ec0`), SM_CYHSCROLL (`FUN_00627490`), SM_SWAPBUTTON | |

---

## 10. Errors and exceptions

- **Only one C++ try/catch exists.** Parsing all 568 FuncInfo records finds a single try
  block: `FUN_00428110` with `Catch@00428169` (`catch(...)`). This is the STL
  `basic_string::_Copy` allocation retry (`try { new(n|31) } catch(...) { new(n) }`). All
  other FuncInfos are unwind-only (destructor cleanup).
- Throw sites (`__CxxThrowException@8` @00669227 -> RaiseException 0xE06D7363):
  - `std::out_of_range("invalid vector<T> subscript")` (ThrowInfo 00691760):
    `FUN_00427620`, `FUN_004f6b20`, `FUN_00500930`, `FUN_00583ba0`, `FUN_005840b0`,
    `FUN_00599680`, `FUN_005c0ea0` (`vector::at` / `_Xran` copies).
  - `throw int` (ThrowInfo 00692df8):
    - `FUN_0049f170` (`_Xlen`, from string ops 00427710/00427920/00427ac0/005c0f80).
    - `FUN_004a2670` (CreateEventA failed).
    - `FUN_004a2830` (CreateEventA or CreateThread failed).
    - `FUN_00537150`/`FUN_00537750` (a FLAV section's version other than 1, its flavours'
      and its own reader, called from the scenario loader `FUN_005a1ab0`).
  - None of these are caught. They reach the CRT unhandled filter (0066e680, installed by
    the static init `SetUnhandledExceptionFilter` @0066e6cb) and end in `terminate()`.
    `docs/ARCHITECTURE.md`, "Exceptions", lists every throw site of both releases (Steam's
    15 include the `_Doraise` copies 00427870 and 004278e0) and what was decided: guest
    exceptions are fatal, `_CxxThrowException` raises as the original does and the HLE's
    `RaiseException` reports the type and traps. The `fs:[0]` registrations stay, as
    code below them saves the links.
- SEH `__try/__except` (`__except_handler3` = `LAB_0066bc44`): CRT only (entry, `_XcptFilter`
  via UnhandledExceptionFilter @00670e89, locale and heap helpers), plus the CPU-detection
  functions `FUN_00659240` and `FUN_006592c0` (they probe SSE/SSE2 OS support by executing
  `orps`/`xorpd` and catching #UD), which are dropped with the library (11).
- `RtlUnwind`: only in the EH runtime (00668431, 006686d8, 006749a8).
- `IsBadReadPtr`/`IsBadWritePtr`/`IsBadCodePtr`: only in the C++ EH runtime validation helpers
  (`FUN_00672044`/`FUN_00672060`/`FUN_0067207c`, called only from the EH runtime functions `FUN_0066c0e0` and `FUN_0066c5f8`). The game itself does
  not rely on them. Return "not bad".
- Game-level error reporting is `FUN_005dcab0(textKey, fatal)` (LOADNOTFOUND,
  INSTALLATION_ERROR_CIV3, FONT_ERROR, ...). It shows a jackal popup, not a MessageBox.

---

## 11. CPU-specific code

- `cpuid` sites: 00650adf/00650af4 (`FUN_00650ad0`), 00650df1..00650e34 (`FUN_00650dd0`,
  brand string), 0065105b, 006519ff..00651b2e (`FUN_006519d0`/`FUN_006519f0`,
  logical-processor count and APIC id), 00658fee (vendor "GenuineIntel"/"AuthenticAMD",
  `FUN_00658f90`), 00659126/0065915a/006591ec/00659220 (`FUN_006591a0` feature flags),
  006594c9/006594fd. `FUN_00659040` tests EFLAGS.ID (cpuid supported).
- `rdtsc`: 00650ea8, 00650ec1 in `FUN_00650e70` (clock-speed measurement with
  timeBeginPeriod). **Not reached**: `FUN_00650770` is called with `param_1=0` @005787d6,
  and `FUN_00651310`/`FUN_00651040` need `param_2[0x24]`, which is zero.
- All of it belongs to Intel's sample CPU-info/HT-detection code. It is called once from
  WinMain, and its output (`DAT_00b651b8`, `DAT_00cee7xx`) is **never read** elsewhere.
  Nothing in the game is gated on it.
- MMX/SSE: objdump matches (0046e07b, 004eaac0, 0054d9d0, 005d18c1, 0063c51c, 0066110d..)
  are data or jump tables decoded as code. The only real SSE instructions are the two
  probes in `FUN_00659240`/`FUN_006592c0`. **There are no SIMD code paths in the exe.**
  The x87 FPU is used normally (`_ms_p5_test_fdiv` via IsProcessorFeaturePresent).
- **Dropped** (#86): the entry is hand-written as what it returns, 1 for any result to fill
  (`civ3/libs/cpu_info.cpp`), with the two `Sleep(0)` calls that the HT detection
  (`FUN_00650b80`) makes on the HLE's one processor, as each advances the deterministic
  clock, from which saved games take their play time; and the rest of the library is not recompiled
  (`docs/ARCHITECTURE.md`, "Dropped libraries"). What it wrote, the result at `DAT_00b651b8`
  (0x98 bytes), its own block of `.bss` (00ce6318..00cee830) and 00cf1dc0, the golden
  master's state hash takes for zeros (`tools/recomp/data/areas.toml`). GOG's is the same
  at 0062ce00, writing 00b42998, 00cc3fd8..00ccc4f0 and 00ccf768; its SSE2 flag was the only
  part that anything read (`docs/re/gog.md` 3.3). The runtime's `cpuid` and `rdtsc` and the
  lifter's SSE forms stay for the build without hand-written code, which still runs it.

---

## 12. Prioritised API list

### A. Required to reach the main menu

| group | APIs |
|---|---|
| CRT bootstrap | GetVersion, GetVersionExA, HeapCreate/HeapAlloc/HeapReAlloc/HeapFree/HeapSize/HeapDestroy, VirtualAlloc/VirtualFree, TlsAlloc/TlsGetValue/TlsSetValue/TlsFree, GetCommandLineA, GetEnvironmentStrings(W)/FreeEnvironmentStrings(A/W), GetStartupInfoA, GetStdHandle, GetFileType, SetHandleCount, GetModuleFileNameA, GetModuleHandleA, GetProcAddress, GetACP/GetOEMCP/GetCPInfo, MultiByteToWideChar/WideCharToMultiByte, LCMapStringA/W, GetStringTypeA/W, CompareStringA/W, Initialize/Enter/Leave/DeleteCriticalSection, InterlockedIncrement/Decrement, GetSystemTimeAsFileTime, GetTimeZoneInformation, SetUnhandledExceptionFilter, GetLastError/SetLastError, SetEnvironmentVariableA, ExitProcess |
| process | CreateMutexA/ReleaseMutex, CreateEventA/SetEvent/ResetEvent/CloseHandle (static init), GetCurrentProcess, Get/SetProcessAffinityMask, Sleep, IsProcessorFeaturePresent (via GetProcAddress) |
| files | CreateFileA, ReadFile, WriteFile, SetFilePointer, SetEndOfFile, GetFileSize, FlushFileBuffers, GetFileAttributesA, SetFileAttributesA, CreateDirectoryA, DeleteFileA, MoveFileA, FindFirstFileA/FindNextFileA/FindClose, FileTimeToLocalFileTime/FileTimeToSystemTime, CreateFileMappingA/MapViewOfFile/UnmapViewOfFile, GetCurrentDirectoryA, lstrcpynA, CharUpperA. All of these run on a **case-insensitive, backslash-translating VFS** with a write overlay. |
| config | GetPrivateProfileStringA, WritePrivateProfileStringA |
| registry | RegOpenKeyExA (return ERROR_FILE_NOT_FOUND), RegQueryValueExA, RegCloseKey |
| modules | LoadLibraryA("jgl.dll" / ".\\sound.dll" / "user32.dll"), GetProcAddress(by name and by ordinal), FreeLibrary. Map them to the reimplemented jgl/sound objects. |
| time | timeGetTime, GetTickCount, QueryPerformanceCounter/Frequency, GetLocalTime |
| timers and messages | SetTimer/KillTimer, timeSetEvent/timeKillEvent, PostMessageA (WM_USER+1 and WM_KEYDOWN reinjection into the jgl queue) |
| input and cursor | GetAsyncKeyState, GetKeyState, MapVirtualKeyA, GetSystemMetrics(0,1,3,0xd,0xe,0x17), LoadCursorA/SetCursor/GetCursor/ShowCursor, ClipCursor, GetForegroundWindow, GetFocus/GetWindowLongA, SetRectEmpty/IsRectEmpty/UnionRect/IntersectRect/InflateRect/OffsetRect/PtInRect, ReleaseCapture |
| Steam (stub OK) | SteamAPI_RestartAppIfNecessary, SteamAPI_Init, SteamAPI_RegisterCallback/UnregisterCallback, SteamAPI_RunCallbacks, SteamUser (NULL or BLoggedOn=false), SteamNetworking (NULL), SteamController (+Shutdown), SteamAPI_Shutdown |
| IFC23 (stub) | CImmDevice::CreateDevice returns NULL (the other 6 exports are then unreachable) |
| GL | ChoosePixelFormat, SetPixelFormat, wglCreateContext, wglMakeCurrent, wglDeleteContext, glHint, glEnable, glDisable, glBlendFunc, glMatrixMode, glOrtho, glLoadIdentity (map init calls these at boot). The line calls (glBegin/glVertex2i/glEnd/glFlush/glColor4f/glLineWidth/glLineStipple) run when the map is drawn. |
| misc | mmioStringToFOURCCA (trivial), OutputDebugStringA, MessageBoxA (Steam failure, asserts) |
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
  XAudio2) and CoCreateGuid.
- WSOCK32 (GameSpy).
- Steam matchmaking, networking, friends, voice; RegisterCallResult/UnregisterCallResult.
- CreateThread/ResumeThread/SetThreadPriority/ExitThread/WaitForSingleObject/
  WaitForMultipleObjects/CreateSemaphoreA/ReleaseSemaphore (voice thread only).
- ShellExecuteA, CreateToolhelp32Snapshot, Process32First/Next, OpenProcess,
  TerminateProcess (lobby-invite restart).
- GetDriveTypeA (Min_Install only).
- CreateWindowExA("LISTBOX") / DestroyWindow (dummy handle).
- IFC23 Start/Stop/CreateEffect/OpenFile/CImmProject ctor/dtor.
- mmioRead/mmioDescend/mmioAscend (`FUN_00658550`/`FUN_00658880`, a RIFF "advance_frame"
  player that cannot be reached: no mmioOpen import), timeBeginPeriod/timeEndPeriod/
  timeGetDevCaps (unreached CPU-speed code), IsBad*Ptr, RaiseException/RtlUnwind
  (EH runtime only), UnhandledExceptionFilter.
- DPLAYX.dll and MSVFW32.dll: not imported at all.

---

## Appendix A: jgl vtable slots called by the exe

Observed from the exe side only. Exact semantics belong to the jgl doc.

| slot | jgl fn | exe usage |
|---|---|---|
| +0x04 | 1003b010 | init(sink 00ccf640, title, primary surface 00ccf900, 0x8b): creates the window |
| +0x0c | 1003aed0 | release (in `FUN_006583d0` before FreeLibrary) |
| +0x10 | 1003bb00 | called once after init (show or activate) |
| +0x20 | 1003bae0 | returns **HWND** (`[this+0x154]`): SetTimer, KillTimer, PostMessage, sound/Bink HWND |
| +0x24 | 1003baf0 | returns **HINSTANCE** (`[this+0x150]`): IFC23, CreateWindowEx, focus check |
| +0x28, +0x2c, +0x30, +0x38 | | screen and dirty-rect operations (0061bc30, 0061c4d0, 0061c6a0, 00618c90...) |
| +0x58 / +0x5c / +0x60 | 1003b4a0 / 1003b530 / 1003b440 | set video mode (w,h,16) / (w,h,16,0,refresh) / (w,h,16,1) |
| +0x6c / +0x70 | 1003b880 / 1003b8f0 | temporary 640x480 mode for the intro / restore |
| +0x74, +0x88 | | fonts (`FUN_0064e790`, `FUN_0064e8a0`) |
| +0x78, +0x7c, +0x80, +0x8c..+0x94 | | surface create and destroy (0060f670, 006101f0, 00609210...) |
| +0x9c / +0xa0 | | set/get clip or origin (0060857x..) |
| +0xa4, +0xa8, +0xac | | 0061e6d0, 00619f10/40, 005644e0 |
| +0xb4 | 1003ba10 | pixel format query (1 = 565), about 750 calls |
| +0xb8, +0xbc, +0xc0, +0xc4 | | font/palette system init and term |
| +0x124..+0x150 | 1003d120..1003d5d0 | message pump variants (1.5) |
| +0x158 | 1003bde0 | set idle hook (`[this+0x15c]`), called from +0x128 |

## Appendix B: key global addresses

`DAT_00ccdb7c` jgl object; `DAT_00ccf640` exe event sink; `DAT_009e5d08` game object
(path resolver `this`); `DAT_00b651b4` Steam-logged-on flag; `DAT_00b651b0` instance mutex;
`DAT_00ce613c` pump mask; `DAT_00ce60f4` quit-game flag; `DAT_00a4abe0` back-to-menu flag;
`DAT_009e9b38`/`DAT_009e9b3c` screen width/height; `DAT_0074ce50` colour key;
`DAT_009d2534` TLS slot; `DAT_00cd0034` INI value buffer; `DAT_00ccdb88` scratch string
buffer (shared by many path builders, not thread-safe).
