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
passes the popup choice count read from its owner without a further
check, so these constants are samples rather than a capacity bound.
Constructor/reset worlds have complete timers; initialization follows a
constructor or a clear, with no remaining array. Grow worlds have a full
array, including the initial empty capacity of zero.
