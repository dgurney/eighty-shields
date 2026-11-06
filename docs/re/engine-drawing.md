# Engine drawing

The engine's surfaces, sprites and palettes adapt the `jgl` objects; they
keep the game-facing clipping, text state and palette ownership. The native
implementations use typed views for the fields still shared with recompiled
callers. The graphics and movie backends remain the existing software line
rasterizer and FFmpeg player, behind platform APIs shared with the import
adapters.

## Surfaces

A `Surface` is 0x2b8 bytes (`engine/pcx.h`). Its jgl surface is at +4. The
surface methods copy their rectangle arguments to jgl, returning 7 when the
surface is absent. The rectangle clipping setters instead return 0x18, and
the copying adapters return 0x10 for a missing source. In the simple copying
adapters, the destination absence check precedes the source pointer check;
the rectangle-to-rectangle adapters check the source pointer first.

The outline adapter at 0x005fce10 passes y1 for both vertical rectangle
edges. It ignores the y2 argument. Tiling preserves the phase by subtracting
the signed remainder of the source origin, intersects the requested area
with the old clip, and restores the old clip only after a nonzero-size
pattern was drawn. A zero-size pattern leaves the narrowed clip installed.
Sprite tiling sets jgl's global scale to 1:1 and leaves that scale in place.

`surface_get_pixel` rejects negative and out-of-range coordinates, locks
through the pixel-address helper, unlocks before reading the pixel, and
reads a dword for either a 24- or 32-bit format. The pixel-address helper
itself has no negative coordinate checks. The dotted-line dispatchers pick
the existing 8- and 16-bit paths from jgl's format; their clipped one-pixel
underflow remains as documented in `engine.md`.

The pixel-address helper's only caller is `surface_get_pixel`, at
0x0060038b. That caller checks the surface and both coordinates before
calling; the helper's address is not stored or passed (there is no absolute
reference to 0x00600b30 in the executable). Its null-surface fallbacks
therefore cannot run. Tests use a live surface and coordinates inside its
bounds; the fixture's 8-by-8 geometry is a test choice, not a game bound.

## Sprites

The object formerly named for its location at popup +0x13a8 is `Sprite`:
vtable 0x0066544c, size 0x2c. It owns a jgl sprite at +4, an optional deferred
PCX name at +8, and an optional palette at +0xc. Width and height before
cutting are +0x10/+0x14, cut dimensions +0x18/+0x1c, origins +0x20/+0x24,
and creation flags +0x28. Construction leaves the flags unchanged.

Release does nothing when the global jgl object is absent. Otherwise it
destroys the jgl sprite, releases the deferred name and owned palette, and
zeros dimensions and origins. jgl clears its owner's pointer as part of
destruction. Surface-copy variants transfer the source surface's owned
palette even if capturing the sprite failed. The screen-format creation
variant at 0x005f8be0 updates dimensions on failure, reversing the ordinary
8-bit creation variant's success test, and returns zero in either case.

The draw methods preserve the original order of validation, origin offsets,
and temporary global scaling. The scaled keyed/shaded/filtered variants
restore both origins and the previous global scale. Deferred PCX draws use
the shared temporary surface at 0x00caa848, then release it after copying.

## Palettes and their list

A `Palette` is 0x58 bytes. Construction zeros the jgl palette and five
16-byte effect records, except each effect index becomes -1; assignment is
empty. `set_quads` converts BITMAPINFO's BGR quads to RGB triples, with
unchanged first index and count, before forwarding to jgl.

The palette list at 0x00caade8 occupies 0x28 bytes including its virtual
base. Its visible list fields occupy 0x20 bytes, with the virtual base at
+0x20 and its arena at +0x24. Nodes are 0x1c bytes and items 0x10 bytes.
Constructors consume `object_arena` only when constructing the complete
object. The list's virtual-base destructors receive the base pointer and
adjust it back by 0x20; their clearing loop uses the circular node links.

The derived list destructor clears head/count at 0x005fc2b9, then enters
the base destructor. If head was already null it remains null. The base's
second clear loop at 0x005fc2eb therefore cannot run; its item/node
destructors release those objects and do not insert anything into the list.

## Fonts

A `DrawingFont` is 0x20 bytes. Construction sets only its vtable and null
jgl font. Release resets the extra-height override to -1 and line height, baseline
height, ascent and descent to zero, leaving internal leading at +0x14
unchanged. jgl writes metrics relative to the pointer to the engine
object's +4 field: +0xc is tmHeight plus external leading, +0x10 is
ascent minus internal leading, +0x14 is internal leading, +0x18 is
ascent, and +0x1c is descent. jgl destroys its object and
clears the owner pointer. Width measurements clamp a requested length to
the string length only when the request is greater; negative lengths pass
to jgl unchanged.

