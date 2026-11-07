"""The exe's sound headers after startup or load, with DLL method boundaries.

Stored channel volumes are 0..127; setter inputs include unchecked INI
integers. Pan is -63..63, and channels are 0/1 or
16 (unassigned). Device/proxy nulls describe before creation or after unload.
No world creates the unused wave-input, MIDI-file, or Voice Rx paths.
"""
from __future__ import annotations

import struct

from . import answers, ranges
from .state import Sparse
from .harness import DATA

CREATED = DATA + 0x168
DEVICE = DATA + 0x16c
FIRST_CELL = DATA + 0x174
LAST_CELL = DATA + 0x178

KINDS = {name: 8 for name in (
    "audio-proxy", "audio-proxy-memory", "audio-device", "audio-device-memory", "audio-channel",
    "audio-channel-index", "audio-volume", "audio-pan", "audio-pitch", "audio-time",
    "audio-flags", "audio-loop", "audio-type", "audio-frequency", "audio-filename",
    "audio-delete", "audio-member", "audio-linked-proxy", "audio-state", "audio-module-state",
    "audio-object-out", "audio-inner", "audio-add-member", "audio-channel-memory", "audio-list", "audio-playlist", "audio-amb",
    "audio-create-name", "audio-create-type", "audio-external-position", "audio-fade-target", "audio-fade-start", "audio-fade-duration", "audio-policy-static-state", "audio-static-state", "audio-playlist-proxy", "audio-playlist-proxy-memory", "audio-input-device", "audio-midi-device")}
ORDER = ["audio-playlist", "audio-amb", "audio-state", "audio-module-state", "audio-object-out", "audio-inner", "audio-add-member", "audio-channel-memory", "audio-list", "audio-device", "audio-device-memory", "audio-proxy", "audio-proxy-memory", "audio-channel",
         "audio-linked-proxy", "audio-member", "audio-channel-index", "audio-volume", "audio-pan",
         "audio-pitch", "audio-time", "audio-flags", "audio-loop", "audio-type", "audio-frequency",
         "audio-filename", "audio-delete"]
ORDER += ["audio-external-position", "audio-fade-target", "audio-fade-start", "audio-fade-duration", "audio-policy-static-state", "audio-create-name", "audio-create-type", "audio-static-state", "audio-playlist-proxy", "audio-playlist-proxy-memory", "audio-input-device", "audio-midi-device"]
GUEST_NAMES = tuple([f"audio_ok{n}" for n in range(5)] + ["audio_type", "audio_playing", "audio_length", "audio_flags", "audio_create", "audio_device_create",
             "audio_export0", "audio_export1", "audio_export2", "audio_version",
             "audio_manager_create", "audio_manager_delete", "audio_unlink", "audio_load", "audio_loaded", "audio_looping"])
GUESTS = {kind: tuple((name, None) for name in GUEST_NAMES) for kind in KINDS}


