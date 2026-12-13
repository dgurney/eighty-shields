//! The map animation of a unit or city (0x188 bytes, embedded in Unit at
//! 0x27c and City at 0x3bc), the arrays that it and unit art keep,
//! and a unit type's art.
//!
//! The animation's bases (AnimationStatus at +4, AnimationBase) and the
//! art's (AnimationInfoBase, AnimationInfo) are monomorphic: one struct
//! each, with the bases' own functions those of the marker types
//! `AnimationStatus`, `AnimationBase`, `AnimationInfoBase` and
//! `AnimationInfo`.

use civ3_base::hash::{ObjectKey, Reference, Target};
use civ3_base::{F32, Fields, FixedString, Handle, Vtable};

use crate::audio::SoundRef;
use crate::flc::{Civ3PaletteRef, FlicAnimRef, FlicSprite};

/// The animation engine's `CArray<T>`. Each specialization has its own
/// vtable with a single deleting destructor. Only the presence of the
/// backing array enters the value hash.
#[derive(Fields, Clone, Debug)]
pub struct ArtArray<T: 'static> {
	pub vtable: Vtable,
	/// 0x04, or null; the original stream records its presence
	#[hash(presence)]
	pub array: Option<Vec<T>>,
	/// 0x08
	pub capacity: u32,
	/// 0x0c
	pub count: u32,
}

impl<T> Default for ArtArray<T> {
	fn default() -> Self {
		Self {
			vtable: Vtable::NONE,
			array: None,
			capacity: 0,
			count: 0,
		}
	}
}

impl<T> ArtArray<T> {
	/// The elements as what the list holds.
	pub fn items(&self) -> &[T] {
		self.array.as_deref().unwrap_or(&[])
	}
}

/// `CGameObj::info_displays` holds pointers to `CBaseGraphObj`. The game
/// creates six null entries and never installs a display.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum InfoDisplay {}

pub type AnimationFlags = ArtArray<bool>;
pub type UnitArtFlcs = ArtArray<Option<FlicAnimRef>>;
pub type UnitArtSounds = ArtArray<Option<SoundRef>>;
pub type UnitArtLengths = ArtArray<F32>;
pub type UnitArtCounts = ArtArray<i32>;
pub type UnitArtNames = ArtArray<Option<Vec<u8>>>;
pub type UnitArtInfoDisplays = ArtArray<Option<InfoDisplay>>;
pub type UnitArtPalettes = ArtArray<Option<Civ3PaletteRef>>;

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

/// `Status`, embedded at offset 4 of `CGameObj`. Current and requested
/// coordinates are in pixels. The tile coordinates follow the unit on the map.
#[derive(Fields, Clone, Debug, Default)]
#[layout(size = 0x30)]
pub struct AnimationStatus {
	pub vtable: Vtable,
	pub required_direction: i32,
	pub required_animation: i32,
	pub tile_x: i32,
	pub tile_y: i32,
	pub current_x: i32,
	pub current_y: i32,
	pub current_direction: i32,
	pub current_animation: i32,
	pub requested_x: i32,
	pub requested_y: i32,
	/// 0x2c, initialized to 0.5 by Status::init and never read.
	pub reserved: F32,
}

/// `CGameObj` (0x0066547c), the common base of the animated objects.
pub struct AnimationBase;

