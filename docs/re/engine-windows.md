# Engine windows and timers

The engine uses one guest `Window` view for its forms and controls. Native code
retains the fields that recompiled callers read; the platform owns the host
window, event queue and timer registrations.

## Coordinates and frames

`window_to_screen` (0x00604b10) adds the window position and its client-area
origin. Flag 0x20 continues through its parent; flag 0x8000 cancels the parent's
client-area origin after that conversion. `window_from_screen` reverses those
operations. The origin variants additionally remove or restore the window's own
client-area origin.

The size and rectangle conversions at 0x00606430–0x006066b0 include horizontal
and vertical scroll bars for flags 4 and 8, the border for flags 0x411, the
bottom-border override unless it is -1, and the title extension for flag 0x10.
A non-null `refreshed_with` object contributes its virtual 0x174 height unless
flag 0x20000000 suppresses it. Arithmetic wraps as the original's 32-bit integer
operations do.

`window_contains` walks the owned-window array at 0x224, with count at 0x22c.
This differs from the control list at 0x134, whose cursor selects the focused
control. `window_shown` requires open style bit 1 on every parent in the chain.
`window_is_focused` accepts flag 0x1000 or the parent's selected control.

## Timers

The 0x30-byte `EngineTimer` is constructed at 0x00620500. Configuration first
stops and resets the old timer. The plain callback is at 0x10; a method callback
and its second argument are at 0x14 and 0x18; the first argument is at 0x1c. The interval,
pending-message flag and resolution follow at 0x20, 0x24 and 0x28.

Intervals below 50 use multimedia callbacks; larger intervals use a message
timer whose ID is the timer's guest address. Starting a periodic timer clears
flag 1. Starting a one-shot message timer sets flag 1 and clears flag 2. The
short one-shot path does not set flag 1. This original distinction is retained.
Stopping cancels the active platform registration and flushes timer messages
unless flag 1 was set, including when there was no registration to cancel.

Callbacks post message 0x401 with the timer pointer as its first argument. At
most one such message is pending for a timer. The multimedia callback also
supports a direct callback at offset 4; normal timer construction and
configuration leave that field zero.

The differential worlds include constructed, configured, running, stopped and
pending-message states. Start worlds always contain a callback: 0x00625890
starts the caret configured at 0x006238b0 with interval 500 and resolution 5;
the other direct starts follow the configuration wrappers 0x006205d0,
0x00620600 and 0x00620630, or the region-map and button method configuration.
The button's 0x0060b630 passes its repeat interval field to the wrapper.
Configuring methods receive an allocated receiver where that callback uses
one; region maps pass themselves and a matched index, and button callbacks
pass their control and a hover/repeat phase.

The two-argument callback is cdecl: dispatch0x0063067c pushes the stored
0x18 word followed by0x1c. Button thunks take a phase then their Control;
region hover takes the matched index then its Map; delayed map selection
takes the MainScreen context then a16-bit linear tile index. Timer worlds
keep those pairs together. Resolutions are5 at every configuring call site.
The sampled callback intervals follow their producers: scrollbar repeat50,
delayed selection250/500, caret500, hover500/1000, viewport66, music polling
1000/4000, and ambience30000+rand()%30000 (through59999). The start methods'
unconfigured error blocks0x00620671/0x006206f1 are excluded: configuration
wrappers set the callback immediately before starting, the two other
one-shot callers configure immediately beforehand, and the remaining
periodic caller is caret focus after text-field creation. Blur only stops
that caret and preserves its configuration. Neither start entry escapes
as a function pointer.

The original's selected-timer cell 0x00cc37cc stays at its loader zero. Its only
executable references are loads at 0x006207e9, 0x00620846 and 0x00630650; no
instruction takes its address, and neither image contains a data pointer to
it. The neighboring cells do not provide an alias: 0x00cc37b8 is only loaded
as a default pointer by 0x0061f4a0/0x0061f5b0; 0x00cc37bc is the scalar quit
flag, 0x00cc37c0 is a scalar startup store, and 0x00cc37c8 is only incremented
or decremented by timer-system initialization/shutdown. None of those cells'
addresses escape. The preceding three 0x2c-byte sprite objects start at
0x00cc3734 and end at 0x00cc37b8; their constructors, reset methods and array
iterators cannot extend into the timer cells. The following picker state
starts at 0x00cc37d0. Scanning both images' code and data for pointers into
0x00cc37b8–0x00cc37e8 finds only these scalar references and the picker
state's own fields. Thus no containing object or passed buffer spans the
selected cell. The native posting helper omits its constant-zero test, and
the differential worlds keep it zero. Only the original nonzero comparisons
at 0x006207f2 and 0x0062084f are excluded from coverage.