The font table at 0x0062bb90 owns eight style rows of font objects. Its
count is `(maximum-minimum)/step+1`. Creation leaves already constructed
fonts in the table on an individual font's failure. The getter preserves
two off-by-one clamps: the size index is allowed to equal the row count,
and a style greater than 255 becomes 256. Its callers normally use the
eight styles created by the table.

The table creator has one direct caller, 0x0054d3e0, and its address does
not escape. That caller passes `LSANS.TTF`, `Lucida Sans`, minimum 6,
maximum 42 and step 1: 37 sizes in each of eight rows, or 296 fonts. Its
zero-step and null-file branches therefore cannot run. Differential worlds
allocate the complete table and enough heap for its 9,476-byte array;
font destruction also covers a partially created prefix after a font
resource failure.

## Line contexts

The line constructor uses NT's top-down DIB convention: the platform's
`GetVersionExA` reports Windows NT (`hle/src/k32_process.cpp`). The init
adapter's NT projection is `glOrtho(0,width,0,height,-1,1)`. The twelve
argument dwords are observed by its differential callback. Real replay
screens and masked saves also match the original with this projection.

`platform::graphics::choose_pixel_format` accepts the game's 16-bit,
top-down DIB and returns 1; `set_pixel_format` and binding a newly created
context return 1 (`hle/src/opengl32.cpp`). Their error returns at
0x0062b271, 0x0062b290 and 0x0062b2d4 cannot occur on this backend.
A resized surface can retain its engine pixel-format flag while jgl
replaces its DC, so context creation can still fail; the fixture exercises
that path. jgl's GetDC (0x10001b20) returns its existing DC and increments
its use count, without replacing the engine surface pointer. The later
null-pointer fallbacks at 0x0062b319 and 0x0062b332 therefore cannot follow
a successful GetDC. The Win9x projection blocks are unreachable because
the constructor's NT flag has no subsequent writer.

## Small helpers

The numeric reader treats an initial `0` as a prefix introducer, skipping
it even when the next character is not a recognized prefix. `0B` selects
binary, `0X` hexadecimal and `0D` decimal; case does not matter. Thus
`0-42` reads as -42. Binary and hexadecimal stop on the first character
outside their digit set, without consuming whitespace or a sign.

The dword swap at 0x0062c690 has one caller, 0x0060d2c0. It passes its two
distinct adjacent stack arguments, so the original XOR swap's behavior
on overlapping words is unreachable. The native helper uses a temporary.
The backward character finder excludes the first pointer itself. The
integer square root returns its argument unchanged for signed values
less than or equal to one, including negative values. The 16-bit fill
writes one word for an odd negative count, then stops because its signed
pair count is nonpositive.

The font default setter at 0x0062c7b0 writes 0x00cc3fd0, a different
global from the drawing default font at 0x00cc3f20. Its only caller,
0x0054d3e0, passes a font from the table. There is no reader of the former
global in the executable.

## Inline text and unset reads

The boundary scanners keep a caller-owned remaining-byte count. Their cdecl
argument slots themselves are dead: every caller discards them, as
`overrides.check_dead_args` verifies. Drawing, measuring and wrapping retain
separate style/dropdown states on each surface. A doubled delimiter draws
one literal character. Link targets end at `>`; dropdown labels end at `~`.
Measuring reserves 25 pixels for a supplied dropdown arrow or 30 for the default
arrow; its final-state path always reserves 30. Wrapping reserves none of that
arrow width. These differences are the original's.

`process_text_snippet` (0x0061bca0) copies the selected dropdown label into its
output verbatim and appends `~`; no reader rejects `=` in a file-provided label.
The drawing parser's shared tag/dropdown handling can consequently repeat the
nine-byte command skip at a delimiter inside the label. For example,
`$DROPLINK1choice=target>~` has 25 bytes before its NUL. The `=` is byte 16;
measurement (0x005fe745) and wrapping (0x005fe3fa) advance nine more bytes,
then one, so their search for `>` starts at byte 26, past that NUL. Both the
search and the subsequent font measurement/wrapping can read unset memory
and decide a width, line split or remaining width from it.

