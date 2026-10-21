# PKWARE's Data Compression Library in Civ3Conquests.exe

The game compresses its saved games and scenarios with PKWARE's Data
Compression Library (DCL), "implode", statically linked into the exe:
`civ3/dcl/dcl.cpp` hand-writes all of it, and
`civ3/include/civ3/dcl/dcl.h` declares its work buffers. Addresses are
Steam's, then GOG's (`docs/re/gog.md`). Everything here is read from the
code of both releases, which is the same library: the same bytes but for
the addresses of its tables, every function at the same offset from the
first, `crc32` (GOG's are Steam's less 0x1e950, its tables Steam's less
0x1c378).

## The functions

| Function | Steam | GOG | What |
|---|---|---|---|
| `crc32(buffer, &size, &crc)` | 0x00667230 | 0x006488e0 | the CRC-32 of the buffer, continued from `*crc` (below) |
| `implode(read_buf, write_buf, work, param, &mode, &dict_size)` | 0x00667270 | 0x00648920 | sets up the codes, then `write_cmp_data`; 0, or 1 (a dictionary of another size than 0x400, 0x800 or 0x1000) or 2 (a mode other than binary 0 or ASCII 1) |
| `write_cmp_data(work)` | 0x00667410 | 0x00648ac0 | the compression loop |
| `find_rep(work, input)` | 0x00667790 | 0x00648e40 | the longest earlier repetition of the bytes at `input` |
| `output_bits(work, nbits, bits)` | 0x00667ad0 | 0x00649180 | the bit writer |
| `flush_buf(work)` | 0x00667c10 | 0x006492c0 | writes 0x800 bytes of output |
| `sort_buffer(work, begin, end)` | 0x00667c90 | 0x00649340 | indexes the pairs of bytes by their hash |
| the library's `memcpy(dst, src, n)` and `memset(dst, byte, n)` | 0x00667b60, 0x00667ba0 | 0x00649210, 0x00649250 | dwords, then bytes, forwards |
| `explode(read_buf, write_buf, work, param)` | 0x00667d50 | 0x00649400 | reads the header, sets up the decoding tables, then `expand`; 0, or 3 (the first read gave 4 bytes or fewer), 1 (the header's dictionary is not 4 to 6 bits), 2 (its mode is neither) or 4 (the data ended early, or a distance could not be read) |
| `expand(work)` | 0x00667ed0 | 0x00649580 | the decompression loop |
| `decode_lit(work)`, `decode_dist(work, length)` | 0x00667fd0, 0x00668180 | 0x00649680, 0x00649830 | the next literal or length, a distance |
| `waste_bits(work, nbits)` | 0x00668200 | 0x006498b0 | the bit reader, which reads more input as it needs it |
| `gen_decode_tabs(count, bits, codes, table)`, `gen_asc_tabs(work)` | 0x00668290, 0x006682d0 | 0x00649940, 0x00649980 | the decoding tables |

All are cdecl. Only `crc32`, `implode` and `explode` are called from
outside: they are the overrides (`civ3/overrides.toml`, `test = "dcl"`).
The others are only called from inside the library, so they are not
overrides; the hand-written code has functions of its own in their place,
and their recompiled copies stay in the build, unused.

The tables (`[globals]` in overrides.toml) are each function's own copies:
the CRC-32 table (0x00755f50, 0x00739bd8), implode's distance code lengths
and codes, the lengths' extra bits, code lengths and codes, and the ASCII
literals' code lengths and 16-bit codes (from 0x00756350, 0x00739fd8), and
explode's same tables in another order, with the 16-bit bases of the
lengths (from 0x007567c8, 0x0073a450). implode's and explode's copies hold
the same values.

## The format

Two bytes of header, the mode and the dictionary's size in bits (4, 5 or
6: 0x400, 0x800 or 0x1000 bytes), then codes whose bits go least
significant first:

- a literal: a 0 bit, then the byte's 8 bits in binary mode, or its code
  from the ASCII table (4 to 13 bits) in ASCII mode;
- a repetition: a 1 bit, the code of one of 16 groups of lengths (2 to 7
  bits), the length's offset in the group (0 to 8 extra bits), then the
  distance less one: its high 6 bits by their code (2 to 8 bits), then its
  low bits, 2 after a length of 2 and the dictionary's otherwise. So a
  length of 2 reaches 0x100 bytes back, the others as far as the dictionary;
- the end: the length 519 (0x205 + 2), with no distance.

The game writes binary mode with a dictionary of 0x1000 bytes, and every
compressed file of both installs is so. The original's implode of what
its explode makes of the benchmark and doomstacked saves and of
`conquests.biq` gives each file back (run under Unicorn).

## Behaviour that the code keeps

implode reads its input 0x1000 bytes at a time (as many calls as the
callback takes to give them; a read of 0 ends the input) behind a window of
the dictionary's size, and writes 0x800 bytes at a time:

- Each step outputs the next byte as a literal or the longest earlier
  repetition `find_rep` finds, up to 0x204 bytes, unless the repetition is
  2 bytes long at a distance of 0x100 or more (more bits than its literals),
  or the repetition found for the byte after it is longer by 2 or more, or
  by 1 while the current one's distance less one is above 0x80: then the
  byte goes out as a literal ("lazy" matching, for repetitions shorter than
  8).
