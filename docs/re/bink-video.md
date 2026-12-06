# Bink 1 video packet decoding (revisions f, g, h, i)

This describes how to turn the video packet of one frame into Y, U, and V
planes. It was derived from three sources only:

- **DLL**: `binkw32.dll` as shipped with Civilization III Complete (357939
  bytes, image base `0x30000000`). Addresses below are virtual addresses in
  that file.
- **Wiki**: MultimediaWiki `Bink_Video` and `Bink_Container`.
- **Oracle**: the decoded output of the system `ffmpeg` binary, used as a
  black box and compared plane by plane.

Each rule names its evidence in brackets. "Validated" means a prototype
written from this text reproduced the oracle's planes bit for bit (see
[Validation](#validation)).

The input is: the video packet bytes of one frame (what remains of the frame
after the audio packets), the header's `width`, `height`, revision letter
(byte 3 of the file), and `video_flags` (header bytes 36–39).

Constant tables are produced by `tools/re/bink_tables_video.py` (run it on
the DLL). Their names below (`TREE_LENGTHS`, `TREE_CODES`,
`TYPE_RUN_LENGTHS`, `SCAN`, `RUN_PATTERNS`, `INTRA_QUANT`, `INTER_QUANT`) are
the names that script prints.

## 1. Revisions and flags

The DLL accepts exactly the signatures `BIKf`, `BIKg`, `BIKh`, and `BIKi`
and rejects everything else as "Not a Bink file." [DLL `BinkOpen` 0x30003d90].
It derives three decoder switches from the revision and the header flags:

| Switch | Set when | Effect | Evidence |
|---|---|---|---|
| `old_colours` | revision f, g, or h | Colour values use the old encoding (§5.3.2), and the luma plane has no size word (§3) | DLL: `BinkOpen` sets internal flag 0x8000; tested in 0x3000dfa0 and 0x3000e130 |
| `swapped_chroma` | revision f or g | The two chroma planes are stored in the opposite order (§3) | DLL: `BinkOpen` sets internal flag 0x10000; tested in the colour converter 0x3000adc0 |
| `has_alpha` | `video_flags` bit 20 (0x100000) | An alpha plane precedes the luma plane (§3) | DLL 0x3000dfa0; Wiki |
| `grayscale` | `video_flags` bit 17 (0x20000) | The packet holds no chroma planes (§3) | DLL 0x3000dfa0; Wiki |

Nothing else in the plane decoder depends on the revision
[DLL 0x3000e130 reads the flags word only for bit 0x8000].

All ten game movies are revision i with `video_flags == 0`.

Revision k and the legacy revision b are not handled by this DLL; see
[Open questions](#open-questions).

## 2. Bit reader

The packet is a sequence of 32-bit little-endian words; bits are taken from
the least significant bit of each word first [DLL, every reader; Wiki]. This
is the same as reading the packet as bytes and taking bit 0 of each byte
first. A value of `n` bits has its first-read bit in bit 0. "`bits(n)`"
below reads `n` bits as an unsigned number; "`bit()`" is `bits(1)`.

Huffman decoding looks ahead up to 7 bits. The look-ahead may run past the
end of the packet (treat missing bits as 0), but consuming bits past the end
of the packet is an error.

`align32()` advances the read position to the next multiple of 32 bits
counted from the first word of the plane data currently being read (no
change if already on one) [DLL: 0x3000e130 returns its word pointer, and the
bits left in the partially used word are dropped].

## 3. Packet layout

Planes follow each other in this order [DLL 0x3000dfa0]:

1. **Alpha plane**, only if `has_alpha`. It starts with a 32-bit
   little-endian size word. The size counts the size word itself, so the
   next plane starts `size` bytes after the start of the size word. The
   plane data (after the size word) is decoded exactly like a luma plane, at
   luma dimensions, into its own pair of current/previous buffers. A decoder
   that does not need alpha may skip it using the size. The alpha plane has
   a size word in every revision.
2. **Luma plane.** If `old_colours` is *not* set (revision i), it starts
   with a 32-bit size word with the same meaning: the first chroma plane
   starts `size` bytes after the start of the size word [DLL; validated: on
   every frame the size equals the position reached by decoding the plane
   and then `align32()`]. Reject a size smaller than 4 or pointing outside
   the packet. With `old_colours` set there is no size word and the chroma
   data starts at the luma plane's `align32()` position.
3. **First chroma plane**, then **second chroma plane**, unless `grayscale`.
   No size words. The second starts at the first's `align32()` position.

Which chroma plane comes first:

- Revisions h and i: the first stored chroma plane is **V**, the second is
  **U** [Oracle: with planes named this way all three planes match on every
  frame of all game movies; the oracle labels its output planes Y, U, V].
- Revisions f and g: the opposite, first **U**, then **V** [DLL: f/g swap
  the two chroma plane pointers relative to h/i, 0x3000adc0]. Note the Wiki
  states this the other way round ("f and g … YVU order, … YUV in other
  revisions"); the oracle is what fixes the names for revision i, and the
  DLL fixes f/g relative to i. Not validated for f/g (no samples).

Plane sizes [DLL 0x3000dfa0]:

```
luma_w   = (width  + 7) & !7            luma_h   = (height + 7) & !7
chroma_w = (((width  + 1) >> 1) + 7) & !7
chroma_h = (((height + 1) >> 1) + 7) & !7
```

Planes are decoded at these 8-aligned sizes. The visible picture is the
top-left `width × height` of luma and `((width+1)>>1) × ((height+1)>>1)` of
each chroma plane (this is what the oracle outputs).

## 4. Frame buffers and reference frames

Keep, for every plane, a **current** and a **previous** buffer of the
aligned plane size. Before decoding a frame, swap them, so that "previous"
holds the last decoded frame; then decode the new frame into "current"
[DLL `BinkDoFrame` 0x30005f40 flips a buffer index after each frame and
passes both buffers to 0x3000dfa0]. Skip and motion blocks read from
"previous", which is never written during the frame.

- Initialise both buffers to zero. (The DLL does not initialise them; a
  valid file never shows uninitialised content.)
- The keyframe bit of the frame index has **no effect** on video decoding:
  the plane decoder receives it and never reads it [DLL 0x3000e130,
  parameter 7 is unused]. Keyframes are simply frames whose blocks do not
  refer to the previous frame.
- If a frame fails to decode, keep showing the last good frame; swap the
  buffers back (or copy) so the next frame's "previous" is the last good
  picture.
- Side note [DLL `BinkOpen`]: when *every* frame of a file is a keyframe the
  DLL allocates one buffer and uses it as both current and previous. This
  only differs from the two-buffer model if such a file contained skip or
  motion blocks, which a keyframe has no reason to contain. Use two buffers.

## 5. Plane decoding

A plane of aligned size `w × h` is decoded as follows [DLL 0x3000e130]:

```
read the trees (§5.2)
last_colour_high = 0
for y in (0, 8, 16, …, h - 8):
    refill the bundles (§5.3)
    x = 0
    while x < w:
        decode one block at (x, y) (§6); a 16×16 block advances x by 16,
        every other block by 8
align32()
```

### 5.1 Huffman codes

There are 16 fixed trees with 16 leaves each. `TREE_LENGTHS[t][leaf]` is the
code length of a leaf and `TREE_CODES[t][leaf]` its code, with the first bit
read from the stream in bit 0. (Tree 0 is sixteen 4-bit codes: leaf = the
next 4 bits.) To decode: find the leaf whose code equals the next `length`
bits of the stream, consume `length` bits. The codes are prefix-free, the
longest is 7 bits. [DLL: lookup tables at the 16 pointers at 0x30063da0,
longest lengths at 0x30047b98.]

A **tree** as used by a plane is a fixed tree number plus a table
`symbols[16]` that maps the decoded leaf to the output value:
`value = symbols[leaf]`.

### 5.2 Reading a tree

[DLL 0x3000f9e0, merge helper 0x3000fe10; Wiki, which agrees.]

```
tree_number = bits(4)
if tree_number == 0:
    symbols = [0, 1, …, 15]
else if bit() == 1:                       # explicit list
    count = bits(3) + 1
    symbols[0..count] = count values of bits(4) each
    append every value 0..15 not among them, in ascending order
else:                                     # merge sort order
    depth = bits(2)
    lists = sixteen one-element lists [0], [1], …, [15]
    repeat depth + 1 times:
        merge neighbouring lists pairwise (1st with 2nd, 3rd with 4th, …),
        in order, halving the number of lists
    symbols = the remaining lists, concatenated
```

`merge(a, b)`: while both lists still have elements, read `bit()`; 0 takes
the next element of `a`, 1 the next element of `b`. When one list runs out,
append the rest of the other without reading bits. (All merges of one round
are read before the next round starts; with depth 0 the result is eight
possibly swapped pairs.)

An explicit list with a repeated value would make `symbols` longer than 16
(the DLL overruns its buffer); treat it as an error.

At the start of each plane, read trees in this order [DLL 0x3000e130]:

1. block types
2. sub-block types
3. colours, high nibble: **16 trees**, numbered 0–15
4. colours, low nibble: 1 tree
5. patterns
6. x motion
7. y motion
8. run lengths

(The two DC bundles use no tree.)

### 5.3 Bundles

A bundle is a queue of decoded values of one kind. Nine bundles exist per
plane. Each has a *length width*, the number of bits of its count field:

```
length_width = bit_length(511 + (bw >> 3) * k)
```

where `bit_length(n)` is the number of bits needed to write `n` (e.g.
`bit_length(511) = 9`, `bit_length(512) = 10`), `bw` is the plane's aligned
width `w` — except for the sub-block type bundle, where `bw = w >> 1` — and
`k` is given in the table [DLL 0x3000f930 and its nine calls in 0x3000e130].

| # | Bundle | k | Value type | Filled by |
|---|---|---|---|---|
| 1 | block types | 1 | 0–11 | §5.3.1 |
| 2 | sub-block types | 1 (with `bw = w >> 1`) | 0–11 | §5.3.1 |
| 3 | colours | 64 | byte | §5.3.2 |
| 4 | patterns | 8 | byte | §5.3.3 |
| 5 | x motion | 1 | −15…15 | §5.3.4 |
| 6 | y motion | 1 | −15…15 | §5.3.4 |
| 7 | intra DC | 1 | signed 16-bit | §5.3.5, unsigned start |
| 8 | inter DC | 1 | signed 16-bit | §5.3.5, signed start |
| 9 | run lengths | 48 | 0–15 | §5.3.6 |

**Refill rule.** At the start of every row of blocks, visit the nine bundles
in the order of the table. For each bundle that is *empty* (all values
consumed) and not *finished*:

```
count = bits(length_width)
if count == 0: mark the bundle finished; it is never refilled in this plane
else: read `count` values as described below; they become the queue
```

A bundle that still has values is not touched and reads nothing from the
stream; its values carry over to the next rows. Taking a value from an empty
or finished bundle is an error (the stream is corrupt). [DLL: each fill
routine starts with "current pointer == end pointer"; a zero count sets the
pointers so that this is never true again.]

#### 5.3.1 Block types and sub-block types [DLL 0x3000fed0; Wiki]

```
if bit() == 1:
    v = bits(4); all `count` values are v
else:
    last = 0
    while fewer than `count` values:
        s = decode(tree)
        if s < 12: append s; last = s
        else: append `last` TYPE_RUN_LENGTHS[s - 12] times   # 4, 8, 12, 32
```

`last` restarts at 0 on every refill. A run that would go past `count` is an
error.

#### 5.3.2 Colours [DLL 0x30010410 (revision i), 0x30010130 (old)]

```
repeat = bit()
n = 1 if repeat else count
read n values:
    high = decode(colour_high_tree[last_colour_high])
    low  = decode(colour_low_tree)
    last_colour_high = high
    v = (high << 4) | low
    if old_colours:
        v = if v & 0x80 != 0 { 0x80 - (v & 0x7f) } else { 0x80 + v }   # as a byte
    append v
if repeat: the single value read is repeated `count` times
```

`last_colour_high` is per plane, starts at 0 at the start of the plane and
is **not** reset on a refill. The high nibble is read before the low nibble.

#### 5.3.3 Patterns [DLL, inline in 0x3000e130]

No mode bit. Each of the `count` values is
`low = decode(tree); high = decode(tree); value = (high << 4) | low`.

#### 5.3.4 Motion values [DLL 0x300106b0; Wiki]

```
if bit() == 1:
    v = bits(4); if v != 0 and bit() == 1: v = -v
    all `count` values are v
else:
    each value: v = decode(tree); if v != 0 and bit() == 1: v = -v
```

#### 5.3.5 DC values [DLL 0x30010920]

Both DC bundles are created with 11 "start bits"; the inter one is signed.

```
intra:  v = bits(11)
inter:  v = bits(10); if v != 0 and bit() == 1: v = -v
append v
remaining = count - 1
while remaining > 0:
    group = min(remaining, 8)
    size = bits(4)
    if size == 0:
        append v `group` times
    else:
        repeat group times:
            d = bits(size); if d != 0 and bit() == 1: d = -d
            v = v + d                    # wraps as a signed 16-bit value
            append v
    remaining -= group
```

(The Wiki's pseudocode for this bundle is wrong in several places; the above
is the DLL's behaviour and is validated.)

#### 5.3.6 Run lengths [DLL, inline in 0x3000e130; Wiki]

```
if bit() == 1: v = bits(4); all `count` values are v
else: each value is decode(tree)
```

## 6. Blocks

For each block, take the next value from the block-type bundle and act on
it. "colour" means the next value from the colours bundle, and so on.
`(x, y)` is the block's top-left pixel. All ten types and all five scaled
sub-types occur in the game's movies and are validated.

Any block-type value above 9 is an error.

**Motion source.** Types 2, 4, and 7 start with a motion-compensated copy:

```
dx = next x-motion value; dy = next y-motion value     # x first
source = the 8×8 block of the PREVIOUS buffer at (x + dx, y + dy)
```

The DLL does no bounds check [0x3000e130]. Require
`0 <= x + dx`, `x + dx + 8 <= w`, `0 <= y + dy`, `y + dy + 8 <= h` and fail
the frame otherwise (no game movie violates this).

### Type 0 — skip
Copy the 8×8 block at `(x, y)` from the previous buffer.

### Type 1 — scaled 16×16 block
[DLL 0x3000e130 case 1.]

- If `y` is an **odd** block row (`y & 8 != 0`): do nothing except advance
  `x` by 16. Nothing else is read — not even a sub-block type. (These
  entries are the lower halves of the 16×16 blocks drawn on the row above;
  the pixels were already written.)
- If `y` is an even block row: take the next sub-block type, decode an 8×8
  block `b` of that type as below, and write it enlarged twofold: pixel
  `b[r][c]` goes to the four positions `(x + 2c + {0,1}, y + 2r + {0,1})`.
  Then advance `x` by 16.

Allowed sub-types and how `b` is obtained:

| Sub-type | `b` |
|---|---|
| 3 | run fill, exactly as type 3 |
| 5 | intra DCT, exactly as type 5 (the 8×8 IDCT output is enlarged) |
| 6 | one colour, as type 6 |
| 8 | pattern, as type 8 |
| 9 | raw, as type 9 |

Any other sub-type is an error (the DLL draws nothing for it). A scaled
block needs `x + 16 <= w` and `y + 16 <= h`; otherwise fail the frame.

### Type 2 — motion
Copy the motion source to `(x, y)`.

### Type 3 — run fill
[DLL 0x3000e130 case 3; Wiki.]

```
order = RUN_PATTERNS[bits(4)]            # 64 block positions, row * 8 + column
i = 0
loop:
    same = bit()
    run = next run-length value + 1
    if i + run > 64: error
    if same == 1:
        c = colour
        block[order[i .. i + run]] = c
    else:
        for each of the `run` positions in turn: block[order[i]] = colour
    i += run
    if i >= 63: break
if i == 63:
    block[order[63]] = colour
```

Read order inside one step: the mode bit, then the run length (from its
bundle), then the colour(s).

### Type 4 — motion + residue
```
source = motion source
n = bits(7)
r = residue(n)                            # §7, 64 signed values by position
pixel = (source + r) & 0xff               # wrapping byte addition
```

### Type 5 — intra DCT
```
coef[0] = next intra DC value
read AC coefficients (§8)
q = bits(4)                               # read AFTER the coefficients
pixels = idct(coef, INTRA_QUANT[q])       # §9, stored as low 8 bits
```

### Type 6 — fill
All 64 pixels are one colour.

### Type 7 — inter DCT
```
source = motion source
coef[0] = next inter DC value
read AC coefficients (§8)
q = bits(4)
pixel = (source + idct(coef, INTER_QUANT[q])) & 0xff   # wrapping byte addition
```

### Type 8 — pattern
```
c0 = colour; c1 = colour                  # c0 is read first
for row in 0..8:
    p = next pattern value
    for column in 0..8:
        pixel = if (p >> column) & 1 == 1 { c1 } else { c0 }
```
[DLL: mask tables at 0x30047bb0 (selects c1) and 0x30047bf0 (selects c0),
indexed by each nibble of `p`; bit 0 is the leftmost pixel.]

### Type 9 — raw
64 colours, row by row, left to right.

## 7. Residue

[DLL 0x30012170, placement in 0x30012670.] Produces 64 signed values.
`n` is the 7-bit number read by the caller. Decoding stops immediately,
wherever it is, after the `(n + 1)`-th *event* (an event is one value being
created or refined, marked below).

The algorithm keeps:

- `value[64]`, all 0 to start, indexed by **coding index**;
- `nonzero`, the list of coding indices that have been given a value, in the
  order they got it;
- a work list of entries `(index, mode)`, initially
  `(4, 0), (24, 0), (44, 0), (0, 2)`. Entries can be *dead* (ignored).

```
top = bits(3)
for shift in (top, top - 1, …, 0):
    mask = 1 << shift

    # 1. refine values found in earlier passes
    for each index in `nonzero` as it was at the start of this pass, in order:
        if bit() == 1:
            value[index] += (if value[index] < 0 { -mask } else { mask })
            EVENT

    # 2. walk the work list
    new_front = []                        # entries created in this pass
    i = 0
    while i < length of work list:        # the length can grow during the walk
        entry = work[i]
        if entry is dead:      i += 1; continue
        if bit() == 0:         i += 1; continue
        (index, mode) = entry
        match mode:
            0:  work[i] = (index + 4, 1)          # stay on this entry
                group(index)
            1:  work[i] = (index, 2)              # stay on this entry
                append (index + 4, 2), (index + 8, 2), (index + 12, 2) to the END
            2:  work[i] = dead; i += 1
                group(index)
            3:  set(index)
                work[i] = dead; i += 1
    put `new_front` in front of the work list, LAST-created entry first

group(index):
    for k in 0..4:
        if bit() == 1: add (index + k, 3) to new_front    # not visited in this pass
        else: set(index + k)

set(index):
    append index to `nonzero`
    value[index] = (if bit() == 1 { -mask } else { mask })
    EVENT
```

"Stay on this entry" means the walk does not advance: the rewritten entry is
examined again at once, reading a fresh bit. Entries appended to the end are
reached later in the same pass. Entries in `new_front` are first examined in
the next pass, and because each is placed in front of the previous one, the
next pass sees them in reverse order of creation.

Finally place the values: the value with coding index `k` belongs to block
position `SCAN[k]` (row × 8 + column), including `k = 0`.

## 8. DCT coefficients

[DLL 0x30011840.] Fills `coef[1..64]` (coding indices; `coef[0]` is the DC
set by the caller); every coefficient not assigned is 0. The structure is
the same as the residue's work list, but values are read whole and there is
no event count.

```
bits_count = bits(4)
if bits_count == 0: all AC coefficients are 0; done
work list = (4, 0), (24, 0), (44, 0), (1, 3), (2, 3), (3, 3)
for width in (bits_count - 1, bits_count - 2, …, 0):
    new_front = []
    i = 0
    while i < length of work list:
        entry = work[i]
        if entry is dead:      i += 1; continue
        if bit() == 0:         i += 1; continue
        (index, mode) = entry
        match mode:
            0:  work[i] = (index + 4, 1)          # stay on this entry
                group(index)
            1:  work[i] = (index, 2)              # stay on this entry
                append (index + 4, 2), (index + 8, 2), (index + 12, 2) to the END
            2:  work[i] = dead; i += 1
                group(index)
            3:  coef[index] = read_value(width)
                work[i] = dead; i += 1
    put `new_front` in front of the work list, LAST-created entry first

group(index):
    for k in 0..4:
        if bit() == 1: add (index + k, 3) to new_front
        else: coef[index + k] = read_value(width)

read_value(width):
    v = if width == 0 { 1 } else { bits(width) | (1 << width) }
    if bit() == 1: v = -v
    return v
```

Then place them: `block[SCAN[k]] = coef[k]` for `k = 1..63`, `block[0]` =
the DC. `block` is indexed row × 8 + column. Coefficients are signed 16-bit.
[The placement is the copy sequence at the end of 0x30011840; the same
permutation is stored as bytes at 0x3004be40, and 0x30012670 applies it to
residues.]

## 9. Inverse DCT

[DLL 0x30010c70 (store), 0x30011080 (store enlarged), 0x30011450 (add to
motion source). The three share the arithmetic below. The DLL selects them
through an "MMX available" switch whose two branches call the same routine.]

`quant` is `INTRA_QUANT[q]` or `INTER_QUANT[q]`: 64 signed 32-bit
multipliers indexed by block position. All arithmetic is signed 32-bit;
`>>` is an arithmetic shift (rounds toward −∞). Use wrapping
multiplication and addition so corrupt input cannot panic (on the game's
movies no product exceeds 2^31).

One-dimensional transform of eight values `t0…t7` to `o0…o7`:

```
a  = t0 + t4            b  = t0 - t4
c  = t2 + t6            d  = (((t2 - t6) * 2896) >> 11) - c
e0 = a + c    e3 = a - c    e1 = b + d    e2 = b - d

p  = t5 + t3            m  = t5 - t3
s  = t1 + t7            r  = t1 - t7
f0 = s + p
z  = ((r + m) * 3784) >> 11
f1 = ((m * -5352) >> 11) - f0 + z
f2 = (((s - p) * 2896) >> 11) - f1
f3 = ((r * 2217) >> 11) - z + f2

o0 = e0 + f0   o1 = e1 + f1   o2 = e2 + f2   o3 = e3 - f3
o4 = e3 + f3   o5 = e2 - f2   o6 = e1 - f1   o7 = e0 - f0
```

**Pass 1, columns.** For each column `c` (0–7), with `t_i` taken from rows
`i = 0..7`:

- If `block[8*i + c] == 0` for all `i` in 1..7 (tested on the raw
  coefficients, before dequantisation): every `tmp[8*i + c]` is
  `(block[c] * quant[c]) >> 11`.
- Otherwise `t_i = (block[8*i + c] * quant[8*i + c]) >> 11`, and
  `tmp[8*i + c] = o_i`.

**Pass 2, rows.** For each row `r`, `t_i = tmp[8*r + i]`, and

```
out[8*r + i] = (o_i + 127) >> 8
```

**Writing.** No clamping anywhere [DLL]:

- Intra (type 5 and scaled sub-type 5): the pixel is the low 8 bits of
  `out`.
- Inter (type 7): the pixel is the low 8 bits of `source + out`.

This is validated: `victory_movie.bik` has 1728 blocks and `race.bik` 317
blocks (types 4, 5, and 7 together) whose values leave 0…255 before the low
8 bits are taken, and the wrapped result matches the oracle on every frame.
Clamping would be wrong.

## 10. Error handling summary

The DLL trusts its input. A safe decoder must fail the frame (keeping the
previous picture, §4) on:

- reading past the end of the packet;
- a luma/alpha size word that is under 4 or points outside the packet;
- a value needed from an empty or finished bundle;
- a block-type run longer than the values still expected (§5.3.1);
- an explicit tree list with repeated values (§5.2);
- block type above 9, or a scaled sub-type other than 3, 5, 6, 8, 9;
- a scaled block that does not fit in the plane;
- a motion source outside the plane;
- a run-fill run past position 64;
- a coding index above 63 in §7/§8 (cannot happen with the given start
  lists, but index arithmetic should still be checked rather than trusted).

Work lists in §7 and §8 never exceed 6 initial + 9 appended + 60 front
entries; fixed arrays of 128 are enough, but bounds must be checked.

## Validation

A prototype written from this document was compared with the oracle
(`ffmpeg -i x.bik -f rawvideo -pix_fmt yuv420p`), all three planes of every
frame, bit for bit. Every frame of the five distinct movie files matched
(the other five files in the install are byte-identical copies of
`CivComplete.bik`):

| File | Size | Frames | Matching |
|---|---|---|---|
| `Art/Movies/security_briefing.bik` | 320×240 | 316 | 316 |
| `Conquests/Art/Movies/victory_movie.bik` | 640×360 | 1067 | 1067 |
| `Art/Movies/race.bik` | 640×360 | 2541 | 2541 |
| `Art/Movies/CivComplete.bik` | 640×360 | 2824 | 2824 |
| `intro.bik` (install root) | 640×480 | 2824 | 2824 |

Each file has a single keyframe (frame 1). Block types 0–9 and scaled
sub-types 3, 5, 6, 8, and 9 were all exercised; so were bundle refills, raw,
explicit, and merge-ordered trees, and the luma size word (its value equalled the decoded length
of the luma plane on every frame).

Not exercised by any game movie, so resting on the DLL alone: `old_colours`
(f/g/h), `swapped_chroma` (f/g), alpha, and grayscale.

## Open questions

1. **Revision k.** This DLL rejects `BIKk`. Nothing about it can be derived
   here. (The repository's notes say k uses full-range colour; that concerns
   colour conversion, not plane decoding. Whether k changes plane decoding
   is unknown from the allowed sources.)
2. **Colour conversion for f/g.** Besides swapping the chroma pointers, the
   DLL also permutes its YUV→RGB lookup tables for f/g (0x3000b2a0). §3
   takes the plane swap at face value. Without an f/g sample the U/V naming
   for those revisions is unconfirmed.
3. **Scaling flags** (`video_flags` bits 28–31) affect presentation only in
   the DLL (`BinkOpen` doubles the reported size); they do not change plane
   decoding and are 0 in all game movies.