def callbacks():
    from .gen_overrides import Guest
    out = {f"audio_ok{n}": Guest(n, ("xor eax,eax", f"ret {n*4}" if n else "ret"), this=True,
                                    returns=answers.one_of(0, why="the live sound DLL accepts these valid header values"))
           for n in range(5)}
    for name, offset, result in (
        ("type", 0x54, answers.one_of(1, 5, 8, why="the game creates wave, AMB and playlist sounds")),
        ("playing", 0x70, answers.one_of(0, 1, why="sound.dll IsPlaying is a boolean")),
        ("length", 0x64, answers.span(0, (1 << 31)-1, why="the DLL returns its loaded sample length in milliseconds")),
        ("flags", 0x58, answers.span(0, 0x7ff, why="sound.dll flags retain the documented wave creation bits"))):
        out[f"audio_{name}"] = Guest(0, (f"mov eax,dword ptr [ecx+{offset}]", "ret"), this=True, returns=result)
    out["audio_playing"] = Guest(0, ("cmp dword ptr [ecx+0x54],8", "je 1f", "mov eax,dword ptr [ecx+0x70]",
                                    "ret", "1:", "mov eax,dword ptr [ecx+0x10c]", "ret"), this=True,
                                   returns=answers.one_of(0, 1, why="sound.dll IsPlaying is a boolean"))
    for name, nargs, pointer in (("audio_create", 3, CREATED), ("audio_device_create", 2, DEVICE)):
        out[name] = Guest(nargs, ("push edx", "mov edx,dword ptr [esp+8]",
                                  f"mov eax,dword ptr [{pointer:#x}]", "mov dword ptr [edx],eax",
                                  "pop edx", "xor eax,eax", "ret"),
                          returns=answers.one_of(0, why="the initialized DLL creates this supported sound/device type"))
    for nargs in range(3):
        out[f"audio_export{nargs}"] = Guest(nargs, ("xor eax,eax", "ret"),
                                              returns=answers.one_of(0, why="sound.dll's exported operation succeeds"))
    out["audio_version"] = Guest(0, ("mov eax,0x05000d01", "ret"),
                                    returns=answers.one_of(0x05000d01, why="the linked sound interface's fixed version"))
    out["audio_manager_create"] = Guest(1, ("cmp dword ptr [ecx+0x14],0", "jne 1f",
                                                   f"mov eax,dword ptr [{DEVICE:#x}]", "mov dword ptr [ecx+0x14],eax",
                                                   "xor eax,eax", "ret 4", "1:", "mov eax,12", "ret 4"),
                                               this=True, returns=answers.one_of(0, 12, why="an exe device manager creates its absent DLL device, or reports already-created"))
    out["audio_manager_delete"] = Guest(0, ("mov dword ptr [ecx+0x14],0", "xor eax,eax", "ret"),
                                               this=True, returns=answers.one_of(0, why="deleting an initialized DLL device succeeds"))
    out["audio_load"] = Guest(1, ("mov eax,dword ptr [ecx+0x74]", "test eax,eax", "jnz 1f",
                                  "mov dword ptr [ecx+0x78],-1", "ret 4", "1:",
                                  "mov dword ptr [ecx+0x78],0", "ret 4"), this=True,
                               returns=answers.one_of(0, 8, why="wave decoding succeeds, or rejects a missing/invalid custom asset (SND_FILE)"))
    out["audio_loaded"] = Guest(0, ("mov eax,dword ptr [ecx+0x78]", "ret"), this=True,
                                 returns=answers.one_of(0, -1, why="a raw DLL wave is loaded after a successful decode"))
    out["audio_looping"] = Guest(0, ("mov eax,dword ptr [ecx+0x40]", "test eax,eax", "jz 1f",
                                    "mov eax,dword ptr [eax+0x30]", "neg eax", "ret", "1:",
                                    "cmp dword ptr [ecx+0x7c],1", "jne 2f", "mov eax,dword ptr [ecx+0x30]",
                                    "neg eax", "ret", "2:", "xor eax,eax", "ret"), this=True,
                                   returns=answers.one_of(0, -1, why="a loaded wave's looping flag, false without an inner sound"))
    out["audio_unlink"] = Guest(0, (
        "test byte ptr [ecx+0x44],2", "jz 5f", "push edx", "mov eax,dword ptr [ecx+0x48]",
        "mov edx,dword ptr [ecx+0x4c]", "test eax,eax", "jz 1f", "mov dword ptr [eax+0x4c],edx", "jmp 2f",
        "1:", "push ebx", f"mov ebx,dword ptr [{FIRST_CELL:#x}]", "mov dword ptr [ebx],edx", "pop ebx",
        "2:", "test edx,edx", "jz 3f", "mov dword ptr [edx+0x48],eax", "jmp 4f",
        "3:", "push ebx", f"mov ebx,dword ptr [{LAST_CELL:#x}]", "mov dword ptr [ebx],eax", "pop ebx",
        "4:", "mov dword ptr [ecx+0x48],0", "mov dword ptr [ecx+0x4c],0", "and dword ptr [ecx+0x44],-3", "pop edx",
        "5:", "xor eax,eax", "ret"), this=True,
        returns=answers.one_of(0, why="the proxy removes itself from the live sound list"))
    return out


def d(v):
    return struct.pack("<I", v & 0xffffffff)


