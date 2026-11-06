# Engine text parameters and snippets

The engine's script parameter setters are `0x0061c570` (20 integers),
`0x0061c5a0` (ten strings with gender and plural), `0x0061c620` (ten
links), and `0x0061c690` (ten list controls). `0x0061bb80` snapshots the
parameter arrays and `0x0061bc10` restores them. The saved integer array
overlaps the start of the saved link array: saving links overwrites saved
integer slots ten through nineteen, and restore reads those bytes back as
integers. Copy order and the overlap are preserved. The linked-list control
array is not part of that snapshot. Negative string gender/plural arguments
select the defaults, rather than being stored as negative values.

`process_text_snippet` (`0x0061bca0`) expands the engine's `$` tokens. Plain
string references find their first decimal digit; `$$` escapes a dollar.
`$NUMBER`, `$NUM`, and `$HEX` all produce decimal output: the original passes
radix ten even for `$HEX`. `$NUM` also accepts letters A through J for
integer slots ten through nineteen. The long numeric forms subtract ASCII
zero from a single character, so their upper slots are punctuation and
letters through C. The function advances its first stack argument while
parsing; recompiled callers can still observe that write.

`$LINKn` emits `$LINK<name=id>`. A literal `$LINK<...>` is retained and the
scan resumes after its dollar. The two dropdown forms retain their token,
append the selected row's text, and append a tilde. The tilde overwrites the
low byte of the prefix-length local that is then used as a string, so a
prefix of 256 or more characters can add the upper length bytes after the
tilde. The rewrite preserves that behavior.

`$<selector:alternatives>` chooses according to gender and/or plural.
Selectors M/F/N set gender directly, digit selectors fetch the string's
gender and plural fields, and # followed by a digit selects singular only
when that integer equals one. One colon selects plural, two select gender,
three select masculine/nonmasculine crossed with plural, and five select
all three genders crossed with plural. With no inline colons, the first
digit selects a string parameter containing the alternatives. French
language mode elides de/le/la before vowels, h, and y, preserving the
original scan order and capitalization.

## Unset gender in numeric selectors

A numeric # selector reads the gender local at `0x0061c025` and
`0x0061c0ec` without writing it. The local is at entry ESP minus `0x148`.
The only store to it is `0x0061c061`, reached by both literal M/F/N selectors
and string-parameter digit selectors. No earlier callee receives this
local's address. Consequently, a first `$<#0:a:b:c>` has no game-defined
gender and its selected text depends on the old stack contents. The same
applies to three- and five-colon forms. One-colon numeric selectors depend
only on plural and have no output departure.

The rewrite starts gender at masculine/zero and retains subsequent explicit
gender choices. Differential tests plant all three stale genders and allow
a difference only after `0x0061c025` plus the respective gender-dependent
selection block (`0x0061c105`, `0x0061c10e`, or `0x0061c127`), without any
execution of `0x0061c061`. The affected generated cases have one-character
alternatives, so the allowance covers only their first output byte. The
existing stack audit identifies this unset read in `stack-sites.md`.

`text_first_digit` (`0x0062c700`) is shared with other text consumers and
returns the first ASCII decimal digit or null. `append_newline`
(`0x00601e00`) appends LF even when the existing text already ends in LF.

## Integer setter slot bound

The integer setter's bad-slot return block `0x0061c58b` cannot be reached by
its callers. Every direct call passes a literal slot below twenty or a
register with a constant reaching definition. The register cases are:
`0x00422e83` (EBX zeroed at `0x00422bc1`), `0x0046db00` (EBX zeroed at
`0x0046cf8e`), `0x004dea96` (EDI zeroed at `0x004dea33`), `0x004e9f4e`
(EBP zeroed at `0x004e990b`), `0x005241f3` (EBP set to one at `0x00524131`),
`0x0054d4a1` (EBX zeroed at `0x0054d3e9`), `0x005964da` (EBX zeroed at
`0x005964b3`), `0x005969cb` (EBX zeroed at `0x005969c2`), and `0x005df342`
(EDI set to one at `0x005df2bf`). A reverse walk of each caller's control
flow finds no other reaching write to that register. In particular the
variable EBP assignment at `0x00524163` belongs to the opposite branch
from the three text-parameter writes.


