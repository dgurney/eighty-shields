//! A unit type's art's making and end, its INI's reader and FLCs, its
//! lists' deleting destructors, and the units' art
//! (`EngineState::unit_art`): its making, its end at the exit, and an
//! animation's hold on an art let go. The functions that walk the units,
//! read the scenario's art paths or reach the animator are the rules' and
//! the interface's.

use civ3_base::{F32, FixedString};

use crate::animation::{
	Animation, AnimationInfo, UnitArtCounts, UnitArtFlcs, UnitArtLengths, UnitArtNames,
	UnitArtSounds, UnitTypeArt, UnitTypeArtRef,
};
use crate::audio::{Sound, SoundDevice, SoundDevicePlace, SoundProxy, SoundWave};
use crate::audio_boot::sound_wave_manager_ended;
use crate::flc::{Flc, FlcRef};
use crate::graphics::animation_ends::list;
use crate::graphics::surface::delete_palette;
use crate::ini_file::IniFile;
use crate::list_template::{ListNode, ListNodeRef};
use crate::state::EngineState;
use crate::unit_art::{ArtPaths, UnitArt};

const FLOAT_0_001: f32 = f32::from_bits(0x3a83_126f);
const STR_AMB: &[u8] = b"amb";
const STR_ANIMATION_NOT_FOUND: &[u8] = b" Animation File not Found\n";
const STR_INI_ANIMATIONS: &[u8] = b"Animations";
const STR_INI_FAST_SPEED: &[u8] = b"Fast Speed";
const STR_INI_NORMAL_SPEED: &[u8] = b"Normal Speed";
const STR_INI_PALETTE: &[u8] = b"PALETTE";
const STR_INI_PALETTE_SECTION: &[u8] = b"Palette";
const STR_INI_SHOW_ATTACK_ONCE: &[u8] = b"ShowAttackAnimOnce";
const STR_INI_SHOW_DROP: &[u8] = b"ShowDrop";
const STR_INI_SHOW_LAUNCH: &[u8] = b"ShowLaunch";
const STR_INI_SOUND_EFFECTS: &[u8] = b"Sound Effects";
const STR_INI_SPEED: &[u8] = b"Speed";
const STR_INI_TIMING: &[u8] = b"Timing";
const STR_INI_VERSION: &[u8] = b"VERSION";
const STR_INI_VERSION_SECTION: &[u8] = b"Version";

impl AnimationInfo {
	/// The animations' info's constructor (0x00405c10) of `art`: its
	/// base's, its vtable, no path or palette, its 0xc -1 and the rest 0.
	pub fn construct(art: &mut UnitTypeArt) {
		art.vtable = civ3_base::vtable!(ANIMATION_INFO_BASE_VTABLE);
		art.vtable = civ3_base::vtable!(ANIMATION_INFO_VTABLE);
		art.width = 0;
		art.height = 0;
		art.trimmed_width = 0;
		art.trimmed_height = 0;
		art.unknown_20 = 0;
		art.unknown_24 = 0;
		art.path = None;
		art.palette = None;
		art.unknown_0c = -1;
	}
}

impl UnitTypeArt {
	/// A unit type's art's constructor (0x00404360): its info's, its lists
	/// empty, its vtable, no sounds' paths, its INI's flags as unread
	/// (ShowLaunch and ShowDrop 1).
	pub fn new() -> Self {
		let mut art = Self::default();
		AnimationInfo::construct(&mut art);
		let flcs = civ3_base::vtable!(UNIT_ART_FLCS_VTABLE);
		art.flcs = list(flcs);
		art.flcs2 = list(flcs);
		art.loaded = list(flcs);
		art.loaded2 = list(flcs);
		art.sounds = list(civ3_base::vtable!(UNIT_ART_SOUNDS_VTABLE));
		art.frame_lengths = list(civ3_base::vtable!(UNIT_ART_LENGTHS_VTABLE));
		art.frame_counts = list(civ3_base::vtable!(UNIT_ART_COUNTS_VTABLE));
		art.vtable = civ3_base::vtable!(UNIT_TYPE_ART_VTABLE);
		for k in 0..19 {
			art.sound_paths[k] = None;
		}
		art.unknown_1f4 = [0; 6];
		art.show_launch = 1;
		art.show_drop = 1;
		art.users = 0;
		art.release_countdown = 0;
		art.show_attack_once = 0;
		art
	}

