# The C runtime's character, conversion and sorting functions

Civ3Conquests.exe links MSVC 6's multithreaded C runtime statically. This
covers the functions hand-written in `civ3/crt/ctype.cpp`, `convert.cpp`,
`qsort.cpp` and `string.cpp` (issue #44), and what they share: the locale
and the ctype table; and the float-to-integer conversion `_ftol`
(`civ3/crt/fp.cpp`, issue #30). Everything is read from the code of both releases; the
two have the same code for all of them (`recomp.match`), at other addresses.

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
holds their addresses, and `setlocale` and `_setmbcp` are not linked. The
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
the hand-written functions write the same values:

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
`fistp` and pop. It keeps the original's frame: below the return address,
the saved ebp, the control word on entry (`ebp-2`), the one it loads
(`ebp-4`) and the result (`ebp-0Ch`). ecx is left alone; ax held the control
word, but eax is the result's low dword at the end.
