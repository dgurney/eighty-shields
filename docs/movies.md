# Movies (Bink)

`civ3-movie` replaces `binkw32.dll` with its own Bink 1 decoder and SDL3
(audio playback via `civ3_audio::playback::Playback`). It plays the intro
(`Art\Movies\CivComplete.bik`) and victory movies (`victory_movie.bik`,
`race.bik`); any key or click skips playback.

## Files

| Path | Role |
|---|---|
| `crates/ui/src/engine/graphics/movies.rs` | `MoviePlayer`: playback and input-skip loop |
| `platform/movie/src/lib.rs`, `playback.rs` | Public API (`open`, `Playback`), screen presentation, audio output |
| `platform/movie/src/bink/` | The decoder: container (`container.rs`), bit reader (`bits.rs`), video (`video/`), audio (`audio.rs`), constant tables (`tables.rs`) |
| `platform/movie/src/video.rs`, `clock.rs`, `wav.rs` | BT.601 YUV→XRGB8888 conversion, audio clock, WAV dump |
| `platform/movie/examples/bink_dump.rs`, `tools/tests/bink-oracle.py` | Raw dumps of decoded video and audio, and their comparison with `ffmpeg` |

## Decoding and presentation

- The decoder in `platform/movie/src/bink/` is safe Rust written from the
  specifications in `docs/re/bink-container.md`, `docs/re/bink-video.md`, and
  `docs/re/bink-audio.md`, which were derived from the game's `binkw32.dll`.
  It takes what that DLL takes: revisions `f`, `g`, `h`, and `i` (every
  shipped movie is `i`); `BIKk`, `BIKb`, `KB2*`, and other signatures fail to
  open. Alpha planes are skipped, grayscale movies get flat chroma, and the
  scaling flags are ignored. The audio transforms use `rustdct` and
  `realfft`; output is interleaved `f32`, each packet cut to its decoded size
  as the DLL does.
- `tables.rs` is generated from the DLL by `tools/re/bink_tables_video.py`
  and `tools/re/bink_tables_audio.py` (its header says how); do not edit it
  by hand.
- Every input is untrusted: a header or index that fails the specifications'
  checks fails `open` with a logged message, a frame that fails to decode
  keeps the previous picture, and a bad audio packet is skipped, each with a
  warning in the log. Nothing in the decoder panics on file contents.
- Frames are read and decoded one at a time, forward; track 0's audio is
  decoded and queued with each frame.
- All revisions convert with video-range BT.601 (16–235).
- `Playback::frame` blits the decoded rectangle directly into the virtual
  screen buffer (`civ3_window::display::with_screen`), bypassing JGL. The intro
  temporarily requests a 640×480 mode (letterboxed at `(0, 60)`) and centers
  in the current resolution if the switch fails.

## Sound and timing

- Audio plays at native sample rate and channel count without game volume
  scaling. If no audio device opens within 2 seconds (`docs/audio.md`), the
  movie plays silently on the wall clock.
- The playback clock is monotonic and audio-driven: SDL's audio callback tracks
  consumed bytes, steady-clock wall time interpolates between callbacks (minus
  one buffer of latency), and frame 1 waits up to 0.25 s for the first pull.
- `Playback::waiting` sleeps up to 2 ms per call while the next frame is in the
  future so `MoviePlayer::play` pumps skip input without spinning. Frames are
  never skipped.

## Settings, debugging, and gaps

- `[General] SkipIntro=1`: skips `CivComplete.bik`.
- `CIV3R_DETERMINISTIC=1`: skips all movies (pacing depends on real audio).
- `CIV3R_BINK_REPLACE=<file>`: substitutes a host (`/…`) or game-relative file.
- `CIV3R_BINK_AUDIO_DUMP=<file.wav>`: dumps queued audio as 16-bit PCM WAV.
- Known gaps: only audio track 0 plays; full frames blit rather than dirty
  rects; latency assumes one device buffer; under SDL's `dummy` audio driver
  playback runs ~0.5% fast.

## Checking the decoder

`platform/movie`'s unit tests need no game files. With `CIV3_DIR` set,
`platform/movie/tests/movies.rs` also decodes the five distinct game movies
and checks a hash of every frame's planes and the sample counts (about 5 s in
release builds, over a minute in debug ones).

`tools/tests/bink-oracle.py <movie.bik>...` compares the decoder with the
system `ffmpeg`, used as a black box: every frame's Y, U, and V planes must be
identical, and the audio must agree to within 1e-4, with ffmpeg's longer by
less than one block (ffmpeg emits a packet's last block whole where the DLL
cuts it to the decoded size). It streams both sides, so it needs no disk
space:

```sh
find game_gog -iname '*.bik' -print0 | xargs -0 tools/tests/bink-oracle.py
```
