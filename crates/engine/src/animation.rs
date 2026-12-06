//! The map animation of a unit or city (0x188 bytes, embedded in Unit at
//! 0x27c and City at 0x3bc), the lists of dwords that it and unit art keep,
//! and a unit type's art.
//!
//! The animation's bases (AnimationSummary at +4, AnimationBase) and the
//! art's (AnimationInfoBase, AnimationInfo) are monomorphic: one struct
//! each, with the bases' own functions those of the marker types
//! `AnimationSummary`, `AnimationBase`, `AnimationInfoBase` and
//! `AnimationInfo`.

use civ3_base::hash::{ObjectKey, Reference, Target};
use civ3_base::{F32, Fields, FixedString, Handle, Vtable};

use crate::audio::SoundRef;
use crate::flc::{FlcPlayer, FlcRef, PaletteRef};

/// A list of dwords: its array, its capacity and its count, which the
/// pushes grow from 20 by doubling. Each kind of list is a class of its own
/// (its `vtable`), whose vtable's one slot is its scalar deleting
/// destructor; `T` is what the kind's elements are: pointers (an FLC or a
/// sound of each kind), floats or counts.
#[derive(Fields, Clone, Debug)]
pub struct DwordList<T: 'static> {
	pub vtable: Vtable,
	/// 0x04, or null; the original stream records its presence
	#[hash(presence)]
	pub array: Option<Vec<T>>,
	/// 0x08
	pub capacity: u32,
	/// 0x0c
	pub count: u32,
}

impl<T> Default for DwordList<T> {
	fn default() -> Self {
		Self {
			vtable: Vtable::NONE,
			array: None,
			capacity: 0,
			count: 0,
		}
	}
}

impl<T> DwordList<T> {
	/// The elements as what the list holds.
	pub fn items(&self) -> &[T] {
		self.array.as_deref().unwrap_or(&[])
	}
}

/// What the sheets' list holds, deleted through slot 0 of its vtable. The
/// game only ever adds none to it, so nothing more of its class is known.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Sheet {}

/// The kinds of list: an animation's own, a unit type's art's FLCs, its
/// sounds, its frames' lengths, its frames' counts, the units' art's names,
/// its sheets and its palettes.
pub type AnimationList = DwordList<u32>;
pub type UnitArtFlcs = DwordList<Option<FlcRef>>;
pub type UnitArtSounds = DwordList<Option<SoundRef>>;
pub type UnitArtLengths = DwordList<F32>;
pub type UnitArtCounts = DwordList<i32>;
pub type UnitArtNames = DwordList<Option<Vec<u8>>>;
pub type UnitArtSheets = DwordList<Option<Sheet>>;
pub type UnitArtPalettes = DwordList<Option<PaletteRef>>;

/// The object that holds an animation (the unit, set as a unit is made
/// (0x00569a06) and as a load places it), which the engine cannot name: its
/// handle's parts, and its key as the value hash registers its kind's
/// objects, so a reference to it resolves to the unit.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct AnimationObject {
	pub key: ObjectKey,
	pub index: u32,
	pub generation: u32,
}
civ3_base::pointer_layout!(AnimationObject);

impl AnimationObject {
	pub fn of<T: 'static>(handle: Handle<T>) -> Self {
		Self {
			key: ObjectKey::of(handle),
			index: handle.index(),
			generation: handle.generation(),
		}
	}

	/// Its handle as a `T`'s, where it is one.
	pub fn handle<T: 'static>(self) -> Option<Handle<T>> {
		let handle = Handle::<T>::from_parts(self.index, self.generation);
		(ObjectKey::of(handle) == self.key).then_some(handle)
	}
}

impl Reference for AnimationObject {
	fn target(&self) -> Target {
		Target::Object {
			key: self.key,
			offset: 0,
		}
	}
}