The link setter's direct callers use only slots zero and one. Its sole
register-index call (`0x00562cc0`) has only zeroing definitions of EDI
at `0x00562a49` and `0x00562c86`. The list setter has two callers, both
passing slot zero (`0x004b8905` and `0x00562a4c`). Their argument fixtures
therefore use those slots, rather than the arrays' unused capacity.

The integer values have no narrower general bound. Worker completion at
`0x00461af3..0x00461afc` passes the scenario's forest-shield rule directly;
`biq_rules_read` reads that signed 32-bit RULE field without a clamp. The
reset routine's clamp only initializes its default before the file read.
Slot fourteen is explicitly passed at `0x00491f53..0x00491f55`.

Link and list IDs come from `civilopedia_link` (`0x004cbba0`). Its maps start
at -1 and construction replaces present entries with their sorted row
index, so zero is a valid ID. The fixtures use -1 and small existing row
indices, rather than arbitrary integer bit patterns.

All 915 direct calls to the string setter pass -1 for both grammar
arguments. A backwards stack walk resolves literal pushes and the sixteen
calls that reuse a constant register. Five calls retain the -1 pushes
across civilization name queries: `0x0042ac26/0x0042ac5c` use vtable slot
0x0c (`0x0059c680`), `0x0042b161` uses 0x14 (`0x0059c6c0`), and
`0x0054df49/0x0054df94` use 0x08/0x18 (`0x00403630/0x0059c6e0`). Those
getters take no stack arguments. The call at `0x00564153` retains the
pushes at `0x00564140/0x00564142` across `government_leader_title`, which
pops only its own two arguments. No executable immediate or raw data word
takes the string setter's address, so there are no additional indirect
callers. The fixture therefore always inherits the defaults.

Those defaults can still select all three genders. Civilization noun and
adjective getters write RACE.gender (+0x914) and plural (+0x958); leader
name getters write RACE.leader_gender (+0x910) and singular. Custom player
leader getters at `0x0055a290/0x0055a2ea` instead use Player +0x11ac. These
file-backed fields, and their Save/Restore copies, supply the per-string
grammar used by snippet selectors.

The tester's higher numeric slots come from a concrete snapshot history,
rather than arbitrary integers: the 31-character name of a BIQ building
(`BuildingLayout::name[32]`, passed to the link setter by `0x004dd420`)
is saved and restored. Its bytes twenty through thirty-nine supply active
integer slots fifteen through nineteen; setters may then replace slots zero
through fourteen. In this history eighteen and nineteen are zero, while
fifteen through seventeen retain the text bytes. File tokens `$NUMJ` and
`$NUMBERC` still read the highest slot.

An address/reference audit of both the executable's instructions and its
raw data words finds no escaped pointer into the integer, link, gender or
plural arrays. Their only pointer-based writers are Save and Restore's
fixed-size copies; their indexed writers are the setters. The string buffer
starts immediately after the gender array and its setters write forwards.
String-setter callers include all ten slots (slot nine at `0x00513457`), so
the higher string genders and plurals can be set normally. The link setter
only has callers for slots zero and one; the remaining link entries retain
the loader's zeros, including across Save and Restore.

## Static text sprites

The three sprites at `0x00cc36ac` have CRT startup initializer/constructor/
atexit-register thunks at `0x0061c6c0`, `0x0061c720`, and `0x0061c780`.
They construct indices zero, two, and one, respectively. Each initializer
runs once in the CRT's process startup and registers its matching exit
callback once. The guard byte at `0x00cc36a8` starts zero; only these exit
callbacks set its bits one, two, and four. Atexit invokes them in reverse
registration order, so their prior guard values are six, four, and zero.
Their own bit is always clear on entry; there is no second destructor call
or reinitialization of these process-static objects.

