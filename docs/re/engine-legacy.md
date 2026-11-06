# Legacy engine layers

## AVI polling

The live message pumps call 0x0063a5a0, which iterates the array at
0x00ccd740 according to its signed count at 0x00ccd788. This is the old
RIFF/AVI player, separate from the Bink player at 0x0062b990.

The count and array begin as zero in the executable's uninitialized data.
The only instruction references to either are the two count loads
(0x0063a5a0 and 0x0063a5b8) and the indexed array load (0x0063a5ac).
No instruction stores to the count, takes its address, or passes the
array's address to another function. Neither address occurs as a pointer
in any non-code image section. They are independent globals; no larger
object receives their storage.

The neighboring references do not provide an indirect writer. The only
nearby address passed to a function is 0x00ccd71c, in the GameSpy code at
0x00639cb0. That original SDK run is removed by the GameSpy replacement
(areas.toml, libraries.gamespy), and the replacement owns its own state.
The scalar at 0x00ccd73c is accessed only by that removed SDK too. Nothing
passes a containing block to a reader, allocator, or memory copy.

Consequently the count stays zero, and the loop block at 0x0063a5ac
cannot execute. The rewrite keeps the reachable polling entry as a
function returning zero; it creates no AVI player or replacement timer.
Its differential world fixes the count to its only reachable value and
excludes only that loop block from the coverage denominator.

The implementation interval 0x0063a5d0..0x0063acb0 contains eight discovered
functions: 0x0063a5d0, 0x0063a600, 0x0063a7a0, 0x0063a7e0, 0x0063a840,
0x0063a850, 0x0063a980 and 0x0063ac10. The poller's guarded call to the
first is the only incoming direct edge. No executable instruction outside
the interval takes an inner function's address, and no non-code section
contains a pointer to any of the eight. Thus there is no callback or
constructor route around the permanently-empty array.

The player's third run, 0x00648510..0x006486d0, between the GameSpy SDK's
last two runs, holds five functions: 0x00648510, 0x00648530, 0x00648580,
0x00648660 and 0x00648690. Their only callers are 0x0063a850 and
0x0063a980, in the first interval, and each other; no instruction
outside them takes one's address, and no data word holds one.

areas.toml classifies those exact intervals as the unused AVI layer. Its
tick entry remains a trap, so a future path violating the count invariant
fails visibly; the other seven bodies are omitted. The existing library
drop checker verifies the external-edge and code-address conditions.
This does not include Bink, the reachable poller, adjacent GameSpy code,
or the separate legacy networking helpers.

## Earlier network and voice managers

The manager cell 0x00cccbc8 starts at zero and has no store, escaped
address, or containing-object alias. The adjacent 0x00cccbc0 is a separate
voice-manager pointer; its only store is zero from EBX at 0x006308d8,
zeroed at 0x00630880. The prior scalar at 0x00cccbbc ends before these
cells, and the separate window object starts at 0x00cccbd8. Instruction
operands and non-code data do not pass either cell or a spanning aggregate
to a constructor, reader or memory copy.

The live GUI callback 0x00630690 loads 0x00cccbc8 before tail-jumping to
0x00632ed0. Its vtable reference at 0x006713c0 is retained. The input bridge
0x006088b0 tests the same cell before its calls to 0x00630780,
0x006307d0 and 0x00630820. Its ordinary input fallback remains live.

The interval 0x006306a0..0x00633700, with thread helpers
0x00642500..0x00642710, has eighteen functions. Those four guarded targets
are its only incoming direct edges. No outside instruction takes an inner
function's address. The only genuine data references to inner functions
are the derived voice vtable at 0x006726c4/0x006726c8. That vtable is
installed only inside 0x00633090, at 0x00633231 and 0x006334c4, reached
through the packet loop behind the permanently-null voice manager.
Thus it has no constructed instance. See also engine-audio.md's receiver
constructor and vtable audit.

The unaligned bytes at 0x006850d3 happen to spell the address 0x00642500:
they are NUL, percent, d, NUL in a formatting string, not a function
pointer. They provide no callback route.

areas.toml omits fourteen inner bodies and keeps traps at the four
unreachable entries. The manager poll and the input bridge stay outside
that interval. This is the older engine transport; the game's actual
DirectPlay and DirectPlay Voice code at 0x0049xxxx remains in place.

## Unused engine start options

