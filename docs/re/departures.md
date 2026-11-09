# Departures from the original

Where the rewrite deliberately differs from `Civ3Conquests.exe`. Each case is an
original read of memory that nothing set, whose leftover value decides an output
(AGENTS.md, "Unset reads that decide something aren't reproduced"). The rewrite takes
the sensible reading instead. Each has an entry in `KNOWN`,
`tools/tester/crates/gen/src/known/table.rs`, that allows the difference only in the states that reach
the unset read, and only in the outputs it decides.

Add a case here when you make a new departure. Anything that differs from the
original and isn't listed here is a bug.

## The captive's victory location (#291)

`unit_ai_captive_home`, 0x0044f400, Reverse Capture the Flag. The first pass searches
a path (`trade_net_set_unit_path`, the call at 0x0044f5b5) only to the victory
locations on the unit's landmass that it may enter and isn't standing on. When it finds
none, the second pass (its body at 0x0044f637) goes over every place the unit may
enter and compares the path length the last search left (0x0044f715). When no search
ran in the call, that length is whatever earlier code left at that depth of the stack.
The original takes the first place whose leftover is under 9999 (signed). The rewrite
takes none, and skips the second pass's queries, which change nothing.

The result decides the move that follows:

- `take_captive_home` (0x0044f760) returns 0 instead of going home, so the attackers,
  the defenders and the armies that take it with a captive go on with the rest of
  their move.
- A naval transport asks with itself as the unit. It is always at sea, so it never
  searches, and it heads for its owner's capital instead.

Real games reach this: `4 MP Middle Ages.biq`, and the golden master's aiflag session
(`saves/middle_ages_flags.SAV`, #292).

The entries of `unit_ai_captive_home`, of `unit_ai_take_captive_home` with the attackers,
the defenders and the armies that take it, and of `unit_ai_naval_transport`: 0x0044f637
ran, 0x0044f5b5 did not.

## The naval transport's port search

`unit_ai_naval_transport`, 0x0045a170. When a captive is in a city, the transport's
first search weighs a port by a quarter if a captive is on the tile its last scan of
the map ended on (the in-bounds check at 0x0045b809). If none of its three scans ran
(their stores at 0x0045a759, 0x0045aa43 and 0x0045b06d), that tile's x and y are
unset. The rewrite takes no tile, which decides the port and the transport's move.

The entry of `unit_ai_naval_transport`: 0x0045b809 ran, none of the three stores did.

## The map's first region choice

`map_make_regions`. When the map's first region choice has a neighbour off the map,
the original reads that neighbour's region from words of its frame that no choice has
written yet. They hold what the regions' shuffle left there (its last
`random_int(1)`: `_ftol`'s upper half and control words). The skip that reads them
is the jump to 0x005ee99d. The original takes that leftover as a region, which
decides the tile's region and the landmasses' region counts. The rewrite sets the
four words to no region (0xffff) before the map's first look, so a neighbour off the
map counts as none. Later choices read what the earlier ones left, as the
original's do.

## Drop-down labels that run past the text

`surface_text_width_n` (measuring, 0x005fe745), `surface_wrap_text` (wrapping,
0x005fe3fa) and the run drawing. `process_text_snippet` (0x0061bca0) copies a
drop-down label into its output verbatim, and nothing that reads the label rejects
`=`. At an `=` inside a label, the parser repeats the nine-byte command skip and can
go past the terminator. In `$DROPLINK1choice=target>~`, the `=` is byte 16 of 25,
and the search for `>` starts at byte 26. The original then measures, wraps and draws
from unset bytes. The rewrite ends processing at the terminator, clears the pending
drop-down state and the tag, and uses only the prefix it measured or drew.

## The gender of a numeric selector

`process_text_snippet`. A numeric `#` selector reads the gender local at 0x0061c025
and 0x0061c0ec without writing it. The only store to it is 0x0061c061, made by the
M/F/N selectors and the string-parameter digit selectors. So a first `$<#0:a:b:c>`
(and the five-colon form) picks its text by the stack's old contents. The rewrite
starts gender at masculine (0). One-colon selectors depend only on plural and don't
differ.

## The edit field's selection, scrolled out of view

`edit_field_paint`. For a selection on one line of a multi-line field, the original
reads the caret line's top from a local (0x00624307, read at 0x00624353 and in the
tints from 0x00624691). It sets that local only where the caret's line is shown,
and the mouse wheel (0x006259e0) can scroll the caret's line out of view. The
rewrite takes the top where the caret's line would be drawn: its index from the
first line shown, times the line height, less half the descent. The tint's
rectangle is then off the surface, where jgl clips it.

## The shade tables without a palette

When the PCX that gives the shade tables their palette can't be read (an install
without the file), the original reads its RGB buffer unset. The rewrite takes no
colours, so it makes 15 tables.

## The windows without jgl

jgl is absent only before the engine's start and after `engine_shutdown` releases it
(0x006204e7). In those states:

- The refresh, and `window_blit` (0x00602650) of a form without a jgl surface, pass
  the clips a rectangle they never set. The rewrite passes an empty one. Only the
  clips of windows being destroyed get the result, and nothing reads it afterwards.
- `window_from_pointer` (0x00604500) subtracts a host-window corner it never set.
  The rewrite subtracts none.
- `window_cursor_update` (0x00606b70) reads a point it never set. The rewrite takes
  (0, 0).

No input is routed in those states.

## The military advisor's cursor

The screen's mouse move (`0x0056fbc0`) asks its region map for what the pointer is on, and `region_map_at` (`0x0060f240`) writes the region only when it finds one. Further down, the original tests that local whether or not the map found one: while it holds 6 or 7, the leaders' panel's cursor stays, as the function's frame's old contents say. So the pointer leaving the leaders' panel for a place of no region may or may not restore the normal cursor, by what earlier code left on the stack. The rewrite takes "no region" there, which restores it. The path: the cursor flag (`0x28d34`) set by an earlier move over those areas (`0x0056fc52`), then a move to no region (`0x0056fc04` taken). The difference is only whether `window_set_cursor` is called and the flag cleared: the cursor's shape, which nothing in the game's rules or saves reads. The known difference covers exactly those states (`military_advisor_mouse_move` in `KNOWN`).
## The advisors' sorts past their bounds

`domestic_advisor_sort` (0x005219e0) and `culture_advisor_sort` (0x004fc0a0) pick each
next row by a column, starting from a bound (9999 and 99999999, by the direction) that a
city's value must reach, and mark the row they picked taken. The game doesn't bound the
values under those: a city's upkeep adds up to 256 improvements' maintenance of at most
100 each, and its culture saturates only at the int32's top. Where no city passes, no
pass picks one, and the first pass's mark goes to the row in a local nothing set
(0x00522017, 0x004fc43f). The rewrite marks the first row. Every row ends empty either
way, as the final copy writes them all, so only a leftover past the list differs: the
original's stray word (domestic) or dword (cultural) -1 in the screen's memory.
