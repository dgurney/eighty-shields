# The C runtime's character, conversion, sorting, math, file, time and formatting functions, and the compiler's helpers

Civ3Conquests.exe links MSVC 6's multithreaded C runtime statically. This
describes the behaviour of its functions as the original code has it: the
character, string, number and sorting functions and what they share (the
locale and the ctype table), the float-to-integer conversion `_ftol`, the
math functions, the file functions from `fopen`, `fread` and `fwrite` down
to the handle table, the file system, directory search and time functions,
the helpers the compiler calls on its own, the end (`exit`, the atexit table
and the runtime errors), the code pages, the wrappers of Windows' national
language support and the environment, the heap, and the formatted output
and input. Everything is read from the code of both releases; the two have
the same code for all of them (`recomp.match`), at other addresses, but for
`cvtdate` and the heap (below).

Only the functions that the golden master's sessions run are hand-written,
in `civ3/crt/` (`civ3/overrides.toml` lists them): the rest stay
recompiled, whatever they do, until a hand-written caller needs them. What
is said here of those is the reference for that rewrite. A rewrite of the
callers will mostly use the host's C library, with the original's quirks
only where game state or files depend on them (`qsort`'s order, `rand`,
the heap's addresses while the golden master hashes guest memory, the
formatting of numbers).

## Addresses

| Function | Steam | GOG |
|---|---|---|
| `toupper` / `_toupper_lk` | 0x00668da3 / 0x00668e12 | 0x0064a583 / 0x0064a5f2 |
| `tolower` / `_tolower_lk` | 0x00668ede / 0x00668f4d | 0x0064a6be / 0x0064a72d |
| `isdigit`, `isxdigit`, `isspace`, `isprint` | 0x0066a0d4, 0x0066a0fc, 0x0066a129, 0x0066a151 | 0x0064ba04, 0x0064ba2c, 0x0064ba59, 0x0064ba81 |
| `_strupr` | 0x0066a34d | 0x0064bc7d |
| `_strnicmp` | 0x0066bea0 | 0x0064cfc0 |
| `strcspn` | 0x0066ba80 | 0x0064cc00 |
| `wcslen` | 0x00669fcd | 0x0064b8f4 |
| `strtok` | 0x0066bfa1 | 0x0064d1f5 |
| `strtoul` / `strtoxl` | 0x0066afc0 / 0x0066adbb | 0x0064c907 / 0x0064c702 |
| `_ultoa` / `xtoa` | 0x0066b060 / 0x0066b004 | 0x0064c9a7 / 0x0064c94b |
| `_itoa` | 0x0066afd7 | 0x0064c91e |
| `atol` / `atoi` | 0x00669938 / 0x006699c3 | 0x0064b21e / 0x0064b2a9 |
| `memcpy` / `memmove` | 0x0066b5a0 / 0x00669270 | 0x006517d0 / 0x0064aa50 |
| `strcpy` / `strcat` / `strncat` | 0x0066b430 / 0x0066b440 / 0x00669b90 | 0x00650350 / 0x00650360 / 0x0064b2c0 |
| `strchr` / `strstr` | 0x00669060 / 0x00668b60 | 0x0064a840 / 0x0064a340 |
| `_stricmp` | 0x0066bd20 | 0x0064ccc0 |
| `_atoi64` | 0x006699ce | none |
| `abs` | 0x0066b1fa | none (inlined) |
| `qsort` / `shortsort` / `swap` | 0x0066a17f / 0x0066a2d3 / 0x0066a321 | 0x0064baaf / 0x0064bc03 / 0x0064bc51 |
| `_errno` (`&_getptd()->_terrno`) | 0x0066fbae | 0x00651db0 |
| `_isctype(c, mask)` | 0x0066be25 | 0x0064cc3e |
| `__crtLCMapStringA` | 0x0066e45c | 0x00650100 |
| `__crtGetStringTypeA` | 0x00671939 | 0x006536e9 |
| `_ftol` | 0x00668a3c | 0x0064a230 |

| Global | Steam | GOG |
|---|---|---|
| `__lc_handle[6]` (`LC_CTYPE` at +8) | 0x00cf1aec | 0x00ccf494 |
| `__mb_cur_max` | 0x00756f0c | 0x0073ab5c |
| `_pctype` (points to `_ctype + 2`) | 0x00756d00 → 0x00756d0a | 0x0073a950 → 0x0073a95a |
| `__setlc_active` / `__unguarded_readlc_active` | 0x00cf3124 / 0x00cf3128 | 0x00cd0ac4 / 0x00cd0ac8 |

`_atoi64` is Steam's only: its one caller is WinMain's handling of
`+connect_lobby` (the Steam lobby to join), which GOG's exe does not have.
GOG's compiler inlined `abs`.

## The locale

Each function that depends on the locale has two paths. The C locale's
folds ASCII (`toupper`, `tolower`, `_strupr`, `_strnicmp`, which check
`__lc_handle[LC_CTYPE] == 0`) or reads the ctype table (the classification
functions, `strtoxl`, `_atoi64`, which check `__mb_cur_max <= 1`). The other
takes the locale lock (`InterlockedIncrement` of
`__unguarded_readlc_active`, or `_lock(0x13)` while `__setlc_active` is
set) and calls `__crtLCMapStringA` or `_isctype`, which allocate on the
stack with `_alloca` and call `LCMapStringA/W`, `GetStringTypeA/W` and the
code page conversions.

Nothing in either exe writes `__lc_handle`, `__mb_cur_max` or `_pctype`:
every instruction that names them reads them (the `lea` of `__lc_handle`
in `_stricmp` and `_strnicmp` too, which only compares `[eax+8]`), no data
holds their addresses, and `setlocale` is not linked (`_setmbcp` is, but it
sets up only the multibyte tables, below). The
image has the handles 0, `__mb_cur_max` 1 and `_pctype` pointing into the
C locale's table, so the game always runs the C locale's path. The
hand-written functions implement only that path; the tester keeps the
same values in its states (`globals = { __lc_handle = "image" }`).

The table (`_ctype`, 257 words, EOF's first) has the bits `_UPPER` 1,
`_LOWER` 2, `_DIGIT` 4, `_SPACE` 8, `_PUNCT` 0x10, `_CONTROL` 0x20,
`_BLANK` 0x40, `_HEX` 0x80 and `_ALPHA` 0x100. The C locale's marks only
ASCII: entries 0x80 to 0xFF are 0.

- `isdigit`, `isxdigit` and `isspace` read the entry's low byte only,
  `isprint` the whole word (`& 0x157`, which includes `_ALPHA`). They return
  the bits, not 0 or 1, and index the table with the int as it is: EOF is
  the entry before character 0, and values outside -1 to 255 read whatever
  is there.
- `toupper` and `tolower` compare the int, so any value outside 'a'–'z' or
  'A'–'Z' (negative ones, EOF, above 255) comes back unchanged.
  `_toupper_lk` and `_tolower_lk` are the same without the lock; only the
  locale paths of `toupper`, `tolower`, `_stricmp` and `_strnicmp` call
  them.
- `_strupr` compares signed bytes (`cmp cl, 'a'; jl`), so bytes from 0x80
  up stay; it writes only the bytes it changes.
- `_strnicmp` folds 'A'–'Z' to lower case and compares unsigned, giving -1,
  0 or 1; it stops at a terminator in either string, comparing the bytes
  unfolded there (one of them is 0).

## Arguments the originals write

Some of these use their own argument slots as variables. The slots of a
cdecl function are in its caller's frame, which the caller could read, so
a hand-written function writes the same values:

- `qsort` keeps its two stack pointers in the slots of `base` (the stack of
  highs, at `ebp - 0x80`) and `num` (the stack of lows, at `ebp - 0xF8`).
  When it sorts anything (`num >= 2`, `width != 0`) they end one entry below
  their stacks: `entry esp - 0x88` and `entry esp - 0x100`.
- `shortsort` keeps its first pointer, `lo + width`, in the slot of `hi`,
  when `hi > lo`.
- `strtok` keeps the thread's data block in the slot of the delimiters.
- `strtoxl(nptr, endptr, base, flags)` ORs its flags into the slot of
  `flags` as it finds them (`2` a minus sign, `8` a digit read, `4`
  overflow; the caller passes `1` for unsigned), and replaces a base of 0
  with 10, 8 or 16. `strtoul` calls it with copies in its own frame.
- `_atoi64` keeps the value of the last digit (`ch - '0'`) in the slot of
  its string.

## eax of functions that return nothing

`qsort`, `shortsort` and `swap` return nothing, but callers could see eax:

- `swap(a, b, width)` leaves `a` if `a == b`, else `a + width`.
- `shortsort` leaves what its last `swap` left, or `lo` if `hi <= lo`.
- `qsort` leaves eax unchanged when it has nothing to sort; otherwise what
  the last step before its stack ran empty left: `shortsort`'s, or after a
  partition `loguy` (the larger part on the left) or `lo + width` (on the
  right).

## Frames and registers

What these functions leave below their return address and in ecx and edx,
on the C locale's path, which later code can read (`docs/ARCHITECTURE.md`,
"What a hand-written function keeps"). Pushes are listed from the return
address down. The hand-written string, character and sort functions keep
none of it: later code reads nothing of theirs that matters
(`tools/recomp/data/kept.json`).

- `toupper` and `tolower` push ebx; `_toupper_lk` ebp, ecx (a local) and
  ebx; `_tolower_lk` ebp, ecx, ebx, esi and edi. None changes ecx or edx.
- `isdigit`, `isxdigit`, `isspace` and `isprint` leave `_pctype` in ecx.
- `strncmp` pushes ebp, edi, esi and ebx and leaves the result in ecx.
- `strrchr` pushes ebp and edi. Its backward `repne scasb` from the
  terminator, with a count of the length plus one, leaves the index of the
  character found in ecx, or 0.
- `memchr` pushes ebx, and edi once whole dwords remain after the bytes
  up to alignment. ecx holds the last byte compared xored with the one
  searched for, or for a dword the bit test of its zero bytes (0 where it
  has none), or the bytes of one it looked at one by one, xored as it went;
  edx the position past what it compared.
- `strcspn` pushes ebp, esi and eight zero dwords, a bitmap of the set's
  characters (`bts [esp], eax`), which stays. It leaves the set's
  terminator in edx and the result in ecx.
- `wcslen` leaves the string in ecx and, once past the first unit, the
  terminator it read in dx.
- `_strupr` pushes ebp, ecx twice (two locals, the second of which it
  clears), esi and edi; it leaves the terminator in edx and the last
  character, upper-cased, in cl.
- `_strnicmp` pushes ebp, edi, esi and ebx and leaves the result in ecx;
  for a count, it loads 0x20 (the case difference) into dh.
- `strtok` pushes ebp, has a 32-byte bitmap of the delimiters and of the
  terminator in its frame, pushes ebx, esi and edi, and calls `_getptd`;
  then `push 8; pop ecx`, `push 7; pop edi` and its loops' `push 1; pop r`
  leave 1 where that call's return address was. ecx holds the bitmap's byte
  of the last character it looked up, edx the new position.
- `strtoxl` pushes ebp, has three locals (the position, the number and the
  largest number that can take another digit), pushes ebx, esi and edi,
  and `push 16; pop ecx` leaves 16 below them, where `toupper`'s argument
  goes for a letter. It keeps the character in bl, the position in esi and
  the letters' classes (0x103) in edi, which `toupper` and `_errno` see.
  ecx is the last digit's or letter's value, or `_pctype` if it read none;
  edx the remainder of 0xFFFFFFFF by the base, or what `_errno` leaves.
- `_atoi64` reserves a local with `push ecx`, where it keeps the sign's
  character, and pushes ebx, ebp, esi and edi; it multiplies the total
  (ebp:ebx) by 10 with `_allmul`. Its last `pop ecx` leaves the sign's
  character (the first after the white space) in ecx.
- `_alldiv` pushes edi, esi and ebx and writes the magnitudes of negative
  operands over them in its argument slots; `_aullrem` pushes ebx. Both
  leave ecx as `_aulldiv` does (below): the divisor's low dword where its
  high one is 0, else the high one times the first estimate of the
  quotient. `_allshl` and `_aullshr` leave cl & 31 in cl for counts from
  32 to 63. Later code reads none of this of the 64-bit helpers, only
  their results (`tools/recomp/data/kept.json`), so the hand-written ones
  leave nothing else.
- `swap` pushes esi, and ebx when it swaps; it leaves its pointers past the
  elements in eax and ecx (the elements themselves if `a == b`) and the
  width less one in edx, with the first element's last byte in dl.
- `shortsort` pushes ebp and edi, and ebx and esi when there is anything to
  sort, and keeps the largest element in ebx, the one it compares in esi
  and the end in edi, which the comparator sees. `pop ecx` after each call
  of the comparator leaves the slot of its second argument in ecx.
- `qsort` pushes ebp, has 0xF8 bytes of locals (the stack pointer at
  `ebp - 4`, `loguy` at `ebp - 8`, the stacks), pushes ebx, esi and edi,
  and keeps `lo` in ebx, `hi` in esi and `higuy` in edi.

## qsort

