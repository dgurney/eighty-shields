# Audio: the sound.dll replacement

The game loads `.\sound.dll` with `LoadLibraryA` and binds its 11 exports by
ordinal. The remaster answers with a host DLL (`hle::register_host_dll`)
whose objects live in guest memory and whose methods are host functions
behind guest vtables. Underneath is a software mixer that reproduces the
original DLL's state machines; its interface and behaviour are specified in
`docs/re/sound.md`. Game behaviour (what plays, when, at what volume) follows
the original. The output path is new: miniaudio decodes, the mixer renders
44.1 kHz stereo float, and SDL3 plays it, instead of DirectSound buffers and a
22 kHz software stream.

## Files

| File | What |
|---|---|
| `hle/include/hle/sound.h` | Internal interface: `WaveSound` (the type-1 engine), `Playlist`, `Engine` (output, command queues, mixer), and the guest-object plumbing (vtables, stubs, `this` lookup). |
| `hle/src/sound_engine.cpp` | WAV/MP3 reading and caches, `WaveSound`, the mixer, the Wave_Device command queue, the SDL output and the WAV dump. |
| `hle/src/sound_amb.cpp` | `.amb` parsing, instruments, the MIDI sequencer (`AmbSound`) and the type-5 guest object. |
| `hle/src/sound_dll.cpp` | Exports, the Wave and Midi devices, the type-1 and type-8 guest objects. |

One hook lives outside these files: in deterministic mode the message pump
(`user32.cpp`, `pump_host_events`) calls `snd::advance_virtual_time()`. The
mixer output is scaled by `[Audio] MasterVolume` (`hle::config().master_volume`).

## Design

### Threads and timing

The original ran everything on a 30 ms `timeSetEvent` timer: Play, Stop,
Unload and delete only enqueued commands that the timer drained, and
completion notices went to a private "sound thread". Here `Engine::render`
is that timer. SDL's audio callback calls it in blocks of at most 15 ms; in
deterministic mode (`CIV3R_DETERMINISTIC=1`) no device is opened and the
main thread's message pump renders the elapsed virtual time instead. Each
block:

1. ticks the Midi_Device: drains AMB commands (start, stop, release, delete)
   and advances every started sequence; note-ons start sample voices;
2. ticks the Wave_Device: drains wave commands (start, stop, unload,
   delete, and the playlist's fade/volume/fade-out/delete commands);
3. steps fades and mixes every sound in the active list;
4. runs the post-mix cleanup (finished sounds leave the mix; the stop and
   unload notifications the original posted to its sound thread are handled
   here, at once);
5. applies `MasterVolume`, clamps, and writes the dump if enabled.

Guest calls come from the game's main thread. One recursive mutex
(`Engine::mx`) guards all engine state. Files are read and decoded before a
guest method takes it (Load, QueueTrack, an AMB's Load with its instrument
WAVs, the reload of a deferred-load sound in Play), so the callback doesn't
wait for disk I/O. The exception is rare: Play reads the file under the lock
if the timer unloaded the sound after the caller checked. The audio thread never calls guest code and never writes
guest memory; it reads two AMB fields the exe writes directly (`+0x58`
flags, `+0x5c` ms per frame). Objects destroyed by the audio thread go to a
graveyard that the main thread frees on its next sound call, together with
their guest headers.

Because commands are queued, the observable timing is the original's:
`IsPlaying` turns on at the next tick after Play, Stop takes effect at the
next tick, an AMB stopped and played in the same frame stays stopped (Play
returns 0xe while the stop is pending), a deleted sound disappears
asynchronously. The tick period is shorter (15 ms instead of 30 ms), which
the exe does not depend on.

### Output

`Wave_Device::Initialize` opens SDL's default playback device through an
audio stream (`SDL_OpenAudioDeviceStream`), the same audio stack Bink uses,
so `SDL_AUDIO_DRIVER` applies (`dummy` for headless runs). If SDL has no
audio or no device opens, Initialize logs an error and returns 3, as the
original did when DirectSound failed; the exe then unloads the DLL and runs
without sound.

### Guest objects

Each object handed to the exe is a guest-memory header (allocated with
`hle::galloc`) whose first dword is a vtable of host thunks, plus a host
C++ object found through a map keyed by the header address. Every vtable
has the original's slot count (checked at compile time) and every slot pops
the original's argument count, taken from each target's `ret N` in
sound.dll. Slots the exe reaches are implemented; slots whose original just
returns a constant (no inner object, unsupported, 3D on a non-3D sound)
return it; the rest log a warning once and return a plausible value. The
header keeps the fields the exe touches at their original offsets: `+0x04`
volume, `+0x08` pan, `+0x38` fade time, `+0x3c` channel index (written by
the exe; initialised to 0x10), `+0x40` inner object (always NULL), `+0x44`
type flags, `+0x50` name (NULL), `+0x54` type, the AMB's `+0x58` flag byte
(ctor value 1) and `+0x5c` ms per frame, and the playlist's
`char* tracks[40]` at `+0x58` (owned by the exe).

### Wave sounds (type 1)

`WaveSound` mirrors the original voice engine's flags (static, loaded, loop,
fading, done, active) and its rules:

