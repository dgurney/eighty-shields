# sound.dll interface specification (Civ3 Conquests)

This is the contract between `Civ3Conquests.exe` and `sound.dll`. A native (miniaudio)
replacement must honour it.

Addresses: `Civ3Conquests.exe` base 0x400000, `sound.dll` base 0x10000000. The sources are the
Ghidra decompilations in `re/exports/` and disassembly. VTable slots the auto-analysis missed
were decompiled with `tools/ghidra/Decompile.java <out.c> <entries.txt> only`.

Notation:
* "slot N (+0xNN)" means vtable index N at byte offset 0xNN.
* "args" is the number of stack-argument bytes the callee pops (`ret N`).
* All virtual methods are MSVC `__thiscall`: `this` in ECX, args on the stack, callee cleans
  up. All exports are `__cdecl`.
* **[guess]** marks an inference that the code does not prove outright.
* `SNDERR` is a plain int, 0 = OK (codes in Appendix A).

## 0. Summary

* The exe binds sound.dll **by ordinal** (1..11) and requires `get_sound_version()` byte 1 to
  be 0x0d.
* At startup it calls `init_sound_timer(0,0)` and creates one **Midi_Device** (initialise flags
  0) and one **Wave_Device** (initialise flags 2).
* The **Wave_In_Device** is never created, because the init flags are always 2 and flag 8 is
  needed for it.
* Only three device methods are reached at runtime: `Initialize(hwnd, flags)`, `Shutdown()`, and
  `Wave_Device::GetDirectSound()`. The last one is handed to Bink and may return NULL.
* The exe and the DLL were compiled from the same `sound.h`. The exe owns **proxy objects** whose
  vtables mirror the DLL classes, and each proxy forwards its calls to a DLL object at `+0x40`.
  The exe also runs inline header code directly on some DLL objects. **A few DLL object fields
  are therefore ABI** (section 2.3).
* The exe uses these `create_sound` types:
  * **1** = wave sample (WAV or MP3: UI SFX, unit `.wav` sounds, ambient sounds, menu, credits
    and diplomacy music);
  * **5** = AMB (unit animation `.amb` sound sets);
  * **8** = playlist (in-game soundtrack);
  * **6** = "Voice Rx" (dead multiplayer code).
* Types 2, 4 and 7 are never created.
* **The DLL never calls back into the exe.** All completion is detected by polling
  `IsPlaying` (slot 23, +0x5c) or by comparing `GetLengthMs` (slot 50, +0xc8) against
  `timeGetTime`.
* Units:
  * volume 0..127;
  * pan -64..+63;
  * pitch in cents, -1200..+1200;
  * times in ms.
* The DLL runs everything on a 30 ms multimedia timer. Play, Stop and Delete are queued and
  take effect on the next tick.
* **What must be reimplemented (logic lives in the DLL):**
  * the WAV/MP3 sample player (volume, pan, pitch, loop, fades, 16-instance polyphony);
  * the type-8 playlist (queue the next track, gapless handover, fade);
  * the complete **AMB format parser and its MIDI-sequencer playback engine**, which is
    frame-synchronised to unit animations.
* **What stays in the exe (recompiled as-is):**
  * the music policy (era/culture track lists, when to advance, fades around diplomacy and
    movies);
  * the channel and volume manager (Main × Music / Main × SFX);
  * which sound plays when.
* MIDI output (`midiOut*`), `.mid` playback, wave-in recording and the LPC-10 voice codec are
  **unused**.

## 1. How the exe loads and drives sound.dll

### 1.1 Loading (`FUN_005f9d80`)

* Calls `LoadLibraryA(".\\sound.dll")` and stores the handle in `DAT_00caad7c`.
* Then calls `GetProcAddress(h, MAKEINTRESOURCE(i))` for i = 1..11, storing the results in the
  table at `0x00caad2c + 4*(i-1)`.
* If any lookup returns NULL, it calls `FreeLibrary` and leaves sound disabled
  (`DAT_00caad80 = 0`).
* Version check: the exe calls `get_sound_version()`. If `((v >> 8) & 0xff) != 0x0d`, it shows the
  message box "The sound header files used in the game do not match the ones used in sound.dll.
  Check all sound.h and sound device.h versions!" with the title "Sound Version Warning". The
  check is not fatal. The original DLL returns `0x05000d01`, so a replacement should return
  the same value.
* Ordinal 12 (`WaveInDeviceMgr::call_back`) is not imported.

| ord | export (all `__cdecl`) | signature | exe pointer |
|---|---|---|---|
| 1 | `create_sound` | `SNDERR create_sound(Sound **out, const char *path_or_NULL, int type)` | `0x00caad2c` |
| 2 | `delete_sound` | `SNDERR delete_sound(Sound *s)` | `0x00caad30` |
| 3 | `init_sound_timer` | `SNDERR init_sound_timer(int, unsigned flags)`. The exe passes `(0,0)`. | `0x00caad34` |
| 4 | `release_sound` | `SNDERR release_sound(void)` | `0x00caad38` |
| 5 | `Dll_Wave_Device::create_device` | `SNDERR (Wave_Device **out, unsigned long flags)` | `0x00caad3c` |
| 6 | `Dll_Wave_Device::delete_device` | `SNDERR (void)` | `0x00caad40` |
| 7 | `Dll_Midi_Device::create_device` | `SNDERR (Midi_Device **out, unsigned long flags)` | `0x00caad44` |
| 8 | `Dll_Midi_Device::delete_device` | `SNDERR (void)` | `0x00caad48` |
| 9 | `Dll_Wave_In_Device::create_device` | `SNDERR (Wave_In_Device **out, unsigned long flags)` | `0x00caad4c` |
| 10 | `Dll_Wave_In_Device::delete_device` | `SNDERR (void)` | `0x00caad50` |
| 11 | `get_sound_version` | `unsigned get_sound_version(void)`, which returns `0x05000d01` | `0x00caad54` |

`SNDERR` is an int: 0 = OK.
* Observed values: 1 = not initialised or failure, 3 = needs the MIDI device, 0xb = unsupported
  type or extension, 0xc = device already created.
* Exe-side wrapper errors: 0x13/0x14 = no object, 10 = bad argument, 0x2b = playlist full.

### 1.2 Exe-side globals

| address | what |
|---|---|
| `0x00caad7c` | HMODULE of sound.dll |
| `0x00caad80` | "sound initialised" flag |
| `0x00caad2c..0x00caad54` | export table (above) |
| `0x00caab40` | exe **Wave device manager** (exe class, vtable `0x00670a00`, size 0x1e4). `+0x14` (`0x00caab54`) holds the DLL `Wave_Device*`. It has 16 channel records at `+0x24 + ch*0x1c`: `+0` byte enabled, `+1` byte paused, `+4` volume 0..127, `+8` list of members. |
| `0x00caab18` | exe **Midi device manager** (vtable `0x00670ab0`). `+0x14` (`0x00caab2c`) holds the DLL `Midi_Device*`. |
| `0x00caad58` | exe **Wave-in device manager** (vtable `0x00670b18`). `+0x14` (`0x00caad6c`) holds the DLL `Wave_In_Device*`. It stays NULL in practice. |
| `0x00caad24` / `0x00caad28` | Head and tail of the exe's global list of live sound proxies. The links are `+0x48`/`+0x4c`, and flag `+0x44` bit 1 marks membership. |
| `0x00a52160` | DLL type-8 playlist object for map music. It is a raw DLL object with no proxy. |
| `0x00a52164` | Previous playlist, kept while it fades out. |
| `0x00a502b8` | `Sound_Info_Array`: 63 wave proxies of 0x6c bytes each for UI sound effects. `play_sound_effect(i)` (`0x00537700`) calls `Play` on element i. |
| `0x00a51fe0` / `0x00a51f70` | Wave proxies for the menu music (`Sounds\menu\menu1.mp3`) and the credits music (`sounds\Credit Music mix.mp3`). |
| `0x00a50018` | Wave proxy for diplomacy music (`Sounds\Diplomusic\*.mp3`). |
| `0x00a50090` | Wave proxy for ambient sounds (random pan and pitch, `FUN_004d7ec0`). **[guess]** |

### 1.3 Initialisation (`FUN_005f9c50(HWND hwnd, unsigned flags)`, cdecl)

The callers are `FUN_0054f5d0` (startup) and `FUN_0056bf90`. Both call it as
`FUN_005f9c50(jgl->GetHWND(), 2)`.

1. Loads the DLL (1.1).
2. `init_sound_timer(0, 0)`.
3. `if (flags & 2)`: `Midi_Device::create_device(&mgr.dev, 0)`, then
   `dev->Initialize(hwnd, 0)` (Midi_Device slot 4, +0x10). The second argument becomes 2 when
   `flags & 0x100`, which never happens. The device is deleted again if the call fails.
4. `Wave_Device::create_device(&mgr.dev, flags=2)`, then `dev->Initialize(hwnd, 2)` (slot 4,
   +0x10). If either call fails, the exe calls `delete_device`, unloads the DLL and disables
   sound.
5. `if (flags & 8)`: creates and initialises the Wave_In_Device. **This never happens**,
   because flags is always 2.
6. Sets `DAT_00caad80 = 1`.

Then `FUN_00537540` does the following:
* Loads the volumes. Channel 0 (music) = `trunc(MusicVolume * MainVolume/127)` and channel 1
  (SFX) = `trunc(SFXVolume * MainVolume/127)`. The settings "Main Volume", "Music Volume" and
  "SFX Volume" each range 0..127 and default to 127.
* Loads the 63 UI sounds (`FUN_005366c0`, wave proxies with flags 0, added to channel 1).
* Loads the menu and credits mp3 (wave proxies with flags 0x506, added to channel 0).
* Mutes channel 1 if the SFX preference bit is off. The preference word is `DAT_00a52678`:
  bit 2 = SFX on, bit 3 = music on.

### 1.4 Shutdown (`FUN_005f9cd0`)

1. Calls `release_sound()` first. The original DLL stops and destroys its timer there.
2. For every object still in the exe's global list, the exe calls `delete_sound(obj->inner)` and
   frees the file-name copy. It then unlinks the object (slot 32, +0x80). If the object's flags
   have bit 0x200 set, it instead unlinks it and calls `delete_sound(obj)` on the object itself.
   **[guess]** Bit 0x200 marks DLL-owned objects; no shipped path was seen setting it.
3. Wave manager shutdown: `Wave_Device` slot 5 (+0x14), then `delete_device`.
4. Midi manager shutdown: slot 5 (+0x14), then `delete_device`.
5. Wave-in shutdown (a no-op, because the device is NULL).
6. `FreeLibrary`.

### 1.5 Device methods the exe actually calls

The exe wrapper classes forward many more slots: `FUN_005f8ff0..FUN_005f9710` for the wave
device, and `FUN_005f98c0`/`FUN_005f98e0`/`FUN_005f9a50..FUN_005f9a90` for MIDI and wave-in.
None of those wrappers has a caller. Only the following slots are reached:

| device | slot | offset | call | exe site |
|---|---|---|---|---|
| Wave_Device | 4 | +0x10 | `SNDERR Initialize(HWND hwnd, unsigned flags=2)` | `FUN_005f8f80` |
| Wave_Device | 5 | +0x14 | `SNDERR Shutdown()` | `FUN_005f8fc0` |
| Wave_Device | 29 | +0x74 | `LPDIRECTSOUND GetDirectSound()`. The result is passed to `BinkSetSoundSystem(BinkOpenDirectSound, x)` before intro and victory movies (`FUN_005f9170` → `FUN_0062ba10`). If it returns NULL, Bink skips that call. | `FUN_004e26a0`, `FUN_004e2820` |
| Midi_Device | 4 | +0x10 | `SNDERR Initialize(HWND hwnd, unsigned flags=0)` | `FUN_005f97f0` |
| Midi_Device | 5 | +0x14 | `SNDERR Shutdown()` | `FUN_005f9840` |
| Wave_In_Device | 4/5 | +0x10/+0x14 | Initialize/Shutdown. Unreachable (flags & 8 is never set). | `FUN_005f99e0`/`FUN_005f9a20` |

### 1.6 Exe channel manager behaviour (stays in the exe)

The exe wave manager (`0x00caab40`) has 16 channels, and the game uses only channel
**0 (music)** and **1 (SFX)**. Its methods call the following slots on every channel member.
A member is either an exe proxy or a raw DLL object (the map-music playlist).

* `FUN_005f9200(ch, s)` (AddToChannel):
  * Sets `s+0x3c = ch`.
  * Calls `s->slot30()` (+0x78, GetType). If the type is 8, it calls `s->slot35(vol)` (+0x8c).
    Otherwise it calls `s->slot16(vol)` (+0x40, SetVolume), with `vol = s->+4`
    (the stored 0..127 volume).
  * The exe proxy's SetVolume pre-scales the value: `vol = vol * chanVol / 127`.
* `FUN_005f9260(s)` (RemoveFromChannel): unlinks the member and sets `s+0x3c = 0x10` (none).
* `FUN_005f9300(ch, vol)` (SetChannelVolume): stores `vol`, then re-applies the volume to every
  member as above.
* `FUN_005f9480(ch)` (disable channel):
  * For every member, if the type is 8 it calls slot 8 (+0x20, Stop). Otherwise it calls
    slot 5 (+0x14, Unload).
  * Used when music or SFX is switched off.
* `FUN_005f9380(ch)` (enable channel): for every member, calls slot 4 (+0x10, Load) with
  `s+0x50` (the stored file name).
* `FUN_005f93f0(ch)` / `FUN_005f9450(ch)`: pause and unpause. Pause calls slot 8 (+0x20, Stop)
  on every member.

### 1.7 Calls into DLL sound objects

`create_sound` is called with these types (`FUN_005f9e90` call sites):

| type | DLL class | exe creator | used for |
|---|---|---|---|
| 1 | wave sample | `FUN_005fa090`, `FUN_005fa9a0`, `FUN_005faa00`, `FUN_005faae0`, `FUN_005fabf0` (wave proxies) | UI SFX, unit `.wav` sounds, menu, credits and diplomacy `.mp3` |
| 2 | MIDI sequence | `FUN_005fb740`, `FUN_005fb7d0` (MIDI proxy). Only through AMB-proxy slot 48 (+0xc0), which has no caller **[unused]**. | none in practice |
| 5 | AMB | `FUN_005fbad0` (AMB proxy Load) | unit animation sounds (`Art\Units\*\*.amb`) |
| 6 | "Voice Rx" stream | `FUN_005fbce0` (proxy vtable `0x00671118`) | multiplayer voice receive, never created |
| 8 | playlist | `FUN_00536080` (`initialize_map_music`) | in-game soundtrack |

The DLL slots the exe reaches on each class are listed in section 2.4, next to the DLL method
tables.

## 2. Object model

### 2.1 Classes that cross the boundary

| what | DLL vtable (slots) | DLL ctor / size | exe proxy vtable (slots) | exe proxy ctor | notes |
|---|---|---|---|---|---|
| Wave_Device | `0x1005a304` (43) | `FUN_1000b380` / 0x41e0 | exe manager `0x00670a00` (static obj `0x00caab40`) | `FUN_005f8da0` | singleton `DAT_100b3a98` |
| Midi_Device | `0x1005a28c` (25) | inline in `create_device` / 0x4058 | exe manager `0x00670ab0` (static obj `0x00caab18`) | `FUN_005f97a0` | singleton `DAT_100b3a94`. Needed as the AMB clock. |
| Wave_In_Device | `0x1005a3d4` (27) | inline / 0x4c | exe manager `0x00670b18` (static obj `0x00caad58`) | `FUN_005f9900` | never created |
| Sound base | `0x1005aae0` (33) | `FUN_1002bb80` / 0x58 | `0x00670c20` (33) | `FUN_005f9ef0` | Shared header class. Both sides' base is a "proxy" that forwards to `+0x40`. |
| type 1 wave sample | `0x1005b800` (61) | `FUN_1003b990(this, hwnd)` / 0x1450 | `0x00670ca8` (61) | `FUN_005fa5c0` (0x6c bytes) | DLL twin proxy class `0x1005ab90` (`FUN_1002c550`). Exe subclass `0x00670da0` (`FUN_005faf60`, one unused static at `0x00a52050`). |
| type 2 MIDI sequence | `0x1005a6a8` (78) | `FUN_1001f8a0` / 0x948 | `0x00670e98` (78) | `FUN_005fb140` | only as the base of the AMB classes |
| type 5 AMB | `0x1005a000` (78) | `FUN_10003fb0` / 0xa60 | `0x00670fe0` (78) | `FUN_005fba60` (0x60 bytes) | Same interface as type 2. Only dtor and Load differ. |
| type 8 playlist | `0x1005b3a4` (36) | `FUN_100307f0` / 0x10c | none: the exe holds the raw DLL object (`DAT_00a52160`) | — | base `0x1005add8` (`FUN_1002da70`) |
| type 6 "Voice Rx" | `0x1005b450` (38) | `FUN_10030f00` / 0xe8 | `0x00671118` (38) | `FUN_005fbb90` | multiplayer voice manager only, never instantiated |
| type 4 PCM stream / type 7 "Voice Tx" | `0x1005a1c0` (39) / `0x1005b528` (38) | `FUN_10006080` 0xec / `FUN_10032090` 0x94 | — | — | never created by the exe |