MSVC 6's: a quicksort that swaps the middle element (`lo + size / 2 *
width`) to the front as pivot, scans `loguy` up while `comp(loguy, lo) <=
0` and `higuy` down while `comp(higuy, lo) >= 0`, swaps the pair until they
cross, and swaps the pivot to `higuy`. Of the two parts, compared as signed
differences (`higuy - 1 - lo` against `hi - loguy`), the larger is pushed
on an explicit stack of 30 entries and the smaller sorted next, so the
stack holds at most log2 of the number of elements. A part of 8 elements or
fewer goes to `shortsort`, a selection sort that swaps the largest element
(the first of equal ones: `comp(p, max) > 0`) to the end. `swap` swaps byte
by byte, forwards. It is not stable, and the order of equal elements
depends on this exact sequence of comparisons and swaps.

## strtok, strtoul, the others

- `strtok(string, delimiters)` calls `_getptd` first, then builds a bitmap
  of the delimiters including the terminator, so both of its scans stop at
  the end of the string. Without a string it continues at the thread's
  `_token` (offset 0x18 of the data block); it skips delimiters, ends the
  token at the next one with a 0, and stores the position after it (or the
  terminator's) in `_token`. An empty token returns null.
- `strtoxl` skips white space by the table's `_SPACE`, takes one sign,
  refuses a base below 0, 1 or above 36 (storing `nptr` at `endptr`,
  returning 0), and reads `0x`/`0X` for bases 0 and 16. A digit is
  `(signed char)ch - '0'` if the table says `_DIGIT`, a letter
  `toupper((signed char)ch) - 'A' + 10` if it says `_ALPHA`, `_UPPER` or
  `_LOWER`; the first one not below the base ends the number. Overflow (and
  for signed conversions a value beyond `LONG_MIN` or `LONG_MAX`) sets
  `errno` to `ERANGE` through `_errno` and saturates. Without a digit the end
  is `nptr` and the result 0. A minus sign negates the result, also an
  unsigned one.
- `_atoi64` skips white space, takes one sign, and reads decimal digits by
  the table with no overflow check: the value wraps. It multiplies with
  `_allmul`.
- `_ultoa(value, buffer, radix)` is `xtoa(value, buffer, radix, 0)` and
  returns the buffer.
- `wcslen` reads 16-bit units at any alignment; `strcspn` builds a bitmap
  of the set without its terminator.

## Copies, searches and the other conversions

The hand-written file and FLC functions call `memcpy`, `strcpy`,
`strcat`, `_itoa` and `atol`, which keep none of their frames, as the
others of issue #32 do (`tools/recomp/data/kept.json`).

- `memcpy` and `memmove` are the same code (MSVC 6's `memcpy.asm`, built
  twice). Issue #32's table has their addresses the other way round:
  0x0066b5a0 is `memcpy`, which `fread`, `fwrite`, `realloc` and
  `__crtGetEnvironmentStringsA` call, as MSVC 6's sources do, and 0x00669270
  `memmove`, which the game calls to shift the rest of an array over the
  elements it removes (`memmove(p, p + n, len - n)`). Both copy forwards unless the destination is above
  an overlapping source (`src < dst < src + n`, unsigned), then backwards,
  so their bytes are always `memmove`'s. They push ebp, edi and esi and
  return the destination. Forwards they copy bytes until the destination is
  aligned, backwards until the end of its last dword is, then the dwords,
  fewer than 8 of them unrolled through a table (backwards with a negated
  count), more with `rep movsd`, then the last bytes through a table: ecx
  is the number of dwords left over (forwards), its negation (backwards)
  or 0 after `rep movsd`, and edx the number of last bytes. Fewer than 4
  bytes to an unaligned destination go through the bytes' table alone, with
  edx 3 and ecx `n - 4` (forwards) or `n` (backwards). Some of the jumps
  index back from a table's end (`jmp [ecx*4+table_end]` with a negated
  count) or never take a table's first entry (`and eax, 3`, 1 to 3), which
  the tester's copies of them keep.
- `strcat` finds the destination's terminator a byte at a time until the
  pointer is aligned, then a dword at a time (the zero-byte test of
  `strlen`, leaving the dword plus 0x7EFEFEFF in edx), then copies the
  source a byte at a time until it is aligned, then a dword at a time, the
  dword with the terminator stored as far as it goes (a byte, a word, a
  word and a zero byte, or the dword). `strcpy` is `push edi; mov edi,
  [esp+8]` and a jump into that copy. Both push edi and leave the source's
  position in ecx and the last byte or dword read in edx. They copy
  forwards as they read, so a destination above an overlapping source reads
  what they wrote, as with `strncpy`.
- `strncat(dst, src, count)` does nothing for a count of 0 but push edi.
  Otherwise it pushes esi and ebx too, finds the terminator as `strcat`
  does, copies bytes until the source is aligned, then dwords while
  `count / 4` lasts (ebx keeps the count), then the `count & 3` bytes left,
  and writes a terminator of its own only when the count runs out first.
- `strchr` pushes ebx, compares bytes until the string is aligned, then
  pushes edi and esi and tests a dword at a time for the character (the
  dword XOR the character in every byte, by the zero-byte test) and for a
  terminator, looking at the bytes of a dword in which either test fires.
  The terminator matches a character of 0. `strstr` pushes edi, ebx and
  esi, returns the haystack for an empty needle, and for a needle of one
  character jumps into `strchr` after its first instruction (with the
  character in eax). Otherwise it looks for the needle's first two
  characters, compares the rest two at a time, and after a mismatch goes
  on from the second character of the place it tried.
- `_stricmp` pushes ebp, edi, esi and ebx. In the C locale it folds 'A'
  to 'Z' to lower case and compares unsigned, giving -1, 0 or 1; the fold
  leaves `0x20` or 0 in cl (the first string's byte of the last pair that
  differed).
- `_isctype(c, mask)` has an ebp frame and a local (`push ecx`). For `c`
  from -1 to 255 it returns the table's entry `& mask` and leaves the
  table's pointer in ecx. Any other int is a character of one byte, or two
  if the table marks `(c >> 8) & 0xFF` as a lead byte (the C locale's
  never does), which it writes into its local and asks Windows the type of
  with `__crtGetStringTypeA(CT_CTYPE1, local, 1 or 2, &c + 2, 0, 0, 1)`:
  the type goes into the upper half of the argument slot of `c`, and a
  second type into that of `mask`, which it reads afterwards. It returns 0
  if the call fails. This path is not the other locales': the game's own
  calls reach it in the C locale with any int outside the range.
- `_itoa(value, buffer, radix)` has an ebp frame and calls `xtoa(value,
  buffer, radix, radix == 10 && value < 0)`, then returns the buffer. Other
  radices convert the value as unsigned. `xtoa` does not check the radix: 0
  divides by zero, 1 never ends (it writes digits until it faults) and
  above 36 the digits go on past 'z'.
- `atol` pushes ebx, ebp, esi and edi, skips white space by the table's
  `_SPACE`, takes one sign, and reads decimal digits by `_DIGIT` with no
  overflow check: the value wraps, unlike `strtol`'s. It leaves the table's
  pointer in ecx. `atoi` pushes its argument again, calls `atol` and pops
  it into ecx.

## _ftol

MSVC 6 compiles every cast of a floating-point value to an integer to a
call of `_ftol` (178 direct calls in Steam's code, among them the game's
random numbers, `docs/re/rand.md`). It takes ST(0), pops it, and returns the
value truncated towards zero as an int64 in edx:eax; a cast to a 32-bit
integer uses eax. Its code is the same in both releases:

```
push   ebp
mov    ebp, esp
add    esp, -0Ch
fnstcw [ebp-2]          ; the control word on entry
mov    ax, [ebp-2]
or     ah, 0Ch          ; rounding control: towards zero
mov    [ebp-4], ax
fldcw  [ebp-4]
fistp  qword [ebp-0Ch]  ; pops ST(0)
fldcw  [ebp-2]          ; restored
mov    eax, [ebp-0Ch]
mov    edx, [ebp-8]
leave
ret
```

So the result does not depend on the rounding control on entry, nor on the
precision control, which only rounds arithmetic. A NaN, an infinity or a
value outside the int64 range gives the integer indefinite,
0x8000000000000000, and sets the invalid-operation flag; with that
exception unmasked, the x87 stores nothing and raises it at the next
waiting instruction. The game runs with every exception masked. The x87
model has no exception flags and raises no exceptions (`fistp` stores the
indefinite whatever the mask), and an empty ST(0) is whatever its register
held; the hand-written `_ftol` does the same, through the model's own
`fistp` and pop. Below the return address the original's frame holds the
saved ebp, the control word on entry (`ebp-2`), the one it loads (`ebp-4`)
and the result (`ebp-0Ch`), none of which later code reads
(`tools/recomp/data/kept.json`), so the hand-written one keeps none. ecx is left alone; ax held the control
word, but eax is the result's low dword at the end.

## Math functions

MSVC 6's `floor`, `ceil` and `sin`, and the error handling they share. The
code is the same in both releases but for `sin`, which only Steam's exe has:
GOG's compiler emits `fsin` inline. Steam calls `sin` once, from the
Steam-only code at 0x00657ef0 that fills a 256-entry table at 0x00cef508.

| Function | Steam | GOG | Calls from game code |
|---|---|---|---|
| `floor` / `ceil` | 0x0066a5d8 / 0x0066babe | 0x0064bf08 / 0x0064cd90 | 13 / 2 |
| `sin` | 0x0066b2e4 | none | 1 |
| `_frnd` | 0x0067092a | 0x00652b2c | |
| `_ctrlfp` | 0x00670a9d | 0x00652c9f | |
| `_statfp` / `_clrfp` / `_set_statfp` | 0x00670a80 / 0x00670a8e / 0x00670ac0 | 0x00652c82 / 0x00652c90 / 0x00652cc2 | |
| `_sptype` | 0x00670965 | 0x00652b67 | |
| `_decomp` / `_set_exp` | 0x006709bf / 0x0067093c | 0x00652bc1 / 0x00652b3e | |
| `_handle_qnan1` / `_except1` | 0x00670272 / 0x006702c6 | 0x00652474 / 0x006524c8 | |
| `_raise_exc` / `_handle_exc` | 0x0067035e / 0x00670611 | 0x00652560 / 0x00652813 | |
| `_umatherr` / `_set_errno` | 0x00670828 / 0x006708b0 | 0x00652a2a / 0x00652ab2 | |
| `_get_fname` / `_errcode` | 0x006708d8 / 0x006708fd | 0x00652ada / 0x00652aff | |
| `_matherr` (the default) | 0x006732af | 0x006551ff | |
| `_convertTOStoQNaN` | 0x0067174c | none | |
| `_startOneArgErrorHandling` / `_87except` | 0x006716d7 / 0x00673771 | none | |

| Global | Steam | GOG |
|---|---|---|
| `_matherr_flag` (9876: the program has no `matherr`) | 0x007578a0 | 0x0073d500 |
| floor's and ceil's control words (0x173f, 0x1b3f) | 0x00756ca0, 0x00756cf0 | 0x0073a930, 0x0073ab70 |
| the names by operation code (27 of {code, name}) | 0x00757548 | 0x0073d1e8 |
| `_fastflag` (0: the error handling runs) | 0x00cf1a00 | none |

### floor and ceil

`floor(x)` sets the control word to 0x173f with `_ctrlfp` (rounding down,
64-bit precision, every exception masked; `ceil`'s is 0x1b3f, rounding up)
and keeps the caller's. It loads x, which quiets a signalling NaN, and tells
NaNs and infinities apart by the exponent: an infinity comes back as it is,
a quiet NaN goes to `_handle_qnan1`, and a signalling one (which the load
has quieted, so it never gets here) to `_except1` as an invalid operation
with x + 1.0 as its result. Otherwise it rounds with `_frnd` (`frndint`,
through memory), restores the caller's control word and returns the result,
unless the result is not x and the caller's control word unmasks the
precision exception: then `_except1` with the inexact exception. Each path
restores the caller's control word through `_ctrlfp`. The operation codes
are 0xB for `floor` and 0xC for `ceil`.

`_ctrlfp(new, mask)` keeps the old control word in a local that `push ecx`
reserves, so the high half of the dword it builds is ecx's, and loads the
new word from its `mask` argument's slot, which it writes; it returns the
old word sign-extended.

### The error path

`_handle_qnan1(op, x, cw)` and `_except1(flags, op, arg, result, cw)` end
with `matherr` when the program has its own (`_matherr_flag` is 0): through
`_umatherr`, which fills an `_exception` with `_get_fname`'s name for the
operation and calls `_matherr`, setting `errno` with `_set_errno` unless it
returns nonzero. In the game the flag is 9876, so they set `errno` (EDOM for
a NaN) and restore the control word themselves.

`_except1` first lets `_handle_exc(flags, &result, cw)` give the results of
the exceptions that `cw` masks, as the x87 would: the result as it is for
an invalid operation and a division by zero, infinity or the largest double
by the rounding for an overflow, the result denormalised (through
`_decomp`, `_set_exp`) for an underflow. Each is raised in the status word by
`_set_statfp`, which does an operation that raises it (an invalid `fistp`
over its own argument, overflowing and underflowing stores, 1 / 0, an
inexact store of pi). Only an exception that `cw` unmasks leaves
`_handle_exc` returning 0; then `_raise_exc` fills an `_FPIEEE_RECORD` in
`_except1`'s frame (the cause, the enable bits of the control word, the
status word through `_statfp`, the rounding and precision, the operation,
the operand and the result), clears the status word with `_clrfp`, and
calls `RaiseException` with the exception's Windows code (0xC000008F for
inexact, ...). The HLE's `RaiseException` traps (guest exceptions are not
dispatched). Were it to return, `_raise_exc` takes back what a handler left
in the record, but the original puts its rounding into the precision field
of the control word and the other way round, a bug of MSVC 6's.
`_errcode` maps the flags to an `_exception` type (domain, singularity,
overflow, underflow; 5 for a partial loss of significance) and
`_set_errno` the type to EDOM (domain) or ERANGE (singularity, overflow,
underflow).

The x87 model sets no exception flags, and raises nothing: where the
original reads the status word (`_statfp` in `_raise_exc`), it sees what the
recompiled code sees. Only `floor` and `ceil` of a NaN and of an inexact
result with the precision exception unmasked reach the error path from the
game's code, and the game runs with every exception masked.

### sin

Steam's `sin` is MSVC 6's x87 version:

- the entry `sin` (0x0066b2e4) loads its argument with `_fload_withFB`
  (0x00671765), which loads a NaN or an infinity as an 80-bit value without
  quieting it and returns in ZF whether it is one, and falls into the body
  (0x0066b2ed);
- `_CIsin` (0x0066b2d0), the entry for an argument on the x87 stack, calls
  `_checkTOS_withFB` (0x006717a8) and then the body. Nothing calls `_CIsin`
  and nothing holds its address, so the body runs only as `sin`'s;
- the body saves the control word over edx's low half below the return
  address, loads 0x27f unless that is it, and computes `fsin`; for an
  argument beyond its range (C2) it reduces it by 2pi (an 80-bit constant)
  with `fprem1` until C2 clears, and computes `fsin` again. Then it returns
  through `_math_exit` (0x006717cb), which restores the control word and
  pops edx, or with `_fastflag` set `_fast_exit` (0x006717be). Both pop
  `sin`'s return address: they are only jumped to. `_math_exit` reports an
  inexact result (type 8) when the caller's control word was not 0x27f,
  masks the precision exception and the status word has it;
- a NaN goes to `_convertTOStoQNaN`, which quiets a signalling one (adding
  1.0) as a domain error (1) and takes a quiet one as no error (7); an
  infinity gives the real indefinite as a domain error. Then
  `_startOneArgErrorHandling(type, name, op)` (0x006716d7, operation code
  0x1E) fills an `_exception` with the result and the argument and calls
  `_87except`, which maps the type to exceptions for `_handle_exc` and
  `_raise_exc` as `_except1` does, and then to `matherr` or `errno`.

`_fload_withFB` and `_checkTOS_withFB` return in the flags, and the exits
return from `sin`, so a hand-written `sin` has to do their work itself;
`sin` shares its body with `_CIsin`, which nothing reaches. The model's
`fsin` is the host's libm `sin` of a double, as is QEMU's. Beyond 2^63 the model's `fprem1` reduces by 2pi rounded to a
double in one exact step, so its results there are far from the x87's, as
the recompiled code's are; the game's table needs none of that.

### Not used

Nothing in Steam's exe reaches these (the recompiler's `reachable`): only
they call each other, and nothing holds their addresses. `_CIsqrt`
0x0066b210, `sqrt` 0x0066b224 and its body 0x0066b22d, `_CIcos` 0x0066b380,
`cos` 0x0066b394 and its body 0x0066b39d, `_CIsin` 0x0066b2d0 (above),
`_twoToTOS` 0x00671720, `_check_overflow_exit` 0x006717f5,
`_check_range_exit` 0x00671809, `_startTwoArgErrorHandling` 0x006716c0
(which jumps into `_startOneArgErrorHandling`), `_load_CW` 0x00671735, and
MSVC 6's x87 dispatch `_trandisp1` 0x006714f0 and `_trandisp2` 0x00671557.
They stay recompiled and never run.

## Files and streams

The game reads and writes its files through the C runtime's streams:
saves, the scenario, text and art files all pass through `fread` and
`fwrite`, 1138 direct calls between them. Below the streams are the
low-level handles, and below those the files: the Win32 file functions,
which the HLE implements, for the original's code, and the platform's file
API for the hand-written low-level I/O ("The handles on the platform",
below); the tester has an in-memory file system under both
(`tools/recomp/tests/files.py`).

| Function | Steam | GOG |
|---|---|---|
| `fopen` / `_fsopen` | 0x006698bf / 0x0066988e | 0x0064b09f / 0x0064b06e |
| `fclose` / `_fclose_lk` | 0x006696d8 / 0x00669709 | 0x0064aeb8 / 0x0064aee9 |
| `fread` / `_fread_lk` | 0x00669cf4 / 0x00669d23 | 0x0064b3e3 / 0x0064b412 |
| `fwrite` / `_fwrite_lk` | 0x00669755 / 0x00669784 | 0x0064af35 / 0x0064af64 |
| `fseek` / `_fseek_lk` | 0x0066ab4b / 0x0066ab77 | 0x0064c47b / 0x0064c4a7 |
| `ftell` / `_ftell_lk` | 0x0066a9c8 / 0x0066a9ea | 0x0064c2f8 / 0x0064c31a |
| `remove`, `_access` | 0x006698d2, 0x0066a565 | 0x0064b0b2, 0x0064be95 |
| `_getstream`, `_openfile` | 0x0066fa73, 0x0066f903 | 0x00651c75, 0x00651b05 |
| `_lock_file` / `_unlock_file` | 0x0066f2d0 / 0x0066f322 | 0x00651194 / 0x006511e6 |
| `_lock_file2` / `_unlock_file2` | 0x0066f2ff / 0x0066f351 | 0x006511c3 / 0x00651215 |
| `_filbuf`, `_flsbuf` | 0x0066fc77, 0x0066db3a | 0x00651e79, 0x0064f7de |
| `_getbuf`, `_freebuf`, `_flush` | 0x0067278f, 0x0066f6e8, 0x0066ac61 | 0x006546e1, 0x006515ac, 0x0064c591 |
| `_stbuf`, `_ftbuf`, `_ungetc_lk` | 0x0066fbc0, 0x0066fc4d, 0x00672ef1 | 0x00651dc2, 0x00651e4f, 0x00654e41 |
| `_sopen` | 0x00672fe0 | 0x00654f30 |
| `_close` / `_close_lk` | 0x0066f608 / 0x0066f665 | 0x006514cc / 0x00651529 |
| `_read` / `_read_lk` | 0x0066fd53 / 0x0066fdb8 | 0x00651f55 / 0x00651fba |
| `_write` / `_write_lk` | 0x0066f713 / 0x0066f778 | 0x006515d7 / 0x0065163c |
| `_lseek` / `_lseek_lk` | 0x0066f374 / 0x0066f3d9 | 0x00651238 / 0x0065129d |
| `_chsize_lk`, `_setmode_lk` | 0x0067414d, 0x0067431f | 0x00655fcd, 0x0065619f |
| `_alloc_osfhnd`, `_set_osfhnd`, `_free_osfhnd` | 0x0066ff91, 0x006700b4, 0x00670130 | 0x00652193, 0x006522b6, 0x00652332 |
| `_get_osfhandle`, `_isatty` | 0x006701af, 0x006727d3 | 0x006523b1, 0x00654725 |
| `_lock_fhandle` / `_unlock_fhandle` | 0x006701f1 / 0x00670250 | 0x006523f3 / 0x00652452 |
| `_errno`, `__doserrno`, `_dosmaperr` | 0x0066fbae, 0x0066fbb7, 0x0066fb3b | 0x00651db0, 0x00651db9, 0x00651d3d |

Issue #37's table has `fread` and `fwrite` the wrong way round: 0x00669755
copies into the stream's buffer and calls `_flsbuf` and `_write`.

| Global | Steam | GOG |
|---|---|---|
| `_iob` (20 FILEs) and `__badioinfo` after it | 0x00757138, 0x007573b8 | 0x0073cdd0, 0x0073d050 |
| `__piob` (the streams' table) and `_nstream` | 0x00cf2104, 0x00cf3120 | 0x00ccfaa4, 0x00cd0ac0 |
| `__pioinfo` (64 blocks of handles) and `_nhandle` | 0x00cf2000, 0x00cf2100 | 0x00ccf9a0, 0x00ccfaa0 |
| `errtable` (45 Win32 errors and their errnos) | 0x007573e0 | 0x0073d080 |
| `_fmode`, `_umaskval`, `_commode`, `_cflush` | 0x00cf1db0, 0x00cf1a08, 0x00cf1d78, 0x00cf1b14 | 0x00ccf758, 0x00ccf3a4, 0x00ccf720, 0x00ccf4bc |
| `_stdbuf` (`_stbuf`'s two buffers), `__app_type` | 0x00cf1b18, 0x00756cb4 | 0x00ccf4c0, 0x0073a944 |

### The structures

A stream is a FILE of 0x20 bytes: `_ptr`, `_cnt`, `_base`, `_flag`, `_file`,
`_charbuf`, `_bufsiz` and `_tmpfname`. `_iob` holds the first 20; the others
are 0x38 bytes, with a critical section of their own at 0x20, and come from
`malloc` as `_getstream` needs them. `__piob` points to `_nstream` stream
pointers (512 in the game), the first 20 of them `_iob`'s. The flags are
`_IOREAD` 1, `_IOWRT` 2, `_IONBF` 4, `_IOMYBUF` 8, `_IOEOF` 0x10, `_IOERR`
0x20, `_IOSTRG` 0x40, `_IORW` 0x80, `_IOYOURBUF` 0x100, `_IOSETVBUF` 0x400,
`_IOFLRTN` 0x1000, `_IOCTRLZ` 0x2000 and `_IOCOMMIT` 0x4000; a stream is in
use when it has one of 0x83.

A low-level handle is an index into `__pioinfo`'s blocks of 32 entries of
0x24 bytes: the OS handle, the osfile bits (FOPEN 1, FEOFLAG 2, FCRLF 4,
FPIPE 8, FNOINHERIT 0x10, FAPPEND 0x20, FDEV 0x40, FTEXT 0x80), the byte a
pipe or a device read ahead (`pipech`, LF for none), whether the handle's
critical section is made, and the critical section. `__badioinfo` stands
for handle -1. errno and `_doserrno` are fields 8 and 0xC of the thread's
data block, which `_errno` and `__doserrno` return the addresses of.

### Locks

The stream functions take the stream's lock around their `_lk` variants:
`_iob`'s streams use the lock table's locks 0x1C to 0x2F (`_lock_file`
takes any pointer from `&_iob[0]` to `&_iob[19]`, even inside an entry),
the others their own critical section. `_lock_file2(i, s)` decides by the
index instead. A handle's lock is made on first use under lock 0x11
(`_lock_fhandle` increments the made flag rather than setting it) and
taken by `_close`, `_read`, `_write` and `_lseek` around their `_lk`
variants, which give EBADF (`_doserrno` 0) and -1 for a handle that is not
below `_nhandle` (unsigned) or not open. `_lock_fhandle` and the `_lk`
functions trust the handle. `_getstream` and `_alloc_osfhnd` scan under
locks 2 and 0x12, take a free stream's or handle's lock, and look again,
for another thread may have taken it meanwhile; the tester cannot make
that happen, so those paths are not tested.

### Errors

`_dosmaperr(e)` stores e in `_doserrno` and looks it up in `errtable`;
errors from 0x13 to 0x24 not in it are EACCES, those from 0xBC to 0xCA
ENOEXEC, the others EINVAL. It returns errno's address, with ecx the errno
of a table hit. `remove` takes a DeleteFileA failure whose last error is 0
for success. `_access` looks only at the read-only attribute, and only for a
mode with the write bit (EACCES, `_doserrno` 5); a directory passes.

### Opening

`fopen(name, mode)` is `_fsopen(name, mode, _SH_DENYNO)`, which gets a free
stream from `_getstream` (locked), and has `_openfile` parse the mode and
call `_sopen`. The first character must be r, w or a; then `+`, `b`/`t`,
`c`/`n` (commit, from `_commode`), `S`/`R`, `T` and `D`; the first unknown,
repeated or conflicting one silently ends the parsing. `_sopen` maps the
flags to CreateFileA's access, disposition and attributes (read-only when
the permission mode less `_umaskval` has no write bit), takes a handle from
`_alloc_osfhnd`, and asks GetFileType: 0 closes it and fails, with errno
from the GetLastError after CloseHandle (MSVC 6's order), 2 sets FDEV and 3
FPIPE. A text file opened for reading and writing loses a final Ctrl-Z
(`_chsize_lk`). Without `_O_TEXT` or `_O_BINARY` the mode follows `_fmode`.

`_sopen` writes two of its argument slots: the top byte of the path's (the
osfile bits FDEV and FPIPE, once open) and of the share flag's (the byte it
reads to look for the Ctrl-Z).

### Reading and writing

`fread` and `fwrite` multiply the size and the count modulo 2^32 (a product
that wraps to 0 transfers nothing and returns 0), go through the stream's
buffer, and transfer whole multiples of the buffer size directly with
`_read` and `_write` (0x1000 for an unbuffered stream). They return the
whole elements transferred before an end of file or an error, and use the
slots of their buffer and stream arguments as variables. `_filbuf` and
`_flsbuf` get a buffer of 0x1000 bytes from `_getbuf` (or the stream's
two-byte `_charbuf` when `malloc` fails); `_flsbuf` writes the slots of
both its arguments and writes an unbuffered character straight from its
argument's slot.

In text mode `_read_lk` turns CR LF into LF in place, keeps a lone CR,
stops at Ctrl-Z (setting FEOFLAG but for a device), and for a CR at the end
of what it read reads one more byte, which a pipe or device keeps in
`pipech` and a file gives back with a seek of -1. `_write_lk` translates
LF to CR LF through a buffer of 0x400 bytes on its stack (which can take
0x401: the test comes after the pair), and returns the bytes written less
every LF it translated, so a short write can return less than was written,
even a negative count. Writing nothing without an error is ENOSPC, but for
a device whose first byte is Ctrl-Z. FAPPEND seeks to the end first.

### Seeking

`fseek` refuses (EINVAL) a stream not in use and an origin other than 0, 1
and 2, turns SEEK_CUR into SEEK_SET by `ftell` (adding its -1 too, on
failure), flushes, makes a read-write stream undecided again, and gives a
read stream with its own buffer `_fseek`'s small buffer size of 0x200. A
seek that works clears FEOFLAG. `ftell` is the handle's position less the
bytes still in the buffer, or plus those written to it; in text mode each
LF counts once more, for its CR, and at the end of a file read in text mode
it counts the buffer's newlines up to where the buffer ended before it
counted, and the Ctrl-Z.

### The handles on the platform

The hand-written low-level I/O (`civ3/crt/lowio.cpp`: `_sopen`, `_close_lk`,
`_lseek_lk`, `_read_lk`, `_write_lk`, `_chsize_lk` and `_commit`, all
`native`, #152) works on the platform's files (`platform/file.h`), not
Windows': an ioinfo entry's OS handle is the platform's handle of the file,
which is never 0 or -1, so the runtime's own tests of it hold. Nothing outside
the runtime reads an OS handle: of the recompiled code, only `_chsize_lk` and
`_commit` called `_get_osfhandle`, and they are hand-written now. The standard
handles that `_ioinit` puts in entries 0 to 2 stay the HLE's (GetStdHandle,
GetFileType), and only the runtime-error message writes to one, with
WriteFile.

Every platform file is a disk file: `_sopen` never sets FDEV or FPIPE (a
handle `_ioinit` inherited still may), and asks the platform for no share
mode or attributes. What the permission mode (a read-only file),
`_O_TEMPORARY` (delete on close), `_O_SHORT_LIVED`, `_O_SEQUENTIAL` and
`_O_RANDOM` asked of CreateFileA is gone: the game opens its files with
`fopen` in the modes "r", "rt", "rb", "wb", "a" and "a+", which ask none of them
(`fopen`'s `T`, `D`, `S` and `R` would), and the permission mode it passes
has the write bit, which `_umaskval`, 0, leaves. ReadFile's ERROR_BROKEN_PIPE, which ends a pipe's read,
cannot happen either.

The platform's errors (`platform::file::Error`) are Windows' for errno: each
stands for a Win32 error (`platform::file::windows_error`), which `_dosmaperr`
maps through `errtable` as before, so `_doserrno` and errno are what the
original's would be given that error. Only the runtime reads them: every call
of `_errno` and `__doserrno` in both releases is the runtime's own, and of
those only `_sopen` (ERROR_NEGATIVE_SEEK, an empty file) and `_chsize_lk`
(ERROR_ACCESS_DENIED) look at `_doserrno`. The thread's last error, which the
Win32 calls set, is not set at all: no recompiled caller of GetLastError reads
it after a call into the runtime's file functions, only after its own Win32
calls.

`_write_lk` translates text into a buffer of the host's now, chunk by chunk
as before. `_chsize_lk` writes its zeros from one of the host's as the
binary write of `_write_lk` that the original makes between two calls of
`_setmode_lk`, which switch the handle to binary mode and back, and leaves
the mode they switched back to in the size's argument slot, where the
original keeps it.

### Not used, or not by the game

`_set_osfhnd` and `_free_osfhnd` mirror handles 0 to 2 to SetStdHandle in a
console program only (`__app_type` 1); the game is a GUI program. The
`_filbuf` path that enlarges a small own buffer to 0x1000 without
reallocating it is MSVC 6's relic: nothing in this runtime makes an own
buffer of 0x200 bytes.

## File system, directory search and time

| Function | Steam | GOG |
|---|---|---|
| `rewind`, `fgets` | 0x00669630, 0x0066a503 | 0x0064ae10, 0x0064be33 |
| `fflush` / `_fflush_lk`, `flsall` | 0x0066ac04 / 0x0066ac33, 0x0066acc6 | 0x0064c534 / 0x0064c563, 0x0064c5f6 |
| `_commit`, `_filelength` | 0x00670bd8, 0x00669f43 | 0x00652dda, 0x0064b829 |
| `_chmod`, `_mkdir`, `rename` | 0x0066a6a7, 0x0066a6e6, 0x0066b07b | 0x0064bfd7, 0x0064c016, 0x0064c9c2 |
| `_findfirst`, `_findnext`, `_findclose` | 0x0066a7af, 0x0066a87c, 0x0066a944 | 0x0064c0df, 0x0064c1ac, 0x0064c274 |
| `__timet_from_ft`, `__loctotime_t` | 0x0066a964, 0x00670b16 | 0x0064c294, 0x00652d18 |
| `__tzset` / `_tzset_lk` | 0x00671a82 / 0x00671ab0 | 0x0065396f / 0x0065399d |
| `_isindst` / `_isindst_lk`, `cvtdate` | 0x00671d37 / 0x00671d58, 0x00671f04 | 0x00653c24 / 0x00653c45, 0x00653df1 |
| `_getenv_lk` | 0x00673841 | 0x006556c1 |
| `clock`, `time`, `_strlwr` | none | 0x0064ce5f, 0x0064ced7, 0x0064d0c1 |

`clock`, `time` and `_strlwr` are GOG's only: its GameSpy code calls them, and
`strtok` in both releases. The SDK is dropped (`docs/re/multiplayer.md`), so
only the build without hand-written code still calls them.
`_tzset_lk` calls `atol`, and `_getenv_lk` calls
`_mbsnbicoll`, which compares with the locale's CompareString, and
`__wtomb_environ` when there is only the wide environment (below). The time zone's
globals are `_timezone`, `_daylight`, `_dstbias` and `_tzname` (Steam
0x007577b0 to 0x0075783c, GOG 0x0073d418 to 0x0073d4a4), and the cached
transitions `dststart` and `dstend` ({tm_year, day of the year,
milliseconds}).

### Streams and handles

- `rewind` flushes the stream, clears `_IOERR`, `_IOEOF` and the handle's
  FEOFLAG (`__badioinfo`'s for a handle of -1, and with no check against
  `_nhandle` otherwise), makes a read-write stream undecided and seeks to
  0. eax is `_unlock_file`'s; `_lseek`'s result is lost.
- `fgets(buf, n, s)` reads at most n - 1 bytes, up to and with a newline,
  and ends them with a NUL. For n <= 0 it returns null without taking the
  lock; at the end of the file before any byte it returns null and writes
  nothing. It counts n down in its own argument slot.
- `fflush(NULL)` is `flsall(0)`, which flushes the streams being written
  and returns 0 or -1; `flsall(1)` (`_flushall`) flushes all and counts
  them. `_fflush_lk` also commits a stream with `_IOCOMMIT`.
- `_commit` is FlushFileBuffers: EBADF for a bad or closed handle and for a
  failure (`_doserrno` the Win32 error), but 0 for a failure whose last
  error is 0; on the platform, `platform::file::commit`, which never fails
  without an error. `_filelength` seeks to the end and back, and gives -1, EBADF
  for a bad handle.

### Files and directories

- `_chmod` sets or clears only the read-only attribute, by the mode's
  `_S_IWRITE`. WinMain makes `conquests.biq` and `conquests.mb` read-only
  this way (`docs/re/exe-os.md`, 1.3).
- `_mkdir` is CreateDirectoryA and `rename` MoveFileA (which does not
  replace a file that is there); a failure goes through `_dosmaperr`, but
  one whose last error is 0 counts as success.
- `_findfirst` and `_findnext` keep the WIN32_FIND_DATAA on their stacks
  and copy it to a `_finddata_t`: the attributes (0 for
  FILE_ATTRIBUTE_NORMAL), the three times through `__timet_from_ft`, the
  size's low dword and the name. A failure is ENOENT for Win32 errors 2, 3
  and 18, ENOMEM for 8 and EINVAL for anything else, and -1, without
  `_doserrno`. `_findclose` gives EINVAL on failure.

On the platform (`civ3/crt/stdio.cpp` and `fileops.cpp`, all `native`, #153):

- `remove`, `_access`, `_mkdir` and `rename` are the platform's `remove`,
  `attributes`, `make_directory` and `rename`, with errno through
  `_dosmaperr` from the Win32 error each of its errors stands for
  (ERROR_ALREADY_EXISTS for a name that is taken); none fails without one.
- `_chmod` only asks whether the path is there: the platform keeps no
  read-only attribute of its own, as the HLE's SetFileAttributesA set none,
  and nothing the game reads depends on the two files' being read-only.
- `_findfirst`, `_findnext` and `_findclose` are the platform's directory
  search (`find_first`, `find_next`, `find_close`), whose handle the search's
  is, with the same `_finddata_t` and errnos, and `__timet_from_ft` takes a
  FILETIME to a `time_t` without Windows (below).

### Time

`__timet_from_ft(ft)` converts a file's time to a `time_t` by
FileTimeToLocalFileTime, FileTimeToSystemTime and `__loctotime_t(..., -1)`:
-1 for a FILETIME of 0, a failed conversion or a year outside 1970 to 2038;
past 2038-01-19 03:14:07 the result wraps negative. `__loctotime_t` counts
365 days a year and a leap day every fourth (from 1901), adds `_timezone`,
and `_dstbias` where its daylight flag is 1, or -1 with `_daylight` set and
`_isindst` saying so. It indexes the days before each month with no range
check, and writes the standard-time result into its year's argument slot.
It sets only `tm_hour`, `tm_mon`, `tm_year` and `tm_yday` of the struct tm
it gives `_isindst`, which on a day of a change also reads `tm_min` and
`tm_sec`: what earlier code left on the stack decides there, so a rewrite
that keeps the results has to keep the struct tm where the original has it,
with what earlier calls leave around it.

`_tzset_lk` takes the zone from TZ (through `_getenv_lk`) or from Windows:

- TZ is `SSS[+|-]hh[:mm[:ss]][DDD]`: `_timezone` is the offset in seconds
  (UTC = local + `_timezone`), and any character after it sets `_daylight`
  (to that character) and names daylight time; `_dstbias` stays. A TZ
  equal to the last one changes nothing; one shorter than three characters
  is read past its end.
- From GetTimeZoneInformation (`tzapiused`): `_timezone` is (Bias +
  StandardBias where the zone has a standard date) * 60; `_daylight` is set
  where it has both a daylight date and a daylight bias, with `_dstbias`
  (DaylightBias - StandardBias) * 60; the names come through
  WideCharToMultiByte, cut at 63 bytes and empty when that fails.

`_isindst` asks `cvtdate` for the year's start and end of daylight time:
the zone's rule (the n-th weekday of a month, the fifth meaning the last)
or absolute dates, or with TZ the US rules before 2007 (the first Sunday of
April and the last of October, at 02:00). The end is taken to standard
time with `_dstbias`, moving a day where that crosses midnight. Where the
start comes before the end (the northern hemisphere) daylight time is from
the start to the end; otherwise (the southern) it is outside the days
between the end and the start. On the day of a change it compares the
milliseconds into the day. Steam's `cvtdate` has MSVC 6's bug of comparing
the month's first weekday with `<`: a rule for the first such weekday of a
month that begins on it comes out a week late. GOG's compares with `<=`,
the fixed code.

GOG's `clock` is the FILETIME now less `_start_time`, in milliseconds (the
low dword of the 64-bit division); its `time` puts GetLocalTime through
`__loctotime_t` with Windows' daylight flag, which it asks again only when
the UTC minute changes.

Under the HLE the environment has no TZ, and GetTimeZoneInformation gives
only Bias, the host's offset now, as TIME_ZONE_ID_UNKNOWN: `_daylight` and
`_dstbias` are 0 and `_isindst` is never called. FileTimeToLocalFileTime
adds the host's offset now, so `__timet_from_ft` gives the file's UTC time.
In deterministic mode (`CIV3R_DETERMINISTIC`) the offset is 0, so the
conversions are fixed; the files' own times are the host files', which it
does not fix, but the game's only caller of `_findfirst` and `_findnext`
(the removal of the autosaves at a new game's start, 0x005a1250, GOG
0x00593ac0, `docs/re/saves.md`, "Autosaves") uses only their names: of the
`_finddata_t` it reads `name` alone.

So the hand-written `__timet_from_ft` (`civ3/crt/fileops.cpp`) converts
without the local time: the FILETIME's whole seconds since 1970, as 32 bits,
for the years 1970 to 2038 by UTC, and -1 for 0 and other times. That is
the original's under the HLE in deterministic mode exactly. With the host's
offset it differs for the times within the offset of 1970-01-01 and
2039-01-01, which the original takes by the local time's year, and after a
change of the host's offset (daylight saving) during a session: the
runtime's `_timezone` is the offset when it was first set up, which the
HLE's FileTimeToLocalFileTime no longer adds. It calls neither
`__tzset` nor Windows: the runtime's time zone is set up by the first of
the other time functions that needs it, which read the same zone. The
tester's states hold the deterministic mode's zone, set up already
(`tools/recomp/tests/files.py`, ZONE).

### What the time functions' helpers leave

The time functions' frames depend on what `strncpy`, `strcmp` and
`_aulldiv` leave on the stack and in ecx and edx: `strncpy` saves edi, esi
and ebx; `strcmp` leaves the strings' positions in edx and ecx; `_aulldiv`
saves ebx and esi and leaves the divisor's low dword or its estimate in
ecx. Later code reads only `_aulldiv`'s result
(`tools/recomp/data/kept.json`), so the readable ones keep only that.

## Compiler helpers

Functions that MSVC 6 calls on its own rather than the program
(`civ3/crt/helpers.cpp`, issue #40): the iterators that construct and
destroy the elements of arrays of objects (the runtime's `ehvec.cpp`), the
stack probe of large frames (`chkstk.asm`) and the handler of pure virtual
calls (`purevirt.c`). The code is the same in both releases.

| Function | Steam | GOG | `ret` | Direct call sites (game code) |
|---|---|---|---|---|
| `` `eh vector destructor iterator'(array, size, count, dtor) `` | 0x00668a63 | 0x0064a257 | `ret 10h` | 632 |
| `` `eh vector constructor iterator'(array, size, count, ctor, dtor) `` | 0x00668ccf | 0x0064a4af | `ret 14h` | 232 |
| `` `eh vector vbase constructor iterator'(array, size, count, ctor, dtor) `` | 0x0066a481 | 0x0064bdb1 | `ret 14h` | 3 |
| `_chkstk` / `_alloca_probe` | 0x00669020 | 0x0064a800 | `ret` (esp lowered) | 105 (99 in game code) |
| `_purecall` | 0x00668c07 | 0x0064a3e7 | `ret` | none, 179 vtable slots |

