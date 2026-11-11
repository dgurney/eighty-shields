//! The exe's sound headers after startup or load, with DLL method boundaries.
//!
//! Stored channel volumes are 0..127; setter inputs include unchecked INI integers. Pan is
//! -63..63, and channels are 0/1 or 16 (unassigned). Device and proxy nulls describe before
//! creation or after unload. No world creates the unused wave-input, MIDI-file, or Voice Rx
//! paths.

use civ3_gen::args::{Kind, Val};
use civ3_gen::harness::DATA;
use civ3_gen::state::{Sparse, M32};
use civ3_gen_core::registry::{KindDecl, Module};
use civ3_gen_stubs::answers;
use civ3_gen_stubs::guest::{g, l, ret_n, Guest};
use civ3_gen_stubs::tables::Contribution;
use civ3_gen_world::cx::Cx;

use crate::common::*;

pub const CREATED: i64 = DATA + 0x168;
pub const DEVICE: i64 = DATA + 0x16C;
const FIRST_CELL: i64 = DATA + 0x174;
const LAST_CELL: i64 = DATA + 0x178;

pub const GUEST_NAMES: &[&str] = &[
    "audio_ok0", "audio_ok1", "audio_ok2", "audio_ok3", "audio_ok4", "audio_type", "audio_playing", "audio_length", "audio_flags", "audio_create",
    "audio_device_create", "audio_export0", "audio_export1", "audio_export2", "audio_version", "audio_manager_create", "audio_manager_delete", "audio_unlink",
    "audio_load", "audio_loaded", "audio_looping",
];

fn callbacks() -> Vec<(String, Guest)> {
    let mut out: Vec<(String, Guest)> = Vec::new();
    for n in 0..5 {
        out.push((
            format!("audio_ok{n}"),
            g(n, l(&["xor eax,eax", &ret_n(n * 4)])).this().returns(answers::one_of(&[0], "the live sound DLL accepts these valid header values")),
        ));
    }
    for (name, offset, result) in [
        ("type", 0x54, answers::one_of(&[1, 5, 8], "the game creates wave, AMB and playlist sounds")),
        ("playing", 0x70, answers::one_of(&[0, 1], "sound.dll IsPlaying is a boolean")),
        ("length", 0x64, answers::span(0, (1 << 31) - 1, "the DLL returns its loaded sample length in milliseconds")),
        ("flags", 0x58, answers::span(0, 0x7FF, "sound.dll flags retain the documented wave creation bits")),
    ] {
        out.push((format!("audio_{name}"), g(0, l(&[&format!("mov eax,dword ptr [ecx+{offset}]"), "ret"])).this().returns(result)));
    }
    let playing = out.iter_mut().find(|(n, _)| n == "audio_playing").unwrap();
    playing.1 = g(0, l(&["cmp dword ptr [ecx+0x54],8", "je 1f", "mov eax,dword ptr [ecx+0x70]", "ret", "1:", "mov eax,dword ptr [ecx+0x10c]", "ret"]))
        .this()
        .returns(answers::one_of(&[0, 1], "sound.dll IsPlaying is a boolean"));
    for (name, nargs, pointer) in [("audio_create", 3, CREATED), ("audio_device_create", 2, DEVICE)] {
        out.push((
            name.to_owned(),
            g(nargs, l(&["push edx", "mov edx,dword ptr [esp+8]", &format!("mov eax,dword ptr [{pointer:#x}]"), "mov dword ptr [edx],eax", "pop edx", "xor eax,eax", "ret"]))
                .returns(answers::one_of(&[0], "the initialized DLL creates this supported sound/device type")),
        ));
    }
    for nargs in 0..3 {
        out.push((format!("audio_export{nargs}"), g(nargs, l(&["xor eax,eax", "ret"])).returns(answers::one_of(&[0], "sound.dll's exported operation succeeds"))));
    }
    out.push(("audio_version".to_owned(), g(0, l(&["mov eax,0x05000d01", "ret"])).returns(answers::one_of(&[0x05000D01], "the linked sound interface's fixed version"))));
    out.push((
        "audio_manager_create".to_owned(),
        g(1, l(&[
            "cmp dword ptr [ecx+0x14],0", "jne 1f", &format!("mov eax,dword ptr [{DEVICE:#x}]"), "mov dword ptr [ecx+0x14],eax", "xor eax,eax", "ret 4", "1:", "mov eax,12", "ret 4",
        ])).this().returns(answers::one_of(&[0, 12], "an exe device manager creates its absent DLL device, or reports already-created")),
    ));
    out.push((
        "audio_manager_delete".to_owned(),
        g(0, l(&["mov dword ptr [ecx+0x14],0", "xor eax,eax", "ret"])).this().returns(answers::one_of(&[0], "deleting an initialized DLL device succeeds")),
    ));
    out.push((
        "audio_load".to_owned(),
        g(1, l(&["mov eax,dword ptr [ecx+0x74]", "test eax,eax", "jnz 1f", "mov dword ptr [ecx+0x78],-1", "ret 4", "1:", "mov dword ptr [ecx+0x78],0", "ret 4"]))
            .this()
            .returns(answers::one_of(&[0, 8], "wave decoding succeeds, or rejects a missing/invalid custom asset (SND_FILE)")),
    ));
    out.push((
        "audio_loaded".to_owned(),
        g(0, l(&["mov eax,dword ptr [ecx+0x78]", "ret"])).this().returns(answers::one_of(&[0, -1], "a raw DLL wave is loaded after a successful decode")),
    ));
    out.push((
        "audio_looping".to_owned(),
        g(0, l(&[
            "mov eax,dword ptr [ecx+0x40]", "test eax,eax", "jz 1f", "mov eax,dword ptr [eax+0x30]", "neg eax", "ret", "1:", "cmp dword ptr [ecx+0x7c],1", "jne 2f",
            "mov eax,dword ptr [ecx+0x30]", "neg eax", "ret", "2:", "xor eax,eax", "ret",
        ])).this().returns(answers::one_of(&[0, -1], "a loaded wave's looping flag, false without an inner sound")),
    ));
    out.push((
        "audio_unlink".to_owned(),
        g(0, l(&[
            "test byte ptr [ecx+0x44],2", "jz 5f", "push edx", "mov eax,dword ptr [ecx+0x48]", "mov edx,dword ptr [ecx+0x4c]", "test eax,eax", "jz 1f",
            "mov dword ptr [eax+0x4c],edx", "jmp 2f", "1:", "push ebx", &format!("mov ebx,dword ptr [{FIRST_CELL:#x}]"), "mov dword ptr [ebx],edx", "pop ebx", "2:",
            "test edx,edx", "jz 3f", "mov dword ptr [edx+0x48],eax", "jmp 4f", "3:", "push ebx", &format!("mov ebx,dword ptr [{LAST_CELL:#x}]"), "mov dword ptr [ebx],eax",
            "pop ebx", "4:", "mov dword ptr [ecx+0x48],0", "mov dword ptr [ecx+0x4c],0", "and dword ptr [ecx+0x44],-3", "pop edx", "5:", "xor eax,eax", "ret",
        ])).this().returns(answers::one_of(&[0], "the proxy removes itself from the live sound list")),
    ));
    out
}

