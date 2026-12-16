//! The front end's world setup screen, which map_menu makes on
//! its stack. The title screen, the main menu and the new game's setup are
//! `screens::front_end`'s and `screens::main_menu`'s.

use civ3_base::{Fields, FixedString};
use civ3_engine::drawing::FontRef;
use civ3_engine::flc::Sprite;
use civ3_engine::pcx::Buffer;
use civ3_engine::regions::WindowId;
use civ3_engine::state::EngineState;

use crate::controls::FlatButton;
use crate::engine::form::GraphicWindow;
use crate::text_field::EditBox;
use crate::windows::{ClassId, Embedded, Held, WindowClass, Windows};

/// `civ3::WorldSetup` (vtable world_setup_vtable, 0x00670390; its
/// surface's world_setup_surface_vtable, 0x00670378), 0x3e34 bytes: its
/// art, its controls and its choices, by the screen's buttons. Its
/// constructor is its form's and its members' (its sprites, its seed's
/// field, its two buttons and its hit map), and its destructor theirs, the
/// last first.
#[derive(Fields, Clone, Debug)]
#[save(none)]
pub struct WorldSetup {
	#[hash(skip)]
	pub form: GraphicWindow,
	/// 0x0574, its fonts: the title's (24), the headings' (14) and the
	/// choices' (14)
	#[hash(skip)]
	pub title_font: Option<FontRef>,
	/// 0x0578
	#[hash(skip)]
	pub heading_font: Option<FontRef>,
	/// 0x057c
	#[hash(skip)]
	pub choice_font: Option<FontRef>,
	/// 0x0580
	#[hash(skip)]
	pub background: Held<Sprite>,
	/// 0x05ac, the large pictures of each choice and its buttons, plain,
	/// under the mouse and chosen, of the landmass and water's nine (by
	/// water across and landmass down) and of the climates', temperatures'
	/// and ages' three
	#[hash(skip)]
	pub landmass_pictures: [Held<Sprite>; 9],
	/// 0x0738
	#[hash(skip)]
	pub landmass_buttons: [Held<Sprite>; 27],
	/// 0x0bdc
	#[hash(skip)]
	pub climate_pictures: [Held<Sprite>; 3],
	/// 0x0c60
	#[hash(skip)]
	pub climate_buttons: [Held<Sprite>; 9],
	/// 0x0dec
	#[hash(skip)]
	pub temperature_pictures: [Held<Sprite>; 3],
	/// 0x0e70
	#[hash(skip)]
	pub temperature_buttons: [Held<Sprite>; 9],
	/// 0x0ffc
	#[hash(skip)]
	pub age_pictures: [Held<Sprite>; 3],
	/// 0x1080
	#[hash(skip)]
	pub age_buttons: [Held<Sprite>; 9],
	/// 0x120c, the seed's field
	#[hash(skip)]
	pub seed_field: Embedded<EditBox>,
	/// 0x2bb0, Continue (0)
	#[hash(skip)]
	pub ok_button: Embedded<FlatButton>,
	/// 0x3284, Back (-1)
	#[hash(skip)]
	pub back_button: Embedded<FlatButton>,
	/// 0x3958, its hit map, a surface whose pixels are the spots of its
	/// choices (255 off them)
	#[hash(skip)]
	pub hit_map: Held<Buffer>,
	/// 0x3c10, 5 random
	pub world_size: i32,
	#[hash(skip)]
	pub first_size: i32,
	/// 0x3c14, one above the setting's (0 none)
	pub barbarian_activity: i32,
	/// 0x3c18
	pub ocean_coverage: i32,
	/// 0x3c1c
	pub landmass: i32,
	/// 0x3c20
	pub aridity: i32,
	/// 0x3c24
	pub temperature: i32,
	/// 0x3c28
	pub age: i32,
	/// 0x3c2c, the hit map's spot under the mouse, -1 for none
	pub hovered: i32,
	/// 0x3c30, -1 cancelled
	pub result: i32,
	/// 0x3c34
	pub ok_tip: FixedString<0x100>,
	/// 0x3d34
	pub back_tip: FixedString<0x100>,
}

impl WorldSetup {
	pub const SIZE: u32 = 0x3e34;