def table(lay, st, guests, playlist=False):
    slots = {0x4: 1, 0x8: 1, 0xc: 0, 0x10: 1, 0x14: 0, 0x18: 1, 0x1c: 0, 0x20: 0,
             0x28: 0, 0x30: 0, 0x34: 3, 0x38: 0, 0x3c: 0, 0x40: 1, 0x44: 1,
             0x48: 1, 0x4c: 1, 0x54: 1, 0x58: 0, 0x5c: 0, 0x60: 0, 0x6c: 1,
             0x70: 0, 0x78: 0, 0x7c: 0, 0x80: 0, 0x84: 1 if playlist else 0, 0x88: 0 if playlist else 2, 0x8c: 1 if playlist else 0,
             0x98: 1, 0x9c: 1, 0xb8: 1, 0xbc: 0, 0xc0: 0, 0xc4: 3, 0xc8: 0,
             0xcc: 0, 0xd0: 1, 0xd4: 1, 0xd8: 3, 0xdc: 1, 0xe0: 1, 0xe4: 1,
             0xe8: 0, 0xec: 1, 0xf0: 2}
    slots[0x130] = 1
    data = Sparse(0x134)
    for slot, nargs in slots.items():
        data[slot:slot+4] = d(guests[f"audio_ok{nargs}"])
    for slot, name in ((0x78, "type"), (0x5c, "playing"), (0xc8, "length"), (0x70, "flags")):
        data[slot:slot+4] = d(guests[f"audio_{name}"])
    data[0x80:0x84] = d(guests["audio_unlink"])
    data[0x10:0x14] = d(guests["audio_load"])
    data[0x60:0x64] = d(guests["audio_loaded"])
    data[0x58:0x5c] = d(guests["audio_looping"])
    address = lay.place(len(data), 0)
    st.write(address, data)
    return address


