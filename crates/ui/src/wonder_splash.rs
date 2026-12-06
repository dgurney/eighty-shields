//! The wonder movie's window. Its constructor (0x005cf560) places the
//! sprites, buttons and rectangle. `WonderSplash::paint` reads the
//! pictures and fade, and `WonderSplash::play` supplies the city,
//! building and text.

use civ3_base::{F32, Fields, FixedString};
use civ3_engine::flc::{Sprite, SpriteRef};
use civ3_engine::regions::{UiRect, WindowId};
use civ3_engine::state::EngineState;
use civ3_game::city::CityRef;

use crate::controls::Button;
use crate::engine::form::Form;
use crate::radio_list::RadioList;
use crate::windows::{ClassId, Embedded, Held, WindowClass, Windows};

/// `civ3::WonderSplash` (vtables wonder_movie_vtable, 0x0066fe08, and its
/// surface's wonder_movie_part_vtable), 0x1b6c bytes: the global
/// `wonder_movie`.
#[derive(Fields, Clone, Debug)]
#[save(none)]
pub struct WonderSplash {
	#[hash(skip)]
	pub form: Form,
	/// 0x0574, the background picture, a sprite of the heap (an entry of
	/// the engine's sprites), or null
	#[hash(skip)]
	pub background: Option<SpriteRef>,
	/// 0x0578, the wonder's picture, likewise
	#[hash(skip)]
	pub picture: Option<SpriteRef>,
	/// 0x057c, the eye button's three pictures
	#[hash(skip)]
	pub eye: [Held<Sprite>; 3],
	/// 0x0600
	pub text: FixedString<0x100>,
	/// 0x0700
	pub building: i32,
	/// 0x0704
	pub fade_started: u32,
	/// 0x0708
	pub faded: u8,
	pub pad_709: [u8; 3],
	/// 0x070c
	pub fade: F32,
	/// 0x0710
	pub city_cursor_set: u8,
	pub pad_711: [u8; 3],
	/// 0x0714
	#[hash(skip)]
	pub choices: Embedded<RadioList>,
	/// 0x0db0
	#[hash(skip)]
	pub eye_button: Embedded<Button>,
	/// 0x1484
	#[hash(skip)]
	pub close_button: Embedded<Button>,
	/// 0x1b58
	#[hash(skip)]
	pub city: Option<CityRef>,
	/// 0x1b5c
	pub movie: UiRect,
}

impl WonderSplash {
	pub const size: u32 = 0x1b6c;
}

impl WindowClass for WonderSplash {
	const CLASS: ClassId = ClassId::WonderSplash;
	fn zeroed(windows: &mut Windows, es: &mut EngineState) -> Self {
		Self {
			form: Form::zeroed(windows, es),
			background: None,
			picture: None,
			eye: std::array::from_fn(|_| Held(es.sprites.insert(Sprite::default()))),
			text: FixedString::new(),
			building: 0,
			fade_started: 0,
			faded: 0,
			pad_709: [0; 3],
			fade: F32::new(0.0),
			city_cursor_set: 0,
			pad_711: [0; 3],
			choices: windows.make::<RadioList>(es),
			eye_button: windows.make::<Button>(es),
			close_button: windows.make::<Button>(es),
			city: None,
			movie: UiRect::default(),
		}
	}
	fn embedded(&self, out: &mut Vec<WindowId>) {
		self.form.embedded(out);
		out.extend([self.choices.id, self.eye_button.id, self.close_button.id]);
	}
	fn dropped(&self, es: &mut EngineState) {
		self.form.dropped(es);
		for sprite in self.eye {
			es.sprites.remove(sprite.0);
		}
		for sprite in [self.background, self.picture].into_iter().flatten() {
			es.sprites.remove(sprite);
		}
	}
}

#[cfg(test)]
mod tests {
	use super::*;
	use civ3_base::layout::OriginalLayout;

	#[test]
	fn layouts() {
		assert_eq!(WonderSplash::LAYOUT.size, WonderSplash::size);
		for (path, at) in [
			("background", 0x0574),
			("picture", 0x0578),
			("eye", 0x057c),
			("text", 0x0600),
			("building", 0x0700),
			("fade_started", 0x0704),
			("faded", 0x0708),
			("fade", 0x070c),
			("city_cursor_set", 0x0710),
			("choices", 0x0714),
			("eye_button", 0x0db0),
			("close_button", 0x1484),
			("city", 0x1b58),
			("movie", 0x1b5c),
		] {
			assert_eq!(
				civ3_base::layout::offset_of(&WonderSplash::LAYOUT, path),
				at,
				"{path}"
			);
		}
	}
}