## Fields, key indexes and the string pool

The field reader (`0x0060eb70`) copies the line from the reader's `next`
up to a comma or the line's end into the field buffer, moves `next` past
the comma (not past the line's end) and trims the copy with
`string_trim`, whose trimming of an empty field reads the byte before the
buffer: a heap block's header, never a space. The number and bit readers
pass the field to `parse_engine_number` and `parse_binary`. The pooled
readers copy the line or field into `text_buffer`, the string pool, with
`string_pool_add`, which copies the terminator too and does not test the
arena's result: the label file's load (`labels_load`, 0x005506a0) resets the
pool to 0xc320 bytes with "-Nil-" first, then reads 0x362 lines whatever the
file holds; a read at the file's end would copy from a null line. The text
test reads its pooled lines only as far as its file has them.

`text_reader_init` frees the old buffers (closing the file), then allocates
the line and the field buffers: 0, or 4 when either allocation fails (the
line's is kept then). The global reader's static constructor gives it
buffers of 0x200 bytes; its exit destructor puts its vtable back and frees
them.

The key indexes (`text_indexes`, four of 0x124 bytes) are made and
destroyed only by their static constructor and atexit destructor, through
the vector iterators; their counts start at zero and nothing else writes
them (engine.md, "The search path"). `text_index_find` therefore never
calls the lookup in a game. The lookup (`0x0060ec90`) is kept as the
original has it, a do-while over the keys that its caller only enters with
keys, comparing the file's name (".txt" added to a name without a dot) and
the key without its `#` without case; the text test's states with filled
indexes still reach it.

`text_buffer_check_ptr` returns a pointer inside the pool's buffer, past its
start, unchanged, the buffer's start for any address up to it (null among
them: a label the file did not give) and 0 past its end. Its 199 callers
pass labels and other computed pointers, which the code does not bound.

`script_keyword` (`0x0060f6f0`) matches the popup script's 24 keywords
(`script_keywords`: xs, ys, "x ", "y ", "col ", caption, ...) in order
against the start of the line, without case and by the keyword's length,
moves the line past the first match and trims the rest. Its two callers
pass the address of a local; the null test is never taken.

The preferences' two static initializers copy two words of the
uninitialised data (zero) into `prefs_value` and the word after it.

The engine's three check box sprites (`check_box_images` points to them
until the front end points it to its own, `0x00b3e858`), at `0x00cc3734` with their guard byte at
`0x00cc3730`, have the same thunks at `0x0061dd10`, `0x0061dd70` and `0x0061ddd0` (indices
zero, one and two, bits one, two and four, from the CRT initializer table's
entries at `0x0068039c`, `0x006803a0` and `0x006803a4`). The engine's
start-up cuts them from jackal.pcx too (`0x0061f230`) and its shutdown
releases them (`0x0061f330`). Their exit callbacks run third, second and
first, so their prior guard values are also six, four and zero.

## Drawing a run

