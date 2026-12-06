# Bink 1 container

Evidence tags: **[DLL addr]** = `game_gog/Conquests/binkw32.dll` (image base
0x30000000), function and approximate address; **[wiki]** = MultimediaWiki
`Bink_Container`; **[files]** = observed on the 10 game `.bik` files and
cross-checked against `ffprobe -show_packets` as a black box.

All multi-byte numbers are little-endian unsigned 32-bit unless stated.
[wiki; DLL `_BinkOpen@8` 0x30003d90 reads the header as 11 dwords]

## 1. File header (44 bytes)

| Offset | Field | Meaning |
|---|---|---|
| 0 | `signature` | bytes `'B' 'I' 'K'` + revision byte |
| 4 | `size_minus_8` | file size minus 8 |
| 8 | `frames` | number of frames |
| 12 | `largest_frame` | size in bytes of the largest frame |
| 16 | `frames_again` | number of frames again; the DLL uses *this* one as the index table length |
| 20 | `width` | video width in pixels |
| 24 | `height` | video height in pixels |
| 28 | `fps_num` | frame rate dividend |
| 32 | `fps_den` | frame rate divider |
| 36 | `video_flags` | see 1.2 |
| 40 | `audio_tracks` | number of audio tracks |

Evidence: the DLL reads exactly 0x2c bytes at offset 0 [DLL 0x30003d90, the
`(…)(…, 0, &hdr, 0x2c)` read call] and uses the dwords as: [0] signature,
[1] size (later `+ 8` as total stream length), [2] frames (rejected when 0),
[3] largest frame (allocation size of the frame buffer), [4] index length
(`[4]*4 + 4` bytes of index are allocated and read), [5] width, [6] height,
[7] fps dividend, [8] fps divider, [9] flags, [10] track count (three
arrays of `[10]*4` bytes are allocated and read). Field names per [wiki].

### 1.1 Signature and revision

The DLL compares the first dword against exactly four values and otherwise
fails with "Not a Bink file." [DLL 0x30003d90]:

| dword | bytes | revision |
|---|---|---|
| 0x664b4942 | `BIKf` | f |
| 0x674b4942 | `BIKg` | g |
| 0x684b4942 | `BIKh` | h |
| 0x694b4942 | `BIKi` | i |

So this DLL rejects `BIKb`, `BIKd`, `BIKk`, `KB2?`, and everything else.

The revision changes video decoding only. The DLL records it as two internal
flag bits handed to the video frame decoder [DLL 0x30003d90, just after the
scaling switch; the flag word is the 13th argument of the video decoder call
in `_BinkDoFrame@4` 0x30005f40]:

- revision f or g: internal flags `0x10000 | 0x8000`
- revision h: internal flag `0x8000`
- revision i: neither

What those bits change inside the video decoder is the video spec's subject.
[wiki] adds that f and g store the chroma planes in the other order (Y, V, U).

`frames == 0` fails with "The file doesn't contain any compressed frames
yet." [DLL 0x30003d90].

### 1.2 Video flags

Bits the DLL reads from header dword 9 [DLL 0x30003d90]:

| Mask | Meaning |
|---|---|
| 0x00100000 (bit 20) | alpha plane present (the DLL allocates extra `w*h` alpha planes when set) |
| 0x00020000 (bit 17) | grayscale (copied into the decoder flags) |
| 0x70000000 (bits 28–30) | scaling mode, value `n = (flags >> 28) & 7` |

Scaling modes only change the *presented* size, not decoding: n = 1 or 2
doubles the height, 3 doubles the width, 4 or 5 doubles both; 0, 6 leave it
unchanged; 7 is treated as "no scaling" [DLL 0x30003d90 switch; names from
wiki: 1 height doubled, 2 height interlaced, 3 width doubled, 4 both doubled,
5 both interlaced]. [wiki] says bits 28–31; the DLL masks only 28–30.

All game files have `video_flags == 0` [files]. A decoder that supports only
that may reject files with bit 20 set (it changes the video packet contents)
and may ignore bit 17 and the scaling bits or reject them.

### 1.3 Frame rate

Frames per second = `fps_num / fps_den` [DLL 0x30003d90 computes the rounded
rate as `(fps_num + fps_den/2) / fps_den`, minimum 1, and the frame period
elsewhere from the same pair]. Frame `n` (0-based) is due at
`n * fps_den / fps_num` seconds. A safe parser must reject either being 0
(the DLL divides by `fps_den` unchecked).

### 1.4 Plane geometry implied by the header

The DLL derives decode buffer sizes as [DLL 0x30003d90]:

```
chroma_w = (((width  + 1) / 2) + 7) & ~7
chroma_h = (((height + 1) / 2) + 7) & ~7
luma_w   = 2 * chroma_w        luma_h = 2 * chroma_h
```

(luma padded to a multiple of 16, chroma to a multiple of 8; the visible
picture is the top-left `width` x `height`.) These are allocation sizes
only: the plane decoder works on the 8-aligned sizes given in the video
specification, which is what an implementation should use.

