//! A leader's animated head (vtable 0x0066a630), as the diplomacy screen
//! (its 0x1bf4) and the player setup screen show it: a civilization's two
//! animations of an era, one played forward and one backward, of which it
//! shows a frame by the leader's mood and sways around it.

use civ3_base::{Fields, Vtable};
use civ3_engine::flc::{FlicAnim, FlicSprite};
use civ3_engine::pcx::Buffer;
use civ3_engine::state::EngineState;

use crate::windows::Held;

/// The head, 0x474 bytes. Its animations are entries of the engine's FLCs,
/// made with their holder, as their players point at them.
#[derive(Fields, Clone, Debug)]
#[save(none)]
pub struct CivHead {
	pub vtable: Vtable,
	/// 0x004, which nothing draws to
	#[hash(skip)]
	pub surface: Buffer,
	/// 0x2bc, the animation towards its last frame
	#[hash(skip)]
	pub forward: Held<FlicAnim>,
	/// 0x340, which decodes its frames
	#[hash(skip)]
	pub forward_player: FlicSprite,
	/// 0x384, the same frames in the other order
	#[hash(skip)]
	pub backward: Held<FlicAnim>,
	/// 0x408
	#[hash(skip)]
	pub backward_player: FlicSprite,
	/// 0x44c, the milliseconds since the last step
	pub elapsed_ms: u32,
	// The frames the head sways between, around the mood's frame.
	/// 0x450
	pub low_frame: i32,
	/// 0x454
	pub high_frame: i32,
	/// 0x458, the mood to go back to after a reaction, or -1
	pub pending_happy_percent: i32,
	/// 0x45c, a reaction asked for, until the head next rests
	pub reacting: u8,
	#[hash(skip)]
	pub pad0: [u8; 3],
	/// 0x460, the rests left before it goes back to `pending_happy_percent`, or -1
	pub rests_remaining: i32,
	/// 0x464, the frame it moves to
	pub target_frame: i32,
	/// 0x468, the frame shown
	pub frame: i32,
	/// 0x46c, the forward animation's sprite is the one to draw
	pub forward_shown: u8,
	#[hash(skip)]
	pub pad1: [u8; 3],
	/// 0x470
	pub frame_count: i32,
}

impl CivHead {
	pub const SIZE: u32 = 0x474;
	pub const CLASS_VTABLE: Vtable = civ3_base::vtable!(CIV_HEAD_VTABLE);

	/// The head zero-filled, as its holder's storage is before its
	/// constructor: its animations made in the engine's FLCs.
	pub fn zeroed(es: &mut EngineState) -> Self {
		Self {
			vtable: Vtable::NONE,
			surface: Buffer::default(),
			forward: Held(es.flcs.insert(FlicAnim::default())),
			forward_player: FlicSprite::default(),
			backward: Held(es.flcs.insert(FlicAnim::default())),
			backward_player: FlicSprite::default(),
			elapsed_ms: 0,
			low_frame: 0,
			high_frame: 0,
			pending_happy_percent: 0,
			reacting: 0,
			pad0: [0; 3],
			rests_remaining: 0,
			target_frame: 0,
			frame: 0,
			forward_shown: 0,
			pad1: [0; 3],
			frame_count: 0,
		}
	}

	/// Its animations taken out of the engine's FLCs as its holder's
	/// storage goes.
	pub fn dropped(&self, es: &mut EngineState) {
		es.flcs.remove(self.forward.0);
		es.flcs.remove(self.backward.0);
	}
}
