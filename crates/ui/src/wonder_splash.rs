//! The wonder movie's window. Its constructor (0x005cf560) places the
//! sprites, buttons and rectangle. `WonderSplash::on_redraw` reads the
//! pictures and fade, and `WonderSplash::play` supplies the city,
//! building and text.

use civ3_base::{F32, Fields, FixedString};
use civ3_engine::flc::{Sprite, SpriteRef};
use civ3_engine::regions::{UiRect, WindowId};
use civ3_engine::state::EngineState;
use civ3_game::city::CityRef;

use crate::controls::FlatButton;
use crate::engine::form::GraphicWindow;
use crate::radio_list::RadioButton;
use crate::windows::{ClassId, Embedded, Held, WindowClass, Windows};

/// `WonderSplash` (vtables wonder_movie_vtable, 0x0066fe08, and its
/// surface's wonder_movie_part_vtable), 0x1b6c bytes: the global
/// `wonder_movie`.
#[derive(Fields, Clone, Debug)]
#[save(none)]
pub struct WonderSplash {
	#[hash(skip)]
	pub form: GraphicWindow,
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
	pub choices: Embedded<RadioButton>,
	/// 0x0db0
	#[hash(skip)]
	pub eye_button: Embedded<FlatButton>,
	/// 0x1484
	#[hash(skip)]
	pub close_button: Embedded<FlatButton>,
	/// 0x1b58
	#[hash(skip)]
	pub city: Option<CityRef>,
	/// 0x1b5c
	pub movie: UiRect,
}

impl WonderSplash {
	pub const SIZE: u32 = 0x1b6c;
}

impl WindowClass for WonderSplash {
	const CLASS: ClassId = ClassId::WonderSplash;
	fn zeroed(windows: &mut Windows, es: &mut EngineState) -> Self {
		Self {
			form: GraphicWindow::zeroed(windows, es),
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
			choices: windows.make::<RadioButton>(es),
			eye_button: windows.make::<FlatButton>(es),
			close_button: windows.make::<FlatButton>(es),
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
