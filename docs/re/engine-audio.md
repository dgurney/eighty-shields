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
At `0x0054fe11` and `0x0056c48d`, that argument is pushed before the
argumentless JGL HWND query, then retained below the HWND for the sound
call. The handwritten front-end passes HWND and flags explicitly.
Wave-input creation requires flag 8 in `0x005f9c50`; it is never taken.
The MIDI manager is created with flags 0, so there is no MIDI-file
playback. The DLL's AMB sequencer still uses its own MIDI-event semantics;
that is separate from opening a MIDI output device. The wave-input global
has no writer of an object except its gated creation call. Constructors
and exit destructors of its empty static manager are still reached.

A successful sound initialization retains its Wave device even when no
individual sample is loaded. Muting a channel and unloading its samples do
not close that device. The differential worlds preserve this relationship
and initialize each constructed channel's embedded list vtable.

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

## Wave creation modes and retained ownership

Wave Open (`0x005fabb0`) receives flags zero from the interface and unit
sample loaders, `0x102` from diplomacy (`0x00505c16`/`0x00505d45`), and
`0x506` from the menu and credits setup (`0x00537540`). Configure's only
exe-proxy virtual caller is Open's `+0x88` call at `0x005fabc2`. The other
indirect `+0x88` sites act on Unit/Tile, DirectPlay, containers, window and
jgl objects; the two sound forwards at `0x005fb469` and `0x005fbd99` take
raw DLL stream/voice receivers. The map-music poll at `0x00535eac` uses the
raw type-eight playlist's no-argument IsBusy slot.

These modes produce internal wave flags zero, `0x20`, or `0x62`. Neither
constructor nor another writer takes the address of that field outside the
proxy methods. In particular no game requests the timed deferred flag
`0x10`, nor modes `1`, `4` or `8`. Play's tick-count branch, IsPlaying's
elapsed-time branches, and the flag translations for those modes therefore
have no game caller. DeferredLoad is also called explicitly by unit-sound
playback, which supplies the name saved by Configure; its mode translations
still obey the same bounds.

The stored `0x506` objects remain in the global list when muted, although
their inner pointer is cleared. Their exe loaded bit remains zero because
Open skips the exe Load method. Ordinary loaded samples have flags seven;
unloading them removes the global-list membership and clears their inner.
Tests derive those fields from these histories instead of varying their
bits independently.

Failure to open the host audio device is allowed. Subsequent WaveLoad or
AMBLoad reaches CreateSound while initialized is zero, and gets error one
without creating an inner object. DeleteSound has a stricter precondition:
map-music cleanup checks the pointer returned by a successful CreateSound;
wave/AMB cleanup deletes only a successfully created inner. SoundShutdown
performs deletion before closing the library and clearing initialized.
Failed startup owns no DLL sounds. Thus the DeleteSound initialized-zero
arm has no caller with an owned object.

## Music and preferences

The game-level policy keeps the original two playlist pointers: the current
map music and a removed playlist fading out until it stops. Custom
`text\music.txt` lines are trimmed and added in order; their count keeps
increasing even when the forty-slot playlist rejects extra entries. The
original leaves the successful text stream open. Built-in tracks retain
the era/culture ordering and introduction sequence, without new random
draws. Replacing map music does not update the saved scenario-name buffer;
that original omission is retained.

Preferences previews retain both the live slider doubles and the saved
integer settings. On cancellation the original restores the music double
from the global setting but the slider position from its saved value; it
also keeps the preview's main-volume fraction when recomputing channel
volumes. These details affect subsequent callbacks and are preserved.
The effect and music toggles update channels one and zero independently,
and combine their checked states for the All Sounds checkbox. Multiplayer
polling and the preference packet remain reachable service boundaries.

## Remaining exe sound entry points

The audit follows the exe's objects, rather than treating the DLL's slots
or the absence of a replay call as an invocation of an exe wrapper. There
are three kinds of published proxy: static Wave headers, heap Wave headers
created by the unit-art loader, and heap AMB headers belonging to animation
instances. The separate type-eight playlist returned by `create_sound` is
a DLL object, not an instance of the unused exe playlist proxy.

The static Wave headers are the interface array, the five unit sounds,
menu/credits/title music, diplomacy, notification and ambient sounds.
Their addresses are used directly by the loading/playback functions and
stored in the mixer's member lists or window sound hooks. A raw-data scan
finds no stored pointers into these headers. The hook writers in game
setup (`0x0055196c`, `0x005519c8`), preferences (`0x00588912`) and the replay
list (`0x0058cea3`) publish Wave headers; window open/close/input dispatch
uses the hook's fixed no-argument `+0x1c` Play method.

The heap Wave creator is `0x0040561f`: allocate `0x6c`, construct at
`0x0040563b`, then call `+0x90` Open at `0x00405675` with flags zero. It
adds the result to effects channel one and stores it in the unit-art
sound vector (`+0x17c`, count `+0x184`). Play/stop/query at
`0x0040598e`, `0x004059a5`, `0x004059c6` and `0x004059d1` use `+0x1c`,
`+0x5c` and `+0x20`. Destruction at `0x00404579` uses deleting slot zero
with flag one. The vector is not handed to the sound DLL.