| Global | Steam | GOG |
|---|---|---|
| The iterators' scope tables (destructor, constructor, vbase constructor; one entry each) | 0x006902e0, 0x00690300, 0x00690358 | 0x00672d38, 0x00672d58, 0x00672dc8 |
| Their `__finally` blocks | 0x00668acb, 0x00668d39, 0x0066a4eb | 0x0064a2bf, 0x0064a519, 0x0064be1b |
| `__ArrayUnwind` | 0x00668ae3 | 0x0064a2d7 |

The iterators are stdcall functions with an `_except_handler3` frame:
`push ebp; mov ebp, esp`, the registration (try level -1, the scope table,
the handler, the previous `fs:[0]`) linked into `fs:[0]`, 0xC bytes of
locals for the destructor iterator and 0x10 for the constructor ones, then
ebx, esi and edi. The constructor or destructor is a thiscall function,
called with the element in ecx and the iterator's ebp in ebp:

- The destructor iterator adds `size * count` (`imul`, which it leaves in
  eax) to its array argument, then `dec`s its count argument and stops when
  it goes negative, so it destroys the elements from the last to the
  first, none for a count below 1, each with the address in its array
  slot, which it lowers by the size first; esi holds the size. It returns
  what the last destructor left in eax, or `size * count`.
- The constructor iterators count up in the local at ebp-0x1C to the count
  (a signed compare, `jge`), constructing from the first element to the
  last, each with the address in esi, which they add the size to and store
  in their array slot after the call; eax holds the index at each call and
  at the return. The vbase one keeps 1 in edi (`push 1; pop edi`) and
  pushes it as the constructor's argument, which tells it to construct its
  virtual bases; the constructor pops it.
