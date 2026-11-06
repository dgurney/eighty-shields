# Engine controls

## Hit regions

The engine's `table` is a map of rectangular hit regions. Surface links
and dropdown arrows, and the controls' tooltips, use the same object.
`civ3/include/civ3/ui/regions.h` declares its layout.

An entry is 0x20 bytes: its vtable, its RECT at +4 (left, top, right,
bottom), detail at +0x14, id at +0x18 and owned tooltip string at +0x1c.
The map is 0x60 bytes, with an embedded timer at +0x20, entries at +0x50,
capacity at +0x54, count at +0x58 and hover delay at +0x5c (1000 ms).
The array grows by ten entries. Entries can overlap.

| Address | Function | Behavior |
|---|---|---|
| 0x0060edb0 | `rect_contains` | signed coordinates, left/top inclusive and right/bottom exclusive |
| 0x0060f240 | `region_map_at` | last matching entry's index, with optional id and detail outputs; -1 without a hit |
| 0x0060f2d0 | `region_map_at_rect` | the same query, with an optional copy of the matching RECT |

An unsuccessful query leaves all outputs alone. A successful one writes
the id, then the detail, then the rectangle's four dwords in order. The
overrides worlds cover empty tables, overlaps, earlier entries behind
later misses, all four rectangle boundaries and absent output pointers.

The array owns each tooltip string. Its allocation has a count word before
the first record; the vector deleting destructor uses that count and
destroys records backwards. Growth runs only when append has filled the
capacity. It allocates ten more records, copies the rectangles, ids and
string pointers, then deletes the old array with 0x00cadbec set. That
flag makes record destruction keep the strings, transferring ownership to
the new records. A normal clear frees them.

region_map_reset receives 16 at 0x00504a07, 80 at 0x005fff4b,
and 10 at 0x005fff9b and 0x00610794. The call at 0x00614ade
passes the positive popup choice count read from its owner without a further
cap. popup_show skips the choice control for a zero count, so that caller
supplies positive counts. These constants are samples rather than a capacity bound.
Constructor/reset worlds have complete timers; initialization follows a
constructor or a clear, with no remaining array. Grow worlds have a full
array, including the initial empty capacity of zero.

## List text styles

The list part's three styles hold font pointers, color, shadow color and
shadow offsets. The font setters retain the primary font when its underlying
font is absent, but always replace the other two pointers after accepting a
nonnull primary argument.

The direct text-style setters receive one-pixel shadow offsets and shadow
color -1. Their colors are the fixed theme choices made at their call sites:
the primary color is 0x80000000 or the two outcomes of 0x0059d37e's mask/add,
the selected color also has the two outcomes at 0x0041cf29, and the alternate
color is 0x80000000. No code immediate or non-code pointer stores an address
of these setters, so there is no additional virtual caller.

The default-style setter at 0x0060cb50 has one caller, 0x0054ce8c.
It passes (0x80000000, -1, 0, 1, 0): ESI is reset at 0x0054ce11, EDI at
0x0054cc8c, and EBP is zeroed at 0x0054cc38 and never reassigned. The setter's
address does not escape either. Thus its invalid-index block 0x0060cb5d is
unreachable. The source retains its indexing, including the accepted index
three crossing the three-element arrays, without generating a state no
caller supplies.

The id search leaves the list cursor at the matched row or, on a miss,
back at the first node with index equal to count. The selecting variant
copies that index to selected; it does not substitute -1 for a miss.

## Region and scrollbar input histories

Region entries are constructed only through the vector constructors in
region_map_grow and region_map_reset. The entry constructor and deleting
destructor have no direct callers; the constructor address is passed to
those two iterators. The entries remain owned by their map. Its clear and
grow are the deleting virtual consumers, both passing three: destroy the
array and free its count-prefixed allocation. Scalar and nonfreeing
deleting-destructor flags are not generated.

region_map_at_rect has eight direct callers in the pointer dispatch methods
0x00605890 through 0x00605e40. Each passes three stack-local output addresses.
Those addresses do not escape, so its fixture always supplies all outputs.
The older index-only query does have callers passing null outputs.

Captured pointer messages continue outside their owner window. The pointer
dispatchers translate coordinates to the client and do not clamp them.
Text markup similarly supplies computed pen positions and rectangle
differences without clipping or a minimum-size check. Empty text labels
and rectangles therefore remain valid region dimensions.

Markup region ids are hypertext_count minus one, added only while the
counter is below forty. A LINK increments it; DROPLINK can use the initial
zero and produce id minus one. Detail is zero for those links and zero or
one for dropdown arrow/label regions. The tests use those producer values,
rather than arbitrary identifier words.

The scrollbar button-size tests sample ten and twenty, the normal metric
sizes supplied through scroll_bar_create's min(width,height). These samples
are not an asserted upper bound on that API. Position tests include values
outside zero through127: preferences forwards signed INI volume values
without clamping, leaving the scrollbar setter to clamp them. Empty list
range updates pass zero and count minus one.