	/// Its reset before its INI is read (0x004046c0): no users, no countdown
	/// and the INI's flags as unread. 0.
	pub fn reset(&mut self) -> u32 {
		self.unknown_1f4 = [0; 6];
		self.users = 0;
		self.release_countdown = 0;
		self.show_attack_once = 0;
		self.show_launch = 1;
		self.show_drop = 1;
		0
	}

	/// Its destructor (0x004044b0): the FLCs it loaded deleted (their
	/// second ones too where its version is 0), its sounds' paths freed,
	/// its sounds taken out of the mixer (the null ones too) and deleted,
	/// then its lists ended, last to first, and its info's. Nothing fills
	/// the second ones' list, whose null array the original reads
	/// (0x00404506) for an INI without VERSION; this reads it as the empty
	/// list it is.
	pub fn destruct(es: &mut EngineState, art: UnitTypeArtRef) {
		es.unit_type_arts[art].vtable = civ3_base::vtable!(UNIT_TYPE_ART_VTABLE);
		let mut k = 0;
		while k < es.unit_type_arts[art].loaded.count {
			let a = &es.unit_type_arts[art];
			let (flc, version) = (a.loaded.items()[k as usize], a.version);
			if let Some(flc) = flc {
				Flc::delete_with(es, flc, 1);
			}
			if version == 0
				&& let Some(flc) = second_flc(&es.unit_type_arts[art], k)
			{
				Flc::delete_with(es, flc, 1);
			}
			k += 1;
		}
		for k in 0..19 {
			let a = &mut es.unit_type_arts[art];
			if a.sound_paths[k].is_some() {
				a.sound_paths[k] = None;
			}
		}
		let mut k = 0;
		while k < es.unit_type_arts[art].sounds.count {
			let sound = es.unit_type_arts[art].sounds.items()[k as usize];
			if !sound_wave_manager_ended(es) {
				SoundDevice::mixer_remove(es, SoundDevicePlace::Wave, sound);
			}
			if let Some(sound) = es.unit_type_arts[art].sounds.items()[k as usize] {
				SoundProxy::delete_sound(es, sound, 1);
			}
			k += 1;
			es.unit_type_arts[art]
				.sounds
				.array
				.as_mut()
				.expect("its sounds")[k as usize - 1] = None;
		}
		let a = &mut es.unit_type_arts[art];
		a.sounds.array = None;
		a.sounds.capacity = 0;
		a.sounds.count = 0;
		a.frame_counts.destruct();
		a.frame_lengths.destruct();
		a.sounds.destruct();
		a.loaded2.destruct();
		a.loaded.destruct();
		a.flcs2.destruct();
		a.flcs.destruct();
		AnimationInfo::destruct(es, art);
	}

	/// Its vtable's slot 0: the scalar deleting destructor, the art freed
	/// for bit 0 of `flags`.
	pub fn delete_with(es: &mut EngineState, art: UnitTypeArtRef, flags: u32) {
		UnitTypeArt::destruct(es, art);
		if flags & 1 != 0 {
			es.unit_type_arts.remove(art);
		}
	}