## Message pumps and platform services

The wrappers at 0x00626830–0x00626a80 call the corresponding jgl pump slots.
Draining loops set the engine filter mask before every iteration, then clear it
when jgl reports no event. The masks are 0x3f (all), 0x20 (cursor), 1 (paint),
2 (keyboard) and 8 (mouse). Discarding mouse messages also forgets both hovered
windows. The wrappers preserve the original movie-poll and trace calls.

`platform::timer` shares timer registration, cancellation and message posting
between native engine code and Win32 adapters. `platform::module` similarly
shares module loading and export lookup. These interfaces keep native game
code independent of the HLE import dispatch. The jgl loader obtains
`get_graphsy_object_ptr`, invokes it, and releases the object/module on failure
or shutdown.

## Owned-window arrays and input dispatch

The owned-window array grows and shrinks by ten slots (0x006034a0 and
0x00603510). New windows are prepended unless flag 0x2000000 requests the
back. Removal decrements the count before calling the child's virtual close,
then compacts the array. Shrinking retains the original condition, including
its unchecked allocation; successful states are used where allocation failure
would crash before returning to a caller.

Key dispatch at 0x00605f10 sends Enter and Escape to virtual 0xd4 with -1 and
-2, respectively. Tab tells the selected control to move focus; other keys
first recurse into that control. If it does not consume the key, the window's
cdecl callback, virtual 0x8c and notification object run. Key-up dispatch at
0x00606390 similarly recurses, then calls the window's callback and virtual
0x94. The wrapper at 0x006088b0 selects this path when its down flag is zero.

The eight pointer methods at 0x00605890–0x00605e40 share two paths. The primary
path invokes the optional cdecl callback, queries the window's region map,
tries the event's region virtual, and falls back to its coordinate virtual if
no region handles it. The alternate path calls its alternate coordinate
virtual directly. Both paths notify the corresponding optional object. The
left-down method additionally calls the global callback at 0x00cad374 before
its normal or alternate dispatch.

The UI initializer at 0x006069c0 retains its temporary Surface's lifetime.
Although it never owns a drawing surface, its region-table destructors stop
the embedded timers. Even with ID zero, those stops flush timer messages, so
removing that temporary object would change event dispatch during startup.

Creation at 0x00603e20 sets style bit 2 when the creation flags intersect
0x1d and their low byte is nonnegative; otherwise it clears that bit and flags
0x411. This is the presence of a frame, independent of the parent pointer.
The older `Window::child` enum name remains in existing callers. Geometry
worlds derive the style from these creation flags, keep made bit 4, and vary
open bit 1. Their rectangles have nonnegative extents; only the position can
lie outside the screen.

The geometry worlds follow creation's actual rectangle relationship: unframed
windows keep the constructor's zero outer rectangle, while framed windows derive
the client rectangle from the outer rectangle and its border, title, hook and
scroll-bar dimensions. The bar width is shared between that world and the tested
method. Frame defaults start at title height 24, border 8, bottom override -1;
0x0054d3e0 installs 35, 3, 3. Actual setter callers pass margin 0/1
(0x0049f78d,0x004d64af,0x005585db), border 0/1
(0x005585c9,0x00620fa9,0x00621374), and bottom override 0
(0x005585d2). The worlds retain these default triples and their setter results.
A child selected by its parent's control ring has registration flag 0x100000;
creation only inserts a control through that flag's path.

## Destruction and timer reentry

`window_destruct` (0x00603d20) installs the base Window vtable before calling
`window_reset`. Reset closes the window, clears its control ring, deletes the
caption buttons and owned frame Surfaces, and resets its notification hooks.
The Surface destructors still flush timer messages; they are retained in the
native lifetime and are not treated as empty calls.

