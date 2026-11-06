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