	/// load_flc(path, flags) (0x00404710): an FLC made and opened (of its
	/// own palette where `flags` is -1), then the art's FLC of the next
	/// kind, its loaded FLC and the kind's frames (its header's
	/// frames_per_direction), and its palette the FLC's own: 0. Where the
	/// open fails, the FLC deleted, the kind without an FLC (none, and no
	/// second one), the debugger told, and 0x16.
	pub fn load_flc(es: &mut EngineState, art: UnitTypeArtRef, path: &[u8], flags: u32) -> u32 {
		let flc = es.flcs.insert(Flc::new());
		let load_flags = es.flcs[flc].load_flags;
		if Flc::open(
			es,
			flc,
			path,
			load_flags,
			None,
			u32::from(flags == 0xffff_ffff),
		) != 0
		{
			Flc::delete_with(es, flc, 1);
			let a = &mut es.unit_type_arts[art];
			a.flcs.push_dword(None);
			a.flcs2.push_dword(None);
			civ3_core::process::debug_output(civ3_base::text::until_nul(path));
			civ3_core::process::debug_output(STR_ANIMATION_NOT_FOUND);
			return 0x16;
		}
		let frames = Flc::header_of(es, flc).frames_per_direction;
		let own = es.flcs[flc].own_palette;
		let a = &mut es.unit_type_arts[art];
		a.flcs.push_dword(Some(flc));
		a.loaded.push_dword(Some(flc));
		a.frame_counts.push_dword(i32::from(frames));
		a.palette = own;
		0
	}

	/// The art's extent (0x00405830): the largest trimmed width and height
	/// and width and height of its kinds' FLCs' frames, kept where they are
	/// larger. 0.
	pub fn finish(es: &mut EngineState, art: UnitTypeArtRef) -> u32 {
		for k in 0..19 {
			let Some(flc) = es.unit_type_arts[art].flcs.items()[k] else {
				continue;
			};
			let sprite = &es.flcs[flc].player.sprite;
			let (tw, th, w, h) = (
				sprite.trimmed_width,
				sprite.trimmed_height,
				sprite.width,
				sprite.height,
			);
			let a = &mut es.unit_type_arts[art];
			a.trimmed_width = a.trimmed_width.max(tw);
			a.trimmed_height = a.trimmed_height.max(th);
			a.width = a.width.max(w);
			a.height = a.height.max(h);
		}
		0
	}

