//! Music policy worlds with separate DLL allocations and constructed
//! preferences.

use civ3_gen::args::{Kind, Val};
use civ3_gen::harness::DATA;
use civ3_gen::state::{Sparse, M32};
use civ3_gen_core::registry::{CopyRule, KindDecl, Module};
use civ3_gen_stubs::answers;
use civ3_gen_stubs::files_stubs::{ATTR_NORMAL, FILE_SIZE, FS_FAIL, FS_FAIL_ERROR, FS_PROFILE, NPROFILE, PROFILE_ENTRY, PROFILE_KEY};
use civ3_gen_stubs::guest::{g, l, Guest};
use civ3_gen_stubs::marks::hall_of_fame::HOF_IMAGE;
use civ3_gen_stubs::tables::Contribution;
use civ3_gen_world::cx::Cx;
use civ3_gen_world::{files, world as objects};
use std::borrow::Cow;

use crate::common::*;
use crate::engine_audio;

const POOL: i64 = DATA + 0x17C;

const PROXY_SLOTS: [(i64, &str); 24] = [
    (4, "sound_set_fade_time"), (0x10, "sound_wave_load"), (0x14, "sound_wave_unload"), (0x1C, "sound_play"), (0x20, "sound_proxy_stop"), (0x28, "sound_start_fade"),
    (0x34, "sound_fade_parameters"), (0x40, "sound_stream_set_volume"), (0x44, "sound_set_pan"), (0x48, "sound_set_loop"), (0x58, "sound_loop"), (0x5C, "sound_is_playing"),
    (0x60, "sound_proxy_is_loaded"), (0x6C, "sound_set_flags"), (0x70, "sound_flags"), (0x78, "sound_type"), (0x7C, "sound_mark_live"), (0x80, "sound_unlink"),
    (0x84, "sound_wave_preload"), (0x88, "sound_wave_configure"), (0x8C, "sound_wave_deferred_load"), (0x9C, "sound_set_pitch"), (0xC8, "sound_length"), (0xEC, "sound_set_frequency"),
];
// COPIED: PROXY_SLOTS' names, each once.
const COPIED: &[&str] = &[
    "sound_set_fade_time", "sound_wave_load", "sound_wave_unload", "sound_play", "sound_proxy_stop", "sound_start_fade", "sound_fade_parameters", "sound_stream_set_volume",
    "sound_set_pan", "sound_set_loop", "sound_loop", "sound_is_playing", "sound_proxy_is_loaded", "sound_set_flags", "sound_flags", "sound_type", "sound_mark_live", "sound_unlink",
    "sound_wave_preload", "sound_wave_configure", "sound_wave_deferred_load", "sound_set_pitch", "sound_length", "sound_set_frequency",
];
const POLICY_GUESTS: &[&str] = &["policy_create", "policy_playing", "policy_load", "policy_loaded", "policy_looping", "policy_queue", "policy_width", "policy_height"];

// KINDS, which are all COPYING.
const KINDS: &[&str] = &[
    "audio-preferences", "audio-preferences-surface", "audio-preferences-memory", "audio-policy-state", "audio-players", "audio-preference-enable", "audio-preference-all", "audio-effect-id",
    "audio-unit-index", "audio-event", "audio-player", "audio-era", "audio-introduction", "audio-command", "audio-key",
    "audio-speed-picker",
];

