# Bink 1 audio packet decoder (DCT and RDFT)

Scope: turning the bytes of one audio packet of one track into interleaved
`f32` PCM. Splitting a frame into packets is the container's job.

Evidence is cited as `[DLL 0x…]` (function or data address in
`game_gog/Conquests/binkw32.dll`, image base 0x30000000), `[wiki]`
(MultimediaWiki `Bink_Audio` / `Bink_Container`), or `[oracle]` (decoded PCM of
the system `ffmpeg` binary compared with a prototype of this document).
The DLL has no revision-dependent audio behaviour: its audio set-up takes only
the sample rate, the channel count, and the DCT flag `[DLL 0x3000cd40, called
from _BinkOpen@8 and _BinkOpenTrack@8 0x30007b50]`. Everything below therefore
applies unchanged to revisions `f`–`k`.

## 1. Inputs

From the track's entry in the file header (a 32-bit word: sample rate in the
low 16 bits, flags in the high 16 bits `[DLL 0x30007b50]`, `[wiki]`):

| Item | Source |
|---|---|
| `rate` | low 16 bits |
| `stereo` | bit 29 of the word (bit 13 of the 16-bit flags) |
| `dct` | bit 28 set **and** bit 31 clear; otherwise the track is RDFT `[DLL _BinkOpen@8 near 0x30003d90, the test before the call to 0x3000cd40]` |
| 16-bit output | bit 30; only tells the DLL's caller whether to narrow the result to 8 bits. Ignore it: the decoder always produces 16-bit-scaled samples `[DLL 0x30007b50, 0x30007c90]` |

The game's files use flags 0x7000 (DCT, stereo) and 0xe000 (RDFT, stereo), all
at 44100 Hz.

`channels = 2` if `stereo`, else `1`.

## 2. Derived parameters

`[DLL 0x3000cd40]`

```
n = 2048 if rate >= 44100, 1024 if rate >= 22050, else 512
if dct:
    transform_channels = channels      # each channel has its own transform
    band_rate = rate
else:                                  # RDFT
    transform_channels = 1             # one transform of interleaved samples
    band_rate = rate * channels
    n = n * channels
half    = n / 2
nyquist = (band_rate + 1) / 2          # integer division
```

So a 44100 Hz stereo track has `n = 2048` per channel for DCT and `n = 4096`
(2048 sample frames, interleaved L R L R …) for RDFT. (The frame sizes in the
wiki are twice the DLL's; the DLL's are the ones that decode the game's files
`[oracle]`.)

Per block the decoder produces `n * transform_channels` interleaved values,
called a *block buffer* below. For every supported combination this is
`n_base * channels` values, at most 4096.

```
overlap = n * transform_channels / 16     # interleaved values, not sample frames
scale   = 2 / sqrt(n)                     # single precision in the DLL
```

### Bands

`CRITICAL_FREQS` is the 25-entry table `[DLL data 0x30063c70]`:

```
0, 100, 200, 300, 400, 510, 630, 770, 920, 1080, 1270, 1480, 1720, 2000,
2320, 2700, 3150, 3700, 4400, 5300, 6400, 7700, 9500, 12000, 15500
```

