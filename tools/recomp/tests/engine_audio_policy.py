"""Music policy worlds with separate DLL allocations and constructed preferences."""
from __future__ import annotations

import struct
from . import answers, engine_audio, files, ranges, hall_of_fame
from .state import Sparse
from . import world as objects
from .harness import DATA

POOL = DATA + 0x17c
KINDS = {name: 8 for name in ("audio-preferences", "audio-preferences-memory", "audio-policy-state", "audio-players",
         "audio-preference-enable", "audio-preference-all", "audio-effect-id", "audio-unit-index", "audio-event",
         "audio-player", "audio-era", "audio-introduction", "audio-command", "audio-key")}
KINDS["audio-effect-id"] = 48
ORDER = ["audio-policy-state", "audio-preferences", "audio-preferences-memory", "audio-players", "audio-preference-enable",
         "audio-preference-all", "audio-effect-id", "audio-unit-index", "audio-event", "audio-player", "audio-era", "audio-introduction", "audio-command", "audio-key"]
PROXY_SLOTS = {
    4:"sound_set_fade_time",0x10:"sound_wave_load",0x14:"sound_wave_unload",0x1c:"sound_play",0x20:"sound_proxy_stop",
    0x28:"sound_start_fade",0x34:"sound_fade_parameters",0x40:"sound_stream_set_volume",0x44:"sound_set_pan",0x48:"sound_set_loop",
    0x58:"sound_loop",0x5c:"sound_is_playing",0x60:"sound_proxy_is_loaded",0x6c:"sound_set_flags",0x70:"sound_flags",0x78:"sound_type",
    0x7c:"sound_mark_live",0x80:"sound_unlink",0x84:"sound_wave_preload",0x88:"sound_wave_configure",0x8c:"sound_wave_deferred_load",
    0x9c:"sound_set_pitch",0xc8:"sound_length",0xec:"sound_set_frequency",
}
COPIED = tuple(dict.fromkeys(PROXY_SLOTS.values()))
COPYING = frozenset(KINDS)
POLICY_GUESTS = ("policy_create", "policy_playing", "policy_load", "policy_loaded", "policy_looping", "policy_queue", "policy_width", "policy_height")
GUESTS = {kind: tuple((name, None) for name in engine_audio.GUEST_NAMES + POLICY_GUESTS) for kind in KINDS}


def d(v): return struct.pack("<I", v & 0xffffffff)


def callbacks():
    from .gen_overrides import Guest
    return {
        "policy_width": Guest(0,("mov eax,1024","ret"),this=True,returns=answers.one_of(1024,why="the stock preferences background is1024 pixels wide")),
        "policy_height": Guest(0,("mov eax,768","ret"),this=True,returns=answers.one_of(768,why="the stock preferences background is768 pixels tall")),
        "policy_queue": Guest(1,("cmp dword ptr [ecx+0x22c],0", "jne 3f", "mov eax,dword ptr [esp+4]",
            "cmp eax,40", "jae 1f", "cmp dword ptr [ecx+eax*4+0x58],0", "je 2f",
            "mov dword ptr [ecx+0x22c],1", "xor eax,eax", "ret 4", "1:", "mov eax,10", "ret 4",
            "2:", "mov eax,36", "ret 4", "3:", "mov eax,15", "ret 4"), this=True,
            returns=answers.one_of(0,10,15,36,why="playlist QueueTrack succeeds, reports an out-of-range/empty slot, or waits for a pending track")),
        "policy_create": Guest(3, ("push edx", "push ebx", f"mov ebx,dword ptr [{POOL:#x}]",
            "mov eax,dword ptr [ebx]", "inc dword ptr [ebx]", "mov eax,dword ptr [ebx+eax*4+4]",
            "mov edx,dword ptr [esp+12]", "mov dword ptr [edx],eax", "mov edx,dword ptr [esp+20]",
            "mov dword ptr [eax+0x54],edx", "cmp edx,8", "jne 1f", "mov edx,dword ptr [ebx+0x148]", "mov dword ptr [eax],edx", "1:", "pop ebx", "pop edx", "xor eax,eax", "ret"),
            returns=answers.one_of(0, why="each successful supported DLL creation returns a distinct allocation")),
        "policy_playing": Guest(0, ("mov eax,dword ptr [ecx+0x220]", "ret"), this=True,
            returns=answers.one_of(0,1,why="a raw sound is stopped or playing")),
        "policy_load": Guest(1, ("mov eax,dword ptr [ecx+0x224]", "test eax,eax", "jnz 1f",
            "mov dword ptr [ecx+0x228],-1", "ret 4", "1:", "mov dword ptr [ecx+0x228],0", "ret 4"), this=True,
            returns=answers.one_of(0,8,why="a custom asset can decode successfully or return SND_FILE")),
        "policy_loaded": Guest(0,("mov eax,dword ptr [ecx+0x228]", "ret"),this=True,
            returns=answers.one_of(0,-1,why="the raw sound's load result sets its loaded flag")),
        "policy_looping": Guest(0,("mov eax,dword ptr [ecx+0x30]", "neg eax", "ret"),this=True,
            returns=answers.one_of(0,-1,why="the raw sound's loop flag is boolean")),
    }