- Each sets its done flag (ebp-0x1C for the destructor iterator, ebp-0x20
  for the constructor ones; edi for the vbase one) and the try level to -1,
  then calls its `__finally`, which calls `__ArrayUnwind(array, size,
  count or index, dtor)` only when the flag is 0, so only when a
  constructor or destructor threw. Guest exceptions are never dispatched,
  so that cannot happen, and the hand-written iterators leave the
  `__finally` out. The registration is unlinked through ecx (`mov ecx,
  [ebp-10h]`), which the iterators return with. Later code reads nothing
  of the frame (`tools/recomp/data/kept.json`), and the hand-written
  iterators leave the registration out too.

`_chkstk` takes the frame's size in eax: `push ecx`, then from the
caller's esp after the return down, a `test` of each page while eax is at
least 0x1000, and of the last address; esp becomes that address, ecx is
restored and the return address (left in eax) is pushed there for its
`ret`. It returns with esp lowered by eax, below the return address the
call pushed, which `tools/recomp/stack.py` follows at its call sites by its
first bytes (`51 3d 00 10 00 00`). The touches are for Windows' guard page;
the runtime's stack is mapped in full, so they read nothing that matters,
but a size larger than the stack faults as in the original. Its callers
are the functions with frames of a page or more, `_chsize_lk` among them.