Those late flushes cannot repopulate this window's ring. Timer configuration
has no indirect callers: the only callback producers are the caret
(0x006258e0), region tooltip (0x0060f390), button hover/repeat
(0x0060b8e0), the main-screen viewport/delayed-selection/cursor callbacks
(0x004de5c0,0x004ee590,0x004ee6b0), and the music/ambience callbacks
(0x004ee4e0,0x004ee500,0x004ee790). Caret painting follows `window_shown`
and stops at the closed ancestor; region tooltip and music callbacks do not
register controls. Main-screen callbacks carry the singleton as their
context, and cannot target a local window being destroyed. The singleton
and its embedded unit panel are destroyed by CRT cleanup after
`engine_shutdown`'s tail call at 0x006204fb has cleared jgl's global pointer
(0x00cab2cc); `timer_flush_messages` then returns without dispatching.

The button-repeat path needs a separate check because its phase2 callback
does not test visibility. Repeat intervals start at-1 in Control's
constructor/reset; the two scrollbar buttons receive50 at0x0060d03a and
0x0060d1a7 (Scrollbar+0xbbc/+0x1290, each Button+0x5ac). Their scrollbar
parent's callbacks change its position and do not register controls. Where
the callback's immediate parent is the destroyed Window, virtual0xc8/0xd0
are base Window no-ops after its vtable change. The
two parent notification fields at Window+0x74/+0x7c remain zero: their
constructor/reset loads come from loader-zero defaults0x00cc3f94/0x00cc3f9c,
whose only writer is SoundSetUp's zeroing. The other exact74/7c stores are
other classes or subobjects, including the unit-button extension at
Button+0x658 and the list part's font trio. Indexed+0x14 stores are a stack
array at0x0049be14 and CRT copy loops, not a Window-hook setter; no hook
field address or Window/Hook object copy supplies another alias. Actual
nonzero sound-hook publications target+0x20/+0x80 instead. Control+0x62c,
the remaining direct drag callback read at0x0060b50d, is only zeroed by its
constructor/reset at0x0060ae40/0x0060afb5; there is no indexed setter,
field-address escape or whole-Control copy. Thus this repeat path cannot
add a control to the destroyed parent either.

After reset returns, the duplicate inline ring-clear in `window_destruct`
therefore sees first==0. Only its eight blocks0x00603d67,0x00603d72,
0x00603d7e,0x00603d94,0x00603d9d,0x00603db0,0x00603db9,0x00603dd0 are
excluded from differential coverage. Native code retains the second clear;
the exception does not remove any timer pumping or destructor work.

## Small methods

`window_set_cursor` (0x006044b0) accepts the system cursors 0x7f00..0x7f8a
and refuses others with 3. All 46 direct callers push 0x7f00, 0x7f01,
0x7f02 or 0x7f89, and no data or code pointer names the entry, so the
refusal at 0x006044ea never runs. `window_set_cursor_image` (0x00604460)
receives 0x00a52240 + 0x2c·k, an element of the cursor sprites' array,
never null; hotspots are 0..31 (0x0054d3e0 scans 32 columns and rows).
`window_frame_surface` (0x00607b50) has one caller, the progress dialog at
0x0062cb8c, which passes -1: its switch over 0..3 never runs.

## The window manager

The roots are at 0x00cacb50 (count 0x00cad404), front first; a window of
flag 0x2000000 is appended at the back and never raised. `windows_update`
(0x00607ec0) rebuilds the drawing order at 0x00cac338 (count 0x00cad400),
back to front: each open root's shown children, those of flag 0x20 after
the others and only where the window owns its drawing (+0xb0 is itself),
then the window. `windows_refresh_clips` (0x00607d40) passes the screen
surface's clip (its jgl surface's slot 0xd0) to `window_update_clip`
(0x00607bb0) for each open root.

The update, the drawing order and `windows_redraw` (0x006092f0) also test
ui_defaults+0x18 (0x00cad350): a window from which the order would start
anew (clearing the order and ui_defaults+0x24) and at which the redraw
would stop. Its only references are loads (0x00607da2, 0x00607e07,
0x00607e83, 0x00607ed5, 0x00607f0a, 0x00609304); nothing stores to it,
takes its address or the address of ui_defaults, and no non-code section
holds a pointer to it, so it keeps the loader's zero. The rewrite omits
those tests; the redraw's `from` argument is then unused, as it is in the
original. The tests' worlds keep the cell zero, and the blocks behind it
are coverage exceptions.

