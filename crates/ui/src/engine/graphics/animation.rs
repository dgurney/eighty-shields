//! The interface's part of the animations: an animation's palette in a
//! player's colours, which reads the players' colours and which only
//! drawing calls.

use civ3_engine::animation::Animation;
use civ3_engine::flc::{Civ3Palette, Civ3PaletteRef};
use civ3_engine::state::EngineState;
use civ3_game::state::GameState;

/// The interface's palettes of the engine's animation, as associated
/// functions of its type.
pub trait AnimationPalette {
	/// Animation::player_palette(player): the palette of the animation's
	/// art for its kind (its FLC's own) given the player's colour scheme's
	/// first 0x40 entries (made first where it has none), through a buffer
	/// of RGB entries of the frame. A scheme's palette always has its jgl
	/// palette, which the palette's constructor (0x005fbfa0) gives it, so
	/// the buffer is always filled before it is used.
	fn player_palette(
		gs: &GameState,
		es: &mut EngineState,
		animation: &Animation,
		player: i32,
	) -> Civ3PaletteRef;
}

impl AnimationPalette for Animation {
	fn player_palette(
		gs: &GameState,
		es: &mut EngineState,
		animation: &Animation,
		player: i32,
	) -> Civ3PaletteRef {
		let mut buffer = [0u8; 0x300];
		let scheme = civ3_game::state::player(gs, player as u32).colour;
		// A scheme past the 32, an edited save's, has no palette: its
		// colours stay black.
		if let Some(colours) = es
			.unit_art
			.palettes
			.get(scheme as u32 as usize)
			.copied()
			.flatten()
			&& let Some(jgl) = es.palettes[colours].jgl_palette
		{
			es.jgl_state.palettes[jgl].get_entries(&mut buffer, 0, 0x40);
		}
		let art = animation.art().expect("a drawn animation has its art");
		let flc = es.unit_type_arts[art].flcs.items()
			[animation.status.current_animation as u32 as usize]
			.expect("the art's FLC of the animation's kind");
		let palette = es.flcs[flc]
			.own_palette
			.expect("an FLC that is drawn has its own palette");
		if es.palettes[palette].jgl_palette.is_none() {
			Civ3Palette::init(es, palette);
		}
		let jgl = es.palettes[palette]
			.jgl_palette
			.expect("a palette made has its jgl palette");
		es.jgl_state.palettes[jgl].set_entries(&buffer, 0, 0x40);
		palette
	}
}