(The leading 0 is part of the table. The 24500 entry that the wiki lists is not
in this DLL; with it the game's files would not decode.)

```
num_bands = number of leading entries i (0 <= i < 25) with CRITICAL_FREQS[i] < nyquist
for i in 0..num_bands:
    bands[i] = CRITICAL_FREQS[i] * half / nyquist      # integer division, u32 is enough
    if bands[i] == 0: bands[i] = 1
bands[num_bands] = half
```

`num_bands` stops at the first entry that is `>= nyquist` (25 if none is).
For 44100 Hz stereo, both variants give 25 bands; RDFT (`half` 2048,
`nyquist` 44100) gives `1, 4, 9, 13, 18, 23, 29, 35, 42, 50, 58, 68, 79, 92,
107, 125, 146, 171, 204, 246, 297, 357, 441, 557, 719, 2048`, and DCT
(`half` 1024, `nyquist` 22050) gives the same list ending in 1024.

Band edges are in units of two coefficients: band `k` starts at coefficient
index `bands[k] * 2`.

## 3. Bit reader

The data is a sequence of 32-bit little-endian words; bits are taken from the
least significant bit of each word first, and a value of `w` bits has its
first-read bit as its least significant bit `[DLL 0x3000cf20, 0x3000d3f0]`.
Equivalently: treat the bytes as one little-endian integer and read `w` bits
at bit position `pos` as `(data >> pos) & ((1 << w) - 1)`.

A read that would pass the end of the packet is an error (the DLL does not
check; an implementation must).

## 4. Packet layout

```
u32 little-endian   decoded_bytes: size of the packet's output as 16-bit PCM
                    (2 bytes per interleaved value)
block data          one or more blocks
```

`[DLL _BinkDoFrame@4 0x30005f40 loop around the call to 0x3000cf20; same loop
in _BinkGetTrackData@8 0x30007c90]`, `[wiki]`. A packet of length 0 in the
container means no audio for that frame; a packet shorter than 4 bytes carries
nothing.

Decoding loop of the DLL:

```
remaining = decoded_bytes
pos = 0                                  # bit position in the block data
while remaining != 0:
    decode one block at pos (section 5); it yields `emit` values (section 7)
    produced = min(emit * 2, remaining)  # bytes
    output the first produced / 2 values of what the block yields
    remaining -= produced
    pos = round pos up to a multiple of 32
```

Each block starts on a 32-bit boundary of the block data (the DLL hands the
next block the address of the first word it has not fetched, `[DLL 0x3000cf20
end, write through param_5]`).

In the game's files the first non-empty packet holds 18 blocks
(`decoded_bytes` 138240), later ones hold one block (7680) or are empty, and
only the last non-empty packet of a file has a `decoded_bytes` that ends
inside a block.

Stream-level difference from the oracle `[oracle]`: FFmpeg outputs every
decoded block in full and does not cut the last one to `decoded_bytes`, so its
PCM is longer than the DLL's by `(7680 - last decoded_bytes) / 2` interleaved
values at the very end (150 to 3150 sample frames in the game's files).
Up to the DLL's length the two agree. Recommended: follow the DLL (truncate),
and have the comparison against FFmpeg require equality over the decoder's
whole output plus an FFmpeg surplus of less than one block.

For robustness: stop with an error if a block cannot be read completely; the
loop then terminates on any input because every block consumes bits. If
`decoded_bytes` is not a multiple of `2 * channels`, drop the partial sample
frame.

## 5. One block

`[DLL 0x3000cf20, 0x3000d3f0]`

```
if dct: skip 2 bits                         # once per block, purpose unknown
for each transform channel c in 0..transform_channels:
    coef = array of n values, all 0
    coef[0] = get_float()
    coef[1] = get_float()
    for k in 0..num_bands:
        v = read 8 bits
        quant[k] = 10 ^ (v * 0.0664)        # see "Quantisers"
    read_coefficients(coef, quant)
    channel c's n samples = inverse_transform(coef)     # section 6
```

There is no per-block flag other than the two skipped bits of the DCT variant
(RDFT blocks have none).

### get_float

Read 29 bits as one value `x` (or, equivalently, 5 bits then 23 bits then
1 bit):

```
exponent = x & 0x1f            # first 5 bits
mantissa = (x >> 5) & 0x7fffff # next 23 bits
sign     = (x >> 28) & 1       # last bit
value    = mantissa * 2^(exponent - 23), negated if sign is 1
```

`[DLL 0x3000cf20; the scale comes from a table of 24 doubles at 0x30063cd8,
entry e = 2^(e-23)]`. The table has no entries for exponents 24–31; compute the
formula for them (the game's files do not use them).

### Quantisers

`quant[k] = pow(10.0, (double)v * (double)0.0664f)` rounded to `f32`, where
`0.0664f` is the single-precision constant with bit pattern 0x3d87fcb9
`[DLL 0x3000d111–0x3000d131, constants 0x30047778 and 0x30047780]`. The DLL
does not clamp `v` (the wiki's `min(v, 95)` is not in this DLL); `v` up to 255
stays finite in `f32`.

### read_coefficients

```
i = 2                    # coefficient index
k = 0                    # next band whose quantiser has not been taken yet
q = 0.0                  # current quantiser
while i < n:
    if read 1 bit == 1:
        j = i + RLE_LENGTHS[read 4 bits] * 8
    else:
        j = i + 8
    if j > n: j = n
    width = read 4 bits
    if width == 0:
        # coef[i..j] stay 0
        i = j
        while bands[k] * 2 < j:
            q = quant[k]; k += 1
    else:
        while i < j:
            if i == bands[k] * 2:
                q = quant[k]; k += 1
            v = read `width` bits
            if v != 0:
                negative = read 1 bit
                coef[i] = (negative ? -v : v) * q
            i += 1
```

`RLE_LENGTHS` `[DLL data 0x30063c60]`, `[wiki]`:

```
2, 3, 4, 5, 6, 8, 9, 10, 11, 12, 13, 14, 15, 16, 32, 64
```

Notes:

- The run flag comes first, then (if set) the 4-bit run code, then the 4-bit
  width. Width 1–15 is the number of bits of each magnitude in the run; the
  sign bit follows each non-zero magnitude directly.
- Because `bands[0]` is 1, the first coefficient (`i == 2`) always takes
  `quant[0]`, so the initial value of `q` is never used.
- `k` never passes `num_bands`: `bands[num_bands] * 2 == n` is neither `< j`
  nor ever equal to an `i` inside the loop. An implementation should still
  bound `k` (duplicate band edges are possible only at sample rates far below
  anything real, where the single `if` in the non-zero path can fall behind;
  keep the `if`/`while` distinction exactly as written to match the DLL).
- The multiplication is `(f32)(integer) * q` in single precision.

## 6. Inverse transforms

Both transforms are unnormalised, of length `n`, and are followed by the same
scaling (section 7). The DLL uses single precision throughout
`[DLL 0x300281c0 (RDFT, called with direction -1), 0x30028370 (DCT, called
with direction +1), helpers 0x300285f0–0x3002d070]`. Any algorithm that
computes the sums below within floating-point error is acceptable; unit-test
the chosen crate against the direct O(n²) sums.

### DCT variant

```
x[t] = sum over j in 0..n of  coef[j] * cos(pi * j * (2t + 1) / (2n)),   t in 0..n
```

This is a DCT-III whose first term is `coef[0]`, not `coef[0] / 2`. With a
library whose DCT-III is `in[0]/2 + sum_{j>=1} in[j] cos(pi j (t + 1/2) / n)`
(the usual convention, e.g. `rustdct`'s `Dct3`), double `coef[0]` first.

### RDFT variant

`coef` holds a half spectrum: `R[0] = coef[0]`, `R[n/2] = coef[1]`, and for
`m` in `1..n/2`: `R[m] = coef[2m]`, `I[m] = coef[2m + 1]`.

```
x[t] = (R[0] + R[n/2] * (-1)^t) / 2
     + sum over m in 1..n/2 of ( R[m] * cos(2 pi m t / n) + I[m] * sin(2 pi m t / n) )
```

With an unnormalised complex-to-real inverse FFT (`x[t] = sum over all n bins
of X[m] e^{+2 pi i m t / n}` with the upper half implied by conjugate symmetry,
e.g. `realfft`'s inverse), pass

```
X[0]   = R[0] / 2
X[n/2] = R[n/2] / 2
X[m]   = (R[m] - i * I[m]) / 2        for m in 1..n/2
```

`x` is the interleaved block buffer for RDFT (for stereo `x[0]` is left,
`x[1]` right, and so on) `[oracle]`.

## 7. Scaling, interleaving, overlap, and output

### DLL (16-bit) `[DLL 0x3000cf20]`

1. Each transform output value is multiplied by `scale = 2 / sqrt(n)`, rounded
   to the nearest integer (x87 default rounding, ties to even), and clamped to
   −32768…32767.
2. The block buffer `buf` of `n * transform_channels` values is formed: for
   RDFT (and mono DCT) it is the transform output in order; for stereo DCT
   `buf[2t] = left[t]`, `buf[2t + 1] = right[t]`.
3. Cross-fade with the previous block, skipped for the first block decoded
   after the track is opened:

   ```
   for i in 0..overlap:
       buf[i] = floor((tail[i] * (overlap - i) + buf[i] * i) / overlap)
   ```

   `i` runs over **interleaved** values, so for stereo the left sample of frame
   `t` has weight `2t / overlap` and the right sample `(2t + 1) / overlap`.
   (The DLL divides as unsigned 32-bit and keeps the low 16 bits, which for the
   power-of-two `overlap` equals the floor division shown.)
4. `tail` = the last `overlap` values of `buf` (after step 3), kept for the
   next block. The state persists across packets.
5. The block yields the first `emit = n * transform_channels - overlap` values
   of `buf`; the last `overlap` values are not output, they only feed the next
   block's cross-fade.

For 44100 Hz stereo, either variant: block buffer 4096 values, `overlap` 256
values (128 sample frames), `emit` 3840 values = 1920 sample frames =
7680 bytes.

### Float formulation to implement

Same steps without rounding or clamping, on `f32`:

```
buf value = transform output * (2 / sqrt(n)) / 32768
cross-fade: buf[i] = (tail[i] * (overlap - i) + buf[i] * i) / overlap
```

This is what the oracle does `[oracle]`: with the interleaved weights above, a
double-precision prototype of this document matches FFmpeg's `f32` PCM to
within 6e-7 (see Validation); per-channel weights (`t / (overlap / 2)` for
both channels) differ from it by up to 2.5e-3, so the interleaved index
matters. FFmpeg's output is not clamped and exceeds ±1.0 in places (peak 1.154
in `security_briefing.bik`); clamp or not as the audio sink requires, but
compare with the oracle before clamping.

## 8. Validation performed

Prototype (Python/numpy, double precision, direct transforms) against
`ffmpeg -i <movie> -vn -f f32le -acodec pcm_f32le` (FFmpeg 8.1.2), whole
files, values counted as interleaved `f32`:

| Movie | Variant | Prototype values | FFmpeg values | Difference | Max abs error over the common length |
|---|---|---|---|---|---|
| `Conquests/Art/Movies/victory_movie.bik` | DCT | 3136980 | 3137280 | 300 = (7680 − 7080) / 2 | 5.24e-6 (value index 1; 7.95e-7 elsewhere) |
| `Art/Movies/security_briefing.bik` | RDFT | 929970 | 933120 | 3150 = (7680 − 1380) / 2 | 5.26e-7 |
| `Art/Movies/race.bik` | RDFT | 7470540 | 7472640 | 2100 = (7680 − 3480) / 2 | 5.61e-7 |

The length differences are exactly the truncation of the last block described
in section 4. A single-precision implementation should stay well under 1e-4;
that is a reasonable test tolerance.

## 9. Not exercised by the game's files

Taken from the DLL's code only, with no file to test against: mono tracks,
sample rates below 44100 Hz, exponents above 23 in `get_float`, and quantiser
indices above 95.

## 10. Open questions

- The meaning of the two bits skipped at the start of each DCT block is
  unknown; the DLL discards them `[DLL 0x3000cf20]`.
- Value index 1 of the first DCT block differs from FFmpeg by 5.2e-6 (about a
  sixth of one 16-bit step) where all other values agree to 8e-7. It is within
  tolerance; the cause on FFmpeg's side was not looked into.
- A track whose flags have neither bit 12 nor bit 15 is refused by
  `_BinkOpenTrack@8` but decoded as RDFT by `_BinkOpen@8`. Treating it as RDFT
  follows the playback path.