/// The guests as `sound_table` takes them: the policy's world replaces four.
#[derive(Clone, Copy)]
pub struct Methods {
    pub ok: [i64; 5],
    pub type_: i64,
    pub playing: i64,
    pub length: i64,
    pub flags: i64,
    pub unlink: i64,
    pub load: i64,
    pub loaded: i64,
    pub looping: i64,
}

impl Methods {
    pub fn of(cx: &Cx) -> Methods {
        Methods {
            ok: [entry(cx, "audio_ok0"), entry(cx, "audio_ok1"), entry(cx, "audio_ok2"), entry(cx, "audio_ok3"), entry(cx, "audio_ok4")],
            type_: entry(cx, "audio_type"),
            playing: entry(cx, "audio_playing"),
            length: entry(cx, "audio_length"),
            flags: entry(cx, "audio_flags"),
            unlink: entry(cx, "audio_unlink"),
            load: entry(cx, "audio_load"),
            loaded: entry(cx, "audio_loaded"),
            looping: entry(cx, "audio_looping"),
        }
    }
}

/// A sound's vtable.
pub fn sound_table(cx: &mut Cx, m: &Methods, playlist: bool) -> R<i64> {
    let slots: [(usize, usize); 47] = [
        (0x4, 1), (0x8, 1), (0xC, 0), (0x10, 1), (0x14, 0), (0x18, 1), (0x1C, 0), (0x20, 0), (0x28, 0), (0x30, 0), (0x34, 3), (0x38, 0), (0x3C, 0), (0x40, 1),
        (0x44, 1), (0x48, 1), (0x4C, 1), (0x54, 1), (0x58, 0), (0x5C, 0), (0x60, 0), (0x6C, 1), (0x70, 0), (0x78, 0), (0x7C, 0), (0x80, 0),
        (0x84, if playlist { 1 } else { 0 }), (0x88, if playlist { 0 } else { 2 }), (0x8C, if playlist { 1 } else { 0 }), (0x98, 1), (0x9C, 1), (0xB8, 1), (0xBC, 0),
        (0xC0, 0), (0xC4, 3), (0xC8, 0), (0xCC, 0), (0xD0, 1), (0xD4, 1), (0xD8, 3), (0xDC, 1), (0xE0, 1), (0xE4, 1), (0xE8, 0), (0xEC, 1), (0xF0, 2), (0x130, 1),
    ];
    let mut data = Sparse::new(0x134);
    for (slot, nargs) in slots {
        data.put(slot, &d(m.ok[nargs]));
    }
    for (slot, v) in [(0x78, m.type_), (0x5C, m.playing), (0xC8, m.length), (0x70, m.flags), (0x80, m.unlink), (0x10, m.load), (0x60, m.loaded), (0x58, m.looping)] {
        data.put(slot, &d(v));
    }
    let at = place(cx, 0x134)?;
    cx.st.write_sparse(at, &data);
    Ok(at)
}