`create_sound(Sound **out, const char *path, int type)` (`0x1000137a`):
* **Type 0**: auto-detect by extension. `wav` → 1, `mid`/`rmi` → 2, `aif` → error 0xb. The exe
  never uses it.
* **Type 1**: `new 0x1450`, constructed with `hwnd = DAT_100b3a38`. Then `FUN_1002cb90(obj, path)`,
  which **only stores the name**. Loading happens when the exe calls slot 4 (+0x10)
  `Load(path)`.
* **Types 2 and 5**: return 3 if no Midi_Device exists. Otherwise `new`, but no load.
* **Types 4, 6, 7 and 8**: `new`.
* Always returns 0 once the object is allocated, even if `new` fails (then `*out = NULL`).
* Unknown type → 0xb.

### 2.2 Shared base layout

The exe's proxies and the DLL classes use the same first 0x58 bytes. Ctors: DLL `FUN_1002bb80`,
exe `FUN_005fba00` + `FUN_005f9ef0`.

| off | field |
|---|---|
| +0x00 | vtable |
| +0x04 | int volume 0..127 (ctor 0x7f) |
| +0x08 | int pan -64..63 (0) |
| +0x0c..+0x2c | zeroed |
| +0x30 | loop flag (slot 18). The exe calls `inner->slot18(1)` after Load if its proxy's +0x30 != 0. |
| +0x34 | start delay ms (slot 19) |
| +0x38 | fade time ms (slots 1/2/21), default 1000 |
| +0x3c | exe channel index 0..15, 0x10 = none. **Written by the exe.** The wave ctor sets 0x10; the playlist ctor leaves it uninitialised. |
| +0x40 | `Sound *inner`. Used by proxies only. Must be NULL in every DLL leaf object (see 2.3). |
| +0x44 | flags: 0x1 loaded, 0x2 linked in the global list, 0x4 wave(1), 0x8 sequence(2/5), 0x10 type 4, 0x20 AMB(5), 0x80 type 7, 0x100 type 6 |
| +0x48 / +0x4c | prev/next in the global list (DLL `DAT_100b418c/90`, exe `0x00caad24/c8`) |
| +0x50 | `char *` file name (heap copy) |
| +0x54 | type (create_sound type) |
| +0x58.. | class-specific, see 2.3 |

### 2.3 DLL object fields the exe reads or writes directly

The exe runs inline `sound.h` code on DLL objects. A replacement must keep these fields at these
offsets, or the recompiled exe must be patched at the listed sites.