## 2. Audio track tables

Directly after the header, three arrays of `audio_tracks` dwords each, in
this order [DLL 0x30003d90: read sequentially into three buffers; in the
"from memory" path they are at header+44, +44+4T, +44+8T and the frame index
at +44+12T]:

1. `max_decoded[t]` — largest decoded size, in bytes of 16-bit PCM, of any
   one audio packet of the track. The DLL rounds it up to a multiple of 256
   and uses it as the size of its decoded-sound ring buffer. ([wiki] calls
   this "two bytes unknown, two bytes channels"; the DLL treats it as one
   dword, and in every game file it is 138240, equal to the largest per-packet
   decoded size actually present [files].) A safe decoder must not trust it.
2. `rate_flags[t]` — low 16 bits: sample rate in Hz; high 16 bits: flags.
3. `track_id[t]` — track ID.

Flags, as bits of the whole dword [DLL 0x30003d90, track-open loop]:

| dword mask | bit of the 16-bit flags | Meaning |
|---|---|---|
| 0x80000000 | 15 | Bink Audio, RDFT variant |
| 0x40000000 | 14 | 16-bit output (`bits = 8 + 8*bit`) |
| 0x20000000 | 13 | stereo (`channels = 1 + bit`) |
| 0x10000000 | 12 | Bink Audio, DCT variant |

- The DLL opens a track only if `(dword & 0x90000000) != 0`; otherwise the
  track is silently unplayable.
- Transform choice passed to the audio decoder constructor
  (`FUN_3000cd40(rate, channels, use_dct)` at 0x3000cd40):
  `use_dct = bit 15 clear AND bit 12 set`. So bit 15 wins: RDFT.
- Game files: DCT movies have flags 0x7000, RDFT movies 0xE000 [files].
- When bit 14 is clear the DLL still decodes 16-bit and converts to 8-bit
  for the device only (takes the high byte) [DLL `FUN_30004e00` 0x30004e00];
  decoding is unaffected.

Track selection: the DLL plays the track whose `track_id` equals the
requested ID, default ID 0 [DLL 0x30003d90: globals at 0x30054070/0x30054074
default to count 1, ID 0; `_BinkSetSoundTrack@8` changes them]. In all game
files there is one track with ID 0 [files].

## 3. Frame index

After the track tables: `frames + 1` dwords [DLL: `frames_again*4 + 4`
bytes; wiki].

- `offset[n] = entry[n] & 0xFFFFFFFE` — absolute file offset of frame `n`
  [DLL `FUN_30004d30` 0x30004d30 masks with 0xfffffffe].
- `keyframe[n] = entry[n] & 1` [DLL `_BinkDoFrame@4` passes
  `entry[n] & 1` to the video decoder; `_BinkOpen@8` tests the same bit].
  No other bits are masked by the DLL.
- `size[n] = offset[n+1] - offset[n]` [DLL 0x30004d30]. The last entry is
  the end of the last frame, equal to the file size in all game files [files].

Header size is therefore `44 + 12*audio_tracks + 4*(frames+1)`; in all game
files `offset[0]` equals exactly that [files].

## 4. Frame layout

A frame is the `size[n]` bytes at `offset[n]`. [DLL `_BinkDoFrame@4`
0x30005f40; wiki; files]

```
for each audio track t in 0..audio_tracks (all tracks, in header order):
    u32 length                      // 0 = no audio for this track in this frame
    if length != 0:
        u32 decoded_bytes           // counted inside `length`
        u8  payload[length - 4]     // Bink Audio bitstream
video packet = every remaining byte of the frame
```

- `length` counts the bytes that follow it for this track, i.e. the
  `decoded_bytes` dword plus the payload. The next track (or the video
  packet) starts at `position_after_length_field + length` [DLL: `next =
  (ptr + 4) + length`].
- `length == 0`: nothing follows for that track; the DLL does not read a
  `decoded_bytes` dword [DLL: guarded by `length != 0`].
- `decoded_bytes` is the amount of sound this packet decodes to, in **bytes
  of 16-bit PCM over all channels** (samples per channel =
  `decoded_bytes / 2 / channels`). [wiki] calls it "number of samples";
  the DLL compares it against byte counts returned by the block decoder, and
  on the game files the sum of `decoded_bytes / 4` over a stereo movie equals
  `frames * fps_den / fps_num * 44100` to within one sample [files].
- **Bytes given to the audio decoder:** `payload`, i.e. frame bytes
  `[p+8, p+4+length)` where `p` is the position of the `length` field. The
  DLL calls its block decoder (`FUN_3000cf20` 0x3000cf20: in = bitstream
  pointer, out = PCM pointer, PCM byte count, advanced bitstream pointer)
  repeatedly, each call producing one block, until `decoded_bytes` bytes
  have been produced; the final block's output is truncated to what remains
  of `decoded_bytes`. The loop is driven by `decoded_bytes`, not by the
  payload length, so a safe decoder must additionally stop at the payload end.