def world(rng, lay, st, places, guests, ctx, edge):
    if "audio" in ctx:
        return ctx["audio"]
    amb = ctx["function"].startswith(("sound_amb_", "sound_stream_")) or ctx["function"] in ("sound_set_stream_loop", "sound_set_stream_position")
    vtable = table(lay, st, guests)
    playlist_vtable = table(lay, st, guests, playlist=True)
    filename = 0
    filenames = []
    objects = []
    loops = []
    modes = []
    for i in range(6):
        filename = lay.place(64, 0)
        filenames.append(filename)
        st.write(filename, b"Sounds\\Button.wav\0")
        object_size = 0x110 if i in (2, 4) else 0x90
        at = lay.place(object_size, 0)
        data = bytearray(object_size)
        mode = (0, 0x20, 0x62)[(edge + i) % 3] if edge is not None else rng.choice((0, 0x20, 0x62))
        if amb and i == 0: mode = 0
        modes.append(mode)
        loop = int(mode != 0)
        loops.append(loop)
        for offset, val in ((0, playlist_vtable if i == 2 else vtable), (4, rng.randrange(128)), (8, rng.randrange(-63, 64)),
                            (0x30, loop), (0x38, rng.choice((1, 30, 1000))), (0x3c, rng.choice((0, 1, 16))),
                            (0x50, filename), (0x44, (4, 4, 0, 4, 4, 4)[i]), (0x54, (1, 1, 8, 1, 1, 1)[i]),
                            (0x58, mode),
                            (0x5c, rng.randrange(-1200, 1201)), (0x60, 0x3f800000),
                            (0x64, rng.randrange(300000)), (0x68, 0), (0x70, rng.randrange(2))):
            data[offset:offset+4] = d(val)
        if i == 2:
            data[0x50:0x54] = d(0)
            data[0x58:] = bytes(len(data)-0x58)
            if ctx["function"] in ("sound_playlist_add", "sound_playlist_clear"):
                tracks = (0, 1, 39, 40)[edge % 4] if edge is not None else rng.choice((0, 1, 39, 40))
                for track in range(tracks):
                    name = lay.place(32, 0)
                    st.write(name, b"Sounds\\Custom.mp3\0")
                    data[0x58+track*4:0x5c+track*4] = d(name)
        st.write(at, data)
        objects.append(at)
    proxy, inner, playlist, other, addition, extra = objects
    st.write(addition + 0x3c, d(16))
    if edge == 2:
        st.write(addition, d(playlist_vtable))
        st.write(addition + 0x54, d(8))
    # A stored menu/credits proxy stays linked when muted; ordinary samples
    # unlink on unload. No caller requests timed deferred playback.
    live = bool(edge is None and rng.randrange(2) or edge in (1, 3, 5, 7))
    st.write(proxy + 0x40, d(inner if live else 0))
    stored = modes[0] == 0x62
    st.write(proxy + 0x44, d((0x2b if live else 0x28) if amb else (6 if stored else 7) if live else (6 if stored else 4)))
    if amb:
        st.write(proxy + 0x54, d(5))
        st.write(proxy + 0x58, d(1))
        st.write(inner + 0x54, d(5))
    st.write(inner + 0x78, d(0xffffffff if live else 0))
    st.write(inner + 0x7c, d(1))
    st.write(inner + 0x30, d(loops[0]))
    if not live and edge in (2, 4, 6):
        st.write(inner + 0x74, d(8))
        st.write(filenames[0], b"Sounds\\Invalid.wav\0")
        st.write(filename, b"Sounds\\Invalid.wav\0")
    st.write(CREATED, d(inner))
    device = lay.place(0x24, 0)
    device_vtable = lay.place(0x78, 0)
    device_table = Sparse(0x78)
    for slot, nargs in ((0x10, 2), (0x14, 0), (0x74, 0)):
        device_table[slot:slot+4] = d(guests[f"audio_ok{nargs}"])
    st.write(device_vtable, device_table)
    st.write(device, d(device_vtable) + bytes(0x20))
    st.write(DEVICE, d(device))
    manager = lay.place(0x1e4, 0)
    manager_data = bytearray(0x1e4)
    manager_vtable = lay.place(0x78, 0)
    manager_table = Sparse(0x78)
    for slot, name in ((4, "audio_manager_create"), (8, "audio_manager_delete"), (0x10, "audio_ok2"),
                        (0x14, "audio_ok0"), (0x74, "audio_ok0")):
        manager_table[slot:slot+4] = d(guests[name])
    st.write(manager_vtable, manager_table)
    manager_data[:4] = d(manager_vtable)
    manager_data[0x14:0x18] = d(device if live else 0)
    manager_data[8:12] = d(127)
    for i in range(16):
        ch = 0x24+i*0x1c
        manager_data[ch] = 1
        manager_data[ch+1] = 1 if edge == 3 and i == 1 else 0
        if edge in (0, 2, 4, 6) and i < 2: manager_data[ch] = 0
        manager_data[ch+4:ch+8] = d(rng.randrange(128))
        manager_data[ch+8:ch+12] = d(places.get("sound_member_vtable", 0))
    topology = edge % 5 if edge is not None else rng.randrange(5)
    channel_sounds = ((), (proxy,), (proxy, other, extra), (other, proxy, extra), (other, extra, proxy))[topology]
    st.write(proxy + 0x3c, d(1 if channel_sounds else 16))
    for index, sounds in ((0, () if topology == 0 else (playlist,)), (1, channel_sounds)):
        if not sounds:
            continue
        nodes = [lay.place(12, 0) for _ in sounds]
        for j, (node, sound) in enumerate(zip(nodes, sounds)):
            st.write(node, d(nodes[j-1] if j else 0) + d(nodes[j+1] if j+1 < len(nodes) else 0) + d(sound))
            st.write(sound+0x3c, d(index))
        ch = 0x24+index*0x1c
        manager_data[ch+0xc:ch+0x10] = d(nodes[0])
        manager_data[ch+0x10:ch+0x14] = d(nodes[-1])
        manager_data[ch+0x18:ch+0x1c] = d(len(nodes))
    st.write(manager, manager_data)
    if "sound_wave_manager" in places:
        st.write(places["sound_wave_manager"], manager_data)
    live_sounds = tuple(p for p in channel_sounds if live or modes[objects.index(p)] == 0x62)
    for i, sound in enumerate(live_sounds):
        if sound != proxy:
            stored_member = modes[objects.index(sound)] == 0x62
            if live:
                raw = lay.place(0x90, 0)
                st.write(raw, d(vtable) + bytes(0x50) + d(1) + bytes(0x38))
                st.write(sound + 0x40, d(raw))
            st.write(sound + 0x44, d(6 if stored_member else 7))
        st.write(sound + 0x48, d(live_sounds[i-1] if i else 0))
        st.write(sound + 0x4c, d(live_sounds[i+1] if i+1 < len(live_sounds) else 0))
    if (live or stored) and proxy not in live_sounds:
        live_sounds = (proxy,)
    if "sound_first" in places: st.write(places["sound_first"], d(live_sounds[0] if live_sounds else 0))
    if "sound_last" in places: st.write(places["sound_last"], d(live_sounds[-1] if live_sounds else 0))
    st.write(FIRST_CELL, d(places.get("sound_first", lay.place(4, 0))))
    st.write(LAST_CELL, d(places.get("sound_last", lay.place(4, 0))))
    exports = [guests["audio_create"], guests["audio_export1"], guests["audio_export2"], guests["audio_export0"],
               guests["audio_device_create"], guests["audio_export0"], guests["audio_device_create"], guests["audio_export0"],
               guests["audio_device_create"], guests["audio_export0"], guests["audio_version"]]
    if "sound_exports" in places: st.write(places["sound_exports"], b"".join(d(v) for v in exports))
    startup = ctx["function"] in ("sound_channel_construct", "sound_input_manager_construct", "sound_midi_manager_construct", "sound_wave_manager_construct", "sound_device_construct", "sound_wave_device_create", "sound_open_device", "sound_playlist_proxy_construct", "sound_playlist_proxy_destroy")
    initialized = 0 if startup or ctx["function"] in ("sound_object_create", "sound_shutdown", "sound_wave_load", "sound_proxy_load", "sound_wave_deferred_load", "sound_wave_preload", "sound_amb_load") and not live_sounds else 1
    device_lifetime = ctx["function"].startswith(("sound_device_", "sound_wave_device_", "sound_midi_device_")) or ctx["function"] in ("sound_wave_manager_destroy", "sound_midi_manager_destroy")
    if device_lifetime:
        initialized = int(live)
    module = 0 if ctx["function"] in ("sound_library_load", "sound_open_device") else 1
    if not module:
        initialized = 0
        if "sound_exports" in places:
            st.write(places["sound_exports"], bytes(11 * 4))
    if initialized:
        # Muting/unloading an individual sample does not close the output
        # device established by SoundOpenDevice's successful Initialize.
        st.write(manager + 0x14, d(device))
        if "sound_wave_manager" in places:
            st.write(places["sound_wave_manager"] + 0x14, d(device))
    if "sound_initialized" in places: st.write(places["sound_initialized"], d(initialized))
    if "sound_module" in places: st.write(places["sound_module"], d(module))
    if not module: ctx["first-results"] = [1] + exports
    devices = {}
    for name in ("sound_midi_manager", "sound_input_manager"):
        header = bytearray(0x24)
        header[:4] = d(places.get(name + "_vtable", manager_vtable))
        header[8:12] = d(127)
        header[0x14:0x18] = d(device if name == "sound_midi_manager" and (initialized or live) else 0)
        at = lay.place(0x24, 0)
        st.write(at, header)
        devices[name] = at
        if name in places: st.write(places[name], header)
    ctx["audio"] = dict(proxy=proxy, inner=inner, playlist=playlist, manager=manager, filename=filename,
                        channel=manager+0x24+(0x1c if topology > 1 else 0), member=proxy, addition=addition, initialized=initialized, module=module,
                        midi=devices["sound_midi_manager"], input=devices["sound_input_manager"], live=live)
    return ctx["audio"]


