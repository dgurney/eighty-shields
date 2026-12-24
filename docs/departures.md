# Departures from the original

Deliberate differences from `Civ3Conquests.exe`, `jgl.dll`, and `sound.dll`.
Anything else that differs from the original is a bug. Platform-level
replacements for presentation, audio, Bink movies, and OpenGL line drawing are
documented in `docs/presentation.md`, `docs/audio.md`, `docs/movies.md`, and
`docs/opengl.md`.

## Gameplay, UI, and rendering fixes

- **Saving a game.** EightyShields writes the complete save to a temporary
  file in the same folder and atomically renames it into place. A failed
  write or rename leaves the previous save intact. The Save dialog reports
  the failure. Only a successful save updates Latest Save or retires an
  older autosave. **Show save messages** in Remaster Settings shows a
  confirmation on the map for two seconds after each successful manual
  save or autosave.
  The original truncates the destination before saving.
- **Foreign Advisor.** The original places the More Civs menu at fixed
  screen coordinates. When the advisor is centred on a larger screen, the
  menu now opens below the button, or at the pointer when you Shift-right-click
  a leader.
- **Jaimo Easter egg.** From 2003 onward, map generation still unpacks
  `Civ3XInf.dat` into `Extras/Jaimo.zip` when the folder exists and the
  archive is missing. Without the folder, the original decompresses the
  file on every map and discards it. We skip that work and leave the
  source file in place if decompression fails.
- **Mute on focus loss.** This option silences the game while its window
  is out of focus. Playback continues, and the player's volume and mute
  settings stay in effect. Remaster Settings hides it on iOS and iPadOS.
- **Browser build.** Multiplayer shows an in-game notice because browsers
  lack UDP sockets. The game's file picker uses the browser's own saved
  games. The first input enables sound if autoplay is blocked.