/// The receiver of AnimationSummary::complete (0x00403c70) and
/// AnimationSummary::arrive (0x00403ca0), the animation's base at its
/// second vtable word: its functions.
pub struct AnimationSummary;
/// The animation's base (0x00665444 its vtable): its functions.
pub struct AnimationBase;

/// The animation: its vtable, its summary at 4 (its vtable, direction,
/// queued_kind, the tile, x and y, playing_direction, kind, to_x, to_y and
/// unknown_2c), the base's own state, then its own state from 0x58, which
/// the base's constructor and destructor leave alone.
///
/// The value hash leaves out the playback fields that are not set
/// (0x00402270), the FLC players and the sound handles; `object` points
/// back to the unit containing the animation (0x00569a06), and of `info`
/// only its presence counts: release_animation (0x00406200) drops the last
/// user without clearing it, and refresh (0x00406120) can free the art
/// while a city's animation survives.
#[derive(Fields, Clone, Debug, Default)]
pub struct Animation {
	pub vtable: Vtable,
	pub summary_vtable: Vtable,
	pub direction: i32,
	pub queued_kind: i32,
	pub tile_x: i32,
	pub tile_y: i32,
	pub x: i32,
	pub y: i32,
	pub playing_direction: i32,
	pub kind: i32,
	pub to_x: i32,
	pub to_y: i32,
	pub unknown_2c: F32,
	/// 0x034, -1 from the base's constructor; UnitArt::load_animation's
	/// 4th argument
	pub base_unknown_34: i32,
	/// 0x038, 0 from it
	pub base_unknown_38: u32,
	/// 0x03c, 0 from it
	pub base_unknown_3c: u32,
	/// 0x040, 1 from it
	pub base_unknown_40: u8,
	#[hash(skip)]
	pub pad40: [u8; 3],
	/// 0x044, a list of dwords
	pub list: AnimationList,
	/// 0x054
	#[hash(skip)]
	pub unknown_54: u32,
	/// 0x058, which plays its kind's FLC; its sprite is the frame
	/// (0x004e45e0 draws it)
	#[hash(skip)]
	pub player: FlcPlayer,
	/// 0x09c, another
	#[hash(skip)]
	pub player2: FlcPlayer,
	/// 0x0e0, 0 where its art is given
	#[hash(skip)]
	pub unknown_e0: u32,
	/// 0x0e4, the unit's art (C3X's Animation_Info, AnimationInfo), or null
	#[hash(presence)]
	pub info: Option<UnitTypeArtRef>,
	/// 0x0e8, -1, or what the art's sound gave as it played [guess]
	pub sound_id: i32,
	/// 0x0ec, the seconds the step has still to play
	#[hash(skip)]
	pub pending: F32,
	/// 0x0f0, the seconds of its frame played
	pub frame_time: F32,
	/// 0x0f4, a move's seconds toward x [guess]
	pub move_x: F32,
	/// 0x0f8, toward y [guess]
	pub move_y: F32,
	/// 0x0fc, the frame it shows: a tile effect's random start draws it
	pub frame: i32,
	/// 0x100, the seconds of a frame of its kind, at its speed
	#[hash(skip)]
	pub frame_length: F32,
	/// 0x104, 1.0 from the constructor
	pub speed: F32,
	/// 0x108, the kind it goes back to (2 from the constructor) [guess]
	pub rest_kind: i32,
	/// 0x10c
	#[hash(skip)]
	pub unknown_10c: u32,
	/// 0x110, it stays at its kind's last frame (a death's, a
	/// fortification's)
	pub holds_last_frame: u8,
	/// 0x111, it holds one of its art's users (UnitArt::load_animation);
	/// the zone of control animates only a unit with it set
	pub holds_art: u8,
	#[hash(skip)]
	pub pad111: [u8; 2],
	/// 0x114, the kind and direction its step played last, and those that
	#[hash(skip)]
	pub last_kind: i32,
	/// 0x118, unit_art_actions and unit_art_directions give after them
	#[hash(skip)]
	pub next_kind: i32,
	/// 0x11c
	#[hash(skip)]
	pub last_direction: i32,
	/// 0x120
	#[hash(skip)]
	pub next_direction: i32,
	/// 0x124, cleared by the step
	pub unknown_124: u8,
	/// 0x125, its kind was set again to the one it played
	pub restarted: u8,
	/// 0x126, set by a kind's start [guess]
	pub started: u8,
	#[hash(skip)]
	pub pad126: u8,
	/// 0x128, its owner's race, which UnitArt::load_animation sets
	#[hash(skip)]
	pub race: i32,
	/// 0x12c, 0 from the animator's reset at a load
	pub unknown_12c: i32,
	/// 0x130, the seconds to an idle unit's next fidget: 90 to 190 [guess]
	pub idle_countdown: F32,
	/// 0x134, the unit that holds it: 0 from the constructor, set as a unit
	/// is made (0x00569a06) and as a load places it
	#[hash(reference)]
	pub object: Option<AnimationObject>,
	/// 0x138, a sound of each kind, or null
	#[hash(skip)]
	pub sounds: [Option<SoundRef>; 19],
	/// 0x184, cleared after SDI's destruction animation
	pub unknown_184: u8,
	/// 0x185, set while it moves toward its target [guess]
	pub moving: u8,
	/// 0x186, set while the step animates [guess]
	pub unknown_186: u8,
	#[hash(skip)]
	pub pad4: [u8; 0x188 - 0x187],
}