/// `CDynamicGameObj` (0x00665444). Its first FLIC player at 0x58 is the
/// first field outside the base class.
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
	pub status: AnimationStatus,
	/// 0x034, -1 loads each FLC with its own palette
	pub art_load_flags: i32,
	/// 0x038, CGameObj clears both words and sets the flag. They never change.
	pub reserved_base_words: [u32; 2],
	pub unused_base_flag: u8,
	#[hash(skip)]
	pub pad40: [u8; 3],
	/// 0x044, the base object's `CArray<bool>`, empty throughout play
	pub flags: AnimationFlags,
	/// 0x058, which plays its kind's FLC; its sprite is the frame
	/// (0x004e45e0 draws it)
	#[hash(skip)]
	#[layout(offset = 0x58)]
	pub player: FlicSprite,
	/// 0x09c, another
	#[hash(skip)]
	pub player2: FlicSprite,
	/// 0x0e0, cleared only by CDynamicGameObj::link.
	#[hash(skip)]
	pub unused_link_word: u32,
	/// 0x0e4, the unit's art (C3X's Animation_Info, AnimationInfo), or null
	#[hash(presence)]
	pub info: Option<UnitTypeArtRef>,
	/// 0x0e8, -1 until CDynamicGameObj::startSound stores the result of play_sound.
	pub sound_result: i32,
	/// 0x0ec, the seconds the step has still to play
	#[hash(skip)]
	pub pending: F32,
	/// 0x0f0, the seconds of its frame played
	pub frame_time: F32,
	/// 0x0f4, elapsed seconds carried until the next whole pixel of horizontal motion.
	pub elapsed_x: F32,
	/// 0x0f8, the corresponding time for vertical motion.
	pub elapsed_y: F32,
	/// 0x0fc, the frame it shows: a tile effect's random start draws it
	pub frame: i32,
	/// 0x100, the seconds of a frame of its kind, at its speed
	#[hash(skip)]
	pub frame_length: F32,
	/// 0x104, 1.0 from the constructor
	pub speed: F32,
	/// 0x108, the animation used while moving unless an attack, death, or victory takes priority.
	pub movement_animation: i32,
	/// 0x110, it stays at its kind's last frame (a death's, a
	/// fortification's)
	#[layout(offset = 0x110)]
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
	/// 0x124, cleared by CDynamicGameObj::init and inctime, never set.
	pub unused_step_flag: u8,
	/// 0x125, its kind was set again to the one it played
	pub restarted: u8,
	/// 0x126, set when an animation starts so wait_draw_unit can stop waiting.
	pub started: u8,
	#[hash(skip)]
	pub pad126: u8,
	/// 0x128, CDynamicGameObj::setTeamNumber takes the owner's race.
	#[hash(skip)]
	pub team_number: i32,
	/// 0x12c, bit 0 includes the unit underneath in the next redraw
	pub redraw_underlying_unit: i32,
	/// 0x130, seconds until an idle unit can fidget again (CDynamicGameObj::isTimeForFidget).
	pub fidget_countdown: F32,
	/// 0x134, the unit that holds it: 0 from the constructor, set as a unit
	/// is made (0x00569a06) and as a load places it
	#[hash(reference)]
	pub object: Option<AnimationObject>,
	/// 0x138, a sound of each kind, or null
	#[hash(skip)]
	pub sounds: [Option<SoundRef>; 19],
	/// 0x184, animation playback can continue while the sprite is hidden
	pub visible: u8,
	/// 0x185, set while moving toward the target
	pub moving: u8,
	/// 0x186, suppresses the automatic switch to the queued animation on arrival
	pub defer_required_animation: u8,
	#[hash(skip)]
	pub pad4: [u8; 0x188 - 0x187],
}

/// An animation that something keeps a pointer to apart from its holder:
/// a strike's effect, a local of the rules' frame that the animator lists
/// among its battle effects, made in the engine state's arena for the
/// frame's life.
pub type AnimationRef = Handle<Animation>;

impl Animation {
	// Indices into the unit INI's animation names.
	pub const BLANK: i32 = 0;
	/// DEFAULT in the INI, including the return to idle after combat.
	pub const IDLE: i32 = 1;
	pub const RUN: i32 = 2;
	pub const ATTACK: i32 = 3;
	pub const DEATH: i32 = 6;
	pub const FORTIFY: i32 = 7;
	pub const FIDGET: i32 = 8;
	/// VICTORY in the unit INI, also played on taking a barbarian camp.
	pub const VICTORY: i32 = 9;
	/// BUILD in the unit INI, played when a settler founds a city.
	pub const BUILD: i32 = 12;
	pub const ROAD: i32 = 13;
	pub const MINE: i32 = 14;
	pub const IRRIGATE: i32 = 15;
	pub const JUNGLE: i32 = 16;
	pub const FOREST: i32 = 17;