* **Formats.** A path containing "mp3" or "MP3" is an MP3 (as the original:
  case-sensitive substring), decoded with miniaudio's dr_mp3 from the file
  in memory; anything else is a RIFF WAVE. WAV PCM 8/16-bit mono/stereo is
  read directly with its `smpl` unity note and first loop; other WAV
  encodings, which the original would have misread as PCM, are decoded by
  miniaudio. Missing or bad files return 8 / 0x12 like the original.
  Decoded WAV data is cached by host path (shared, immutable).
* **Static vs streamed.** WAV data under 128 KB (or `SetFlags(1)`) is
  "static": each Play starts one more overlapping instance (16 maximum), and
  Play while playing works; with all 16 busy, Play still returns 0 (the
  original discards FUN_10035b90's 6 at 0x1003bf63). Larger WAVs and every
  MP3 or DirectSound-flagged sound (`SetFlags(0x100)`) have a single voice;
  Play while playing returns 0xe. All data is in memory or decoded on the
  fly; "streamed" is only the behaviour.
* **Volume.** 0..127. Software-mixed sounds use the original linear gain
  `(v+1)/128`; sounds that had their own DirectSound buffer (MP3 music,
  `0x100` WAVs) use the DirectSound law `1000*ln(v/127)` hundredths of a dB,
  i.e. amplitude `(v/127)^1.1513`.
* **Pan.** The original balance law in the 16.16 volume domain:
  `d = vol*p/63` (p>0) or `vol*p/64`, `L = min(vol-d, 1)`, `R = min(vol+d, 1)`.
* **Pitch.** Cents, wrapped to ±1200 like the original, converted with its
  per-semitone table and linear interpolation within the semitone. Each
  instance keeps the ratio it started with.
* **Fades.** `SetFadeTime`/`StartFade` (fade down and stop), the fade-up
  rate, `FadeIn`, and `Ramp(end, start, ms)` (from start to end, keeps
  playing) with the original per-30-ms steps, applied continuously. A
  downward fade ending at 0 finishes the sound. Ramp's -1 is the engine's
  `+0x1d8`, which only the software mixer steps during fades; for MP3 music
  it stays at the SetVolume level, so a fade back in after a fade out
  restores the volume.
* **Completion.** When the last instance ends the sound is "done"; the
  cleanup removes it from the mix and, as the original, restores its volume
  and rewinds it, or unloads it (deferred-load sounds) or destroys it
  (fire-and-forget, finished playlist tracks). `Unload` stops, frees and
  destroys the object unless it was a deferred-load sound; on a sound that
  is not loaded it returns IsLoaded's 0, like the original (0x1003bdda).
* **GetFlags** reports 0x8 when the WAV has `smpl` loops: the original tests
  wave+0x228, the loop array its loader allocates (0x10033d09), not the
  start delay (+0x29c).
* **MP3s restart on every Play**, as the original re-primed its decoder.
  `GetLengthMs` is 0 for MP3s (the original never computed it) and
  `frames*1000/rate` for WAVs.

### Playlist (type 8)

`QueueTrack(i)` loads `tracks[i]` (the exe's string) as the pending track
with flags 0x102 (loop, own buffer) or 0x302 if a track is current, primes
it, and clears the current track's loop bit. The exe calls it on every
main-loop poll while a track is pending, so the "pending" check comes before
any file is read. When the current track reaches its end with a successor
linked, the successor takes over inside the same voice, in the same block,
with the predecessor's volume and fade state: gapless, no crossfade. A
looping track ignores its successor (the original's precedence: `Play`
re-arms the loop, so a stopped and restarted current track loops again and
`QueueTrack` keeps returning 0xf). `Play`, `Stop` (always 0xb), `Fade`
(0 = fade out keeping the track playing, otherwise fade in from silence),
`FadeOutAndStop` (2 s, then the track is destroyed and the playlist is
empty), `IsPlaying`, `SetMusicVolume`, `IsBusy` (always 0) and `Load(NULL)`
(returns 1) follow section 3.4 of the spec.

### AMB sound sets (type 5)

`sound_amb.cpp` ports the original sequencer:

* **Parsing** walks the chunks like the original loader (sizes only where
  it consults them; an unknown tag fails with 8) and reads the SMF part.
  Names resolve against the .amb's directory when `+0x58` bit 0 is set,
  including the original's doubled backslash. Parsed files are cached by
  absolute path. Nothing reads past the end of a track: truncated events
  stop it, and a meta event longer than the rest of the track is not
  skipped, as in the original.
* **Sequencer.** Every started AMB advances once per tick: by wall time,
  or in sync mode (`+0x58` bit 1) to `ms_per_frame * frame` where the frame
  comes from slot 76 `SetExternalPosition`. Events fire while
  `tick*ms_per_tick < position`, at most 10 per track per tick, with the
  original's tempo arithmetic (truncated bpm, float constants, position
  rescaled on a tempo change), leading delta-0 events processed at reset,
  running status, CC7/CC10, program changes and the meta events it handles.
  Before a tempo event the rate is the constructor's: 120 bpm at the
  container's default division of 120 (FUN_1001f8a0, FUN_1001d7b0), i.e.
  4.17 ms per tick. When all tracks end (or the frame counter goes
  backwards) the sequence rewinds; every shipped file loops because its
  `glbl` end mode is the uninitialised fill 0xCDCDCDCD. This reproduces the
  original's corner case of an AMB shorter than its animation firing all
  its notes at once after the rewind.
* **Note-on.** One sample instance per note: pitch `rnd[sMin,sMax]` cents
  plus `(key - unity)*100`, volume
  `((vel*cc7/127)*seqVol/127) + rnd[vMin,vMax]*seqVol/127` (programs without
  bit 1 at about half volume), pan `cc10-63`, with the original global LCG
  (`s = s*0x19660D + 0x3C6EF35F`, seed 0). Note-off only releases programs
  with flag 8 (none shipped).
* **Stop** cuts the instrument voices of programs 0..126 (the original's
  loop runs 127 times) only outside sync mode; in sync mode triggered
  samples finish. `IsPlaying`, `Play` (0xe while playing or a stop is
  pending), `Stop`, `Release` and `delete_sound` follow the original's flags
  and command queue. `IsLoaded` returns 0 like the original (its loader
  never sets the bit).
* **Instruments** (kmap -> WAV voices) are shared between AMB objects,
  as in the original, but **keyed by content (resolved WAV paths) instead of
  by kmap name**. The original's global cache by name made the first AMB
  loaded with a name decide the WAV for every later AMB using that name (83
  names collide in the shipped files, e.g. "Foot 1" maps to 50 different
  WAVs). This is the one deliberate behaviour change: each unit now plays the
  samples its own .amb names. A program whose kmap is not in its own file
  still falls back to a live instrument of that name, which is what the
  original did for GalleyAttack.amb's "Bow" and "Arrow". Missing WAVs (79
  references) leave their keys silent. Unused instruments are freed once
  they stop sounding.