- `find_rep` goes through the earlier pairs of the same hash (`b0 * 4 + b1 *
  5`) within the dictionary, nearest last. It compares a candidate's first
  byte and the one at the length found so far, then from its third: the
  second is equal as the hash and the first are. A repetition longer than
  10 bytes is extended through the later candidates with a search like
  Knuth, Morris and Pratt's (its failure function is in the work buffer).
  It stores the distance of the longest, 0x204 bytes, one too large and
  takes the one off afterwards.
- At the end of the input the search reads up to 0x204 bytes past the data,
  in the window, and the repetitions found are cut off at its end.

explode decodes to the end code, with 0x1000 bytes of dictionary before
the output in its buffer, and writes 0x1000 bytes at a time and what is
left at the end:

- A distance reaching before the start of the output copies what the work
  buffer holds there, the caller's uninitialised bytes; it is not an error.
- The bit reader refills itself after each code, so the input normally
  ends with a failed read right after the end code's extra bits: that one
  is taken (the length code and those bits make 0x10e). Anywhere else the
  end of the input is an error (4), and what was decoded is still written.
- The first read must give more than 4 bytes (the 2 of the header and a
  first byte of codes are what explode takes from it): a callback that
  gives fewer at a time fails (3).

`crc32` is the reflected CRC-32 (polynomial 0xedb88320) by its table, but
without the inversions before and after; it returns the CRC and leaves
`*crc`.

## The game's callers

The game compresses a file into another with `compress` (0x006072e0,
0x005f7540) and decompresses one with `decompress` (0x00607470, 0x005f76c0,
`docs/re/saves.md`). Each allocates the work buffer with `operator new`
(0x8dd8 bytes for implode, 0x3134 for explode), passes the files and a CRC
(starting at -1) as `param` and the callbacks (0x00607250 and 0x006072a0,
0x005f74b0 and 0x005f7500), and frees the buffer afterwards. The callbacks
`fread` and `fwrite` the buffer, keep the count in their param's argument
slot and run `crc32` over that many bytes; they read nothing of eax, ecx
and edx on entry. The CRC is not read afterwards. implode is called with
binary mode and a 0x1000-byte dictionary. The saves (0x0059f1d0), the loads
(0x0059f710, 0x005a01e0, 0x005a8660) and the multiplayer transfers of rules
and scenarios (0x00497c60, 0x00497db0, 0x00497ee0) go through them, and so
does a method (0x005fb6f0; the call at 0x005fb762, GOG's at 0x005ebef2)
that, from the year 2003 on and when `Extras\Jaimo.zip` cannot be accessed,
decompresses `Civ3XInf.dat` (1.3 MB, in `Conquests/` and `civ3PTW/`) and
moves the result there with `MoveFileA`. Neither install has an `Extras`
folder, so the move fails and the decompression runs again each time.

## Why the code is hand-written

The DCL is a self-contained library, and StormLib's `pklib` (MIT) is a
reconstruction of it, with the same work buffer offsets (zlib's
`contrib/blast` only decompresses). It is not used, for these reasons:

- **The state is in guest memory.** The work buffer is the game's, freed
  right after the call but kept by the heap, whose bytes the state hashes
  see (`tools/tests/golden.sh`): explode runs on every load. pklib's
  structures are host structures, with host pointers (the callbacks and
  `param`) and `unsigned long` fields, which are 8 bytes on 64-bit Linux and
  macOS: their layout is the original's only on a 32-bit
  host, and pklib's state would have to be copied into the guest's buffer
  in the original's layout at every callback and at the end.
- **The callbacks are the game's.** They are guest functions that take
  guest pointers into the work buffer, and run `fread` and `fwrite` on the
  same stack, whose dead frames later code reads (`docs/ARCHITECTURE.md`,
  "Hand-written functions"). So the library's calls must be at the
  original's depths, with the callee-saved registers its callees push,
  which only code written against the original's machine code gives.
- **Whether pklib's implode writes the original's bytes** would be one
  more thing to check; the hand-written code follows the original's.

So the code is the original's, function by function, as C++ over guest
memory, the work buffers through typed views. `crc32`, `implode` and
`explode` are `readable`: later code reads nothing of their frames
(`tools/recomp/data/kept.json`), so they keep none, but they call at the
original's depths (`civ3::call_at`) and hold in the registers their callees
push what the original holds there (`civ3::Holding`). The internal
functions keep the original's frames and saved registers: they are not
overrides, so the stack audit, which says what later code reads by the
function that wrote it, does not cover them, and the tester compares their
frames whole.

## Verification

- The tester's `overrides` suite's dcl test (`tools/recomp/tests/dcl.py`,
  `tools/recomp/tests/README.md`): the hand-written and the recompiled
  functions, each against the original under Unicorn, over every
  compressed save and scenario of both installs, their `Civ3XInf.dat` and
  the checkout's saves (explode, and implode of what it decompresses to),
  edge cases and random streams; the output, the return codes, the work
  buffer, the callbacks' calls and the dead frames by what their writers
  keep are compared. It passes on
  both releases.
- `tools/tests/golden.sh` gives the same state hashes and the same saved
  games as before, on both releases.