fn callbacks() -> Vec<(String, Guest)> {
    vec![
        ("policy_width".to_owned(), g(0, l(&["mov eax,1024", "ret"])).this().returns(answers::one_of(&[1024], "the stock preferences background is1024 pixels wide"))),
        ("policy_height".to_owned(), g(0, l(&["mov eax,768", "ret"])).this().returns(answers::one_of(&[768], "the stock preferences background is768 pixels tall"))),
        (
            "policy_queue".to_owned(),
            g(1, l(&[
                "cmp dword ptr [ecx+0x22c],0", "jne 3f", "mov eax,dword ptr [esp+4]", "cmp eax,40", "jae 1f", "cmp dword ptr [ecx+eax*4+0x58],0", "je 2f", "mov dword ptr [ecx+0x22c],1",
                "xor eax,eax", "ret 4", "1:", "mov eax,10", "ret 4", "2:", "mov eax,36", "ret 4", "3:", "mov eax,15", "ret 4",
            ])).this().returns(answers::one_of(&[0, 10, 15, 36], "playlist QueueTrack succeeds, reports an out-of-range/empty slot, or waits for a pending track")),
        ),
        (
            "policy_create".to_owned(),
            g(3, l(&[
                "push edx", "push ebx", &format!("mov ebx,dword ptr [{POOL:#x}]"), "mov eax,dword ptr [ebx]", "inc dword ptr [ebx]", "mov eax,dword ptr [ebx+eax*4+4]",
                "mov edx,dword ptr [esp+12]", "mov dword ptr [edx],eax", "mov edx,dword ptr [esp+20]", "mov dword ptr [eax+0x54],edx", "cmp edx,8", "jne 1f",
                "mov edx,dword ptr [ebx+0x148]", "mov dword ptr [eax],edx", "1:", "pop ebx", "pop edx", "xor eax,eax", "ret",
            ])).returns(answers::one_of(&[0], "each successful supported DLL creation returns a distinct allocation")),
        ),
        ("policy_playing".to_owned(), g(0, l(&["mov eax,dword ptr [ecx+0x220]", "ret"])).this().returns(answers::one_of(&[0, 1], "a raw sound is stopped or playing"))),
        (
            "policy_load".to_owned(),
            g(1, l(&["mov eax,dword ptr [ecx+0x224]", "test eax,eax", "jnz 1f", "mov dword ptr [ecx+0x228],-1", "ret 4", "1:", "mov dword ptr [ecx+0x228],0", "ret 4"]))
                .this()
                .returns(answers::one_of(&[0, 8], "a custom asset can decode successfully or return SND_FILE")),
        ),
        ("policy_loaded".to_owned(), g(0, l(&["mov eax,dword ptr [ecx+0x228]", "ret"])).this().returns(answers::one_of(&[0, -1], "the raw sound's load result sets its loaded flag"))),
        ("policy_looping".to_owned(), g(0, l(&["mov eax,dword ptr [ecx+0x30]", "neg eax", "ret"])).this().returns(answers::one_of(&[0, -1], "the raw sound's loop flag is boolean"))),
    ]
}

/// The policy's world, of which only its playlist is read.
struct Policy {
    playlist: i64,
}

/// What the kinds of a state tell each other.
#[derive(Default)]
struct Keys {
    preference_flags: i64,
    enable: i64,
    preferences: i64,
    toggle: Option<i64>,
}

fn keys<'a>(cx: &'a mut Cx) -> &'a mut Keys {
    cx.ctx.get_or_insert_with(Keys::default)
}

/// A sound of the DLL's own allocation.
fn raw(cx: &mut Cx, kind: i64, playing: i64, wave_vt: i64, playlist_vt: i64) -> R<i64> {
    let at = place(cx, 0x230)?;
    let mut data = vec![0u8; 0x230];
    for (off, v) in [(0, if kind == 8 { playlist_vt } else { wave_vt }), (4, 127), (0x38, 1000), (0x3C, 16), (0x54, kind), (0x220, playing)] {
        data[off..off + 4].copy_from_slice(&d(v));
    }
    data[0x228..0x22C].copy_from_slice(&d(if playing != 0 { M32 } else { 0 }));
    cx.st.write(at, &data);
    Ok(at)
}

