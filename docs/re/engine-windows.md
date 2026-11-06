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