	/// Its art: the unit type's.
	pub fn art(&self) -> Option<UnitTypeArtRef> {
		self.info
	}

	pub fn set_pending_bits(&mut self, bits: u32) {
		self.pending = F32::from_stored(bits);
	}
}

/// The animations' info (0x006654e8, C3X's Animation_Info's first part):
/// `CBaseGraphObj`, the common base of the graphics objects.
pub struct AnimationInfoBase;
/// `CGraphObj`, the base for art loaded from a file.
pub struct AnimationInfo;

/// A unit type's art (`CDynamicGraphObj`, 0x006654ac), which
/// its INI's reader (its slot 8) fills: by animation kind, an FLC each
/// (or null), a second one each, and the sounds, their paths, the seconds
/// of a frame and the frames; the FLCs loaded, which it owns, and the
/// speeds and flags of the INI. Its fields from AnimationInfoBase first.
#[derive(Fields, Clone, Debug, Default)]
#[save(none)]
pub struct UnitTypeArt {
	pub vtable: Vtable,
	/// 0x04, the INI's path, or null; the destructor frees it
	#[hash(skip)]
	pub path: Option<Vec<u8>>,
	/// 0x08, the palette of the art's last FLC loaded (its own_palette)
	#[hash(skip)]
	pub palette: Option<Civ3PaletteRef>,
	/// 0x0c, set to -1 only by CGraphObj::CGraphObj.
	pub unused_graph_word: i32,
	/// 0x10, a unit type's art's: the largest of its FLCs' frames
	/// (UnitTypeArt::measure)
	pub width: i32,
	/// 0x14
	pub height: i32,
	/// 0x18, the largest of their frames trimmed
	pub trimmed_width: i32,
	/// 0x1c
	pub trimmed_height: i32,
	/// 0x20, AnimationInfo's centre. UnitTypeArt overrides slots 0x10 and
	/// 0x14 with the centre of the current animation's FLC.
	pub base_centre_x: u32,
	/// 0x24
	pub base_centre_y: u32,
	/// 0x028, the INI's PALETTE, a file of the art's folder
	pub palette_path: FixedString<0x104>,
	/// 0x12c, the INI's Normal Speed (100 if it has none)
	pub normal_speed: i32,
	/// 0x130, Fast Speed (150), which a move's pace is divided by
	pub fast_speed: i32,
	/// 0x134, VERSION (0); 0 where the art owns its second FLCs too
	pub version: i32,
	/// 0x138, a FlicAnim for each kind, or null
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
	/// 0x1f4, CDynamicGraphObj::init clears all six words. No animation uses them.
	pub unused_animation_words: [u32; 6],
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

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn original_animation_layouts() {
		use civ3_base::{layout::OriginalLayout, original_offset};

		assert_eq!(AnimationStatus::LAYOUT.size, 0x30);
		assert_eq!(
			original_offset!(Animation, "status.required_animation"),
			0xc
		);
		assert_eq!(original_offset!(Animation, "status.reserved"), 0x30);
		assert_eq!(original_offset!(Animation, "flags"), 0x44);
		assert_eq!(original_offset!(Animation, "player"), 0x58);
		assert_eq!(original_offset!(Animation, "info"), 0xe4);
		assert_eq!(original_offset!(Animation, "holds_last_frame"), 0x110);
		assert_eq!(original_offset!(Animation, "team_number"), 0x128);
		assert_eq!(Animation::LAYOUT.size, 0x188);
		assert_eq!(original_offset!(UnitTypeArt, "frame_counts"), 0x1e4);
		assert_eq!(original_offset!(UnitTypeArt, "users"), 0x20c);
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