### Devices and exports

| ord | export | notes |
|---|---|---|
| 1 | `create_sound` | types 1, 5 (3 without a Midi_Device), 8; type 0 detects by extension; 2/4/6/7 return 0xb (never used by the exe) |
| 2 | `delete_sound` | asynchronous while the timer runs (0x28 if already pending), synchronous after `release_sound` |
| 3 | `init_sound_timer` | starts the tick |
| 4 | `release_sound` | stops the tick |
| 5, 6 | Wave_Device create/delete | Initialize opens the output (3 without a device), Shutdown closes it, GetDirectSound returns NULL (Bink keeps its own output) |
| 7, 8 | Midi_Device create/delete | gates AMB creation; midiOut is never opened |
| 9, 10 | Wave_In_Device create/delete | create returns 0xb (the exe never creates it) |
| 11 | `get_sound_version` | 0x05000d01 |

The exe reaches only Initialize, Shutdown and GetDirectSound on the devices
(spec 1.5); the other device slots are stubs.

### Interface coverage

Every slot the exe can reach (spec section 2.4) is implemented: wave +0x04,
+0x10, +0x14, +0x1c, +0x20, +0x28, +0x34, +0x40, +0x44, +0x48, +0x58, +0x5c,
+0x60, +0x6c, +0x70, +0x9c, +0xc8, +0xec; AMB +0x10, +0x14, +0x1c, +0x20,
+0x40, +0x44, +0x48, +0x5c, +0x60, +0x130; playlist +0x10, +0x1c, +0x20,
+0x28, +0x34, +0x5c, +0x78, +0x84, +0x88, +0x8c; Wave_Device +0x10, +0x14,
+0x74; Midi_Device +0x10, +0x14. Simple unreached slots whose behaviour is
exact are implemented too (fade variants, flags, list links, tempo). Wave
slot 33 pops no argument, as its target does (0x1003bb80 jumps to
0x10034d10, which ends in a plain `ret`).

