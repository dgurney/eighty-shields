# Audio: the sound.dll replacement

The original game loads `sound.dll` and calls its objects through their
vtables. The remaster replaces the DLL with `platform::audio`
(`platform/include/platform/audio.h`): a typed interface in the game's terms,
with one named method per call the game makes. Behind it, a software mixer
reproduces the original DLL's state machines. Game behaviour (what plays,
when, at what volume, and which calls fail with which result) follows the
original. The output path is new: miniaudio decodes, the mixer renders
44.1 kHz stereo float, and SDL3 plays it, instead of DirectSound buffers and a
22 kHz software stream.

## Files

| File | What |
|---|---|
| `platform/include/platform/audio.h` | The interface the game uses: `Sound` (one class for waves, AMB sets, and playlists), `Controls`, `create` and `destroy`, the timer, the devices, the version, and the result codes. |
| `platform/include/platform/host/sound.h` | The engine's internal interface: `WaveSound` (the type-1 engine), `Playlist`, `Engine` (output, command queues, mixer), and `Handle`, the base of each kind's `Sound`. |
| `platform/src/audio/sound.cpp` | `create`, `destroy`, the timer, the devices, and the wave and playlist `Sound`s. |
| `platform/src/audio/sound_engine.cpp` | WAV/MP3 reading and caches, `WaveSound`, the mixer, the wave command queue, the SDL output, and the WAV dump. |
| `platform/src/audio/sound_amb.cpp` | `.amb` parsing, instruments, the MIDI sequencer (`AmbSound`), and the AMB set's `Sound`. |
| `civ3/engine/audio.cpp`, `civ3/engine/audio_helpers.cpp` | The game's side: sound proxies, mixer channels, devices, and the library objects (`LibrarySound`, `library_sound`, the playlist's vtable). |

One hook lives outside these files: in deterministic mode the message pump
(`platform/src/window/window_input.cpp`) calls `snd::advance_virtual_time()`.
The mixer output is scaled by `[Audio] MasterVolume` (`config().master_volume`).

## Design

### Threads and timing

The original ran everything on a 30 ms `timeSetEvent` timer: Play, Stop,
Unload and delete only enqueued commands that the timer drained, and
completion notices went to a private "sound thread". Here `Engine::render`
is that timer. SDL's audio callback calls it in blocks of at most 15 ms; in
deterministic mode (`CIV3R_DETERMINISTIC=1`) no device is opened and the
main thread's message pump renders the elapsed virtual time instead. Each
block:

1. ticks the MIDI device: drains AMB commands (start, stop, release, delete)
   and advances every started sequence; note-ons start sample voices;