#[derive(Clone, Copy)]
pub struct World {
    pub proxy: i64,
    pub inner: i64,
    pub playlist: i64,
    pub manager: i64,
    pub filename: i64,
    pub channel: i64,
    pub member: i64,
    pub addition: i64,
    pub initialized: i64,
    pub midi: i64,
    pub input: i64,
    pub live: bool,
}

struct CreateType(i64);
struct FadeTarget(i64);

fn is_function(cx: &Cx, names: &[&str]) -> bool {
    names.contains(&cx.ctx.function.as_str())
}

pub fn world(cx: &mut Cx, edge: Option<usize>) -> R<World> {
    if let Some(w) = cx.ctx.get::<World>() {
        return Ok(*w);
    }
    let function = cx.ctx.function.clone();
    let amb = function.starts_with("sound_amb_") || function.starts_with("sound_stream_") || is_function(cx, &["sound_set_stream_loop", "sound_set_stream_position"]);
    let methods = Methods::of(cx);
    let vtable = sound_table(cx, &methods, false)?;
    let playlist_vtable = sound_table(cx, &methods, true)?;
    let mut filename = 0;
    let mut filenames = Vec::new();
    let mut objects = [0; 6];
    let mut loops = [0; 6];
    let mut modes = [0; 6];
    for i in 0..6 {
        filename = place(cx, 64)?;
        filenames.push(filename);
        cx.st.write(filename, b"Sounds\\Button.wav\0");
        let object_size = if i == 2 || i == 4 { 0x110 } else { 0x90 };
        let at = place(cx, object_size)?;
        let mut data = vec![0u8; object_size as usize];
        let mut mode = match edge {
            Some(e) => [0, 0x20, 0x62][(e + i) % 3],
            None => cx.rng.choice(&[0, 0x20, 0x62]),
        };
        if amb && i == 0 {
            mode = 0;
        }
        modes[i] = mode;
        let looped = (mode != 0) as i64;
        loops[i] = looped;
        let fields: [(usize, i64); 15] = [
            (0, if i == 2 { playlist_vtable } else { vtable }),
            (4, cx.rng.randrange_to(128)),
            (8, cx.rng.randrange(-63, 64)),
            (0x30, looped),
            (0x38, cx.rng.choice(&[1, 30, 1000])),
            (0x3C, cx.rng.choice(&[0, 1, 16])),
            (0x50, filename),
            (0x44, [4, 4, 0, 4, 4, 4][i]),
            (0x54, [1, 1, 8, 1, 1, 1][i]),
            (0x58, mode),
            (0x5C, cx.rng.randrange(-1200, 1201)),
            (0x60, 0x3F800000),
            (0x64, cx.rng.randrange_to(300000)),
            (0x68, 0),
            (0x70, cx.rng.randrange_to(2)),
        ];
        for (offset, v) in fields {
            data[offset..offset + 4].copy_from_slice(&d(v));
        }
        if i == 2 {
            data[0x50..0x54].fill(0);
            data[0x58..].fill(0);
            if is_function(cx, &["sound_playlist_add", "sound_playlist_clear"]) {
                let tracks = match edge {
                    Some(e) => [0, 1, 39, 40][e % 4],
                    None => cx.rng.choice(&[0, 1, 39, 40]),
                };
                for track in 0..tracks {
                    let name = place(cx, 32)?;
                    cx.st.write(name, b"Sounds\\Custom.mp3\0");
                    data[0x58 + track * 4..0x5C + track * 4].copy_from_slice(&d(name));
                }
            }
        }
        cx.st.write(at, &data);
        objects[i] = at;
    }
    let [proxy, inner, playlist, other, addition, extra] = objects;
    cx.st.write(addition + 0x3C, &d(16));
    if edge == Some(2) {
        cx.st.write(addition, &d(playlist_vtable));
        cx.st.write(addition + 0x54, &d(8));
    }
    // A stored menu/credits proxy stays linked when muted; ordinary samples unlink on unload.
    // No caller requests timed deferred playback.
    let live = edge.is_none() && cx.rng.randrange_to(2) != 0 || matches!(edge, Some(1 | 3 | 5 | 7));
    cx.st.write(proxy + 0x40, &d(if live { inner } else { 0 }));
    let stored = modes[0] == 0x62;
    let linked = if amb {
        if live { 0x2B } else { 0x28 }
    } else if live {
        if stored { 6 } else { 7 }
    } else if stored {
        6
    } else {
        4
    };
    cx.st.write(proxy + 0x44, &d(linked));
    if amb {
        cx.st.write(proxy + 0x54, &d(5));
        cx.st.write(proxy + 0x58, &d(1));
        cx.st.write(inner + 0x54, &d(5));
    }
    cx.st.write(inner + 0x78, &d(if live { M32 } else { 0 }));
    cx.st.write(inner + 0x7C, &d(1));
    cx.st.write(inner + 0x30, &d(loops[0]));
    if !live && matches!(edge, Some(2 | 4 | 6)) {
        cx.st.write(inner + 0x74, &d(8));
        cx.st.write(filenames[0], b"Sounds\\Invalid.wav\0");
        cx.st.write(filename, b"Sounds\\Invalid.wav\0");
    }
    cx.st.write(CREATED, &d(inner));
    let device = place(cx, 0x24)?;
    let device_vtable = place(cx, 0x78)?;
    let mut device_table = Sparse::new(0x78);
    for (slot, nargs) in [(0x10, 2), (0x14, 0), (0x74, 0)] {
        device_table.put(slot, &d(methods.ok[nargs]));
    }
    cx.st.write_sparse(device_vtable, &device_table);
    let mut device_bytes = d(device_vtable).to_vec();
    device_bytes.extend_from_slice(&[0; 0x20]);
    cx.st.write(device, &device_bytes);
    cx.st.write(DEVICE, &d(device));
    let manager = place(cx, 0x1E4)?;
    let mut manager_data = vec![0u8; 0x1E4];
    let manager_vtable = place(cx, 0x78)?;
    let mut manager_table = Sparse::new(0x78);
    for (slot, name) in [(4, "audio_manager_create"), (8, "audio_manager_delete"), (0x10, "audio_ok2"), (0x14, "audio_ok0"), (0x74, "audio_ok0")] {
        manager_table.put(slot, &d(entry(cx, name)));
    }
    cx.st.write_sparse(manager_vtable, &manager_table);
    manager_data[..4].copy_from_slice(&d(manager_vtable));
    manager_data[0x14..0x18].copy_from_slice(&d(if live { device } else { 0 }));
    manager_data[8..12].copy_from_slice(&d(127));
    let member_vtable = cx.places.get("sound_member_vtable").copied().unwrap_or(0);
    for i in 0..16 {
        let ch = 0x24 + i * 0x1C;
        manager_data[ch] = 1;
        manager_data[ch + 1] = if edge == Some(3) && i == 1 { 1 } else { 0 };
        if matches!(edge, Some(0 | 2 | 4 | 6)) && i < 2 {
            manager_data[ch] = 0;
        }
        let volume = cx.rng.randrange_to(128);
        manager_data[ch + 4..ch + 8].copy_from_slice(&d(volume));
        manager_data[ch + 8..ch + 12].copy_from_slice(&d(member_vtable));
    }
    let topology = match edge {
        Some(e) => e % 5,
        None => cx.rng.randrange_to(5) as usize,
    };
    let channel_sounds: &[i64] = match topology {
        0 => &[],
        1 => &[proxy],
        2 => &[proxy, other, extra],
        3 => &[other, proxy, extra],
        _ => &[other, extra, proxy],
    };
    cx.st.write(proxy + 0x3C, &d(if channel_sounds.is_empty() { 16 } else { 1 }));
    let on_channel0: &[i64] = if topology == 0 { &[] } else { &[playlist] };
    for (index, sounds) in [(0usize, on_channel0), (1, channel_sounds)] {
        if sounds.is_empty() {
            continue;
        }
        let mut nodes = Vec::with_capacity(sounds.len());
        for _ in sounds {
            nodes.push(place(cx, 12)?);
        }
        for (j, (node, sound)) in nodes.iter().zip(sounds).enumerate() {
            let previous = if j != 0 { nodes[j - 1] } else { 0 };
            let next = if j + 1 < nodes.len() { nodes[j + 1] } else { 0 };
            cx.st.write(*node, &words(&[previous, next, *sound]));
            cx.st.write(*sound + 0x3C, &d(index as i64));
        }
        let ch = 0x24 + index * 0x1C;
        manager_data[ch + 0xC..ch + 0x10].copy_from_slice(&d(nodes[0]));
        manager_data[ch + 0x10..ch + 0x14].copy_from_slice(&d(*nodes.last().unwrap()));
        manager_data[ch + 0x18..ch + 0x1C].copy_from_slice(&d(nodes.len() as i64));
    }
    cx.st.write(manager, &manager_data);
    if let Some(a) = cx.places.get("sound_wave_manager") {
        cx.st.write(*a, &manager_data);
    }
    let mode_of = |sound: i64| modes[objects.iter().position(|o| *o == sound).unwrap()];
    let mut live_sounds: Vec<i64> = channel_sounds.iter().copied().filter(|p| live || mode_of(*p) == 0x62).collect();
    for (i, sound) in live_sounds.iter().copied().enumerate() {
        if sound != proxy {
            let stored_member = mode_of(sound) == 0x62;
            if live {
                let raw = place(cx, 0x90)?;
                let mut bytes = d(vtable).to_vec();
                bytes.extend_from_slice(&[0; 0x50]);
                bytes.extend_from_slice(&d(1));
                bytes.extend_from_slice(&[0; 0x38]);
                cx.st.write(raw, &bytes);
                cx.st.write(sound + 0x40, &d(raw));
            }
            cx.st.write(sound + 0x44, &d(if stored_member { 6 } else { 7 }));
        }
        cx.st.write(sound + 0x48, &d(if i != 0 { live_sounds[i - 1] } else { 0 }));
        cx.st.write(sound + 0x4C, &d(if i + 1 < live_sounds.len() { live_sounds[i + 1] } else { 0 }));
    }
    if (live || stored) && !live_sounds.contains(&proxy) {
        live_sounds = vec![proxy];
    }
    if let Some(a) = cx.places.get("sound_first") {
        cx.st.write(*a, &d(live_sounds.first().copied().unwrap_or(0)));
    }
    if let Some(a) = cx.places.get("sound_last") {
        cx.st.write(*a, &d(live_sounds.last().copied().unwrap_or(0)));
    }
    let first = match cx.places.get("sound_first") {
        Some(a) => *a,
        None => place(cx, 4)?,
    };
    cx.st.write(FIRST_CELL, &d(first));
    let last = match cx.places.get("sound_last") {
        Some(a) => *a,
        None => place(cx, 4)?,
    };
    cx.st.write(LAST_CELL, &d(last));
    let export = |cx: &Cx, n: &str| entry(cx, n);
    let exports: [i64; 11] = [
        export(cx, "audio_create"), export(cx, "audio_export1"), export(cx, "audio_export2"), export(cx, "audio_export0"), export(cx, "audio_device_create"),
        export(cx, "audio_export0"), export(cx, "audio_device_create"), export(cx, "audio_export0"), export(cx, "audio_device_create"), export(cx, "audio_export0"),
        export(cx, "audio_version"),
    ];
    if let Some(a) = cx.places.get("sound_exports") {
        cx.st.write(*a, &words(&exports));
    }
    let startup = is_function(cx, &[
        "sound_channel_construct", "sound_input_manager_construct", "sound_midi_manager_construct", "sound_wave_manager_construct", "sound_device_construct",
        "sound_wave_device_create", "sound_open_device", "sound_playlist_proxy_construct", "sound_playlist_proxy_destroy",
    ]);
    let before_load = is_function(cx, &["sound_object_create", "sound_shutdown", "sound_wave_load", "sound_proxy_load", "sound_wave_deferred_load", "sound_wave_preload", "sound_amb_load"]);
    let mut initialized = if startup || before_load && live_sounds.is_empty() { 0 } else { 1 };
    let device_lifetime = function.starts_with("sound_device_") || function.starts_with("sound_wave_device_") || function.starts_with("sound_midi_device_")
        || is_function(cx, &["sound_wave_manager_destroy", "sound_midi_manager_destroy"]);
    if device_lifetime {
        initialized = live as i64;
    }
    let module = if is_function(cx, &["sound_library_load", "sound_open_device"]) { 0 } else { 1 };
    if module == 0 {
        initialized = 0;
        if let Some(a) = cx.places.get("sound_exports") {
            cx.st.write(*a, &[0; 11 * 4]);
        }
    }
    if initialized != 0 {
        // Muting or unloading an individual sample does not close the output device established
        // by SoundOpenDevice's successful Initialize.
        cx.st.write(manager + 0x14, &d(device));
        if let Some(a) = cx.places.get("sound_wave_manager") {
            cx.st.write(*a + 0x14, &d(device));
        }
    }
    if let Some(a) = cx.places.get("sound_initialized") {
        cx.st.write(*a, &d(initialized));
    }
    if let Some(a) = cx.places.get("sound_module") {
        cx.st.write(*a, &d(module));
    }
    if module == 0 {
        let mut first = vec![1];
        first.extend_from_slice(&exports);
        cx.ctx.first_results = first;
    }
    let mut devices = [0; 2];
    for (k, name) in ["sound_midi_manager", "sound_input_manager"].into_iter().enumerate() {
        let mut header = [0u8; 0x24];
        let vt = cx.places.get(&format!("{name}_vtable")).copied().unwrap_or(manager_vtable);
        header[..4].copy_from_slice(&d(vt));
        header[8..12].copy_from_slice(&d(127));
        let has_device = name == "sound_midi_manager" && (initialized != 0 || live);
        header[0x14..0x18].copy_from_slice(&d(if has_device { device } else { 0 }));
        let at = place(cx, 0x24)?;
        cx.st.write(at, &header);
        devices[k] = at;
        if let Some(a) = cx.places.get(name) {
            cx.st.write(*a, &header);
        }
    }
    let w = World {
        proxy,
        inner,
        playlist,
        manager,
        filename,
        channel: manager + 0x24 + if topology > 1 { 0x1C } else { 0 },
        member: proxy,
        addition,
        initialized,
        midi: devices[0],
        input: devices[1],
        live,
    };
    cx.ctx.set(w);
    Ok(w)
}