- **Bytes given to the video decoder:** everything after the last track's
  record up to the end of the frame, together with `keyframe[n]`. The DLL
  passes only a start pointer; a safe decoder bounds it at the frame end.
- Audio is not spread evenly: in the game files the first frame carries
  138240 decoded bytes, most later packets 7680, the last one a remainder,
  and roughly a quarter of the frames have `length == 0` [files]. Decoded
  audio must simply be appended in frame order.
- `ffprobe` reports per-packet sizes equal to `length` for audio and to the
  remainder for video, and keyframe flags equal to bit 0, on every frame of
  every game movie [files].

## 5. Validation a safe parser must do

The DLL performs none of these beyond the signature and `frames != 0`
checks; each line is a place where it would read or write out of bounds.

1. File at least 44 bytes; signature `BIK` + one of `f g h i`.
2. `frames != 0`; `frames_again == frames` (true in all game files); pick a
   sane cap so `4*(frames+1)` cannot overflow or exhaust memory, and require
   the index to fit in the file.
3. `width != 0`, `height != 0`, each ≤ 32767 [wiki limit]; padded plane
   sizes computed in checked/64-bit arithmetic.
4. `fps_num != 0`, `fps_den != 0`.
5. `audio_tracks` ≤ 256 [wiki limit; the DLL has none] and the three tables
   fit in the file.
6. For a track to be played: `(rate_flags & 0x90000000) != 0`, sample rate
   != 0.
7. Index: `offset[0] >= 44 + 12*audio_tracks + 4*(frames+1)`; offsets
   non-decreasing; `offset[frames] <=` actual file size. Do not use
   `size_minus_8` or `largest_frame` for bounds; size buffers from the index.
8. Per frame, for each track: 4 bytes available for `length`; if non-zero,
   `length >= 4` and `length <=` bytes left in the frame.
9. Do not trust `decoded_bytes` or `max_decoded` for allocation: cap the
   audio produced by a packet by what its payload can actually decode to,
   and treat a packet whose payload runs out early as an error for that
   packet only.
10. A video packet may be empty or short; that is the video decoder's error
    to report, not a parser panic.

## 6. Game file header values (test data)

Six files are byte-identical (md5 8d1d24f3adb3e7ccc27406fdc5991429):
`Art/Movies/CivComplete.bik`, `Art/Movies/intro.bik`,
`civ3PTW/Art/Movies/Gold intro.bik`, `civ3PTW/Art/Movies/x_intro.bik`,
`Conquests/Art/Movies/CivComplete.bik`, `Conquests/Art/Movies/Conquests.bik`.

| File | rev | file size | frames | largest_frame | w x h | fps_num/fps_den | flags | track: rate, flags | offset[0] | audio packets / empty frames | total decoded_bytes |
|---|---|---|---|---|---|---|---|---|---|---|---|
| the six identical files | i | 33490228 | 2824 | 61520 | 640x360 | 10000000/333667 | 0 | 44100, 0x7000 (DCT, stereo, 16-bit) | 11356 | 2148 / 676 | 16621744 |
| `intro.bik` (install root) | i | 37580128 | 2824 | 69944 | 640x480 | 10000000/333667 | 0 | 44100, 0x7000 | 11356 | 2148 / 676 | 16621744 |
| `Art/Movies/race.bik` | i | 27293572 | 2541 | 33296 | 640x360 | 30/1 | 0 | 44100, 0xE000 (RDFT, stereo, 16-bit) | 10224 | 1929 / 612 | 14941080 |
| `Art/Movies/security_briefing.bik` | i | 2330720 | 316 | 41412 | 320x240 | 2997/100 | 0 | 44100, 0xE000 | 1324 | 226 / 90 | 1859940 |
| `Conquests/Art/Movies/victory_movie.bik` | i | 15341332 | 1067 | 69348 | 640x360 | 30/1 | 0 | 44100, 0x7000 | 4328 | 800 / 267 | 6273960 |

In every file: `size_minus_8 == file size - 8`, `frames_again == frames`,
one audio track with `max_decoded == 138240` and ID 0, exactly one keyframe
(frame 0), `largest_frame ==` the largest index difference, and the last
index entry equals the file size. Smallest video packet seen: 92 bytes.

## 7. Open questions

- **Revision `k`**: this DLL rejects `BIKk`, so nothing about it (including
  the full-range colour the current player assumes) can be derived here.
  Supporting it needs another evidence source or must be dropped.
- **Revisions f, g, h**: accepted by the DLL, but no game file uses them, so
  the container rules above are untested for them (the header code path is
  shared, so no difference is expected).
- **Alpha, grayscale, scaling flags**: meanings above come from the DLL's
  open path and the wiki; no game file sets them.
- `frames` vs `frames_again` when they differ: the DLL sizes the index from
  `frames_again` and loops playback over `frames`; rejecting a mismatch is
  the safe choice.