	/// read_ini(path, flags) (0x00404ab0, its vtable's slot 8): the art of a
	/// unit type's INI, read through an INI file of the original's frame:
	/// its path (as the scenario resolves it), its Speed's speeds, its
	/// VERSION, its PALETTE (a file of the INI's folder), its ShowLaunch,
	/// ShowDrop and ShowAttackAnimOnce; then each kind's FLC (a file of the
	/// INI's folder): none for a kind that names none, the one loaded for an
	/// earlier kind of the same name (with its second one where the version
	/// is 0, none as the list has none: `second_flc`), or one loaded now;
	/// each kind's frame's seconds (the FLC's
	/// milliseconds a frame, by 0.001, or 0 without its FLC); and each kind's
	/// sound: none, an AMB's path kept for the animation's load
	/// (Animation::load_sounds), or a WAV loaded and added to the sound
	/// mixer. Then its extent. 0.
	pub fn read_ini(
		es: &mut EngineState,
		paths: &mut dyn ArtPaths,
		art: UnitTypeArtRef,
		path: &[u8],
		flags: u32,
	) -> u32 {
		let mut folder = FixedString::<0x400>::new();
		let mut value = FixedString::<100>::new();
		let mut seconds = F32::default();
		let resolved = resolve(paths, es, path);
		// The path is one the resolver has just found (a file of at most
		// MAX_PATH bytes), so it and a 100-byte name after it fit the
		// folder.
		folder.assign(path);
		let mut end = 0;
		if let Some(slash) = folder.view().iter().rposition(|&b| b == b'\\') {
			end = slash + 1;
			folder[end] = 0;
		}
		// strcpy of the value to the folder's end: the folder then names its
		// file.
		let in_folder = |folder: &mut FixedString<0x400>, value: &FixedString<100>| {
			folder[end] = 0;
			folder.append(value.view());
		};
		let mut file = IniFile::new(&resolved);
		es.unit_type_arts[art].path = Some(resolved.clone());
		let none = civ3_base::literals::source::STR_NONE;
		let text =
			|es: &mut EngineState, file: &mut IniFile, value: &mut FixedString<100>, key: &[u8]| {
				file.read_string(es, key, value.data_mut(), none);
			};
		let number = |es: &mut EngineState, file: &mut IniFile, key: &[u8], fallback: i32| -> i32 {
			let mut out = 0;
			file.read_int(es, key, &mut out, fallback);
			out
		};
		file.set_section(STR_INI_SPEED);
		let n = number(es, &mut file, STR_INI_NORMAL_SPEED, 100);
		es.unit_type_arts[art].normal_speed = n;
		let n = number(es, &mut file, STR_INI_FAST_SPEED, 150);
		es.unit_type_arts[art].fast_speed = n;
		file.set_section(STR_INI_VERSION_SECTION);
		let n = number(es, &mut file, STR_INI_VERSION, 0);
		es.unit_type_arts[art].version = n;
		file.set_section(STR_INI_PALETTE_SECTION);
		text(es, &mut file, &mut value, STR_INI_PALETTE);
		if value.is_empty() {
			es.unit_type_arts[art].palette_path.assign(value.view());
		} else {
			in_folder(&mut folder, &value);
			// A file found, so at most MAX_PATH bytes with its NUL.
			let found = resolve(paths, es, folder.view());
			es.unit_type_arts[art].palette_path.assign(&found);
		}
		file.set_section(STR_INI_ANIMATIONS);
		let n = number(es, &mut file, STR_INI_SHOW_LAUNCH, 1);
		es.unit_type_arts[art].show_launch = n;
		let n = number(es, &mut file, STR_INI_SHOW_DROP, 1);
		es.unit_type_arts[art].show_drop = n;
		let n = number(es, &mut file, STR_INI_SHOW_ATTACK_ONCE, 0);
		es.unit_type_arts[art].show_attack_once = n;
		let mut names: UnitArtNames = list(civ3_base::vtable!(UNIT_ART_NAMES_VTABLE));
		let kind_name = |es: &EngineState, k: usize| es.animation_kind_names[k].get();
		for k in 0..19 {
			text(es, &mut file, &mut value, kind_name(es, k));
			in_folder(&mut folder, &value);
			if value.is_empty() {
				let a = &mut es.unit_type_arts[art];
				a.flcs.push_dword(None);
				a.flcs2.push_dword(None);
				a.frame_counts.push_dword(1);
				continue;
			}
			let mut i = 0;
			while i < names.count && names.items()[i as usize].as_deref() != Some(folder.view()) {
				i += 1;
			}
			if i < names.count {
				let a = &es.unit_type_arts[art];
				let flc = a.loaded.items()[i as usize];
				let second = if a.version == 0 {
					second_flc(a, i)
				} else {
					None
				};
				let loaded = a.loaded.items()[i as usize].expect("a named FLC was loaded");
				let frames = Flc::header_of(es, loaded).frames_per_direction;
				let a = &mut es.unit_type_arts[art];
				a.flcs.push_dword(flc);
				a.flcs2.push_dword(second);
				a.frame_counts.push_dword(i32::from(frames));
				continue;
			}
			let animation_path = resolve(paths, es, folder.view());
			if UnitTypeArt::load_flc(es, art, &animation_path, flags) == 0 {
				names.push_dword(Some(folder.view().to_vec()));
			} else {
				es.unit_type_arts[art].frame_counts.push_dword(1);
			}
		}
		for name in names.array.iter_mut().flatten().take(names.count as usize) {
			if name.is_some() {
				*name = None;
			}
		}
		file.set_section(STR_INI_TIMING);
		for k in 0..19 {
			file.read_float(es, kind_name(es, k), &mut seconds, 0x3f00_0000);
			let a = &es.unit_type_arts[art];
			let flc = match &a.flcs.array {
				Some(table) => table[k],
				None => None,
			};
			let Some(flc) = flc else {
				es.unit_type_arts[art]
					.frame_lengths
					.push_dword(F32::new(0.0));
				continue;
			};
			let mut ms = 0u32;
			if es.flcs[flc].data.is_some() {
				let header = Flc::header_of(es, flc);
				let frames = u32::from(header.frames_per_direction);
				if frames == 0 {
					civ3_base::x86::divide_error("UnitTypeArt::read_ini");
				}
				ms = header.direction_ms / frames;
			}
			es.unit_type_arts[art]
				.frame_lengths
				.push_dword(seconds_of(ms));
		}
		file.set_section(STR_INI_SOUND_EFFECTS);
		for k in 0..19 {
			text(es, &mut file, &mut value, kind_name(es, k));
			in_folder(&mut folder, &value);
			if value.is_empty() {
				es.unit_type_arts[art].sounds.push_dword(None);
				continue;
			}
			if value.view().windows(STR_AMB.len()).any(|w| w == STR_AMB) {
				let sound_path = resolve(paths, es, folder.view());
				let a = &mut es.unit_type_arts[art];
				if a.sound_paths[k].is_some() {
					a.sound_paths[k] = None;
				}
				a.sound_paths[k] = Some(sound_path);
				a.sounds.push_dword(None);
				continue;
			}
			let sound = es.sounds.insert(Sound::Proxy(SoundWave::new()));
			let sound_path = resolve(paths, es, folder.view());
			if SoundWave::open_wave_file(es, sound, Some(&sound_path), 0) == 0 {
				SoundDevice::mixer_add(es, SoundDevicePlace::Wave, 1, Some(sound));
				es.unit_type_arts[art].sounds.push_dword(Some(sound));
				continue;
			}
			SoundProxy::delete_sound(es, sound, 1);
			es.unit_type_arts[art].sounds.push_dword(None);
		}
		UnitTypeArt::finish(es, art);
		// The names' list's destructor, then the INI file's.
		names.destruct();
		file.destruct();
		0
	}
}