| object | offset | exe access | exe code | meaning |
|---|---|---|---|---|
| playlist (type 8), the only raw DLL object put in a channel | `+0x3c` u32 | write / read | `FUN_005f9200` (= ch), `FUN_005f9260` (= 0x10), `FUN_005fb030` (read) | channel index. Initialise it to 0x10. |
| playlist | `+0x04` u32 | read | `FUN_005f9200` / `FUN_005f9300` (inline getter) | nominal volume 0..127 |
| playlist | `+0x50` ptr | read | `FUN_005f9380` (passes it to slot 4 Load) | NULL for the playlist. Slot 4 must then fail harmlessly. |
| playlist | `+0x58..+0xf7` `char *tracks[40]` | write and free | `FUN_005fb0a0` (add at the first NULL; 0x2b when full), `FUN_005fb100` (after slot 8 Stop: frees with the exe's `delete`, then zeroes) | Track paths. Allocated with the **exe's** `operator new`. The DLL only reads them. DLL-private fields follow: `+0xf8` current track, `+0xfc` pending track, `+0x104` "busy" byte (never set), `+0x108` music volume (0x7f). |
| AMB (type 5) | `+0x58` u8 bit0 | write (before Load) | `FUN_005fbad0` (AMB proxy Load, inline setter) | resolve WAV names relative to the `.amb`'s directory. The DLL ctor sets the byte to 1. |
| AMB | `+0x58` u8 bit1 | write (after Load) | `FUN_005fbad0` (inline) | externally clocked (animation-synced) mode |
| AMB | `+0x5c` u32 | write (after Load) | `FUN_005fb2e0` | Ms per animation frame = Civ3 FLC `u32 @0x6c` (total anim ms) / `u16 @0x62` (frames per direction), e.g. 666/10 = 66. Only used in sync mode. |
| AMB | `+0x40` ptr | read | `FUN_005fb2e0` | If non-NULL, the exe also writes `+0x5c` of that object, so it must be NULL. |

### 2.4 DLL slots the exe reaches

Computed from:
* every direct call from game code into the exe sound layer;
* the virtual calls found on proxies (unit animation code, map music);
* the channel manager;
* the transitive closure through the exe proxy methods (`innerslots.py`/`reach.py`).

"Reachable" means "may be reached on some game path". Every listed slot must be implemented.
Slots not listed can be stubs that return 0xb.

| DLL class | slots reached (byte offsets) |
|---|---|
| Wave_Device | +0x10 Initialize, +0x14 Shutdown, +0x74 GetDirectSound |
| Midi_Device | +0x10 Initialize, +0x14 Shutdown |
| Wave_In_Device | none (+0x10/+0x14 only behind init flag 8, never set) |
| type 1 wave | +0x04 SetFadeTime, +0x10 Load, +0x14 Unload, +0x1c Play, +0x20 Stop, +0x28 StartFade, +0x34 Ramp, +0x40 SetVolume, +0x44 SetPan, +0x48 SetLoop, +0x58 IsLooping, +0x5c IsPlaying, +0x60 IsLoaded, +0x6c SetFlags, +0x70 GetFlags, +0x9c SetPitch, +0xc8 GetLengthMs, +0xec (3D commit, called with 0), plus delete_sound |
| type 5 AMB | +0x10 Load, +0x14 Release, +0x1c Play, +0x20 Stop, +0x40 SetVolume, +0x44 SetPan, +0x48 SetActive, +0x5c IsPlaying, +0x60 IsLoaded, +0x130 SetExternalPosition, plus delete_sound |
| type 8 playlist | +0x10 (with NULL), +0x1c Play, +0x20 Stop, +0x28 FadeOutAndStop, +0x34 Fade, +0x5c IsPlaying, +0x78 GetType (=8), +0x84 QueueTrack, +0x88 IsBusy, +0x8c SetMusicVolume, plus delete_sound. Fields per 2.3. |
| type 6 Voice Rx | +0x14, +0x20, +0x38, +0x5c, +0x84, +0x88, +0x8c, +0x90, +0x94. Dead code: the voice manager global `0x00cccbc0` is never set (only compared, read and cleared). |

The exe proxy classes forward more slots. For example, wave proxy slots 0x94/0x98/0xb8..0xf0 and
AMB/MIDI proxy slots 0x84..0x12c have no game caller that we found. A safe replacement gives each
class a full-size vtable (61 / 78 / 36 slots) with stubs that return 0xb.

## 3. Behaviour of the DLL

### 3.1 Timer, threads, command queue and notifications

- `init_sound_timer(int unused, uint flags)` (cdecl, 0x10001c8a): stores flags in `DAT_100b3a50`; if `(flags & 1) == 0`
  creates the timer object (`DAT_100b3a64`, 0x5c bytes, FUN_10008a90): period +0x00 = 30 ms, resolution
  = timeGetDevCaps.wPeriodMin, TIME_PERIODIC, a WAVEFORMATEX 44.1 kHz/16/stereo (unused), field [9] = callback 0x100026ad
  -> FUN_10009b30 which is an empty function. Returns 0. The exe calls `init_sound_timer(0, 0)` before creating devices.
- Devices register with the timer (FUN_10008980) and the timer is started (FUN_10008d80):
  `timeBeginPeriod(min)`, `timeSetEvent(30, min, FUN_10008f70, timer, TIME_PERIODIC)`.
- Timer callback FUN_10008f70 (runs on the winmm timer thread): re-entrancy guard `DAT_100b3a20`; takes critical
  section `DAT_100b3a08`; skips the tick if less than 23 ms (period - 7) elapsed since the previous one; then for
  each registered device: `dev->vt[0x44](elapsed_ms)` then `dev->vt[0x38]()` (Update). The registered devices are
  the Wave_Device and the Midi_Device.
- `release_sound()` (0x10002699): stops the timer (timeKillEvent/timeEndPeriod), calls slot 3 (+0x0c) on each
  registered device, frees the list, deletes the critical section and the timer object. Returns 0. The exe calls it
  first in its sound shutdown (FUN_005f9cd0), before destroying its sounds and devices.

Thread model the exe relies on: the exe calls everything from its main thread. Play/Stop/Unload/delete are not
executed directly; they enqueue a 16-byte command `{int type; Sound* obj; int a; int b}` into the Wave_Device ring
(FUN_1000c500 / FUN_1000c5e0, single producer, no lock; returns 0x22 when full) that the timer thread drains in
Update. Volume/pan/pitch setters write fields directly (benign races). Consequences visible to the exe: Play takes
effect at the next 30 ms tick, and IsPlaying (slot 23) of a stopped sound only turns true when the timer thread
handles the start command (command 1 sets the voice's playing bit 0x40), i.e. up to ~30 ms after Play returns;
a deleted sound may be destroyed asynchronously.

Command types handled in Update (FUN_1000cf90): 1 start (add to active list), 2 stop (remove, reset instances,
then post notification 5), 3 stop+unload (post notification 3), 4 delete (post notification 4), 6 refill a
DirectSound stream buffer, 0xd set name/param at +0x1430/+0x1434, 0xe ramp the playlist's current track
(type 8: inner+0xf8 slot 0x34 with (0,-1) or (-1,0,ms)), 0xf set its volume, 0x10 fade its voice (2000 ms),
0x11 delete a playlist and its two inner tracks.

#### DLL sound thread and window messages
FUN_1002b830 creates mutex "Sound Thread Exit Mutex" and a thread (`_beginthreadex` -> FUN_1002b920) that waits on
messages (MsgWaitForMultipleObjects) and dispatches them to FUN_10029740 under critical section `DAT_100b4154`.
Messages are posted with PostThreadMessageA (FUN_1002bad0, retries every 100 ms on failure) or, in subclass mode
(flag 0x80, never used by the exe), with PostMessageA to the hwnd stored in the sound (+0x1420 = `DAT_100b3a38`).
Message 0x7f4 stops the thread. ("snd_class"/"snd_window", FUN_100295e0, is a hidden window helper.)

| msg | wParam | lParam | action |
|---|---|---|---|
| 0x7ea | - | Sound* | deferred `delete_sound(obj)` |
| 0x7eb | WAVEHDR-ish | - | stream buffer bookkeeping |
| 0x7ec | - | obj | obj->vt[0xb8]() |
| 0x7ee | 0 | command `{type, Sound*}` | wave sound notification: type 3 = after unload (free file data via FUN_1003bd30; destroy if not a deferred-load sound), 4 = destroy the sound (`vt[0](1)`), 5 = stopped (restore volume, rewind via FUN_1003be10); then frees the command |
| 0x7ef | 0 | command | MIDI equivalent |
| 0x7f0 | - | - | wave-in data (WaveInDeviceMgr::call_back reposts MM_WIM_DATA 0x3c0 as 0x7f0) |
| 0x7f3 | size | MP3 decoder | MP3 decode step (FUN_10029020) |

**No notification ever reaches the exe** (there is no callback registration API, and the window-subclass path is
only enabled by flag 0x80, which the exe never passes). The exe learns about completion by polling slot 23
IsPlaying (and slot 50 length in ms).

### 3.2 Wave_Device (vtable `0x1005a304`, 43 slots, object 0x41e0 bytes)

Created by `Dll_Wave_Device::create_device(Wave_Device** out, ulong unused)` (cdecl): singleton in
`DAT_100b3a98`; returns 0xc if one already exists. Ctor FUN_1000b380 (base ctor FUN_10029f40, base vtables
0x1005a8b0 -> 0x1005a914). `delete_device()` calls slot 0 (scalar deleting dtor, flag 1); the dtor calls
Shutdown if DirectSound is still up.

Exe usage (verified from exe disassembly): the exe's wave manager (static object 0x00caab40, DLL pointer at
0x00caab54) only reaches **slot 4 Initialize(hwnd, 2)**, **slot 5 Shutdown()** and **slot 29 GetDirectSound()**.
Everything else is never called at runtime.

Object fields used below: +0x1a4 state flags (0x2 = device released/suspended, 0x8 = two 3D "voice"
buffers in use, 0x20 = window-subclass mode, 0x40 = initialized), +0x1a8 timer object, +0x1ac mix period
(ms), +0x1b0 accumulated ms, +0x1b4 last tick delta (ms), +0x1b8 = 0x7f, +0x1c4 Initialize flags,
+0x1c8..+0x1d4 list of active (playing) sound objects (head, tail, iterator, count), +0x1d8 command ring
(4096 x ptr), +0x41d8 read index, +0x41dc write index.

| slot | off | DLL addr | stack | purpose | params / units | returns |
|---|---|---|---|---|---|---|
| 0 | 0x00 | 1000b460 | 4 | scalar deleting dtor | flags (bit0 = free) | this |
| 1 | 0x04 | 1002a1b0 | 4 | no-op | - | 0 |
| 2 | 0x08 | 1002a1d0 | 0 | no-op | - | 0 |
| 3 | 0x0c | 1000ea30 | 0 | timer detach notification (timer calls it on release_sound): +0x1a8 = 0 | - | - |
| 4 | 0x10 | 1000b5d0 | 8 | **Initialize** | (HWND hwnd, uint flags); exe passes flags = 2 | 0 ok, 3 DirectSound failed, 0x1e buffer creation failed |
| 5 | 0x14 | 1000bb50 | 0 | **Shutdown**: detach from timer, stop sound thread, release mix/voice buffers, DirectSound, mixer; AIL_shutdown | - | 0 |
| 6 | 0x18 | 1000e410 | 0 | number of DirectSound output devices (from DirectSoundEnumerateA) | - | count |
| 7 | 0x1c | 1000c230 | 4 | select output device and re-create DirectSound (15 ms mix period, 14 chunks) | device index | 0, 3, 6, 10 (bad index), 0x1e |
| 8 | 0x20 | 1000e470 | 12 | device description string | (index, char* buf, size_t len) | 0 / 3 |
| 9 | 0x24 | 1000e4b0 | 4 | master volume, applied to every DirectSound buffer (incl. the mix stream) | 0..127 | - |
| 10-13 | 0x28-0x34 | 1002a4e0/1002a500/1002a540/1002a560 | 0/4/4/0 | no-ops | - | 0 |
| 14 | 0x38 | 1000c440 | 0 | **Update** (called by the timer thread every tick): drain command queue (FUN_1000cf90), count down start delays of DirectSound-buffer sounds, mix software voices into the stream buffer (FUN_100070a0) | - | - |
| 15 | 0x3c | 1000ea50 | 4 | set mix period | ms (Initialize uses 30) | - |
| 16 | 0x40 | 1000ea70 | 0 | get mix period | - | ms |
| 17 | 0x44 | 1000e3e0 | 4 | add elapsed time (timer thread, before Update) | ms since last tick | - |
| 18 | 0x48 | 1000e9f0 | 0 | get accumulated ms | - | ms |
| 19 | 0x4c | 1000c100 | 0 | pause all output (stop timer, stop stream buffers) | - | - |
| 20 | 0x50 | 1000c1a0 | 0 | resume all output | - | - |
| 21 | 0x54 | 1000b2c0 | 4 | start capturing the software mix to a file (mmioOpen, raw PCM written each mix) | LPSTR path | 0 / 3 / 8 |
| 22 | 0x58 | 1000b320 | 0 | stop capture | - | 0 / 3 |
| 23 | 0x5c | 1000e440 | 0 | DSCAPS.dwFreeHwMemBytes | - | bytes |
| 24 | 0x60 | 1000e9d0 | 0 | reset accumulated ms | - | - |
| 25 | 0x64 | 1000bcb0 | 0 | re-acquire device after slot 26 (re-create DirectSound/buffers, resume, resume MIDI device) | - | 0 / 3 / 6 / 0x1e |
| 26 | 0x68 | 1000c010 | 0 | release device (pause MIDI, pause, free all DirectSound objects; sets +0x1a4 bit 0x2) | - | 0 |
| 27 | 0x6c | 1000ea10 | 0 | is released (+0x1a4 bit 1) | - | 0/1 |
| 28 | 0x70 | 1000b2f0 | 4 | DirectSound manager helper FUN_10012320 (unused; **[guess]** speaker config) | ? | 0x13 if no DS |
| 29 | 0x74 | 1000e4e0 | 0 | **GetDirectSound**: the `IDirectSound*` (first dword of the DS manager) or NULL | - | LPDIRECTSOUND |
| 30 | 0x78 | 1000ea90 | 0 | 3D voice buffers active (+0x1a4 bit 3) | - | 0/1 |
| 31 | 0x7c | 1000e500 | 4 | unsupported | - | 0xb |
| 32 | 0x80 | 1000e520 | 4 | 3D helper (only if DS manager has 3D flag) | ? | 0 |
| 33 | 0x84 | 1000e560 | 4 | unsupported | - | 0xb |
| 34 | 0x88 | 1000e7c0 | 0 | 3D enabled (DS manager +0x6c bit 3) | - | 0/1 |
| 35 | 0x8c | 1000e6a0 | 12 | set 3D listener position (FUN_10013910) | (float x, y, z) | 0 / 3 |
| 36 | 0x90 | 1000e6e0 | 12 | unsupported | - | 0xb |
| 37-42 | 0x94-0xa8 | 1000e700..1000e7a0 | 4 each | unsupported | - | 0xb |

The exe's slot-29 result is passed to Bink: `if (p) BinkSetSoundSystem(BinkOpenDirectSound, p)` (FUN_0062ba10),
so a replacement may simply return NULL (Bink then keeps its default sound output).

#### Initialize(hwnd, flags) (`FUN_1000b5d0`)
1. If `flags & 0x80` (not used by the exe): subclass `hwnd` (SetWindowLongA GWL_WNDPROC -> 0x1000262b) and set
   +0x1a4 |= 0x20, so notifications are posted to the game window instead of the DLL's own thread.
2. Create the DirectSound manager (`DAT_100b3a68`, 0x1b8 bytes, FUN_10011420):
   - FUN_10011760(flags_low_byte, 0xf): DirectSoundEnumerateA (DSOUND ordinal 2) to build the device list;
     picks device index `DAT_100b3ab8` (0 = primary). Flag bits 0x20/0x40 would enable 3D/"voice" buffers; 2 doesn't.
   - FUN_10011ee0(hwnd, 2): CoInitialize; `CoCreateInstance(CLSID_DirectSound {47d4d946-62e8-11cf-93bc-444553540000},
     NULL, CLSCTX_INPROC_SERVER, IID_IDirectSound {279afa83-4981-11ce-a521-0020af0be560})`; `IDirectSound::Initialize(guid)`;
     `SetCooperativeLevel(hwnd, DSSCL_PRIORITY)`; `GetCaps`; primary buffer format set to
     PCM 44100 Hz, 2 ch, 16 bit (data at 0x10062d3c). `DAT_100b3ab4 = hwnd`.
3. Create the software mixer (`DAT_100b3a6c`, 0x3c bytes, FUN_10006e90): its own format is PCM 22050 Hz, stereo, 16-bit.
4. Create the mix stream buffer (`DAT_100b3a70`): secondary buffer, flags 0x10088
   (GETCURRENTPOSITION2 | CTRLVOLUME | LOCSOFTWARE), default buffer format **22050 Hz stereo 16-bit**
   (FUN_1000f800), sized as 14 chunks of the mix period (30 ms) = 420 ms; started looping.
5. Start the DLL sound thread (`DAT_100b4150`, see C).
6. Register the device with the timer (`DAT_100b3a64`) and start the timer.
7. Init MP3 decoder lock; `AIL_set_redist_directory(".\\redist\\win32")`; `AIL_startup()` (Miles is only used
   for its file helpers and the `Mp3dec.asi` decoder found via `RIB_find_file_provider("ASI codec", "Input file types", file)`).

### 3.3 Type-1 wave sample (vtable `0x1005b800`, 61 slots, 0x1450 bytes)

Class tree: base 0x1005aae0 (FUN_1002bb80) -> "proxy" 0x1005ab90 (FUN_1002c550, 61 slots; Load creates an inner
type-1 object with `create_sound(&inner, path, 1)`; this is the DLL-side twin of the exe proxy) -> type-1 wave
sound 0x1005b800 (ctor FUN_1003b990, 0x1450 bytes; overrides most slots and has no inner object).

`create_sound(Sound** out, const char* path, int type)` for type 1: `new` 0x1450, ctor(this, hwnd = DAT_100b3a38),
then `FUN_1002cb90(obj, path)` which stores the name (if non-NULL) and does NOT load; the exe then calls slot 4 Load.

Engine summary:
- **Formats**: if the path contains "mp3" or "MP3" (strstr, so case-sensitive), MP3 via Miles `Mp3dec.asi`
  (whole file read with AIL_file_read; decoded to 44.1 kHz stereo 16-bit); otherwise RIFF WAVE via mmio. WAV: only
  the 16-byte PCM `fmt ` is read (cbSize forced 0, so PCM only; 8- or 16-bit, mono or stereo, any rate); optional
  `smpl` chunk (sample loops: loop start/end used as the loop region), optional `cue ` chunk (cue points; slot 47
  returns the last cue id passed), `data`. Length in ms = frames*1000/rate (slot 50).
  Assets: 2217 of ~2275 game WAVs are 22050 Hz mono 16-bit PCM; the rest 44.1 kHz stereo/mono or 22.05 kHz stereo/8-bit.
- **Storage**: WAV data < 128 KB (or flag 0x1) is loaded fully into memory; larger files are streamed from disk
  through a 128 KB mmio buffer.
- **Output path**: by default sounds are **software-mixed** (resampled with pitch ratio, volume, pan) into the single
  22.05 kHz stereo 16-bit stream buffer. With creation flag 0x100 the sound gets its own DirectSound streaming buffer
  (CTRLVOLUME|CTRLPAN|CTRLFREQUENCY, 8 chunks of the mix period); 0x10 a static hardware buffer (LOCHARDWARE);
  0x40 a hardware 3D buffer. MP3 sounds always get their own DirectSound buffer (streamed 256 KB ring refilled by
  decoding each tick, or with 0x400 the whole file decoded up front into one buffer), unless 0x200.
- **Polyphony**: each wave sound has 16 instance slots. Play while already playing starts an *additional*
  overlapping instance (when all 16 are busy, nothing plays but Play still returns 0); Stop stops all instances. Software instances share the
  sound's volume/pan/pitch.
- **Volume**: 0..127. Software path: linear gain = (v+1)/128 (16.16 fixed, 0 = silent). DirectSound path:
  `x = trunc((master/127)*(v/127)*127)`; `x == 0 -> DSBVOLUME_MIN (-10000)`, else `1000*ln(x/127)` hundredths of dB
  (i.e. -8.69 dB per factor e; about -6.9 dB at v=64). master = Wave_Device slot 9 (default 127).
- **Pan**: -64 (left) .. 63 (right), clamped. Balance law on the linear gain G: d = G*p/63 (p>0) or G*p/64 (p<0);
  left = min(G-d, 1.0), right = min(G+d, 1.0). At G=1.0 only the far side attenuates (linear to 0 at the extreme).
- **Pitch**: cents -1200..+1200 (values outside are reduced mod 1200); ratio 2^(c/1200) evaluated per semitone from a
  table and linearly interpolated within the semitone (software: 16.16 rate 0x8000..0x20000; DirectSound path:
  frequency table 11025..44100 around 22050 Hz).
- **Fades**: the timer advances ramps once per 30 ms tick (step = volume / (ms / 30)).
  - Slot 13 Ramp(end, start, ms) goes linearly **from the second argument to the first**; -1 means the current
    level at engine+0x1d8 (the SetVolume value unless a software fade moved it), 0 silence; the sound
    keeps playing at the end value (a ramp to 0 does not stop it).
    Verified for DirectSound-buffer sounds (FUN_100376e0, which is the path all MP3 music takes); in the
    software-mix path the per-tick integer step is applied until the gain hits 0 or full scale, not the target
    (quirk; irrelevant for the exe's uses, which are all on MP3 music).
  - Slot 1 sets a positive step (fade-down rate, default 1000 ms), slot 21 a negative one (fade-up rate).
    Slot 10 StartFade fades in the direction of the last step set; a downward fade **stops** the sound when it
    reaches 0. Slot 9 = slot 1 + slot 10 (fade out over ms, then stop); slot 11 = slot 21 + slot 10.
    Slot 12 FadeIn arms a fade from 0 up to the set volume for the next Play (using the slot-21 rate).
    These directions are read from the DirectSound-buffer update code; treat the slot 9/11 naming as probable.
- **Looping**: slot 18 SetLoop(1) (or creation flag 0x2) loops the whole sample (or the `smpl` loop region).
- **Start delay**: slot 19 (ms) delays the start of the next Play.
- **Completion**: when every instance has ended the voice sets "done", IsPlaying returns 0; nothing is posted to the
  exe.

| slot | off | DLL addr | stack | purpose | params / units | returns |
|---|---|---|---|---|---|---|
| 0 | 0x00 | 1003b960 | 4 | scalar deleting dtor | flags | this |
| 1 | 0x04 | 1003c890 | 4 | set fade-down time (positive step = vol/(ms/30)); default 1000 | ms | 0 |
| 2 | 0x08 | 10005680 | 4 | store fade time in +0x38 only | ms (0 -> 10) | 0 / 10 |
| 3 | 0x0c | 1002c180 | 4 | unsupported | ? | 0xb |
| 4 | 0x10 | 1003bba0 | 4 | **Load(path)**: WAV/MP3 as above; if +0x1438 (copies) is 2, also loads a second copy | const char* | 0, 8 open failed, 0x12 not RIFF/WAVE/fmt/data, 0x2e no MP3 decoder |
| 5 | 0x14 | 1003bdd0 | 0 | **Unload/Release**: if loaded, enqueue command 3. The sound thread stops it, frees the data and then **destroys the object** (`vt[0](1)`) unless SetFlags had 0x4 (base +0x58 bit1). The exe always forgets its pointer after this call (`FUN_005fac80`). | - | 0 (also when not loaded: nothing happens) / 0x13 (no device) |
| 6 | 0x18 | 1002c220 | 4 | forward to inner slot 6 (no inner for type 1) | ? | 0x14 |
| 7 | 0x1c | 1003bee0 | 0 | **Play** (reloads from +0x50 if unloaded; starts one more instance; enqueues command 1) | - | 0; 1 no device/released; 0x28 delete pending; 0x14/8 reload failed; 0xe |
| 8 | 0x20 | 1003c1f0 | 0 | **Stop** (all instances; enqueues command 2) | - | 0; 0x14 not playing |
| 9 | 0x24 | 1002c410 | 4 | **FadeOut(ms)**: slot 1 then slot 10 (fade to 0, then stop) | ms | - |
| 10 | 0x28 | 1003be40 | 0 | StartFade (see Fades) | - | 0 / 0x15 not playing |
| 11 | 0x2c | 1002c4a0 | 4 | slot 21 then slot 10 (fade up over ms; probable) | ms | - |
| 12 | 0x30 | 1003be80 | 0 | FadeIn (arm fade-in from 0, or reverse a running fade-out) | - | 0 / 0x15 |
| 13 | 0x34 | 1003c2f0 | 12 | **Ramp(end, start, ms)** volume ramp | end, start: 0..127, 0 = silence, -1 = current level; ms | - |
| 14 | 0x38 | 1003c230 | 0 | sets bit 0x2 in every instance's flags **[guess]** (pause; no matching resume slot found) | - | 0 / 0x14 |
| 15 | 0x3c | 1003c950 | 0 | returns the HWND given to Initialize | - | HWND |
| 16 | 0x40 | 1003c280 | 4 | **SetVolume** | 0..127 (clamped) | - |
| 17 | 0x44 | 1003c390 | 4 | **SetPan** | -64..63 (clamped) | - |
| 18 | 0x48 | 1003c870 | 4 | SetLoop | 0/1 | - |
| 19 | 0x4c | 1003c370 | 4 | SetStartDelay | ms | - |
| 20 | 0x50 | 1002bd80 | 4 | SetType (sets +0x54 and +0x44 type flags) | type | - |
| 21 | 0x54 | 1003c8c0 | 4 | set fade-up time (negative step) | ms | 0 |
| 22 | 0x58 | 1003c930 | 0 | looping? (voice flag 0x4) | - | 0 / -1 |
| 23 | 0x5c | 1003c970 | 0 | **IsPlaying** (started and not finished) | - | 0/1 |
| 24 | 0x60 | 1003c9c0 | 0 | IsLoaded | - | 0 / -1 |
| 25 | 0x64 | 100056d0 | 0 | next in global list (+0x4c) | - | Sound* |
| 26 | 0x68 | 100056f0 | 0 | prev in global list (+0x48) | - | Sound* |
| 27 | 0x6c | 1003c520 | 4 | **SetFlags** (call before Load) | bits below | 0 |
| 28 | 0x70 | 1003c710 | 0 | GetFlags (inverse mapping of slot 27; |8 if the WAV has `smpl` loops, wave+0x228) | - | flags |
| 29 | 0x74 | 1003c8f0 | 0 | voice +0x228 (0 after load; **[guess]** current position/state) | - | int |
| 30 | 0x78 | 10005710 | 0 | GetType (+0x54) | - | 1 |
| 31 | 0x7c | 1002c080 | 0 | link into the DLL global list | - | 0 |
| 32 | 0x80 | 1003c260 | 0 | unlink from it | - | 0 |
| 33 | 0x84 | 1003bb80 | 0 | voice FUN_10034d10 (unused; **[guess]** rewind) | - | - |
| 34 | 0x88 | 1002c940 | 8 | set name + flags (proxy-style deferred load) | (path, flags) | - |
| 35 | 0x8c | 1002ce00 | 0 | perform deferred load (proxy-style) | - | SNDERR |
| 36 | 0x90 | 1002cf10 | 8 | slot 34, then slot 35 unless flags & 4 | (path, flags) | SNDERR |
| 37 | 0x94 | 1003c0e0 | 4 | Play and return the instance index | int* out (-1 on failure) | 0 / 0x21 not static / 0x14 / 8 |
| 38 | 0x98 | 1003c020 | 4 | play/seek variant (FUN_10036050) for static sounds; links into list | int | 0 / 0xb / 0x14 / 8 |
| 39 | 0x9c | 1003c3c0 | 4 | **SetPitch** | cents -1200..1200 | 0 |
| 40-45 | 0xa0-0xb4 | 1002d330..1002d3d0 | 4/0/12/12/12/12 | unsupported | - | 0xb |
| 46 | 0xb8 | 1003c740 | 4 | per-instance value (+0x2f8) if instance active | instance 0..15 | int |
| 47 | 0xbc | 1003c910 | 0 | last `cue ` id reached | - | id / -1 |
| 48 | 0xc0 | 1002d240 | 0 | forward to inner slot 48 | - | 0 |
| 49 | 0xc4 | 1002d270 | 12 | forward to inner slot 49; without inner clears buf | (char* buf, ?, len) | 1 |
| 50 | 0xc8 | 1003c820 | 0 | **length in ms** | - | ms |
| 51 | 0xcc | 1003c9a0 | 0 | has its own DirectSound buffer | - | 0 / -1 |
| 52 | 0xd0 | 1002c8e0 | 4 | forward to inner | ? | - |
| 53 | 0xd4 | 1002c910 | 4 | forward to inner | ? | - |
| 54 | 0xd8 | 1003c760 | 12 | 3D position (3D buffers only) | (x, y, z) | 0 / 0xb |
| 55-57 | 0xdc-0xe4 | 1003c790/1003c7e0/1003c800 | 4 | 3D buffer parameters **[guess]** (velocity/min/max distance) | ? | 0 / 0xb |
| 58 | 0xe8 | 1003c9e0 | 0 | is 3D and playing | - | 0/1 |
| 59 | 0xec | 1003c7b0 | 4 | store +0x60, 3D buffer commit | ? | - |
| 60 | 0xf0 | 1003c5f0 | 8 | enqueue command 0xd (copy string to +0x1430, value to +0x1434; nothing reads them) | (const char*, int) | 0 / 1 / 10 |

#### Slot 27 (+0x6c) SetFlags bits (`FUN_1003c520` + base `FUN_1002d0c0`)
| bit | effect in the DLL | exe use |
|---|---|---|
| 0x1 | preload the whole file into memory (static); if already loaded, reload as static | proxy bit 0 |
| 0x2 | loop (calls SetLoop(1); GetFlags reports 0x2) | menu/diplomacy music |
| 0x4 | base: "deferred load" marker (stored only; affects proxy classes, not type 1) | menu music |
| 0x10 | WAV in a static hardware DirectSound buffer (DSBCAPS 0x100e4); base: stored as 4 unless 0x4 | - |
| 0x20 | voice flag 0x80000000 (no reader found; **[guess]** unused) | - |
| 0x40 | WAV in a hardware 3D DirectSound buffer (0x100f4); base stores 8 | - |
| 0x80 | base flag only (stored as 0x10; proxy "fire and forget") | one-shots |
| 0x100 | own DirectSound streaming buffer instead of the software mixer (MP3 already default) | menu, diplomacy music |
| 0x200 | MP3: do not create a DirectSound buffer (voice +0x5c 0x80) | - |
| 0x400 | MP3: decode the whole file up front into one buffer (voice +0x5c 0x200) | menu music |

For a miniaudio replacement the flags that matter are 0x2 (loop) and, for behaviour only, 0x1/0x100/0x400
(memory vs streaming); hardware/3D bits can be ignored.

#### `delete_sound(Sound*)` per type (cdecl, `0x10009870`)
- NULL -> 0.
- Wave (+0x44 & 0x4): 0x28 if a delete is already pending (+0x1428 bit 0); if the device and running timer exist,
  enqueue command 4 (timer thread removes it from the active list, sets pending, posts 0x7ee type 4; the sound
  thread runs the destructor); otherwise destroys immediately. Returns 0 either way, so the object may still be
  alive briefly after the call.
- AMB (+0x44 & 0x20): with MIDI device + running timer, decrements per-channel use counts and hands the object to the
  MIDI device (FUN_1000a340(midi, obj, 4, 0, 0)); otherwise immediate destroy.
- Other types: only if `GetType() & 8` (type 8 playlist): with device + timer, enqueue command 0x11 (stops and
  destroys its two inner tracks, then itself); otherwise stops the current inner track (+0xf8) synchronously
  and destroys it and the playlist. **Types 2, 4, 6 and 7 are not destroyed at all**: delete_sound returns 0 and
  leaks them. The branch is verified in the disassembly at 0x10009953..0x1000995d; that those classes' slot 30
  returns their plain type number was not checked per class.

### 3.4 Type-8 playlist (map music)

Object: 0x10c bytes, ctor `FUN_100307f0`, vtable **0x1005b3a4** (36 slots). It derives from the playlist base `FUN_1002da70` (vtable 0x1005add8, which holds the 40 track slots and has pure-virtual Play/Fade/QueueTrack), which derives from the common sound base (vtable 0x1005aae0). The only exe creator is `FUN_00536080` (C3X `initialize_map_music`), which stores the object in `DAT_00a52160`. The previous object, while it fades out, is kept in `DAT_00a52164`.

**Fields touched directly by the exe (part of the ABI):**

| off | type | meaning | who |
|---|---|---|---|
| +0x04 | int | nominal volume 0..127 (ctor 0x7f) | exe reads (inline getter) when (re)assigning a volume channel |
| +0x3c | uint | exe volume-channel index, 0x10 = none | exe writes in `FUN_005f9200`/`FUN_005f9260` and reads in `FUN_005fb030`. **The DLL ctor does not initialize it for type 8.** A reimplementation should set 0x10. |
| +0x50 | char* | path of the base-class Load (NULL for type 8) | exe reads (an inline getter) and passes it to slot 0x10 when a muted channel is re-enabled |
| +0x58..+0xf7 | char* tracks[40] | playlist file paths | **the exe writes them** (`FUN_005fb0a0`: first NULL slot, string from the exe's operator new, returns 0x2b if full), and **the exe frees them** (`FUN_005fb100`: slot 0x20 Stop, then exe delete + zero all 40) before `delete_sound`. The DLL only reads them. The DLL dtor would free non-NULL entries with the DLL heap, but they are already NULL by then. |

DLL-private fields: +0x08 pan, +0x30 loop flag, +0x38 (=1000), +0x40 inner proxy (NULL), +0x44 flags, +0x48/+0x4c DLL active-list links, +0x54 type (=8), **+0xf8 `WaveSound* current`**, **+0xfc `WaveSound* pending`**, +0x100 unused, +0x104 flag returned by slot 0x88 (never set by any code, so always 0), **+0x108 music volume** (ctor 0x7f, applied to each track when it starts).

All methods are `__thiscall` (this in ECX, callee pops). "args" is the stack-argument byte count (`ret N`).

| slot | off | DLL addr | args | purpose | params / units | returns | exe uses? |
|---|---|---|---|---|---|---|---|
| 0 | 0x00 | 10030930 | 4 | scalar deleting dtor | flags (bit0 = free) | this | via delete_sound |
| 1 | 0x04 | 1002c360 | 4 | set +0x38 (base "time/priority", default 1000), forward to inner | int (0 → err 10) | 0/10 | no |
| 2 | 0x08 | 10005680 | 4 | set +0x38 | int | 0/10 | no |
| 3 | 0x0c | 1002c180 | 4 | unsupported | – | 0xb | no |
| 4 | 0x10 | 1002be40 | 4 | base Load(path) proxy. **Gated off**: `DAT_100b419c` is never set, so it returns 1 immediately | char* | 1 | yes: `FUN_005f9380` calls it with obj+0x50 (NULL) when the music channel is re-enabled. Must be a harmless failure. |
| 5 | 0x14 | 1002c1a0 | 0 | base Unload (inner slot 0x14, own slot 0x80, clear loaded bit) | – | 0 | no (type 8 gets Stop instead) |
| 6 | 0x18 | 1002c220 | 4 | forward to inner slot 0x18 | ? | 0x14 | no |
| 7 | 0x1c | 10030b10 | 0 | **Play** | – | 0x14 if no current and no pending; 0 if already playing; else the track's Play result | yes |
| 8 | 0x20 | 10030bf0 | 0 | **Stop** the current track (`current->Stop()`). The pending track is untouched. | – | **always 0xb** (quirk) | yes |
| 9 | 0x24 | 1002c410 | 4 | slot1(p) then slot 0x28 | | | no |
| 10 | 0x28 | 10030cc0 | 0 | **FadeOutAndStop**: sets `current->+0x1418 = &this->current`, posts sound-thread message 0x10, which runs `engine_fade_out_stop(current, 2000 ms)` | – | 1 if no Wave_Device, else 0 | yes (when replacing the music) |
| 11 | 0x2c | 1002c4a0 | 4 | slot 0x54(p) then slot 0x28 | | | no |
| 12 | 0x30 | 1002c440 | 0 | forward to inner 0x30 | | 0x13 | no |
| 13 | 0x34 | 10030c20 | 12 | **Fade(target, start, ms)**, asynchronous (message 0xe). Type 8 looks only at `target`: `target==0` gives `current->Fade(0, -1, ms)` (fade out to silence, keep playing); `target!=0` gives `current->Fade(-1, 0, ms)` (fade in from silence to the normal volume). `start` is ignored. | int, int, uint ms | garbage (void) | yes: (0,-1,2000/3000) before movies/diplomacy, (-1,0,2000) after |
| 14 | 0x38 | 1002c2a0 | 0 | forward to inner 0x38 | | 0x14 | no |
| 15 | 0x3c | 10030880 | 0 | returns the HWND given to DirectSound SetCooperativeLevel (`DAT_100b3ab4`) | | HWND | no |
| 16 | 0x40 | 10030d90 | 4 | SetVolume: `+4 = v&0x7f`, posts message 0xf, which runs `current->SetVolume(v)` | 0..127 | void | no (exe uses 0x8c for type 8) |
| 17 | 0x44 | 1002c510 | 4 | SetPan: clamps to -64..63, stores +8 | | void | no |
| 18 | 0x48 | 1002c300 | 4 | SetLoop: stores +0x30 | bool | void | no |
| 19 | 0x4c | 1002c330 | 4 | stores +0x34 | | void | no |
| 20 | 0x50 | 1002bd80 | 4 | SetType: +0x54 plus type flags in +0x44 | | void | no |
| 21 | 0x54 | 1002c3a0 | 4 | stores +0x38, forwards | | 0/10 | no |
| 22 | 0x58 | 1002c4d0 | 0 | forward to inner 0x58 | | 0 | no |
| 23 | 0x5c | 10030900 | 0 | **IsPlaying**: `current ? current->IsPlaying() : 0` (wave: engine "active" and not "finished") | | 0/1 | yes |
| 24 | 0x60 | 100056b0 | 0 | loaded bit (+0x44 & 1) as 0/-1 | | | no |
| 25 | 0x64 | 100056d0 | 0 | DLL list next (+0x4c) | | | no |
| 26 | 0x68 | 100056f0 | 0 | DLL list prev (+0x48) | | | no |
| 27 | 0x6c | 100308a0 | 4 | SetFlags: unsupported | | 0xb | no |
| 28 | 0x70 | 100308c0 | 0 | GetFlags | | 0 | no |
| 29 | 0x74 | 1002c4f0 | 0 | forward to inner 0x74 | | 0 | no |
| 30 | 0x78 | 10005710 | 0 | **GetType** | | **8** | yes (selects 0x8c and 0x20 instead of 0x40 and 0x14) |
| 31 | 0x7c | 1002dca0 | 0 | link into the DLL active list (`DAT_100b418c/90`) | | 0 | no |
| 32 | 0x80 | 1002dd20 | 0 | unlink | | 0 | no |
| 33 | 0x84 | 10030980 | 4 | **QueueTrack(index)**, see below | uint 0..39 | 0, 0xf (a track is already pending), 10 (index>39), 0x24 (empty slot), or the load error | yes |
| 34 | 0x88 | 100308e0 | 0 | returns `(char)(+0x104 != 0)`. Nothing sets it, so it is **always 0** | | bool in AL | yes (`FUN_00535ea0` advances music only when it is 0) |
| 35 | 0x8c | 10030e30 | 4 | **SetMusicVolume**: `+0x108 = v` (applied to tracks started later), posts message 0xf, which runs `current->SetVolume(v)` | 0..127 (exe passes objVol*chanVol/127) | void | yes (`FUN_005fb030`) |

**QueueTrack(i) (0x84), exact behaviour (from disassembly):**
1. If `pending != NULL`, return 0xf. If `i >= 40`, return 10. If `tracks[i] == NULL`, return 0x24.
2. Create a type-1 WaveSound (`new 0x1450`, ctor `FUN_1003b890`, no HWND) and call `w->SetFlags(current ? 0x302 : 0x102)` (slot 0x6c). Flag 2 means loop. 0x100 sets engine flag 0x40 ("own DirectSound buffer"). 0x200 sets engine flag 0x80 ("defer buffer creation, the successor inherits the predecessor's DS buffer").
3. `rc = w->Load(tracks[i])` (slot 0x10). On failure: `delete w` and return rc.
4. For MP3 (engine flag 4): `FUN_10033540` primes the decoder. The decoder's loop flag is copied from the engine loop bit, the read position is reset, and **15 × 64 KB PCM chunks are pre-decoded** (~5.6 s).
5. `pending = w`. If `current` exists, `FUN_10039840(current.engine, &pending, &current)` links the successor. This **clears the current track's loop flag**, including the decoder's loop flag, so the current track plays to its end once more and then hands over.
6. Return 0.

**Play (0x1c):** if `IsPlaying()`, return 0. If `current` exists, call `current->SetLoop(1)`, `SetVolume(+0x108)` and `Play()`. Otherwise `current = pending; pending = NULL`, then the same three calls.

**Handover (gapless, no crossfade).** Done in the stream refill `FUN_100376e0`, which runs on the sound timer. When the current track's decoder hits EOF and the link is set, the refill copies the successor's first PCM into the **same** DirectSound buffer right after the tail. The successor inherits the fade/volume state (+0x1c8..+0x21c) and the DS buffer. It then sets `*(&playlist->current) = successor`, `playlist->pending = NULL`, and marks the old track finished. The DLL disposes of the old WaveSound internally, through the 0x7ee window message **[guess]**. With no successor, a looping track seeks to 0 (`ASI_stream_seek(stream, 0)`) and keeps playing seamlessly. A non-looping track zero-fills and stops.

**Resulting music model (exe + DLL):**
- `FUN_00536080(civ, era, withStems)` builds the list.
  - Optional era "stems": `sounds\build\<era>\<name>a.wav`, `b.wav`, … The count comes from the table at `0x72af08`, stride 0x1c. Only Ancient has them (7–10 stems).
  - Then 5 × `sounds\build\<era>\<culture>Full.mp3`, rotated to start at the player's culture. Names come from `0x72aef0` (`"Ancient\\AncNA"`, …, stride 0x1c, index era*5+culture) or the Fantasy table at `0x72b120`. A scenario/custom folder path comes from `FUN_0054c8c0`/`FUN_00536540`.
  - It then calls `QueueTrack(0)` and adds the object to volume channel 0.
- The first `FUN_00535d80` call plays. Later calls happen on game events (cities, units, workers, contact, exploration, era change; see 5.1) and from the main loop through `FUN_00535ea0`. Each queues `index+1`, wrapping into the 5 full tracks. If a queued track has not started yet, QueueTrack returns 0xf and the exe does not advance.
- So each track loops until the next is queued, then plays out and continues seamlessly.
- On music replacement the exe calls `old->FadeOutAndStop()` (0x28, 2000 ms) and keeps the object. Once `old->IsPlaying()==0` it unregisters the channel, runs `FUN_005fb100` (Stop and free paths) and calls `delete_sound`.
- `delete_sound(type 8)` with the timer running posts message 0x11. On the sound thread this deletes `current` and `pending` through window message 0x7ee (code 4), then deletes the playlist.
- Music Options off: `FUN_005f9480(0)` calls Stop (0x20) on type-8 items. Options on: `FUN_005f9380(0)` calls slot 0x10(obj+0x50), a no-op returning 1, then `FUN_005f9300(0, vol)`, which calls 0x8c, and finally Play (0x1c).

### 3.5 MP3 decoding and streaming (type-1 samples and playlist tracks)

- Startup (`FUN_1000b5d0`, Wave_Device init): `AIL_set_redist_directory(".\\redist\\win32")`, then `AIL_startup()`. Shutdown calls `AIL_shutdown()` (`FUN_1000bb50`). Miles is used **only** for file I/O helpers and the ASI MP3 decoder. Output goes through the DLL's own DirectSound code.
- WaveSound Load (`FUN_10033aa0` on engine = obj+0x70): if the path contains `"mp3"` or `"MP3"` (strstr anywhere in the path), it takes the MP3 path `FUN_100336f0`. Otherwise it parses RIFF WAVE with mmio (`fmt `, optional `smpl` loop points, `cue `, `data`). WAV data >128 KB is streamed through a 128 KB mmio buffer; smaller files are loaded whole.
- MP3 open (`FUN_10028af0`, decoder object 0x50 bytes at engine+0x13a0):
  - `AIL_file_read(path, 0)` reads the **whole file into memory**; `AIL_file_size` gives its size.
  - `RIB_find_file_provider("ASI codec", "Input file types", path)` selects `Mp3dec.asi`.
  - `RIB_request_interface` fetches "ASI codec" (1 entry) and "ASI stream" (0x19 entries: open/process/seek/close/attribute/set_preference and the attribute tokens).
  - `ASI_stream_open(this, read_cb=0x10001dd9, size)`; the callback serves bytes from the in-memory file.
  - `ASI_stream_set_preference` is called for Layer and the raw-source rate/width/channels.
  - Error codes: 8 = file unreadable, 0x2e = no ASI provider.
- The output format is **forced to 44100 Hz/16-bit/stereo** (`WAVEFORMATEX {1, 2, 44100, 176400, 4, 16}` written to engine+0x180). It is not queried from the decoder. All shipped MP3s are 44.1 kHz/128 kbps joint stereo.
- Decode (`FUN_10029020(nChunks, untilEOF)`) calls `ASI_stream_process` into 64 KB scratch (`AIL_mem_alloc_lock`) and appends each chunk to a PCM block list. A short read means EOF, unless looping, in which case `ASI_stream_seek(0)` is called. This runs under a global critical section (`0x100b4100`) plus a per-decoder one.
- Streaming (default): a DirectSound streaming buffer of **0x40000 bytes** (~1.49 s) is created with flags 0x10080. `FUN_10011120(buf, timerPeriod, 8)` sets the write window to 8 timer periods.
  - Refill runs every sound-timer tick (period 30 ms, `init_sound_timer` object, `timeSetEvent`).
  - When fewer than 10 decoded blocks are queued, the refill posts message **0x7f3** (wParam 5, lParam decoder) to the sound window, and the window thread decodes 5 more chunks. If the "post to window" flag (Wave_Device+0x1a4 bit 5) is clear, it uses an internal queue instead.
  - Fades step once per tick in a 0..65536 volume domain (`(v+1)*512` from 0..127).
- Full decode (WaveSound flag 0x400, which sets engine+0x5c bit 0x200): the whole MP3 is decoded at load into one static DirectSound buffer (flags 0x100e0). The exe uses 0x506 for the menu and credits music (Menu1.mp3 ≈ 268 s ≈ 47 MB PCM).

**Fade semantics** (WaveSound slot 0x34 `FUN_1003c2f0(target, start, ms)`; type 8 forwards):
- `target`/`start` are volumes 0..127 (stored as `(v+1)*512`). 0 means silence and **-1 means the current level at engine+0x1d8**: the SetVolume value, unless the software fade (0x10037136) moved it. All of the exe's ramps are on DirectSound sounds, where it is the SetVolume value.
- The fade runs from `start` to `target` over `ms` milliseconds, in steps of the 30 ms timer.
- It does not stop the sound. Fade-out-and-stop is a separate engine function (`FUN_10036500`), used by type-8 slot 0x28 with 2000 ms.
- Exe usage confirms it: `(0,-1,ms)` fades out and `(-1,0,ms)` fades in.

### 3.6 Units, and how the game options reach the DLL

* **Options.** "Main Volume", "Music Volume" and "SFX Volume" are each 0..127 (default 127,
  read by `FUN_00585b00`). They are applied in the exe:
  * channel 0 = `trunc(Music*Main/127)`;
  * channel 1 = `trunc(SFX*Main/127)` (`FUN_0054f540`, also the Preferences screen
    `FUN_00588610`).
* **Effective volume.** Every sound's effective volume is `own_volume * channel_volume / 127`,
  computed by the exe's proxy `SetVolume` (`FUN_005fa3c0`/`FUN_005fb250`). The DLL only ever
  receives the final 0..127 value:
  * slot 16 (+0x40) for samples and AMBs;
  * slot 35 (+0x8c) for the playlist.
* **On/off toggles.** "Sound effects on" (pref bit 2) and "music on" (pref bit 3) disable or
  enable the whole channel:
  * disable = `Unload` for samples and AMBs, `Stop` for the playlist;
  * enable = `Load(+0x50)` on every member.
* **DLL master volume.** Wave_Device slot 9 is never called, so the master is 127.
* **Volume → gain.** The original DLL uses two curves:
  * Software-mixed samples (all WAV SFX and all AMB notes): linear amplitude `(v+1)/128`, with
    `v == 0` → silence.
  * DirectSound-buffer sounds (all MP3 music): `1000*ln(v/127)` hundredths of a dB. That is an
    amplitude of `(v/127)^(10/(20/ln 10)) = (v/127)^1.1513`, i.e. close to linear.
  * For miniaudio, `ma_sound_set_volume(v/127.0f)` (or `(v+1)/128` for SFX) is faithful enough.
* **Pan.** -64..63 is a balance control, not constant-power. With gain G and pan p:
  * `d = G*p/63` (p > 0) or `G*p/64` (p < 0);
  * `L = min(G-d, 1)`, `R = min(G+d, 1)`.
  * The exe only sets non-zero pan on the random ambient sounds (`FUN_004d7ec0`:
    `rand()%127 - 63`). AMB voices ignore pan.
* **Pitch.** Signed cents, ratio `2^(c/1200)`, range ±1200.
  * The exe uses it for random ambient sounds (`rand()%1200 - 600`) and for wave proxies
    (`FUN_005facc0`, clamped to ±1200).
  * AMB notes get `rnd[sMin,sMax]` cents plus (key − unity) × 100.
  * In miniaudio this maps to `ma_sound_set_pitch(powf(2, c/1200.f))`.
* **Fades.** Linear in the 0..127 (×512) volume domain, advanced in 30 ms steps. Use a per-sound
  linear gain ramp (or `ma_sound_set_fade_in_milliseconds`, then a manual stop for
  fade-and-stop).
* **Timing granularity.** In the original, Play/Stop/IsPlaying changes become visible up to one
  30 ms tick late. The exe does not depend on this latency. It does depend on `IsPlaying`
  returning 1 for a looping or playing sound, and on `GetLengthMs` being accurate for one-shot
  sounds. For one-shots the exe computes "still playing" as
  `timeGetTime() - start < length` (`FUN_005fa8d0`).

## 4. AMB files and the AMB playback engine (lives in the DLL)

### 4.0 How the exe uses AMBs

* **Unit INI parsing** (`FUN_00404ab0`, the `[Sound Effects]` loop over the 19 animation names
  `BLANK`..`CAPTURE`) routes each value by `strstr(value, "amb")`:
  * **contains "amb"**: the path goes into a per-unit-type table at `+0x188[anim]`. Every unit
    *instance* then gets its own AMB proxy (`FUN_00402480`: `new 0x60`, `FUN_005fba60`,
    `slot 49 (+0xc4)(path, 1)` → `create_sound(...,5)` + Load, `AddToChannel(1)`,
    `FUN_005fb2e0(ms_per_frame)`).
  * **otherwise (a .wav)**: one type-1 wave proxy per unit *type* (`slot 36 (+0x90)(path, 0)` =
    `FUN_005fabb0`, `AddToChannel(1)`), stored in the unit type's `+0x17c[]` list. It is played
    with `Play` (`FUN_00405930`) and stopped with `IsPlaying` + `Stop` (`FUN_004059b0`).
  * So the type-5 loader only ever sees `.amb` files. It rejects RIFF/WAVE with error 8.
* **Animation start** (`FUN_004026a0`): stop the previous animation's sound (slot 8, +0x20).
  If the new AMB's `IsPlaying` (+0x5c) is 0, call `Play` (+0x1c).
* **Every animation frame** (`FUN_00402990`, `FUN_00402c80`, `FUN_00403330`): if the proxy is
  an AMB (`proxy+0x44 & 0x20`), call `slot 76 (+0x130)(frame_counter + 2)`. This forwards to
  the DLL's `SetExternalPosition`.
* **Unit destroyed**: the proxy dtor runs `delete_sound(inner)`.

Summary of the DLL side:
1. `.amb` playback lives entirely in sound.dll. A type-5 object is a MIDI sequencer subclass whose "instruments" are WAV samples built from the `prgm`/`kmap` chunks. It must be reimplemented.
2. The sequencer is advanced every ~30 ms by the DLL's multimedia timer, through Midi_Device slot 0x38. Unit animations normally run AMBs in sync mode: the position is `frame * ms_per_frame`, set by the exe through slot 0x130 and the fields +0x58/+0x5c. In that mode wall-clock time is not used.
3. A note-on starts one WAV with pitch offset `rand[min,max]` cents and volume `vel*seqVol/127 + rand[vmin,vmax]*seqVol/127` (clamped to 127). Note-off is ignored for all shipped files, and every shipped AMB loops.
4. Instruments are cached globally by kmap name across all AMB objects, so the first-loaded WAV for a name wins (83 names collide across the shipped files).
5. midiOut is never opened (the exe passes Midi_Device init flags 0) and nothing references `.mid`. Real MIDI and type-2 sounds are therefore unused in the shipped game.


All addresses are in sound.dll (base 0x10000000). "Slot" = vtable byte offset. All methods are `__thiscall`; "args" is the stack-argument byte count (the `ret N` value).

### 4.1 Class hierarchy

| class | vtable | ctor | size | notes |
|---|---|---|---|---|
| Sound base | 0x1005aae0 | FUN_1002bb80 / inline | 0x58 | +4 volume 0..127 (init 0x7f), +8 pan, +0x30, +0x34, +0x38 (init 1000), +0x3c channel index (written by the exe), +0x40 child sound ptr, +0x44 flags/type bits, +0x48/+0x4c list links, +0x50 name, +0x54 type id |
| Sequence base | 0x1005ae88 | FUN_1002e4d0 | 0x60 | adds byte +0x58 (init 1) and +0x5c (init 0); sets +0x44 \|= 8 |
| MIDI sound (create_sound type 2) | 0x1005a6a8 | FUN_1001f8a0 | 0x948 | sequencer: track container at +0x60 (FUN_1001d7b0), 16 channels × 0x4c at +0x250, 128 program ptrs at +0x744, tempo/time fields at +0x710..+0x740 |
| AMB sound (type 5) | 0x1005a000 | FUN_10003fb0 | 0xa60 | only slots 0 (dtor FUN_10004050) and 4 (Load = AMB loader FUN_10004200) differ from MIDI sound. +0x948 is a 256-byte copy of the path; +0xa48 is the HMMIO during load |
| Midi_Device | 0x1005a28c (base 0x1005a9e4) | inline in create_device | 0x4058 | see below |
| Instrument (global kmap cache entry) | none | FUN_1001af30 | 0x21c | [0] name, [1..128] per-key `Wave sound*`, +0x204/+0x208/+0x20c round-robin key range, +0x210 refcount, +0x214 flags, +0x218 release/fade ms (kmap trailer) |
| kmap temp object | 0x1005ae84 | FUN_1002df60 | 0x21c | per-key item ptrs [1..128], +0x204 name, +0x208 flags, +0x20c/+0x210 params, +0x218 trailer |
| Program (prgm) | none | FUN_1001d120 + fields | 0x34 | [0] num, [1] flags, [2] speedMax, [3] speedMin, [4] volMax, [5] volMin, [6] 0xFA, [7] name1, [9] varName, [0xc] Instrument* |
| Type 4 sound | 0x1005a1c0 (base 0x1005b178) | FUN_10006080 / FUN_1002f9b0 | 0xec | streamed PCM buffer-queue sound: slot 0x84 sets the format (4 args), slot 0x90 queues a buffer. **[guess]** voice-chat receive playback. The exe never creates type 4 |

Helper classes, all internal and never passed to the exe:

| vtable | what it is |
|---|---|
| 0x1005a19c / 0x1005a644 / 0x1005a668 / 0x1005a59c | chunk/track-transform objects (`chnl`, `trak`, `ctrl` chunks) |
| 0x1005a58c / 0x1005a590 / 0x1005a5c0 / 0x1005a638 | trivial helpers |
| 0x1005a68c | MIDI track (FUN_1001dc40/FUN_1001ebf0). Track fields: +0x2c data ptr, +0x30 running status, +0x38 flags, +0x48 channel, +0x58+key*4 held-note wave ptrs, +0x45c pitch offset (cents), +0x460 velocity offset |
| 0x1005a8b0 / 0x1005a8ac / 0x1005a914 | abstract device base classes |

None of the `ctrl`/`trak`/`chnl` chunks appear in any shipped `.amb`.

### 4.2 Fields the exe writes directly on the DLL AMB object

- **+0x3c** (dword): wave-device channel index 0..15, or 0x10 for none. Written by exe FUN_005f9200/FUN_005f9260.
- **+0x58** (byte, ctor value 1):
  - **bit0** = resolve sample names relative to the `.amb`'s directory. The loader prefixes `dir(amb_path)` (everything up to and including the last `\`) onto each prgm name1 and kmap WAV name. If the stored name contains a `\`, the part from its last `\` is appended, which gives a doubled backslash. When the bit is clear, names are opened as given, i.e. relative to the CWD. The exe sets this bit in its AMB proxy Load (`FUN_005fbad0`) before Load; the DLL method FUN_1002ee30 does the same. Both also recurse into +0x40.
  - **bit1** = externally clocked (animation-synced) mode, set by the exe's AMB proxy Load (`FUN_005fbad0`) after Load.
- **+0x5c** (dword): ms per external tick, i.e. ms per animation frame. The exe computes it as `*(u32*)(flc+0x6c) / *(u16*)(flc+0x62)`. Only used when bit1 is set.
- **+0x40** (read by the exe): the child pointer is NULL for AMB.

### 4.3 AMB / MIDI sound vtable `0x1005a000` (78 slots)

`args` = stack bytes. Return codes are SNDERR values (0 = ok; seen: 3 = no midi device, 8 = file error, 0xa = bad arg, 0xb = unsupported, 0xd, 0xe = already playing, 0x13 = no device, 0x14 = not playing/none, 0x22 = queue full, 0x24 = not found, 0x29 = end of track, 0x2f = not supported).

| slot | off | addr | args | purpose (exe use in **bold**) |
|---|---|---|---|---|
| 0 | 0x00 | 10004050 | 4 | scalar deleting dtor(flags). Frees trak list, programs, instrument refs |
| 1 | 0x04 | 10005de0 | 4 | set fade/ramp ms on the track container (FUN_1001ea50, in timer-tick units). Base default 1000 |
| 2 | 0x08 | 10005680 | 4 | set +0x38 (nonzero) |
| 3 | 0x0c | 1002c180 | 4 | returns 0xb (unsupported) |
| 4 | 0x10 | 10004200 | 4 | **Load(const char* path)**: the AMB loader, see below. Returns 0 or 8/0x12 |
| 5 | 0x14 | 10020880 | 0 | **Release**: posts Midi_Device cmd 3 (stop, then delete via WM 0x7EF on the sound window). The object is deleted asynchronously |
| 6 | 0x18 | 10021150 | 4 | returns 0x14 or 0xa (stub) |
| 7 | 0x1c | 10020fe0 | 0 | **Play**: returns 0xe if already playing. Otherwise: rewind tracks, frame [0x740] = 0, +0x214 \|= 4, start time = timeGetTime(), post cmd 1 (start) |
| 8 | 0x20 | 100212a0 | 0 | **Stop**: returns 0x14 unless loaded. Posts cmd 2 (stop) |
| 9 | 0x24 | 1002c410 | 4 | slot1(ms), then slot 0x28 (fade-out-and-stop helper) |
| 10 | 0x28 | 100212e0 | 0 | stop-at-end / stop request: if playing, +0xac \|= 0xc and post cmd 2 |
| 11 | 0x2c | 1002c4a0 | 4 | slot 0x54(x), then slot 0x28 |
| 12 | 0x30 | 1002c440 | 0 | forwards to child (+0x40) slot 0x30, else 0x13 |
| 13 | 0x34 | 1002c470 | 12 | forwards to child slot 0x34(a,b,c) |
| 14 | 0x38 | 1002c2a0 | 0 | forwards to child slot 0x38, else 0x14 |
| 15 | 0x3c | 10005a70 | 0 | returns 0 |
| 16 | 0x40 | 10021350 | 4 | **SetVolume(int 0..127)**: clamps, sets +4 and seqVol [0x730]. Affects notes started afterwards (and CC7 refreshes) |
| 17 | 0x44 | 10021750 | 4 | **SetPan(int -64..63)**: clamps, stores +8, forwards to child. The note-on code does not read it, so pan is effectively ignored for AMB voices (guess from the code) |
| 18 | 0x48 | 10005dc0 | 4 | **Set "active" bit** (+0xac bit1 = arg&1). Play/Stop set and clear it themselves, so the exe's 0x48(1) has no further effect |
| 19 | 0x4c | 1002c330 | 4 | set +0x34, forward |
| 20 | 0x50 | 1002bd80 | 4 | SetType(id): sets +0x54 and the +0x44 type bits (1 → 4, 2 → 8, 4 → 0x10, 5 → 0x28, 6 → 0x100, 7 → 0x80) |
| 21 | 0x54 | 1002c3a0 | 4 | set +0x38, forward |
| 22 | 0x58 | 10005e10 | 0 | get +0xac bit1 |
| 23 | 0x5c | 10005e30 | 0 | **IsPlaying**: 1 if ((+0xac & 0x20) and !(+0xac & 8)) or (+0x214 & 8) |
| 24 | 0x60 | 100056b0 | 0 | **IsLoaded/Busy** (+0x44 bit0). The exe refuses to reload if nonzero |
| 25 | 0x64 | 100056d0 | 0 | next in DLL list (+0x4c) |
| 26 | 0x68 | 100056f0 | 0 | prev in DLL list (+0x48) |
| 27 | 0x6c | 10005a90 | 4 | returns 0xb |
| 28 | 0x70 | 10005ab0 | 0 | returns 0 (capability flags) |
| 29 | 0x74 | 10021770 | 0 | current tick (+0x71c) |
| 30 | 0x78 | 10005710 | 0 | **GetType** (+0x54; 5 for AMB) |
| 31 | 0x7c | 10005e60 | 0 | add to global playing-sequence list DAT_100b4078; +0x214 \|= 2 |
| 32 | 0x80 | 10005f10 | 0 | remove from that list |
| 33 | 0x84 | 100222e0 | 4 | SetTempo(bpm): [0x718] = bpm, ms_per_tick [0x728] = 1000/(ppq*bpm/60) |
| 34–44 | 0x88–0xb0 | 10024a30 … 10024310 | 4/8 | interactive-music API: track mute/unmute, segment/marker select (cmd 7), per-track ops (cmds 8–12). Unused for AMB **[guess]** |
| 45 | 0xb4 | 10005fa0 | 0 | track count |
| 46 | 0xb8 | 10022640 | 0 | OnFinished: rewind container, frame [0x740] = 0, clear +0x214 bits 3/4. Called on WM 0x7EC. There is no callback into the exe |
| 47–53 | 0xbc–0xd4 | 1002ed90, 1002eff0, 1002efb0, 1002f0e0, 100213c0, 100213a0, 100216e0 | 8/0/8/4/8/12/4 | misc: 0xbc SetName(name, syncFlag→+0x58 bit1), 0xc0 create child type-2 and load stored name, the rest are program/channel setters (not used by the exe on AMB; guess) |
| 54 | 0xd8 | 10022720 | 4 | register kmap → global Instrument cache and link programs |
| 55–77 | 0xdc–0x134 | … | — | further sequencer API (program/channel accessors, FUN_10025100 = set channel program, ...). The relevant ones follow |
| 75 | 0x12c | 10006010 | 0 | get +0x73c (key signature value) |
| 76 | 0x130 | 10006030 | 4 | **SetExternalPosition(frame)**: `if (+0x58 & 2) [0x740] = frame`. The exe calls it once per animation frame with (frame counter + 2) |
| 77 | 0x134 | 10006060 | 0 | **GetExternalPosition** → [0x740] |

### 4.4 `.amb` file format (byte level)

A sequence of chunks, then a standard SMF. No RIFF wrapper. Integers in the chunks are little-endian; the MIDI part is big-endian as usual. Chunk = 4-byte ASCII tag + u32 LE size + payload.

The DLL ignores the size except as noted below. It reads fields sequentially, and the stream position (not the size) decides where the next tag is. That is why GalleyAttack.amb, whose kmap sizes are wrong, still loads. Reading stops at the tag `MThd`; the loader seeks back 4 bytes and hands off to the SMF parser. Any unknown tag (including `RIFF`) aborts the load with error 8.

**prgm**: `u32 size`.
- If `size == 0x1c` (short form, unused in Civ3): `u32 nameLen; i32 num, flags, sMax, sMin, vMax, vMin; char name[nameLen]`. Then flags = (flags & ~8) | 0x10.
- Otherwise (long form, used by all 1498 shipped prgm chunks): `i32 num, flags, sMax, sMin, vMax, vMin, f6; char name1[] NUL-terminated`.
- Then, if `size > 0x1c + strlen(name1)+1`, `char varName[]` NUL-terminated.
- `num` must be < 128.
- Fields:
  - `flags`: bit0 = random pitch, bit1 = random volume, bit3 = note-off releases the sample, bit4 = no key transposition.
  - `sMax/sMin` = pitch offset range in **cents** (shipped: mostly −200..200).
  - `vMax/vMin` = volume range in 0..127 units (shipped: mostly 75..127; some typos like 1237, which clamp).
  - `f6` is always 250 and unused.
  - `name1` is stored but not used for playback.
  - `varName` links to a kmap name.
  - Shipped flags values: 3 (1232), 1 (115), 0 (85), 2 (66).

**kmap**: `u32 size; u32 flags; u32 p1; u32 p2; char name[]; u32 count;` then `u32 itemSize` if (flags & 6). Then up to `count` items, stopping early once the bytes consumed reach size; the count dword is not counted. Each item is:
- if flags & 6: `itemSize` bytes = `u32 hiKey, u32 loKey, u32 voices`;
- else: `u32 a, b` (key range, voices = 1);
- followed by `char wavName[]` NUL-terminated.

Then, if more than 3 bytes of `size` remain by that count, `u32 trailer`: the release/fade time in ms, always 250.
- All shipped kmaps: flags = 2, p1 = p2 = 0, count = 1 (8 kmaps have count 0), itemSize = 12, item = {127, 0, 1}, i.e. the WAV covers all keys with one voice.
- kmap flags: bit0 = round-robin key cycling over [min(p1,p2)..max(p1,p2)] (FUN_1001b1d0/FUN_1001b190), bit3 = ignore velocity in the volume formula.

**glbl**: `u32 size; u32 recSize; recSize bytes: { u32 markerRecSize; u32 markerCount; u32 endMode; }`, then `markerCount × markerRecSize` bytes of marker/segment records (FUN_10023100; count is 0 in every file).
- `endMode` low byte: bit0 = loop (+0x214 = 0x200), else bit1 → 0x400, else bit2 → 0x800 (stop and remove at end).
- Every shipped file has `0x24, 0, 0xCDCDCDCD` (uninitialised debug fill), so bit0 is set and every AMB loops. The MIDI ctor default is also 0x200.

**ctrl / trak / chnl**: supported by the loader (track transforms, per-track offsets, channel settings) but absent from all 419 shipped files.

**MIDI part**: SMF format 1, division 480 PPQ in every shipped file.
- Track 0: track name "Seq-1", SMPTE offset, time signature, tempo (usually 1,000,000 µs/qn; 70 files 705,882).
- One track per sample sound (1–12 of them), each with:
  - track name meta;
  - `Bn 20 00` (CC32; some files also have CC0 = 56);
  - `Cn prog` (program change, prog = prgm num);
  - one note-on (key 60, 62, 64, ... velocity 64 or 68);
  - a note-off;
  - end of track.
- Each track uses its own channel n.

**Worked example:** `Conquests/Art/Units/Crusader/CrusaderRun.amb` (first bytes).

```
0000 'prgm' 2b000000  num=1 flags=3 sMax=150 sMin=-150 vMax=127 vMin=75 f6=250
0024      "Vox\0" "CrusRunVox\0"                      ; name1, varName
0033 'prgm' 2f000000  num=2 flags=3 200 -200 127 75 250 "Foot1\0" "CrusRunFoot1\0"
...  'prgm' 33000000  num=4 flags=0 0 0 0 0 250 "Clothes\0" "CrusRunClothes\0"
00dc 'kmap' 24000000  flags=2 p1=0 p2=0 "CrusAttkVox\0" count=0 itemSize=12 trailer=250
0108 'kmap' 46000000  flags=2 0 0 "CrusRunFoot1\0" count=1 itemSize=12
                      item{hi=127 lo=0 voices=1} "CrusaderRunFoot1.wav\0" trailer=250
...  (kmaps for CrusRunVox, CrusRunFoot2, CrusRunClothes)
0240 'glbl' 10000000  recSize=12 {0x24, 0, 0xCDCDCDCD}   ; endMode bit0 set -> loop
0258 'MThd' 00000006  format 1, 5 tracks, division 480
     'MTrk' track 0: "Seq-1", SMPTE offset, time sig, tempo
     'MTrk' x4: name, CC32=0, ProgramChange(num), NoteOn(key, vel 64), NoteOff, EOT
```

Note the kmap named `CrusAttkVox` with no items. The program `CrusRunVox` therefore has no
instrument unless another AMB already registered a kmap called `CrusRunVox` (the global cache by
name, 4.5). The `count` dword is not included in the DLL's "bytes used" bookkeeping. That is why
`size - used` is 8 here and the 4-byte trailer is still read.

### 4.5 Loader semantics (`FUN_10004200`)

1. Copies the path into +0x948 and opens it with `mmioOpenA(path, NULL, MMIO_READ)`. On failure it returns 8.
2. For each prgm it creates a Program at `programs[num]`. If an Instrument named `varName` already exists in the **global** cache DAT_100b4060, the program is linked to it immediately and the instrument refcount (+0x210) is incremented.
3. For each kmap, if no global Instrument with that name exists, its items are collected. Slot 0xd8 (FUN_10022720) then either reuses the existing global Instrument with the same name (case-sensitive) or creates one:
   - For each item it creates a Wave sound (type-1 class, `new 0x1450`, FUN_1003b990(hwnd)) per voice, flagged +0x1424 \|= 1.
   - It loads the WAV with slot 0x10, calls slot 0x04(trailer ms), and maps keys lo..hi to it.
   - It then links every Program whose varName matches.
   - FUN_100208e0 frees instruments with refcount < 1 that are not playing.
   - Consequence: **the first AMB loaded with a given kmap name decides the WAV for that name** for as long as the instrument stays alive. "Foot 1" maps to 50 different WAVs across the shipped files, and 83 names collide in total. A missing WAV leaves the key slot NULL, so that note is silent: 79 references are truly missing, and 23 differ only in case, which matters on Linux.
4. At `MThd`, the SMF parser (FUN_10020760) builds tracks. Then the trak records are applied and glbl markers are bound to tracks.
5. WAV root key: the WAV loader (FUN_10033aa0) reads the `smpl` chunk's dwMIDIUnityNote, or uses 60 if there is no `smpl` chunk. It also reads the first smpl loop. 840 of 1177 unit WAVs have a `smpl` chunk whose unity note equals the AMB key, so there is usually no transposition. WAVs without `smpl` get (key − 60) semitones. All shipped unit WAVs are 22050 Hz mono 16-bit PCM (4 are 44100 Hz).

### 4.6 Playback engine

**Clock**
- `init_sound_timer` creates the timer object (FUN_10008a90). Its period [0] is 30 ms; it also holds a default mix format of 44100 Hz/16-bit/stereo.
- The timer uses `timeSetEvent(30, wPeriodMin, cb, …, TIME_PERIODIC)` on the winmm timer thread, under critical section DAT_100b3a08.
- The callback FUN_10008f70 measures dt = timeGetTime() − last, skipping the tick if dt < period−7. For each registered device it calls `slot 0x44(dt)` (Midi_Device: accumulate +0x34) and then `slot 0x38()` (tick).

**Commands**
- Play/Stop/Release post commands into Midi_Device's 4096-entry ring buffer (+0x50, read index +0x4050, write index +0x4054; FUN_1000a340). Each tick, FUN_1000a7c0 drains it:
  - 1 = start: add to the active list +0x40, +0xac \|= 0x20.
  - 2 = stop.
  - 3/4 = stop, then post WM 0x7EF to the sound window to delete the object on the window thread.
  - 7–12 = interactive-music operations.
- Then every active sequence with +0xac & 0x20 is advanced by the accumulated ms (FUN_1001fcc0).

**Advance(dt)** (FUN_1001fcc0)
- Normal mode: `pos_ms (+0x720, double) += dt`.
- Sync mode (+0x58 bit1): `target = (double)[+0x5c] * (double)[0x740]`.
  - If `target < pos_ms` (the frame counter went backwards, i.e. the animation restarted), the "end reached" path runs immediately.
  - Otherwise `pos_ms = target`, ignoring dt.
- `tick = (int)(pos_ms / ms_per_tick + 0.5)`.
- For each track, events are dispatched while `eventTick * ms_per_tick < pos_ms`, at most 10 per track per call.
- `ms_per_tick = 1000 / (ppq * bpm / 60)`, with `bpm = (int)(60e6 / µs_per_qn)` truncated (60 or 85 for the shipped files). The default before the tempo event is 120 bpm at
  division 120.

**End reached** (no track has events left, or sync rewind), when +0xac & 0xc == 0 and !(+0x214 & 0x400):
- If loop (0x200): call slot 0xb8 (frame [0x740] = 0), rewind all tracks, pos = tick = 0.
- If 0x800: Stop, unlist, rewind.
- In sync mode, if the AMB is shorter than the animation, the frame value set after the rewind makes all of the AMB's notes fire on the next tick. That is a corner case, but faithful.

**Events** (FUN_10020c70)
- Supported: 0x9n note-on (velocity 0 = note-off), 0x8n note-off, 0xBn CC, 0xCn program change (stored at channel+0xc), 0xEn (consumes 1 byte, otherwise ignored), and meta events: 0x2F end of track, 0x51 tempo (→ slot 0x84), 0x59 key signature.
- 0xAn/0xDn return an error. SysEx is not handled.
- CC7 → channel volume (channel+4, default 127). It also re-applies volume to held voices: `vol = (voiceVel*cc7>>7)*seqVol>>7`.
- CC10 → channel pan (channel+0x10, default 64). All other CCs are ignored.

**Note-on** (FUN_100219c0), when Midi_Device's HMIDIOUT (+0x3c) is NULL, which is always the case in the shipped game:
- `P = programs[channel.program]`, `I = P->instrument`. If either is missing, or the key is already held (with P.flags & 8), the note is ignored.
- `key = noteKey`, replaced by the round-robin key if I.flags & 1. `W = I->slot[key & 0x7f]`; NULL → silent.
- If W is playing and it has more than one voice, the first idle copy is used. If all copies are busy, the primary is used again.
- `cents = (P.flags&1 ? sMin + rnd(sMax−sMin) : 0)`, plus `(key − W.unityNote)*100 + track.pitchOfs` unless P.flags & 0x10. Then `W->SetPitch(cents)` (slot 0x9c):
  - It is clamped/wrapped to ±1200 (`cents % 1200` if out of range) and converted through a per-semitone table to a frequency ratio of ≈ 2^(cents/1200).
  - `rnd(n)` uses an LCG: `s = s*0x19660D + 0x3C6EF35F; return ((s>>16) * (n & 0xFFFF)) >> 16`, which is uniform over [0, n). The seed is the global DAT_100b4058.
- `base = channel.cc7` (127). If !(I.flags & 8) (always, in Civ3): `base = ((vel + track.velOfs) * cc7 / 127) * seqVol / 127`.
- If P.flags & 2: `vol = base + (vMin + rnd(vMax−vMin)) * seqVol / 127`, else `vol = base`. The result is clamped to 0..127 by the wave's SetVolume.
  - Shipped data: vel = 64, so at seqVol = 127 the sum always clips to 127. Volume randomization only becomes audible when seqVol is lower.
  - Programs without bit1 play at about half volume (64·seqVol/127).
- Pan = channel.cc10 − 63, which is +1 by default (essentially centre). It is set on the wave or voice, and then the volume.
- W is appended to Wave_Device's start/mix list (+0x1c8) unless it is already there (flag 0x40 at W+0xc8). If the same wave object is already sounding (no free voice), the call only updates pitch/volume. **[guess]** it does not restart.

**Note-off** (FUN_10021e90): only if P.flags & 8, which no shipped prgm uses. It releases the held wave with a fade of I.trailer ms (250) (FUN_10036500), or Stop. Otherwise samples always play to their end; the AMB editor README confirms that the duration does not cut sounds.

**Stop** (cmd 2 → FUN_10021180): stops the instrument waves of programs 0..126 (FUN_1001b010 → Wave_Device stop mode 5), but **not in sync mode** (bit1), where already-triggered WAVs finish naturally. Then it clears the flags and posts WM 0x7EC (FUN_10020f60). The window proc FUN_10029740 calls slot 0xb8, which only resets internal state. There is **no notification into the exe** for AMB/MIDI; the exe polls slot 0x5c. Because instruments are shared by name, stopping one AMB also stops another AMB's voices that use the same instrument.

**delete_sound** on an AMB (+0x44 & 0x20): if the Midi_Device and the timer are running, it decrements each linked instrument's refcount and posts cmd 4 (asynchronous delete). Otherwise it deletes immediately.

### 4.7 Reimplementation notes for AMB (miniaudio)

- **Parsing**: parse `.amb` sequentially, exactly as above. Ignore chunk sizes except for the prgm varName test and the kmap item-loop/trailer tests; `ambdll.py` in the scratchpad mirrors this and parses all 419 shipped files. Treat an unknown tag as a load failure.
- **Model**: an AMB is a list of (startTick, program) note-ons, one per track, plus a loop flag. Map program → kmap name → WAV path (case-insensitive lookup in the AMB's directory). Keep each WAV's unity note (from `smpl`, default 60).
- **Clock**: run a 30 ms (or finer) scheduler.
  - Normal mode: position += dt.
  - Sync mode: position = msPerFrame × lastFrameValue (from slot 0x130), with rewind when it decreases.
  - Fire notes when `tick*msPerTick < position`, and rewind when all tracks have ended (loop).
- **Per note**:
  - pitch = 2^((rnd[sMin,sMax] + 100*(key−unity))/1200), applied as `ma_sound_set_pitch` (resampling).
  - gain = min(127, base + rnd[vMin,vMax]·seqVol/127)/128, linear amplitude.
  - pan is centre.
  - Play the sample to its end and ignore note-off. Each note is a one-shot voice.
- **Optional bug-compatibility**: sharing instruments globally by kmap name (wrong WAV for colliding names) and retriggering a single voice. Recommend not replicating this; key the cache by resolved path.
- **Stop**: in sync mode let triggered voices finish; otherwise cut them.

## 5. Music: what lives where

**Exe side (stays as recompiled):** the music policy. That is which tracks, their order, when
to advance, fades around diplomacy and movies, and the on/off option.

**DLL side (must be reimplemented):**
* the type-8 playlist container: QueueTrack, Play, Stop, Fade, FadeOutAndStop, IsPlaying, gapless
  handover (3.4);
* type-1 MP3 playback for menu, credits and diplomacy music: loop, fades, streaming (3.3 and
  3.5).

Neither side crossfades. The only overlap is a fade-out of the old playlist and the fade-in of a
diplomacy track.

### 5.1 In-game soundtrack (exe `FUN_00536080` = C3X `initialize_map_music(civ, era, withStems)`)

1. **Replace the old playlist.** If a playlist exists, `RemoveFromChannel` it, call its slot 10
   (+0x28) **FadeOutAndStop** (2 s), and keep it in `DAT_00a52164` until it has stopped.
2. If music is off (`DAT_00a52678 & 8 == 0`), stop here.
3. **Create the playlist.** `create_sound(&DAT_00a52160, NULL, 8)`.
4. **Fill `tracks[]`.** Each entry is added by the exe inline `FUN_005fb0a0`, and every path
   goes through the exe resolver `FUN_00598580(path, 1)` (Conquests → PTW → base folders).
   * The name table is at `0x0072aef0`, `[era 0..3][culture 0..4]`, stride 0x1c, with the
     segment count at +0x18. The cultures are NA, EC, GR, ME, OR.
     * Era 0: `Ancient\Anc??`, with 7/9/9/10/5 stems.
     * Era 1: `Middle Ages\Mid??` (0 stems). Era 2: `IndModern\Ind??` (0 stems).
     * Era 3: `IndModern\Techno Mix`, `Misc\Nightengale`, `IndModern\Stars`, `Misc\Modern`,
       `IndModern\Smash`.
     * The fantasy ruleset (`DAT_009c4180 == 1`) uses `Fantasy\...` at `0x0072b120`.
     * Scenarios can supply a custom list (`FUN_00536540`).
   * When `withStems` is set, the exe first adds `sounds\build\` + name + `'a'+i` + `.wav` for each
     stem (Ancient era only).
   * Then it adds 5 × `sounds\build\` + name + `Full.mp3`. The cultures come from
     `int order[4][5]` at `0x0072aea0` (`{3,2,4,0,1}, {3,1,4,2,0}, {3,2,4,0,1}, {3,2,0,1,4}`),
     starting at the player's culture and wrapping around.
5. **Start.** Call `QueueTrack(0)` (+0x84), then `AddToChannel(0)`. The latter sets `+0x3c = 0`
   and calls `SetMusicVolume` (+0x8c) with the music channel volume.

**Advancing.** `FUN_00535d80` is called from the game events below and from the main-loop poll
`FUN_00535ea0`. It does the following:
* If the previous playlist's `IsPlaying` (+0x5c) is 0, it frees it: RemoveFromChannel,
  `FUN_005fb100` (Stop, then free `tracks[]`), `delete_sound`.
* **First call** (index -1): `Play` (+0x1c), which starts the queued track 0.
* **Later calls:** `QueueTrack(next)`, with `next = cur+1`, wrapping from `stems+5` back to
  `stems`, so the stems play once and the five Full tracks then cycle. A custom list cycles
  through all entries.
* If QueueTrack returns non-zero (0xf = a track is already pending), the index does not
  advance.
* `FUN_00535ea0` calls it when slot 34 (+0x88) returns 0, which is **always** the case:
  * in the default list, only once the index is past the stems, and only if the era has stems;
  * in a custom list, every 10th poll.
  * So in the Full-track phase of the Ancient era, the main loop keeps the next track queued at
    all times.
  * In the other eras (no stems), the current Full track loops until the next game event
    queues another one.

**The build-up.** The stems are 6.67 s loops that get fuller (`AncECa.wav` to `AncECi.wav`
average -26.4 dB rising to -13.5 dB), and only game events step through them, so the Ancient
music grows with what the player does. Each event queues at most one stem, and events while a
stem is pending are dropped (QueueTrack's 0xf), so the music steps up at most once per loop.
The events, all for the human player only (`DAT_009fd4bc`):

| event | call site |
|---|---|
| game start: the first call, which plays | `FUN_004f61b0` (main-loop entry), before the loop |
| a city finishes a unit | `0x004b8ba0` City_spawn_unit_if_done |
| a city finishes a building | `0x004b9270` City_add_building_if_done |
| founding a city, building a road | `0x004daa70` Main_Screen_Form_issue_command (Build_City, Build_Road) |
| irrigating | `FUN_004d8fb0` (Irrigate command) |
| first contact with a civ | `0x00501cd0` Leader_make_contact |
| entering a tribal village | `FUN_0055c6b0`, from Unit_move when the tile has a goody hut (tile slot 15) |
| the 35th, 55th and 75th tile explored (leader `+0xa8`) | `0x0055b1a0` Leader_reveal_tile |
| the next research taken from the queue after a discovery **[guess]** | `FUN_005625d0`, from Leader_unlock_technology |
| entering a new era: rebuilds the list with stems, then plays | `0x0055e190` Leader_enter_new_era |
| loading a save: the list is rebuilt **without** stems | `FUN_005920e0`, from do_load_game `0x00592d90` |

A loaded game therefore has no build-up, and neither does any era after Ancient, which has no
stems.

**What the DLL does with that** (3.4):
* The current track **loops** until a successor is queued.
* Queuing clears the current track's loop flag. The current track then plays to its end, and
  the successor continues **gaplessly in the same DirectSound buffer**.
* There is no crossfade and no end-of-track callback.

### 5.2 Other music events

| event | exe | DLL calls |
|---|---|---|
| Music option off / on | `FUN_00588ec0` | off: channel 0 disable → playlist `Stop` (+0x20). On: channel enable → playlist slot 4 (+0x10)(NULL), a harmless no-op returning 1. Then SetMusicVolume and `Play`, or a rebuild via `FUN_00536080`. |
| Bink movie | `FUN_004e26a0`, `FUN_004e2820` | Playlist `Fade(0,-1,2000)` (+0x34, fade to silence, keeps playing), movie, then `Fade(-1,0,2000)` (fade back in). Some paths `Stop` (+0x20) instead. |
| Diplomacy screen opens | `FUN_00505bb0` | Playlist `Fade(0,-1,3000)`. The diplomacy track (wave proxy `0x00a50018`) is loaded with `FUN_005fabb0(path, 0x102)` (loop + own DS buffer). It is added to channel 0 if `IsLoaded` (+0x60). Then `Ramp(-1,0,1500)` (+0x34, fade in) and `Play`. |
| Diplomacy screen closes | `FUN_00505da0` | Playlist `Fade(-1,0,2000)`. Diplomacy track `FUN_005fa500(2000)` = slot 1 (+0x04) SetFadeTime(2000) + slot 10 (+0x28) StartFade, i.e. fade out over 2 s, then stop. |
| Main menu / credits | `FUN_00537540` loads them; they are stopped at `0x004f1828`, `0x0054fa84`, `0x005504d9`, `0x00550595` | Type-1 MP3 (`Sounds\menu\menu1.mp3`, `sounds\Credit Music mix.mp3`), flags 0x506 (loop, own DS buffer, decode the whole file at load). Stopped with `FUN_005fa500(2000)`. |

**Diplomacy track choice:** `Sounds\Diplomusic\Dip<C><Early|Late><War|Peace>.mp3`.
* C is the other civ's culture group: NA, EC, GR, ME, AS.
* The late tables use `Eu` for both EC and GR.
* Early means the player's era is < 2.
* The pointer tables are at `0x0072b1b0` (EarlyWar), `0x0072b1c4` (EarlyPeace), `0x0072b1d8`
  (LateWar) and `0x0072b1ec` (LatePeace).

## 6. MIDI and wave-in: not used in normal play

* **MIDI.** The Midi_Device is created and initialised with flags 0, so `midiOutOpen` is never
  called. No INI, exe string or code path references `.mid`/`.rmi`. The handful of `.mid` files
  under `Art/Units` (Crusader, Guerilla, Parasaur) are authoring leftovers.
  * The MIDI sound class (type 2) is reachable only through AMB/MIDI proxy slot 48 (+0xc0)
    (`FUN_005fb7d0`) and MIDI proxy Load (`FUN_005fb740`). The exe never instantiates the MIDI
    proxy class, and no game code calls +0xc0.
  * **The Midi_Device still matters:** it is the AMB sequencer's clock and command queue, and
    `create_sound` types 2 and 5 return 3 without it.
* **Wave-in / voice chat.**
  * `Dll_Wave_In_Device` is created only when the init flags contain 8. Both init calls pass 2,
    so it never is.
  * The type-6 ("Voice Rx") and type-7 ("Voice Tx") LPC-10 voice stack is dead code in this
    build. The voice-manager global `0x00cccbc0` is never set, and multiplayer voice uses
    DirectPlay Voice (exe strings "DirectVoice error: half duplex", "Voice Quality").
  * `WaveInDeviceMgr::call_back` (export 12) is not imported by the exe.
  * All of this can be stubbed.

### 6.1 Midi_Device (vtable `0x1005a28c`, 25 slots; object 0x4058 bytes; global `DAT_100b3a94`)

`create_device(Midi_Device** out, ulong unused)` (cdecl) returns 0xc if one already exists. `delete_device()` calls slot 0(1).

Fields:
- +0x24: bit0 = paused.
- +0x2c: timer object.
- +0x30: param, default 15 (meaning unknown).
- +0x34: accumulated ms.
- +0x3c: HMIDIOUT.
- +0x40/+0x44/+0x48/+0x4c: active-sequence list (head, tail, iterator, count).
- +0x50: 4096-entry command ring buffer.

| slot | off | addr | args | purpose |
|---|---|---|---|---|
| 0 | 0x00 | 10009d70 | 4 | scalar deleting dtor |
| 1 | 0x04 | 1000a780 | 4 | returns 0 |
| 2 | 0x08 | 1000a7a0 | 0 | returns 0 |
| 3 | 0x0c | 1000b100 | 0 | clear timer ptr (+0x2c) |
| 4 | 0x10 | 10009e90 | 8 | **Initialize(HWND, flags)**: if flags & 2, `midiOutOpen(MIDI_MAPPER)` (error 7 on failure). Registers with the timer. The exe passes flags 0 (FUN_005f9c50 with init flags 2: 0x100 not set), so **midiOut is never opened** |
| 5 | 0x14 | 10009f30 | 0 | **Shutdown**: unregister from timer, delete all playing sequences, midiOutClose, free the global instrument cache |
| 6–9 | 0x18–0x24 | 1000a1c0, 1000a200, 1000a1e0, 1000a220 | 0/4/12/4 | stubs (0x2f / no-op) |
| 10–13 | 0x28–0x34 | 1002afa0, 1002afc0, 1002afe0, 1002b000 | 0/4/4/0 | base stubs (return 0) |
| 14 | 0x38 | 1000a150 | 0 | Tick: drain the command queue, advance active sequences by +0x34, reset it |
| 15 | 0x3c | 1000b120 | 4 | set +0x30 |
| 16 | 0x40 | 1000b140 | 0 | get +0x30 |
| 17 | 0x44 | 1000b0a0 | 4 | add elapsed ms |
| 18 | 0x48 | 1000b0c0 | 0 | get elapsed |
| 19 | 0x4c | 1000a240 | 0 | unregister from timer |
| 20 | 0x50 | 1000a270 | 0 | register with the timer and start it (FUN_10008d80) |
| 21 | 0x54 | 1000b0e0 | 0 | reset elapsed |
| 22 | 0x58 | 1000a300 | 0 | **Resume** (if paused: re-register and start, clear bit0, DAT_100b3a34 &= ~2) |
| 23 | 0x5c | 1000a2b0 | 0 | Pause (unregister from timer, FUN_100296b0(0x100b3a30) **[guess]** (flush the internal message queue), DAT_100b3a34 \|= 2 so deletes are deferred, set bit0) |
| 24 | 0x60 | 1000b160 | 0 | **IsPaused** (bit0 of +0x24) |

midiOut usage: only `midiOutShortMsg` for note-on/off when HMIDIOUT is open (FUN_100219c0/FUN_10021e90). That never happens in the shipped game. The MIDI sound class (type 2, slot 4 = FUN_10020690 → SMF loader FUN_1001dc40) still sequences `.mid` files, but without midiOut and without prgm/kmap chunks no program has an instrument, so they would be silent. No INI or exe string references `.mid`/`.rmi`; the few `.mid` files under Art/Units are leftovers. **Conclusion: MIDI is unused. Midi_Device matters only as the AMB sequencer clock and command queue, and create_sound type 2/5 refuse to work (return 3) unless it exists.**

### 6.2 Voice stack (types 4, 6, 7 and Wave_In_Device), for completeness

| type | vtable | ctor / size | what | used by exe? |
|---|---|---|---|---|
| 4 | 0x1005a1c0 (39 slots) | `FUN_10006080` / 0xec | app-fed PCM stream. Slot 0x84(info, info2, WAVEFORMATEX*) configures; 0x8c(size) returns an MMIOINFO memory buffer to fill; 0x90 submits; 0x88(arg) starts | no (never created) |
| 6 "Voice Rx" | 0x1005b450 (38 slots) | `FUN_10030f00` / 0xe8 | voice playback. 0x84(id, WAVEFORMATEX* or NULL = 8 kHz/16-bit/mono, ?) inits the LPC-10 decoder state (0xc00 bytes). 0x8c(packet) decodes one 54-bit frame (7 bytes, MSB first) into 180 samples and queues it. 0x88 starts. 0x90 returns the id. 0x94 returns the queued count | wrapper class exists (exe vtable 0x671118, ctor `FUN_005fbb90`, name "Voice Rx"), created only by the voice manager, which is never instantiated |
| 7 "Voice Tx" | 0x1005b528 (38 slots) | `FUN_10032090` / 0x94 | voice capture/encode. 0x84(x) registers with the wave-in manager. Captured 360-byte buffers are LPC-10-encoded (`FUN_10032550`, 54 bits/frame). 0x88 pops the next encoded packet (MMIOINFO*). 0x8c(pkt) releases it. 0x90 resets the encoder (`FUN_1003cc80`) and starts | no (`create_sound(...,7)` is never called) |

- **Codec: LPC-10e (FS-1015), 2400 bit/s.** Evidence: 54 bits per 180-sample frame at 8 kHz (22.5 ms). The `tau` pitch-lag table is at `0x10063d2c` (20,21,…,39,40,42,…,156 as int32) and `entau` at `0x100639b0`. Float synthesis is clamped to int16.
- **Wave_In_Device** (vtable 0x1005a3d4, 27 slots, object 0x4c bytes, global `DAT_100b3a9c`):
  - Slot 0x10 `Init(hwnd, flags)` (8 bytes): creates the `WaveInDeviceMgr` (`DAT_100b3a7c`, vtable 0x1005b61c) with **10 buffers of 360 bytes**.
  - Format: `WAVEFORMATEX{PCM, 1 ch, 8000 Hz, 16000 B/s, 2, 16}`.
  - 0x14 shuts down. 0x5c calls `waveInOpen(WAVE_MAPPER, …, CALLBACK_FUNCTION=WaveInDeviceMgr::call_back)`, then prepare/add/start. 0x60 stops and closes. 0x64 forwards. 0x68 returns 0.
  - `WaveInDeviceMgr::call_back` (export 12, `__stdcall`, 20 bytes): on MM_WIM_DATA (0x3c0) it does `PostMessage(soundHwnd, 0x7f0, WAVEHDR*, mgr)` or uses the internal queue. The window proc then encodes through the registered Tx object and re-queues the buffer.
- **Reachability in the exe:**
  - Sound init is always `FUN_005f9c50(hwnd, 2)` (both callers: `0x54fe19`, gated by a `"NoSound"` option lookup `FUN_00585b00`, and `0x56c495`; hwnd comes from the graphics object's slot 0x20(2)). Flag 8 (wave-in) is never passed. The exe's wave-in manager object (`0x00caad58`, DLL pointer at `0x00caad6c`) is referenced only by its ctor/dtor, `FUN_005f9c50` and `FUN_005f9cd0`. Its wrapper methods for slots 0x5c..0x68 (`FUN_005f98d0`, `FUN_005f9a50`, `FUN_005f9a70`, `FUN_005f9a90`) are never called.
  - The voice manager global `0x00cccbc0` is never set (only compared, read and cleared).
  - Multiplayer voice in this build uses **DirectPlay Voice** ("DirectVoice error: half-duplex" path, `CoCreateInstance` in the exe).
  - Conclusion: wave-in, voice Rx/Tx and type 4 can be stubbed. Make `Dll_Wave_In_Device::create_device` return an object whose Init/Shutdown succeed, or never call it.

## 7. Minimal native reimplementation plan

### 7.1 The binary interface

The recompiled exe calls the DLL in two ways:
* through the 11 export pointers in the table at `0x00caad2c`;
* through **guest vtables**: `call [[obj]+off]`, with `this` in ECX and the args pushed, callee
  pops.

The recompiled code also reads and writes the fields listed in 2.3 inside the objects. So each
object handed to the exe needs a guest-memory header:
* a vtable pointer at +0;
* the fields at +0x04, +0x3c, +0x40 (= NULL), +0x50;
* the playlist's `tracks[40]` at +0x58;
* the AMB's +0x58/+0x5c.

The vtable's entries must resolve, in the recompiler's indirect-call dispatcher, to host
functions with the signatures below. An object can be a small guest-visible header (sized as
the original, or at least up to +0x10c for the playlist and +0x60 for others) backed by a host
C++ object.

Alternative: the exe's sound layer is small (`0x005f8da0..0x005fbe00`) and the proxy pattern is
regular. The recompiled exe can also be patched at that layer to call a host API directly. The
inline field accesses in 2.3 are the only places that need care.

### 7.2 Exports (all `__cdecl`, caller cleans the stack; bound by ordinal)

| ord | signature | must do |
|---|---|---|
| 1 | `int create_sound(Sound **out, const char *path, int type)` | **Type 1** → new sample. Store `path` (may be NULL). Do not load; the exe calls Load. **Type 5** → new AMB, or return 3 if no Midi_Device exists. **Type 8** → new playlist (`+0x3c = 0x10`, `tracks[] = NULL`, `+0x108 = 127`). **Type 6** → return 0xb (dead code). Types 2/4/7 → 0xb. Return 0 and set `*out`. |
| 2 | `int delete_sound(Sound *s)` | NULL → 0. Stop and destroy. The exe never touches `s` again. For a playlist the exe has already stopped it and freed and NULLed `tracks[]`; destroy any internal current and pending tracks. Original return: 0, or 0x28 if a delete is already pending. |
| 3 | `int init_sound_timer(int unused, unsigned flags)` | Called with `(0, 0)` before the devices. Start the scheduler or audio thread. Return 0. |
| 4 | `int release_sound(void)` | Called **first** at shutdown, before `delete_sound` of the remaining objects and before device Shutdown. Stop the scheduler. Later deletes must still work, synchronously. Return 0. |
| 5 | `int Dll_Wave_Device::create_device(Wave_Device **out, unsigned long flags)` | Singleton. Return 0xc if one exists. Return 0. |
| 6 | `int Dll_Wave_Device::delete_device(void)` | Destroy the singleton. Return 0. |
| 7 | `int Dll_Midi_Device::create_device(Midi_Device **out, unsigned long flags)` | Same pattern. Its existence gates AMB creation. |
| 8 | `int Dll_Midi_Device::delete_device(void)` | |
| 9 | `int Dll_Wave_In_Device::create_device(Wave_In_Device **out, unsigned long)` | Never called. Return 0xb, or a stub. |
| 10 | `int Dll_Wave_In_Device::delete_device(void)` | Never called. Return 0. |
| 11 | `unsigned get_sound_version(void)` | Return `0x05000d01`. Byte 1 must be 0x0d. |

The exe does not import ordinal 12 (`WaveInDeviceMgr::call_back`, `__stdcall`, 20 bytes). It
can still be exported as a no-op for completeness.

### 7.3 Device vtables (`__thiscall`; "args" = stack bytes)

| class | slot (+off) | signature | behaviour |
|---|---|---|---|
| Wave_Device | 4 (+0x10), 8 args | `int Initialize(HWND hwnd, unsigned flags)` | Open the audio device (miniaudio engine). flags = 2 always. Return 0, or 3 on failure: the exe then disables sound. |
| Wave_Device | 5 (+0x14), 0 args | `int Shutdown()` | Stop everything and close the device. Return 0. |
| Wave_Device | 29 (+0x74), 0 args | `void *GetDirectSound()` | Return NULL. Bink then keeps its default output; replace Bink audio separately. |
| Midi_Device | 4 (+0x10), 8 args | `int Initialize(HWND, unsigned flags)` | flags = 0. Return 0. |
| Midi_Device | 5 (+0x14), 0 args | `int Shutdown()` | Stop and destroy all AMBs. Return 0. |

Fill every other slot up to the original count (Wave 43, Midi 25) with a stub that returns 0xb.
Pop the right number of argument bytes if your dispatcher depends on that.

### 7.4 Sound vtables (`__thiscall`)

Only the slots in 2.4 are needed. Give each class a full-size vtable (wave 61, AMB 78,
playlist 36) and fill the rest with stubs that return 0xb.

**Type 1, sample** (WAV PCM 8/16-bit mono/stereo any rate, with an optional `smpl` loop; or
MP3 when the path contains "mp3"/"MP3"):

| slot (+off) | args | signature | semantics |
|---|---|---|---|
| 1 (+0x04) | 4 | `int SetFadeTime(int ms)` | fade-down duration used by slot 10. Default 1000. Return 0. |
| 4 (+0x10) | 4 | `int Load(const char *path)` | Decode or prepare. Return 0, 8 (cannot open), 0x12 (bad WAV) or 0x2e (no MP3 decoder). Read the `smpl` unity note and loop. |
| 5 (+0x14) | 0 | `int Unload()` | Stop and **destroy the object** (the exe drops its pointer). 0 if not loaded; 0x13 only without a device. |
| 7 (+0x1c) | 0 | `int Play()` | Start a **new overlapping instance** (at most 16; with all busy nothing plays). Reload from the stored name if unloaded. Return 0. |
| 8 (+0x20) | 0 | `int Stop()` | Stop all instances. 0x14 if not playing. |
| 10 (+0x28) | 0 | `int StartFade()` | Fade out over the slot-1 time, then stop. 0x15 if not playing. |
| 13 (+0x34) | 12 | `void Ramp(int end, int start, unsigned ms)` | Linear volume ramp from `start` to `end`. 0..127, -1 = the current level (engine+0x1d8), 0 = silence. Do not stop at the end. |
| 16 (+0x40) | 4 | `void SetVolume(int v)` | 0..127, clamp |
| 17 (+0x44) | 4 | `void SetPan(int p)` | -64..63, balance law (3.6) |
| 18 (+0x48) | 4 | `void SetLoop(int on)` | loop the whole sample, or the `smpl` loop region |
| 22 (+0x58) | 0 | `int IsLooping()` | 0 / -1 |
| 23 (+0x5c) | 0 | `int IsPlaying()` | 1 while any instance is active |
| 24 (+0x60) | 0 | `int IsLoaded()` | 0 / -1 |
| 27 (+0x6c) | 4 | `int SetFlags(unsigned f)` | Called before Load. 0x2 = loop. 0x1/0x100/0x400 = memory vs streaming hints. 0x4 = do not self-destroy on Unload. The rest are hardware/3D bits to ignore. |
| 28 (+0x70) | 0 | `unsigned GetFlags()` | Echo the bits: 0x2 if looping, 0x8 if the WAV has `smpl` loops (wave+0x228). |
| 30 (+0x78) | 0 | `int GetType()` | 1 |
| 39 (+0x9c) | 4 | `int SetPitch(int cents)` | ratio 2^(c/1200), range ±1200 |
| 50 (+0xc8) | 0 | `int GetLengthMs()` | frames*1000/rate |
| 59 (+0xec) | 4 | `void Set3D(int)` | called with 0. No-op. |

**Type 5, AMB** (section 4): parse at Load. Per tick (≤30 ms), advance the position:
* normal mode: by wall time;
* sync mode (`+0x58 & 2`): `+0x5c * frame`.

Fire note-ons as one-shot sample voices with randomised pitch and volume. Loop when all tracks
end, rewinding when the frame counter goes backwards.

| slot (+off) | args | signature | semantics |
|---|---|---|---|
| 4 (+0x10) | 4 | `int Load(const char *path)` | Return 0 or 8. Names resolve against the .amb's folder when `+0x58 & 1`. |
| 5 (+0x14) | 0 | `int Release()` | stop, then destroy (asynchronous in the original) |
| 7 (+0x1c) | 0 | `int Play()` | 0xe if already playing. Rewind; frame = 0. |
| 8 (+0x20) | 0 | `int Stop()` | 0x14 if not loaded. In sync mode, voices already triggered finish naturally. |
| 16 (+0x40) | 4 | `void SetVolume(int)` | sequence volume `seqVol` 0..127 |
| 17 (+0x44) | 4 | `void SetPan(int)` | store only (pan is ignored) |
| 18 (+0x48) | 4 | `void SetActive(int)` | store only |
| 23 (+0x5c) | 0 | `int IsPlaying()` | |
| 24 (+0x60) | 0 | `int IsLoaded()` | 0 / -1 |
| 30 (+0x78) | 0 | `int GetType()` | 5 |
| 76 (+0x130) | 4 | `void SetExternalPosition(int frame)` | if `+0x58 & 2`, store the frame |
| 77 (+0x134) | 0 | `int GetExternalPosition()` | |

**Type 8, playlist** (section 3.4; the fields in 2.3 are mandatory):

| slot (+off) | args | signature | semantics |
|---|---|---|---|
| 4 (+0x10) | 4 | `int Load(const char*)` | called with NULL. Return 1 and do nothing. |
| 7 (+0x1c) | 0 | `int Play()` | Promote pending to current if there is no current. Loop on, volume `+0x108`, play. 0x14 if there is nothing. |
| 8 (+0x20) | 0 | `int Stop()` | Stop the current track. The original returns 0xb. |
| 10 (+0x28) | 0 | `int FadeOutAndStop()` | 2000 ms |
| 13 (+0x34) | 12 | `void Fade(int a, int b, unsigned ms)` | a == 0: fade the current track to silence and keep playing. Otherwise fade from silence to its volume. |
| 23 (+0x5c) | 0 | `int IsPlaying()` | the current track's IsPlaying |
| 30 (+0x78) | 0 | `int GetType()` | **8**. This makes the exe use +0x8c and +0x20 instead of +0x40 and +0x14. |
| 33 (+0x84) | 4 | `int QueueTrack(unsigned i)` | 0xf if a track is pending, 10 if i > 39, 0x24 if `tracks[i]` is NULL. Otherwise load it as the pending track (loop), clear the current track's loop and arrange a gapless handover at its end. |
| 34 (+0x88) | 0 | `char IsBusy()` | return 0. The original always returns 0, and the exe's advance logic depends on it. |
| 35 (+0x8c) | 4 | `void SetMusicVolume(int v)` | `+0x108 = v`; apply to the current track |

### 7.5 Behavioural details worth keeping

* **Repeated Play overlaps.** A sample's `Play()` while it is already playing adds an
  overlapping instance. UI clicks and footsteps rely on this.
* **Polling, not callbacks.** `IsPlaying` is the only completion signal, and the exe polls it.
  Unit animation code calls `Play` on an AMB only when `IsPlaying()==0`. The map-music cleanup
  waits for `IsPlaying()==0` on the old playlist.
* **AMBs loop by default.** All shipped files have the loop bit set through the 0xCDCDCDCD glbl
  fill. In sync mode the position is `frame*ms_per_frame`, where the exe passes frame+2.
* **AMB instruments.** Use case-insensitive file lookup: 23 references differ only in case, and
  79 references point to missing files and should stay silent. Prefer caching instruments by
  resolved path over the original global-by-kmap-name cache (4.5).
* **Volume pre-scaling.** Volumes reaching the DLL are already scaled by the exe's channel
  volume. Do not apply the options a second time.
* **Gapless music.** Playlist handover is gapless and has no crossfade. Diplomacy, movie and
  menu transitions use the explicit fades above.
* **Not needed:** MIDI output, `.mid`, wave-in, voice codec, 3D/hardware buffer flags,
  Wave_Device device enumeration, capture-to-file.

## Appendix A. SNDERR values

| code | meaning (as observed) |
|---|---|
| 0 | ok |
| 1 | sound disabled / no device (also the playlist's Load(NULL)) |
| 3 | device not initialised / DirectSound failure / `create_sound` type 2 or 5 without Midi_Device |
| 6 | no free instance (16 per sample) / device error |
| 7 | midiOutOpen failed |
| 8 | file open/read failure (also any unknown AMB chunk tag) |
| 0xa (10) | bad parameter (index > 39 in QueueTrack, …) |
| 0xb | unsupported (unknown type, stub slot, `aif`) |
| 0xc | device already exists |
| 0xd | timer already running |
| 0xe | AMB already playing |
| 0xf | already loaded / a playlist track is already pending |
| 0x12 | bad RIFF/WAVE |
| 0x13 | no DirectSound / not loaded |
| 0x14 | not playing / not loaded / no inner object (also the exe proxies' "no inner") |
| 0x15 | fade on a non-playing sound |
| 0x17 / 0x18 | window creation or subclass failed |
| 0x1e | DirectSound buffer creation failed |
| 0x20 | COM init failed |
| 0x21 | not a static sound |
| 0x22 | command queue full (4096) |
| 0x24 | playlist slot empty |
| 0x25 | no free hardware buffers |
| 0x28 | delete already pending |
| 0x29 | end of track |
| 0x2b | playlist full (exe-side `FUN_005fb0a0`) |
| 0x2e | no MP3 (ASI) provider |
| 0x2f | not supported (Midi_Device stubs) |

## Appendix B. Method and tooling

* Exe side: `re/exports/Civ3Conquests.exe.c`, plus `objdump -M intel` of
  `game_gog/Conquests/Civ3Conquests.exe` for argument counts and `this` values that Ghidra dropped.
  The proxy-to-inner slot closure was computed by scanning the exe sound layer
  (`0x005f8da0..0x005fbe00`) for `**(in_ECX+0x40)+off` and `*in_ECX[0x10]+off` calls.
* DLL side: `re/exports/sound.dll.c`. 453 vtable/ILT targets that auto-analysis missed were
  decompiled with `tools/ghidra/Decompile.java <out.c> <entries.txt> only` (read-only headless run). Stack purge
  comes from each function's `ret N`.
* C3X (`re/thirdparty/C3X`) gave the names `initialize_map_music` (`0x00536080`)
  and `play_sound_effect` (`0x00537700`), and its AMB editor (`AMB Editor/amb_file.c`,
  `preview.c`) gave the initial `.amb` layout and the `create_sound` type numbers. Our DLL-faithful
  reader differs from C3X in how it treats chunk sizes (4.4).
* Asset facts:
  * 419 shipped `.amb` files.
  * About 2275 WAVs, mostly 22050 Hz mono 16-bit.
  * MP3s are 44.1 kHz, 128 kbps joint stereo.
  * These figures come from survey scripts in the analysis scratchpad (`ambdll.py`,
    `ambsurvey.py`); they are not committed.