The rewrite ends processing when a token advances beyond the original text's
terminator, clears the pending dropdown state, and uses only the measured
prefix. This is the required departure for an original unset read that decides
an output. The differential allowance requires the exact example bytes,
including their NUL, and the original's repeated-skip/tag-target path. It permits
only the returned width/split, wrapping's remaining/cumulative width and dropdown state,
and the measurement-call log. The fill check uses those same predicates and
outputs; other outputs remain strict. A longer string with the same prefix
keeps initialized text at byte 26and is compared exactly.

Drawing the same text ends there too (`docs/re/engine-text.md`, "Drawing a
run").

A concrete owned-buffer path is the paragraph list: its filler
`text_list_fill_item` (0x005f8c70) allocates exactly `strlen(text)+1` bytes
(with `malloc`, or the list's arena), then copies exactly that length including
the NUL. It does not initialize anything beyond that allocation. The paragraph
renderer (0x005fd420) passes the copied item text into the incremental drawing
flow, whose measurement/wrapping paths use these same token parsers. For the
example, that owned text is 26 bytes; the repeated skip reads byte 26 and later,
which the text allocation has never set. Heap/arena padding or a later allocation
cannot supply a character belonging to the label. The fixture likewise writes
exactly those 26 bytes and lets both fill runs vary the following bytes.

## FLC cache flags

Every direct game call to `flc_player_attach` passes 0, including the setup
inside `flc_open`, which forwards `flags&2`. Open has four direct call sites:
0x004c8277, 0x004c82b0 and 0x005895a9 pass0; 0x00404786 reads `load_flags`
from a newly allocated FLC still private in EBP. Its constructor 0x00600cd0
calls only player construction 0x005f7b30 and sprite construction 0x005f7e50,
then clears `load_flags` at +0x50. None calls a callback or publishes the
pointer before open. Neither open's nor attach's address occurs as an aligned
data pointer, so neither has a vtable/callback route around those callers.
The apparently variable EBP argument at 0x004c8282 is 0, cleared at 0x004c8241.

Consequently attach's cache-allocation/first-frame loop is dormant, and the
player release's cache-deletion arm has no cache to delete. The new engine
worlds use flags 0. The older dedicated FLC worlds' unsupported flags 2/4 are
tracked in [issue 302](https://github.com/dgurney/civ3-slop/issues/302); copying
non-Civ3 creator files remains reachable with flags 0 and stays tested.

## Deferred scaled sprites

`defer_file` calls Sprite release before assigning its owned PCX name. The
backend's sprite destruction clears the Sprite's owner pointer at +4; the
resulting deferred sprite therefore has a path and no jgl sprite. Capture
(0x0062ee8f, and the scaled capture) and both create methods likewise release
before replacing the jgl sprite. Copy requires a live source and cannot
introduce a deferred path into a live sprite. The scaled draw method tests
both live jgl pointers before considering the deferred path, so its file-load
arm 0x005f8169..0x005f81b1 cannot be entered by these lifetimes. Unscaled draw
checks the path first and keeps its working deferred-file path.

## Engine statics

The deferred sprites' scratch surface (0x00caa848) is a static object: its
static constructor (0x005f7e00) constructs it and registers an exit callback
(0x005f7e30) that destroys it once, by bit 0 of 0x00caa840. The screen's
pixel format (0x0062f2d0) is the address of `screen_bits` (0x00ccc9f4),
which `sprite_create_screen` passes to jgl; no instruction writes it, so
`screen_depth` (0x0062f2e0), its bits or 8 where it has none, is 8 unless
jgl writes it through that pointer. The arena's deleting destructor
(0x005f7880) destroys it and frees it for flag 1. These, and the engine's
other statics and leftovers (`docs/re/engine-legacy.md`), are in
`civ3/engine/engine_statics.cpp`.

## Wrapped text and the paragraph cursor

`civ3/engine/text_flow.cpp` hand-writes the wrapped and rectangle drawers
(0x005ff1a0 to 0x005ff9e0), the paragraph cursor's measure and flow
(0x005ffab0 to 0x005ffdf0) and the paragraph renderer (0x005fd420).

The wrapped drawers take a line at a time from `surface_wrap_text`, which
lowers a width-left dword they pass by address: a local of the frame, or
the first argument's slot reused, as each original has it. Left alignment
records each line's start and their count where given and stores the last
draw's result in `last_text_x` (0x00cab27c); left and right alignment
take the surface's indent once, after the first line (left moves x by it
too); centred lines take none. `draw_text_in_rect` centres the first
`count` bytes by the whole text's width.

The cursor (0x00cab2b4: x, y, width, used) measures or draws paragraphs a
piece at a time; `used`, the wrap's cumulative width, is the same cell as
`text_wrap_state`. The flow builds a line in 0x00caae78, adding a space
before each piece after the first. A piece is wrapped only while `used` is
below the width; otherwise the line so far is drawn as it is. A width at or
below the indent left after the first line therefore never lets a piece
through: the original loops for ever, so no game passes one.

The paragraph renderer walks a name list from its first node (its only
caller, the popup's drawing at 0x0061406b, passes flags 0), each item's
name a paragraph and its `unknown_8` a kind: 0 goes on the current flow,
others end it and start another, kind 3 a line lower, kind 2 after its own
text centred (`surface_draw_text_fit`), the others with their text. It
stops once the y passes the jgl surface's height, and calls the surface's
paragraph hook with each node's id and kind.

## The size of an image

`pcx_image_size(path, width, height)` (0x006003f0) maps the file by name,
with the language's extension where the name has no dot but in its first
byte (`.pcf` for German, language 1; `.pcg` for French, 2; else `.pcx`;
the surface reader appends `.pcx` alone), skips the optional prefix, and
gives the header's `xmax - xmin + 1` and `ymax - ymin + 1` for a ZSoft RLE
header, without looking at its version or planes. It returns 3 without a
path or an output and for another header, 6 where the file does not open.
The original's `GetFileSize`, whose result it drops, is left out.

## Frames

`surface_draw_sprite_frame(rect, frame)` (0x00600640) draws a frame of
ten parts around a rectangle: the four corners' sprites at its corners, the
four edges' tiled along its sides between them, and a pattern surface tiled
over what is left inside. Each corner and edge is also covered from the
pattern, masked by its mask argument, where the frame has one. Any part may
be missing; an edge then runs to the rectangle's corner.

## Drop-down spots

`surface_add_dropdown_spot` (0x005fffb0) counts every drop-down the text
drawing adds since the surface's spots were reset; past the 20th it shows
"Maximum drop down spots exceeded!" instead of adding its hit region, and
returns the box's result.

## Capturing sprites

`sprite_capture8` (0x0062ee60) and its ranged form (0x0062e950, which
`sprite_from_surface_scaled` calls with index 254 for 239 to 255) take an
8-bit surface's rectangle into a new jgl sprite: they take the surface's
pixels (its slot 0x10), release the sprite, check the rectangle against the
surface's size, make the jgl sprite with the transparent index, then trim
the rows at the top and bottom and the columns at the left and right that
are transparent throughout (0xff, or the range), where the trim flag asks.
The sprite keeps the rectangle's size at +0x18/+0x1c and the trimmed one
at +0x10/+0x14, with its origin in the rectangle at +0x20/+0x24. The
trimmed pixels are copied to a block (the range's turned into the index)
that the sprite's load takes. The surface's pixels are given back once
after each pass and once more at the end, but not on the size checks'
early returns; a failed load leaves the block allocated. These are the
original's.

## The shade tables

`shade_tables_make(out, path)` (0x0062c090, `civ3/engine/shade_tables.cpp`)
makes the explosions' colour tables where `*out` (0x009c7344, which both
callers, 0x0054b9a0 and 0x0054b9f0, free and clear first) has none. It reads
the PCX at `path` (the search path's `Art\ExplosionPalette.pcx`) with a
palette and a surface of its frame, copies the palette's 256 RGB entries
(the jgl palette's slot 0x10) and keeps the first 16 that are not the PCX's
transparent blue (0, 0, 255), with their indices. Then `operator new` gives
15 + n tables of 32768 16-bit colours (0x10000 bytes each), indexed by a
colour in the screen's format (jgl's slot 0xb4: 1 for RGB565, else 555), for
every colour whose components are multiples of 8: table k - 1 holds the
colour scaled by k * 128 / 256 (k = 1 to 15), and table 15 + m the blend of
colour m, weighted by its palette index, toward each colour weighted by 256
less it, each component the sum's high byte. The format is asked twice for
each entry, the index's and the value's, as the original packs each.
Without a jgl palette, where the PCX could not be read (an install without
the file), the original reads its RGB buffer unset; the rewrite takes no
colours then, so 15 tables (AGENTS.md, unset reads).

Its tests (`engine_leftovers.py`'s shade worlds) take the heap in the BIG
region, as the tables do not fit the data region, and raise Unicorn's limit
(`gen_overrides.LIMITS`).