## Deviations from the original

* Instruments keyed by resolved WAV path, not by kmap name (above).
* Mixing at 44.1 kHz in float with linear interpolation, instead of a
  16-bit 22.05 kHz software stream plus DirectSound buffers. MP3s play at
  their own rate (all shipped MP3s are 44.1 kHz, so they are bit-exact).
* Fades on static (multi-instance) sounds act on the whole sound rather than
  per instance; the exe only fades MP3 music. A Ramp on a DirectSound sound
  no longer plays one tick at full volume before the fade starts.
* MP3 "decode the whole file at load" (flag 0x400, menu and credits music)
  streams instead; the behaviour is the same, without the 47 MB buffer.
* The stop/unload/delete notifications are handled at the end of the tick
  instead of on another thread, so the sub-millisecond window in which the
  original returned 0x28 from Play after a stop does not exist.
* Unsupported object types (MIDI sequences, PCM streams, voice chat) return
  0xb instead of creating objects the exe never creates.
* `.amb` `trak`/`ctrl`/`chnl` chunks (absent from every shipped file) are
  skipped with a warning instead of applied; malformed WAV and AMB data is
  rejected or bounded instead of read out of range.

## Debugging and testing

* `CIV3R_LOG=debug` logs every create, load (with its result), Play, Stop,
  Unload, fade, ramp and playlist call; `CIV3R_LOG=trace` adds each AMB
  note-on with its pitch and volume. Result codes are printed in hex.