fn policy_world(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    if let Some(p) = cx.ctx.get::<Policy>() {
        return Ok(p.playlist);
    }
    let function = cx.ctx.function.clone();
    let custom_music = matches!(function.as_str(), "initialize_map_music" | "map_music_custom");
    let image_vt = place(cx, 0xE0)?;
    let mut iv = Sparse::new(0xE0);
    iv.put(0xD8, &d(entry(cx, "policy_width")));
    iv.put(0xDC, &d(entry(cx, "policy_height")));
    cx.st.write_sparse(image_vt, &iv);
    let image = place(cx, 0x24)?;
    let mut bytes = d(image_vt).to_vec();
    bytes.extend_from_slice(&[0; 0x20]);
    cx.st.write(image, &bytes);
    cx.st.write(HOF_IMAGE, &d(image));
    engine_audio::world(cx, edge)?;
    cx.ctx.allocations_hold = true;
    let mapped = engine_audio::Methods {
        playing: entry(cx, "policy_playing"),
        load: entry(cx, "policy_load"),
        loaded: entry(cx, "policy_loaded"),
        looping: entry(cx, "policy_looping"),
        ..engine_audio::Methods::of(cx)
    };
    let wave_vt = engine_audio::sound_table(cx, &mapped, false)?;
    let raw_wave_vt = wave_vt;
    let proxy_vt = engine_audio::sound_table(cx, &mapped, false)?;
    for (slot, name) in PROXY_SLOTS {
        let copy = entry(cx, &format!("copy:{name}"));
        cx.st.write(proxy_vt + slot, &d(copy));
    }
    let playlist_vt = engine_audio::sound_table(cx, &mapped, true)?;
    let queue = entry(cx, "policy_queue");
    cx.st.write(playlist_vt + 0x84, &d(queue));
    let pool = place(cx, 4 + 80 * 4 + 8)?;
    let mut list = vec![0];
    for _ in 0..80 {
        list.push(raw(cx, 1, 0, wave_vt, playlist_vt)?);
    }
    list.extend_from_slice(&[raw_wave_vt, playlist_vt]);
    cx.st.write(pool, &words(&list));
    cx.st.write(POOL, &d(pool));
    if let Some(a) = cx.places.get("sound_exports").copied() {
        let exports: Vec<i64> = [
            "policy_create", "audio_export1", "audio_export2", "audio_export0", "audio_device_create", "audio_export0", "audio_device_create", "audio_export0",
            "audio_device_create", "audio_export0", "audio_version",
        ].iter().map(|n| entry(cx, n)).collect();
        cx.st.write(a, &words(&exports));
    }
    let active = edge.is_none() && cx.rng.randrange_to(2) != 0 || matches!(edge, Some(1 | 3 | 5 | 7));
    let mut live = Vec::new();
    let mut channels: [Vec<i64>; 2] = [Vec::new(), Vec::new()];
    for (name, count, index) in [
        ("interface_sounds", 63, 1usize), ("menu_music", 1, 0), ("credits_music", 1, 0), ("diplomacy_music", 1, 0), ("unit_sounds", 5, 1), ("ok_click_sound", 1, 1), ("button_hover_sound", 1, 1),
    ] {
        let Some(base) = cx.places.get(name).copied() else { continue };
        for i in 0..count {
            let at = base + i * 0x6C;
            let mut data = vec![0u8; 0x6C];
            let filename = place(cx, 40)?;
            cx.st.write(filename, b"Sounds\\Button.wav\0");
            let stored = matches!(name, "menu_music" | "credits_music");
            let inner = if active { raw(cx, 1, active as i64, wave_vt, playlist_vt)? } else { 0 };
            for (off, v) in [
                (0, proxy_vt), (4, 127), (0x30, stored as i64), (0x38, 1000), (0x3C, if active { index as i64 } else { 16 }), (0x40, inner),
                (0x44, if active && stored { 6 } else if active { 7 } else { 4 }), (0x50, filename), (0x54, 1), (0x58, if stored { 0x62 } else { 0 }), (0x60, 0x3F800000),
            ] {
                data[off..off + 4].copy_from_slice(&d(v));
            }
            cx.st.write(at, &data);
            if active {
                live.push(at);
                channels[index].push(at);
            }
        }
    }
    let current = raw(cx, 8, active as i64, wave_vt, playlist_vt)?;
    let previous_playing = match edge {
        Some(e) => e as i64 % 2,
        None => cx.rng.randrange_to(2),
    };
    let previous = raw(cx, 8, previous_playing, wave_vt, playlist_vt)?;
    let intro = cx.rng.choice(&[0, 5, 7, 9, 10]);
    let mut custom = match edge {
        Some(e) => [0, 1, 40, 63][e % 4],
        None => cx.rng.choice(&[0, 1, 40, 63]),
    };
    if custom_music {
        custom = 0;
    }
    let previous_track = if matches!(edge, Some(0 | 1)) { -1 } else { cx.rng.randrange_to(intro + 5) };
    let custom_previous = if custom != 0 { cx.rng.randrange_to(custom) } else { 0 };
    if !custom_music {
        let tracks = (if custom != 0 { custom } else { intro + 5 }).min(40);
        for i in 0..tracks {
            let name = place(cx, 32)?;
            cx.st.write(name, b"Sounds\\Custom.mp3\0");
            cx.st.write(current + 0x58 + i * 4, &d(name));
        }
        cx.st.write(current + 0x22C, &d((edge == Some(2)) as i64));
    }
    let current_present = active || function == "map_music_custom";
    if current_present {
        channels[0].push(current);
    }
    let globals = [
        ("map_music", if current_present { current } else { 0 }),
        ("map_music_previous", if active { previous } else { 0 }),
        ("map_music_previous_track", previous_track),
        ("map_music_changed", 0),
        ("map_music_custom_tracks", custom),
        ("map_music_custom_previous", custom_previous),
        ("map_music_track_count", intro),
    ];
    for (name, val) in globals {
        if let Some(a) = cx.places.get(name) {
            if name == "map_music_changed" {
                cx.st.write(*a, &[val as u8]);
            } else {
                cx.st.write(*a, &d(val));
            }
        }
    }
    if let Some(a) = cx.places.get("map_music_poll_count").copied() {
        cx.st.write(a, &d(cx.rng.randrange_to(10)));
    }
    if let Some(a) = cx.places.get("map_music_era").copied() {
        cx.st.write(a, &d(cx.rng.choice(&[-1, 0, 1, 2, 3])));
    }
    if let Some(a) = cx.places.get("current_unit_sound").copied() {
        cx.st.write(a, &d(cx.rng.randrange_to(5)));
    }
    if let Some(a) = cx.places.get("ok_click_pitch").copied() {
        cx.st.write(a, &d(cx.rng.choice(&[0, -300, -100, 100, -200])));
    }
    for (i, at) in live.iter().enumerate() {
        cx.st.write(*at + 0x48, &d(if i != 0 { live[i - 1] } else { 0 }));
        cx.st.write(*at + 0x4C, &d(if i + 1 < live.len() { live[i + 1] } else { 0 }));
    }
    for (name, val) in [("sound_first", live.first().copied().unwrap_or(0)), ("sound_last", live.last().copied().unwrap_or(0))] {
        if let Some(a) = cx.places.get(name) {
            cx.st.write(*a, &d(val));
        }
    }
    let device_vt = place(cx, 0x78)?;
    let mut device_methods = Sparse::new(0x78);
    for (off, nargs) in [(0x10, 2), (0x14, 0), (0x74, 0)] {
        device_methods.put(off, &d(entry(cx, &format!("audio_ok{nargs}"))));
    }
    cx.st.write_sparse(device_vt, &device_methods);
    let device_bytes = |vt: i64| {
        let mut b = d(vt).to_vec();
        b.extend_from_slice(&[0; 0x20]);
        b
    };
    let wave_device = place(cx, 0x24)?;
    cx.st.write(wave_device, &device_bytes(device_vt));
    let midi_device = place(cx, 0x24)?;
    cx.st.write(midi_device, &device_bytes(device_vt));
    if let Some(a) = cx.places.get("sound_midi_manager") {
        cx.st.write(*a + 0x14, &d(midi_device));
    }
    let mut manager = vec![0u8; 0x1E4];
    manager[..4].copy_from_slice(&d(cx.places.get("sound_wave_manager_vtable").copied().unwrap_or(wave_vt)));
    manager[8..12].copy_from_slice(&d(127));
    manager[0x14..0x18].copy_from_slice(&d(wave_device));
    let member_vt = cx.places.get("sound_member_vtable").copied().unwrap_or(wave_vt);
    for i in 0..16 {
        let ch = 0x24 + i * 0x1C;
        manager[ch] = 1;
        manager[ch + 4..ch + 8].copy_from_slice(&d(127));
        manager[ch + 8..ch + 12].copy_from_slice(&d(member_vt));
        let sounds: &[i64] = if i < 2 { &channels[i] } else { &[] };
        let mut nodes = Vec::with_capacity(sounds.len());
        for _ in sounds {
            nodes.push(place(cx, 12)?);
        }
        for (j, (node, sound)) in nodes.iter().zip(sounds).enumerate() {
            let before = if j != 0 { nodes[j - 1] } else { 0 };
            let after = if j + 1 < nodes.len() { nodes[j + 1] } else { 0 };
            cx.st.write(*node, &words(&[before, after, *sound]));
            cx.st.write(*sound + 0x3C, &d(i as i64));
        }
        if !nodes.is_empty() {
            manager[ch + 0xC..ch + 0x10].copy_from_slice(&d(nodes[0]));
            manager[ch + 0x10..ch + 0x14].copy_from_slice(&d(*nodes.last().unwrap()));
            manager[ch + 0x18..ch + 0x1C].copy_from_slice(&d(nodes.len() as i64));
        }
    }
    if let Some(a) = cx.places.get("sound_wave_manager") {
        cx.st.write(*a, &manager);
    }
    if let Some(a) = cx.places.get("game").copied() {
        let prefs = objects::preferences(cx.rng, &[4, 8]);
        cx.st.write(a + 0x20, &d(prefs));
        keys(cx).preference_flags = prefs;
    }
    const INI: [i64; 8] = [-2147483648, -1, 0, 1, 63, 127, 128, 2147483647];
    let mut volumes = [0; 3];
    for (i, v) in volumes.iter_mut().enumerate() {
        *v = match edge {
            Some(e) => INI[(e + i) % INI.len()],
            None => cx.rng.choice(&INI),
        };
    }
    for (name, val) in ["main_volume", "music_volume", "sound_volume"].into_iter().zip(volumes) {
        if let Some(a) = cx.places.get(name) {
            cx.st.write(*a, &d(val));
        }
    }
    const VOLUME_KEYS: [&[u8]; 3] = [b"Main Volume", b"Music Volume", b"SFX Volume"];
    let fs = cx.world.as_deref().map(|w| w.fs);
    if let Some(fs) = fs {
        let mut profile = vec![0u8; (NPROFILE * PROFILE_ENTRY) as usize];
        for (i, (key, val)) in VOLUME_KEYS.iter().zip(volumes).enumerate() {
            let at = i * PROFILE_ENTRY as usize;
            profile[at..at + key.len()].copy_from_slice(key);
            let val = val.to_string();
            let vat = at + PROFILE_KEY as usize;
            profile[vat..vat + val.len()].copy_from_slice(val.as_bytes());
        }
        cx.st.write(fs + FS_PROFILE, &profile);
        cx.world.as_deref_mut().unwrap().profile = VOLUME_KEYS.to_vec();
    }
    if let Some(a) = cx.places.get("scenario").copied() {
        let civilizations = place(cx, 32 * 0x974)?;
        let mut data = Sparse::new(32 * 0x974);
        for i in 0..32 {
            data.put(i * 0x974 + 0x90C, &d((i + edge.unwrap_or(0)) as i64 % 5));
        }
        cx.st.write_sparse(civilizations, &data);
        cx.st.write(a + 0x3CC8, &d(civilizations));
    }
    if let (Some(fs), true) = (fs, custom_music) {
        let mode = match edge {
            Some(e) => e % 8,
            None => cx.rng.randrange_to(8) as usize,
        };
        let payload: Vec<u8> = match mode {
            0 | 1 => Vec::new(),
            2 => b" \r\n\t\n".to_vec(),
            3 => b" custom.mp3 \r\n".to_vec(),
            4 => (0..40).map(|i| format!("Track{i:02}.mp3")).collect::<Vec<_>>().join("\n").into_bytes(),
            5 => (0..63).map(|i| format!("Track{i:02}.mp3")).collect::<Vec<_>>().join("\r\n").into_bytes(),
            _ => b"custom.mp3\n".to_vec(),
        };
        let size = payload.len() as i64;
        let data = place(cx, size.max(1))?;
        cx.st.write(data, if payload.is_empty() { b"\0" } else { &payload });
        const MUSIC: &[u8] = b"text\\music.txt";
        let image = files::one_file(MUSIC, data, size, mode != 0, false, false);
        cx.st.write(fs, &image[..FILE_SIZE as usize]);
        let w = cx.world.as_deref_mut().unwrap();
        w.files[0] = (Cow::Borrowed(MUSIC), if mode != 0 { ATTR_NORMAL } else { 0 }, size);
        w.records[0] = (data, size, size.max(1));
        cx.st.write(fs + FS_FAIL, &d((mode == 6) as i64));
        cx.st.write(fs + FS_FAIL_ERROR, &d(5));
        if let Some(a) = cx.places.get("game_setup_unknown_1a72") {
            cx.st.write(*a, &[(mode != 7) as u8]);
        }
    } else if let Some(a) = cx.places.get("game_setup_unknown_1a72") {
        cx.st.write(*a, b"\0");
    }
    if let Some(a) = cx.places.get("map_music_scenario") {
        cx.st.write(*a, b"\0");
    }
    cx.ctx.set(Policy { playlist: current });
    Ok(current)
}