The AMB creator is `0x00402480`: allocate `0x60`, call its constructor at
`0x00402512`, invoke the derived `+0xc4` Open at `0x00402535`, add it to
channel one, set frame duration at `0x00402597`, and publish it in the
animation's nineteen pointers at `+0x138`. The relevant dispatch sites are:

| Exe receiver | Sites | Slots |
|---|---|---|
| AMB instance | `0x004027f5`, `0x0040293c`, `0x0040294f` | Stop `0x20`, IsPlaying `0x5c`, Play `0x1c` |
| AMB frame synchronization | `0x00402b88`, `0x00402d13`, `0x004033b9` | `0x130`, after the AMB type-bit test |
| AMB lifetime | `0x004023f5`, `0x004025bc`, `0x004025dd`, `0x004025f1`, `0x00403108` | deleting slot zero, flag one |
| Mixer member | Add/SetVolume, Enable, Pause, Disable | GetType `0x78`; volume `0x40` or raw-playlist `0x8c`; Load `0x10`; Stop `0x20`; Unload `0x14` |
| Global live list | Unload/destruction/shutdown | unlink `0x80`, or deletion of its raw DLL inner |

The other indirect calls in the animation code have different receivers:
for example `0x0040634e`/`0x00406b9f` call a named-art item's `+0x18` and
immediately read the returned string; `0x00406466` calls the two-argument
method of the object made by `0x004046c0`. These cannot invoke a sound's
one-argument fade-field setter. Calls made inside live proxy methods also
have fixed slots: flag/configuration helpers, loop/pitch/pan/volume,
loaded/playing queries, fades, filename loading and unlinking. None selects
a virtual slot from an asset or a user's integer.

Only an inner-pointer output cell, a raw DLL sound/device, filenames and
scalar settings cross the sound DLL boundary. The DLL never receives an
exe proxy or exe manager pointer. It therefore cannot call an inherited
exe method that these game consumers do not dispatch. This distinction
also rules out using a raw playlist's `+0x84`/`+0x88` operations as evidence
for the exe stream wrappers at the same offsets.

The Wave/MIDI/input manager address audit is smaller and complete: all
references to their full global ranges are direct known-method receivers
(`mov ecx,<manager>`), apart from the music-enabled byte write at
`0x0053760d` and the three scalar channel-volume reads at `0x005fa3f6`,
`0x005fb053`, `0x005fb286`. There are no stored manager pointers or data
references to them. Constructor results are consumed by their derived
constructor/static startup wrapper and never published. The live virtual
self-calls are Wave Initialize's Create/Delete (`+4`, `+8`); calls through
`inner` use the DLL's Initialize/Shutdown/GetDirectSound (`+0x10`, `+0x14`,
`+0x74`). The other 32 inherited manager methods have no consumer.

The channel list's sole vtable method, deleting destructor `0x005f9b00`,
is unused too. All its instances are embedded at `+8` in the manager's
sixteen channels. The channel destructor clears the list directly and
never invokes its deleting slot. The unused exe playlist is likewise one
static object at `0x00a52050`; only its explicit startup/exit thunks use
it. Its deleting destructor `0x005faf90` has no heap instance.

The base, proxy and MIDI-file-stream vtables are assigned only during
construction/destruction of the published derived objects. The only
stream-constructor caller is the AMB constructor (`0x005fba63`), which
replaces that table before publishing the object. Thus the stream-only
Load/Open entries `0x005fb740`/`0x005fb7a0` have no receiver. No temporary
base object escapes its synchronous lifecycle call. In particular
`0x005fa1c0` (shared `+8` fade-field setter) has no invocation: no published
sound consumer uses that slot, and a base vtable has no published instance.
The helper `0x005fb6c0` is called only by the unused stream/AMB `+0xbc`
wrapper at `0x005fb660`.

This leaves 124 original entries outside the readable implementations:
32 unused manager slots, six input-device entries, one embedded-list
and one static-playlist deleting destructor, 67 unused Wave/AMB/shared
proxy slots, two stream-only Load/Open entries, their one unused helper,
eleven dead Voice receiver entries, two IFC helpers behind the absent
capability, and the fixed-version warning. For every one, the remaining
address references are its known receiver vtables or the explicitly
listed dead callers; none has another immediate code-address escape or a
raw-data reference outside those tables. The input, Voice, IFC and DLL
version bounds are described above. These entries are excluded for those
receiver/caller reasons, not because golden sessions did not call them.
`areas.toml` lists the 122 of them in the engine's run as
`unused_exe_sound`, entries that nothing reaches, whose bodies trap: all
but the two IFC helpers (0x0060bbb0, 0x0060bc50), which go with the
force-feedback code.
