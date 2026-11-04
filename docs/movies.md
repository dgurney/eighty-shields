# Movies (Bink)

The game plays Bink 1 movies through the 16 `binkw32.dll` functions it imports. The
remaster implements them on FFmpeg (demuxing and decoding) and SDL3 (sound). The intro
`Art\Movies\CivComplete.bik` and the end-of-game movies `victory_movie.bik` and `race.bik` play
with their sound, and a key or click skips them as in the original.

| File | What |
|---|---|
| `hle/src/binkw32.cpp` | The imported API. It lays out the guest `BINK` and `BINKBUFFER` structs, paces frames for `BinkWait`, and blits to the virtual display. |
| `hle/include/hle/bink.h`, `hle/src/bink_movie.cpp` | `bink::Movie`: FFmpeg demuxing and decoding, YUV to RGB conversion, the SDL audio stream and the playback clock. |

## How the exe uses Bink

See `docs/re/exe-os.md` section 7 for the call sites. In short, the player object
(`FUN_0062ba10`) runs:

```
if (lpDS) BinkSetSoundSystem(BinkOpenDirectSound, lpDS)   // never: the replacement sound.dll has no DirectSound
BinkSetIOSize(0x9c4000)
bink = BinkOpen(path, BINKIOSIZE)          // fails if NULL or bink->ReadError
buf  = BinkBufferOpen(hwnd, bink->Width, bink->Height, BINKBUFFERAUTO)
BinkBufferSetOffset(buf, x, y)
ShowCursor(FALSE)
do {
    while (BinkWait(bink)) { pump key messages; pump mouse messages }   // a key or click clears "playing"
} while (playing && frame())                                         // frame() = FUN_0062bb00
ShowCursor(TRUE)
... BinkClose(bink); BinkBufferClose(buf)  (player destructor)

frame(): BinkDoFrame; if BinkBufferLock: BinkCopyToBuffer(bink, buf->Buffer, buf->BufferPitch,
         buf->Height, 0, 0, buf->SurfaceType), BinkBufferUnlock;
         BinkBufferBlit(buf, bink->FrameRects, BinkGetRects(bink, buf->SurfaceType));
         if FrameNum == Frames return false; BinkNextFrame; return true
```

For the intro, the exe first asks jgl for a temporary 640x480 mode (`ChangeDisplaySettings`).
On success it plays at (0, 60), so a 640x360 movie is letterboxed, and then restores the mode.
If the switch fails it plays centred in the current screen at ((W-640)/2, (H-360)/2).

## Guest structs

The exe reads only a few public fields. Both structs are zeroed guest allocations
(`hle::galloc`) laid out like the Bink 1.x SDK's `bink.h`. The offsets were checked against the
exe's code (0x0062ba10..0x0062bb84) and against the original `binkw32.dll`: `BinkGetRects`
writes +0x34/+0xb4, `BinkWait` reads +0x14/+0x18/+0x1c/+0xfc, and `BinkBufferSetOffset` writes
+0x50..+0x5c and reads +0x60. The host state (`Player`, `BinkBuffer`) is kept in maps keyed by
the struct's guest address.

| BINK | Field | Value |
|---|---|---|
| +0x00 / +0x04 | Width / Height | from the file |
| +0x08 | Frames | frame count |
| +0x0c | FrameNum | 1-based frame to show next; read by `BinkDoFrame`, advanced by `BinkNextFrame` (wraps to 1 after the last) |
| +0x10 | LastFrameNum | last frame decoded |
| +0x14 / +0x18 | FrameRate / FrameRateDiv | fps as a fraction (29.97 = 10000000/333667) |
| +0x1c | ReadError | 0; set to 1 if the file ends before the frame is reached |
| +0x20 | OpenFlags | as passed |
| +0x28 | Size | file size |
| +0x34 | FrameRects[8] | `{Left, Top, Width, Height}`; `BinkGetRects` writes one full-frame rect |
| +0xb4 | NumRects | -1 until `BinkGetRects`, then 1 |
| +0xf0 | NumTracks | audio tracks |
| +0xfc | Paused | 0 |