	// The hit map's spots: the world sizes (5 random), the barbarians'
	// activities, the landmass and water's nine and random, then the
	// climates', the temperatures' and the ages' three, the climate's
	// random after its three, which makes all three random.
	pub const SPOT_BARBARIANS: i32 = 6;
	pub const SPOT_LANDMASS: i32 = 12;
	pub const SPOT_LANDMASS_RANDOM: i32 = 21;
	pub const SPOT_CLIMATE: i32 = 22;
	pub const SPOT_TEMPERATURE: i32 = 26;
	pub const SPOT_AGE: i32 = 30;
	pub const SPOT_END: i32 = 34;
	// Extended lists reuse the six size spots for visible records.
	pub const VISIBLE_SIZES: i32 = 6;
	pub const LIST_TOP: i32 = 126;
	pub const ROW_HEIGHT: i32 = 22;
	pub const SIZE_PANEL_LIFT: i32 = 18;
	pub const EXTENDED_TOP: i32 = Self::LIST_TOP - Self::SIZE_PANEL_LIFT;
	pub const SPOT_SIZE_RANDOM: i32 = Self::SPOT_END;
	pub const SPOT_SIZE_UP: i32 = 35;
	pub const SPOT_SIZE_DOWN: i32 = 36;
	/// The choice that is random.
	pub const RANDOM_CHOICE: i32 = 3;
	// A button's sprites in its array, by its state (WorldSetup::ButtonState).
	pub const PLAIN: u32 = 0;
	pub const UNDER_MOUSE: u32 = 1;
	pub const CHOSEN: u32 = 2;

	/// Its sprites held by value, in their order in it.
	pub fn sprites(&self) -> impl Iterator<Item = Held<Sprite>> + '_ {
		std::iter::once(self.background)
			.chain(self.landmass_pictures)
			.chain(self.landmass_buttons)
			.chain(self.climate_pictures)
			.chain(self.climate_buttons)
			.chain(self.temperature_pictures)
			.chain(self.temperature_buttons)
			.chain(self.age_pictures)
			.chain(self.age_buttons)
	}
}

impl WindowClass for WorldSetup {
	const CLASS: ClassId = ClassId::WorldSetup;
	fn zeroed(windows: &mut Windows, es: &mut EngineState) -> Self {
		let seed_field = windows.make::<EditBox>(es);
		let ok_button = windows.make::<FlatButton>(es);
		let back_button = windows.make::<FlatButton>(es);
		let mut sprite = || Held(es.sprites.insert(Sprite::default()));
		let background = sprite();
		let landmass_pictures = std::array::from_fn(|_| sprite());
		let landmass_buttons = std::array::from_fn(|_| sprite());
		let climate_pictures = std::array::from_fn(|_| sprite());
		let climate_buttons = std::array::from_fn(|_| sprite());
		let temperature_pictures = std::array::from_fn(|_| sprite());
		let temperature_buttons = std::array::from_fn(|_| sprite());
		let age_pictures = std::array::from_fn(|_| sprite());
		let age_buttons = std::array::from_fn(|_| sprite());
		Self {
			form: GraphicWindow::zeroed(windows, es),
			title_font: None,
			heading_font: None,
			choice_font: None,
			background,
			landmass_pictures,
			landmass_buttons,
			climate_pictures,
			climate_buttons,
			temperature_pictures,
			temperature_buttons,
			age_pictures,
			age_buttons,
			seed_field,
			ok_button,
			back_button,
			hit_map: Held(es.surfaces.insert(Buffer::default())),
			world_size: 0,
			first_size: 0,
			barbarian_activity: 0,
			ocean_coverage: 0,
			landmass: 0,
			aridity: 0,
			temperature: 0,
			age: 0,
			hovered: 0,
			result: 0,
			ok_tip: FixedString::new(),
			back_tip: FixedString::new(),
		}
	}
	fn embedded(&self, out: &mut Vec<WindowId>) {
		self.form.embedded(out);
		out.extend([self.seed_field.id, self.ok_button.id, self.back_button.id]);
	}
	fn dropped(&self, es: &mut EngineState) {
		self.form.dropped(es);
		for sprite in self.sprites() {
			es.sprites.remove(sprite.0);
		}
		es.surfaces.remove(self.hit_map.0);
	}
}