With no screen jgl surface, the refresh passes a rectangle it never set
to the clips. Only engine_shutdown's release of jgl (0x006204e7, through
jgl's slot 8 and the screen surface's release) clears it, after which a
destroyed open root's close can still reach the refresh. The values reach
only the IntersectRect results, the children's clips and the `clip_area`
of windows of flag 0x20 being destroyed, which nothing reads afterwards.
The rewrite passes an empty rectangle there. The same holds for
`window_blit` (0x00602650) of a form without a jgl surface, which a shown
form never is (`window_create` fails without its surface).

## Redrawing

`form_redraw` (0x00602540) draws a shown form's rectangle again:
`window_redraw_area` (0x00609430) moves it to the screen and asks every
window of the drawing order, top first, to draw it (a framed window's
slot 0x140, then its drawing owner's slot 0x13c), the software cursor's
background is copied back where the rectangle covers it, then the
rectangle is invalidated and presented. `window_redraw_area` keeps the
offset in its argument's slot, which its one caller (0x0060257a) cannot
read after the callee-popped return.

## Tooltips and presentation

`window_present_rectangle` (0x00606780) calls the hook at 0x00cad32c,
draws the shown tooltip (0x00cad334, its rectangle at 0x00cacb3c) into the
screen surface, then the software cursor (sprite 0x00cad310 at 0x00cad314,
size 0x00cad324), then jgl's present (slot 0xa4). A tooltip's lines break
at '^'; "^^" is a '^' of the text. `window_show_tip` (0x00609bf0) sizes it
from its widest line plus a space at each side, above its anchor or below
it where there is no room, centred and kept on the screen; it cuts the
caller's text at each '^' while it measures and puts the '^' back.
`window_cursor_erase` (0x00606aa0) copies the cursor's rectangle back
into its background surface and joins it to the dirty rectangle at
0x00cacd50, presenting it without the cursor when asked.

## Input routing

The key bridge (0x006088b0) first offers the key to the older network
layer's manager at 0x00cccbc8, which is never made
(`docs/re/engine-legacy.md`); its calls are excluded. A press is kept at
0x00cad3f8 as the last key. Typed characters (slot 0x608970 of the window
vtables) go into the ring of the last ten at 0x00cad414 (cursor
0x0072ff88); "mdebug" toggles the debug window at 0x00cccbd8. They are
then offered to the scroll bars' slot 0x8c and the window's key dispatch.

Button presses (0x00608a40, 0x00608bd0) register the window, give it its
parent's focus and keep it as the window that holds the pointer
(0x00cad3b0, or 0x00cad3b4 for the alternate), with ui_defaults+0x80
recording a left press. A form (slot 0x120, which is `this` for all 74
form vtables and 0 for the plain window's) first gives a left press on a
hypertext link of its surface (the link table at surface+0xb4, targets at
+0x114, names at +0x1b4) to slot 0x164 (a name) or 0x160 (a number). The
releases (0x00608b20, 0x00608c50) forget the holder; the holder gets its
release where the release is inside its client area.

0x00608a30's body is the pointer move at 0x00605790, which the metadata
counts in it (no other code reaches 0x00605790). It keeps the hit
region's id and detail in the dead slots of x and y, as the original.

## The host window

0x00cad30c is the window the game's own window takes its frame from.
`window_set_host` (0x00609d90) sets it,
moves the host window over its outer rectangle (jgl's SetWindowPos, slot
0x28) and moves the window to (0, 0). `window_from_pointer` (0x00604500)
converts a point of the host window's client area to a window's
coordinates and, for the host's window, takes the host window's corner
(jgl's GetWindowRect, slot 0x38) off. Without jgl the original subtracts
a corner it never set; jgl is absent only before the start and after the
shutdown, when no input is routed, and the rewrite subtracts none.

## Start and shutdown

`engine_start` (0x00620310) has one caller, 0x0056c31a, which pushes the
constant flags 0x9a87 and icon 0x8b; nothing else takes its address. The
flags select jgl's window (0x8000), the interface (1), the palettes (2),
the engine's state (4), the fonts (0x80), the file dialog's labels
(0x200), the cursor's metrics (0x800) and the timers (0x1000). The other
options' steps never run; the rewrite omits them, and their two builders
that nothing else calls are unreachable (`docs/re/engine-legacy.md`).
`engine_shutdown` (0x006204b0) releases every subsystem whatever was
started, jgl last.

## Filling a form

`form_clear` (0x00602230) clears a form's surface to a colour, and
`form_fill_area` (0x00602360) fills a rectangle of it. A form of flag 0x80000 whose parent is
a form (its slot 0x120, `this` for every form vtable and 0 for the plain
window's) instead has its surface copied into the parent's at its place,
then outlined in the debug colour at 0x00cac2ec. That colour's only
references are the loads at 0x006022f6, 0x00602329 and 0x006023ed: nothing
stores to it, takes its address or holds a pointer to it, so the outline
never runs. The rewrite keeps the branch; its blocks are coverage
exceptions. `window_set_rect` (0x006021e0) makes the window at a
rectangle's place and size, or answers 0x10 without one.

## Resizing

`window_resize` (0x00602450) lets slot 0x54 change the requested size, a
client size, and the flag that says which. A client size is at least 1 by
1; an outer one is at least the frame's outer size and is then made the
client's. The surface is made anew at that size (bit 31 of the window's
flags selects 16 bits) under `surface_creating`, then 0x00604e80 lays the
window out. The original keeps the three values in their argument slots,
where slot 0x54 changes them; its only direct caller (0x0061a53b) and its
vtable callers cannot read them after the callee-popped return.
`window_place_caption_buttons` (0x00606f90) puts the third caption button
at the frame's top right and both others at the next place left of it,
the same place, as the original does.

## Controls

`window_register_control` (0x00604590) appends a window to its parent's
ring of controls: a 0x1c-byte node and a word, from the ring's arena or
the heap. A failed node allocation still overwrites the tail's link,
which the rewrite keeps. The ring's cursor then returns to its first node.

## The text field's thunks

The text field (constructor 0x0061f4a0) derives virtually from the form:
its vtables at 0x00671df0 (its button at +0x578), 0x00671dfc (its surface
at +0x274) and 0x00671e10 (its form at +0x8c) hold thunks that take the
vtordisp before the vtable (`sub ecx, [ecx-4]`) off `this`. The thunks
reach the field's scalar deleting destructor (its members at -0x8c and
+0x604, then the form's), its paint (0x0061ff50), its making (0x0061f610)
and two methods of its form part: the focus given to the first of its ten
parts or taken from each (0x006201a0), and the focus moved on, through
the virtual base's selected control (slot 0x12c) or as a window's
(0x006201f0). 0x006201a0 and 0x006201f0 are also reached by another
class's thunks at 0x006198a7 and 0x00619910.

## The modal loop

A window's slot 0x110 (0x00605400) takes (flags, poll, other): it pushes
the window and `other` on the modal stack (four at most; a fifth is
refused with 0), forgets the hovered windows, lets the window that held
the input go (its slot 0x10) unless it is this one, opens `other` and,
unless flag 2, the window, prepares the screens and shows the arrow
cursor (`platform::input::load_cursor` and `set_cursor`). With flag 2 it
returns 0 at once. Otherwise it pumps frames while the window stays the
top and its slot 0x118 says it runs; a poll callback that answers 0 ends
the top window's loop (slot 0x114) and gives 1.

## The progress window

The map generation's progress dialog (constructor 0x0062c980, vtable
0x006724f8, its surface's 0x006724e0, 0x628 bytes) is a form with a frame
of sprites at +0x574 (or none, for a plain fill), a label at +0x578 (0x80
bytes, empty from the reset 0x0062ca10, when the share done is drawn as
"N%"), the pixels per step as a double at +0x5f8, the steps done at +0x600
of +0x614, the bar's end at +0x608, the bar's and text's colours at +0x604
and +0x60c, and the bar's area at +0x618. Opening it (0x0062ca60) makes its
window, takes the jgl surface's rectangle shrunk by 2 pixels for the area,
and divides the area's width by the steps on the x87. Its destructor is the
form's; its slot 0x138 is the window's frame drawing. Its step (0x0062cb10,
which the message log's progress jumps to with one step and no label, or
none and a label) counts the steps done up to all of them, sets the bar's
end to their share of the area (`_ftol` of the x87's product, toward zero)
and copies the label, at most 0x7f bytes; where the bar's end is past 0 or
a label was given it redraws the window (slot 0x124) and its frame and
pumps the paint messages. Its paint (slot 0x58, 0x0062cba0) draws its frame
of sprites over the jgl surface's rectangle, or clears the form to its fill
(+0x610), fills the bar, and draws the label, or the share done as "N%",
centred over the surface twice: clipped to the bar in the text's colour,
then beside it in the bar's. The opener (0x005584f0) sets the three colours
by the screen's pixel format. All of it is in `civ3/engine/progress_window.cpp`.

## The event sink

jgl's window procedure calls the exe's event sink (0x00cacd70, vtable
0x0067138c, `docs/re/jgl.md` 2.3). `civ3/engine/event_sink.cpp` hand-writes
its slots for the window's size (to the screen object at 0x00cad30c, its
slot 0xc), keys (the modifiers from GetKeyState's high bits, as 0x10000,
0x20000 and 0x40000, to the window that takes input, slot 0x148, then the
key hook 0x00cad370 for a key pressed and the after-key hook 0x00cad36c),
characters (slot 0x14c), activation (inactive: nothing hovered and the
cursor's clip let go; active: the window that holds the mouse takes it again),
timer messages (a one-shot timer stops at its second tick; while a timer is
selected only it fires; nothing fires while the pump is masked) and message
0x402, whose network poll has no manager to run. The window that takes
input is `engine_input_target`'s (0x00608d00): an overriding window's
target, else the focused window's input target where that is shown.

Its mouse slots find the window under the pointer (`window_at_pointer`,
which turns the slot's own x and y into that window's coordinates in place
and says in ui_defaults+0x50 whether the point is on its frame) and call
its slots: the wheel (0x64, after the cursor's update), a left press
(0x150) and release (0x154), a right press (0x158) and release (0x15c),
each with the frame flag. A left press on a window's frame, or on a window
of flag 0x4000000, other than the game's own window's frame, asks the
window's frame hit test (slot 0x144); a caption (2) or an edge or corner
(10 to 17) starts a drag (ui_defaults+0x54 the part, +0x58 the window, +0x5c
the point) after the window's register, and the press goes no further.
The presses then call their callbacks (ui_defaults+0x3c, +0x40) and the
after-key hook; the releases end any drag. A move (0x00630320) while a window
is dragged jumps to the drag (0x006094b0, `window_drag`; an entry of the
recompiler's metadata of its own, as it lies far from the move); otherwise
it updates the cursor of the window under the pointer, tells the window it
last moved over (ui_defaults+0x28) that the pointer left it (slot 0x70)
where that is another window and no other window holds the input
(+0x68), hides that window's tooltip, and passes the move on (slot 0x68,
with the frame flag).

The drag turns the point into the window's coordinates, its frame's
(style 2) or its area's, and does nothing where it has not moved from
ui_defaults+0x5c. Its caption (2) moves the outer rectangle of a framed
window and the area of another; an edge or corner (10 to 17) moves those
edges of the outer rectangle, no smaller than its frame's minimums
(+0x1a4, +0x1a8, as `window_outer_size` makes them outer), the drag's
point following the right and bottom edges, and resizes the routing root
(slot 0xc, the new width and height). The rectangle before and after
(each at the window's origin, as its invalidate gives it on the screen)
is redrawn and presented with ui_defaults+0x84 set, after
`window_update_clip`. The move of a framed window also moves its
companion window's area (+0x12c), whose old and new rectangles are
redrawn too. The original unions that rectangle, a local only this move
sets, whenever the window has a companion; the rewrite unions it only
after the move. No state reaches the difference: the window code only
zeroes +0x12c (0x00603845); the game's direct writes of +0x12c (a scan of
the code) are to records (campaigns, the Civilopedia's, cities, citizens,
animations, the rules), but for the picture popup's (vtable 0x00668a40,
0x0049f8e0, its picture's window at +0x2138). A popup's window takes the
flags of `popup_style` (0, or 1 from 0x0049f3c2) and the popup's own
(`popup_show`), never 0x400, so its frame hit test (`popup_hit_test`,
`window_hit_frame`) has no edges; and a popup window without its frame
(style 2) has none of the flags that give it a caption either, so it is
only ever dragged by a framed move. The paint slot redraws the
windows in the rectangle and presents it. The hit test (WM_NCHITTEST)
answers the client (1) without the game's window, while a window is
dragged or where the game's window has no frame (style 2); otherwise, by
the point less jgl's GetWindowRect corner, a fixed window (no flag 0x400)
has its caption (2) above +0x180 (flag 0x10) or +0x184, and a resizable one
has corners and edges half of +0x184 wide, then that caption, and nowhere
(0) elsewhere, which is what the original gives. jgl's window procedure
returns the hit test's result and 0 or DefWindowProcA's after the others.

## Drawing a window

A window's frame is four surfaces of its own (`frame_surfaces`: top, right,
left, bottom at 0x11c..0x128), which creation makes and the window's slots
draw:

| Slot | Window | Form | Does |
|---|---|---|---|
| 0x134 | `window_draw_frame` (0x00607030) | the same, through `form_draw_frame` | makes a framed window's frame surfaces at its outer size, in the windows' palette (0x00caae6c), cleared to the colour key (0x0072fed8), then slot 0x138 (-1) |
| 0x138 (which) | `window_draw_frame_parts` (0x00607270) | `form_draw_frame_parts` (0x00602b30) | draws the parts (-1 all, 0 top, 1 right, 2 bottom, 3 left), each then given to slot 0x11c |
| 0x13c (rect) | `window_draw_background` (0x006081c0) | `form_draw_to_screen` (0x00602820) | draws the client area into the screen |
| 0x140 (rect, which) | `window_draw_frame_to_screen` (0x00608470) | the same | copies the frame surfaces into the screen around it |
| 0x16c (how, w, h) | | `form_resize_surface` (0x006029e0) | makes the form's surface again |

The window's parts are its background (the sprite at 0x168 tiled, or the
colour at 0x16c), the outer bevel and the inner one around the client
area, `frame_margin` lines each, light (0x18c) over dark (0x190), and on
the top the title within the border, in its colours (0x170) and font
(0x164), from `title_indent`, left (flag 0x10000), right (0x40000) or
centred. Each surface's clip is fetched (its jgl surface's slot 0xd0) into
a local that nothing reads; the left part also ends its drawing (slot
0xc4) before it draws, as the original does. A form of flag 0x10000000
draws its parts from its eleven frame sprites instead (corners drawn, the
edges tiled between them), the title through the background hook at
0x56c and slot 0x168.

`window_draw_background` fills the client area with the colour at 0x160.
Its other path draws a background surface (+0x19c) tiled or centred
(+0x1a0), but a Window's +0x19c is only ever stored by its constructor and
reset, which store 0 (0x00603685, 0x00603aba): the other stores to +0x19c
(0x004efb0e, 0x00559a0e) are of other structures (a list chained through
+0x198, a record read from a file), no instruction takes the field's
address, and no code copies a whole Window. The rewrite keeps that path
as the original has it, including its fills around a centred surface
that take its place for their sizes and its division by the surface's
size; its blocks are coverage exceptions.

`form_draw_to_screen` copies the form's surface into the screen at its
place within its clip, blended, shaded or filtered where the routing
arguments at 0xa4..0xac say so (flag 0x1000000), else its area's size.
Its rectangle argument is unused. It, `window_draw_frame_to_screen` and
the hit test would draw into the surface at ui_defaults+0x14 (0x00cad34c)
at the place ui_defaults+0x1c/0x20 (0x00cad354, 0x00cad358) say, but
those cells have only loads (0x00602861, 0x0060286f, 0x00602879,
0x006028dd, 0x006028eb, 0x006028f1, 0x006085f8, 0x00608602, 0x00608619):
no store, no instruction takes their address or ui_defaults' (stores to
ui_defaults' first cell write it directly, 0x0054d088, 0x0054d6e0,
0x0060f467, 0x0060f46f), and no data section holds a pointer into them, so
they keep the loader's zero, the screen is always the target, and the
blocks of the other target are coverage exceptions.

`window_draw_frame_to_screen` cuts a child drawn over its parent (flag
0x20) to its parent's area, or its outer rectangle (0x8000), moved to the
screen (`window_invalidate`, `window_invalidate_child`), and to `rect`,
after which all four parts are copied whatever `which` says; without a
rectangle and the screen's jgl surface the original leaves its rectangle
unset, which the clip and the copies then do not read (they do nothing
without that surface), and the rewrite clears it.

`form_blit_rect` (0x006026e0) shows a rectangle of a shown form (all of
it through `window_blit` without one), cut to its surface's clip; a shown
form has its surface (`window_create` fails without it), whose clip the
original passes to IntersectRect unchecked.

## The pointer

`window_at_pointer` (0x00609110) finds the window under a point of the
screen and converts the point to its coordinates. It keeps the point at
0x00cac330 (`pointer_screen`), then asks, in turn, the hovered windows
(ui_defaults+0x78, then +0x7c) and those that hold the input (+0x68,
+0x6c): the first that is open answers, its point taken through
`window_from_screen` for the first of each pair, `window_origin_from_screen`
for the second, and ui_defaults+0x50 (whether the window was found in its
frame) set to 0 or 1 accordingly; one that has closed is forgotten. Else
the modal window (+0x8c), then its companion (+0x88), from the kept point,
or the roots front first, are asked through `window_hit_test`; a modal
window that nothing in it is under answers itself. A window found in its
client area is answered as its drawing owner (+0xb0).

`window_hit_test` (0x00608d50) takes a point in its window's parent's
coordinates (the kept screen point for a window not drawn in its parent,
flag 0x20). Its children not drawn in it come first; then a framed
window's outer rectangle, its children clipped by its frame (flag 0x8000),
its frame (ui_defaults+0x50 set, the window answered; a form of sprites'
frames, flag 0x10000000, is not hit where its frame surface's pixel is the
colour key), its client area and its other children drawn in it. A window
of flag 2 lets the point through, and a form of flag 0x1000000 (not 0x100)
too where its surface's pixel is the colour key, or 0 for a blended one
(+0xa4). The original keeps the point's y in its third argument's slot.
Slot 0x144, which the cursor's update asks, is `window_hit_frame`
(0x00608770) in every vtable, or 0x00613860, which answers 0 or calls it:
its answers are 0, 2 and 10..17, so the switch's cases -2, -1, 1 and 3..9
never run (their targets are shared with other paths).

`window_cursor_update` (0x00606b70) takes the point from jgl (slot 0x2c)
where it is given -1, and keeps it in its arguments' slots. Without jgl
the original reads a point it never set; jgl is absent only before the
start and after the shutdown, when no input is routed, and the rewrite
takes (0, 0). Over a window with a cursor sprite (+0x208) it hides the
system cursor (ShowCursor until the count is negative) or erases the
software cursor, makes the cursor's background surface (0x00cacd78) at
the sprite's size where it changed, saves the screen under it, joins its
rectangle to the dirty one (0x00cacd50) and, where asked, presents it with
ui_defaults+0x84 set meanwhile. Over a window's frame (or any window of
flag 0x4000000) it shows the resize cursors and sets 0x00cad410, which
nothing reads; else the window's cursor (+0x214's handle) or system cursor
(+0x218, the arrow without one).