2. ticks the wave device: drains wave commands (start, stop, unload,
   delete, and the playlist's fade/volume/fade-out/delete commands);
3. steps fades and mixes every sound in the active list;
4. runs the post-mix cleanup (finished sounds leave the mix; the stop and
   unload notifications the original posted to its sound thread are handled
   here, at once);
5. applies `MasterVolume`, clamps, and writes the dump if enabled.

Calls on a `Sound` come from the game's main thread. One recursive mutex
(`Engine::mx`) guards all engine state. Files are read and decoded before a
method takes it (a wave's `load`, `queue_track`, an AMB's `load` with its
instrument WAVs, and the reload of a deferred-load sound in `play`), so the
callback doesn't wait for disk I/O. The audio thread never calls game code and
never writes the game's objects; it reads two AMB controls the game writes directly
(`wave_flags`, header `+0x58`, for the sync bit, and `pitch`, header
`+0x5c`, which holds the ms per frame). Objects destroyed by the audio thread
go to a graveyard that the main thread frees on its next sound call, together
with the engine's hold on their `Controls`, which can be the last owner of
the game's object.

Because commands are queued, the observable timing is the original's:
`is_playing` turns on at the next tick after `play`, `stop` takes effect at
the next tick, an AMB stopped and played in the same frame stays stopped
(`play` returns 0xe while the stop is pending), and a destroyed sound
disappears asynchronously. The tick period is shorter (15 ms instead of
30 ms), which the game does not depend on.

### Output

Initializing the wave device (`initialize_device(Device::wave)`) opens
SDL's default playback device through an audio stream
(`SDL_OpenAudioDeviceStream`), the same audio stack Bink uses, so
`SDL_AUDIO_DRIVER` applies (`dummy` for headless runs). If SDL has no audio
or no device opens, it logs an error and returns 3, as the original did when
DirectSound failed; the game then runs without sound.

### The interface

`audio::create(controls, filename, type)` makes a wave (type 1), an AMB set
(5), or a playlist (8), or picks the type from the file name for type 0, and
returns the original's error code and a `Sound`. Every kind answers every
method of `Sound`. Each method returns, writes, and posts what the original
class's vtable slot of that meaning did (the implementations name the slot):

* where the original class had only a constant or an unreached stub, the
  method returns that value and logs a warning once
  (`sound: <kind> slot <n> called`);
* a method the kind does not have logs an error once and returns 0xb; the
  game never makes such a call. Its slot lies past the end of the kind's
  original table, or, from slot 33 on, where each class's table has calls
  of its own, the slot means something else for this kind: `queue_track`,
  `is_busy`, and `set_music_volume` on a wave or AMB set;
  `load_from_stream`, `length_ms`, `set_pitch`, and `set_frequency` on a
  playlist or AMB set; and `set_frame` on a wave or playlist.

Wave and playlist methods that change the sound, `create`, `destroy`, and
the timer and device calls `rounds::effect("sound")`, as the
original's mutating slots counted for the frame waits; AMB methods do not, as
the original's AMB class marked none.

`Controls` are references into the game's object: volume, pan, pitch, loop,
start delay, fade time, mixer channel index, type flags, type, wave flags, and
the playlist's track names. The game and the engine both write them, as the
game and the DLL shared the original object's header. The engine holds the
game's object through the `shared_ptr` given to `create` until the mixer
has released the sound, so a queued command never outlives what it refers to.

A `Sound` is a handle that finds its engine object by its `Controls`. After
`destroy`, or after the engine destroyed the object on its own (a finished
fire-and-forget sound), a call logs `sound: <kind> method called on a
released object` and returns 0x14 (waves and playlists) or 0xb (AMB sets).

### The game's library objects

Each object `sound_object_create` makes is a host `LibrarySound`
(`civ3/engine/audio.cpp`): the original object's header
(`SoundPlaylistLayout`), the `Controls` over it, and the
`unique_ptr<audio::Sound>`. The header keeps the fields the game reads at
their original offsets: `+0x04` volume, `+0x08` pan, `+0x30` loop, `+0x34`
start delay, `+0x38` fade time, `+0x3c` channel index (initialised to 0x10),
`+0x44` type flags, `+0x54` type, `+0x58` wave flags (the AMB's flag byte,
constructor value 1), `+0x5c` pitch (the AMB's ms per frame), and the
playlist's `tracks[40]` (owned by the game). The game reaches the `Sound`
from a guest pointer with `civ3::engine::library_sound`.

* **Waves and AMB sets** live behind a sound proxy (`SoundProxy::inner`). The
  game calls them only through their `Sound`; their vtable is empty, so a
  stray virtual call on one stops the game with an error.
* **The playlist** is map music (`map_music`, `map_music_previous`), the one
  library object the game holds directly. It is also a member of mixer
  channel 0, where the mixer's handlers dispatch virtually on proxies and the
  playlist alike. So it keeps a vtable, defined by the game, whose slots are
  game functions that call its `Sound`: `+0x10` load, `+0x1c` play, `+0x20`
  stop, `+0x28` start_fade, `+0x34` fade, `+0x5c` is_playing, `+0x78` type,
  `+0x84` queue_track, `+0x88` is_busy, and `+0x8c` set_music_volume. Every
  other slot stops the game with an error.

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
* **Static vs streamed.** WAV data under 128 KB (or `set_flags(1)`) is
  "static": each `play` starts one more overlapping instance (16 maximum),
  and `play` while playing works; with all 16 busy, `play` still returns 0 (the
  original discards FUN_10035b90's 6 at 0x1003bf63). Larger WAVs and every
  MP3 or DirectSound-flagged sound (`set_flags(0x100)`) have a single voice;
  `play` while playing returns 0xe. All data is in memory or decoded on the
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
* **Fades.** `set_fade_time` and `start_fade` (fade down and stop),
  `set_fade_up_time` (the fade-up rate), and `fade(target, start, ms)` (from
  start to target, keeps playing) with the original per-30-ms steps, applied
  continuously. A downward fade ending at 0 finishes the sound. `fade`'s -1
  is the engine's `+0x1d8`, which only the software mixer steps during fades;
  for MP3 music it stays at the `set_volume` level, so a fade back in after a
  fade out restores the volume.
* **Completion.** When the last instance ends the sound is "done"; the
  cleanup removes it from the mix and, as the original, restores its volume
  and rewinds it, or unloads it (deferred-load sounds) or destroys it
  (fire-and-forget, finished playlist tracks). `unload` stops, frees, and
  destroys the object unless it was a deferred-load sound; on a sound that
  is not loaded it returns `is_loaded`'s 0, like the original (0x1003bdda).
* **`flags`** reports 0x8 when the WAV has `smpl` loops: the original tests
  wave+0x228, the loop array its loader allocates (0x10033d09), not the
  start delay (+0x29c).
* **MP3s restart on every `play`**, as the original re-primed its decoder.
  `length_ms` is 0 for MP3s (the original never computed it) and
  `frames*1000/rate` for WAVs.

### Playlist (type 8)

`queue_track(i)` loads `tracks[i]` (the game's string) as the pending track
with flags 0x102 (loop, own buffer) or 0x302 if a track is current, primes
it, and clears the current track's loop bit. The game calls it on every
main-loop poll while a track is pending, so the "pending" check comes before
any file is read. When the current track reaches its end with a successor
linked, the successor takes over inside the same voice, in the same block,
with the predecessor's volume and fade state: gapless, no crossfade. A
looping track ignores its successor (the original's precedence: `play`
re-arms the loop, so a stopped and restarted current track loops again and
`queue_track` keeps returning 0xf). The other methods the game calls follow
the original:

* `play` starts the pending track if none is current;
* `stop` stops the current track and always returns 0xb;
* `fade` with target 0 fades out and keeps the track playing, otherwise it
  fades in from silence;
* `start_fade` fades out over 2 s, then destroys the track, leaving the
  playlist empty;
* `is_playing`, `set_music_volume`, `is_busy` (always 0), and `load(NULL)`
  (ignored, returns 1).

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
  comes from `set_frame` (the original's slot 76, `SetExternalPosition`).
  Events fire while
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
  samples finish. `is_playing`, `play` (0xe while playing or a stop is
  pending), `stop`, `start_fade` (a stop at the next tick), `unload` (the
  original's Release), and `destroy` follow the original's flags and command
  queue. `is_loaded` returns 0 like the original (its loader never sets the
  bit).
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

### Devices, timer, and version

| Original export | `platform::audio` | Notes |
|---|---|---|
| 1 `create_sound` | `create` | Types 1, 5 (3 without a MIDI device), and 8; type 0 detects by extension; 2, 4, 6, and 7 return 0xb (never used by the game). |
| 2 `delete_sound` | `destroy` | Asynchronous while the timer runs (a wave already pending returns 0x28), synchronous after the timer stops. |
| 3 `init_sound_timer` | `start_timer` | Starts the tick. |
| 4 `release_sound` | `stop_timer` | Stops the tick. |
| 5, 6 wave device | `create_device`, `initialize_device`, `shutdown_device`, `delete_device` with `Device::wave` | Initializing opens the output (3 without a device); shutting down closes it. |
| 7, 8 MIDI device | the same with `Device::midi` | Gates AMB creation; midiOut is never opened. |
| 9, 10 wave-in device | `create_device(Device::input)` | Returns 0xb (the game never creates it). |
| 11 `get_sound_version` | `version` | 0x05000d01. |

The game's device objects (`SoundDevice`) keep their own vtables. Their
GetDirectSound (`sound_wave_device_direct_sound`) returns NULL, so Bink keeps
its own output.

### Methods and the original's slots

Each `Sound` method is one slot of the original's vtables, under the meaning
the game's calls give it. Slot 33 has two: a wave's `load_from_stream`
and a playlist's `queue_track`. Slots no game call
reaches (fade variants, list links, tempo, and the like) have no method.

| Method | Slot (offset) | Method | Slot (offset) |
|---|---|---|---|
| `set_fade_time` | 1 (+0x04) | `is_playing` | 23 (+0x5c) |
| `load` | 4 (+0x10) | `is_loaded` | 24 (+0x60) |
| `unload` | 5 (+0x14) | `set_flags` | 27 (+0x6c) |
| `play` | 7 (+0x1c) | `flags` | 28 (+0x70) |
| `stop` | 8 (+0x20) | `type` | 30 (+0x78) |
| `start_fade` | 10 (+0x28) | `load_from_stream`, `queue_track` | 33 (+0x84) |
| `fade` | 13 (+0x34) | `is_busy` | 34 (+0x88) |
| `set_volume` | 16 (+0x40) | `set_music_volume` | 35 (+0x8c) |
| `set_pan` | 17 (+0x44) | `set_pitch` | 39 (+0x9c) |
| `set_loop` | 18 (+0x48) | `length_ms` | 50 (+0xc8) |
| `set_start_delay` | 19 (+0x4c) | `set_frequency` | 59 (+0xec) |
| `set_fade_up_time` | 21 (+0x54) | `set_frame` | 76 (+0x130) |
| `is_looping` | 22 (+0x58) | | |

## Deviations from the original

* Instruments keyed by resolved WAV path, not by kmap name (above).
* Mixing at 44.1 kHz in float with linear interpolation, instead of a
  16-bit 22.05 kHz software stream plus DirectSound buffers. MP3s play at
  their own rate (all shipped MP3s are 44.1 kHz, so they are bit-exact).
* Fades on static (multi-instance) sounds act on the whole sound rather than
  per instance; the game only fades MP3 music. A `fade` on a DirectSound
  sound no longer plays one tick at full volume before the fade starts.
* MP3 "decode the whole file at load" (flag 0x400, menu and credits music)
  streams instead; the behaviour is the same, without the 47 MB buffer.
* The stop/unload/delete notifications are handled at the end of the tick
  instead of on another thread, so the sub-millisecond window in which the
  original returned 0x28 from `play` after a stop does not exist.
* Unsupported object types (MIDI sequences, PCM streams, voice chat) return
  0xb instead of creating objects the game never creates.
* `.amb` `trak`/`ctrl`/`chnl` chunks (absent from every shipped file) are
  skipped with a warning instead of applied; malformed WAV and AMB data is
  rejected or bounded instead of read out of range.

## Debugging and testing

* `CIV3R_LOG=debug` logs each wave and AMB load and play with its result,
  each wave stop, unload, flags change, and fade, and each playlist call that
  changes it; `CIV3R_LOG=trace` adds each AMB note-on with its pitch and
  volume. Result codes are printed in hex.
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
* **Menu music fade.** After Load Game the game calls `set_fade_time(2000)`
  and `start_fade`; the fitted gain of the menu track falls from 1.0 to 0 over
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
  on opening, the playlist's `fade(0, -1, 3000)` takes the map music from
  gain 1.0 to 0 over 3 s while `DipMELatePeace.mp3` ramps in over 1.5 s; on
  closing, `fade(-1, 0, 2000)` brings the map music back to gain 1.000 over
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
  `load(NULL)` (ignored), `set_music_volume`, and `play`, and the track
  restarts from its beginning. Five clicks on the music slider send
  `set_music_volume` 126..122; the measured music gain is then 0.9548, the DirectSound-law gain
  of volume 122.
* **No audio device.** With `SDL_AUDIO_DRIVER=nonexistent`, initializing the
  wave device logs the error and returns 3; the game makes no further sound
  calls and plays normally.
* **Determinism.** `tools/tests/tool.sh golden` run twice gives identical
  hashes, and two deterministic runs of the same script give the same sound
  log and a byte-identical dump.
* **The typed interface.** The change from slot tables to `platform::audio`
  was checked against the slot-table build with temporary logging, not kept
  in the tree, of every call the game makes on a library object (old slot,
  arguments, and result), every create and delete, and every
  `rounds::effect("sound")`. Over two scripted runs (the main menu,
  Preferences toggles and sliders, Load Game, unit moves, an AI turn,
  diplomacy, in-game Preferences, back to the menu, Exit; the credits and a
  400 s map-music handover) and all 133 single-player golden sessions, the
  logs, the `sound:` debug lines, and the mixed output were identical.

## Known gaps

* MIDI output, `.mid` playback, wave-in and the voice codec are not
  implemented (unused by the game).
* The original's sub-tick races (the 0x28 window after a stop, one tick of
  full volume before a `fade`) are not reproduced.
* WAV `smpl` loop regions and multi-voice kmap items are implemented but no
  shipped file uses them, so they are untested against the original.