/// An animation that something keeps a pointer to apart from its holder:
/// a strike's effect, a local of the rules' frame that the animator lists
/// among its battle effects, made in the engine state's arena for the
/// frame's life.
pub type AnimationRef = Handle<Animation>;

impl Animation {
	// The kinds of animation, by C3X's AnimationType, of those the code
	// plays.
	/// C3X's AT_DEFAULT
	pub const idle: i32 = 1;
	/// AT_ATTACK1
	pub const attack: i32 = 3;
	/// AT_DEATH
	pub const death: i32 = 6;
	/// AT_FORTIFY
	pub const fortify: i32 = 7;

	/// Its art: the unit type's.
	pub fn art(&self) -> Option<UnitTypeArtRef> {
		self.info
	}

	pub fn set_pending_bits(&mut self, bits: u32) {
		self.pending = F32::from_stored(bits);
	}

	/// The vtable of its summary (AnimationSummary::arrive's and
	/// AnimationSummary::complete's `this`).
	pub fn summary_vtable(&self) -> Vtable {
		self.summary_vtable
	}
}

/// The animations' info (0x006654e8, C3X's Animation_Info's first part):
/// what a unit type's art derives from: its functions.
pub struct AnimationInfoBase;
/// The animations' info's own functions.
pub struct AnimationInfo;