## Making a window

`window_create` (0x00602030) makes a form: its eleven frame sprites from
`window_frame_defaults` (flags 0x30000000, in the order title corners and
edge, bottom's, sides', top's), its background surface (0x40000000), the
window (`window_create_base`), its frame's measures, then its surface at
its client size, with the scroll bars' room for a client size (flag
0x800), of 16 bits for flag 0x80000000, in the windows' palette. The
original keeps the sizes in its arguments' slots.

`window_create_base` (0x00603e20), which only `window_create` calls (so
`this` is always a form, whose slot 0x120 is `this`: its refusal of a
form's flags, 3, never runs), resets the window, takes the frame's sizes
it is given, makes its four frame surfaces (4 without memory), places it
(a negative x or y counts from the far side of its parent's area or of
the screen, by jgl's slots 0xa8/0xac), takes the host window as its
parent where it has none, joins its parent's windows or the roots (where
there are already 0x80 roots the original shows "Too many parents" and
ends the program), sets style bit 2 for a frame (see above), makes its
outer and client rectangles, title and frame (slot 0x134), tells
`refreshed_with` (slot 0x170, whose error it returns), sets its caption
and resize heights, makes its scroll bars (0x0060cbb0, then 0x0060d2b0
for the horizontal one of flag 4 and 0x0060d2a0 for the vertical one of
flag 8, or its own through slot 0x18 for flag 0x40), releases its caption
buttons, becomes the dispatch's window (0x00cad39c), registers as a
control of its parent (flag 0x100000) and is made (style 4).