fn value(cx: &mut Cx, base: &str, edge: Option<usize>) -> R<Val> {
    let playlist = policy_world(cx, edge)?;
    match base {
        // The preferences' constructor runs as a static initializer (0x00587a30, from the
        // start-up's table at 0x006802b0), before the sound library is loaded.
        "audio-policy-state" => int(if cx.ctx.function == "preferences_construct" { 0 } else { 1 }),
        "audio-preferences-memory" => {
            let at = place(cx, 0x15CB0)?;
            let bytes = cx.rng.randbytes(0x15CB0);
            cx.st.write(at, &bytes);
            int(at)
        }
        "audio-players" => {
            let mut data = Sparse::new(0x434BC);
            for i in 0..32 {
                data.put(i * 0x20E4 + 0x1C, &words(&[i as i64, i as i64]));
                data.put(i * 0x20E4 + 0xF4, &d(cx.rng.randrange_to(4)));
            }
            Ok(Val::Bytes(data))
        }
        "audio-player" => {
            let vals: Vec<i64> = (1..32).collect();
            int(wrapped_or_choice(cx, edge, &vals) & M32)
        }
        "audio-era" => int(wrapped_or_choice(cx, edge, &[0, 1, 2, 3]) & M32),
        "audio-introduction" => int(wrapped_or_choice(cx, edge, &[0, 1]) & M32),
        // The city sounds' index: 0 and 1, or 2 and 3 at random (0x004be261..0x004be3e6,
        // 0x00563587..0x005638a9).
        "audio-unit-index" => int(wrapped_or_choice(cx, edge, &[0, 1, 2, 3]) & M32),
        // The preferences' commands: OK's 0, Cancel's -1 and the check boxes' flags (0x0066e480,
        // -2 the tutorial's).
        "audio-command" => int(wrapped_or_choice(cx, edge, &[0, -1, 1, 2, -2, 12]) & M32),
        "audio-key" => int(wrapped_or_choice(cx, edge, &[13, 27, 32, 65]) & M32),
        "audio-event" => {
            // A popup's sound event (its +0x1ce8 or +0x1e00, 0x0061293a and 0x00612b19), never
            // none.
            let at = place(cx, 0x10C)?;
            let id = cx.rng.choice(&[-1, 0, 1, 4, 5]);
            let flag = cx.rng.randrange_to(2);
            cx.st.write(at + 0x104, &words(&[id, flag]));
            int(at)
        }
        "audio-preference-enable" => {
            let enabled = match edge {
                Some(e) => e as i64 % 2,
                None => cx.rng.randrange_to(2),
            };
            keys(cx).enable = enabled;
            int(enabled)
        }
        "audio-preference-all" => {
            let update_all = match edge {
                Some(e) => e as i64 % 2,
                None => cx.rng.randrange_to(2),
            };
            let enabled = keys(cx).enable;
            let address = keys(cx).preferences;
            let effects_callback = cx.ctx.function == "preferences_effects";
            let (own, other) = if effects_callback { (0xE5C8, 0xDF34) } else { (0xDF34, 0xE5C8) };
            let other_checked = if update_all != 0 || enabled != 0 { cx.rng.randrange_to(2) } else { 1 };
            let old_own = 1 - enabled;
            let old_all = if old_own != 0 { other_checked } else { 0 };
            cx.st.write(address + own + 0x688, &d(if update_all != 0 { enabled } else { old_own }));
            cx.st.write(address + other + 0x688, &d(other_checked));
            cx.st.write(address + 0xD8A0 + 0x688, &d(if update_all != 0 { old_all } else { enabled }));
            cx.st.write(address + 0xEC5C, &[old_all as u8]);
            cx.st.write(address + if effects_callback { 0xEC5D } else { 0xEC5E }, &[old_own as u8]);
            cx.st.write(address + if effects_callback { 0xEC5E } else { 0xEC5D }, &[other_checked as u8]);
            if let Some(a) = cx.places.get("game").copied() {
                let (effect, music) = if effects_callback { (old_own, other_checked) } else { (other_checked, old_own) };
                let flags = keys(cx).preference_flags & !12 | (if effect != 0 { 4 } else { 0 }) | (if music != 0 { 8 } else { 0 });
                cx.st.write(a + 0x20, &d(flags));
            }
            int(update_all)
        }
        "audio-effect-id" => {
            // All literals at direct call sites, plus the 0/1 register cases. 54ec40's tail
            // call writes index30 into its argument slot.
            let values: Vec<i64> = (0..55).filter(|i| ![4, 14, 20, 38, 42, 46, 51].contains(i)).collect();
            int(wrapped_or_choice(cx, edge, &values))
        }
        "audio-preferences" => int(preferences(cx, edge, playlist)?),
        // The preferences' speed picker (0xec64), as the paint leaves it: its owner and place, its
        // surface's picture or none, the speed set (0 to 2, the picker's three items) and what was
        // picked, an item or none (-1).
        "audio-speed-picker" => {
            let prefs = preferences(cx, edge, playlist)?;
            let picker = prefs + 0xEC64;
            let speed = cx.rng.randrange_to(3);
            cx.st.write(prefs + 0x15C88, &d(speed));
            let (x, y) = (cx.rng.randrange_to(1024), cx.rng.randrange_to(768));
            cx.st.write(picker + 0x34BC, &words(&[prefs, 3, 0, x, y, cx.rng.randrange(0x40, 0x120), 100]));
            cx.st.write(picker + 0x1C, &d(cx.rng.randrange(-1, 3)));
            let picture = if cx.rng.random() < 0.3 {
                0
            } else {
                let at = place(cx, 4)?;
                write_table(cx, at, &[(0xDC, "surface_height")])?;
                at
            };
            cx.st.write(picker + 0x23D4, &d(picture));
            int(picker)
        }
        // Its surface part (0x274), where that part's slot 0xc is called.
        "audio-preferences-surface" => int(preferences(cx, edge, playlist)? + 0x274),
        _ => panic!("engine_audio_policy: no kind {base}"),
    }
}