/// A unit type's art (0x006654ac, the rest of C3X's Animation_Info), which
/// its INI's reader (its slot 8) fills: by Animation's kind, an FLC each
/// (or null), a second one each, and the sounds, their paths, the seconds
/// of a frame and the frames; the FLCs loaded, which it owns, and the
/// speeds and flags of the INI. Its fields from AnimationInfoBase first.
#[derive(Fields, Clone, Debug)]
#[save(none)]
pub struct UnitTypeArt {
	pub vtable: Vtable,
	/// 0x04, the INI's path, or null; the destructor frees it
	#[hash(skip)]
	pub path: Option<Vec<u8>>,
	/// 0x08, the palette of the art's last FLC loaded (its own_palette)
	#[hash(skip)]
	pub palette: Option<PaletteRef>,
	/// 0x0c, -1 from the constructor
	pub unknown_0c: i32,
	/// 0x10, a unit type's art's: the largest of its FLCs' frames
	/// (UnitTypeArt::finish)
	pub width: i32,
	/// 0x14
	pub height: i32,
	/// 0x18, the largest of their frames trimmed
	pub trimmed_width: i32,
	/// 0x1c
	pub trimmed_height: i32,
	/// 0x20, which slot 0x4c gives
	pub unknown_20: u32,
	/// 0x24, which slot 0x50 gives
	pub unknown_24: u32,
	/// 0x028, the INI's PALETTE, a file of the art's folder
	pub palette_path: FixedString<0x104>,
	/// 0x12c, the INI's Normal Speed (100 if it has none)
	pub normal_speed: i32,
	/// 0x130, Fast Speed (150), which a move's pace is divided by
	pub fast_speed: i32,
	/// 0x134, VERSION (0); 0 where the art owns its second FLCs too
	pub version: i32,
	/// 0x138, an Flc each kind, or null
	pub flcs: UnitArtFlcs,
	/// 0x148, another each kind, or null
	pub flcs2: UnitArtFlcs,
	/// 0x158, the FLCs it loaded, which it owns
	pub loaded: UnitArtFlcs,
	/// 0x168, their second ones, which it owns where version is 0
	pub loaded2: UnitArtFlcs,
	/// 0x178, a sound each kind, or null
	pub sounds: UnitArtSounds,
	/// 0x188, each kind's sound's path where it is not a WAV, or null
	#[hash(skip)]
	pub sound_paths: [Option<Vec<u8>>; 19],
	/// 0x1d4, floats: the seconds of a frame of each kind
	pub frame_lengths: UnitArtLengths,
	/// 0x1e4, each kind's frames a direction (1 without its FLC)
	pub frame_counts: UnitArtCounts,
	/// 0x1f4, 0 from the constructor and its reset
	pub unknown_1f4: [u32; 6],
	/// 0x20c, the animations that hold it (Animation::holds_art)
	pub users: i32,
	/// 0x210, the units' art's refreshes left before it frees the art no
	/// animation holds
	pub release_countdown: i32,
	/// 0x214, the INI's ShowLaunch (1)
	pub show_launch: i32,
	/// 0x218, ShowDrop (1)
	pub show_drop: i32,
	/// 0x21c, ShowAttackAnimOnce (0)
	pub show_attack_once: i32,
}
pub type UnitTypeArtRef = Handle<UnitTypeArt>;

impl Default for UnitTypeArt {
	fn default() -> Self {
		Self {
			vtable: Vtable::NONE,
			path: None,
			palette: None,
			unknown_0c: 0,
			width: 0,
			height: 0,
			trimmed_width: 0,
			trimmed_height: 0,
			unknown_20: 0,
			unknown_24: 0,
			palette_path: FixedString::new(),
			normal_speed: 0,
			fast_speed: 0,
			version: 0,
			flcs: DwordList::default(),
			flcs2: DwordList::default(),
			loaded: DwordList::default(),
			loaded2: DwordList::default(),
			sounds: DwordList::default(),
			sound_paths: std::array::from_fn(|_| None),
			frame_lengths: DwordList::default(),
			frame_counts: DwordList::default(),
			unknown_1f4: [0; 6],
			users: 0,
			release_countdown: 0,
			show_launch: 0,
			show_drop: 0,
			show_attack_once: 0,
		}
	}
}

#[cfg(test)]
mod tests {
	use super::*;
	use civ3_base::layout::OriginalLayout;

	#[test]
	fn dword_lists() {
		// The original layout of DwordList, which every kind shares.
		assert_eq!(civ3_base::original_offset!(UnitArtFlcs, "array"), 0x4);
		assert_eq!(civ3_base::original_offset!(UnitArtFlcs, "capacity"), 0x8);
		assert_eq!(civ3_base::original_offset!(UnitArtFlcs, "count"), 0xc);
		assert_eq!(AnimationList::LAYOUT.size, 0x10);
		assert_eq!(UnitArtLengths::LAYOUT.size, 0x10);
	}