- **Random resources on premade maps.** [BIQ 13.02](../scenarios/README.md#random-resources)
  lets a map opt into fresh resources at the start of each game. The
  generator skips existing goody huts and runs before starting sites are
  chosen. Single-player uses the game clock and multiplayer uses the shared
  setup seed. Saves store the resulting tiles in the usual format. BIQ
  13.02 also supports extra world sizes and expanded civilization rosters.
- **Extra world sizes.** [BIQ 13.01](../scenarios/README.md#extra-world-sizes)
  and expanded-roster BIQ 13.00 allow more than five `WSIZ` records. Setup
  lists them before Random. With extra sizes, multiplayer Random uses the
  shared seed to pick a preset. Five-size games keep the original behaviour
  of clamping multiplayer Random to Huge. Once play starts, a preset beyond
  the first five takes the fifth slot so saves need no new format.
- **Expanded civilization rosters.** A BIQ can opt in with version 13.00 and an
  [`XCIV` section](../scenarios/README.md#expanded-rosters). This raises
  the limit from 32 to 64 `RACE` records, including barbarians. Setup adds a
  second page when needed. The number of simultaneous players stays the
  same. Expanded saves begin with `CIVR` after decompression. The original
  game rejects both formats before it reads the expanded data. Ordinary
  rules and saves keep the original limit and file format.
- **Minimap between games.** Leaving a game discards its minimap layout.
  If a starting technology reveals the next world during setup, the
  redraw waits for the new layout. This prevents a larger map from
  indexing past the previous map's tile records.
- **Invisible player names.** When the text contrast colour (palette
  entry `0x45`) matches the transparency key, use the dark text colour
  (entry `0x44`) for contrast.
- **Diplomacy trade freeze:** A blocking map message (such as resistance ending
  after trading a city in diplomacy) shown while a queue drain mutes timers no
  longer hangs the game; its initial 1-second wait completes cleanly.
- **Map messages over visible cities:** While the turn is not waiting for
  orders (such as cities rioting at the start of a turn), a map message over a
  tile already on the screen redraws the map so the message appears. The
  original draws nothing new until a later message scrolls the map or the turn
  starts waiting, so the screen stays still while the messages' sounds play,
  for longer the more of the empire the screen shows.
- **Civilopedia 1-px magenta strip:** Uses the full 677×734 background instead
  of clipping one pixel off the right edge.
- **Single-player scenario setup.** In scenarios with several slots open
  to human players, choosing a civilization could crash the original game
  as it looked up a rival's starting technologies. The game could mistake
  either of two special values in the scenario file for a civilization ID.
  The remaster handles each value separately.
  - **Random (`-2`).** The scenario requires the game to pick a civilization
    for this rival. The scenario file stores Random as `-2`, but the setup
    screen uses the number of civilizations in the scenario. For example,
    with 32 civilizations numbered `0` through `31`, the remaster puts `32`
    in the rival list so the game knows to make a random pick.
  - **Unassigned (`-3`).** The scenario leaves the choice to you. The
    remaster keeps your selection for that rival, including Random. One
    exception occurs when you start in an unassigned slot and choose a
    civilization assigned to another slot, such as Egypt. The game swaps
    the two slots. You get Egypt, and the rival who moved into your
    unassigned slot gets Random so they don't inherit your pick of Egypt.
- **Hotseat / multiplayer setup crashes:** Clicking the player-number strip in
  a hotseat or PBEM setup without scenario `LEAD` records is ignored instead of
  crashing. Loading an 8-player multiplayer save writes each slot's kind into
  its own picker instead of overflowing into the chat field and crashing on
  mouse move.
- **Production-done popup without an order:** Opens with no preselected choice
  instead of crashing while formatting its text.
- **iPhone controls.** Landscape play uses the original art in larger controls
  laid out inside the safe area. The map can move and zoom behind them.
  At a non-wrapping edge, the renderer fills exposed tile edges with their
  base terrain and lets the last tile move clear of the controls. Dragging
  the selected unit previews a route. Dragging the destination changes it,
  and dragging other terrain pans the map. Orders that need a target wait
  for a separate confirmation. Holding a tile while aiming keeps the order
  pending so the player can still drag. Tap **X** to cancel. The movement
  preview shows travel time or **No route** for unreachable destinations.
  Double-tapping a button can repeat its action, but the second tap cannot
  activate a different command that just appeared under the finger.
  The queue has separate actions for appending and replacing a project.
  Hold the selected item in a production or research prompt to open
  its Civilopedia entry. In trade talks, hold a technology or resource
  in the list for its entry. A number pad edits gold offers and requests.
  The phone omits the desktop controls for fullscreen, UI scale, and edge
  scrolling. The Civilopedia and tutorial explain touch actions. Lessons
  highlight the controls they refer to.
  A touch keyboard edits the game's existing text fields. Its right arrow
  stops at the end of a field without appending a space.
- **iPhone multiplayer.** If another player pauses while a settler is
  founding a city, the phone cancels the unsubmitted order so the player
  can give it again after resuming. Otherwise the interface would wait for
  a reply to an order discarded during the pause.
- **iPhone replay controls.** Play and Step skip repeated empty records of
  turn zero left by loading a save. A new request during an event waits
  for the current turn to finish. The saved log is unchanged.
- **Native file dialogs on iOS/iPadOS:** Falls back to the in-game file window
  even when `WindowsFileBox` is enabled, because SDL provides no native file
  dialog on iOS.
- The window title and launchers use **Eighty Shields** and the platform's
  default icon. Outside deterministic tests, the title screen also shows
  the name, version, and commit.
- **Title screen version line in the safe area:** The version line sits inside
  the window's safe area, so an iPad's rounded corner and home indicator do not
  clip it. Where the whole window is safe (desktops), it stays at the
  original's bottom-left position.
- **Debug unit placement:** After the debug unit popup (Shift+F1), each click
  on the map places a unit and keeps the create-unit mode on, even as the
  selected unit changes, so one popup can place several units. A right-click
  ends it. The original ends the mode after one unit.
- **Unused Win32 window messages:** Handlers for messages the host never sends
  are omitted.
- **Domestic advisor sliders without a city:** Before the first city is
  founded the advisor draws no sliders, yet the original still moved a rate
  when the sliders' track was clicked or dragged, with nothing to show it.
  Like the sliders' arrows, which the original already disables then, the
  tracks now do nothing until the player has a city.
- **Starting rates (`eightyshields.ini` `[NewGame]`):** In a new single-player
  or network game (not a loaded one), this machine's player starts its first
  turn with the science and luxury rates set in Remaster Settings, moved as
  the domestic advisor's sliders move them (in a network game as the sliders'
  rate messages). The starting government's limit holds each rate; where
  taxes cannot take the rest within it, science and then luxury do, as the
  game's own limit check at the start of a turn moves them. Moving straight
  to the rates asked for would start the first turn with taxes over the
  limit, and the next turn would collect income at them before that check.
  Hotseat and play-by-email games are left alone: their people share one
  machine or one game, so the machine's settings are no one person's. The
  defaults, 50% science and 0% luxuries, are the original's start and move
  nothing.
- **Hall of Fame on screens larger than 1024×768:** The Hall of Fame sits in
  the middle of the screen over black, like the other end-of-game screens.
  The original lays it out for a 1024×768 screen, which it covers: making it
  the host window moves it to the top-left corner, and the redraw that
  follows shows the main screen around it (at a game's end, a black map with
  leftover units, the minimap, and the status panel).
- **Map panning, pinch zoom, and edge-scroll setting (`eightyshields.ini` `[General] EdgeScroll`):**
  On the main map during a player's turn with no modal or city screen open,
  dragging with the middle mouse button or dragging with two fingers on a
  touchscreen pans the viewport directly in pixels; pinching two fingers inward
  or outward zooms the map out or back in. `[General] EdgeScroll` (`always`,
  `fullscreen`, or `off`, default `always`) controls whether moving the pointer
  to the map edge scrolls the view. Remaster Settings hides it on iPhone
  and shows it on iPad only with a mouse or trackpad connected. Mouse wheel
  scrolling (including `Shift` + wheel) and all existing controls keep their
  original behaviour.
- **City HUD labels near screen edges:** `Console::draw_city_hud` draws
  cities within a padded tile range around the viewport (including wrapped
  copies on wrapping maps) instead of culling strictly with `tile_on_screen`,
  so city name boxes and trade icons clip smoothly at screen edges rather than
  popping out while still visible.
- **Stack-attack attacker animation:** While a battle is shown
  (`ConsoleRender::battle_shown`), `Console::unit_at` gives moving and fighting
  units priority over both an idle `current_unit` earlier in the tile's stack
  and the `group_move` escort-hiding check (and `unit_draw` draws an actively
  fighting or moving group-move unit), so stack attacks show each attacker's
  animation instead of leaving an idle stacked unit over it.

## Uninitialized memory reads

Where the original binary reads uninitialized stack or heap memory and branches
on the leftover value, the remaster uses a fixed deterministic value instead.

### Gameplay and AI

- **Reverse Capture the Flag captive return (`unit_ai_captive_home`):** When
  the first pass finds no victory location to path to, the second pass in the
  original compares an uninitialized stack path length. The remaster skips the
  second pass and returns no target.
- **Naval transport port search (`unit_ai_naval_transport`):** When none of the
  transport's map scans run, the original reuses uninitialized stack
  coordinates for the target port. The remaster returns no tile.
- **AI great leader hurry check:** When deciding whether to hurry production in
  a city, the original passes an uninitialized order to `city_order_turns` to
  check if the build takes > 10 turns; on 32-bit Windows the leftover stack
  slot holds the unit's heap address as the shield cost, so the check always
  evaluates to > 10 turns for AI leaders. The remaster treats every city as
  needing > 10 turns, matching that practical behaviour without reading the
  stack.
- **Newly founded cities:** The original leaves three fields uninitialized
  until later setup: teleport count (remaster: `0`), owner on tiles inside
  another city's radius (remaster: no player, affecting that city's corruption
  and waste), and production order ID before the first `city_set_production`
  call (remaster: `-2`, so a `(0, -1)` call does not return early on stale
  `-1`).
- **Newly spawned units:** Before `Unit::init` calls `Unit::set_orders(0)`, the
  original leaves `orders` uninitialized. The remaster initializes it to `-1` so
  `Unit::set_orders(0)` neither skips animation setup (on stale `0`) nor runs
  go-to cleanup (on stale `0x10`).
- **Culturally linked random starts:** In single-player new games, the original
  checks neighbours' culture groups before `player_start` assigns their
  civilizations, indexing `RACE[-1]` into heap memory before the array (which
  famously skewed Conquests games toward the American culture group `0`, or
  matched nothing depending on heap layout). The remaster treats `race < 0` as
  having no culture group and falls through to a plain random draw; this avoids
  the out-of-bounds heap read without fixing the underlying bug that the option
  fails to link random rivals' cultures (multiplayer lobby starts compare
  chosen civilizations and work as intended).
