# Audio

`civ3-audio` replaces `sound.dll` with a typed Rust API (`Sound`,
`ControlValues`) backed by a 44.1 kHz stereo float software mixer, Symphonia
decoding (MP3 and non-PCM WAV), an AMB MIDI sequencer, and SDL3 playback.

## Files

| Path | Role |
|---|---|
| `platform/audio/src/sound.rs` | `Sound`, `ControlValues`, creation/destruction, devices, timer, version, result codes |
| `platform/audio/src/engine.rs`, `mixer.rs`, `wave.rs` | Lifetimes, command queues, playlists, mixing, interpolation, fades |
| `platform/audio/src/assets.rs` | WAV/MP3 loading, sample cache, Symphonia decoding |
| `platform/audio/src/amb_file.rs`, `amb.rs` | AMB chunk parser, instrument cache, MIDI sequencer |
| `platform/audio/src/host.rs`, `output.rs` | Main-thread bridge, virtual audio clock, WAV dump, host output |
| `platform/audio/src/playback.rs` | Shared SDL3 playback stream with open timeout (also used by `civ3-movie`) |
| `crates/engine/src/audio*.rs` | Game-side sound proxies, mixer channels, devices, and playlist objects |

## Threads, timing, and output

The original DLL ran all commands on a 30 ms timer; here `Engine::render` runs
in ≤ 15 ms blocks from SDL's audio callback (or from the message pump via
`advance_virtual_time` in deterministic mode):

1. Tick MIDI device (drain AMB commands, advance active sequences, trigger note-ons).
2. Tick wave device (drain wave and playlist commands).
3. Step fades and mix active voices.
4. Run post-mix cleanup (finish/rewind/unload/destroy sounds).
5. Clamp output and optionally write the WAV dump.

Game-thread calls synchronize via the engine mutex, performing file I/O and
decoder setup outside the lock. Because play/stop/unload/destroy remain queued,
observable state transitions (`is_playing`, returning `0xe` while a stop is
pending, async destruction) match the original.

`civ3_audio::playback::Playback` opens `SDL_OpenAudioDeviceStream` on a worker
thread with a **2-second timeout** so a stalled PipeWire sink cannot hang
startup. If no device opens, `initialize_device(Device::Wave)` returns `3` and
the game runs silently.

## Sound types

`civ3_audio::create` creates waves (type `1`), AMB sets (`5`), or playlists
(`8`), auto-detecting from filename for type `0`. Each call takes and returns
the game object's `ControlValues` by value; the engine holds no reference to
game objects. Mutating wave, playlist, device, and timer calls record
`rounds::effect("sound")` for idle-frame waits (AMB calls do not).

- **Waves (type 1):**
  - Paths containing `"mp3"` or `"MP3"` stream via Symphonia; PCM 8/16-bit WAVs
    parse directly (including `smpl` unity note and first loop), with Symphonia
    handling float/ADPCM WAVs.
  - WAVs under 128 KB (or flag `1`) are static (up to 16 overlapping voices);
    larger WAVs, MP3s, and flag `0x100` sounds are single-voice (`play` while
    playing returns `0xe`).
  - Software-mixed sounds use linear volume `(v + 1) / 128`; MP3s and `0x100`
    sounds use the DirectSound curve `(v / 127)^1.1513`. Pan uses the original
    balance law; pitch wraps to ±1200 cents with semitone table interpolation.
  - Fades (`start_fade`, `fade`, `set_fade_time`, `set_fade_up_time`) apply the
    original 30 ms step rates continuously.
- **Playlists (type 8, map music):**
  - `queue_track(i)` primes the next track and clears the current track's loop
    bit; handoff is gapless inside the same voice block, preserving volume and
    fade state. A looping track ignores its successor.
- **AMB sound sets (type 5):**
  - Parses AMB chunks and embedded SMF tracks (cached by absolute path),
    advancing by wall time or animation frame sync (`set_frame`, up to 10
    events/track/tick, using the original LCG for pitch/volume randomization).
  - **Deliberate improvement — instrument cache keyed by content:** instruments
    (`kmap` → WAV voices) are keyed by resolved WAV paths instead of `kmap`
    name. In the shipped files 83 `kmap` names collide across units (e.g.
    `"Foot 1"` maps to 50 different WAVs), so keying by content ensures each
    unit plays its own samples. Missing local `kmap` definitions still fall
    back to a live instrument by name (needed for `GalleyAttack.amb`).

## Deviations and known gaps

- Instruments keyed by resolved WAV paths rather than `kmap` name (above).
- 44.1 kHz float mixing with linear interpolation instead of 22.05 kHz 16-bit
  plus DirectSound buffers; menu/credits MP3s stream instead of decoding whole
  into RAM.
- Stop/unload/delete notifications run at tick end rather than on a separate
  thread, eliminating the original sub-millisecond `0x28` race after `stop`.
- Static-sound fades apply per sound rather than per voice (the game only fades
  MP3 music); DirectSound fades no longer play one full-volume tick first.
- Unused types (MIDI output, `.mid`, wave-in, voice codec) return `0xb`;
  unused `.amb` chunks (`trak`/`ctrl`/`chnl`) log a warning and skip; corrupt
  WAV/AMB data is bounds-checked instead of read out of range.
- WAV `smpl` loops and multi-voice `kmap` items are implemented but unused by
  shipped assets.

## Debugging and tests

- `CIV3R_LOG=debug` logs loads, playback, fades, and playlist calls; `trace`
  adds AMB note-on pitch/volume.
- `CIV3R_AUDIO_DUMP=/path/out.wav` dumps 16-bit stereo 44.1 kHz output
  (works with `SDL_AUDIO_DRIVER=dummy` and in deterministic mode; header
  updates after each block).
- `cargo test -p civ3-audio` tests the AMB parser, sequencer, mixer, fades, and
  command queue.