	#[test]
	fn animation() {
		// The original layout of Animation.
		for (path, at) in [
			("direction", 0x8),
			("queued_kind", 0xc),
			("tile_x", 0x10),
			("tile_y", 0x14),
			("x", 0x18),
			("y", 0x1c),
			("playing_direction", 0x20),
			("kind", 0x24),
			("to_x", 0x28),
			("to_y", 0x2c),
			("unknown_2c", 0x30),
			("base_unknown_34", 0x34),
			("base_unknown_38", 0x38),
			("base_unknown_3c", 0x3c),
			("base_unknown_40", 0x40),
			("list", 0x44),
			("unknown_54", 0x54),
			("player", 0x58),
			("player2", 0x9c),
			("unknown_e0", 0xe0),
			("info", 0xe4),
			("sound_id", 0xe8),
			("pending", 0xec),
			("frame_time", 0xf0),
			("move_x", 0xf4),
			("move_y", 0xf8),
			("frame", 0xfc),
			("frame_length", 0x100),
			("speed", 0x104),
			("rest_kind", 0x108),
			("unknown_10c", 0x10c),
			("holds_last_frame", 0x110),
			("holds_art", 0x111),
			("last_kind", 0x114),
			("next_kind", 0x118),
			("last_direction", 0x11c),
			("next_direction", 0x120),
			("unknown_124", 0x124),
			("restarted", 0x125),
			("started", 0x126),
			("race", 0x128),
			("unknown_12c", 0x12c),
			("idle_countdown", 0x130),
			("object", 0x134),
			("sounds", 0x138),
			("unknown_184", 0x184),
			("moving", 0x185),
			("unknown_186", 0x186),
		] {
			assert_eq!(
				civ3_base::layout::offset_of(&Animation::LAYOUT, path),
				at,
				"{path}"
			);
		}
		assert_eq!(
			civ3_base::original_offset!(Animation, "player.sprite"),
			0x60
		);
		assert_eq!(Animation::LAYOUT.size, 0x188);
	}

	#[test]
	fn unit_type_art() {
		assert_eq!(
			civ3_base::original_offset!(UnitTypeArt, "palette_path"),
			0x28
		);
		assert_eq!(
			civ3_base::original_offset!(UnitTypeArt, "normal_speed"),
			0x12c
		);
		assert_eq!(civ3_base::original_offset!(UnitTypeArt, "flcs"), 0x138);
		assert_eq!(civ3_base::original_offset!(UnitTypeArt, "flcs2"), 0x148);
		assert_eq!(civ3_base::original_offset!(UnitTypeArt, "loaded"), 0x158);
		assert_eq!(civ3_base::original_offset!(UnitTypeArt, "loaded2"), 0x168);
		assert_eq!(civ3_base::original_offset!(UnitTypeArt, "sounds"), 0x178);
		assert_eq!(
			civ3_base::original_offset!(UnitTypeArt, "sound_paths"),
			0x188
		);
		assert_eq!(
			civ3_base::original_offset!(UnitTypeArt, "frame_lengths"),
			0x1d4
		);
		assert_eq!(
			civ3_base::original_offset!(UnitTypeArt, "frame_counts"),
			0x1e4
		);
		assert_eq!(civ3_base::original_offset!(UnitTypeArt, "users"), 0x20c);
		assert_eq!(
			civ3_base::original_offset!(UnitTypeArt, "show_attack_once"),
			0x21c
		);
		assert_eq!(UnitTypeArt::LAYOUT.size, 0x220);
	}

	#[test]
	fn holders_resolve_to_their_kind() {
		struct Unit;
		struct City;
		let unit = Handle::<Unit>::from_parts(3, 1);
		let object = AnimationObject::of(unit);
		assert_eq!(object.handle::<Unit>(), Some(unit));
		assert_eq!(object.handle::<City>(), None);
		assert_eq!(
			object.target(),
			Target::Object {
				key: ObjectKey::of(unit),
				offset: 0
			}
		);
	}
}