fn preferences(cx: &mut Cx, edge: Option<usize>, playlist: i64) -> R<i64> {
    let address = place(cx, 0x15CB0)?;
    let mut data = vec![0u8; 0x15CB0];
    let vtable = place(cx, 0x174)?;
    let mut vt = Sparse::new(0x174);
    for (offset, nargs) in [(4, 1), (8, 0), (0x110, 3), (0x124, 0), (0x170, 0)] {
        vt.put(offset, &d(entry(cx, &format!("audio_ok{nargs}"))));
    }
    cx.st.write_sparse(vtable, &vt);
    let button_vt = place(cx, 0x174)?;
    let mut bv = Sparse::new(0x174);
    for (offset, nargs) in [(4, 4), (8, 0), (0x124, 0), (0x170, 0)] {
        bv.put(offset, &d(entry(cx, &format!("audio_ok{nargs}"))));
    }
    cx.st.write_sparse(button_vt, &bv);
    let put = |data: &mut [u8], at: usize, v: i64| data[at..at + 4].copy_from_slice(&d(v));
    put(&mut data, 0, vtable);
    for offset in [0x5A0, 0xC74, 0x1213C, 0x134FC, 0x148BC] {
        put(&mut data, offset, vtable);
    }
    for offset in [0x1213C, 0x134FC, 0x148BC] {
        put(&mut data, offset + 0x584, 127);
    }
    put(&mut data, 0x574, cx.places.get("sprite_vtable").copied().unwrap_or(vtable));
    put(&mut data, 0x58C, 1024);
    put(&mut data, 0x590, 768);
    let picker_vb = place(cx, 12)?;
    cx.st.write(picker_vb, &words(&[-4, 0x64, 0x5DC]));
    put(&mut data, 0xEC64 + 0x2DBC, picker_vb);
    put(&mut data, 0xEC64 + 0x3398, vtable);
    let vbtable = place(cx, 12)?;
    cx.st.write(vbtable, &words(&[0, 0x20, 0x598]));
    let (effects, music) = (cx.rng.randrange_to(2), cx.rng.randrange_to(2));
    let both = if effects != 0 { music } else { 0 };
    let last = cx.rng.randrange_to(2);
    data[0xEC5C..0xEC62].copy_from_slice(&[both as u8, effects as u8, music as u8, effects as u8, music as u8, last as u8]);
    if cx.ctx.function == "preferences_poll" {
        let change = match edge {
            Some(e) => e as i64 % 4,
            None => cx.rng.randrange_to(4),
        };
        keys(cx).toggle = Some(change);
    }
    let toggle = keys(cx).toggle;
    for i in 0..33 {
        let ch = 0x1348 + i * 0x694;
        put(&mut data, ch, vbtable);
        put(&mut data, ch + 0x20, vtable);
        put(&mut data, ch + 0x598, button_vt);
        let mut checked = match ch {
            0xE5C8 => effects,
            0xDF34 => music,
            0xD8A0 => both,
            _ => cx.rng.randrange_to(2),
        };
        if toggle == Some(1) && ch == 0xD8A0 || toggle == Some(2) && ch == 0xE5C8 || toggle == Some(3) && ch == 0xDF34 {
            checked = 1 - checked;
        }
        put(&mut data, ch + 0x688, checked);
    }
    let (main, sfx, bgm) = (cx.rng.randrange_to(128), cx.rng.randrange_to(128), cx.rng.randrange_to(128));
    for (offset, v) in [(0x15C7C, sfx), (0x15C80, bgm), (0x15C84, main), (0x15C88, 1)] {
        put(&mut data, offset, v);
    }
    for (offset, v) in [(0x15C90, main as f64 / 127.0), (0x15C98, main as f64), (0x15CA0, sfx as f64), (0x15CA8, bgm as f64)] {
        data[offset..offset + 8].copy_from_slice(&v.to_le_bytes());
    }
    cx.st.write(address, &data);
    for (name, v) in [("main_volume", main), ("sound_volume", sfx), ("music_volume", bgm)] {
        if let Some(a) = cx.places.get(name) {
            cx.st.write(*a, &d(v));
        }
    }
    if let Some(a) = cx.places.get("game").copied() {
        let prefs = objects::preferences(cx.rng, &[4, 8]) & !12 | (if effects != 0 { 4 } else { 0 }) | (if music != 0 { 8 } else { 0 });
        cx.st.write(a + 0x20, &d(prefs));
        keys(cx).preference_flags = prefs;
    }
    if let Some(a) = cx.places.get("map_music").copied() {
        let on = edge.is_none() && cx.rng.randrange_to(2) != 0 || matches!(edge, Some(1 | 3 | 5 | 7));
        cx.st.write(a, &d(if on { playlist } else { 0 }));
    }
    if let Some(a) = cx.places.get("main_menu_shown").copied() {
        let open = cx.rng.randrange_to(2) as u8;
        cx.st.write(a, &[open]);
    }
    if let Some(a) = cx.places.get("screen_player") {
        cx.st.write(*a, &d(1));
    }
    if let Some(a) = cx.places.get("scroll_speed").copied() {
        let speed = cx.rng.randrange_to(3);
        cx.st.write(a, &d(speed));
    }
    keys(cx).preferences = address;
    Ok(address)
}

fn kinds() -> Vec<KindDecl> {
    let mut names = engine_audio::GUEST_NAMES.to_vec();
    names.extend_from_slice(POLICY_GUESTS);
    names.push("surface_height");
    KINDS.iter().map(|b| kind(b, if *b == "audio-effect-id" { 48 } else { 8 }, &names).wide()).collect()
}

pub fn module() -> Module {
    let mut m = crate::common::module("engine_audio_policy", kinds(), |cx, k: &Kind, edge| {
        hold_allocations(cx);
        value(cx, k.base, edge)
    });
    m.stubs = Some(|| Contribution { module: "ui.engine_audio_policy", callbacks: callbacks(), ..Contribution::default() });
    m.copies = vec![CopyRule { slot: "audio", names: COPIED, bases: KINDS }];
    m
}
