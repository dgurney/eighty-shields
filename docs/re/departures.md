# Departures from the original

Where the rewrite deliberately differs from `Civ3Conquests.exe`, `jgl.dll`,
or `sound.dll`.
Each case is one of:

- an original read of unset memory whose leftover value decides an output
  (`AGENTS.md`, "Unset reads that decide something aren't reproduced");
- a fixable crash or memory-unsafety bug — null dereference, out-of-bounds
  read/write, or buffer/frame overrun (`AGENTS.md`, "Same game, gameplay bugs
  included — fix crashes and memory unsafety");
- an original hang ended where doing so changes no game state (#273); or
- a deliberate drawing bug fix where doing so changes no game state (#18); or
- an original path the host can't take, replaced by the game's own nearest one
  where doing so changes no game state.

Anything that differs from the original and is not listed here is a bug.

| Case | When it happens | The rewrite takes | What differs |
| --- | --- | --- | --- |
| [Empty replay text](#empty-replay-text) | A loaded replay entry has an empty string and a nonzero saved address fragment | No text | The reloaded entry's text pointer |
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
| [A path to a goal outside the steps](#a-path-to-a-goal-outside-the-steps) | A path search to a goal whose step is outside the array, a unit's cleared go-to | Never reached | Whether the search runs, the path and its length |
| [The great leader's order](#the-great-leaders-order) | An AI great leader's move, in a city or heading for one | More than ten turns | Whether it hurries the city, or heads for it |
| [A new city's teleports](#a-new-citys-teleports) | A city's teleports asked for before its first upkeep | None | Whether a unit may teleport there; the city's saved count |
| [A new city's owner before its set-up](#a-new-citys-owner-before-its-set-up) | A city founded on a tile of another city's area | No player | That city's corruption and waste |
| [The file browser's lost focus](#the-file-browsers-lost-focus) | OK clicked in a browser whose window has moved no focus, the last control to lose it at its text field's address | The field lost nothing | Whether the name is taken as typed, where its controls moved without the focus |
| [The game popup's picture after its caller](#the-game-popups-picture-after-its-caller) | A show of the game's popup that reads a picture before a reset, after a free tech or a research choice | No picture | The popup's layout and drawing |
| [A Mayan date of no unit](#a-mayan-date-of-no-unit) | The Mayan calendar on, a date of a time unit other than years, months and weeks | No text | The date's text |
| [The production picker's choice without an order](#the-production-pickers-choice-without-an-order) | The production-done popup of a city left without an order | No choice | Nothing: the popup's text then crashes both games |
| [The City View's unnamed culture](#the-city-views-unnamed-culture) | A city whose civilization's culture group is past the editor's five | No file | The palace's staged pictures and the walls' pieces |
| [A sentry's animation after a battle](#a-sentrys-animation-after-a-battle) | A shown battle against a sentry that the attacker loses or breaks off | Idle | The defender's next animation and its facing |
| [The file window's frame without a JGL surface](#the-file-windows-frame-without-a-jgl-surface) | The Save or Load dialog's file window, where its window's making made no JGL surface | No frame | The frame's drawing |
| [The Windows file box on a host without file dialogs](#the-windows-file-box-on-a-host-without-file-dialogs) | conquests.ini's WindowsFileBox set, on iOS | The game's file window | Which dialog the Save and Load show |
| [The spaceship screen's parts past the scenario's](#the-spaceship-screens-parts-past-the-scenarios) | The spaceship screen opened in a scenario of one to nine kinds of part | Not built | The screen's parts built, their progress, and its closing sound |
| [A map_center directive without a number](#a-map_center-directive-without-a-number) | A popup's script line `map_center` with no number after it | Nothing centred | Whether the map is centred, and on which city |
| [The map's changed tiles' rectangle](#the-maps-changed-tiles-rectangle) | The map's redraw of its changed tiles, unless the debug bits show everything | An empty rectangle | The rectangle copied to the screen and fogged |
| [A city's order of no kind](#a-citys-order-of-no-kind) | A city's production of an order whose kind is none of 0, 1 and 2, from a save | A cost of 0 | The city's shields |
| [A disease of a terrain past the records](#a-disease-of-a-terrain-past-the-records) | A city's area tile of terrain 14, from a scenario or save that gives it | No disease from it | Whether the original goes on at all |
| [Map dimensions that disagree with the tiles](#map-dimensions-that-disagree-with-the-tiles) | A BIQ map whose WMAP dimensions disagree with its TILE count, or a BIQ or SAV map whose dimensions cannot describe a 16-bit tile count | The load reports invalid records | Whether the map loads and goes on to index beyond the tile arrays |
| [Tile terrain IDs past the terrain records](#tile-terrain-ids-past-the-terrain-records) | A BIQ or SAV tile has an out-of-range terrain ID after legacy conversion | The load reports invalid records | Whether the map loads and goes on to read beyond the terrain arrays |
| [An advisor's title past its local](#an-advisors-title-past-its-local) | A popup's advisor directive whose two names make a title of more than 0x103 letters, from a scenario's labels | The title cut to 0x103 letters | Whether the original goes on at all |
| [The culture of a player not started](#the-culture-of-a-player-not-started) | A new game's random rival with culturally linked start locations, after another player is placed | No culture group | The rivals' civilizations, and the C runtime's draws |
| [The message pump's earliest message](#the-message-pumps-earliest-message) | jgl.dll's pump of a message neither a key's nor the mouse's, found past its first range, whose time is 0xffffffff | The message found | The message taken off the queue and handled |
| [The clipboard's copy past its selection](#the-clipboards-copy-past-its-selection) | A copy or cut of an edit field's selection, where the clipboard's block's last byte is not 0 | The selection alone | The clipboard's text, and what a paste of it puts in a field |
| [jgl.dll's new blocks](#jgldlls-new-blocks) | A read of a jgl object's or buffer's bytes before anything writes them: a 0×0 surface's bits, an 8-bit surface's first colours, a palette's colours before they are set, a sprite's pixels that its make does not copy | Zeros | The surface's bits and clip as the exe sees them, the 0×0 create's early return, the colours and pixels drawn |
| [The replay's new slots for founded cities](#the-replays-new-slots-for-founded-cities) | The replay draws a turn in which a city is founded and its tiles' vector grows | Free slots | Which slot keeps each founded city's tile, and where a later territory change in the turn draws a city's mark again |
| [An INI's number that is no number](#an-inis-number-that-is-no-number) | A unit's INI whose number key (its speeds, VERSION, the Show... flags) has no number after it | The key's default | The art's speeds, version and flags |
| [The victory status of a player out of the game](#the-victory-status-of-a-player-out-of-the-game) | The victory status's first page where the scenario's alliances win together and the screen player is out of the game | 0 | The screen player's score or victory points drawn |
| [The leaders' names past the last record](#the-leaders-names-past-the-last-record) | A network game's setup takes a scenario's leaders into its records | Not taken | The last leader's player's record: its name and gender |
| [An interception's other unit](#an-interceptions-other-unit) | A network game's queued animation of action 6 whose end is sent where no look-up of the walk set its other unit: its own play skipped (the City View or an advisor open, a nuclear unit or cruise missile) and no action 3 before it | The entry's own other unit, or -1 | The other unit's id in the interception's message (kind 0x49) |
| [A player's context past a short name](#a-players-context-past-a-short-name) | A network game's player whose name is shorter than three characters joins, and a message it sent is held and saved | Zeros | The bytes 0x24 to 0x27 of that message in the save; nothing reads them |
| [A join's connect data shorter than the game's](#a-joins-connect-data-shorter-than-the-games) | A host asked to admit a machine whose connect data is 1 to 7 bytes, which no build of the game sends | Not the game's | Whether the machine joins |
| [The setup screen's civilization without leaders](#the-setup-screens-civilization-without-leaders) | A new network game's setup screen drawn as texts, without a scenario's human leaders, for a host's or the AI's row | The record's civilization | Whether the row shows the "none" label |
| [The Direct IP log line past its frame](#the-direct-ip-log-line-past-its-frame) | A Direct IP join whose address and name are 239 characters or more together | A frame as deep as the line | Whether the game goes on after the join, and its caller's frame |
| [A new city's order](#a-new-citys-order) | A newly founded city's first `city_set_production` call (`(0, -1)` from `city_ai_set_production`) | No order yet (`id = -2`) | Whether `city_set_production(0, -1)` returns early on stale `-1` (skipping a mobilized owner's tile recompute) |
| [A new unit's state](#a-new-units-state) | A newly spawned unit's `unit_init` calling `unit_set_state(0)` before anything sets `Unit+0x64` | No state yet (`state = -1`) | Whether `unit_set_state(0)` returns early on stale `0` (leaving animation kind unset) or takes the go-to branch on stale `0x10` |
| [A legacy building's flavours](#a-legacy-buildings-flavours) | Loading a format-0 `.bic` (`civ3mod.bic`), whose BLDG records omit `flavours` | No flavours (`0`) | Converted flavour bits and written BLDG `flavours` dword |
| [A legacy terrain's upper flags and landmark tail](#a-legacy-terrains-upper-flags-and-landmark-tail) | Loading a legacy `.bic` (`civ3mod.bic`), whose TERR records omit flags and landmark fields, then writing BIQ rules | Zeros (`flags = 0`, zeroed landmark fields) | Upper bits of `Terrain::flags` and byte 31 of defaulted landmark strings in written TERR records |
| [A map message's wait in a masked drain](#a-map-messages-wait-in-a-masked-drain-273) | A map message that waits, shown while a drain of the queue mutes the timers: a city traded in the diplomacy screen whose citizens stop resisting | Its first second ended as its tick would | Whether the game goes on at all |
| [Window messages nothing sends](#window-messages-nothing-sends) | Never: the host sends the game's window none of these messages | Their handlers left out | Nothing |
| [The AMB sound's name past its frame](#the-amb-sounds-name-past-its-frame) | An AMB path of 0x100 characters or more | The whole path | The original's frame past its copy |
| [An AMB missing a MIDI track header](#an-amb-missing-a-midi-track-header) | An AMB's MIDI header declares more tracks than the file contains | The tracks already read, or a load error | Allocation from leftover or unset length bytes and playback from unread data |
| [jgl.dll's font path past its frame](#jgldlls-font-path-past-its-frame) | A current folder of about 0xfa characters or more | The whole path | The original's frame past its copy |
| [A network save's path past its frame](#a-network-saves-path-past-its-frame) | A current folder and a saved game's name over 0x103 characters together | Room for the whole path | The original's frame past its copy |
| [The search path's strings past their last](#the-search-paths-strings-past-their-last) | A search string of the four that runs past the base folder's end | The strings up to their end, and no file found | Memory at 0x00ccc8f0 that nothing reads |
| [A text file's found path past its field](#a-text-files-found-path-past-its-field) | A file found at a path over 0x103 characters, which only the rewrite's platform opens | The path cut to its field | Nothing: nothing reads the field |
| [A received scenario's log line past its frame](#a-received-scenarios-log-line-past-its-frame) | A scenario file name over about 0xf8 characters | The line cut to its buffer | The line's end in the set-up's chat |
| [A resynchronisation's save path past its frame](#a-resynchronisations-save-path-past-its-frame) | A current folder over about 0xee characters | Room for the whole path | The original's frame past its copy |
| [The scenario finder's candidates past MAX_PATH](#the-scenario-finders-candidates-past-max_path) | A scenario file name of more than about 0xe5 bytes | A buffer that holds the candidate | Nothing the game keeps |
| [The strike animation's INI path past MAX_PATH](#the-strike-animations-ini-path-past-max_path) | A unit icons' folder line of more than 0x7a bytes | A buffer that holds the path | Nothing the game keeps |
| [The custom music path past MAX_PATH](#the-custom-music-path-past-max_path) | A music.txt line of more than 0xf6 bytes | A buffer that holds the path | Nothing the game keeps |
| [A high score's name past its buffer](#a-high-scores-name-past-its-buffer) | A word of 0x104 bytes or more in the high scores file | The word's first 0x103 bytes | The name, and the original's frame past its buffer |
| [A campaign entry's last name past the entry](#a-campaign-entrys-last-name-past-the-entry) | A campaign record whose difficulty name fills its 0x104 bytes without a NUL | The copy stopped at the entry's end | The heap beside the entry, in the original's memory |
| [The diplomacy chat past its buffers](#the-diplomacy-chat-past-its-buffers) | A chat line of 0x100 to 0x104 characters typed in the diplomacy screen | Buffers that hold it | Nothing the game keeps |
| [A Net Name past the lobby's nick](#a-net-name-past-the-lobbys-nick) | A conquests.ini Net Name of 0x20 bytes or more | The Net Name cut to 0x1f bytes | The player's, the nick's and the hosted game's names; the lobby's numbers and the Direct IP button's sprites, which the original overwrites |
| [The hosted session's name past its buffer](#the-hosted-sessions-name-past-its-buffer) | A hosted game's name over 0x103 bytes, or a name or address of 0x100 bytes or more copied into the session address | The name cut to the buffer and the address | The session's name, and the set-up's fields after the address, which the original overwrites |
| [Label texts past their buffers](#label-texts-past-their-buffers) | An edited labels.txt or scenario whose texts make a line longer than its buffer | Each text cut to its buffer | The texts' ends, and the original's frames past the buffers |
| [A civilopedia text past its entry's numbers](#a-civilopedia-text-past-its-entrys-numbers) | A civilopedia text of 0x40 bytes or more from an edited text file | The text cut to its field | The entry's other texts and numbers, and its pointers, which the original overwrites |
| [A renamed leader past its frame](#a-renamed-leader-past-its-frame) | A network player's name of 0x102 or 0x103 bytes that another machine's player has | A buffer that holds the name and "_1" | Nothing the game keeps |
| [The map renderer's terrain names past the nine](#the-map-renderers-terrain-names-past-the-nine) | Every map renderer's construction | The nine names and the seven sprites' flags | The low byte of seven sprites' vtable words, which nothing reads |
| [A loaded network game's eighth slot](#a-loaded-network-games-eighth-slot) | A network game loaded in the set-up, its eighth player an AI's or another machine's | Each slot's kind in its own picker | The original's crash at the chat field's next mouse move |
| [A resolved path past the scenario's found](#a-resolved-path-past-the-scenarios-found) | A scenario file name of about 246 characters or more, or a hand-edited search folder that long | The path cut to `found`, and nothing found through it | The scenario's sections_loaded and counts, which the original overwrites |
| [A custom leader's text past hotseat_accepted](#a-custom-leaders-text-past-hotseat_accepted) | A crafted network player record | The text stopped at hotseat_accepted's end | The player's password and the fields after it, which the original overwrites |
| [A hotseat row's number without leaders](#a-hotseat-rows-number-without-leaders) | A click on the number strip left of an AI's or an added person's row in a hotseat or e-mail game's set-up, with no LEAD records and not from a save | The click ignored | The original's crash |
| [A high score's name read past its numbers](#a-high-scores-name-read-past-its-numbers) | An edited high scores file gives a name of 0x100 bytes or more, none of `race`, `score`, `difficulty`, `victory` and `won` has a zero byte, and `next` is non-null | The read stopped at `won` | The tail of the drawn or sorted name from `next` and the heap beside the node |
| [The Hall of Fame sort's text buffers](#the-hall-of-fame-sorts-text-buffers) | Sorting the Hall of Fame by name, civilization or victory when a text expands through `spell_out_umlauts` to 0x48 bytes or more | Buffers sized to fit the expanded text | The sort order and the original's stack overflow |
| [A campaign entry's text read past the entry](#a-campaign-entrys-text-read-past-the-entry) | An edited campaign record has a difficulty name of 0x104 bytes without a NUL, or an earlier name with no zero byte before the entry's end | The read stopped at the entry's end | The tail of the drawn or compared text from the next entry's vtable or the heap beside the entry |
| [The Civilopedia's 677-px backgrounds](#the-civilopedias-677-px-backgrounds) | Opening the Civilopedia (`Civilopedia::show`) | The full 677×734 background cut | The 1-px magenta strip along the Civilopedia's right edge |

## Adding a case

Add a section with the fields below, and a row in the table above. Code
comments cite these sections by title, so renaming a section means updating
those comments too.

- **Where:** the function and its original address.
- **When:** the path that reaches the unset read, crash, or overrun, with addresses.
- **Original:** what the original binary does.
- **Rewrite:** what the remaster does instead.
- **Differs:** the observable outputs or behaviours that change.

Older entries added before the recompiler was retired also retain a
historical **Known** field referencing the differential tester's `KNOWN`
table (`tools/tester/crates/gen/src/known/table.rs` at git tag
`recompiler-final`). New entries do not need one.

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
    That rest can end in the original's own divide error: an army without units has no move
    points at a road movement rate of 1 (`max_move_points`: its units' fewest plus the rate,
    -1 + 1 for none), and the defenders' attack search divides by them (0x00452f57). Units
    never leave an army (unload refuses an army's, `unit_commands.cpp:284-296`), so an army
    is empty only from its forming (`form_army`, `unit_life.cpp:425`) until a unit joins it.
    The divide also takes rules the stock game lacks: an army type whose first AI strategy is
    defence (the 17 army records of the install's rules and scenarios have the army strategy
    alone), and a road movement rate of 1 (theirs are 3 and 4).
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

## A path to a goal outside the steps

- **Where:** `trade_net_set_unit_path`, 0x00580540 (civ3/game/map/path_search.cpp), a search
  other than the roads' (flag 0x4), whose goal's index, `(map_width / 2) * goal_y +
  goal_x / 2`, is outside its steps array.
- **When:** the group's go-to (`unit_group_turn`, 0x00461c90, civ3/game/unit/unit_orders.cpp's
  `group_turn`) searches again after its leader's step fails. The leader leaves the group
  (`unit_leave_group`), whose `unit_set_state(0)` clears its go-to to (-1, -1)
  (civ3/game/unit/unit_move.cpp), and the loop's next `go_to_step` searches to it: the index is
  `-(map_width / 2)`, before the array.
- **Original:** the search loop's test of the goal's reached flag, the length (`cost >> 16`)
  and the walk back read that many 16-byte records before the steps array, on the heap. The
  search ends at once where the bytes there have the reached flag (bit 31 of the first
  dword) and the length and path come from them; else it searches every tile it can reach
  and finds no path.
- **Rewrite:** the goal is never reached: the search runs until its frontier is empty and
  finds no path, 0 with the length -1, as for any goal it can't reach.
- **Differs:** where the heap's bytes have the flag: whether the search runs (the steps and
  frontier it leaves, which the kept searches reuse), the direction returned, the length and
  the unit's path.
- **Known:** none: the tester's path worlds give the search zeros before its steps
  (tools/tester/crates/gen-units/src/path_search.rs), where the original takes the same
  path, and its stub of the search answers no path for a negative goal
  (tools/tester/crates/gen-stubs/src/game_stubs_0.rs).

## The great leader's order

- **Where:** `unit_ai_move_leader`, 0x0045fed0, the move of a unit of strategy bit 14 (a great
  leader) that the dispatcher (`unit_ai_dispatch`, 0x004611f0) calls at 0x004613dc.
- **When:** the leader's owner has a city on its landmass and the leader stands in a city
  (0x0045ff66), or heads for one (0x004600f8, the test of each candidate city). Both ask
  `city_order_turns` (0x004bfd20) how many turns the city needs for an order that the
  function passes from its frame, 8 below its entry esp, and never sets.
- **Original:** `city_order_turns` reads the order's id (0x004bfd29) and kind (0x004bfd2b)
  from what the dispatcher's calls left there, and the leader takes the city only where the
  turns are more than ten. For an AI's unit the dispatcher has just asked `unit_ai_can_sacrifice`
  (0x005c32f0, called at 0x0046122c), whose saved esi is the unit's address and whose return
  address is 0x00461231: a kind that is none of nothing, improvement and unit, so the cost is
  the unit's address. The turns are that address, less the shields the city has, over its
  production (9999 where it has none): more than ten unless the production is a tenth of the
  address. Units are on the heap, from 0x20000000 here and past the image in the original's
  process, and a city's production is the yield of its tiles. An address of 0x80000000 or
  more, which `CIV3R_DYNAMIC_BASE` can give, is negative to the division, and takes one turn.
  For a human player's unit (the dispatcher's skip at 0x00461226) the slots hold the ebp and
  ebx that `unit_ai_escort` (0x0044e8e0) saved, whatever its caller had there. The
  stack audit's poison (`recompiler-final`) changes the government
  session's game through this read alone, and the network game's `un_vote`
  (`tools/tests/mp-sessions.txt`) through the id's read alone (0x004bfd29): an AI leader's
  move in its turn end, the slots written by the AI's path above, which both machines make,
  each on its own stack (the poison of one game alone makes them resynchronise).
- **Rewrite:** takes every city as needing more than ten turns, which is what the AI's path
  gives, without reading the frame; it still asks `unit_can_hurry_production` first, as the
  original does.
- **Differs:** only where the frame held another order: whether the leader hurries the
  city it is in (`unit_hurry_production`, 0x005c0420) or goes on with its move, and the city
  it heads for.
- **Known:** none: the overrides suite's leader worlds hold what the AI's path leaves there
  (the unit's address and a code address as the kind), and give the same move, and the
  shadow check gives its original's run the same two dwords (civ3/state/shadow_known.cpp's
  frame sets).

## A new city's teleports

- **Where:** `city_set_up`, 0x004ae2a0, the new city's set-up, and `city_can_teleport`,
  0x004c0f00, which reads the city's count of teleports this turn (`City::teleports`, 0x36c).
- **When:** a unit asks to teleport to a city (`city_can_teleport`'s callers 0x00466eb4,
  0x005c3b7c, 0x005c3cfe and 0x005c45c4) before the city's first upkeep. Neither the city's
  constructors (`city_base_construct`, 0x004ac590, and `city_construct`, 0x0056bd20, or their
  inlined form in `player_create_city` for a city at an id) nor its set-up set the count; the
  upkeep clears it (0x004be999) and a teleport adds one (0x004c0ff0). A save made before the
  first upkeep holds it too (the CITY record of 8 bytes, with `record_version`): the `heap:a5`
  poison changes it in all 108 cities of the `pacific` session's save, which the scenario sets
  up at its start.
- **Original:** the city may be teleported to only where the count is under 1: whatever the
  heap's block held there, or what a save made before the upkeep kept of it.
- **Rewrite:** the set-up sets it to 0, no teleports yet.
- **Differs:** whether a unit may teleport to a city founded this turn, before the city's
  first upkeep: the original refuses it where the city's new memory happened to hold 1 or
  more there (and lets more than one through where it held a negative count), the rewrite lets
  the first one through. A save made before that upkeep keeps the count, and the next load
  reads it back (0x004bc39b), so the same holds after a load until the upkeep, which skips
  the clear in a turn the city flips to another civilization (0x004be983).
- **Known:** `city_set_up` (`tools/tester/crates/gen/src/known/table.rs`): those four bytes
  of the city in every state; and in every test whose functions make a city (`city_construct`,
  `player_create_city`), those four bytes of each city of the game's vtable, where the
  base constructor ran (the same file's `ALSO`). The golden master's saves: a count other
  than 0 or 1 in the city's CITY record of 8 bytes, which only the heap's dword can be
  (`tools/tester/crates/golden/src/save.rs`'s `NEVER_SET`), as the `pbem` session's
  saves hold of the Vikings' city before its first upkeep.

## A new city's owner before its set-up

- **Where:** `player_create_city`, 0x005663c0, and `city_compute_corrupted_yield`, 0x004b1190.
- **When:** the city is founded on a tile of another city's area. `player_create_city` puts the
  new city in the city list, and before `city_set_up` (0x004ae2a0) gives it its owner the city
  whose area held the tile stops working it (`city_stop_working_tile`) and recomputes its
  yields. The corruption counts the cities of its owner that are nearer the capital than it,
  over the city list (0x004b1660), and reads the new city's owner (`City+0x28`): the heap
  audit's runs reach it in the `pacific` session, 58 times.
- **Original:** where the heap's byte is the other city's owner, it compares the new city's x
  and y, which nothing set either, and may count it.
- **Rewrite:** gives the new city no player (0xff) as it makes it, until the set-up sets its
  owner, so it is never counted.
- **Differs:** the corruption and waste of the city that stopped working the tile, where the
  heap's byte was its owner and its x and y put it nearer the capital.
- **Known:** none: the byte is the owner's when `player_create_city` returns, as the
  original's is.

## The file browser's lost focus

- **Where:** `file_browser_clicked`, 0x0062abe0, its OK (the compare at 0x0062ac15).
- **When:** the OK button is clicked before anything in the browser's run has moved the
  focus. `focus_lost`, the control that last lost the focus, is written only by
  `window_focus` (0x00604863) and `window_focus_next` (0x00604935); the browser's run
  (`file_browser_save`, `file_browser_load`) calls neither before its modal loop. So it holds
  a control of a window gone before, whose address only the stack's layout makes equal to the
  new browser's text field or not: a Save dialog opened again from the same caller has its
  field where the last one had it. The golden master's savedialog session opens a browser
  with `focus_lost` at its field's address, left by the dialog before; it moves the focus
  before it clicks OK.
- **Original:** where the address is the field's, it moves its window's list of controls to
  the field (`control_list_has`), so the OK takes the name in the field as typed
  (`file_browser_accept`, 0x00629ee0) rather than the row chosen in the list.
- **Rewrite:** takes `focus_lost` for the field only where it was written while the browser
  runs (`civ3::ui::focus_lost_writes`).
- **Differs:** whether the OK takes the name as typed, where the window's list of controls is
  at another control than the field without a focus move (`window_unregister_control` moves
  it). Otherwise nothing: the list is at the field, its first control, from the window's
  making (`window_register_control` leaves each list at its first; `file_browser_open`,
  0x00628db0, makes the field first).
- **Known:** none: no tester state runs the browser's loop (its window's run is a test
  callback), and no session clicks OK before the focus moves.

## The game popup's picture after its caller

- **Where:** `player_unlock_technology`, 0x00561860, the free tech's popup, and
  `player_choose_research`, 0x005625d0, the research choice's; the readers `popup_prepare`
  (0x00612d5a) and `popup_draw_text` (0x00613e0e, 0x00613e5c, 0x00613e93), the only reads of
  a popup's 0x13d8 in the exe.
- **When:** both set the game's popup form's picture (0x009b7550 + 0x13d8, at 0x00561a23,
  0x00562d07 and 0x00562e2b) to a sprite on their own stack, show the popup and return, the
  sprite released, with the picture still set. A later show of the form reads it where nothing
  reset it first: the reset (0x0060fdf0) clears it at each `popup_read_script` without the
  kept flag 0x80, where the form's byte 0x574 is 0. Every other writer sets a sprite that
  outlives the show: a global, a table on the heap, or the popup's own member at 0x13a8.
- **Original:** the show takes the gone sprite's size and pixels from what the stack holds
  there by then.
- **Rewrite:** both drop the picture as they release their sprite
  (`civ3::ui::popup_drop_picture`), so the show has none.
- **Differs:** that show's layout (the picture's height and the text beside it) and drawing;
  and that dword of the form between the call and the next reset.
- **Known:** `player_unlock_technology` and `player_choose_research`,
  `player_do_production_phase`, whose tests reach the unlock's free tech, and
  `player_update_cities_and_units`, `volcano_lava` and `world_climate`, whose tests reach it
  through a building's two free advances, and `mp_receive_unlock_technology`, whose test reaches
  it through the network's unlock (`tools/tester/crates/gen/src/known/table.rs`, and
  the shadow check's, `civ3/state/shadow_known.cpp`): those four bytes, where the original
  set the picture.

## A Mayan date of no unit

- **Where:** `date_format`, 0x005df2b0.
- **When:** the preferences' FDT is 1 to 4 (the Mayan calendar, `date_calendar`, which
  `prefs_read_fdt` sets, 0x005dee10) and the date's unit is none of years, months and weeks
  (0x005df326 to 0x005df337 take neither case and go to 0x005df572). A date's unit is the
  GAME record's `base_time_unit`, which its reader takes unchecked (`biq_game_setup_read`,
  0x005e26e0).
- **Original:** appends its local text buffer (0x005df58f), which only the cases of years and
  months fill with the long count's and the tzolkin and haab dates' texts, so it appends what
  the stack holds there.
- **Rewrite:** appends an empty text.
- **Differs:** the text appended to the output.
- **Known:** `date_format`: states of a date of another unit (`texted-date`'s 3, -1 or 7)
  with the FDT 1 to 4, which reach 0x005df58f by the jump to 0x005df572.

## The production picker's choice without an order

- **Where:** `city_production_picker`, 0x004b74d0, which fills the picker of
  `city_show_production_done` (0x004b8740) with what the city can build.
- **When:** the popup shows what the screen's player's city built: a unit
  (`city_spawn_unit_if_done`'s call at 0x004b9113) or an improvement (`city_add_building_if_done`'s,
  0x004b96fe). Just before it, the city's queue gives no
  next order (`city_next_in_queue`, 0x004b90c4 and 0x004b96b7, returns 0), so the city's slot
  0x58, `ai_set_production` (0x00436fe0), chooses with `ask` 1 (0x004b90d3, 0x004b96c6). That
  first sets the order to none (`set_production` with 0 and -1, 0x00437011), then sets the one
  it chose (0x004371b6), which is none in two ways:
  - no defender on the city's tile (or one, in a young city of a small peaceful empire), and
    the governor doesn't forbid it: the cheapest defender or attacker
    (`cheapest_defender_order`, 0x0042bee0, called at 0x00437195), which is none where the city
    can build no unit of either strategy;
  - else `choose_production` (0x0042c8a0, called at 0x004371a3), which is none where the city
    can build none of the improvements and units it weighs.

  The scenario's rules decide what a city can build, so the code doesn't rule this out.
- **Original:** with an order of neither kind, the picker's first item and its link are skipped
  (0x004b74fd to 0x004b77cc), and `picker_select` (0x004b77d8) takes the local the items' links
  are kept in, which nothing set yet: what the stack holds there. A value other than -1 becomes
  the picker's choice, which `city_show_production_done` reads after the popup (0x004b89e0) and
  makes the city's order (`civilopedia_link_record`, `civilopedia_link_kind`, `set_production`)
  where the person doesn't choose another.
- **Rewrite:** chooses none (-1), so the picker keeps its constructor's none.
- **Differs:** nothing anyone sees: both games crash before the popup opens. Its text,
  `#IMPROVEMENT_COMPLETE`, has a `$DROPLINK0`, and with no next order
  `city_show_production_done` sets no text list for it, so the text code takes the choice in
  `text_param_choices[0]` (0x0061c36a) and calls a method of it (0x0061c379). Nothing writes
  that array: its only references are those reads and the text state's save and restore
  (0x0061bbe1, 0x0061bc76), no data holds its address, and the lists' writes (0x0061c6a5)
  index forward from the array after it. So the choice is 0, and the call reads 0x580 of it.
  The list's slot is 0 there: `text_param_list` (0x0061c690) has two callers, this function
  (0x004b8907) and 0x00562a4d, and each clears the slot after its popup (0x004b8a22,
  0x00563013). The rewrite crashes there too. No golden session can play this path (#349).
- **Known:** `city_production_picker`, the choice's call and the picker's `chosen`, only in the
  states that run 0x004b77cc. `city_show_production_done`'s tests give the city a next order:
  without one, no game runs it past the popup's text.

## The City View's unnamed culture

- **Where:** `aerial_view_load_cultures`, 0x0040cfd0, the culture's art of the City View.
- **When:** the city's owner's civilization has a culture group past the editor's five: the
  RACE record's int32, which its reader (`biq_civilization_read`, 0x005e6300) takes
  unchecked. The one caller (0x0040cf53) calls it for any culture above -1. For a
  palace past its cave stage (0x0040d685), the palace's name's switch (0x0040d6a1:
  `ja` past 4 to 0x0040d71f) and the shadows' (0x0040d88c) copy no culture's name into
  the buffer at the frame's esp+0x3d8, and neither does the walls' (0x0040e0c8, to
  0x0040e146); nothing else in the function writes that buffer.
- **Original:** builds the palace's two file names and the walls' folder from that buffer,
  bytes of its frame that nothing set, and reads whatever files they name.
- **Rewrite:** takes no name, so it reads neither the palace's staged pictures nor the
  walls' nine pieces.
- **Differs:** the palaces' pictures and shadows (buildings 0 and 0x4e) and the walls' pieces
  5 to 13, as the files read would fill them, and the file reads made.
- **Known:** `aerial_view_load_cultures`: no walls' case ran (0x0040e0da, 0x0040e0f0,
  0x0040e106, 0x0040e11c, 0x0040e132) and the walls' join did (0x0040e146); the call log and
  those sprites only (#348). The tester's stubs answer the reads in turn, so the original's
  reads of the palace's unnamed files also shift what its later claims and reads take (the
  culture's fourth sheet, 0x0040db5d on), whose arts can be any building's: the view's claims
  (`art_taken`, `art_of`) and any building's sprite and shadow may differ there too.

## A sentry's animation after a battle

- **Where:** `fighter_fight`, 0x004a53a0, a battle of two units.
- **When:** the defender's orders are sentry (`Unit::sentry`, 0xf): the function sets the
  kind of animation the defender returns to only for a fortified defender (0x004a56d9,
  fortify) or one whose orders it clears (0x004a56f6, idle), and skips both for a sentry
  (0x004a56eb). The battle is shown on this machine and the attacker dies (0x004a6f28) or
  breaks off at its last hit point (0x004a706c).
- **Original:** reads the local at its esp+0x2c, which nothing set, as the kind: it puts
  it into the animation of the defender and, for an army, of its unit that fought, and
  turns them to face 3 where it holds 7.
- **Rewrite:** takes idle, as for a defender whose orders it clears.
- **Differs:** the next animation kind of the defender and its army's unit (a unit's 0x288)
  and their facing (0x284), which outlive the battle.
- **Known:** `fighter_fight` and its callers that the tests reach it through
  (`unit_attack`, `unit_step`, `unit_escorted_step`, `main_screen_move_unit`): the states
  that ran one of the reads (0x004a6f43, 0x004a7087) and neither set (0x004a56d9,
  0x004a56f0); those two fields of the unit list's units only.

## The file window's frame without a JGL surface

- **Where:** `file_window_create`, 0x004a0180, the frame of the window (0x004a0218 to
  0x004a0241).
- **When:** the window's surface has no JGL surface after `window_create` (0x00602030), whose
  result the file window ignores: `window_create` returns before `surface_init` gives the
  surface one where `window_create_base` fails (a frame surface that can't be allocated, or a
  form that isn't one) or where `surface_init` fails (the JGL's surface not made). The Save
  dialog's and the load's file windows (0x00592380, 0x00592d90) are made this way when
  conquests.ini has no WindowsFileBox.
- **Original:** asks the JGL surface for the frame's rectangle only where there is one
  (0x004a0224), and draws the popups' frame (`surface_draw_sprite_frame`, 0x00600640) in the
  local rectangle either way, so without one it draws at what the stack holds there.
- **Rewrite:** draws no frame without a JGL surface.
- **Differs:** the frame's drawing and the calls it makes. In the tester these are stubs, whose
  answers after it then differ too.
- **Known:** `file_window_create` (`tools/tester/crates/gen/src/known/table.rs`): where the
  window's surface has no JGL surface, the stubs' calls and the icons' sizes and the list's row
  height that later stubs' answers set.

## The Windows file box on a host without file dialogs

- **Where:** `save_file_dialog`, 0x00592380, and `load_game_dialog`, 0x00592d90, their read
  of conquests.ini's WindowsFileBox (`windows_file_box` in
  `civ3/game/save/save_dialogs.cpp`).
- **When:** WindowsFileBox is nonzero on iOS, whose SDL has no file dialogs
  (`SDL_DIALOG_DUMMY`): each one fails at once, which reads as a cancel.
- **Original:** shows the Windows file box (GetSaveFileNameA, GetOpenFileNameA).
- **Rewrite:** shows the game's own file window, as for WindowsFileBox=0, and writes
  WindowsFileBox back unchanged. Remaster Settings hides its box there.
- **Differs:** which dialog chooses the file. Otherwise nothing: without the change every
  Save and Load would cancel.

## The spaceship screen's parts past the scenario's

- **Where:** `spaceship_screen_fill`, 0x005a3ce0, called by `spaceship_screen_update`
  (0x005a3992) and `spaceship_screen_click`.
- **When:** the screen opened (F10, the advisors' button, a part's completion; the update
  goes on where the rules allow a space race, 0x005a3936) in a scenario with one to nine
  kinds of part: the RULE record's count, which its reader clamps to 0 to 100 and nothing
  else bounds. The player's array of parts holds that many (`player_allocate_arrays`,
  0x00567a17). The fill reads ten of it (0x005a3d19) before the art's load can refuse a
  scenario that hasn't ten (`spaceship_screen_load`, 0x005a34bf).
- **Original:** reads the words past the player's array, what the heap holds there, and
  counts a part built where the word is above 0.
- **Rewrite:** takes the parts past the scenario's count as not built. With no kinds of
  part the array is null, which both fault on.
- **Differs:** the screen's parts built (0xdb0) and their progress (0xe30 to 0xe53),
  and so whether `spaceship_screen_close` plays the door's sound (0x005a3a95) as the update
  closes the screen its load refused.
- **Known:** `spaceship_screen_fill`: a scenario of one to nine kinds of part; the parts
  built and the progress of the parts past the first only.

## A map_center directive without a number

- **Where:** `game_popup_center_on_city`, 0x0049fe20, which `game_popup_read_directive`
  calls (0x0049fba1) for a line of a popup's script that starts with `map_center `.
- **When:** the rest of the line has no number: its `sscanf` with `%d` (0x0049fe3c) reads
  none, and the function never looks at its result. The scripts are text files that a
  scenario may bring (its `Text\script.txt`), which nothing checks; those of the install all
  give a number (`map_center 0` to `3`).
- **Original:** takes the number's local (`[esp+0x1c]` at 0x0049fe41, 0x104 below the entry
  esp) as the index of an entered text (0x00cb8b38, 0x1000 bytes each), copies that text into
  its frame (0x0049fe5b to 0x0049fe7f) and centres the map on each city of that name whose
  tile the screen player has explored (`main_screen_center_on`, 0x0049ff62). The local holds
  what the C runtime's `sscanf` (0x0064addc) leaves in it, which comes from the stack below
  the frame: the tester's states that set the local alone still differ with the fill below
  it, and stop with a fault at 0x0049fe5b where it gives an index far past the texts.
- **Rewrite:** centres nothing.
- **Differs:** whether the map is centred, and on which city.
- **Known:** `game_popup_center_on_city`: states of an empty line (`map-center-number`'s
  edge 2), whose stack below the frame holds the index of an entered text in each dword.

## The map's changed tiles' rectangle

- **Where:** `map_renderer_draw_changed`, 0x004c4c50, the animator's redraw of the tiles on
  the main screen's list to redraw (`map_list`).
- **When:** the list holds a tile and the debug bits don't show everything (the check at
  0x004c4c78). The loop (0x004c4ccf to 0x004c4d9f) joins each tile's rectangle into the
  local at its esp+0x1c (`UnionRect`, 0x004c4d8f), which nothing set before the first.
- **Original:** joins the leftover rectangle with the first tile's, where it isn't empty,
  and copies and fogs the result (`surface_copy_same_rect`, 0x004c4e1d, and
  `map_renderer_draw_fog`, 0x004c4e2f), clipped to the renderer's surface.
- **Rewrite:** starts from an empty rectangle, so the result is the tiles' own.
- **Differs:** the rectangle that is copied to the screen and fogged, so the pixels of the
  screen surface outside the changed tiles, and the row skip and width of the last blit that
  jgl.dll keeps in its statics (0x10070e00, 0x10070e04), which every blit writes before it
  reads them; no game state.
- **Known:** `map_renderer_draw_changed`: the states with a tile on the list and the debug
  bits' 8 clear; the rectangle's 16 bytes at its esp+0x1c and the calls it is passed to. The
  shadow check's (civ3/state/shadow_known.cpp): jgl.dll's two statics.

## A disease of a terrain past the records

- **Where:** `city_disease`, 0x004b45a0.
- **When:** a tile of the city's area has terrain type 14. The TILE record's reader takes the
  terrain's bits unchecked (`tile_read_biq`, 0x005ea1f0) and the editor writes only 0 to 13;
  the bound at 0x004b474c skips only types above the scenario's count of terrains, which the
  TERR reader always makes 14 (`terrains_read`'s resize, civ3/game/biq/terrain.cpp).
- **Original:** asks TERR record 14, past the scenario's 14 (0x004b4768), whether it causes
  disease: that is heap memory past the records' array, nothing a terrain set. Where its
  flag is set, it adds the tile to its count at entry-0x38 + 4 * 14 (0x004b4784), which is
  its own return address (the 14 counts at entry-0x38 that 0x004b45b4 clears), and so returns
  one byte past where its caller goes on.
- **Rewrite:** asks the record as the original does, and counts nothing past the 14.
- **Differs:** where the flag is clear, nothing; where it is set, the original's return goes
  astray, which no game survives.
- **Known:** none needed: a state whose read flag is clear runs both alike, and one whose
  flag is set never runs the original to its end, which fails a tester state ("Reachable
  states", tools/tester/README.md).

## Map dimensions that disagree with the tiles

- **Where:** the BIQ WMAP and TILE readers (0x00596f80 and 0x00596ce0) and the
  SAV WRLD reader (0x005d9580).
- **When:** a scenario supplies an incorrect TILE count, or a scenario or
  save supplies nonpositive dimensions, an odd width, or more tiles than
  the map's 16-bit count can represent.
- **Original:** WMAP loads the dimensions independently of TILE's count.
  The WRLD reader derives its count from the dimensions and hands it to
  the same allocator, which keeps only the low 16 bits. Path searches
  (0x00580540) size their buffers using the stored count and can index them
  using coordinates accepted by the larger dimensions.
- **Rewrite:** the readers require positive dimensions, an even width and
  a representable `(width / 2) * height`. A BIQ map must also supply both
  records for a full map load, with a TILE count equal to that product.
- **Differs:** an inconsistent map triggers the existing scenario or save
  load error.

## Tile terrain IDs past the terrain records

- **Where:** the BIQ TILE record reader (0x005ea1f0) and the SAV TILE record
  reader (0x005d9ba0).
- **When:** either four-bit terrain field in a loaded tile is outside
  the terrain records after upgrading the tile to the current format.
- **Original:** accepts both values as written. Movement cost and other
  terrain queries use them to index the TERR and unit-type arrays. The
  terrain type 14 is reserved for the setter's request to use the base
  terrain. Neither 14 nor 15 names a terrain record.
- **Rewrite:** the tile readers reject IDs outside the terrain records and
  the range from desert through ocean after applying legacy conversions.
  When a map-only BIQ has yet to inherit its rules, the reader uses the
  14-entry limit. The TERR reader expands legacy tables to that size.
- **Differs:** an invalid terrain triggers the existing scenario or save
  load error.

## A city's order of no kind

- **Where:** `city_do_production`, 0x004b9950.
- **When:** the city makes shields (its net above 0) and its order's kind is none of nothing (0),
  an improvement (1) and a unit (2): the switch at 0x004b99f7 to 0x004b99ff goes to 0x004b9a6e
  for every other kind. The game's own code sets only those three (`city_set_production`'s
  callers, civ3/game/city/city_production.cpp), but a save's city record gives the order in its first
  block, which `city_read` (0x004bbed0) reads unchecked.
- **Original:** takes as the order's cost its local at the entry esp-4 (0x004b9a6e), which only
  the improvement's and the unit's cases write (their owner's byte, 0x004b9a09 and 0x004b9a3d),
  so what the stack held there: where the shields toward the order are below it the city keeps
  them, else it gets `city_order_cost`'s (0x004b9a72 to 0x004b9a81).
- **Rewrite:** takes a cost of 0, as for no order.
- **Differs:** the city's shields (0x44), and whether `city_order_cost` is called.
- **Known:** `city_do_production`: the states whose order's kind is 3 (its exact bytes at the
  city's 0x50) and whose run reaches 0x004b9a6e; the city's shields and the calls.

On the native branch, `city_order_cost` (0x004acd70) also returns zero
for these unknown kinds. Its original default returns the city address as
the shield cost. A CITY record can supply this kind through the unchecked
read at 0x004bbed0. The three kinds produced by the game keep their costs.

## An advisor's title past its local

- **Where:** `game_popup_read_directive`, 0x0049f8e0, for a line of a popup's script that
  starts with `advisor`.
- **When:** the directive names one of the six advisors, and the title that joins its name and
  the word after the tabs' names (0x0049f9a6 to 0x0049fa8f: the name, a space and the word, or
  with language 4 a space, the word, `:  ` and the name) is longer than 0x103 letters. The
  names are the labels' `#ADVISORS` lines, which `advisors_load_texts` (0x0049cb60,
  civ3/ui/art/scenario_art.cpp) copies with `lstrcpynA` into buffers of 0x104 bytes: up to 0x103
  letters each, so a title of up to 0x207. The labels' file is the scenario's where it brings
  one (`scenario_resolve`), which nothing else bounds; the install's names are short.
- **Original:** joins the title with `strcat`s into its local at the entry esp-0x104
  (`[esp+30h]` under a frame of 0x134 bytes), so the letters past 0x103 and the NUL land on
  its return address and its argument, then returns through what they made of the return
  address (0x0049fb5a, 0x0049fb7f).
- **Rewrite:** cuts the title to 0x103 letters, which the popup takes as its title.
- **Differs:** the popup's title, and where the original's return goes, which no game
  survives.
- **Known:** none needed: a state whose title fits runs both alike, and one whose title does not
  never runs the original to its end, which fails a tester state ("Reachable states",
  tools/tester/README.md). The tester's long names (`advisor_names_at_global`) are 0x7f letters,
  which fit.

## The culture of a player not started

- **Where:** `game_start_players`, 0x005a0050, the random civilization of a rival with
  culturally linked start locations (`Game::flags`' 0x40, 0x00a5267c): its comparisons of
  culture groups at 0x005a085b (a hotseat game's AIs) and 0x005a0b87 (the others').
- **When:** a player of a random civilization, and before it another player placed with a start
  location and a civilization. The players start, and so get their race, only after every
  choice (`player_start`, its calls from 0x005a0fa0 on), so each placed player's race is still
  the -1 of their reset (`player_start` with -1, 0x005a01bd, before the choices).
- **Original:** indexes the scenario's RACE array with that -1 and compares the culture group
  of the record before the first (0x974 bytes before the array, its group 0x68 bytes before
  it) with the candidate's: whatever the heap left there, the end of the block before the
  array. Where it equals the candidate's group and the two start locations are on one
  landmass, it takes the candidate, and skips the draw of the plain choice that follows. In
  the build without hand-written code that memory holds 19, no group, in a random map's game
  (the golden master's newgame and the world sessions), and 0, the American group, in
  scenariolist's Earth scenario. Players have long reported both: an option that does
  nothing, and one that brings in the Americas' civilizations.
- **Rewrite:** a player without a race has no culture group: the culturally linked choice
  finds none, and its draw and the plain choice's follow, as where the groups differ. The
  option stays as broken as in the original's random-map games; the network game's start
  (0x005a1b20) compares the civilizations chosen in its lobby, as the option was meant to.
- **Differs:** which civilizations the random rivals get, and the C runtime's `rand` from then
  on, one draw more for each rival whose choice the original took by the culture.
- **Reached by:** every new game with culturally linked start locations, the default, and
  rivals of a random civilization. The golden master's scenariolist session turns the option
  off: its game took some rivals by the culture group 0 that the heap of the build without
  hand-written code left before the array, which a build whose heap blocks land elsewhere
  doesn't share.
- **Known:** `game_start_players`' entry, the states whose original reaches a block after a
  match (0x005a086f, a hotseat game's AIs; 0x005a0b9b, the others'): the tester's start world
  gives the record before the first a group of the heap's, which the real starts' reset of
  every race to -1 lets the original compare.

## The message pump's earliest message

- **Where:** jgl.dll's graphsy slot 0x12c, `graphsy_pump_other`, 0x1003d4c0 (the exe's
  `cursor_update`, civ3/engine/window/message_pump.cpp).
- **When:** the queue holds no message of up to 0xff, so that the first `PeekMessageA`
  (0x1003d4ef) writes nothing to the first of the slot's three MSGs, and the one found by
  the second or third (0x1003d506, 0x1003d51d) has the time 0xffffffff: the tick count of a
  session past 49.7 days (`hle::tick_count` starts at 1000000 ms).
- **Original:** it takes the MSG of the earliest time, comparing them unsigned with the
  first one's as the earliest so far (0x1003d539 to 0x1003d550), whose time it set to -1
  and nothing else: the found one's equals it, so it keeps the first, and takes off the
  queue the message of the window and number that the first MSG's leftover stack holds
  (0x1003d560 to 0x1003d570), then handles what that MSG holds.
- **Rewrite:** takes and handles the message found.
- **Differs:** the message taken off the queue and handled, where that state is reached.
- **Known:** the tester's, narrowed to the states whose original ran the second peek
  (0x1003d4f5) and the choice (0x1003d528) but not the choice's replacement (0x1003d545):
  the stubs' calls only. The golden master's sessions are hours long at most.

## The clipboard's copy past its selection

- **Where:** `edit_field_character`, 0x00624b50, a one-line edit field's Ctrl+C and Ctrl+X.
- **When:** a copy or cut of a selection: the field asks `GlobalAlloc` for the selection's
  length and one (0x00624c42), and its `strncpy` (0x00624c89) fills the block but for its
  last byte, the selection's NUL, which nothing writes before `SetClipboardData`
  (0x00624c9b).
- **Original:** the clipboard's text runs to the first 0, so a block whose last byte is not
  0 gives the clipboard that byte as a character after the selection (on Windows, what
  follows the block too, up to a 0); a paste then puts it in the field.
- **Rewrite:** writes the NUL, so the clipboard holds the selection alone.
- **Differs:** the clipboard's text and what a paste of it gives, only where the block's last
  byte is not 0. The rewrite makes no block: it hands the selection, by its length, to
  `platform::clipboard::set` (`edit_field_character`, civ3/ui/controls/edit_field_input.cpp).
- **Known:** `edit_field_character`, where 0x00624c89 ran: the block's last byte, among the 8
  below the tester's heap's next free byte after the run.

## jgl.dll's new blocks

- **Where:** jgl.dll's heap, its four functions on the platform's (jgl/crt.cpp): the bytes of
  a block that nothing of jgl's or the exe's code writes before a read. The heap audit lists
  the guest reads of them (`recompiler-final`'s heap audit), and the code these:
  - a surface's `bits` (+0x24), which only `create` (slot 0x04, 0x10001800) sets, after
    comparing it with the bits asked for where the width and height asked for are the
    surface's, 0 for a new one (0x1000183d); and what reads it through the surface's format
    (slot 0xe4, 0x100026e0) before a `create` sets it;
  - a surface's clip (+0x44), which only `set_clip`, at the end of `create`, sets: what
    slots 0xc8 and 0xcc (0x10002650, 0x10002670) give of a surface whose `create` returned
    early;
  - a surface's colour table (+0xac), which nothing writes, and which `CreateDIBSection`
    (0x100018da) copies into an 8-bit DIB section (`platform::surface::create` in the
    rewrite), whose colours the copies from the surface draw until `set_palette` (slot
    0xec, 0x10001ca0) sets them; after a `create` that makes the DIB section again, until
    a palette of another serial number is set;
  - a palette's entries and its tables (+0x0c to +0x80c), which its constructor
    (0x1003cee0) leaves: what slots 0x10 and 0x20 (0x1003d190, 0x1003d370), its colour table
    for a surface's `set_palette` (0x1003d3a0), its tables (slots 0x18 and 0x1c, 0x1003d410
    and 0x1003d420, which the exe's PCX decoder and the 8-to-16-bit draws read), its
    animation (0x1003d170) and its tables' build after a `set_entries` (0x1003d1d0) of fewer
    than all give before the entries are set;
  - a sprite's pixels (sprite slot 0x04, 0x10007fc0): all of them where it is made without
    pixels to copy, until the exe writes them (an FLC's delta frame writes only what changed),
    and the second half of a 16-bit sprite's, of which its make copies a byte a pixel
    (0x10009f50).
- **When:** each read above where nothing wrote the bytes first. None is in the golden
  master's sessions: the heap audit finds jgl's code reading only a new surface's `bits`, in
  `create`'s comparison of a 0×0 create of 0 bits, and its `colours_serial`, which the
  constructor sets (jgl/surface.cpp), and the heap poison changes no session's hashes or saves
  with jgl's blocks given 0x00 or 0xa5 for 0xcd (`recompiler-final`).
- **Original:** the debug C runtime's heap fills a new block with 0xcd (`_heap_alloc_dbg`,
  0x1004e4be): a surface's bits and clip are 0xcdcdcdcd, an 8-bit DIB section's and a
  palette's colours (205, 205, 205), a palette's table entries and a sprite's pixels 0xcd
  bytes. A 0×0 create of 0xcdcdcdcd bits returns 0, as one of 0 bits does.
- **Rewrite:** jgl's heap gives zeros: bits 0, an empty clip at 0, black, and pixels of 0. A
  0×0 create of other bits than 0 makes the DIB section, which fails at width 0 (exit 4, as
  every other bits than 0xcdcdcdcd does in the original).
- **Differs:** the surface's bits and clip as the exe reads them, the early return of a 0×0
  create of 0xcdcdcdcd bits, and the colours and pixels drawn from those bytes. What only
  compares the bits with depths (the draws' choice of kernel, `create`'s pitch) takes the
  same path for 0 as for 0xcdcdcdcd. graphsy's saved modes (+0x04 and
  +0x98), whose dmSize of 0xcdcd declares no DEVMODEA's size before EnumDisplaySettingsA's
  first write, are none saved in the rewrite until a change of mode saves one, which a change
  back reads alike; and the rewrite makes no LOGPALETTE for the global palette, so those
  differ in nothing.
- **Known:** none: the tester's allocator gives both its runs the same blocks, and the shadow
  check's original of a function calls the hand-written heap as the function does
  (civ3/state/shadow_known.cpp has the constructor's `colours_serial`).

## The replay's new slots for founded cities

- **Where:** `replay_draw_turn`, 0x0058b900, the replay screen's drawing of a turn on its map
  view, which its forward button (`replay_screen_left_up`, 0x0058d1d0) and its play
  (`replay_screen_tick`, 0x0058dbc0) call.
- **When:** an entry of a city founded (kinds 0 and 1) finds no free slot among the tiles'
  (`replay_city_tiles`, which the draw empties first) and their count of tiles
  (`replay_city_tile_count`, 0x00c885c4) has reached their count of slots, as at the first
  city founded in each turn. The draw then grows the slots by ten (`lava_resize`, 0x0058b9cf
  and 0x0058ba89) with the pair at its esp+0x14 or esp+0x1c, 0x10 or 8 below its entry esp,
  which nothing sets.
- **Original:** fills the new slots with the leftover pair. A slot is free where its x is
  below 0. With a negative leftover x, the next cities take the new slots one by one and the
  count of tiles stays at 1, so that from the eleventh city of the turn each is written at
  that count, over a kept city's tile, which a later territory change there then does not
  mark again. With any other, the cities go at the count, which grows, the slots with it, and
  none is written over; but a leftover pair that is a real tile is taken for a city's there,
  after the cities' slots: a territory change at that tile draws a city's mark on it.
- **Rewrite:** fills them with (-1, -1), free, as a razed city's slot is left (0x0058bb4c).
- **Differs:** which slot keeps each founded city's tile, the count of tiles, when the slots
  grow, and so where the heap's later blocks go. On the screen, only where the original's
  leftover pair was a real tile changed in the turn, or the turn founded more than ten cities
  and the leftover x was not negative. The stack poison's 0xa5 fills the slots as the rewrite
  does, and the sessions play the same with it (`recompiler-final`).
- **Known:** the tester's replay worlds give the original's frame the rewrite's pairs
  (tools/tester/crates/gen-files/src/replay.rs, `DRAW_FILLS`), and so do the shadow check's
  frame sets for the original's run of the draw (civ3/state/shadow_known.cpp). In the tests of
  the screen's button and play, the pair is what their earlier calls left there, and a
  `known::ALSO` entry allows the city tiles' slots in the states whose draw grew them
  (tools/tester/crates/gen/src/known/table.rs).

## An INI's number that is no number

- **Where:** `ini_file_profile_int`, 0x00427b00, which `ini_file_read_int` (0x004276a0) calls for
  a unit type's art's INI reader (0x00404ab0): its speeds, VERSION, ShowLaunch, ShowDrop and
  ShowAttackAnimOnce.
- **When:** the key's line is found, but what follows the key is no ` = ` and a number (a line
  `Normal Speed`, `Normal Speed=fast`): `sscanf(line + key's length, " = %d", &value)`
  (0x00427cbc) converts nothing. A unit's INI is a file of the install or of a scenario, which
  nothing checks; the install's have numbers.
- **Original:** returns its local at the entry esp-0x10c (`[esp+14h]` under a frame of 0x120
  bytes), which only that sscanf writes: what the stack held there. `ini_file_read_int` takes
  it for the key's value unless it is -1.
- **Rewrite:** sets the local to the default the call gives (-1, `ini_file_read_int`'s) before
  the sscanf, so the key reads as one it does not find, and the reader takes the key's default.
- **Differs:** the art's Normal and Fast Speed, VERSION and the Show... flags, which decide its
  moves' pace, whether it owns its second FLCs, and how its launches, drops and attacks play.
- **Known:** none needed: the tester's INIs (animations.rs's `ini_text`) give their number keys
  numbers, so no state reaches the unset read.

## The victory status of a player out of the game

- **Where:** the victory status's first page, `victory_status_draw` (0x00545950, its first
  page at 0x00544250): the score row's value of the screen player (0x0054472a), or the
  victory points' row's in a game of victory points (0x0054490e).
- **When:** the scenario's alliances win together (`game_setup_has_alliances` and the GAME
  record's `alliance_victory_type` not 0, 0x00544128 to 0x00544147), and the screen player is
  out of the game, as the end of a game it lost shows the screen (`game_end`): the counts'
  leaders (`victory_status_leaders`, 0x00544100) set its entry to -1 (0x00544116) and give it
  one only for a player in the game (0x0054417b, 0x005441a6).
- **Original:** reads the value of entry -1, the dword below the 37 values in its frame
  (esp+0x140 under its frame of 0x1d8 bytes, the last of its text buffer's 0x100 bytes,
  which only a text of 0xfc letters or more reaches), and draws it as the screen player's.
- **Rewrite:** draws 0, as the row does without the alliances, where the entry is the
  player's own and the values give a player out of the game none (0x00544613 to
  0x00544633).
- **Differs:** the number drawn in the screen player's column of that row.
- **Known:** `victory_status_draw`'s entry: the call log, in the states whose leaders ran
  the alliances' loop (0x00544149) without setting the entry.

## The leaders' names past the last record

- **Where:** `mp_records_take_leaders`, 0x00493e10, which the setup screen and the setup's
  handler call where the scenario has leaders and a human's (0x00484eea, 0x00490d15,
  0x00490ee9 and the others).
- **When:** each time, for the scenario's last LEAD record.
- **Original:** decides whether to take a leader's name and gender into the record of its
  player by the dword 0x70 bytes into the leader's record (0x00493e2e, `[edi+0x64]` from
  the name at 0xc): the next record's `custom_civ_data`. For the last record that is the
  heap past the scenario's array of them, which no record set; where it is not 0, the
  last leader's name (where it has one) and gender go into its player's record.
- **Rewrite:** takes the dword past the last record as 0: the last leader's name and gender
  are not taken.
- **Differs:** the name and the gender of the last leader's player's record (the record of
  the scenario's count of leaders).
- **Known:** `mp_records_take_leaders`: that record's name and gender only.

## An interception's other unit

- **Where:** `mp_play_animations`, 0x0046bf10, the end of a queued animation whose action
  is 6 (0x0046c8a4), which reads the other unit from its local at esp+0x18 (0x0046c8a8)
  and that unit's id at its 0x20 into the message (0x0046c8bf).
- **When:** the entry's unit is played by this machine (its owner is the screen player, or
  on the host an AI's, 0x0046c3f2..0x0046c433), and no look-up of this call has set the
  local: the entry's own play, which looks its other unit up (0x0046c24a..0x0046c27a), is
  skipped where the City View or the advisors are open (0x0046c0f1, 0x0046c103) or the
  unit is nuclear or a cruise missile (0x0046c115, 0x0046c126), and no earlier entry's
  action 3 has looked its unit up (its play, 0x0046c19a and 0x0046c1c3; its end,
  0x0046c651).
- **Original:** reads what its frame held at the local as the other unit, and the dword at
  its 0x20 as that unit's id.
- **Rewrite:** looks the entry's own other unit up (its dword at 0x7226c), as the play
  would have, and sends -1 where there is none.
- **Differs:** the other unit's id in the interception's message (kind 0x49, at 0x34).
- **Not a departure:** where a look-up of the call found no unit of its id, it sets the
  local to 0 (the entry's own, 0x0046c27a; an action 3's, 0x0046c19a and 0x0046c64d), and
  the end's read at 0x20 faults, which ends the game. The rewrite keeps the read
  (civ3/net/battles.cpp). In a game the look-up is of the bomber that the interception's
  message names (`fighter::air_combat`'s action 6, civ3/game/combat/air_combat.cpp), which the
  handler of kind 0x3b queues (0x0046f8b0's case, 0x00470007). The crash needs that
  bomber gone from the unit list before the entry plays; the interception itself removes
  its loser only as the kind 0x49 message is handled (`receive_intercepted`), after the
  end.
- **Known:** `mp_play_animations`: the call log, in the states that ran 0x0046c8a4 and none
  of the look-ups' stores. The tests keep the crash out (gen-moves' `mp_animations_object`):
  a read fault of the original's is inconclusive, so no test compares it.

## A player's context past a short name

- **Where:** the network layer's handler of DirectPlay's messages, 0x0049b9c0, its
  `DPNMSG_CREATE_PLAYER` case (0x0049b8b0; `Session::created`, civ3/net/layer.cpp).
- **When:** a player is created whose name is shorter than three characters (none at
  all included): the case copies the name, narrowed, into its frame up to and with its
  NUL (0x0049b92e..0x0049b946), and where `GetPlayerInfo` gives no name it copies nothing.
- **Original:** sets the player's context to the frame's first dword (0x0049b9aa,
  0x0049b9b0), whose bytes past the NUL hold what the stack held there. The
  `DPNMSG_RECEIVE` case (0x0049bc5f) writes that context into each message the player
  sends, at 0x24 of its head (`MessageHead::label`).
- **Rewrite:** takes the name's first bytes and zeros after them.
- **Differs:** the bytes 0x24 to 0x27 of such a player's messages, which reach a saved
  game only where the poll holds one (`net_queue_add`) and the save keeps it
  (`net_queue_write`, 0x00484420: due past the next two steps, or a unit's move, a unit or
  a city). Nothing reads them, in the game or after a load (`net_queue_read` copies them
  back whole): their one reader is the layer's remark of a received message
  (0x0049b100, `%4s`), which never prints in the remaster (civ3/net/layer.cpp's head).
  The players of `tools/tests/mp-sessions.txt` have names of three letters or more.
- **Known:** none: the handler is no override, the rewrite having replaced DirectPlay,
  so the tester has no original of it to compare.

## A join's connect data shorter than the game's

- **Where:** the network layer's handler of DirectPlay's messages, 0x0049b9c0, its
  `DPNMSG_INDICATE_CONNECT` case (0x0049ba4e; `Session::join_query`,
  civ3/net/layer.cpp).
- **When:** the host is asked to admit a machine whose connect data is 1 to 7 bytes.
  The game's own join always sends the 8 bytes of "Firaxis" with its NUL (0x0049ac69,
  0x0049ac6b; the rewrite's `join`, `globals::str_mp_join_data`), so only a peer that is
  not the game sends such data.
- **Original:** where the data is there and its size is not 0 (0x0049ba71, 0x0049ba78), it
  compares 8 bytes of it with the game's (0x0049ba88), whatever its size: the bytes past
  a shorter data's end are of DirectPlay's buffer, which the sender did not set. It admits
  the machine where all 8 match.
- **Rewrite:** takes data shorter than 8 bytes as not the game's, and refuses it.
- **Differs:** whether that machine joins, and the answer it is given
  (`str_mp_join_welcome` or `str_mp_join_refusal`).
- **Known:** none: the handler is no override, and no session sends such data.

## The setup screen's civilization without leaders

- **Where:** the multiplayer setup screen's settings as texts, `mp_session_draw_settings`
  (0x00488ca0): the civilization of a new network game's row, a host's that is not this
  machine's own while it is not ready (0x00489a97) or the AI's (0x00489e0a).
- **When:** a network game (not hotseat or e-mail, 0x004893e3), not a saved one
  (0x0048940e), without a scenario's human leaders (0x00489aad and 0x00489ab6, 0x00489e11
  and 0x00489e1a), and the record's civilization below the civilizations' count
  (0x00489af9, 0x00489e59).
- **Original:** compares its local at esp+0x18 with -1 (0x00489b18, 0x00489e78) to draw
  the "none" label (label 0x1e0); only the leaders' branch sets the local, to the record's
  civilization (0x00489ac1, 0x00489c1a, 0x00489e25), so without them it is what the stack
  held there.
- **Rewrite:** takes the record's civilization, as the leaders' branch does.
- **Differs:** the row's civilization text: the "none" label, against the civilization's
  name or no text.
- **Known:** the entry of `mp_session_draw_settings` and of the screen's draw that calls it: the
  call log and the screen's text, in the states that reach 0x00489b18 or 0x00489e78 without
  the leaders' branch.

## The Direct IP log line past its frame

- **Where:** `mp_connect_direct`, 0x0047aea0, its line of IPLogfile.txt: `sprintf` of
  "IP is %s, name is %s\n" with the address and the name (0x0047af15) into the 0x100 bytes
  that its `sub esp, 0x100` makes (0x0047aea0), which end at its return address.
- **When:** IPLogfile.txt opens (`fopen` "a+", 0x0047aefb), and the address and the name
  are 239 characters or more together, so that the line and its NUL take more than 0x100
  bytes. The lobby's Direct IP button asks for the address in a field of 259 characters
  (`popup_form_set_text`'s 0x103, 0x00483a07, which the game popup's text slot,
  0x0049f090, passes to `popup_read_script` as the limit it gives `text_field_init`, and
  that the field's `text_field_set_limit` takes) and joins as the player's Net
  Name of conquests.ini; a command line's `+connect` and `+name` give both, of any length
  (`read_switches`, civ3/game/win_main.cpp).
- **Original:** writes the rest of the line over its return address, its arguments and its
  caller's frame, goes on (the log's write, the connect's popup, a retry from the address
  and the name it holds in registers), and its `ret 8` (0x0047af7c, 0x0047af98) returns to
  the address that the line's bytes 0x100 to 0x103 make.
- **Rewrite:** makes its frame as deep as the line, rounded up to dwords, and the calls
  after it below the line; it writes the same line to the log and returns to its caller.
- **Differs:** whether the game goes on after the join, which the original's return to its
  text almost certainly ends; the bytes of its caller's frame that the line overran.
- **Known:** none: the tests' addresses and names are under 239 characters together
  (gen-ui's `mp-join-name` and `mp-address`).

## A new city's order

- **Where:** `city_set_up`, 0x004ae2a0 (`civ3/game/city/city_founding.cpp`), and
  `city_set_production`, 0x004afab0 (`civ3/game/city/city_production.cpp`).
- **When:** a new city is founded (`player_create_city` -> `city_set_up`). Neither
  `city_base_construct` (0x004ac590), `city_construct` (0x0056bd20) nor `city_set_up`
  writes `City::order.id` (`City+0x4c`); `city_set_up` sets only `City::order.type` to
  `City::nothing` (0) before calling `city_ai_set_production` (0x00436fe0), whose first
  step is `city_set_production(city, 0, -1, 0)` (0x00437011). The getters
  `city_get_order` (0x00437e45), `city_order_cost` (0x004acd74) and
  `player_after_new_tech` (0x0055e6bc) also load `City+0x4c` before branching on
  `order.type` (ignoring the id for `City::nothing`).
- **Original:** `city_set_production` compares the requested `(type, id)` with the city's
  current values (0x004afac5) and returns early when both match. For `(0, -1)` on a new
  city, stale heap bytes equal to `-1` make it return early (skipping a mobilized owner's
  tile-yield recompute); otherwise it loads the stale id into `ebx` (0x004afb03, unused
  since `old_type` is 0) and overwrites `City+0x4c` with `-1`, then `ai_set_production`
  sets the chosen order.
- **Rewrite:** `city_set_up` sets `city.order().id() = -2` ("no order yet") alongside
  `city.order().type() = City::nothing`, so nothing reads unset heap bytes and
  `city_set_production(0, -1, 0)` never returns early.
- **Differs:** the four bytes at `City+0x4c` between `city_set_up`'s initialization and
  `city_ai_set_production`'s `set_production` call (visible in tester states where
  `ai_set_production` is a test callback); and in real games, only where stale heap at
  `City+0x4c` held `-1` and the owner was mobilized.
- **Known:** `city_set_up` and `ALSO`'s `city_vtable` entry
  (`tools/tester/crates/gen/src/known/table.rs`): those four bytes (`0x4c`) of the city.

## A new unit's state

- **Where:** `unit_init`, 0x005bb9e0 (`civ3/game/unit/unit_spawn.cpp`), and `unit_set_state`,
  0x005b3040 (`civ3/game/unit/unit_move.cpp`).
- **When:** a new unit is spawned (`player_spawn_unit` -> `unit_init`). Neither
  `unit_base_construct`, `unit_construct` nor `unit_init` writes `Unit::state`
  (`Unit+0x64`) before `unit_init` calls `unit_set_state(u, 0)` (`no_orders`).
- **Original:** `unit_set_state` compares the requested state (`0`) with `Unit+0x64`
  (0x005b304a) and returns early when they match, and later compares `Unit+0x64` with
  `Unit::go_to` (`0x10`, at 0x005b30eb). Where stale heap at `Unit+0x64` happens to be
  `0`, `unit_set_state(0)` returns early, skipping the reset of `u.animation().kind()`
  and `queued_kind()` (note `unit_init` already wrote `goto_x`, `goto_y`, `path_length`,
  `job` and `job_progress`, and the unit's `path[0x100]` bytes reach saves only because
  `set_state` resets `path_length` to 0 without zeroing the path buffer). Where stale
  heap happens to be `0x10` and the unit belongs to `screen_player`, `unit_set_state(0)`
  takes the go-to branch (`main_screen_show_tile`, `animator_run`) and skips the
  animation reset.
- **Rewrite:** `unit_init` sets `u.state() = -1` ("no state yet") before calling
  `unit_set_state(u, 0)`, so nothing reads unset heap bytes, `unit_set_state(0)` never
  returns early and never takes the go-to branch, and `u.state()` ends at `0`.
- **Differs:** only where stale heap at `Unit+0x64` held `0` (whether `u.animation()`
  is reset to idle) or `0x10` for the screen player's unit (whether the go-to branch runs
  during spawn).
- **Known:** none: in the tester `unit_set_state` is a model stub that writes the same
  fields (`goto_x`, `goto_y`, `path_length`, `job_progress`, `job`, `state = 0`) that
  `unit_init` already sets, so both sides end with identical memory.


## Empty replay text

A scenario can supply a wonder with an empty name. The building reader
(0x005dff40) copies the name field from the BIQ. Adding that wonder to a city
(0x004acf40) passes the field's address to the replay log. Replay add
(0x0058b5d0) allocates one byte for the empty string. RPLE write (0x0058aca0)
includes the low half of that allocation's address before the terminating NUL.

On load, RPLE read (0x0058ad10) copies the address fragment into the fresh
entry's null pointer and skips allocating a string when it sees the NUL.
The native reader takes the empty string as no text. The native writer emits
zero for the two address bytes, as it does for an entry with no text.

## A legacy building's flavours

- **Where:** `biq_building_init` (0x005df920), `biq_building_read` (0x005dff40) and
  `biq_building_write` (0x005dfae0) (`civ3/game/biq/building.cpp`).
- **When:** loading a format-0 `.bic` (such as `civ3mod.bic`), whose BLDG records end before
  the `flavours` dword (`Building+0x100`). `biq_building_init` does not initialize `flavours`;
  `biq_building_read` sets `format = 0` and ORs converted old-flavour bits into `flavours`
  (`b.flavours() |= 1u << (bit - 10)`), and `biq_building_write` writes the full dword.
- **Original:** `flavours` retains whatever stale heap bytes were in the BLDG array before
  the OR, and any stale bits stay set in memory and in a re-saved BIQ.
- **Rewrite:** `biq_building_init` initializes `b.flavours() = 0`, so legacy buildings start
  with no flavours before conversion.
- **Differs:** the `flavours` dword of a format-0 building when stale heap memory was nonzero.
- **Known:** none; native builds have zero-filled heap and the rule test (`test_write_rules`)
  expects `0` for unset flavours.

## A legacy terrain's upper flags and landmark tail

- **Where:** `terrain_construct` (0x005e8af0), `terrain_default_landmark` (0x005e8e30),
  `terrain_read` (0x005e9300) and `terrain_write` (0x005e8ef0) (`civ3/game/biq/terrain.cpp`).
- **When:** loading a legacy `.bic` (such as `civ3mod.bic`) whose TERR records end before the
  landmark fields and flags, then saving the scenario rules. `terrain_construct` originally
  cleared only the low four bits of `Terrain::flags` (`flags &= ~0xf`) and left landmark fields unset; `terrain_default_landmark` copied
  `name_size - 1` (31) bytes into 32-byte `landmark_name` and `landmark_civilopedia_entry`
  buffers without writing byte 31, and `terrain_read` updated only the low bits of `flags`.
- **Original:** upper bits of `Terrain::flags` and byte 31 of defaulted landmark strings carry
  stale heap bytes into memory and written TERR records.
- **Rewrite:** `terrain_construct` zeroes `flags` and all landmark fields, so legacy reloads
  and BIQ writes never read or emit unset heap bytes.
- **Differs:** only the unread upper bits of `Terrain::flags` and trailing byte 31 of
  defaulted landmark strings when stale heap memory was nonzero.
- **Known:** none; no game code reads the upper bits of `Terrain::flags` or past the NUL
  terminator of landmark strings.

## A map message's wait in a masked drain (#273)

- **Where:** `map_message_show` (0x004d7810, `civ3/ui/main/map_messages.cpp`), its loop
  on the message's `waiting` flag when its caller asks it to wait.
- **When:** a map message that waits is shown while `engine_pump_mask` (0x00cc3afc) is
  set. The diplomacy screen's frame (`diplomacy_form_show_drawn`, 0x0051b270, vtable
  `+0x118`) drains the queue with `pump_messages_idle` (0x00626860), which sets the mask
  to 0x3f, and the click on "Will you accept this deal?" is handled inside that drain. A
  deal that gives a city (`apply_trade` → `apply_deal_item` → `capture_city` →
  `capture_citizens`) whose citizens of the new owner then stop resisting
  (`citizen_set_resisting`, 0x004ac000, `civ3/game/city/city_capture.cpp`) shows
  "RESISTANCEENDS" with a wait for the last of them. `saves/trade_freeze.SAV` reaches it.
- **Original:** the loop waits for the message's one-second timer
  (`map_message_first_second`, 0x004ee500) to clear `waiting`, but the timer dispatch
  (`engine_sink_timer`, 0x00630620) drops every tick while the mask is set. Only the end
  of a drain clears it (`drain` in `civ3/engine/window/message_pump.cpp`), and the one
  that set it is below the loop on the stack, so the wait ends only if something handled
  in the loop runs another drain. Nothing can:
  - The loop discards keys each round (`pump_discard_keys`), and the mouse reaches only
    the modal diplomacy screen and the windows it opens (`window_at_pointer`).
  - Those are its popups, the advisors (its advisor's head and words), the advisors'
    tabs, and the Civilopedia; none of them runs a drain. The foreign advisor's double
    click refuses a second diplomacy screen while one is open
    (`foreign_advisor_on_double`, `civ3/ui/advisors/advisor_foreign.cpp`), and
    `box_advisors` runs the diplomacy screen again without its loop (flag 2).
  - Every other drain is run at a game's start or load, in the turn loop, on the end of
    the game's screens, by unit animations, the spaceship screen, saving, or the main
    screen's buttons, keys, and menus, none of which the mouse reaches here.

  Played without the departure, a trip to the foreign advisor and back draws the
  diplomacy screen again, but the game stays in the wait. The game hangs: it never
  takes input on the map again.
- **Rewrite:** keeps the loop, and once the first second has passed while the mask is
  set, calls `map_message_first_second` as the dropped tick would have. The wait lasts
  as an unmasked one does, and input during it is handled as in the original.
- **Differs:** whether the game goes on after the deal; the message's timer is set
  again for the rest of its time from that call, where the original sets nothing.
- **Known:** none; the golden session `tradefreeze` plays the deal.

## Window messages nothing sends

- **Where:** jgl.dll's window procedure, 0x1003c730, and its pumps; the exe's file
  browser set-up, 0x00628db0, and list box, 0x00618af0.
- **When:** never. The platform's window (platform/include/platform/window.h) has typed
  events for what the host does send: keys, characters, the mouse, painting, the size and
  activation, the engine timers' ticks, queued timers, display changes and closes.
- **Original:** the window procedure also handles messages that only Windows or other
  programs send:
  - `WM_NCHITTEST` to the event sink's slot 0x08 (0x1003cde0), the frame part at the point;
  - `WM_COPYDATA` to the copy callback at 0x10070f38 (0x1003cec0), which the constructor
    clears (0x1003c720) and nothing sets, so it answers 0;
  - `WM_QUERYNEWPALETTE` and `WM_PALETTECHANGED` (0x1003cc50), which realize the
    palette, a change of no pixel of the 16-bit display;
  - `WM_POWERBROADCAST`'s suspend query, denied, and `WM_SYSCOMMAND`'s screen saver and
    monitor power-off, refused;
  - `WM_TIMER` without a callback, the sink's timer slot with no timer (the engine's
    window timers all have callbacks);
  - `WM_NCCREATE`, `WM_CREATE`, `WM_MOVE`, `WM_SHOWWINDOW`, `WM_ACTIVATEAPP`,
    `WM_SETFOCUS` and `WM_DESTROY`, which go to `DefWindowProc` untouched (only
    `WM_SIZE` and `WM_ACTIVATE` of the creation and show reach the sink, as the size
    and activate events still do).

  Graphsy slot 0x128 (0x1003d450) gives the old network layer's message 0x402 to the
  sink's slot 0x34, which nothing posts. The file browser makes a hidden `LISTBOX`
  window (0x00628db0) that it only keeps at +0x34b8 and destroys, and fails where it
  cannot be made; the list box calls `ReleaseCapture` (0x00618af0) where the game never
  captured the mouse; the edit field beeps (`MessageBeep`) at a refused edit; and the
  primary button's test (0x00604570) flips the left button's state where the system's
  buttons are swapped (`SM_SWAPBUTTON`), which the host never reports.
- **Rewrite:** leaves these out: the handlers, the list box window (the field stays 0),
  the capture's release, the beep, and the swap.
- **Differs:** nothing the game sees; the sink's hit-test and network slots stay in its
  vtable, uncalled.

## The AMB sound's name past its frame

- **Where:** `sound_amb_load`, slot 0x10 of the AMB sound's vtable (0x00670fe0), its copy of
  the path into 0x100 bytes of its frame, kept there across the unload that can free the
  caller's string.
- **When:** a unit's AMB path of 0x100 characters or more. The paths come from the art
  loader's resolved names (`Scenario::found`, 0x104 bytes), so they reach 0x103.
- **Original:** `strcpy` writes the rest of the path and its NUL over the frame above the
  copy.
- **Rewrite:** copies into 0x104 bytes, which hold any resolved path.
- **Differs:** the bytes of the original's frame past the copy; the sound loads the same file.
- **Known:** none: the install's and the tests' AMB paths are far shorter.

## An AMB missing a MIDI track header

- **Where:** `sound.dll`'s MIDI reader at 0x1001e110, reached from the AMB
  loader at 0x10004200.
- **When:** the MIDI header declares more tracks than the AMB file contains.
- **Original:** ignores the byte count from `mmioRead`. Leftover or unset
  track length bytes decide the allocation size, and the sequencer may use
  bytes the file did not supply.
- **Rewrite:** keeps tracks with readable headers and returns 0x12 if the
  first declared track's header is incomplete.
- **Differs:** which tracks play and whether the file loads.

## jgl.dll's font path past its frame

- **Where:** jgl.dll's `Font::load`, slot 0x04 (0x1003c3e0), the current folder, `\` and
  the file's name built in 0x104 bytes of its frame.
- **When:** the current folder is about 0xfa characters or more (the only file is
  `LSANS.TTF`, civ3/game/install.cpp). The platform's current folder is at most 0x102
  characters (platform/io/src/file.rs).
- **Original:** writes the rest of the path over its frame.
- **Rewrite:** gives the platform the whole path, built as a host string.
- **Differs:** the bytes of the original's frame past the path; the same font loads.
- **Known:** none: the tests' current folder is short.

## A network save's path past its frame

- **Where:** `mp_handle_message`, 0x0046f8b0, a saved game's message (0x29): the current
  folder, `\Saves\` and the message's name (0x100 bytes) in 0x104 bytes of its frame.
- **When:** the folder and the name are over 0x103 characters together.
- **Original:** runs on over the governor's production array, 0x78 bytes above it, which
  this case leaves unused, and past that over its caller's frame.
- **Rewrite:** gives the path room for the longest folder (0x103 characters), `\Saves\` and
  the whole name, so the same full path reaches the save.
- **Differs:** the unused array's bytes and, past them, the caller's frame, in the original's
  memory.
- **Known:** none: the tests' folders and names are short.

## The search path's strings past their last

- **Where:** `search_path_set_folder` and `search_path_find` (civ3/engine/files.cpp), the
  search strings at 0x00ccc4f0: the last folder, the scenario folder, the buffer a name is
  tried in and the base folder, 0x100 bytes each. The rewrite keeps them in one buffer of 0x400
  bytes, so a string that runs past its 0x100 bytes goes on into the next as in the original.
- **When:** a string that runs past the base folder's end: a scenario folder and a name, or
  the buffer's run-on and a name, of over 0x400 bytes from the last folder's start.
- **Original:** its inlined `strcat` writes on into 0x00ccc8f0 and after. A path that long
  is over 0x100 bytes from the base folder's start and over 0x200 from the buffer's, past
  the 259 characters that Windows' file calls take, so a lookup along it finds nothing.
- **Rewrite:** stops each copy at the strings' end. A lookup whose path does not fit, or that
  copies from a string already running to that end, finds nothing.
- **Differs:** the memory past the strings, which nothing reads. A later copy from a string
  that runs past their end reads its rest from there in the original, so the strings' bytes
  can differ after it, but no lookup through such a string finds a file in either game.
- **Known:** the original's bytes past the strings have no determinate content to reproduce:
  no global the rewrite models lies at 0x00ccc8f0 to 0x00ccc9f3 and nothing reads it. No
  stock input reaches it: the install's search folders and file names are short.

## A received scenario's log line past its frame

- **Where:** `mp_receive_scenario_file`, 0x004938d0, its log line "Scenario: " and the
  scenario's file (0x104 bytes) in 0x104 bytes of its frame.
- **When:** the scenario's file name is over about 0xf8 characters.
- **Original:** writes the rest of the line over its frame.
- **Rewrite:** cuts the line to its 0x104 bytes.
- **Differs:** the line's end in the set-up's chat, and the original's frame past the line.
- **Known:** no stock input reaches it: the host sends its own scenario's file, a path
  under the install's folder.

## A resynchronisation's save path past its frame

- **Where:** `mp_check_draws`, 0x0046f020, the host's save before a resynchronisation: the
  current folder, `\` and the save's name in 0x104 bytes of its frame (0x0046f02e).
- **When:** the current folder is over about 0xee characters.
- **Original:** writes the rest of the path over the popup above it in its frame, before
  the popup is made, and saves to the whole path.
- **Rewrite:** gives the path room for the longest folder (0x103 characters), `\` and
  `Saves\resynch.sav`.
- **Differs:** the popup's bytes in the original's frame that its constructor leaves.
- **Known:** no stock input reaches it: the platform's current folder is the game's own,
  short folder.

## A text file's found path past its field

- **Where:** `text_reader_open` (civ3/engine/files.cpp), the path the search found
  copied into the reader's `path`, 0x104 bytes at 0x108.
- **When:** the search string it found the file in runs past 0x103 characters (a folder
  and a name over 0x103 characters together). Windows opens no file by a path over 259
  characters, so in the original the open fails first; only the rewrite's platform, which
  has no such limit, opens one.
- **Original:** `strcpy` would write on over the reader's `next`, `stream`, `line` and
  `field` pointers.
- **Rewrite:** cuts the path to its field.
- **Differs:** nothing: nothing reads the field.
- **Known:** none needed: no stock input reaches it, as the install's folders and file
  names are short.

## The scenario finder's candidates past MAX_PATH

- **Where:** `paths_scenario_find_folder`, 0x00597fe0.
- **When:** a scenario file whose name is longer than MAX_PATH less the Play the World
  folder (`C:\Civ3\civ3PTW\`, 16 bytes) and "Scenarios\" (10 bytes): the finder tries the
  file in "Scenarios\" of each install folder.
- **Original:** strcpys each candidate into a MAX_PATH buffer of its frame, which a longer one
  runs past.
- **Rewrite:** the buffer holds the longest candidate, so nothing past it is written.
- **Differs:** nothing the game keeps; the original's overwritten frame.
- **Known:** none needed; no stock file name is that long.

## The custom music path past MAX_PATH

- **Where:** `map_music_custom`, the custom map music's list (music.txt).
- **When:** a line of music.txt longer than 0xf6 bytes, with "sounds\build\" before it.
- **Original:** strcpys the path into a MAX_PATH buffer of its frame, which a longer one runs
  past.
- **Rewrite:** the buffer holds "sounds\build\" and the longest line `fgets` reads.
- **Differs:** nothing the game keeps; the original's overwritten frame.
- **Known:** none needed; the install has no music.txt.

## A high score's name past its buffer

- **Where:** `high_scores_read`, 0x00540820, its `fscanf("%s ...")`.
- **When:** a word of 0x104 bytes or more where a name goes in the high scores file.
- **Original:** reads the word into a 0x104-byte buffer of its stack frame, past its end, over
  the frame's other locals and saved registers.
- **Rewrite:** keeps the word's first 0x103 bytes and reads the rest of it without keeping
  it, so the numbers after it are read as after a shorter name.
- **Differs:** the name, and the original's frame past its buffer. A name of 0x100 bytes or
  more then fills the score's name without a NUL, in both games, and the list's insert
  (`HighScoreList::insert`) strcpys it on into the numbers after it to their first zero
  byte, which it then writes again; the rewrite copies the whole field, which is the same
  but where none of the race, score, difficulty, victory and won has a zero byte. There the
  original's copy runs on into `next`, and past the node where that is no null.
- **Known:** none needed; the game writes each name from a leader's name of at most 0x27
  bytes, so only an edited file reaches it. What the bytes overwrite is the stack frame, whose
  content past the buffer is no state of the game.

## A campaign entry's last name past the entry

- **Where:** the campaign entry's assignment (`campaign_entry_vtable`'s records,
  `civ3/game/save/campaign_entries.cpp`), its strcpy of the difficulty name.
- **When:** a source entry whose difficulty name fills its 0x104 bytes without a NUL, as only
  an edited campaign record file holds. The names before it run on into the entry's own
  fields, which the rewrite copies as the original does.
- **Original:** copies on past the entry's end, reading and writing the heap beside the two
  entries until a NUL.
- **Rewrite:** stops the copy at the entry's end: the name is the source's 0x104 bytes
  without a NUL, as the entries' copy constructor copies it.
- **Differs:** the heap beside the entry, in the original's memory.
- **Known:** none needed; the game writes each name with its NUL. The bytes past the entry are
  the heap block's neighbour, whose content depends on the allocator's history rather than on
  the game.

## The strike animation's INI path past MAX_PATH

- **Where:** `animate_strike`, 0x005ca860, its call of `animation_path`.
- **When:** the unit's folder line in the unit icons' file (`text\PediaIcons.txt`) longer
  than 0x7a bytes: the INI's path is Art\Units\, the folder, \, the folder again and .INI.
  A line is up to 0x1fe bytes (`TextReader::line_max`, fgets's limit).
- **Original:** strcpys and strcats the path into a MAX_PATH buffer of its frame, which a
  longer one runs past.
- **Rewrite:** the buffer holds the longest path two such lines make.
- **Differs:** nothing the game keeps; the original's overwritten frame.
- **Known:** none needed; the stock folders are short names.

## The diplomacy chat past its buffers

- **Where:** `diplomacy_form_send_chat`, 0x0051c590.
- **When:** a chat line of 0x100 characters or more sent from the diplomacy screen, whose
  field takes up to 0x104 (`screens_start_up`'s `text_field_set_limit(chat, 0x104)`).
- **Original:** strcpys the field's text into a 0x104-byte copy in its frame, whose NUL a
  0x104-character line puts a byte past it, then the copy into the message's 0x100-byte text,
  the last field of the 0x134-byte message in its frame, up to five bytes past its end.
- **Rewrite:** the copy holds 0x105 bytes and the message has five spare bytes after it, so
  nothing past them is written; the message sent is the same 0x134 bytes.
- **Differs:** nothing the game keeps; the original's overwritten frame.
- **Known:** none needed.

## A Net Name past the lobby's nick

- **Where:** each read of conquests.ini's Net Name: the lobby's run (`mp_lobby_run`,
  0x0047f3e0), its GameSpy connect (`mp_lobby_connect_gamespy`, 0x0047ede0), its Host and
  Join buttons (0x00481b30, 0x00482110), its Direct IP button, and the front end's hotseat
  and e-mail games (`game_start`).
- **When:** a Net Name of 0x20 bytes or more in conquests.ini, of which the profile read gives
  up to 0xff bytes.
- **Original:** the lobby strcpys it into `MpLobby::nick` (0x20 bytes at 0x1417c4), on
  through the lobby's numbers after it (the selected game, the chat's ring and scroll bars, the
  sort) and from 0x54 bytes into the Direct IP button's sprites at 0x141818: their vtables
  and pointers, which the original then calls and follows. Hosting and joining take it as
  the player's name, and hosting makes the session's name from it ("The hosted session's
  name past its buffer").
- **Rewrite:** cuts the Net Name to 0x1f bytes, the most the nick holds, as each read takes
  it (`read_net_name`, civ3/ui/mp/mp_lobby.cpp).
- **Differs:** the player's name, the nick, the hosted game's name, and conquests.ini's Net
  Name, which the lobby's GameSpy connect writes back from the nick; the lobby's numbers and
  sprites, which the original overwrites.
- **Known:** none needed; the game writes the Net Name from its nick popups, which take at
  most 0x16 characters, so only an edited conquests.ini reaches it.

## The hosted session's name past its buffer

- **Where:** `mp_lobby_host`, 0x00481b30, and the front end's hotseat and e-mail games
  (`game_start`'s session, label 0x94 after the name), which make the Net Name and the
  label "'s Game" in a 0x104-byte buffer of their frames; and the copy into the session
  address (`mp_session_address_copy`, 0x100 bytes) that they and the lobby's Join and Direct
  IP buttons make.
- **When:** a name and label over 0x103 bytes together, which with the Net Name cut ("A Net
  Name past the lobby's nick") only a hand-edited labels.txt makes; or a name or address of
  0x100 bytes or more copied into the session address.
- **Original:** strcats the label past the frame's buffer, and strcpys the name on past the
  session address into the set-up's fields after it: the difficulty, the limits and the
  version.
- **Rewrite:** cuts the name to the frame's buffer, and the copy to the session address.
- **Differs:** the session's name; the original's frame, and the set-up's fields after the
  address, which the original overwrites.
- **Known:** none needed; the install's labels make each name far shorter than its buffer.

## A renamed leader past its frame

- **Where:** `mp_session_name_leader`'s rename of a leader whose name another machine's
  player has (civ3/ui/mp/mp_setup_pickers.cpp): the name and "_1" into 0x104 bytes of its
  frame, then strcpy back into the record's name.
- **When:** a name of 0x102 or 0x103 bytes, which the network layer carries (names of up to
  0x104 bytes, `session_add_player`), that another machine's player has too.
- **Original:** writes the last bytes and the NUL past its buffer into its frame, then copies
  the whole name back, whose last bytes run from the record's name into formal_name.
- **Rewrite:** has room for the name and "_1"; the copy back writes the bytes past the name
  into formal_name, as the original's does.
- **Differs:** the original's frame past its buffer.
- **Known:** none needed; the game's own name fields hold far shorter names.

## Label texts past their buffers

- **Where:** texts the interface builds from labels.txt and scenario texts into buffers of a
  fixed size:
  - the City Screen's art load (`city_form_load_art`): the last line of labels.txt's section,
    read up to 0x3ff bytes, into a 0x104-byte buffer of its frame, which it then keeps a copy
    of;
  - the production list's row text (`city_form_draw_production_text`, 0x004237c0): the order's
    name and turns into a 0x100-byte buffer of its frame;
  - the diplomacy screen's deal text (`diplomacy_form_param_offers`, 0x0050ea80): up to six
    items' names and their separators into a 0x100-byte buffer of its frame;
  - the network setup's scenario line (`mp_session_load_scenario`, 0x00493b40): the label,
    ": " and the scenario's file name into a 0x104-byte buffer of its frame;
  - the advisors' tab tip (`advisors_hover_tabs`) and the domestic advisor's lines: labels
    and numbers into 0x104-byte buffers of their frames.
- **When:** an edited labels.txt or scenario whose texts make one of these longer than its
  buffer.
- **Original:** strcpys or strcats past the buffer, into its frame.
- **Rewrite:** cuts each text to its buffer. The diplomacy screen makes no more items once its
  text is full, as none of them would change it.
- **Differs:** the texts' ends where they are shown or kept, and the original's frames past
  the buffers.
- **Known:** none needed; the install's labels and scenario names make each of these far
  shorter than its buffer.

## A civilopedia text past its entry's numbers

- **Where:** the civilopedia's entries (`civilopedia_read`'s concepts, records and icons, and
  `civilopedia_section_construct`): each strcpys its texts into 0x40-byte fields of the entry
  and cuts them at 0x3f.
- **When:** a text of 0x40 bytes or more from Civilopedia.txt, PediaIcons.txt or labels.txt,
  which the reader takes up to 0x3ff bytes a line.
- **Original:** the copy runs on through the entry's texts and numbers after the field (its
  kind and record among them), and from 0x110 bytes into its line arrays' pointers at 0x114
  and on, which the original then follows as addresses. The cut at 0x3f then ends the field.
- **Rewrite:** copies the text cut to the field (`CivilopediaEntry::copy_text`), which the cut
  at 0x3f leaves as the original's.
- **Differs:** the entry's other texts and numbers, which the original overwrites with the
  text's bytes, and its pointers.
- **Known:** none needed; the install's concept titles, icon paths and labels are far shorter
  than 0x40 bytes.

## The map renderer's terrain names past the nine

- **Where:** `MapRenderer::MapRenderer`, 0x004c2980, the scenario's map's renderer.
- **When:** every construction of the renderer (the scenario's static constructor).
- **Original:** empties 81 terrain names 0x104 bytes apart from 0x3570 where the renderer
  has nine, so it writes a 0 byte every 0x104 bytes from the city's field (0x3e94) on, into
  the sprites made before it: the city, the sprites' pointers and sizes it meets are 0
  already, it clears the low byte of seven sprites' flags, and the low byte of seven other
  sprites' vtable words (14 of the flood plains', 63 of the fog's, 15, 80, 145 and 210 of
  the railroads' and 3 of the roads').
- **Rewrite:** empties the nine names and clears the seven flags' low bytes by name; it does
  not write into the seven sprites' vtable words, which are no field of its objects.
- **Differs:** the seven vtable words' low bytes in the original's memory. No call goes
  through them and no value the game keeps reads them.

## A loaded network game's eighth slot

- **Where:** the set-up's choice of a loaded game, `MpSetupSlot::choice_changed`'s loop
  over the players' slots (civ3/ui/mp/mp_setup_pickers.cpp).
- **When:** a game loaded in the network set-up whose eighth player is an AI's or another
  machine's.
- **Original:** shows each slot's kind in the next slot's picker, so the last select runs
  on the chat field past the slots: it writes the kind (2 or 4) into the field's mouse-move
  sound, `event_hooks[2]`, then finds the messages' bar's up arrow's `input_callbacks[3]`
  none and returns. The field's next mouse move plays a sound at that address and crashes.
- **Rewrite:** shows each slot's kind in its own picker.
- **Differs:** only the crash. `fill_players` chooses every slot's picker again from its
  record before the choice returns, and nothing reads the pickers in between. Where the
  eighth slot is open, the original writes 0 over the field's sound, which is 0 already
  (`window_hook_defaults` gives windows no mouse-move sound), so nothing differs there.

## A resolved path past the scenario's found

- **Where:** the scenario's resolver (`Scenario::resolve`, 0x00598580,
  civ3/game/map/paths.cpp), its strcpy of each candidate path, a folder and the file's name,
  into `found` (0x104 bytes at 0x743).
- **When:** a candidate of 260 characters or more. A scenario whose file name, `.biq`
  included, is about 246 characters or more in `Conquests\Scenarios` (238 in `Scenarios`, 230
  in `civ3PTW\Scenarios`) makes one with the first art file it resolves,
  `Art\Units\Palettes\ntp00.pcx`; so do a hand-edited search folder, text-file line, or
  saved game's scenario folder that long.
- **Original:** the copy runs on past `pad4` into `sections_loaded` and, from 0x119
  characters, into the counts after it (`default_citizen`, `building_count` and on), which
  the game then reads. Windows' file calls refuse a path that long, so the test of it finds
  nothing and the resolver tries the next folder.
- **Rewrite:** cuts the path to `found` and takes it as not found, without the test.
- **Differs:** `sections_loaded` and the counts after it, which the original overwrites with
  the path's bytes.
- **Known:** none needed: no golden session plays a scenario with a name that long. The
  rule test `scenario_resolve` covers the rewrite's side.

## A custom leader's text past hotseat_accepted

- **Where:** `Player::copy_custom_text` (civ3/game/player/player_names.cpp), the setups'
  strcpy of a player record's texts (0x104 bytes each) into the player's custom leader
  fields, which runs on through the player's fields after them as far as
  `hotseat_accepted`, as the rewrite writes out.
- **When:** a record's text that runs past the end of `hotseat_accepted` (0x1204). Only a
  crafted network record, which the setup takes whole from another machine (`take_player`),
  holds one, such as an adjective of 0x80 bytes or more without a NUL. The game's own
  records' texts fit: a name of at most 0x104 bytes, the others at most 0x17 characters.
- **Original:** writes on into the player's `password` and the fields after it.
- **Rewrite:** stops at the end of `hotseat_accepted`.
- **Differs:** the player's password and the fields after it, which the original overwrites.
- **Known:** none needed: no machine running the game sends such a record.

## A hotseat row's number without leaders

- **Where:** `MpSession::on_left_up` (0x0048cf2f to 0x0048cf58, the read at 0x0048d0f2) and
  `MpSession::on_right_up` (the read at 0x0048db34), civ3/ui/mp/mp_setup_input.cpp.
- **When:** a hotseat or e-mail game's set-up, not from a save, whose scenario has no LEAD
  records (the default rules), and a left or right click on the strip just left of an AI's
  or an added person's row (x 370 to 392; the second row at (376, 167) on a 1024x768
  screen). The handler lets the click through for every hotseat or e-mail game. The Steam
  release has the same check (0x004916f8 to 0x00491721).
- **Original:** steps the row's number and reads its civilization from the scenario's
  leaders, a null array here, and faults (a left click at 0x130, a right click at 0x58).
- **Rewrite:** ignores the click, where the scenario's leaders are null and the screen is
  not from a save. No number is drawn on the strip there.
- **Differs:** only the crash. It happens in the set-up, before any game exists, so no game
  state or save depends on it.

## A high score's name read past its numbers

- **Where:** `HallOfFame::draw_table` (0x005401e0) and `hall_of_fame::order_name` /
  `order_name_reverse` (0x00541360, 0x00541410), `civ3/ui/screens/hall_of_fame_screen.cpp`.
- **When:** an edited `HighScores.cv3` gives a word of 0x100 bytes or more (filling
  `HighScore::name` without a NUL), none of `race`, `score`, `difficulty`, `victory` and `won`
  has a zero byte, and `next` is non-null.
- **Original:** reads `name` as a C string on through the five numbers after it, then into
  `next`'s pointer bytes and (where none of those is zero) past the node into the heap beside
  it.
- **Rewrite:** reads `name` and the five numbers after it by name (`HighScore::name_text`,
  using `TextRead`) and stops at the end of `won`.
- **Differs:** the tail of the drawn name and the name column's sort order where none of `name`
  through `won` has a zero byte and `next` is non-null. Those bytes come from `next`'s heap
  address and heap memory beside the node, which have no determinate content.

## The Hall of Fame sort's text buffers

- **Where:** `hall_of_fame::order_name` (0x00541360), `order_name_reverse` (0x00541410),
  `order_civilization` (0x005414c0), `order_civilization_reverse` (0x005415b0),
  `order_victory` (0x005416a0) and `order_victory_reverse` (0x00541790),
  `civ3/ui/screens/hall_of_fame_screen.cpp`.
- **When:** sorting the Hall of Fame by name, civilization or victory when a compared text
  expands through `spell_out_umlauts` (0x004cb770) to 0x48 bytes or more (such as an edited
  `HighScores.cv3` name of 0x48 bytes or more, or a hand-edited label or civilization name).
- **Original:** `spell_out_umlauts` writes into two 0x48-byte stack buffers (`[esp+0x48]` and
  `[esp+0x00]` in a 0x90-byte frame), overflowing the second into the first and the first over
  saved registers and the return address.
- **Rewrite:** sizes both buffers to hold the whole expanded text and compares them in full.
- **Differs:** the sort order and whether the game crashes; the original overwrites its stack
  frame.

## A campaign entry's text read past the entry

- **Where:** `CampaignScreen::draw_table` (0x004aa390, `civ3/ui/screens/campaign_screen.cpp`),
  `CampaignRecord::add` (0x004a97a0, `civ3/game/save/hall_of_fame.cpp`) and
  `CampaignRecord::create` (0x004a9050, `civ3/game/save/hall_of_fame.cpp`).
- **When:** an edited `CampaignRecord.hof` holds an entry whose `difficulty_name` fills its
  0x104 bytes without a NUL, or whose `name` or `civilization_name` has no zero byte anywhere
  in the following members before the entry's end.
- **Original:** reads on past the entry's end (`+0x348`) into the next entry in the vector
  (starting at its vtable word) or the heap beside the allocation until a zero byte.
- **Rewrite:** reads across the entry's named members up to the end of `difficulty_name`
  (`CampaignEntry::{name,civilization_name,difficulty_name}_text`, using `TextRead`) and stops
  at the entry's end.
- **Differs:** the tail of the drawn or compared text past the entry's end; what lies past the
  entry in the original is the next entry's vtable or heap memory, which has no determinate
  content.

## The Civilopedia's 677-px backgrounds

- **Where:** `Civilopedia::show`, 0x004ccf10, `civ3/ui/civilopedia/civilopedia.cpp`.
- **When:** opening the Civilopedia, which loads its eight 677×734 (`0x2a5 × 0x2de`)
  background crops from `civilopediaBackground.pcx` and `civilopediaA.pcx`–`civilopediaG.pcx`
  onto a 677×734 window surface.
- **Original:** loads each background through `Sprite::copy_surface` → `Sprite::from_surface`
  (0x005f7f90), which rounds odd widths greater than 1 down to even (`677 → 676`), dropping the
  rightmost border column of the artwork. Because the 677-px window surface is pre-filled with
  the RGB555 magenta colour key (`0x7C1F`) and copied to the screen opaquely, its last column
  stays magenta (`x = 848` at 1024×768).
- **Rewrite:** captures those eight backgrounds directly via `Sprite::capture8` at their full
  677×734 width (keeping `Sprite::from_surface`'s odd-width rounding unchanged elsewhere, where
  assets such as the 73-px `exitBox-background.pcx` placed at `x = 952` rely on it).
- **Differs:** the Civilopedia's background sprites are 677 px wide instead of 676 px, drawing
  the artwork's right frame border in place of the 1-px magenta strip. No game rules, RNG, or
  saves depend on it (#18).
