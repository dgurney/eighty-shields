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