const SOUND_FIELDS: [(usize, i64); 6] = [(4, 127), (0x38, 1000), (0x3C, 16), (0x44, 4), (0x54, 1), (0x60, 0x3F800000)];

fn value(cx: &mut Cx, base: &str, edge: Option<usize>) -> R<Val> {
    if base == "audio-policy-static-state" {
        for (name, count) in [
            ("unused_playlist_proxy", 1), ("menu_music", 1), ("credits_music", 1), ("unit_sounds", 5), ("interface_sounds", 63), ("diplomacy_sounds", 3),
            ("button_hover_sound", 1), ("ok_click_sound", 1), ("diplomacy_music", 1), ("title_music", 1),
        ] {
            let Some(at) = cx.places.get(name).copied() else { continue };
            let proxy = name == "unused_playlist_proxy";
            let mut data = vec![0u8; if proxy { 0x110 } else { count * 0x6C }];
            let vt = cx.places[if proxy { "sound_playlist_proxy_vtable" } else { "sound_wave_vtable" }];
            for i in 0..count {
                data[i * 0x6C..i * 0x6C + 4].copy_from_slice(&d(vt));
                for (offset, item) in SOUND_FIELDS {
                    data[i * 0x6C + offset..i * 0x6C + offset + 4].copy_from_slice(&d(item));
                }
            }
            cx.st.write(at, &data);
        }
        return int(0);
    }
    if base == "audio-static-state" {
        for (name, wave) in [("sound_wave_manager", true), ("sound_midi_manager", false), ("sound_input_manager", false)] {
            let Some(at) = cx.places.get(name).copied() else { continue };
            let mut data = vec![0u8; if wave { 0x1E4 } else { 0x24 }];
            let vtable = if wave {
                "sound_wave_manager_vtable"
            } else if name.starts_with("sound_midi") {
                "sound_midi_manager_vtable"
            } else {
                "sound_input_manager_vtable"
            };
            data[..4].copy_from_slice(&d(cx.places[vtable]));
            data[8..12].copy_from_slice(&d(127));
            if wave {
                for i in 0..16 {
                    let ch = 0x24 + i * 0x1C;
                    data[ch] = 1;
                    data[ch + 4..ch + 8].copy_from_slice(&d(127));
                    data[ch + 8..ch + 12].copy_from_slice(&d(cx.places["sound_member_vtable"]));
                }
            }
            cx.st.write(at, &data);
        }
        return int(0);
    }
    if matches!(base, "audio-playlist-proxy" | "audio-playlist-proxy-memory") {
        let at = place(cx, 0x110)?;
        if base.ends_with("-memory") {
            let bytes = cx.rng.randbytes(0x110);
            cx.st.write(at, &bytes);
        } else {
            let mut data = vec![0u8; 0x110];
            data[..4].copy_from_slice(&d(cx.places["sound_playlist_proxy_vtable"]));
            for (offset, item) in SOUND_FIELDS {
                data[offset..offset + 4].copy_from_slice(&d(item));
            }
            cx.st.write(at, &data);
        }
        return int(at);
    }
    let w = world(cx, edge)?;
    cx.ctx.allocations_hold = true;
    let function = cx.ctx.function.clone();
    match base {
        "audio-state" => {
            if function.starts_with("sound_device_") || function.starts_with("sound_wave_device_") || function.starts_with("sound_midi_device_")
                || matches!(function.as_str(), "sound_wave_manager_destroy" | "sound_midi_manager_destroy") {
                reached(cx, "g:sound_initialized", "device creation/initialization precedes sound_initialized=1 in SoundOpenDevice5f9c50, while successful startup retains its device; shutdown clears initialized and the device before process-static destruction; Bink queries GetDirectSound even after NoSound/SDL startup failure");
            }
            if matches!(function.as_str(), "sound_object_create" | "sound_wave_load" | "sound_amb_load" | "sound_wave_deferred_load") {
                reached(cx, "g:sound_initialized", "SDL audio-device failure leaves sound uninitialized; interface loading still invokes CreateSound via WaveLoad5faa1a, which returns1 without creating an inner");
            }
            return int(w.initialized);
        }
        "audio-inner" => return int(w.inner),
        "audio-add-member" => return int(w.addition),
        "audio-object-out" => {
            let p = place(cx, 4)?;
            cx.st.write(p, &d(0));
            return int(p);
        }
        "audio-playlist" => return int(w.playlist),
        "audio-amb" => {
            cx.st.write(w.proxy + 0x54, &d(5));
            cx.st.write(w.inner + 0x54, &d(5));
            cx.st.write(w.proxy + 0x58, &d(1));
            cx.st.write(w.proxy + 0x44, &d(if w.live { 0x2B } else { 0x28 }));
            return int(w.proxy);
        }
        "audio-proxy" | "audio-linked-proxy" => return int(w.proxy),
        "audio-device" => return int(w.manager),
        "audio-input-device" => return int(w.input),
        "audio-midi-device" => return int(w.midi),
        "audio-channel" => return int(w.channel),
        "audio-list" => return int(w.channel + 8),
        "audio-member" => return int(w.member),
        "audio-proxy-memory" | "audio-device-memory" | "audio-channel-memory" => {
            let size = match base {
                "audio-channel-memory" => 0x1C,
                "audio-device-memory" => 0x1E4,
                _ => 0x6C,
            };
            let p = place(cx, size)?;
            let bytes = cx.rng.randbytes(size as usize);
            cx.st.write(p, &bytes);
            return int(p);
        }
        "audio-create-name" => {
            let kind = wrapped_or_choice(cx, edge, &[1, 5, 8]);
            cx.ctx.set(CreateType(kind));
            reached(cx, "s1", "WaveLoad5faa1a and AMBLoad5fbb0c pass a filename; map music536112 passes NULL for its playlist");
            return int(if kind == 8 { 0 } else { w.filename });
        }
        "audio-create-type" => {
            reached(cx, "s2", "WaveLoad5faa1a creates type1, AMBLoad5fbb0c creates type5, and map music536112 creates type8");
            return int(cx.ctx.get::<CreateType>().unwrap().0);
        }
        "audio-filename" => return int(w.filename),
        _ => {}
    }
    if base == "audio-volume" {
        reached(cx, if function == "sound_mixer_set_volume" { "s1" } else { "s0" }, "Unchecked INI main/music/effects integers reach MixerSetVolume (54f58d,54f5bc) and interface sample SetVolume (536704) before its channel is assigned");
    }
    if base == "audio-pan" {
        reached(cx, "s0", "4d7f11 passes CRT rand()%127-63; rand includes zero and 126");
    }
    if base == "audio-pitch" {
        reached(cx, "s0", "589a70 caps floor(Player.score*.004f) only above 13; 58a05d multiplies its signed index by 1000 with wrap, then float 1/14, permitting both pitch clamps");
    }
    if base == "audio-time" && function == "sound_set_stream_position" {
        reached(cx, "s0", "402597 passes unsigned FLC totalMilliseconds/frames (u32 at6c/u16 at62), with no upper bound and zero when no FLC; divisor one permits every u32");
    }
    if base == "audio-time" && function == "sound_set_fade_time" {
        reached(cx, "s0", "proxy constructor5f9f3d sets1000; FadeOut callers pass2000/3000/5000 through the same virtual setter");
    }
    if base == "audio-channel-index" && function == "sound_mixer_disabled" {
        reached(cx, "s0", "Play5fa6f4 checks the proxy channel; MixerAdd assigns music0 or effects1");
    }
    if base == "audio-channel-index" && matches!(function.as_str(), "sound_mixer_enable" | "sound_mixer_disable") {
        reached(cx, "s0", "preferences effects/music callbacks at588d70/588ec0 enable/disable channel1/0");
    }
    match base {
        "audio-external-position" => {
            reached(cx, "s0", "402597 synchronizes AMB playback to FLC frames; a u16 frame count allows indices0..65534");
            return int(match edge {
                Some(e) => [0, 1, 31, 63, 255, 1023, 65534][e % 7],
                None => cx.rng.randrange_to(65535),
            });
        }
        "audio-fade-target" | "audio-fade-start" | "audio-fade-duration" => {
            if cx.ctx.get::<FadeTarget>().is_none() {
                let target = wrapped_or_choice(cx, edge, &[0, -1]);
                cx.ctx.set(FadeTarget(target));
            }
            let target = cx.ctx.get::<FadeTarget>().unwrap().0;
            return match base {
                "audio-fade-target" => int(target & M32),
                "audio-fade-start" => int((if target == 0 { -1 } else { 0 }) & M32),
                // The fades' times: 1500 (0x00505d7c), 2000 (0x004e2981, 0x004e2a19, 0x00505dd1)
                // and 3000 (0x00505be0).
                _ => int(wrapped_or_choice(cx, edge, &[1500, 2000, 3000])),
            };
        }
        _ => {}
    }
    let choices: &[i64] = match base {
        "audio-channel-index" => &[0, 1],
        "audio-volume" => &[-2147483648, -1, 0, 1, 63, 127, 128, 2147483647],
        "audio-pan" => &[-63, -62, -1, 0, 1, 62, 63],
        "audio-pitch" => &[-1500, -1200, -1, 0, 1, 1200, 21069022],
        "audio-time" => match function.as_str() {
            "sound_set_stream_position" => &[1, 30, 1000, 3000, 0xFFFFFFFF],
            "sound_fade_out" => &[2000, 3000, 5000],
            _ => &[1000, 2000, 3000, 5000],
        },
        "audio-loop" => &[1],
        "audio-type" => &[1, 5],
        "audio-frequency" => &[0],
        "audio-flags" => &[0, 0x102, 0x506],
        // The game's deletes of a wave pass 1, operator delete's: the virtual slot-0 calls that
        // push 0, an explicit destructor's, are the campaign list's (0x004a87e1, 0x004aabc1,
        // 0x004aaeac, 0x004ab047, 0x004ab3e3, 0x004ab430), and those that push a register the
        // name, palette and campaign lists', the FLC's, the windows' and the list boxes'
        // (0x00401315 to 0x006335b3) or callbacks of more arguments (0x006232df, 0x00628413):
        // none a sound's.
        "audio-delete" if function == "sound_wave_delete" => &[1],
        "audio-delete" => &[0, 1],
        _ => panic!("engine_audio: no kind {base}"),
    };
    int(wrapped_or_choice(cx, edge, choices) & M32)
}

