//! The animator, the main screen's at its 0x2e1b8, which plays the map's
//! units, effects and messages, and its vectors of pointers.

use civ3_base::Fields;
use civ3_base::layout::{Layout, OriginalLayout, Shape};
use civ3_engine::animation::{Animation, AnimationRef};
use civ3_engine::state::EngineState;
use civ3_game::engine::graphics::unit_art::AnimationAt;
use civ3_game::unit::UnitRef;

/// An MSVC 6 vector of pointers, 0x10 bytes (its allocator's byte, then
/// its first, last and end): its items in order. The room past them is not
/// kept, as nothing reads it; nor is its allocator, an empty class's byte
/// that nothing reads, which the original copies from a byte of its frame
/// that nothing set there (a known difference).
#[derive(Clone, Debug)]
pub struct PointerVector<T> {
	pub items: Vec<T>,
}

impl<T> Default for PointerVector<T> {
	fn default() -> Self {
		Self { items: Vec::new() }
	}
}

impl<T> OriginalLayout for PointerVector<T> {
	const LAYOUT: Layout = Layout {
		name: "PointerVector",
		size: 0x10,
		align: 4,
		shape: Shape::Bytes,
	};
}

impl<T: Copy> PointerVector<T> {
	/// Its count: 0 for one without storage.
	pub fn size(&self) -> u32 {
		self.items.len() as u32
	}

	/// The item put at its end, its storage doubled where it is full.
	pub fn append(&mut self, item: T) {
		self.items.push(item);
	}
}

/// A map message, by its slot among the main screen's
/// (`MainScreen::map_messages`), where every map message lives.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct MapMessageAt(pub u32);
civ3_base::pointer_layout!(MapMessageAt);

/// `civ3::Animator`, 0x1af0 bytes.
#[derive(Fields, Clone, Debug)]
#[save(none)]
pub struct Animator {
	/// 0x0000, QueryPerformanceCounter's frequency
	pub frequency: i64,
	/// 0x0008, the animated units (their count in timer_count)
	#[hash(skip)]
	pub timers: [Option<UnitRef>; 0x400],
	/// 0x1008
	pub timer_count: i32,
	/// 0x100c, the moving units (their count in moving_count;
	/// Animator::add_moving appends)
	#[hash(skip)]
	pub moving: [Option<UnitRef>; 0x200],
	/// 0x180c
	pub moving_count: i32,
	/// 0x1810, the map messages shown (their count in message_count)
	#[hash(skip)]
	pub messages: [Option<MapMessageAt>; 0x32],
	/// 0x18d8
	pub message_count: i32,
	/// 0x18dc, the animations it plays: units', cities', tiles' effects'
	/// and a strike's
	#[hash(skip)]
	pub animations: PointerVector<AnimationAt>,
	/// 0x18ec, a strike's effects
	#[hash(skip)]
	pub battle_effects: PointerVector<AnimationRef>,
	/// 0x18fc, a strike's units
	#[hash(skip)]
	pub battle_units: PointerVector<UnitRef>,
	/// 0x190c
	pub map_redraw: u8,
	/// 0x190d
	pub sight_redraw: u8,
	/// 0x190e
	pub keep_cursor: u8,
	/// 0x190f
	pub present_all: u8,
	/// 0x1910
	pub unknown_1910: u8,
	/// 0x1914, bit 1 set while a battle is displayed
	pub battle_shown: i32,
	/// 0x1918
	pub animating: u8,
	/// 0x1919
	pub shaking: u8,
	/// 0x191c, the middle tile's views' origins (with the wrapped copies)
	pub views: [i32; 8],
	/// 0x193c, the animated tile marker (the go-to's target, the cursor).
	/// Constructed where the original constructs it (Animator::construct),
	/// not with its owner: its class's constructor draws from the game's
	/// random numbers.
	#[hash(skip)]
	pub marker: Animation,
	/// 0x1ac4
	pub dirty: [i32; 4],
	/// 0x1ad4
	pub scroll_x: i32,
	/// 0x1ad8
	pub scroll_y: i32,
	/// 0x1ae0, the counter at the previous frame
	pub last: i64,
	/// 0x1ae8
	pub now: i64,
}

impl Default for Animator {
	fn default() -> Self {
		Self {
			frequency: 0,
			timers: [None; 0x400],
			timer_count: 0,
			moving: [None; 0x200],
			moving_count: 0,
			messages: [None; 0x32],
			message_count: 0,
			animations: PointerVector::default(),
			battle_effects: PointerVector::default(),
			battle_units: PointerVector::default(),
			map_redraw: 0,
			sight_redraw: 0,
			keep_cursor: 0,
			present_all: 0,
			unknown_1910: 0,
			battle_shown: 0,
			animating: 0,
			shaking: 0,
			views: [0; 8],
			marker: Animation::default(),
			dirty: [0; 4],
			scroll_x: 0,
			scroll_y: 0,
			last: 0,
			now: 0,
		}
	}
}

impl Animator {
	/// (0x004ee7c0) Its vectors empty and its marker's animation made, by
	/// their constructors; then its counts and flags cleared.
	pub fn construct(&mut self, es: &mut EngineState) {
		self.animations = PointerVector::default();
		self.battle_effects = PointerVector::default();
		self.battle_units = PointerVector::default();
		self.marker = Animation::new(es);
		self.moving_count = 0;
		self.timer_count = 0;
		self.message_count = 0;
		self.battle_shown = 0;
		self.map_redraw = 0;
		self.sight_redraw = 0;
		self.keep_cursor = 0;
		self.present_all = 0;
		self.unknown_1910 = 0;
		self.animating = 0;
		self.shaking = 0;
		self.dirty = [0; 4];
	}
}

#[cfg(test)]
mod tests {
	use super::*;
	use civ3_base::original_offset;

	#[test]
	fn layouts() {
		for (path, at) in [
			("frequency", 0x0000),
			("timers", 0x0008),
			("timer_count", 0x1008),
			("moving", 0x100c),
			("moving_count", 0x180c),
			("messages", 0x1810),
			("message_count", 0x18d8),
			("animations", 0x18dc),
			("battle_effects", 0x18ec),
			("battle_units", 0x18fc),
			("map_redraw", 0x190c),
			("sight_redraw", 0x190d),
			("keep_cursor", 0x190e),
			("present_all", 0x190f),
			("unknown_1910", 0x1910),
			("battle_shown", 0x1914),
			("animating", 0x1918),
			("shaking", 0x1919),
			("views", 0x191c),
			("marker", 0x193c),
			("dirty", 0x1ac4),
			("scroll_x", 0x1ad4),
			("scroll_y", 0x1ad8),
			("last", 0x1ae0),
			("now", 0x1ae8),
		] {
			assert_eq!(
				civ3_base::layout::offset_of(&Animator::LAYOUT, path),
				at,
				"{path}"
			);
		}
		assert_eq!(original_offset!(Animator, "battle_units"), 0x18fc);
		assert_eq!(Animator::LAYOUT.size, 0x1af0);
	}
}