/// The seconds of a frame of `ms` milliseconds: by 0.001, in doubles,
/// stored as a float.
fn seconds_of(ms: u32) -> F32 {
	F32::new((f64::from(ms) * f64::from(FLOAT_0_001)) as f32)
}

/// The art's loaded second FLC `k`, none where its list has none: nothing
/// fills that list, whose null array the original reads where the version
/// is 0.
fn second_flc(art: &UnitTypeArt, k: u32) -> Option<FlcRef> {
	art.loaded2.items().get(k as usize).copied().flatten()
}

/// `name` as the scenario resolves it, fatal where it finds none.
fn resolve(paths: &mut dyn ArtPaths, es: &mut EngineState, name: &[u8]) -> Vec<u8> {
	paths.resolve(es, name, true)
}

// The deleting destructors of the art's lists (of the FLCs, the sounds, the
// frames' lengths and counts) and of the INI reader's list of the FLCs'
// names: the array freed; the block, for bit 0, is the list's owner's.
impl UnitArtFlcs {
	pub fn delete_with(&mut self, flags: u32) {
		self.destruct();
	}
}

impl UnitArtSounds {
	pub fn delete_with(&mut self, flags: u32) {
		self.destruct();
	}
}

impl UnitArtLengths {
	pub fn delete_with(&mut self, flags: u32) {
		self.destruct();
	}
}

impl UnitArtCounts {
	pub fn delete_with(&mut self, flags: u32) {
		self.destruct();
	}
}

impl UnitArtNames {
	pub fn delete_with(&mut self, flags: u32) {
		self.destruct();
	}
}

/// A std::list's head node, made with operator new: its own next and
/// previous.
fn make_head(es: &mut EngineState) -> ListNodeRef<UnitTypeArt> {
	let head = es.unit_art_nodes.insert(ListNode::default());
	let node = &mut es.unit_art_nodes[head];
	node.next = Some(head);
	node.prev = Some(head);
	head
}

