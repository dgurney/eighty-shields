# Exe sound policy and proxies

The DLL contract is specified in [sound.md](sound.md). The readable engine
code owns the exe's proxy headers, channels and playback policy. The
platform's existing miniaudio sound implementation still owns actual
sample/AMB/playlist playback. The module and timer APIs are shared with
the Win32 adapters; the rewrite uses those APIs directly.

## Channels and proxies

The wave manager has sixteen channels; the game assigns music to zero and
effects to one. Each channel owns a doubly linked list of sound pointers,
and stores its traversal cursor separately. Iteration rereads that cursor
after calling a member, since a virtual call can remove a sound. Removal
sets the sound's channel to sixteen. Channel pause stops current members
and sets a pause byte; unpause clears the byte. Disable unloads samples,
but stops a type-eight playlist. Enable reloads each member's saved name.

Volume is multiplied by the stored binary-double approximation to 1/127,
then by channel volume, rounding after each multiply, before truncation.
A single division by 127 is not equivalent. The base proxy SetVolume
stores the scaled volume back into its header. The stream override stores
the unscaled value. Both quirks are retained. Pan and pitch clamp to
-64..63 and -1200..1200 respectively.

Live proxies also have a global doubly linked list. The loaded flag and
list-membership flag are distinct. Deferred playback remembers the tick
count, unlinks the proxy and clears its inner pointer; IsPlaying then
compares unsigned elapsed time against the loaded sample length. AMB load
copies its name before unloading, because unloading can free the very
name passed back by the caller.

The DLL import table has eleven ordinals. Its replacement is linked into
the platform and returns version 0x05000d01. The old wrong-header warning
cannot be reached with this fixed interface; the version query remains.

## Unused legacy devices

Both callers of `sound_open_device` (`0x0054f5d0`, `0x0056bf90`) pass flags 2.
Wave-input creation requires flag 8 in `0x005f9c50`; it is never taken.
The MIDI manager is created with flags 0, so there is no MIDI-file
playback. The DLL's AMB sequencer still uses its own MIDI-event semantics;
that is separate from opening a MIDI output device. The wave-input global
has no writer of an object except its gated creation call. Constructors
and exit destructors of its empty static manager are still reached.

Only device Initialize, Shutdown and Wave GetDirectSound are called by
the exe. The latter is passed to Bink and may be null. Other inherited
device wrappers are not made reachable by their presence in a vtable:
callers must actually invoke the corresponding slot. `sound.md` section 1.5
records the used slots and call sites.

## Optional IFC force feedback

`platform::feedback::create_device` returns null, matching the existing
IFC adapter on a machine without an Immersion driver. The Win32 adapter
and readable initializer share that capability query. Consequently the
initializer at `0x0060bad0` stores zero to the device global and returns
before allocating or constructing an IFC project.

The project global at `0x00cad4b0` starts at zero. Its only nonzero writer
is `0x0060bb53`, after the successful device test at `0x0060bb17`.
Shutdown's only write (`0x0060bcec`) clears it. The address of that global
cell is never handed to a callee. Thus it remains zero: available/enabled
return false, start/stop return zero and shutdown has nothing to release.
Precache (`0x0060bbb0`), the device-description/file selector
(`0x0060bc50`), project construction/OpenFile/CreateEffect and the
nonnull project/device shutdown arms are unreachable. These bounds come
from the platform capability and all writers, rather than from replay
coverage.

## Interface sound indices

`play_sound_effect` multiplies its argument by 108 and plays that entry in
the 63-element static array. Its address is never stored in the executable's
data or loaded as a callback. All callers are direct calls except
`0x0054ed27`, whose tail jump first writes index 30 into its argument slot.
The direct literal arguments are 0..54 except 4, 14, 20, 38, 42, 46, 51. Register
arguments are zero (`0x0052b0ba`, `0x005d0084`, `0x005dedc0`) or the boolean
of the preferences dialog's acceptance (`0x0058830c`). The delayed push at
`0x0048e5a5` supplies 13 to the call at `0x0048e5c0`. The tests enumerate
those actual indices. The allocation's length alone is not used as a
caller bound.

The unused LPC-10 voice receiver is separate from the game's DirectPlay
Voice support. The receiver constructor `0x005fbb90` is called only at
`0x0063322c` and `0x006334bf`, both inside `0x00633090`. That function has
one caller, `0x00632e8d` in `0x00632da0`; the latter's two callers
(`0x00632f54`, `0x00633004`) are inside the packet loop of `0x00632ed0`,
behind its nonnull `0x00cccbc0` check at `0x00632ede`. Neither intermediate
function has an escaped code address.

The voice-manager pointer `0x00cccbc0` is loader zero. Its only store is
`0x006308d8`, which writes EBX zeroed at `0x00630880`. Instruction operands
and raw data words never take the cell's address. Neighboring globals
`0x00cccbc8` and `0x00cccbd8` are separate objects with separate uses.
Consequently this pointer stays zero, the packet loop never reaches the
receiver constructor, and the derived receiver destructor
(`0x00633690` through `0x006336e0`) has no instance. The receiver's unique
virtual methods are unreachable. DirectPlay Voice at `0x0049c130` remains
part of the multiplayer platform contract.

## Exe proxy consumers and selector bounds

Exe proxies are owned by the static music/effect headers and the animation
AMB factory (`0x00402480`). The factory constructs its AMB, loads it, adds
it to effects channel one, and only then publishes it for playback. Wave
construction assigns channel sixteen; mixer add is the only writer that
assigns a live channel, and its callers use zero or one. Removal restores
sixteen. The DLL receives the inner object, or the address of the inner
pointer field for creation; it never receives an exe header's channel field.
Thus `Play`'s channel-below-sixteen guard can pass only zero or one to the
paused/disabled queries. This also covers stream Play. The direct query and
unpause calls in preferences pass zero or one themselves.

`SetType` (`0x005fa000`) has only constructor calls: Wave passes one, AMB
passes five, and the unreachable Voice Rx constructor passes six. There
is no virtual SetType call on an exe proxy. A scan of every indirect
`+0x50` call/jump finds 24 sites: the one-argument game calls are Unit/Tile
methods (`0x00461956`, `0x004fe69c`, `0x005d719d`, `0x005d760d`,
`0x005d7aed`, `0x005e9b81`, `0x005ea85b`, `0x005f7031`, `0x005f70d9`),
whose receivers come from Unit/Map/Tile accessors. The remaining sites
operate on City/Unit methods, DirectPlay COM, window rectangles or jgl
surfaces/sprites, or forward the raw DLL device's no-argument `+0x50`
method (`0x005f9009`); their argument counts also differ from SetType's
one. The extra proxy vtable at `0x006726c8` is the derived Voice Rx class,
assigned only at `0x00633231` and `0x006334c4` in the dead constructor chain.

The only exe pan-setter caller, `0x004d7f11`, passes `rand()%127-63`, and
the game CRT's `rand` returns zero through 32767. The pan-clamping arms
are therefore unused. Pitch has wider caller values: `0x00589a70` caps
`floor(Player::score * 0.004f)` only above, at thirteen. Scores are read as
floats without a lower clamp. At `0x0058a05d`, a score of -5000 produces
pitch -1500; a score of -1e9 produces index -4000001, whose wrapped
multiplication by 1000 is 294966296, followed by the stored float 1/14 and
truncation to 21069022. Those inputs reach both pitch clamps.
