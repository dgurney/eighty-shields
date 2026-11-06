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
and its receiver are at 0x14 and 0x18; the user argument is at 0x1c. The interval,
pending-message flag and resolution follow at 0x20, 0x24 and 0x28.

Intervals below 50 use multimedia callbacks; larger intervals use a message
timer whose ID is the timer's guest address. Starting a periodic timer clears
flag 1. Starting a one-shot message timer sets flag 1 and clears flag 2. The
short one-shot path does not set flag 1. This original distinction is retained.
Stopping cancels the active platform registration and flushes timer messages
unless flag 1 was set, including when there was no registration to cancel.

Callbacks post message 0x401 with the timer pointer as its first argument. At
most one such message is pending for a timer. While the engine holds a selected
timer (0x00cc37cc), callbacks belonging to a different timer do not post. The
multimedia callback also supports a direct callback at offset 4; normal timer
construction and configuration leave that field zero.

The differential worlds include constructed, configured, running, stopped and
pending-message states. Start worlds always contain a callback: 0x00625890
starts the caret configured at 0x006238b0 with interval 500 and resolution 5;
the other direct starts follow the configuration wrappers 0x006205d0,
0x00620600 and 0x00620630, or the region-map and button method configuration.
The button's 0x0060b630 passes its repeat interval field to the wrapper. The
selected-other case uses a separately allocated timer, rather than a pointer
past the current timer. Configuring methods receive an allocated receiver;
region maps pass themselves and user argument 0, and button callbacks pass
their control and user argument 1.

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
