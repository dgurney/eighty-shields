# Movies (Bink)

`civ3-movie` replaces `binkw32.dll` using FFmpeg (demuxing and decoding) and
SDL3 (audio playback via `civ3_audio::playback::Playback`). It plays the intro
(`Art\Movies\CivComplete.bik`) and victory movies (`victory_movie.bik`,
`race.bik`); any key or click skips playback.

## Files

| Path | Role |
|---|---|
| `crates/ui/src/engine/graphics/movies.rs` | `MoviePlayer`: playback and input-skip loop |
| `platform/movie/src/lib.rs`, `playback.rs` | Public API (`open`, `Playback`), screen presentation, audio output |
| `platform/movie/src/ffmpeg.rs`, `video.rs`, `clock.rs`, `wav.rs` | FFmpeg wrappers, BT.601 YUV→XRGB8888 conversion, audio clock, WAV dump |

## Decoding and presentation

- FFmpeg is built from a pinned release (`cmake/FFmpeg.cmake`, or vcpkg on
  Windows) with only the `bink` demuxer and `bink`, `binkaudio_dct`, and
  `binkaudio_rdft` decoders enabled.
- Files open with a `file:` URL (avoiding protocol parsing on paths with `:`)
  and skip `avformat_find_stream_info` since Bink headers describe all streams.
  Track 0 audio is decoded and queued as packets are read forward.
- Revision `'i'` (all shipped movies) converts with video-range BT.601 (16–235);
  revision `'k'` uses full range. Bad video frames retain the previous image;
  bad audio packets are skipped.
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