The engine's start (0x00620310) is called only at 0x0056c31a, with the
constant flags 0x9a87; no instruction or data takes its address, in the
executable or jgl.dll. Flags 0x400 and 0x4000 are clear, so its calls of
0x006342c0 (the cursor sprite's load from its PCX, at 0x0062044e) and
0x006340f0 (a 256-entry fixed-point sine table, at 0x0062045c) never run.
Those calls are their only references. 0x006340f0 alone calls 0x00634150
and 0x00634240 (its interpolating readers, also reached by each other's
tail jump). None of the four has a data or code-pointer reference.
`areas.toml`'s `libraries.engine_start_options` lists the two builders as
unreachable and the two readers as its code. The static cursor sprite at
0x00ccd5b4 is still constructed by the C runtime's initializer
(0x00634260), destroyed at exit and released at shutdown, all of which
the rewrite keeps.

## The debug window

Typing `mdebug` (0x0072ffc0, matched against the last six keys by
0x00608920) in the input bridge 0x00608970 opens the static form at
0x00cccbd8, or closes it where it is open. Its vtable is 0x00672780, its
surface's 0x0067276c; it has a font at +0x574, a dword at +0x594 that its
reset (0x006337c0) clears and a timer at +0x598. Its static constructor
(0x00633700) constructs it (0x00633740) and registers an exit callback
(0x00633730) that destroys it (0x00633e10) without a guard, as nothing
else destroys it. These are hand-written (`civ3/engine/debug_window.cpp`).

The window is never made, so it never opens. Only `window_create`
(0x00602030), through 0x00603e20, sets a window's "made" style bit (4);
the other writers of the style (+0xa0) are the window's constructor and
reset, which clear it, and the controls' own creators, on their own
objects. No instruction passes 0x00cccbd8 to `window_create`: the only
references to it are its static functions' and the toggle's, which gives
it to `window_shown`, `window_open` and `window_close`. `window_open`
(0x00605010) returns at once for a window without the bit, before it
registers or paints it, so nothing calls the window's paint (vtable slot
0x58, 0x006337d0), which `areas.toml` lists as unreachable
(`unused_debug_window`). It would have drawn the old network layer's
figures through +0x594, a pointer that only its constructor and reset
write, with 0.

## Never-made DirectDraw objects

The engine's end (0x006204b0) calls 0x0062f2f0, which releases a DirectDraw
object (0x00ccca08: RestoreDisplayMode, slot 0x4c, then Release) and clears
it and a surface (0x00ccca0c), after 0x0062f330, which detaches a clipper
(0x00ccca10, the surface's slot 0x80) and clears it. No instruction writes
those cells but those clears, and no code takes their addresses, so the
calls never happen; the hand-written ones keep them
(`civ3/engine/engine_statics.cpp`). A static constructor (0x0062f2b0)
clears 0x00ccc9f8, which nothing else reads or writes, and the file window's
title (0x0062adc0, the first line of jackal.txt's `#FILEWIN`, in a block of
its own at 0x00cc3ef8, which 0x0062ae70 frees) is read by nothing.

## The buttons' group

A button's click (0x0060b7f0) passes its id to a group at +0x620, where it
has one (0x00633ec0, which would uncheck the group's other buttons and tell
its window). Nothing gives a button a group: the controls' constructors
(0x0060ad90 and 0x0060af60) write 0 there, and the other instructions that
write a +0x620 field (0x00484711, 0x0048485e, 0x00491688, 0x00495fd0) fill
the multiplayer setup's player records, not buttons. No instruction takes
the group's address, and no data holds it. `areas.toml` lists it as
unreachable (`unused_button_group`).

## IFC force-feedback project

The precache (`0x0060bbb0`) and the choice of the effects file by the
device's description (`0x0060bc50`) have one caller each, the
initializer (`0x0060bad0`), at `0x0060bb96` and `0x0060bb67`, after its
project is made. Neither address is taken by an instruction or held in
non-code data. The initializer's device query has the platform's answer,
no device (engine-audio.md, "Optional IFC force feedback"), so it returns
before making the project, and the project global stays zero. Thus both
are unreachable; areas.toml lists them as `legacy_feedback`, whose interval
holds only these two functions, kept as traps.

## The picture grid as a complete object

The picture grid's constructor (0x006142d0) has one caller,
popup_choices_construct, which pushes 0 for "not complete" (0x0061920e).
Only the complete branch (0x00614304) installs the grid's own vbtable
0x006718b4; no other instruction or data refers to it. The deleting
destructors 0x00615b80, 0x00615c90 and 0x00615cb0 destroy the virtual
bases at the complete object's offsets (+0xe0, +0x658), so they serve only
a complete grid, which the game never makes. Their only references are the
grid's vtables, installed by its constructor and destructor while it is a
part of the choices.

0x00614530 destroys a name list of the grid's kind; its only callers are
the exception-unwinding funclets 0x00663335 and 0x0066335e, which never run
(guest exceptions are not dispatched).

areas.toml's `grid_complete` keeps these four entries as traps.

## The start's check box sprites

The engine's start (0x00620310) cuts its three static check box sprites
(0x00cc3734, 0x2c bytes each) from jackal.pcx by calling 0x0061f230 at
0x006203c8, behind `test bl, 8` on its flags. Its only caller, 0x0056c31a,
pushes the constant 0x9a87 (at 0x0056c30b), whose bit 8 is clear, and
nothing else takes engine_start's address. That call is 0x0061f230's only
reference: no instruction takes its address and no non-code section holds
it. So the sprites are never cut; the shutdown still releases them
(0x0061f330, `civ3/engine/radio_sprites.cpp`), as the original does
whether they were cut or not. `areas.toml`'s
`libraries.engine_check_box_sprites_load` lists 0x0061f230 as unreachable.