/// A node of a list unlinked and freed (PtrList::erase's), its size one
/// less.
pub fn erase(es: &mut EngineState, node: ListNodeRef<UnitTypeArt>, size: &mut u32) {
	let n = es.unit_art_nodes[node].clone();
	let (prev, next) = (
		n.prev.expect("a linked node"),
		n.next.expect("a linked node"),
	);
	es.unit_art_nodes[prev].next = Some(next);
	es.unit_art_nodes[next].prev = Some(prev);
	es.unit_art_nodes.remove(node);
	*size -= 1;
}

fn erase_all(es: &mut EngineState, head: ListNodeRef<UnitTypeArt>, size: &mut u32) {
	let mut node = es.unit_art_nodes[head]
		.next
		.expect("a list's head is linked");
	while node != head {
		let next = es.unit_art_nodes[node].next.expect("a linked node");
		erase(es, node, size);
		node = next;
	}
}

/// A node of `value` put at the end of a list (PtrList::insert before the
/// head, inlined), its size one more.
pub fn push_back(
	es: &mut EngineState,
	head: ListNodeRef<UnitTypeArt>,
	size: &mut u32,
	value: UnitTypeArtRef,
) {
	let last = es.unit_art_nodes[head].prev;
	let node = es.unit_art_nodes.insert(ListNode::default());
	es.unit_art_nodes[node].next = Some(head);
	es.unit_art_nodes[node].prev = Some(last.unwrap_or(node));
	es.unit_art_nodes[head].prev = Some(node);
	let prev = es.unit_art_nodes[node].prev.expect("just linked");
	es.unit_art_nodes[prev].next = Some(node);
	es.unit_art_nodes[node].value = Some(value);
	*size += 1;
}

/// An animation's hold on its art let go: where it was the art's last user,
/// the art goes to the released list, freed after ten refreshes; its sounds
/// are released and it holds no art.
fn let_go(es: &mut EngineState, a: &mut Animation) {
	if a.holds_art == 0 {
		return;
	}
	let art = a.art().expect("an animation that holds art has it");
	es.unit_type_arts[art].users -= 1;
	if es.unit_type_arts[art].users == 0 {
		let head = es.unit_art.released.expect("the units' art's lists");
		let mut size = es.unit_art.released_count;
		push_back(es, head, &mut size, art);
		es.unit_art.released_count = size;
		es.unit_type_arts[art].release_countdown = 10;
	}
	a.sounds_release(es);
	a.holds_art = 0;
}

impl UnitArt {
	/// The units' art's constructor (0x00405d40): its two lists, each a head
	/// made with operator new, and its vtable. Each list's allocator, an
	/// empty class's byte that nothing reads, is 0 (the original copies
	/// bytes of its frame that nothing sets, 0x00405d58 and 0x00405d85).
	pub fn new(es: &mut EngineState) -> Self {
		let released = make_head(es);
		let loaded = make_head(es);
		Self {
			vtable: civ3_base::vtable!(UNIT_ART_VTABLE),
			released_allocator: 0,
			released: Some(released),
			released_count: 0,
			loaded_allocator: 0,
			loaded: Some(loaded),
			loaded_count: 0,
			..Self::default()
		}
	}

	/// Its destructor (0x00405df0): the arts it loaded deleted and both
	/// lists emptied, its palettes ended, the palettes' and sheets' lists
	/// released and the dimmed colour tables freed, then each list's head
	/// freed.
	pub fn destruct(es: &mut EngineState) {
		let loaded = es.unit_art.loaded.expect("the units' art's lists");
		let released = es.unit_art.released.expect("the units' art's lists");
		let mut node = es.unit_art_nodes[loaded]
			.next
			.expect("a list's head is linked");
		while node != loaded {
			if let Some(held) = es.unit_art_nodes[node].value {
				UnitTypeArt::delete_with(es, held, 1);
			}
			node = es.unit_art_nodes[node].next.expect("a linked node");
		}
		let mut size = es.unit_art.loaded_count;
		erase_all(es, loaded, &mut size);
		es.unit_art.loaded_count = size;
		let mut size = es.unit_art.released_count;
		erase_all(es, released, &mut size);
		es.unit_art.released_count = size;
		for k in 0..32 {
			if let Some(palette) = es.unit_art.palettes[k] {
				delete_palette(es, palette);
			}
		}
		unit_art_release_lists(es);
		unit_art_free_shades(es);
		for head in [loaded, released] {
			let mut size = if head == loaded {
				es.unit_art.loaded_count
			} else {
				es.unit_art.released_count
			};
			erase_all(es, head, &mut size);
			es.unit_art_nodes.remove(head);
			if head == loaded {
				es.unit_art.loaded = None;
				es.unit_art.loaded_count = 0;
			} else {
				es.unit_art.released = None;
				es.unit_art.released_count = 0;
			}
		}
	}