def policy_world(rng, lay, st, places, guests, ctx, edge):
    if "audio-policy" in ctx: return ctx["audio-policy"]
    image_vt=lay.place(0xe0,0);iv=Sparse(0xe0)
    iv[0xd8:0xdc]=d(guests["policy_width"]);iv[0xdc:0xe0]=d(guests["policy_height"]);st.write(image_vt,iv)
    image=lay.place(0x24,0);st.write(image,d(image_vt)+bytes(0x20));st.write(hall_of_fame.HOF_IMAGE,d(image))
    w = engine_audio.world(rng,lay,st,places,guests,ctx,edge)
    ctx["allocations-hold"] = True
    mapped = dict(guests)
    for a,b in (("audio_playing","policy_playing"),("audio_load","policy_load"),
                ("audio_loaded","policy_loaded"),("audio_looping","policy_looping")):
        mapped[a] = guests[b]
    wave_vt = engine_audio.table(lay,st,mapped)
    raw_wave_vt = wave_vt
    proxy_vt = engine_audio.table(lay,st,mapped)
    for slot,name in PROXY_SLOTS.items():st.write(proxy_vt+slot,d(guests[f"copy:{name}"]))
    playlist_vt = engine_audio.table(lay,st,mapped,playlist=True)
    st.write(playlist_vt+0x84,d(guests["policy_queue"]))
    def raw(kind=1, playing=0):
        at=lay.place(0x230,0);data=bytearray(0x230)
        for off,v in ((0,playlist_vt if kind==8 else wave_vt),(4,127),(0x38,1000),(0x3c,16),(0x54,kind),(0x220,playing)):
            data[off:off+4]=d(v)
        data[0x228:0x22c]=d(0xffffffff if playing else 0)
        st.write(at,data);return at
    pool=lay.place(4+80*4+8,0)
    st.write(pool,d(0)+b"".join(d(raw()) for _ in range(80))+d(raw_wave_vt)+d(playlist_vt))
    st.write(POOL,d(pool))
    if "sound_exports" in places:
        exports=[guests["policy_create"],guests["audio_export1"],guests["audio_export2"],guests["audio_export0"],
                 guests["audio_device_create"],guests["audio_export0"],guests["audio_device_create"],guests["audio_export0"],
                 guests["audio_device_create"],guests["audio_export0"],guests["audio_version"]]
        st.write(places["sound_exports"],b"".join(d(x) for x in exports))
    active=bool(edge is None and rng.randrange(2) or edge in (1,3,5,7))
    live=[];channels=[[],[]]
    for name,count,index in (("interface_sounds",63,1),("menu_music",1,0),("credits_music",1,0),
          ("diplomacy_music",1,0),("unit_sounds",5,1),("ambient_sound",1,1),("notification_sound",1,1)):
        if name not in places:continue
        for i in range(count):
            at=places[name]+i*0x6c;data=bytearray(0x6c)
            filename=lay.place(40,0);st.write(filename,b"Sounds\\Button.wav\0")
            stored=name in ("menu_music","credits_music")
            inner=raw(playing=int(active)) if active else 0
            for off,v in ((0,proxy_vt),(4,127),(0x30,int(stored)),(0x38,1000),(0x3c,index if active else 16),
                (0x40,inner),(0x44,6 if active and stored else 7 if active else 4),(0x50,filename),(0x54,1),
                (0x58,0x62 if stored else 0),(0x60,0x3f800000)):
                data[off:off+4]=d(v)
            st.write(at,data)
            if active:live.append(at);channels[index].append(at)
    current=raw(8,int(active));previous=raw(8,edge%2 if edge is not None else rng.randrange(2))
    intro=rng.choice((0,5,7,9,10))
    custom=(0,1,40,63)[edge%4] if edge is not None else rng.choice((0,1,40,63))
    if ctx["function"] in ("initialize_map_music","map_music_custom"):custom=0
    previous_track=-1 if edge in (0,1) else rng.randrange(intro+5)
    custom_previous=rng.randrange(custom) if custom else 0
    if ctx["function"] not in ("initialize_map_music","map_music_custom"):
        for i in range(min(custom or intro+5,40)):
            name=lay.place(32,0);st.write(name,b"Sounds\\Custom.mp3\0");st.write(current+0x58+i*4,d(name))
        st.write(current+0x22c,d(int(edge==2)))
    current_present=active or ctx["function"]=="map_music_custom"
    if current_present:channels[0].append(current)
    for name,val in (("map_music",current if current_present else 0),("map_music_previous",previous if active else 0),
                     ("map_music_previous_track",previous_track),
                     ("map_music_changed",0),("map_music_custom_tracks",custom),("map_music_custom_previous",custom_previous),
                     ("map_music_track_count",intro),("map_music_poll_count",rng.randrange(10)),
                     ("map_music_era",rng.choice((-1,0,1,2,3))),("current_unit_sound",rng.randrange(5)),
                     ("ambient_pitch",rng.choice((0,-300,-100,100,-200)))):
        if name in places:st.write(places[name],bytes((val,)) if name=="map_music_changed" else d(val))
    for i,at in enumerate(live):
        st.write(at+0x48,d(live[i-1] if i else 0));st.write(at+0x4c,d(live[i+1] if i+1<len(live) else 0))
    for name,val in (("sound_first",live[0] if live else 0),("sound_last",live[-1] if live else 0)):
        if name in places:st.write(places[name],d(val))
    device_vt=lay.place(0x78,0);device_methods=Sparse(0x78)
    for off,nargs in ((0x10,2),(0x14,0),(0x74,0)):device_methods[off:off+4]=d(guests[f"audio_ok{nargs}"])
    st.write(device_vt,device_methods)
    wave_device=lay.place(0x24,0);st.write(wave_device,d(device_vt)+bytes(0x20))
    midi_device=lay.place(0x24,0);st.write(midi_device,d(device_vt)+bytes(0x20))
    if "sound_midi_manager" in places:st.write(places["sound_midi_manager"]+0x14,d(midi_device))
    manager=bytearray(0x1e4);manager[:4]=d(places.get("sound_wave_manager_vtable",wave_vt));manager[8:12]=d(127)
    manager[0x14:0x18]=d(wave_device)
    for i in range(16):
        ch=0x24+i*0x1c;manager[ch]=1;manager[ch+4:ch+8]=d(127)
        manager[ch+8:ch+12]=d(places.get("sound_member_vtable",wave_vt))
        sounds=channels[i] if i<2 else []
        nodes=[lay.place(12,0) for _ in sounds]
        for j,(node,sound) in enumerate(zip(nodes,sounds)):
            st.write(node,d(nodes[j-1] if j else 0)+d(nodes[j+1] if j+1<len(nodes) else 0)+d(sound))
            st.write(sound+0x3c,d(i))
        if nodes:
            manager[ch+0xc:ch+0x10]=d(nodes[0]);manager[ch+0x10:ch+0x14]=d(nodes[-1]);manager[ch+0x18:ch+0x1c]=d(len(nodes))
    if "sound_wave_manager" in places:st.write(places["sound_wave_manager"],manager)
    if "game" in places:
        prefs=objects.preferences(rng,bits=(4,8));st.write(places["game"]+0x20,d(prefs));ctx["audio-preference-flags"]=prefs
    ini=(-2147483648,-1,0,1,63,127,128,2147483647)
    volumes=[ini[(edge+i)%len(ini)] if edge is not None else rng.choice(ini) for i in range(3)]
    for name,val in zip(("main_volume","music_volume","effects_volume"),volumes):
        if name in places:st.write(places[name],d(val))
    fs=ctx.get("files-world")
    if fs:
        profile=bytearray(files.NPROFILE*files.PROFILE_ENTRY)
        for i,(key,val) in enumerate(zip((b"Main Volume",b"Music Volume",b"SFX Volume"),volumes)):
            at=i*files.PROFILE_ENTRY;profile[at:at+len(key)]=key
            val=str(val).encode();profile[at+files.PROFILE_KEY:at+files.PROFILE_KEY+len(val)]=val
        st.write(fs.fs+files.FS_PROFILE,profile)
        fs.profile=[b"Main Volume",b"Music Volume",b"SFX Volume"]
    if "scenario" in places:
        civilizations=lay.place(32*0x974,0);data=Sparse(32*0x974)
        for i in range(32):data[i*0x974+0x90c:i*0x974+0x910]=d((i+int(edge or 0))%5)
        st.write(civilizations,data);st.write(places["scenario"]+0x3cc8,d(civilizations))
    if fs and ctx["function"] in ("map_music_custom", "initialize_map_music"):
        mode=edge%8 if edge is not None else rng.randrange(8)
        payload=(b"", b"", b" \r\n\t\n", b" custom.mp3 \r\n", b"\n".join(b"Track%02d.mp3"%i for i in range(40)),
                 b"\r\n".join(b"Track%02d.mp3"%i for i in range(63)), b"custom.mp3\n", b"custom.mp3\n")[mode]
        data=lay.place(max(1,len(payload)),0);st.write(data,payload or b"\0")
        image=files.one_file(b"text\\music.txt",data,len(payload),mode!=0)
        st.write(fs.fs,image[:files.FILE_SIZE])
        fs.files[0]=(b"text\\music.txt",files.ATTR_NORMAL if mode else 0,len(payload))
        fs.records[0]=(data,len(payload),max(1,len(payload)))
        st.write(fs.fs+files.FS_FAIL,d(1 if mode==6 else 0));st.write(fs.fs+files.FS_FAIL_ERROR,d(5))
        if "scenario_custom_music" in places:st.write(places["scenario_custom_music"],bytes((mode!=7,)))
    elif "scenario_custom_music" in places:st.write(places["scenario_custom_music"],b"\0")
    if "map_music_scenario" in places:st.write(places["map_music_scenario"],b"\0")
    ctx["audio-policy"]={**w,"playlist":current,"previous":previous,"raw":raw,"vtable":wave_vt}
    return ctx["audio-policy"]