* `CIV3R_AUDIO_DUMP=/path/out.wav` writes the mixed output as 16-bit stereo
  44.1 kHz; with `SDL_AUDIO_DRIVER=dummy` nothing reaches the speakers and
  the engine still runs in real time. The header is rewritten after every
  block, so the file is valid even when the scripted `quit` ends the process.

### Test evidence

All runs headless (`SDL_VIDEO_DRIVER=offscreen SDL_AUDIO_DRIVER=dummy`, a
private `CIV3R_OVERLAY`) with `CIV3R_SCRIPT` and the dump; analysis with
small numpy scripts against independent `ffmpeg` decodes of the same files.

* **Main menu.** `Sounds\menu\menu1.mp3` (flags 0x506, deferred load) plays
  once the intro movie is skipped. Aligned against ffmpeg's decode, the dump
  matches with a residual of -123 dB (bit-exact up to 16-bit rounding).
* **Menu music fade.** After Load Game the exe calls SetFadeTime(2000) and
  StartFade; the fitted gain of the menu track falls from 1.0 to 0 over
  ~2 s, following the DirectSound volume law, and the sound then unloads.
* **In-game music.** Loading `saves/benchmark_civ3complete.SAV` builds the
  IndModern playlist, queues `IndMEFull.mp3`, plays it and queues
  `IndGRFull.mp3`. Subtracting ffmpeg's decode of `IndMEFull.mp3` leaves
  -126 dB except where effects play.
* **Effects.** With the music subtracted, the residual shows exactly the
  logged effects: the OK button click, the unit movement AMBs and the
  ambient birds (random pan and pitch), and silence in between.
* **AMB sequencing.** `EnslavedWorkerRun.amb` (tempo 85 bpm, notes at 0, 87,
  335 and 407 ms) in sync mode at 66 ms per frame: the trace shows the 0 and
  87 ms notes at frame value 2 (132 ms), the 335 ms note at frame 6 and the
  407 ms note at frame 7, ~66 ms apart, with pitch and volume in the
  program ranges (prog 4 without random volume at 64, the others 139..191).
  All 3063 AMB loads of the benchmark save succeed (83 distinct files).
* **Diplomacy.** F4, a double-click on Shaka, then "That's it. Goodbye":
  on opening, the playlist's `Fade(0,-1,3000)` takes the map music from
  gain 1.0 to 0 over 3 s while `DipMELatePeace.mp3` ramps in over 1.5 s; on
  closing, `Fade(-1,0,2000)` brings the map music back to gain 1.000 over
  2 s while the diplomacy track fades out.
* **Gapless handover.** A 400 s run: `IndMEFull.mp3` hands over to the
  queued `IndGRFull.mp3` 374.2 s after it started. The successor starts on
  the frame right after the last frame dr_mp3 decodes from the first track
  (ffmpeg's decode of that file has one more 1152-sample MP3 frame of
  padding at the end). Subtracting both reference decodes leaves -105 to
  -111 dB across the junction (decoder rounding) and -125 dB elsewhere; a
  gap or an overlap would leave the music level (about -30 dB). With no
  further game event, the new track then loops.
* **Music option and volume.** In Preferences, unchecking Music On stops
  the playlist (digital silence a tick later); checking it again calls
  `Load(NULL)` (ignored), SetMusicVolume and Play, and the track restarts
  from its beginning. Five clicks on the music slider send SetMusicVolume
  126..122; the measured music gain is then 0.9548, the DirectSound-law gain
  of volume 122.
* **No audio device.** With `SDL_AUDIO_DRIVER=nonexistent`, Initialize logs
  the error and returns 3; the exe makes no further sound calls and the
  game plays normally.
* **Determinism.** `tools/tests/golden.sh` run twice gives identical hashes.

## Known gaps

* MIDI output, `.mid` playback, wave-in and the voice codec are not
  implemented (unused by the game).
* The original's sub-tick races (the 0x28 window after a stop, one tick of
  full volume before a Ramp) are not reproduced.
* WAV `smpl` loop regions and multi-voice kmap items are implemented but no
  shipped file uses them, so they are untested against the original.