	/// The scalar deleting destructor of the engine's unit art (its place is
	/// the engine state's).
	pub fn scalar_deleting_destructor(es: &mut EngineState, flags: u32) {
		UnitArt::destruct(es);
	}

	/// UnitArt::release_animation(animation) (0x00406200): its hold on its
	/// art let go.
	pub fn release_animation(es: &mut EngineState, animation: &mut Animation) {
		let_go(es, animation);
	}
}

/// Its static initialiser's exit destructor (0x00405d30).
pub fn unit_art_destroy(es: &mut EngineState) {
	UnitArt::destruct(es);
}

/// The palettes' and the sheets' lists released (0x004039b0): each palette
/// ended and freed, each sheet deleted (its slot 0), then each list deleted
/// (its slot 0) and none. 0.
pub fn unit_art_release_lists(es: &mut EngineState) -> u32 {
	if let Some(mut palettes) = es.unit_art_palettes.take() {
		for k in 0..palettes.count as usize {
			if let Some(palette) = palettes.items()[k] {
				delete_palette(es, palette);
			}
		}
		palettes.delete_with(1);
	}
	if let Some(mut sheets) = es.unit_art_sheets.take() {
		for k in 0..sheets.count as usize {
			if let Some(sheet) = sheets.items()[k] {
				match sheet {}
			}
		}
		sheets.delete_with(1);
	}
	0
}

/// The dimmed colour tables' block freed (0x00404330). 0. The original
/// leaves its pointer, which nothing reads after the exit that frees it;
/// this clears it.
pub fn unit_art_free_shades(es: &mut EngineState) -> u32 {
	es.resource_shade = None;
	0
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn constructed() {
		let art = UnitTypeArt::new();
		assert_eq!(art.vtable, civ3_base::vtable!(UNIT_TYPE_ART_VTABLE));
		assert_eq!((art.unknown_0c, art.show_launch, art.show_drop), (-1, 1, 1));
		assert_eq!(
			art.sounds.vtable,
			civ3_base::vtable!(UNIT_ART_SOUNDS_VTABLE)
		);
		let mut es = Box::new(EngineState::new());
		es.unit_art = UnitArt::new(&mut es);
		let head = es.unit_art.released.unwrap();
		let art = es.unit_type_arts.insert(UnitTypeArt::new());
		let mut size = 0;
		push_back(&mut es, head, &mut size, art);
		push_back(&mut es, head, &mut size, art);
		assert_eq!(size, 2);
		erase_all(&mut es, head, &mut size);
		assert_eq!(size, 0);
		assert_eq!(es.unit_art_nodes[head].next, Some(head));
		assert_eq!(FLOAT_0_001.to_bits(), 0.001f32.to_bits());
	}

	#[test]
	fn frame_seconds() {
		// Expected stored float bits for frame lengths in seconds.
		let lengths: Vec<u32> = [0, 33, 66, 100, 125, 250, 1000]
			.into_iter()
			.map(|ms| seconds_of(ms).stored())
			.collect();
		assert_eq!(
			lengths,
			[
				0,
				0x3d07_2b02,
				0x3d87_2b02,
				0x3dcc_cccd,
				0x3e00_0000,
				0x3e80_0000,
				0x3f80_0000
			]
		);
	}
}