def value(rng, lay, st, base, edge, places, guests, ctx):
    w=policy_world(rng,lay,st,places,guests,ctx,edge)
    if base == "audio-policy-state":
        # The preferences' constructor runs as a static initializer
        # (0x00587a30, from the start-up's table at 0x006802b0), before the
        # sound library is loaded.
        return 0 if ctx["function"] == "preferences_construct" else 1
    if base == "audio-preferences-memory":
        at=lay.place(0x15cb0,0);st.write(at,rng.randbytes(0x15cb0));return at
    if base == "audio-players":
        data=Sparse(0x434bc)
        for i in range(32):
            data[i*0x20e4+0x1c:i*0x20e4+0x24]=d(i)+d(i)
            data[i*0x20e4+0xf4:i*0x20e4+0xf8]=d(rng.randrange(4))
        return data
    if base in ("audio-player","audio-era","audio-introduction","audio-unit-index","audio-command","audio-key"):
        # The city sounds' index: 0 and 1, or 2 and 3 at random
        # (0x004be261..0x004be3e6, 0x00563587..0x005638a9). The preferences'
        # commands: OK's 0, Cancel's -1 and the check boxes' flags (0x0066e480,
        # -2 the tutorial's).
        vals={"audio-player":tuple(range(1,32)),"audio-era":(0,1,2,3),"audio-introduction":(0,1),
              "audio-unit-index":(0,1,2,3),"audio-command":(0,-1,1,2,-2,12),"audio-key":(13,27,32,65)}[base]
        return (vals[edge%len(vals)] if edge is not None else rng.choice(vals))&0xffffffff
    if base == "audio-event":
        # A popup's sound event (its +0x1ce8 or +0x1e00, 0x0061293a and
        # 0x00612b19), never none.
        at=lay.place(0x10c,0);st.write(at+0x104,d(rng.choice((-1,0,1,4,5)))+d(rng.randrange(2)));return at
    if base == "audio-preference-enable":
        enabled = edge % 2 if edge is not None else rng.randrange(2)
        ctx["audio-preference-enable"] = enabled
        return enabled
    if base == "audio-preference-all":
        update_all = edge % 2 if edge is not None else rng.randrange(2)
        enabled = ctx["audio-preference-enable"]
        address = ctx["audio-preferences"]
        effects_callback = ctx["function"] == "preferences_effects"
        own, other = (0xe5c8, 0xdf34) if effects_callback else (0xdf34, 0xe5c8)
        other_checked = rng.randrange(2) if update_all or enabled else 1
        old_own = 1-enabled
        old_all = old_own and other_checked
        st.write(address+own+0x688, d(enabled if update_all else old_own))
        st.write(address+other+0x688, d(other_checked))
        st.write(address+0xd8a0+0x688, d(old_all if update_all else enabled))
        st.write(address+0xec5c, bytes((old_all,)))
        st.write(address+(0xec5d if effects_callback else 0xec5e), bytes((old_own,)))
        st.write(address+(0xec5e if effects_callback else 0xec5d), bytes((other_checked,)))
        if "game" in places:
            effect, music = (old_own, other_checked) if effects_callback else (other_checked, old_own)
            flags = ctx["audio-preference-flags"] & ~12 | (4 if effect else 0) | (8 if music else 0)
            st.write(places["game"]+0x20, d(flags))
        return update_all
    if base == "audio-effect-id":
        # All literals at direct call sites, plus the 0/1 register cases.
        # 54ec40's tail call writes index30 into its argument slot.
        values = tuple(i for i in range(55) if i not in (4,14,20,38,42,46,51))
        return values[edge % len(values)] if edge is not None else rng.choice(values)
    if base == "audio-preferences":
        address = lay.place(0x15cb0, 0)
        data = bytearray(0x15cb0)
        vtable = lay.place(0x174, 0)
        vt = Sparse(0x174)
        for offset,nargs in ((4,1),(8,0),(0x110,3),(0x124,0),(0x170,0)):
            vt[offset:offset+4] = d(guests[f"audio_ok{nargs}"])
        st.write(vtable, vt)
        button_vt=lay.place(0x174,0)
        bv=Sparse(0x174)
        for offset,nargs in ((4,4),(8,0),(0x124,0),(0x170,0)):bv[offset:offset+4]=d(guests[f"audio_ok{nargs}"])
        st.write(button_vt,bv)
        data[:4]=d(vtable)
        for offset in (0x5a0,0xc74,0x1213c,0x134fc,0x148bc):data[offset:offset+4]=d(vtable)
        for offset in (0x1213c,0x134fc,0x148bc):data[offset+0x584:offset+0x588]=d(127)
        data[0x574:0x578]=d(places.get("sprite_vtable",vtable))
        data[0x58c:0x594]=d(1024)+d(768)
        picker_vb=lay.place(12,0);st.write(picker_vb,d(-4)+d(0x64)+d(0x5dc))
        data[0xec64+0x2dbc:0xec64+0x2dc0]=d(picker_vb)
        data[0xec64+0x3398:0xec64+0x339c]=d(vtable)
        vbtable = lay.place(12, 0)
        st.write(vbtable, d(0) + d(0x20) + d(0x598))
        effects, music = rng.randrange(2), rng.randrange(2)
        data[0xec5c:0xec62] = bytes((effects and music, effects, music, effects, music, rng.randrange(2)))
        if ctx["function"] == "preferences_poll":
            change = edge%4 if edge is not None else rng.randrange(4)
            ctx["audio-toggle"] = change
        for i in range(33):
            ch = 0x1348+i*0x694
            data[ch:ch+4] = d(vbtable)
            data[ch+0x20:ch+0x24] = d(vtable)
            data[ch+0x598:ch+0x59c] = d(button_vt)
            checked = effects if ch == 0xe5c8 else music if ch == 0xdf34 else effects and music if ch == 0xd8a0 else rng.randrange(2)
            if ctx.get("audio-toggle") == 1 and ch==0xd8a0:checked=1-checked
            if ctx.get("audio-toggle") == 2 and ch==0xe5c8:checked=1-checked
            if ctx.get("audio-toggle") == 3 and ch==0xdf34:checked=1-checked
            data[ch+0x688:ch+0x68c] = d(checked)
        main, sfx, bgm = (rng.randrange(128) for _ in range(3))
        for offset, value in ((0x15c7c, sfx), (0x15c80, bgm), (0x15c84, main), (0x15c88, 1)):
            data[offset:offset+4] = d(value)
        for offset, value in ((0x15c90, main/127), (0x15c98, main), (0x15ca0, sfx), (0x15ca8, bgm)):
            data[offset:offset+8] = struct.pack("<d", value)
        st.write(address, data)
        for name, value in (("main_volume", main), ("effects_volume", sfx), ("music_volume", bgm)):
            if name in places: st.write(places[name], d(value))
        if "game" in places:
            prefs = objects.preferences(rng, bits=(4, 8)) & ~12 | (4 if effects else 0) | (8 if music else 0)
            st.write(places["game"]+0x20, d(prefs))
            ctx["audio-preference-flags"] = prefs
        if "map_music" in places:
            st.write(places["map_music"], d(w["playlist"] if edge is None and rng.randrange(2) or edge in (1,3,5,7) else 0))
        if "console_open" in places: st.write(places["console_open"], bytes((rng.randrange(2),)))
        if "screen_player" in places: st.write(places["screen_player"], d(1))
        if "unit_animation_speed" in places:st.write(places["unit_animation_speed"],d(rng.randrange(3)))
        ctx["audio-preferences"] = address
        return address
    raise AssertionError(base)