- **Path search to an out-of-range goal:** When pathfinding checks a goal
  outside the step array (such as a unit's cleared go-to destination), the
  remaster treats the goal as unreachable instead of reading past the array.

### Map, saves, and replay

- **Map region generation (`Civ3World::build_regions`):** When an initial region
  candidate has an off-map neighbour, the original leaves the chosen region ID
  uninitialized; the remaster picks no region.
- **Map partial redraw bounds (`update_fog_of_war`):** When redrawing a subset of
  changed tiles (with debug reveal-all off), the original unions their screen
  rectangles into an uninitialized stack rectangle; the remaster starts from an
  empty rectangle.
- **Legacy `.bic` files (`civ3mod.bic`):** Building `flavours` and terrain
  `flags`/landmark fields omitted by older `.bic` versions are zeroed instead
  of keeping leftover heap bytes.
- **Empty replay text:** A loaded replay entry with an empty string clears its
  text pointer instead of keeping a stale non-zero address fragment from the
  save.
- **Replay founded-city slots:** When the end-of-game replay grows its list of
  founded-city tile slots, the remaster fills new slots with `(-1, -1)` (free)
  instead of an uninitialized stack pair.
- **Air superiority after a shown battle** — When an attacker loses or breaks
  off a battle against a unit on air superiority, the defender keeps its orders
  and returns to idle instead of reading an uninitialized next-animation value.

### Multiplayer

- **Air-interception end message:** When a queued interception animation is
  skipped (e.g. an advisor screen is open) and its completion message is sent,
  the remaster sends the entry's other unit (or `-1`) instead of reading an
  uninitialized local pointer.
- **Multiplayer setup and lobby:** Scenario leader lookups past the last record
  are skipped; setup rows without scenario leaders display the record's own
  civilization; padding bytes after short (< 3-char) player names in saved
  messages are zeroed; malformed 1–7 byte join payloads are rejected.

### UI, text, and JGL

- **`jgl.dll` allocations:** New surfaces, palettes, and sprites are
  zero-initialized instead of inheriting the MSVC 6 debug-CRT `0xCD` heap fill.
- **Text and script parsing:** Unset `#` numeric gender selectors pick
  masculine; invalid Mayan calendar units format as empty text; a `map_center`
  directive with no argument centres nothing; unit INI number keys with no
  value use that key's fallback value.
- **Miscellaneous UI locals:** Eliminated players show `0` on the allied
  victory status screen; the message pump accepts a `0xFFFFFFFF` timestamp
  instead of treating it as the sentinel; uninitialized locals in edit-field
  selection/clipboard/focus handling, popup pictures, advisor cursors/sorts,
  Civilopedia section heads, and diplomacy force-feedback use clean zero/empty
  values.

## Memory safety and malformed input

Null dereferences, out-of-bounds accesses, buffer overruns, and use-after-free
bugs in the original binary that real play reaches are handled cleanly instead
of crashing or corrupting memory:

- **Missing labels, text lines, files, and art:** Missing entries in
  `Labels.txt`, `Civilopedia.txt`, `PediaIcons.txt`, `diplomacy.txt`,
  `tutorial.txt`, `Great Books.txt`, or `complete_credits.txt` evaluate to
  empty strings (or `None` where callers accept null). Missing sprites,
  palettes, fonts, or animations are skipped; unwritable `HighScores.cv3`,
  `CampaignRecord.hof`, or temporary save files log and continue.
- **Fixed-size text and path buffers:** Paths, formatted tips, chat lines, map
  messages, snippet expansions, Hall of Fame / Civilopedia sort buffers,
  custom leader/tech-source strings, and long INI/text lines use dynamically
  sized buffers or truncate/stop at field bounds instead of overflowing or
  reading across stack frames or adjacent struct fields.
- **Military advisor before first contact.** The original reads the player
  at index `-1` when no rival is selected. The advisor skips the strength
  comparison and continues to the next available advice.
- **Out-of-range array indices:** Indices past alliances, culture groups,
  landmass arrays, production queues, spaceship parts, advisor/UI list rows,
  or Civilopedia/City View/Palace tables read as zero/empty and drop writes.
- **Corrupt or truncated saves, scenarios, and media:** Saves or scenarios with
  mismatched map dimensions or invalid terrain IDs fail load cleanly.
  Truncated `.SAV`/`.BIQ`/`.HOF` records, overflowing allocation counts, and
  corrupt PCX/FLC/AMB streams stop at bounds instead of overrunning the heap or
  looping forever.
- **Deleted objects and stale handles:** Units, cities, deals, offers, windows,
  or timers removed mid-operation (for instance during multiplayer updates,
  nested modal loops, or queued timer ticks) are treated as absent or dropped
  instead of dereferencing freed memory.
- **Multiplayer saves:** Only the session host can request a save. The
  filename must resolve directly inside the game's Saves directory. Unsafe
  Windows names, paths that would be truncated, and links to other files
  are rejected.
- **Multiplayer messages** need a complete header and a matching byte count.
  Clients must use their own slots. Only the host can send game files, start a
  resync, or drop another player remotely. Missing body fields read as zero.
  The game ignores out-of-range indices and limits the size of its queues
  for incoming messages, commands for future turns, and animations.
- **JGL software drawing bounds:** Masked/shaded/blended sprite draws, palette
  lookups, and clipped dotted lines clamp to surface, sprite, and table bounds
  instead of reading or writing adjacent memory.
- **Direct IP log and character-class checks:** `IPLogfile.txt` writes the
  formatted line literally instead of passing it as `fprintf`'s format string
  (avoiding a format-string crash on `%` in a player name or IP). Script/art
  digit checks and Civilopedia blank-page checks test ASCII digits and
  printable bytes directly instead of indexing signed bytes before MSVC's
  `_ctype` table.