fn kinds() -> Vec<KindDecl> {
    const NAMES: [&str; 38] = [
        "audio-proxy", "audio-proxy-memory", "audio-device", "audio-device-memory", "audio-channel", "audio-channel-index", "audio-volume", "audio-pan", "audio-pitch",
        "audio-time", "audio-flags", "audio-loop", "audio-type", "audio-frequency", "audio-filename", "audio-delete", "audio-member", "audio-linked-proxy", "audio-state",
        "audio-object-out", "audio-inner", "audio-add-member", "audio-channel-memory", "audio-list", "audio-playlist", "audio-amb", "audio-create-name",
        "audio-create-type", "audio-external-position", "audio-fade-target", "audio-fade-start", "audio-fade-duration", "audio-policy-static-state", "audio-static-state",
        "audio-playlist-proxy", "audio-playlist-proxy-memory", "audio-input-device", "audio-midi-device",
    ];
    NAMES.iter().map(|b| kind(b, 8, GUEST_NAMES)).collect()
}

pub fn module() -> Module {
    let mut m = crate::common::module("engine_audio", kinds(), |cx, k: &Kind, edge| {
        hold_allocations(cx);
        value(cx, k.base, edge)
    });
    m.stubs = Some(|| Contribution { module: "ui.engine_audio", callbacks: callbacks(), ..Contribution::default() });
    m
}
