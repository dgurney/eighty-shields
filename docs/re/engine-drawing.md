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
