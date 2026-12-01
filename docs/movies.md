# Movies (Bink)

The original game plays Bink 1 movies through `binkw32.dll`. The remaster
replaces that dependency with `platform::movie`, implemented on FFmpeg
(demuxing and decoding) and SDL3 (audio output). The intro
(`Art\Movies\CivComplete.bik`) and end-of-game movies (`victory_movie.bik`,
`race.bik`) play with sound, and any key or click skips them as in the
original.

| File | What |
|---|---|
| `civ3/engine/graphics/movies.cpp` | `civ3::MoviePlayer` (original `0x0062ba10`..`0x0062bb84`): runs the game's playback and input-skip loop over `platform::movie`. |
| `platform/include/platform/movie.h`, `platform/src/video/movie.cpp` | `platform::movie` (`open`, `close`, `waiting`, `frame`): frame pacing, clipping, and blitting into the virtual display. |
| `platform/include/platform/host/bink.h`, `platform/src/video/bink_movie.cpp` | `bink::Movie`: FFmpeg demuxing and decoding, YUV-to-RGB conversion, SDL audio stream, and audio-driven playback clock. |

## How the game plays movies

`civ3::MoviePlayer::play(path, x, y, ...)` opens a `platform::movie::Playback`
at window-relative offset `(x, y)`, hides the cursor, and loops until the
movie finishes or input clears `key_swallowed`:

```cpp
playback = platform::movie::open(path, x, y);
show_cursor(false);
for (;;) {
    while (platform::movie::waiting(*playback)) {
        engine::pump_keyboard();
        engine::pump_mouse();
    }
    if (!key_swallowed()) break;
    if (!(frame() & 0xff)) break;
}
show_cursor(true);
// ~MoviePlayer() calls platform::movie::close(playback)
```

For the intro, the game first requests a temporary 640×480 display mode. On
success it plays at `(0, 60)`, letterboxing the 640×360 movie, and restores
the previous mode afterward. If the mode switch fails, it plays centred in
the current screen at `((W - 640) / 2, (H - 360) / 2)`.

## Decoding

FFmpeg is always built from a pinned release (`cmake/FFmpeg.cmake`, `n9.1`)
with only the `bink` demuxer and the `bink`, `binkaudio_dct`,
`binkaudio_rdft`, and `pcx` decoders enabled (on Windows, FFmpeg comes from
vcpkg).

`bink::Movie::open` opens the file with `libavformat`'s `bink` demuxer using
a `file:` URL (preventing a `:` in the install path from being treated as a
protocol) and skips `avformat_find_stream_info` because the Bink header
already describes every stream. Video uses FFmpeg's `bink` decoder; the first
audio track uses `binkaudio_dct` (planar float) or `binkaudio_rdft`
(interleaved float), matching Bink's default of playing track 0.

`decode_to(n)` reads packets until video frame `n` is decoded, decoding and
queuing any interleaved audio packets along the way. Bink stores about 0.78 s
of audio with the first frame and roughly one frame's worth with each
following frame, keeping the audio queue ahead of video. Seeking backwards
rewinds to frame 0 and flushes decoders. Decode errors log warnings: a bad
video frame retains the previous picture (nothing is drawn before the first
frame succeeds), and a bad audio packet is skipped.

Every shipped Civ3 movie is Bink revision `'i'`, which FFmpeg reports as
video range (16–235). Conversion to XRGB8888 uses BT.601 in 16.16 fixed
point, with each chroma sample covering 2×2 pixels; full-range files
(revision `'k'`) use full-range coefficients.

## Presentation

`platform::movie::frame()` decodes the current 1-based frame, starts playback
on the first frame, converts the picture into `Playback`'s 32-bit pixel
buffer, copies the rectangle clipped to the current display mode into
`display::screen()` at `(x, y)` plus the window origin, and calls
`display::damage()` and `display::present()`. Movies bypass JGL, matching
the original `BinkBuffer`.

## Sound and timing

- **Audio output.** Decoded float32 audio goes to SDL's default playback
  device (`SDL_OpenAudioDeviceStream`) at the movie's sample rate and channel
  count, scaled by `[Audio] MasterVolume` from `civ3remaster.ini`. The game's
  in-game volume sliders do not affect movies, as in the original. If no
  audio driver or device is available, or the device does not open within 2
  seconds (`docs/audio.md`, "Output"), the movie plays silently on the wall
  clock.
- **Clock.** Frame `k` (0-based from the first decoded frame) is due at
  `k * fps_den / fps_num` seconds. The clock tracks audio playback:
  - SDL's stream get-callback (`on_pull`) records how many bytes the device
    has consumed and when. Between callbacks, steady-clock wall time
    interpolates, minus one device buffer of latency.
  - Callbacks that consume no new data (audio ended or starved) leave the
    anchor unchanged so wall time carries playback forward without stalling.
  - Frame 1 stays displayed until the device pulls its first buffer, for at
    most 0.25 s.
  - The clock is monotonic and never runs backwards.
- **Pacing.** `platform::movie::waiting()` returns `true` while the clock is
  ahead of the next frame's due time, sleeping up to 2 ms per call so
  `MoviePlayer::play()` pumps input without spinning a core. Frames are never
  skipped; if decoding falls behind, the next frame renders immediately.
- **Teardown.** `platform::movie::close()` destroys the `Playback` and its
  SDL audio stream, stopping sound immediately.

## Settings and debugging aids

- `[Audio] MasterVolume` in `civ3remaster.ini` scales movie audio.
- `[Debug] SkipIntro=1` causes `platform::movie::open` to return `nullptr`
  for `CivComplete.bik`, skipping the intro.
- `CIV3R_DETERMINISTIC=1` skips all movies, since movie pacing tracks the
  audio device rather than the virtual clock.
- `CIV3R_BINK_REPLACE=<file>` opens the specified file (host path starting
  with `/`, or game-relative path) instead of any movie requested by the
  game.
- `CIV3R_BINK_AUDIO_DUMP=<file.wav>` writes the queued movie audio (after
  `MasterVolume`) as 16-bit PCM WAV, updating the RIFF header on every write
  so the file stays valid if the game exits mid-movie.

## Known gaps

- Only the first audio track plays (`BinkSetSoundTrack`, `BinkSetVolume`, and
  `BinkPause` were unused by the original executable and are not needed).
- Every frame blits the full decoded rectangle rather than dirty rects
  (trivial at 640×360).
- Latency estimation assumes one device buffer; sound servers with deeper
  buffering may show video slightly early.
- Under SDL's `dummy` audio driver, playback runs ~0.5% fast because the
  clock follows that driver's consumption rate.