`surface_render_text_run` (0x005fe8d0, `civ3/engine/text_run.cpp`) draws
`count` bytes of text from (x, y), the top of the line, and returns the x after
it. Without markup it is the plain run (0x005fdaa0, `surface_draw_plain_text`);
with markup it reads the marks that measuring reads ("Inline text and unset
reads", `docs/re/engine-drawing.md`), each plain piece between them drawn by the
plain run, and keeps what they mark:

- `$LINK<` counts a link (0x0b0); past 0x28 a message box says "Maximum
  hypertext links exceeded!". Its target, after `=` up to `>`, is kept while
  the count is below 0x28: as a number where it starts with a digit (`atoi`,
  as `$LINKn` writes ids), else as a name copied into the heap, at the count
  less one. A `=` read inside a `$DROPLINK` before any link was counted
  therefore writes the dword before the targets (the link spots' last) and
  the last target. While the count is below 0x28 the link's text is added to
  the link spots (0x0060f150) at the count less one.
- A drop-down's label (after `$DROPDOWNn` or `$DROPLINKn`, up to `~`) is not
  drawn. Each mark inside it skips nine bytes and reads the drop-down's index
  again. At its `~`, where the text's lists (0x00cc3658) hold a picker at the
  index and the surface stands for another (slot 4, a form's surface), the
  picker is made there (0x00620c80: x, y, its choice's width plus 30 but at
  least 200, 0x138, the form, 7), given the style's font and reset, and the
  pen moves past its field. A piece of some width drawn while the surface is
  in a drop-down is added to the drop-down spots; at the drop-down's end it
  then ends, and without a picker the surface's arrow sprite is drawn after
  the piece and added too. Before the run's last piece the `~` draws no
  piece, so there the arrow is never drawn (`coverage.EXCEPTIONS`). A
  drop-down whose `~` gave a piece of no width stays at its end for the
  next run.

The plain run calls the surface's text hook (0x00c, cdecl text, x, y, count)
first and returns what it gives other than 0. With a count and a jgl surface it
copies the text into the heap, selects the style's font (the first style's
where the style has none; style 0 without markup), moves y down to the
baseline (the first font's, or the highest of the first three styles' with
markup), draws the shadow once at its offset, the whole text, then the text in
pieces split at tabs, each tab moving the pen to the next multiple of 30 pixels
(from a negative pen, past it: C's remainder). A style whose text colour is -1
takes the first style's colours. It returns x plus the width of the whole text,
tabs included.

Colours: bit 31 is an RGB colour of 16 bits, converted by jgl's format
(`jgl+0xb4`, asked again for each component) to bytes for slot 0xb4;
otherwise a palette index for slot 0xb0. A shadow of -1 is none, and so is 0xff
where the jgl surface has 16 bits. The original decides through the palette at
0x00caae74: on a 16-bit surface it takes that global's palette's jgl palette
and looks the index up in it (slot 0x20), with fallbacks where the global is
null; on others none. WinMain sets the global to the static palette 0x00b42938
once the screen's mode is set (0x0056c457, its only store, on every path that
continues), before any text is drawn. That palette's address appears only in
its static constructor (0x0056bf30, `palette_construct`, which clears its jgl
palette), its destructor's registration and that store, and the global's only
reader is the plain run, which passes the palette on to nothing. So the jgl
palette is always null and indices are always set as indices; the rewrite
reads neither global. Without a palette the original reads address 0 where the
surface's kind (0x020) has bit 2; `surface_init`'s callers give kinds of 0 and
8 only (the window's `flags >> 28 & 8`), and nothing else writes it, so no
surface has it.

The pieces go through a local of 0x104 bytes (at entry esp - 0x104), which
reaches up to the return address: a piece longer than 0x104 bytes writes over
the return address and then the text pointer it is copying from, and the game
would crash. The
rewrite makes room for any piece (no game state reaches the difference), and the
draw tests' texts are at most 0x100 bytes (`text-or-null`). `font_text_width_n`
takes the length of the piece buffer, which is not terminated: it reads the
stack past the piece, but the piece has no NUL, so the count it measures is the
piece's.

Where the original reads past the text's end, the rewrite ends the run there,
as measuring and wrapping do: after the nine-byte skip of a mark inside a
drop-down label passes the terminator (`$DROPLINK1choice=target>~`, whose `=`
is byte 16 of 25), or when a count that a skip left negative makes the scan run
on past the terminator without a mark. The original then reads unset bytes for
the drop-down's index, for the link target's `>`, and in its scan; what it
draws, adds to the spots and leaves in the surface's state depends on them. The
rewrite adds the spots of the piece it drew, clears the drop-down state and the
tag, and returns the pen. The renderer's own tests leave that text out
(`drawing-run-text`): their fill runs past it into faults.