| BINKBUFFER | Field | Value |
|---|---|---|
| +0x00 / +0x04 | Width / Height | movie size |
| +0x08 / +0x0c | WindowWidth / WindowHeight | movie size |
| +0x10 | SurfaceType | 3 = `BINKSURFACE32` (B,G,R,0 bytes, the same as the screen buffer's 0x00RRGGBB) |
| +0x14 / +0x18 | Buffer / BufferPitch | guest pixel buffer, `Width * 4` |
| +0x50 / +0x54 | destx / desty | offset plus the window origin |
| +0x58 / +0x5c | wndx / wndy | offset as passed |
| +0x60 | wnd | HWND |

`BinkCopyToBuffer` always writes `BINKSURFACE32`, the type `BinkBufferOpen` chose; the exe passes it
back as the flags. The API supports only the exe's one call sequence:
- Calls that use the movie or buffer state trap, with the guest state, on a handle that `BinkOpen`
  or `BinkBufferOpen` did not return. `BinkGetRects` and `BinkBufferLock`/`Unlock` don't look the
  handle up.
- `BinkOpen` traps too with `BINKFILEHANDLE` or `BINKFROMMEMORY`. The exe never uses them.

## Decoding

FFmpeg is always built from a pinned release (`cmake/FFmpeg.cmake`, n9.0.2), reduced to the
`bink` demuxer and the `bink`, `binkaudio_dct` and `binkaudio_rdft` decoders. A system FFmpeg
might lack those codecs or predate the API used here.

`bink::Movie::open` opens the file with libavformat's `bink` demuxer. It uses a `file:` URL so
that a `:` in the install path cannot be taken for a protocol. It also skips
`avformat_find_stream_info`, because the Bink header already describes every stream. Video uses
FFmpeg's `bink` decoder. The first audio track uses `binkaudio_dct` (planar float) or
`binkaudio_rdft` (interleaved float); like real Bink, the remaster plays track 0 by default.
`decode_to(n)` reads packets until video frame `n` has been decoded. Audio packets met on the
way are decoded and queued at once. Bink stores about 0.78 s of sound with the first frame and
then roughly one frame's worth with each following frame, so the queue stays that far ahead of
the picture. Going back to an earlier frame seeks to the start, which the demuxer supports. Decode errors are logged as warnings. A video frame that fails keeps the previous picture
(nothing is shown until the first one decodes), and an audio packet that fails is skipped.

Every Civ3 movie is Bink revision 'i', which FFmpeg reports as video range (16-235). Conversion
to RGB uses BT.601 in 16.16 fixed point, with each chroma sample covering 2x2 pixels. Revision 'k'
files (full range) would use the full-range coefficients.

## Presentation

`BinkBufferBlit` copies each rect from the guest buffer straight into `display::screen()`. The
position is the `BinkBufferSetOffset` offset plus the window origin, clipped to the current
mode. It then calls `display::damage` and `display::present`, so the movie bypasses jgl as the
original BinkBuffer did. During the intro the virtual display is in its 640x480 mode, which the
window shows scaled. After the movie the exe restores the mode and redraws.

## Sound and timing

- The audio goes to an SDL audio stream on the default playback device (`SDL_OpenAudioDeviceStream`,
  float32, the file's rate and channels). SDL converts it to the device format. Samples are
  scaled by `MasterVolume` from `civ3remaster.ini`. The exe calls `BinkSetSoundSystem` only when
  sound.dll has a DirectSound object, and the replacement sound.dll has none. The real Bink then
  used its own DirectSound output, so movies always have sound. The game's own volume settings
  do not apply to movies, as in the original. If SDL has no audio driver or device, the movie plays silently and runs on the wall
  clock.
- **Clock.** Frame k (counted from the first `BinkDoFrame`) is due at `k * FrameRateDiv / FrameRate`
  seconds. The clock follows the audio device:
  - SDL's stream get-callback runs on the audio thread, under the stream lock, whenever the
    device asks for data. It records how much audio the stream had handed out and when. Between
    these requests the wall clock interpolates. The device's own buffer is subtracted as its
    playback latency.
  - Requests that find no new data (the sound has ended or starved) do not move the record, so
    the clock carries on with wall time and cannot hang.
  - Frame 1 stays up until the device takes its first data, for at most 0.25 s.
  - The clock never runs backwards.
- `BinkWait` returns 1 while the clock is before the frame's due time. It sleeps up to 2 ms per
  call, so the exe's wait-and-pump loop does not spin a core. Frames are never skipped: when
  behind, the exe simply decodes the next frame immediately.
- `BinkClose` destroys the stream, which stops the sound at once, then frees the decoders and the
  guest memory. Skipping with a key or click goes through the same path.

## Settings and debugging aids

- `civ3remaster.ini` `[Audio] MasterVolume` scales movie sound.
- `[Debug] SkipIntro=1` makes `BinkOpen` fail for `CivComplete.bik`, so the game skips the intro.
- With `CIV3R_DETERMINISTIC=1`, `BinkOpen` fails for every movie. Movie pacing follows the audio
  device, which the virtual clock does not control.
- `CIV3R_BINK_REPLACE=<file>` opens this file (a host path starting with `/`, or a guest path)
  instead of any movie the game asks for. Use it to play the end-of-game movies through the
  intro, or to test a missing file.
- `CIV3R_BINK_AUDIO_DUMP=<file.wav>` writes the audio exactly as queued (after MasterVolume) as a
  16-bit PCM WAV. The header is kept valid after every write, so the file is usable even when the
  process exits mid-movie.
- `CIV3R_LOG=trace` logs `bink: frame N due X s, clock Y s` for every frame.

## Test evidence

All runs were headless (`SDL_VIDEO_DRIVER=offscreen SDL_AUDIO_DRIVER=dummy`) against the
game's install, with `CIV3R_SCRIPT` taking screenshots.

| Test | Result |
|---|---|
| Intro, screenshots at 2 s and 12 s | 640x480 mode, movie at y=60..419, black bars. Compared with the system `ffmpeg` decode (swscale to rgb24) of the best-matching frame: max abs difference 3, mean 0.9 per channel; the bars are exactly 0. The final build gives the same result at 12 s (frame 355, max diff 3). |
| Intro, Escape at 20 s | `BinkClose` at frame 599 of 2824, mode back to 1024x768, main menu drawn normally. |
| Intro to its end (94 s) | All 2824 of 2824 frames, then `BinkClose`; the mode is restored, and the main menu is identical to the one reached with Escape. Frame-to-frame gap median 33 ms, p95 35 ms; frames shown 0.7 ms after their due time on average, 8 ms at most. |
| Frame pacing (`CIV3R_LOG=trace`, 30 s of the intro) | 899 frames; frame-to-frame wall gap median 33 ms, p95 34 ms, min 30 ms (one 71 ms gap at the start while the device opens); frames shown 0.5 ms after their due time on average, 4 ms at most. Playback runs at 1.0055x wall time because SDL's dummy driver consumes audio 0.5% fast (it sleeps 23 ms per 23.2 ms buffer); the picture follows the sound. |
| Audio content | Each `CIV3R_BINK_AUDIO_DUMP` matches `ffmpeg -f s16le` of the same file within 1 LSB. The intro (DCT) and `victory_movie.bik` (DCT) played to the end give their whole tracks (94.259 s and 35.570 s, exactly the reference lengths); `race.bik` (RDFT) was checked up to the skip (20.7 s). |
| `MasterVolume=0.5` | The dump of `security_briefing.bik` (RDFT) matches the reference passed through `-af volume=0.5` within 1 LSB. |
| `victory_movie.bik` via `CIV3R_BINK_REPLACE`, played to the end | 1067 of 1067 frames, `BinkClose`, main menu. |
| `race.bik`, clicked at 20 s | `BinkClose` at frame 600 of 2541, main menu. |
| `security_briefing.bik` (320x240) to the end | At (0,60) in the 640x480 mode; 316 of 316 frames; main menu. |
| Missing file (`CIV3R_BINK_REPLACE` to a nonexistent path) | `BinkOpen ... file not found`, the mode is restored, main menu. |
| No audio (`SDL_AUDIO_DRIVER=nosuchdriver`) | "no audio ... movies play silently"; 316 frames at exactly 1.0000x wall time; normal end. |
| `[Debug] SkipIntro=1` | `BinkOpen ... skipped`, the mode is restored, main menu. |
| `quit` (process exit) in the middle of a movie | Clean exit, code 0; the WAV dump is still valid. |
| No 640x480 mode (temporary local `display.cpp` edit, reverted) | The exe falls back to centring. The 640x360 region at (192, 204) = ((1024-640)/2, (768-360)/2) matches reference frame 146 (mean abs diff 0.16; a one-pixel offset in any direction matches worse). Nothing is drawn outside it, and Escape returns to the main menu. |

## Known gaps

- Only the first audio track plays, and `BinkSetSoundTrack`, `BinkSetVolume` and `BinkPause`
  are not imported by the exe and not implemented.
- `BinkGetRects` always reports the full frame. The original reports dirty rects, but redrawing
  640x360 is trivial.
- The latency estimate is one device buffer. A device or sound server with deeper buffering
  shows the picture slightly early. Real hardware (PipeWire) was not exercised in automated
  tests, which used the dummy driver.
- With the dummy audio driver, movies run about 0.5% fast because the clock follows that
  driver's consumption rate.
