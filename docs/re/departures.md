# Departures from the original

Where the rewrite deliberately differs from `Civ3Conquests.exe`. Each case is an
original read of memory that nothing set, whose leftover value decides an output
(AGENTS.md, "Unset reads that decide something aren't reproduced"). Anything that
differs from the original and isn't listed here is a bug.

| Case | When it happens | The rewrite takes | What differs |
| --- | --- | --- | --- |
| [The captive's victory location](#the-captives-victory-location-291) | Reverse Capture the Flag, no path search ran in the call | No place | The unit's move |
| [The naval transport's port search](#the-naval-transports-port-search) | A captive in a city, none of the transport's map scans ran | No tile | The port and the transport's move |
| [The map's first region choice](#the-maps-first-region-choice) | The first choice has a neighbour off the map | No region | Tile regions, landmasses' region counts |
| [Drop-down labels that run past the text](#drop-down-labels-that-run-past-the-text) | An `=` inside a drop-down label | The label's end | Measuring, wrapping and drawing |
| [The gender of a numeric selector](#the-gender-of-a-numeric-selector) | A first `#` selector that depends on gender | Masculine | The text it picks |
| [The edit field's selection, scrolled out of view](#the-edit-fields-selection-scrolled-out-of-view) | The caret's line scrolled away from a one-line selection | The caret line's would-be top | The tint's rectangle |
| [The shade tables without a palette](#the-shade-tables-without-a-palette) | The explosions' palette PCX can't be opened | No colours | The number of tables |
| [The military advisor's cursor](#the-military-advisors-cursor) | The pointer leaves the leaders' panel for no region | No region | The cursor's shape |
| [The advisors' sorts past their bounds](#the-advisors-sorts-past-their-bounds) | No city passes the sort's bound | The first row | A stray -1 past the list |
| [A section's head's chosen row](#a-sections-heads-chosen-row) | The first row chosen in the list of a Civilopedia section never left | Nothing chosen | The head's `chosen` until it is set |
| [The diplomacy screen's feedback over its lists](#the-diplomacy-screens-feedback-over-its-lists) | Force feedback on, the mouse on a list's row while the two don't trade | No row | The feedback's effect |

## Adding a case

Add a section with the fields below, and a row in the table. Code comments and `KNOWN`
reasons cite these sections by title, so a renamed section means updating them too.

- **Where:** the function and its address.
- **When:** the path that reaches the unset read, with addresses.
- **Original:** what it reads and what it does with it.
- **Rewrite:** what it takes instead.
- **Differs:** the outputs that change.
- **Known:** the entry in `KNOWN` (`tools/tester/crates/gen/src/known/table.rs`) that allows
  the difference, only in the states that reach the unset read and only in the outputs it
  decides.

## The captive's victory location (#291)

- **Where:** `unit_ai_captive_home`, 0x0044f400, in Reverse Capture the Flag.
- **When:** the first pass searches a path (`trade_net_set_unit_path`, the call at
  0x0044f5b5) only to the victory locations on the unit's landmass that it may enter and
  isn't standing on. When it finds none, the second pass (its body at 0x0044f637) goes over
  every place the unit may enter and compares the path length the last search left
  (0x0044f715). The departure is where no search ran in the call.
- **Original:** the length is whatever earlier code left at that depth of the stack. It
  takes the first place whose leftover is under 9999 (signed).
- **Rewrite:** takes none, and skips the second pass's queries, which change nothing.
- **Differs:** the move that follows.
  - `take_captive_home` (0x0044f760) returns 0 instead of going home, so the attackers, the
    defenders and the armies that take it with a captive go on with the rest of their move.
  - A naval transport asks with itself as the unit. It is always at sea, so it never
    searches, and it heads for its owner's capital instead.
- **Reached by:** real games: `4 MP Middle Ages.biq`, and the golden master's aiflag session
  (`saves/middle_ages_flags.SAV`, #292).
- **Known:** `unit_ai_captive_home`, `unit_ai_take_captive_home` with the attackers, the
  defenders and the armies that take it, and `unit_ai_naval_transport`: 0x0044f637 ran,
  0x0044f5b5 did not.

## The naval transport's port search

- **Where:** `unit_ai_naval_transport`, 0x0045a170.
- **When:** a captive is in a city, and none of the transport's three scans of the map ran
  (their stores at 0x0045a759, 0x0045aa43 and 0x0045b06d).
- **Original:** its first search weighs a port by a quarter if a captive is on the tile its
  last scan ended on (the in-bounds check at 0x0045b809). With no scan, that tile's x and y
  are unset.
- **Rewrite:** takes no tile.
- **Differs:** the port and the transport's move.
- **Known:** `unit_ai_naval_transport`: 0x0045b809 ran, none of the three stores did.

## The map's first region choice

- **Where:** `map_make_regions`.
- **When:** the map's first region choice has a neighbour off the map. The skip that reads
  the unset words is the jump to 0x005ee99d.
- **Original:** reads that neighbour's region from words of its frame that no choice has
  written yet, and takes the leftover as a region. They hold what the regions' shuffle left
  there (its last `random_int(1)`: `_ftol`'s upper half and control words).
- **Rewrite:** sets the four words to no region (0xffff) before the map's first look, so a
  neighbour off the map counts as none. Later choices read what the earlier ones left, as
  the original's do.
- **Differs:** the tile's region and the landmasses' region counts.
- **Known:** `map_make_regions`: states that reached 0x005ee99d.

## Drop-down labels that run past the text

- **Where:** `surface_text_width_n` (measuring, 0x005fe745), `surface_wrap_text` (wrapping,
  0x005fe3fa) and the run drawing.
- **When:** a drop-down label holds an `=`. `process_text_snippet` (0x0061bca0) copies a
  label into its output verbatim, and nothing that reads the label rejects `=`. At an `=`
  inside a label, the parser repeats the nine-byte command skip and can go past the
  terminator. In `$DROPLINK1choice=target>~`, the `=` is byte 16 of 25, and the search for
  `>` starts at byte 26.
- **Original:** measures, wraps and draws from unset bytes.
- **Rewrite:** ends processing at the terminator, clears the pending drop-down state and the
  tag, and uses only the prefix it measured or drew.
- **Differs:** the measured width, the wrapped split and what is drawn.
- **Known:** `surface_text_width_n` and `surface_wrap_text`, for that label.

## The gender of a numeric selector

- **Where:** `process_text_snippet`.
- **When:** a first `$<#0:a:b:c>` (and the five-colon form). A numeric `#` selector reads the
  gender local at 0x0061c025 and 0x0061c0ec without writing it. The only store to it is
  0x0061c061, made by the M/F/N selectors and the string-parameter digit selectors.
  One-colon selectors depend only on plural and don't differ.
- **Original:** picks its text by the stack's old contents.
- **Rewrite:** starts gender at masculine (0).
- **Differs:** the text the selector picks.
- **Known:** `process_text_snippet`: 0x0061c025 ran, 0x0061c061 did not.

## The edit field's selection, scrolled out of view

- **Where:** `edit_field_paint`.
- **When:** a selection on one line of a multi-line field, with the caret's line scrolled out
  of view by the mouse wheel (0x006259e0).
- **Original:** reads the caret line's top from a local (0x00624307, read at 0x00624353 and in
  the tints from 0x00624691). It sets that local only where the caret's line is shown.
- **Rewrite:** takes the top where the caret's line would be drawn: its index from the first
  line shown, times the line height, less half the descent.
- **Differs:** the tint's rectangle, which is then off the surface, where jgl clips it.
- **Known:** `edit_field_paint`.

## The shade tables without a palette

- **Where:** `shade_tables_make`, 0x0062c090, the explosions' shade tables.
- **When:** `Art\ExplosionPalette.pcx` can't be opened (an install without the file).
  `pcx_read` then returns 6 (0x005fc9dd) before it gives the palette its entries, so the
  palette keeps the empty jgl palette that `palette_construct` (0x005fbfa0) gave it, and the
  entries' call (0x0062c10e) is skipped.
- **Original:** picks up to 16 colours from its RGB buffer, which nothing set.
- **Rewrite:** takes no colours, so it makes only the 15 shade tables.
- **Differs:** the tables after the 15 shades, the allocation's size and the pixel-format
  calls made for them.
- **Known:** `shade_tables_make`: 0x0062c121 ran, 0x0062c10e did not, with no tables made
  yet.

## The military advisor's cursor

- **Where:** the screen's mouse move (0x0056fbc0).
- **When:** the cursor flag (0x28d34) was set by an earlier move over the leaders' panel
  (0x0056fc52), then the pointer moves to no region (0x0056fc04 taken). The screen asks its
  region map for what the pointer is on, and `region_map_at` (0x0060f240) writes the region
  only when it finds one.
- **Original:** tests that local further down whether or not the map found one. While it holds
  6 or 7, the leaders' panel's cursor stays, as the function's frame's old contents say. So
  the normal cursor may or may not come back, by what earlier code left on the stack.
- **Rewrite:** takes "no region", which restores the normal cursor.
- **Differs:** only whether `window_set_cursor` is called and the flag cleared: the cursor's
  shape, which nothing in the game's rules or saves reads.
- **Known:** `military_advisor_mouse_move`, exactly those states.

## The advisors' sorts past their bounds

- **Where:** `domestic_advisor_sort` (0x005219e0) and `culture_advisor_sort` (0x004fc0a0).
- **When:** no city passes the bound. Each pick of the next row starts from a bound (9999 and
  99999999, by the direction) that a city's value must reach, and marks the row it picked
  taken. The game doesn't bound the values under those: a city's upkeep adds up to 256
  improvements' maintenance of at most 100 each, and its culture saturates only at the
  int32's top.
- **Original:** no pass picks a row, and the first pass's mark goes to the row in a local
  nothing set (0x00522017, 0x004fc43f).
- **Rewrite:** marks the first row.
- **Differs:** every row ends empty either way, as the final copy writes them all. Only a
  leftover past the list differs: the original's stray word (domestic) or dword (cultural) -1
  in the screen's memory.
- **Known:** `domestic_advisor_sort` and `culture_advisor_sort`.

## A section's head's chosen row

- **Where:** `civilopedia_section_choose`, 0x004d5ed0, which a Civilopedia section's head gives
  its list as the callback of a row's choice (0x004d64e2).
- **When:** the first row chosen in the list of a head whose page was never left. The head's
  constructor (0x004d5c30) sets no `chosen` (0x134) in the block that `operator new` gave it;
  only leaving its page (0x004d6d26) and a choice (0x004d5ef2, 0x004d5f97) set it. So it is
  unset where the Civilopedia opens at an entry and a click on a letter of its alphabet
  (0x004cc900) opens that entry's section's head, whose page chooses the letter's first row as
  it is drawn (0x004d67f6), and where a head opens for the first time and a row is clicked.
- **Original:** compares the row's entry with what the heap left there (0x004d5ee4). Where the
  two happen to be the same it takes the choice for the row's second: it closes the list and
  opens the entry.
- **Rewrite:** the constructor sets none chosen (-1), so a first choice marks its row.
- **Differs:** those four bytes of each head from its construction until its page is left or a
  row is chosen; and the first choice's outcome, only where the heap's dword was the row's
  entry.
- **Known:** `civilopedia_section_construct`, the four bytes in every state.

## The diplomacy screen's feedback over its lists

- **Where:** `diplomacy_form_mouse_move`, 0x0050c190.
- **When:** the force feedback is on (`feedback_on`, which the platform never gives: it has no
  IFC device), the screen is in its trading mode, and the mouse comes to a new row of our list
  of what can be traded (0x0050c798) or of theirs (0x0050c993). The function's start looks up
  what is under the mouse in the lists, the category and the item (the walk from 0x0050c30c),
  only while the two trade. It leaves earlier where they don't, as while the table shows the
  deals in force (the test at 0x0050c284).
- **Original:** chooses the effect by the category it reads at 0x0050c7ae or 0x0050c9ab, then
  by the list's side and whether the Civilopedia has an entry, from the locals that only the
  walk sets: whatever earlier code left at that depth of the stack. A leftover category of 0
  to 10 plays an effect by that category's counts.
- **Rewrite:** takes no row under the mouse, and plays no effect.
- **Differs:** only the calls of `feedback_play`, the feedback's effects, which nothing in
  the game's rules or saves reads.
- **Known:** `diplomacy_form_mouse_move`: 0x0050c7ae or 0x0050c9ab ran, 0x0050c30c did not. In
  the tester the effect's stub takes a result of the stubs' queue, so the entry also allows what
  the function works out after it from the stubs' answers.