`_purecall` is `_amsg_exit(_RT_PUREVIRT)` (25, "pure virtual function
call"), which ends the process; nothing calls it directly.

## C++ exceptions

The throw and the classes it uses (the
runtime's `throw.cpp`, `stdexcpt.cpp` and `typinfo.cpp`). Nothing in the
game catches what it throws, so guest exceptions are fatal and the rest of
the C++ runtime cannot run (`docs/ARCHITECTURE.md`, "Exceptions", which
lists the throws). The code is the same in both releases.

| Function | Steam | GOG | `ret` | Direct call sites (game code) |
|---|---|---|---|---|
| `_CxxThrowException@8(object, throw_info)` | 0x00669227 | 0x0064aa07 | `ret 8` | 15 (Steam), 12 (GOG) |
| `exception::exception(const char* const&)` | 0x00669138 | 0x0064a918 | `ret 4` | 7 |
| `exception::exception(const exception&)` | 0x00669175 | 0x0064a955 | `ret 4` | 2 |
| `exception::~exception` | 0x006691bf | 0x0064a99f | `ret` | 11 (2 calls, 9 tail jumps; GOG 1 and 10) |
| `` exception::`scalar deleting destructor'(flags) `` | 0x0066911c | 0x0064a8fc | `ret 4` | none, vtable slot 0 |
| `exception::what` | 0x006691d5 | 0x0064a9b5 | `ret` | none, vtable slot 1 |
| `type_info::~type_info` | 0x006691e2 | 0x0064a9c2 | `ret` | 1 |
| `` type_info::`scalar deleting destructor'(flags) `` | 0x0066920b | 0x0064a9eb | `ret 4` | none, vtable slot 0 |

| Global | Steam | GOG |
|---|---|---|
| `exception`'s vtable (scalar deleting destructor, `what`) | 0x00690310 | 0x00672d68 |
| "Unknown exception" | 0x00690318 | 0x00672d70 |
| `type_info`'s vtable | 0x00690330 | 0x00672d88 |
| The exception record `_CxxThrowException` copies | 0x00690338 | 0x00672d90 |

An `exception` is its vtable, its message and whether it owns the message
(0xC bytes). Constructed from a string, it allocates a copy (`strlen` + 1
bytes from `operator new`, then `strcpy`) and owns it, even when the
allocation failed and the message is null. The copy constructor copies the
owner flag and, if it is set, the other's message the same way, else the
pointer; a set flag with a null message reaches `strlen(NULL)`. The
destructor reads the flag before it writes the vtable back, then frees the
message with `operator delete` if the flag is set. `what` returns the
message, or "Unknown exception" for none. The standard library's
`logic_error` and `out_of_range` derive from it (their vtables add
`_Doraise`).

A `type_info` is its vtable, the undecorated name `name()` caches on the
heap (null until asked, and nothing asks) and the decorated name (".H",
".?AVout_of_range@std@@"). Its destructor writes the vtable back, then
frees the cached name with `free` under `_lock(_TYPEINFO_LOCK)` (0x1B).

The scalar deleting destructors are `push esi; mov esi, ecx`, the
destructor, and `operator delete(this)` if bit 0 of the flags is set; they
return `this`.

`_CxxThrowException` opens an ebp frame of 0x20 bytes, copies the template
record there with `rep movsd` (code 0xE06D7363, flags 1, not continuable,
three parameters, the first the magic number 0x19930520), stores the object
and the ThrowInfo as the other two parameters, and calls
`RaiseException(code, flags, 3, &parameters)`, which does not return. The
ThrowInfo's catchable-type array names the thrown type first, then its
bases.

Left recompiled, as nothing can reach them at run time (addresses Steam /
GOG): `__CxxFrameHandler` (0x00668480 / 0x00649b2a, the target of every
`FuncInfo` stub) and `__InternalCxxFrameHandler`, `FindHandler`,
`CatchIt`, `CallCatchBlock`, `BuildCatchObject`, `__FrameUnwindToState`,
`_CallSettingFrame@12`, `_JumpToContinuation`, `_UnwindNestedFrames`,
`__CxxUnhandledExceptionFilter` (0x0066e680 / 0x00650544), `terminate`
(0x0066c96a / 0x0064dcfa), `_except_handler3` (0x0066bc44 / 0x0064d2a4),
`__global_unwind2`, `__local_unwind2` (0x0066871a / 0x00649dc2),
`__NLG_Notify` and `__ArrayUnwind` (0x00668ae3 / 0x0064a2d7), with the
validation helpers that call `IsBadReadPtr` and the like.

## The end: exit, atexit and runtime errors

| Function | Steam | GOG |
|---|---|---|
| `_initterm` | 0x006689f0 | 0x0064a1e7 |
| `__onexitinit`, `_onexit`, `atexit` | 0x00668ca0, 0x00668c10, 0x00668c8e | 0x0064a480, 0x0064a3f0, 0x0064a46e |
| `exit`, `_exit`, `doexit` | 0x00668917, 0x00668928, 0x00668939 | 0x0064a10e, 0x0064a11f, 0x0064a130 |
| `_lockexit` / `_unlockexit` | 0x006689de / 0x006689e7 | 0x0064a1d5 / 0x0064a1de |
| `__endstdio` (`_fcloseall`), `_flushall` | 0x0066f2bc (0x00672f5f), 0x0066acbd | 0x00651180 (0x00654eaf), 0x0064c5ed |
| `_amsg_exit`, `fast_error_exit` | 0x0066b1b1, 0x0066b1d6 | 0x0064caf8, 0x0064cb1d |
| `_FF_MSGBANNER`, `_NMSG_WRITE`, `__crtMessageBoxA` | 0x0067135d, 0x00671396, 0x006736e8 | 0x0065355d, 0x00653596, 0x00655638 |
| `abort`, `raise`, `siglookup` | 0x00672094, 0x006738be, 0x00673a40 | 0x00653f81, 0x0065573e, 0x006558c0 |
| `_msize` ("The heap") | 0x0066daf5 | 0x0064f6f0 |

| Global | Steam | GOG |
|---|---|---|
| `__onexitbegin`, `__onexitend` | 0x00cf3158, 0x00cf3154 | 0x00cd0b00, 0x00cd0afc |
| `_C_Exit_Done`, `_C_Termination_Done`, `_exitflag` (a byte) | 0x00cf1a48, 0x00cf1a44, 0x00cf1a40 | 0x00ccf3e4, 0x00ccf3e0, 0x00ccf3dc |
| `__xp_a..__xp_z`, `__xt_a..__xt_z` | 0x0069d3f4..0x0069d3fc, 0x0069d400..0x0069d408 | 0x006803e4..0x006803ec, 0x006803f0..0x006803f8 |
| `__error_mode`, `_adbgmsg`, `_aexit_rtn` | 0x00cf1a54, 0x00cf1c28, 0x00756cb0 | 0x00ccf3f0, 0x00ccf5d0, 0x0073a940 |
| `_NMSG_TEXT` (`rterrs`, 18 entries) | 0x007576e8 | 0x0073d388 |
| MessageBoxA, GetActiveWindow, GetLastActivePopup as found | 0x00cf1d80, 0x00cf1d84, 0x00cf1d88 | 0x00ccf728, 0x00ccf72c, 0x00ccf730 |
| SIGINT's, SIGBREAK's, SIGABRT's and SIGTERM's actions | 0x00cf1d8c, 0x00cf1d90, 0x00cf1d94, 0x00cf1d98 | 0x00ccf734, 0x00ccf738, 0x00ccf73c, 0x00ccf740 |

The C initialisers (`__xi`) are `__onexitinit`, `__inittime`,
`__initstdio`, `__initmbctable` and one that installs the C++ runtime's
unhandled-exception filter **[names: guess]**, after a null; `_initterm`
skips nulls and reads the table's end from its argument slot on each pass.
The pre-terminators (`__xp`) are a null and `__endstdio`, the terminators
(`__xt`) a null and the function that puts the previous filter back.

### The atexit table

`__onexitinit` allocates the table, 0x80 bytes (32 entries), before the
C++ constructors run, and `_amsg_exit(_RT_ONEXIT)` ends the process if it
cannot. Each constructor of a static object with a destructor registers
it with `atexit` (229 calls in the game code); `atexit` is 0 or -1 by
whether `_onexit` returned the function, so registering a null function
gives -1 too. `_onexit`, under the exit lock (`_EXIT_LOCK1`, 0xd), asks
`_msize` how large the table's block is and, where it has no room for one
more entry (the size is below the table's length plus 4), grows it by 16
bytes with `realloc`: every 4 entries past 32 move the table, and the
allocation order decides where later blocks land. A failed `realloc`
leaves the table as it was and returns 0.

### exit

`exit(code)` is `doexit(code, 0, 0)`, `_exit(code)` `doexit(code, 1, 0)`;
`_cexit` and `_c_exit`, which set `retcaller`, are not linked. Under the
exit lock, `doexit` terminates the process at once (TerminateProcess of
GetCurrentProcess) when `_C_Exit_Done` is set, which it sets only just
before ExitProcess, so only an exit from another thread while the process
ends sees it. It sets `_C_Termination_Done` and `_exitflag` (`retcaller`),
and unless `quick` calls the atexit table from its end to its start,
reading the start again after each call, then the pre-terminators; then the
terminators, and ExitProcess. Under the HLE ExitProcess is
`rc::process_exit`, which runs the host's handlers (`rc::at_process_exit`)
and ends the host process with `std::_Exit`, without unwinding the host
stack: no code after the call runs.

`__endstdio` flushes every stream (`_flushall`, `flsall(FLUSHALL)`) and,
with `_exitflag`, jumps to `_fcloseall`, which closes every stream from
the fourth on and frees those beyond `_iob` with their critical sections.
Nothing else reaches `_fcloseall`, which the function discovery does not
take for a function of its own: it is `__endstdio`'s code. The game never
sets `_exitflag`.

### Runtime errors

`_amsg_exit(n)` writes the banner (`_FF_MSGBANNER`) if `__error_mode` is
`_OUT_TO_STDERR`, then the message (`_NMSG_WRITE`), and calls `_aexit_rtn`
(`_exit`) with 255; `fast_error_exit`, the entry's error exit before the
heap and the thread's data exist, calls ExitProcess(255) instead. Where
messages go is `__error_mode`: stderr for 1, or for 0 (the default) in a
console program (`__app_type` 1); otherwise a message box. The game is a
GUI program and nothing sets the mode, so its runtime errors come in a box.

`_NMSG_WRITE` looks the number up in `_NMSG_TEXT`, 18 entries of {number,
text}; a number that is not there reads the dword after the table as the
number of a nineteenth (GOG's `_timezone`). On stderr it writes the text
with WriteFile, and the count written goes to its own argument's slot. In a
box, but never for `_RT_CRNL`, the message is "Runtime Error!\n\nProgram:
", the program's path (GetModuleFileNameA, or "<program name unknown>"),
"\n\n" and the text, with the caption "Microsoft Visual C++ Runtime
Library" and MB_OK | MB_ICONHAND | MB_SETFOREGROUND | MB_TASKMODAL. A path
of 60 bytes or more with its NUL is cut to its last 59 after "...", written
over the path's own bytes. The arguments of the string calls stay on the
stack until the end, so each call is deeper than the one before.
`__crtMessageBoxA` loads user32 with LoadLibraryA and
finds MessageBoxA, GetActiveWindow and GetLastActivePopup with
GetProcAddress on its first call, keeping them in globals; the box's owner
is the active window's last active popup. Without user32 or MessageBoxA it
returns 0.

### abort and signals

Only the C++ runtime's `terminate` calls `abort` (`_NMSG_WRITE(_RT_ABORT)`,
`raise(SIGABRT)`, then `_exit(3)`), and nothing else reaches `raise` and
`siglookup`, so they never run in the game. `raise` takes the actions of
SIGINT, SIGBREAK, SIGABRT and SIGTERM from globals under the signal lock
(`_SIGNAL_LOCK`, 1), and those of SIGILL, SIGFPE and SIGSEGV from the
thread's action table (`siglookup`, by signal); other signals give -1.
SIG_IGN does nothing, SIG_DFL ends the process with `_exit(3)`, and a
handler is reset to SIG_DFL (for SIGFPE every floating-point entry of the
thread's table) and called; for the exceptions with the thread's exception
pointers cleared around the call, and for SIGFPE with the FPE code set to
`_FPE_EXPLICITGEN` (0x8c), which the handler gets as its second argument.

## Code pages, national language support and the environment

| Function | Steam | GOG |
|---|---|---|
| `__initmbctable` (in `__xi`) / `_setmbcp` | 0x006736cc / 0x006732f4 | 0x0065561c / 0x00655244 |
| `getSystemCP` / `CPtoLCID` | 0x006734a1 / 0x006734eb | 0x006553f1 / 0x0065543b |
| `setSBCS` / `setSBUpLow` | 0x0067351e / 0x00673547 | 0x0065546e / 0x00655497 |
| `_ismbblead` / `_ismbbtype` | 0x006732b2 / 0x006732c3 | 0x00655202 / 0x00655213 |
| `__crtLCMapStringA`, `__crtGetStringTypeA`, `__crtCompareStringA` | 0x0066e45c, 0x00671939, 0x00674380 | 0x00650100, 0x006536e9, 0x00656200 |
| `strncnt` | 0x006745fd | 0x00650324 |
| `_mbsnbicoll` / `_mbschr` | 0x00674272 / 0x0067486e | 0x006560f2 / 0x006566c3 |
| `__wtomb_environ` / `__crtsetenv` | 0x006742b1 / 0x00674628 | 0x00656131 / 0x0065647d |
| `findenv` / `copy_environ` / `_strdup` | 0x006747af / 0x00674807 / 0x00674905 | 0x00656604 / 0x0065665c / 0x0065675a |

| Global | Steam | GOG |
|---|---|---|
| `__mbcodepage` / `__ismbcodepage` / `__mblcid` | 0x00cf1dc4 / 0x00cf1ddc / 0x00cf1fe4 | 0x00ccf76c / 0x00ccf77c / 0x00ccf984 |
| `__mbulinfo[3]` / `_mbcasemap[256]` / `_mbctype[257]` | 0x00cf1dd0 / 0x00cf1de0 / 0x00cf1ee0 | 0x00ccf770 / 0x00ccf780 / 0x00ccf880 |
| `fSystemSet` / `__mbctype_initialized` | 0x00cf1d7c / 0x00cf3150 | 0x00ccf724 / 0x00cd0af8 |
| `__rgctypeflag[4]` / `__rgcpinfo[5]` | 0x00757910 / 0x00757918 | 0x0073d570 / 0x0073d578 |
| which API works: LCMapString's, GetStringType's, CompareString's | 0x00cf1b0c, 0x00cf1c2c, 0x00cf1dbc | 0x00ccf4b4, 0x00ccf5d4, 0x00ccf764 |
| `_environ` / `__initenv` / `_wenviron` | 0x00cf1a28 / 0x00cf1a2c / 0x00cf1a30 | 0x00ccf3c4 / 0x00ccf3c8 / 0x00ccf3cc |

All of them run at startup or inside other functions of the runtime; none
is called from game code.

### The code page tables

The runtime's initialiser `__initmbctable` calls `_setmbcp(_MB_CP_ANSI)`
once. `getSystemCP` turns `_MB_CP_OEM` (-2) and `_MB_CP_ANSI` (-3) into
GetOEMCP's or GetACP's code page, by a tail jump to the import, and
`_MB_CP_LOCALE` (-4) into `__lc_codepage`, setting `fSystemSet` for those
three. `_setmbcp`, under the lock `_MB_CP_LOCK` (0x19), then:

- does nothing for the code page it has (0);
- for 0 sets up a single-byte one (`setSBCS`: no flags, code page and
  locale 0);
- for a code page of its own table `__rgcpinfo` (932, 936, 949, 950, 1361),
  ORs into `_mbctype` the flags of `__rgctypeflag` (1, 2, 4, 8) over each
  of the entry's four kinds of byte ranges (4 is `_M1`, a lead byte, 8 `_M2`,
  a trail byte), copies its `__mbulinfo`, and sets `__ismbcodepage`;
- for any other asks GetCPInfo: with MaxCharSize 1 it has no lead bytes;
  above 1 its LeadByte ranges get `_M1` and every byte from 1 to 0xFE `_M2`;
  `__mbulinfo` is cleared and the locale is `CPtoLCID`'s (0x411, 0x804,
  0x412 and 0x404 for the four East Asian code pages, else 0);
- when GetCPInfo fails it falls back to the single-byte tables if the code
  page was Windows' own, else returns -1.

Then `setSBUpLow` gives each byte its case: where GetCPInfo knows the code
page, `__crtGetStringTypeA` classifies the 256 bytes (lead bytes replaced by
spaces, and byte 0 too) and `__crtLCMapStringA` maps them to lower and upper
case: an upper-case byte gets `_SBUP` (0x10) and its lower case in
`_mbcasemap`, a lower-case one `_SBLOW` (0x20) and its upper case; otherwise
it does the same for ASCII. `_setmbcp` writes the code page into its own
argument slot. Under the HLE GetACP gives 1252 and GetCPInfo a single-byte
code page, so `_mbctype` gets no lead bytes and the game's multibyte
functions take their single-byte paths. `setSBUpLow`'s locals are 0x514
bytes of the startup stack.

`_ismbblead(c)` is `_ismbbtype(c, 0, _M1)`: 1 if `_mbctype` gives the low
byte of c a flag of the byte mask, or the ctype table (read at its address,
not through `_pctype`) a class of the other mask, else 0. `_mbschr` is
`strchr` without lead bytes; with them it compares c with each character,
a double-byte one as `lead << 8 | trail`, and a lead byte before the
terminator gives null. `_mbsnbicoll(s1, s2, n)` is
`__crtCompareStringA(__mblcid, NORM_IGNORECASE, s1, n, s2, n,
__mbcodepage) - 2`, 0 for n 0, and `INT_MAX` when the comparison fails.

### The national language support wrappers

`__crtLCMapStringA`, `__crtGetStringTypeA` and `__crtCompareStringA` each
probe once whether the wide API works (LCMapStringW, GetStringTypeW and
CompareStringW of an empty string), else whether the ANSI one does, and
remember the answer in a global of their own (1 the wide one, 2 the ANSI
one; a failure of both is asked again next time). With the ANSI API they
pass their arguments on (GetStringTypeA with the locale's `__lc_handle`
for an lcid of 0). With the wide one they convert with MultiByteToWideChar
in the code page (`__lc_codepage` for 0) into buffers that `_alloca` makes
on the stack, asking the sizes with `MB_ERR_INVALID_CHARS` where bError is
set (CompareString always) and converting without it, and:

- `__crtLCMapStringA` maps, and converts the result back with
  WideCharToMultiByte (`WC_COMPOSITECHECK | WC_SEPCHARS`); a sort key
  (`LCMAP_SORTKEY`), being bytes, is mapped into the destination directly,
  0 if it does not fit;
- `__crtGetStringTypeA` clears its buffer with `memset` first;
- `__crtCompareStringA` compares an empty string itself (counts of 0, after
  `strncnt`): with another empty one it is equal, against two bytes or more
  it is less or greater, and against a single byte equal when that byte is
  a lead byte of the code page (by GetCPInfo's ranges), else less or
  greater. A count of -1 against 0 goes to CompareStringW.

Positive counts go through `strncnt` (the bytes before the terminator, at
most n), whose result is written back into the count's argument slot; the
code page's slot gets `__lc_codepage` where it was 0. Each `_alloca` is in
a `__try` whose `__except` makes the buffer null; it runs only on a stack
overflow, which guest exceptions cannot report, so the hand-written
functions leave it out (`docs/ARCHITECTURE.md`, "Hand-written functions"),
with the exception registration and the try levels, of which later code
reads nothing. The buffers are where the originals have them, and the
calls below them.

### The environment setters

`__wtomb_environ` converts each of `_wenviron`'s strings to the OEM code
page in a heap block and gives it to `__crtsetenv(option, 0)`. `__crtsetenv`
(`_putenv`'s work) finds the name before the '=' with `_mbschr`; with
nothing after the '=' it removes the variable (frees it and moves the later
entries down, then shrinks environ with `realloc`), otherwise it replaces it
or appends it (environ keeps the option itself). The first change copies
environ if it is still `__initenv` (`copy_environ`, with `_strdup`). With
primary set it also calls SetEnvironmentVariableA, from a copy cut at its
'='. `findenv` gives the index of the variable or minus the number of
variables, comparing names with `_mbsnbicoll`.

None of this runs in the game: `getenv` converts the wide environment only
when there is no environ but a `_wenviron`, which only a program with a
wide `main` has, and nothing calls `_putenv`.

## The heap

`operator new`, `operator delete`, `malloc`, `calloc`, `realloc`, `free`,
`_msize` and what they share (`civ3/crt/heap.cpp`, issue #38). Everything
the game allocates comes from here: `operator new` and `operator delete`
have 584 and 941 direct call sites in Steam's code, `free` 339 and `malloc`
95. Unlike the rest of the runtime, the releases' heaps differ: Steam's is
MSVC 6's first, with one small-block heap; GOG's a later build's, which
chooses among three heaps at startup.

| Function | Steam | GOG |
|---|---|---|
| `operator delete` (`free(p)`) / `operator new` (`_nh_malloc(size, 1)`) | 0x006683d6 / 0x006683e1 | 0x00649a80 / 0x00649a8b |
| `malloc` (`_nh_malloc(size, _newmode)`) / `_nh_malloc` | 0x0066885e / 0x00668870 | 0x00649fa7 / 0x00649fb9 |
| `_heap_alloc` / `_callnewh` | 0x0066889c / 0x0066dada | 0x00649fe5 / 0x0064f6d5 |
| `free`, `realloc`, `calloc`, `_msize` | 0x00668816, 0x00669e0b, 0x006718ac, 0x0066daf5 | 0x00649ebe, 0x0064b4fa, 0x00653832, 0x0064f6f0 |
| `_heap_init` | 0x0066cec0 | 0x0064e3c5 |
| `__sbh_heap_init` | 0x0066cf9b (no arguments) | 0x0064e422 (the threshold) |
| `__sbh_find_block`, `__sbh_free_block`, `__sbh_alloc_block` | 0x0066cfd9, 0x0066d004, 0x0066d32f | 0x0064e46a, 0x0064e495, 0x0064e7be |
| `__sbh_alloc_new_region`, `__sbh_alloc_new_group`, `__sbh_resize_block` | 0x0066d638, 0x0066d6e9, 0x0066d7e4 | GOG's, which never run (`realloc` calls its resize at 0x0064ec73) |
| `__heap_select`, `_GetLinkerVersion` | none | 0x0064e27d, 0x0064e250 |
| MSVC 5's small-block heap (`__old_sbh_*`) | none | 0x0064ef69 (its set-up) to 0x0064f635 |

| Global | Steam | GOG |
|---|---|---|
| `_crtheap` (HeapCreate's), `_newmode`, `_pnhHeap` (the new handler) | 0x00cf3144, 0x00cf1ad8, 0x00cf1adc | 0x00cd0ae8, 0x00ccf480, 0x00ccf484 |
| `__sbh_threshold` (0x3f8) | 0x00757014 | 0x00cd0ae4 (set by `__sbh_heap_init`) |
| `__sbh_pHeaderList`, `__sbh_cntHeaderList`, `__sbh_sizeHeaderList` | 0x00cf3140, 0x00cf313c, 0x00cf312c | 0x00cd0ae0, 0x00cd0adc, 0x00cd0acc |
| `__sbh_pHeaderScan`, `__sbh_pHeaderDefer`, `__sbh_indGroupDefer` | 0x00cf3134, 0x00cf3138, 0x00cf3130 | 0x00cd0ad4, 0x00cd0ad8, not read here |
| `__active_heap` | none | 0x00cd0aec |
| The scope tables of `free`, `_heap_alloc`, `realloc`, `_msize` and `calloc` (2 entries each) | none | 0x00672d08, 0x00672d20, 0x00672db0, 0x00672ee0, 0x00673330 |

The issue's pairings are right: GOG's `realloc` (0x0064b4fa), `calloc`
(0x00653832), `_heap_alloc` (0x00649fe5) and `_msize` (0x0064f6f0) are
the functions their callers and their code say. `recomp.match` pairs Steam's
`__sbh_heap_init` with GOG's 0x0064ef69, which is MSVC 5's heap's set-up;
GOG's own is 0x0064e422. Of the issue's range for MSVC 5's heap,
0x0064f636 on are `_mtinitlocks`, `_lock`, `_unlock`, `_callnewh` and
`_msize`, and 0x00653954 is the `__finally` of `calloc`'s second `__try`.

### The heap GOG chooses

GOG's `_heap_init(mtflag)` creates the process heap, then stores
`__heap_select`'s answer in `__active_heap`: 3 sets up MSVC 6's small-block
heap (`__sbh_heap_init(0x3f8)`), 2 MSVC 5's, and anything else (1) uses the
process heap alone. `__heap_select` asks GetVersionExA first and answers 1
for Windows NT 5 or later (platform 2, major version 5 or more); only
otherwise does it read `__MSVCRT_HEAP_SELECT` (`__GLOBAL_HEAP_SELECTED` or
the program's path, then a number after a comma, with `strtol`) and at last
the linker version (`_GetLinkerVersion`: 3 from 6 on, else 2). The HLE's
GetVersionExA reports Windows XP (5.1, NT), so under the HLE GOG's runtime
always takes the process heap: `free` is HeapFree's, `_heap_alloc`
HeapAlloc's of the size rounded up to 16 (1 for 0), `realloc` HeapReAlloc's,
`calloc` HeapAlloc's with HEAP_ZERO_MEMORY and `_msize` HeapSize's. Their
small-block heaps' paths, under `__try` blocks that the process heap's
path does not enter, never run, nor do the small-block heaps' functions,
which nothing else reaches. The hand-written GOG functions keep the
process heap's paths alone, with the `_except_handler3` registration each
links into fs:[0]. `_heap_init` traps if
`__heap_select` ever answers otherwise. `__heap_select` stays recompiled.

### Steam's small-block heap

MSVC 6's `sbheap.c` (`civ3/include/civ3/crt/heap.h`): blocks of up to
`__sbh_threshold` bytes (0x3f8; nothing changes it) come from it, larger
ones and those it cannot give from the process heap, rounded up to 16 (1
for 0). A block has a dword header with its size (the size asked for, a
header and a trailer, rounded up to 16) plus 1 while it is in use, which its
last dword repeats; a free block links into a free list.

- A region is 1 MiB of address space (VirtualAlloc, MEM_RESERVE), 32 groups
  of 32 KiB, committed one at a time. Its header (0x14 bytes, in the array
  at `__sbh_pHeaderList`, which grows by 16 headers with HeapReAlloc) has a
  bit for each free-list size that some group of it has a free block of
  (`entry_hi`/`entry_lo`, size class 0 in bit 31 of the first, 63 in bit 0
  of the second), a bit for each uncommitted group, the address space and
  the region's bookkeeping (0x41c4 bytes, HeapAlloc'd zeroed): the group to
  allocate from first, a byte count for each size of the groups that have
  it, and each group's bits and 64 free lists. Size class i holds blocks of
  16 * (i + 1) bytes, the last 0x400 and more. A list's head is taken for an
  entry 4 bytes before it, so that the lists are rings through their heads.
- A group, when committed, gets 8 free blocks of 0xff0 bytes in the last
  list, one a page from 0xc into it, between dwords of -1 at 8 and 0xffc
  that look like the ends of blocks in use, so that no block merges across
  pages.
- `__sbh_alloc_block(size)` takes the size with the header and the trailer
  up to 16 bytes,
  and looks for a region with a list large enough from `__sbh_pHeaderScan`
  to the end and then from the start, then for one with an uncommitted
  group, in the same order, and commits it (`__sbh_alloc_new_group`), or
  reserves a new region (`__sbh_alloc_new_region`); 0 if that fails. In the
  region it takes the group it used last if that has a list large enough,
  else the first that does, and the first block of the smallest such list.
  The block is that block's end: what is left of it stays free, in the
  list of its new size.
- `__sbh_free_block(header, block)` merges the block with the free blocks
  before and after it into the list of the merged size. A group that has
  no block in use any more is decommitted only when the next one empties
  (`__sbh_pHeaderDefer` and `__sbh_indGroupDefer` remember it, and an
  allocation from it forgets it), and a region whose groups are then all
  decommitted is released and its header taken out of the array
  (`memmove`).
- `__sbh_resize_block` grows a block into the free block after it, or
  shrinks it, freeing the rest; `realloc` does that for a small-block block
  and a size up to the threshold, else moves the block to a new one from
  `__sbh_alloc_block` or HeapAlloc (copying what the old one holds, its
  size less the in-use bit, at most the new size) and frees it, and takes
  any other block to HeapReAlloc. `_msize` of a small-block block is its
  size less 9 (the header, the trailer and the in-use bit), up to 15 bytes
  more than was
  asked; `calloc` clears a small-block block with `memset`.

Steam's `free`, `_heap_alloc`, `realloc`, `calloc` and `_msize` take the
heap's lock (`_HEAP_LOCK`, 9) around the small-block heap. A failed
allocation retries through `_callnewh` while the new handler (`_pnhHeap`)
returns nonzero: `_nh_malloc`'s for `operator new` always and for `malloc`
when `_newmode` is set, and `realloc`'s and `calloc`'s own loops when
`_newmode` is set; nothing in the game sets either. `_nh_malloc` fails sizes
above 0xFFFFFFE0 at once; `realloc` and `calloc` give them to the new
handler too.

### Frames and registers

The hand-written functions are `readable`: they keep none of the
originals' frames (`tools/recomp/data/kept.json`), but they write the
argument slots that the originals use as variables, which are their
callers' memory: the header that `__sbh_alloc_block` keeps in its size's
slot, and `__sbh_free_block`'s block's slot, which holds the list of a free
block it merges with and in its top byte the region's old count of groups
with the merged block's list. Of ecx and edx later code reads nothing.

## Formatted output and input

The printf and scanf families, the conversions of doubles to text and back
that they reach, the 12-byte arithmetic those are made of and the wide
character conversions, issue #36: MSVC 6's `output.c`, `input.c`,
`cvt.c`, `fltout.c`, `intrncvt.c`, `strgtold.c`, `mantold.c`, `tenpow.c`,
`x10fout.c`, `wctomb.c` and `mbtowc.c`. The code is the same in both
releases (`recomp.match` pairs every function "same", but `_output`, below).

| Function | Steam | GOG |
|---|---|---|
| `sprintf`, `vsprintf`, `_vsnprintf` | 0x00668d51, 0x0066ad6a, 0x0066a712 | 0x0064a531, 0x0064c69a, 0x0064c042 |
| `fprintf`, `printf` | 0x006698fc, 0x00669cb3 | 0x0064b0dc, 0x0064b8b3 |
| `_output` | 0x0066dc52 | 0x0064f8f6 |
| `write_char`, `write_multi_char`, `write_string` | 0x0066e393, 0x0066e3c8, 0x0066e3f9 | 0x00650037, 0x0065006c, 0x0065009d |
| `get_int_arg`, `get_int64_arg`, `get_short_arg` | 0x0066e431, 0x0066e43e, 0x0066e44e | 0x006500d5, 0x006500e2, 0x006500f2 |
| `sscanf`, `fscanf`, `_input` | 0x006695fc, 0x0066a5ab, 0x0066e763 | 0x0064addc, 0x0064bedb, 0x00650627 |
| `_hextodec`, `_inc`, `_un_inc`, `_whiteout` | 0x0066f188, 0x0066f1bf, 0x0066f1d9, 0x0066f1f0 | 0x0065104c, 0x00651083, 0x0065109d, 0x006510b4 |
| `_cfltcvt_init`, `_fptrap` | 0x006687de, 0x00672786 | 0x00649e86, 0x006546d8 |
| `_cfltcvt`, `_cftoe`, `_cftof`, `_cftog` | 0x0066ce4a, 0x0066cb98, 0x0066ccbb, 0x0066cdb7 | 0x0064e1da, 0x0064df28, 0x0064e04b, 0x0064e147 |
| `_cftoe2`, `_cftof2`, `_shift`, `_fptostr` | 0x0066cbf9, 0x0066cd10, 0x0066ce9b, 0x006725fd | 0x0064df89, 0x0064e0a0, 0x0064e22b, 0x006544ea |
| `_forcdecpt`, `_cropzeros`, `_positive`, `_fassign` | 0x0066ca9a, 0x0066caf4, 0x0066cb42, 0x0066cb5a | 0x0064de2a, 0x0064de84, 0x0064ded2, 0x0064deea |
| `_fltout2`, `__dtold`, `$I10_OUTPUT` | 0x00672674, 0x006726d0, 0x00673c1e | 0x00654561, 0x006545bd, 0x00655a9e |
| `atof`, `_fltin2`, `__strgtold12` | 0x006695a5, 0x0066e6e4, 0x006728fa | 0x0064ad85, 0x006505a8, 0x0065484a |
| `_atodbl`, `_atoflt`, `_ld12tod`, `_ld12tof`, `_ld12cvt` | 0x006725a3, 0x006725d0, 0x00672577, 0x0067258d, 0x0067240b | 0x00654490, 0x006544bd, 0x00654464, 0x0065447a, 0x006542f8 |
| `_ZeroTail`, `_IncMan`, `_RoundMan`, `_CopyMan` | 0x00672211, 0x0067225a, 0x006722b0, 0x0067233c | 0x006540fe, 0x00654147, 0x0065419d, 0x00654229 |
| `_FillZeroMan`, `_IsZeroMan`, `_ShrMan` | 0x00672357, 0x00672363, 0x0067237e | 0x00654244, 0x00654250, 0x0065426b |
| `__addl`, `___add_12`, `___shl_12`, `___shr_12` | 0x00673a7d, 0x00673a9e, 0x00673afc, 0x00673b2a | 0x006558fd, 0x0065591e, 0x0065597c, 0x006559aa |
| `___mtold12`, `___ld12mul`, `___multtenpow12` | 0x00673b57, 0x00673eb1, 0x006740d1 | 0x006559d7, 0x00655d31, 0x00655f51 |
| `wctomb` / `_wctomb_lk`, `mbtowc` / `_mbtowc_lk` | 0x006727fc / 0x00672855, 0x00672dcb / 0x00672e28 | 0x0065474e / 0x006547a7, 0x00654d1b / 0x00654d78 |

| Global | Steam | GOG |
|---|---|---|
| `_cfltcvt_tab` (6 entries) | 0x00756f38 | 0x0073ab98 |
| `__decimal_point` ("."), `__mb_cur_max` (1) | 0x00756f10, 0x00756f0c | 0x0073ab60, 0x0073ab5c |
| `__lookuptable` (printf's classes and states, ' ' to 'x') | 0x00690430 | 0x00672ef8 |
| `__nullstring`, `__wnullstring` ("(null)", L"(null)") | 0x00757018, 0x0075701c | 0x0073cca0, 0x0073cca4 |
| scanf's `cbrackset` ("]") and `sbrackset` (" \t-\r]") | 0x00757134, 0x0075712c | 0x0073cdc8, 0x0073cdc0 |
| `_pow10pos`, `_pow10neg` (29 `_LDBL12`s each) | 0x00757b00, 0x00757c60 | 0x0073d760, 0x0073d8c0 |
| `_IeeeDbl`, `_IeeeFlt` | 0x00757868, 0x00757880 | 0x0073d4d0, 0x0073d4e8 |
| "1#QNAN", "1#INF", "1#IND", "1#SNAN", "e+000" | 0x00690934, 0x0069093c, 0x00690944, 0x0069094c, 0x00690428 | 0x006733c8, 0x006733d0, 0x006733d8, 0x006733e0, 0x00672ea8 |
| `__setlc_active`, `__unguarded_readlc_active` | 0x00cf3124, 0x00cf3128 | 0x00cd0ac4, 0x00cd0ac8 |

### What the game formats

The format strings the game passes, from the literals its calls push (the
printf functions' and the game's own wrappers of `vsprintf` and
`_vsnprintf`: the text of a message, a debug log, GOG's GameSpy chat) and
the labels of its text files that it formats with:

- `sprintf` has 112 direct calls in Steam's code, the wrappers 79 more.
  Nearly all format `%d` (156 of the conversions) and `%s` (155), with
  `%c`, `%02d`, `%03d` (GOG), `%x` and `%02x` (GOG), `%lu`, `%ld`,
  `%08lx`, `%I64u` (the Steam lobby's id), `%%` and `%5.1f`, the only
  floating point (the score's graph). `labels.txt` holds formats with
  `%s` and `%d`, and texts with a lone `%` before a space or a letter
  ("30-50% of surface", "% of world population:"), which the game only
  prints.
- `sscanf` has three calls in Steam (" = %d" and "%d\n" twice) and five in
  GOG (with "%x" twice and "HTTP/%d.%d %d %n", GameSpy's), `fscanf` one
  ("%s %d %d %d %d %d\n"), `atof` one, `printf` two and `fprintf` two
  (debug output, of "%s %d %d %d %d %d\n" and a copy of a `sprintf`'s
  text).

The tests go through these, then the rest of the syntax.

### printf

`_output(stream, format, argptr)` is MSVC 6's state machine: each
character's class (`__lookuptable`'s low nibble for ' ' to 'x', else 0)
and the state pick the next state (the high nibble of the entry at class
* 8 + state): normal, percent, flag (`-+ #0`), width (digits or `*`, a
negative `*` width setting `-`), dot, precision (digits or `*`, a
negative `*` precision being none), size (`h`, `l`, `w`, `I64`; a lone `I`
is an ordinary character again) and type. The conversions are those of
MSVC 6: `c`, `C`, `d`, `i`, `o`, `u`, `x`, `X`, `p` (`%08X`), `e`, `E`, `f`,
`g`, `G`, `n` (no output; a short with `h`), `s` and `S` (a null pointer
prints "(null)"), `Z` (a counted string). Any other character after the
flags and sizes writes the previous conversion's text again (`textlen` and
`text` are not reset), a quirk of MSVC 6's. Integers are converted by the C
runtime's 64-bit division, `_aullrem` and `_aulldiv`, into the end of a
512-byte buffer in the frame; a precision drops the `0` flag; `#` prefixes
`0x`/`0X` to hex (not to 0) and forces a leading 0 to octal. Wide strings
and characters go through `wctomb`, and the output ends at the first wide
character it cannot convert; `%C` of one prints nothing. A failed write
makes the count -1, which ends the loop at the next character.

Floating point goes through `_cfltcvt_tab`, which `_fpmath` fills with
`_cfltcvt_init` at startup (until then it holds `_fptrap`, runtime error 2):
`_cfltcvt(&value, buffer, format, precision, caps)` (the precision 6 when
none is given, 1 for `%g` with a precision of 0), then `_forcdecpt` for `#` with a
precision of 0 and `_cropzeros` for `%g` without `#`. A leading '-' in the
text becomes the sign. The digits are always 17 significant ones from
`_fltout2`: `__dtold` makes the double an LDOUBLE and `$I10_OUTPUT`
produces its decimal digits, 17 rounded half up by the 18th, and `_fptostr`
takes as many as the conversion wants, zeros beyond them, rounding half
up again. So MSVC 6 writes `1.000000e+005` (the exponent has at least three
digits, `_cftoe2`'s "e+000" with the digits added in), zeros where a
correctly rounded conversion would go on (`%.20f` of 0.1 is
`0.10000000000000001000`), and for infinities and NaNs the mantissa
`$I10_OUTPUT` names: `1#INF`, `1#IND` (the negative quiet NaN with no
payload, the x87's indefinite), `1#QNAN` and `1#SNAN`, as `1.#INF00`,
`-1.#IND00`, `1.#QNAN0` and the like after the point is put in. `%g` uses
e style for exponents below -4 or from the precision on; a rounding that
carries into a new digit drops the last one. `_positive` is in the table
but nothing calls it.

`$I10_OUTPUT(ld, ndigits, flags, fos)` estimates the decimal exponent from
the binary one (by log10(2) in 16.16 fixed point, from the exponent and the
mantissa's top byte), scales the number by the power of ten from the tables
(`___multtenpow12`, one table entry per octal digit of the power, each a
`___ld12mul`), by 0.1 once more if it is 1 or more, and makes each digit by
multiplying the fraction by 10 (`___shl_12` twice, `___add_12`,
`___shl_12`) and taking the byte above it. `___ld12mul` multiplies the
mantissas in 16-bit pieces into 96 bits, normalises, denormalises with a
sticky bit, and rounds to nearest even at bit 16. It gives up to 21 digits
(17 for printf), plus one it rounds with.

The string functions write through a FILE on their stack (`_IOWRT |
_IOSTRG`, `_cnt` 0x7FFFFFFF or `_vsnprintf`'s count), and put the
terminator in unless `_cnt` has run out, when `_flsbuf` of a string fails:
`_vsnprintf` returns -1 when the output does not fit, and the count when it
fills it exactly, both without a terminator.
`fprintf` and `printf` take the stream's lock (`_lock_file`, or
`_lock_file2(1, stdout)`) and lend stdout and stderr a buffer for the call
(`_stbuf`, `_ftbuf`); their arguments stay on the stack until the end. The
engine reads the arguments from the guest's va_list, a double as two
dwords copied through ecx and eax (not the x87: a signalling NaN keeps its
bits until `_cftoe` and the others load it).

#### The releases' `_output`

`recomp.match` pairs `_output` "changed" with 99.8% of its instructions
aligned. Its code is the same in both releases: every instruction and every
jump and switch-table target lies at the same offset, and the tables it
reads hold the same bytes. The difference `recomp.match` sees is the operand
of `mov al, [eax+table-0x20]`, the character class lookup indexed from
' ': the address 0x20 before `__lookuptable` falls inside a string,
"rePresent" (of IsProcessorFeaturePresent) in Steam's and "LECT" in GOG's,
which its normalisation compares as text. No result depends on it.

### scanf

`_input(stream, format, arglist)` reads characters with `_inc` (the
stream's next byte, `_filbuf` when the buffer is empty) and pushes back
with `_un_inc` (`_ungetc_lk`, but for EOF), counting both in `charcount`
for `%n`. White space in the format skips any white space in the input
(`_whiteout`, by `isspace`); another character must match the input's (both
bytes of a lead byte's); `%` starts a conversion: `*`, a width, the sizes
`h`, `l` (and `L`, a long double read as a double), `w`, `I64`, `N`, `F`,
then the type, any character of which other than the conversions is matched
as itself, giving back the pointer it took. A width of 0 ends the scan. The
conversions skip white space first but `%c`, `%[` and `%n`:

- `%d`, `%i` (0x and 0 prefixes), `%o`, `%u`, `%x`, `%X` and `%p` read
  digits into 32 bits, with I64 into 64 (`_allmul`, `_allshl`; I64's `%p`
  reads decimal), wrapping without a range check, a `-` negating, and store
  a short with `h`;
- `%e`, `%f`, `%g` collect at most 349 characters of a number into a buffer
  in the frame (sign, digits, the decimal point and digits, and an exponent
  after `e` or `E` only when digits came before) and `_fassign` converts
  it: `_atodbl` for `l`, `L` and `h`, `_atoflt` without a size;
- `%c` (one character by default), `%s` (until white space: the scan set
  " \t-\r]", that is everything but space and tab to CR, inverted) and
  `%[...]` (with `^`, ranges either way round, and a `]` first) fill a
  32-byte bitmap in the frame and read while the character's bit, xored
  with the inversion, is set; with `l` or `w` (`%C`, `%S`) each character
  becomes a wide one through `mbtowc`. Only strings get a terminator.

It returns the fields assigned, or EOF when the input ended before any
conversion or match. `sscanf` reads a string through a FILE on its stack
(`_IOREAD | _IOSTRG`, `_cnt` its `strlen`), `fscanf` the stream under its
lock.

`__strgtold12(&ld12, &end, str, mult12, scale, decpt, implicit_E)`, under
`atof` (through `_fltin2`), `_atodbl` and `_atoflt`, is a state machine
over white space (space, tab, LF and CR only), a sign, digits, the decimal
point and an exponent after `e`, `E`, `d` or `D` (or with implicit_E after a
sign alone). It keeps 25 significant digits; with more, MSVC 6 drops the
25th and rounds the 24th up by one if it is 5 or more. The exponent
saturates at 5201, and beyond +-5200 in all the result overflows or
underflows. `___mtold12` makes the digits a 96-bit integer, and
`___multtenpow12` scales it. `_ld12tod` and `_ld12tof` round that to a
double or a float (`_ld12cvt` with `_IeeeDbl` or `_IeeeFlt`): `_RoundMan`
cuts the mantissa at the format's precision and rounds up only when the
first bit cut is set and so is another after it (a tie is cut), and
denormals are rounded again after `_ShrMan`.

### Wide characters

In the C locale `wctomb` makes a wide character up to 0xFF its byte and any
other EILSEQ (-1), and `mbtowc` makes a byte its wide character, 0 for a
null one. Both take the locale's read lock around their `_lk` function:
`InterlockedIncrement` of `__unguarded_readlc_active`, and while
`__setlc_active` is set (never: `setlocale` is not linked), the locale lock
(`_lock(0x13)`) instead. Later code reads nothing of their frames.

### Frames and registers

The printf and scanf functions (`output.cpp`, `input.cpp`) keep none of
the originals' frames (`kept.json`) but what their callees read or write
through pointers, which stays at its place in the frame: `_output`'s 512-byte buffer, the
double, the wide character's bytes, the prefix and the count of characters
written, `_input`'s text of a floating-point field, the scan set, the
multibyte character, its wide one and the count of characters read, and the
string functions' FILE. A conversion with no text of its own writes the
last one's again, which before the first is what the frame held there, as
`_input`'s last character is before it reads one; and the engines read the
stream and the format's place from their argument slots where the originals
do, as callees can write there.

The conversions of `cvt.cpp` (`_fltin2` and `atof`) keep none of their
frames (`tools/recomp/data/kept.json`) but the locals their callees fill,
which are where the originals have them. The double `_fltin2` stores passes through the x87
model (`fld`, `fstp`), as in the original. Of the recompiled conversions,
`_fptostr` keeps its counter in an argument slot and `_fassign` a float. Later code reads
nothing of the 12-byte arithmetic's frames (`ld12.cpp`,
`tools/recomp/data/kept.json`). Its functions
write the argument slots the originals use as variables, which their
callers see: `___mtold12` its counter in the slot of its result,
`___ld12mul` the exponent sum and a counter, `_RoundMan` a pointer,
`_ld12cvt` the sign, `__strgtold12` the place to go back to (and the
recompiled `$I10_OUTPUT` its digit count and pointer and a copy of the
number, `__dtold` the sign). They keep the numbers whose addresses they pass on at their
places in the frames.