def value(rng, lay, st, base, edge, places, guests, ctx):
    if base == "audio-policy-static-state":
        for name, count in (("unused_playlist_proxy",1),("menu_music",1),("credits_music",1),
                            ("unit_sounds",5),("interface_sounds",63),("diplomacy_sounds",3),
                            ("notification_sound",1),("ambient_sound",1),("diplomacy_music",1),("title_music",1)):
            if name not in places: continue
            data = bytearray(0x110 if name == "unused_playlist_proxy" else count*0x6c)
            for i in range(count):
                for offset, item in ((0, places["sound_playlist_proxy_vtable"] if name == "unused_playlist_proxy" else places["sound_wave_vtable"]),
                                     (4,127),(0x38,1000),(0x3c,16),(0x44,4),(0x54,1),(0x60,0x3f800000)):
                    data[i*0x6c+offset:i*0x6c+offset+4] = d(item)
            st.write(places[name], data)
        return 0
    if base == "audio-static-state":
        for name, wave in (("sound_wave_manager", True), ("sound_midi_manager", False), ("sound_input_manager", False)):
            if name not in places:
                continue
            data = bytearray(0x1e4 if wave else 0x24)
            vtable = "sound_wave_manager_vtable" if wave else "sound_midi_manager_vtable" if name.startswith("sound_midi") else "sound_input_manager_vtable"
            data[:4] = d(places[vtable])
            data[8:12] = d(127)
            if wave:
                for i in range(16):
                    ch = 0x24+i*0x1c
                    data[ch] = 1
                    data[ch+4:ch+8] = d(127)
                    data[ch+8:ch+12] = d(places["sound_member_vtable"])
            st.write(places[name], data)
        return 0
    if base in ("audio-playlist-proxy", "audio-playlist-proxy-memory"):
        at = lay.place(0x110, 0)
        if base.endswith("-memory"):
            st.write(at, rng.randbytes(0x110))
        else:
            data = bytearray(0x110)
            for offset, item in ((0, places["sound_playlist_proxy_vtable"]), (4, 127), (0x38, 1000),
                                 (0x3c, 16), (0x44, 4), (0x54, 1), (0x60, 0x3f800000)):
                data[offset:offset+4] = d(item)
            st.write(at, data)
        return at
    w = world(rng, lay, st, places, guests, ctx, edge)
    ctx["allocations-hold"] = True
    if base == "audio-state":
        if ctx["function"].startswith(("sound_device_", "sound_wave_device_", "sound_midi_device_")) or ctx["function"] in ("sound_wave_manager_destroy", "sound_midi_manager_destroy"):
            ranges.reached(st, "g:sound_initialized", "device creation/initialization precedes sound_initialized=1 in SoundOpenDevice5f9c50, while successful startup retains its device; shutdown clears initialized and the device before process-static destruction; Bink queries GetDirectSound even after NoSound/SDL startup failure (docs/re/engine-audio.md)")
        if ctx["function"] in ("sound_object_create", "sound_wave_load", "sound_amb_load", "sound_wave_deferred_load"):
            ranges.reached(st, "g:sound_initialized", "SDL audio-device failure leaves sound uninitialized; interface loading still invokes CreateSound via WaveLoad5faa1a, which returns1 without creating an inner")
        return w["initialized"]
    if base == "audio-module-state": return w["module"]
    if base == "audio-inner": return w["inner"]
    if base == "audio-add-member": return w["addition"]
    if base == "audio-object-out":
        p = lay.place(4, 0)
        st.write(p, d(0))
        return p
    if base == "audio-playlist": return w["playlist"]
    if base == "audio-amb":
        st.write(w["proxy"]+0x54, d(5))
        st.write(w["inner"]+0x54, d(5))
        st.write(w["proxy"]+0x58, d(1))
        st.write(w["proxy"]+0x44, d(0x2b if w["live"] else 0x28))
        return w["proxy"]
    if base == "audio-proxy": return w["proxy"]
    if base == "audio-linked-proxy": return w["proxy"]
    if base == "audio-device": return w["manager"]
    if base == "audio-input-device": return w["input"]
    if base == "audio-midi-device": return w["midi"]
    if base == "audio-channel": return w["channel"]
    if base == "audio-list": return w["channel"]+8
    if base == "audio-member": return w["member"]
    if base.endswith("-memory"):
        size = 0x1c if base == "audio-channel-memory" else 0x1e4 if base == "audio-device-memory" else 0x6c
        p = lay.place(size, 0)
        st.write(p, rng.randbytes(size))
        return p
    if base == "audio-create-name":
        kind = (1, 5, 8)[edge % 3] if edge is not None else rng.choice((1, 5, 8))
        ctx["audio-create-type"] = kind
        ranges.reached(st, "s1", "WaveLoad5faa1a and AMBLoad5fbb0c pass a filename; map music536112 passes NULL for its playlist")
        return 0 if kind == 8 else w["filename"]
    if base == "audio-create-type":
        ranges.reached(st, "s2", "WaveLoad5faa1a creates type1, AMBLoad5fbb0c creates type5, and map music536112 creates type8")
        return ctx["audio-create-type"]
    if base == "audio-filename": return w["filename"]
    values = {"audio-channel-index": (0, 1), "audio-volume": (-2147483648, -1, 0, 1, 63, 127, 128, 2147483647),
              "audio-pan": (-63, -62, -1, 0, 1, 62, 63), "audio-pitch": (-1500, -1200, -1, 0, 1, 1200, 21069022),
              "audio-time": ((1, 30, 1000, 3000, 0xffffffff) if ctx["function"] == "sound_set_stream_position" else (2000, 3000, 5000) if ctx["function"] == "sound_fade_out" else (1000, 2000, 3000, 5000)), "audio-loop": (1,), "audio-type": (1, 5),
              "audio-frequency": (0,), "audio-flags": (0, 0x102, 0x506),
              "audio-delete": (0, 1)}
    if base == "audio-volume":
        ranges.reached(st, "s1" if ctx["function"] == "sound_mixer_set_volume" else "s0",
                       "Unchecked INI main/music/effects integers reach MixerSetVolume (54f58d,54f5bc) and interface sample SetVolume (536704) before its channel is assigned")
    if base == "audio-pan":
        ranges.reached(st, "s0", "4d7f11 passes CRT rand()%127-63; rand includes zero and 126")
    if base == "audio-pitch":
        ranges.reached(st, "s0", "589a70 caps floor(Player.score*.004f) only above 13; 58a05d multiplies its signed index by 1000 with wrap, then float 1/14, permitting both pitch clamps")
    if base == "audio-time" and ctx["function"] == "sound_set_stream_position":
        ranges.reached(st, "s0", "402597 passes unsigned FLC totalMilliseconds/frames (u32 at6c/u16 at62), with no upper bound and zero when no FLC; divisor one permits every u32")
    if base == "audio-time" and ctx["function"] == "sound_set_fade_time":
        ranges.reached(st, "s0", "proxy constructor5f9f3d sets1000; FadeOut callers pass2000/3000/5000 through the same virtual setter")
    if base == "audio-channel-index" and ctx["function"] == "sound_mixer_disabled":
        ranges.reached(st, "s0", "Play5fa6f4 checks the proxy channel; MixerAdd assigns music0 or effects1")
    if base == "audio-channel-index" and ctx["function"] in ("sound_mixer_enable", "sound_mixer_disable"):
        ranges.reached(st, "s0", "preferences effects/music callbacks at588d70/588ec0 enable/disable channel1/0")
    if base == "audio-external-position":
        ranges.reached(st, "s0", "402597 synchronizes AMB playback to FLC frames; a u16 frame count allows indices0..65534")
        return (0,1,31,63,255,1023,65534)[edge % 7] if edge is not None else rng.randrange(65535)
    if base in ("audio-fade-target", "audio-fade-start", "audio-fade-duration"):
        if "audio-fade-target" not in ctx:
            ctx["audio-fade-target"] = (0,-1)[edge % 2] if edge is not None else rng.choice((0,-1))
        if base == "audio-fade-target": return ctx["audio-fade-target"] & 0xffffffff
        if base == "audio-fade-start": return (-1 if ctx["audio-fade-target"] == 0 else 0) & 0xffffffff
        # The fades' times: 1500 (0x00505d7c), 2000 (0x004e2981, 0x004e2a19,
        # 0x00505dd1) and 3000 (0x00505be0).
        return (1500,2000,3000)[edge % 3] if edge is not None else rng.choice((1500,2000,3000))
    choices = values[base]
    return (choices[edge % len(choices)] if edge is not None else rng.choice(choices)) & 0xffffffff
