//! The city screen (C3X's City_Form), the form, the global object
//! `city_form`, that shows a city, its tiles, citizens, production and
//! improvements; its lists' and its production button's classes; the
//! luxuries it draws; and the network's messages it sends.

use civ3_base::{Fields, FixedString};
use civ3_engine::animation::Animation;
use civ3_engine::flc::{Sprite, SpriteRef};
use civ3_engine::pcx::Surface;
use civ3_engine::regions::WindowId;
use civ3_engine::state::EngineState;
use civ3_game::city::CityRef;
use civ3_game::map::TileRef;
use civ3_game::net::message::{MessageHead, MessageKind};

use crate::controls::Button;
use crate::engine::form::Form;
use crate::list_box::TaggedListBox;
use crate::scroll_bar::ScrollBar;
use crate::windows::{ClassId, Embedded, Held, WindowClass, Windows};

/// `civ3::CityProductionButton` (vtables city_production_button_vtable,
/// 0x00665f20, and its surface's city_production_button_part_vtable,
/// 0x00665f08): the city screen's production button, which draws the
/// production's picture.
#[derive(Fields, Clone, Debug, Default)]
#[save(none)]
pub struct CityProductionButton {
	#[hash(skip)]
	pub button: Button,
}

/// `civ3::CityList` (vtables city_list_vtable, 0x00665ef8, its form's
/// city_list_form_vtable, 0x00665d88, its surface's
/// city_list_surface_vtable, 0x00665d70, its list part's
/// city_list_part_vtable, 0x00665d64): the city screen's tagged list box,
/// its production queue's list.
#[derive(Fields, Clone, Debug, Default)]
#[save(none)]
pub struct CityList {
	#[hash(skip)]
	pub tagged_list_box: TaggedListBox,
}

/// `civ3::ProductionList` (vtables production_list_vtable, 0x00665d60,
/// production_list_form_vtable, 0x00665bf0, production_list_surface_vtable,
/// 0x00665bd8, production_list_part_vtable, 0x00665bcc): the list of what
/// the city can build.
#[derive(Fields, Clone, Debug, Default)]
#[save(none)]
pub struct ProductionList {
	#[hash(skip)]
	pub city_list: CityList,
}

/// `civ3::ImprovementsList` (vtables improvements_list_vtable,
/// 0x00665bb0, improvements_list_form_vtable, 0x00665a40,
/// improvements_list_surface_vtable, 0x00665a2c,
/// improvements_list_part_vtable, 0x00665a20): the list of the city's
/// improvements.
#[derive(Fields, Clone, Debug, Default)]
#[save(none)]
pub struct ImprovementsList {
	#[hash(skip)]
	pub city_list: CityList,
}

/// `civ3::CityForm` (constructor 0x00416170; vtables city_form_vtable,
/// 0x006658b0, and its surface's city_form_surface_vtable, 0x00665898),
/// 0x9a08 bytes: a form, its controls and their art, its three lists and
/// the production queue's window. Its sprites that something draws or
/// points to are entries of the engine's sprites (`Held`); those that only
/// its constructor and destructor touch are values.
#[derive(Fields, Clone, Debug)]
#[save(none)]
pub struct CityForm {
	/// The form, whose window's map of regions (Window::regions) is the
	/// screen's map of the mouse's regions.
	#[hash(skip)]
	pub form: Form,
	/// 0x0574, the paths of the pictures of `City Screen` and of
	/// Text\labels.txt (the 18th) as it read them last, whose art it reads
	/// anew where the scenario resolves another (C3X's
	/// City_Screen_FileNames): the second the background's.
	pub paths: [FixedString<0x104>; 20],
	/// 0x19c4, set at the end of its start-up and cleared by its
	/// constructor; no code of the exe reads it.
	pub unknown_19c4: u8,
	/// 0x19c5, the production list's being shown
	pub list_shown: u8,
	pub pad0: [u8; 0x19cc - 0x19c6],
	/// 0x19cc, the production queue's being shown
	pub queue_shown: u8,
	/// 0x19cd, set while it shows a city
	pub is_open: u8,
	/// 0x19ce, Shift held as an order of the production list was chosen
	/// (city_form_production_choose, 0x0041bee0): the order goes into the
	/// queue at its chosen row instead of being the city's.
	pub adding_to_queue: u8,
	/// 0x19cf, the map's yields drawn over (a citizen's tile highlighted, or
	/// the mouse over a tile of the city's area): drawn anew as the mouse
	/// leaves; cleared as it opens.
	pub yields_dirty: u8,
	/// 0x19d0, cleared as it opens and as a unit's tip is hidden; no code of
	/// the exe sets it to anything else or reads it.
	pub unknown_19d0: i32,
	/// 0x19d4, the era of the shown city's owner (the screen player's
	/// without a city) and its civilization's culture group, as the
	/// improvements' art's load (0x00425300) finds them, and those whose
	/// art it loaded last: -1 from its start-up.
	pub era: i32,
	/// 0x19d8
	pub art_era: i32,
	/// 0x19dc
	pub culture_group: i32,
	/// 0x19e0
	pub art_culture_group: i32,
	/// 0x19e4, the opener's second argument [guess: what opened it]
	pub opener: i32,
	/// 0x19e8, the tile of the city's area the mouse is over
	/// (CityForm::hover_at, 0x004205b0), whose worker's head it highlights;
	/// cleared as it opens.
	#[hash(skip)]
	pub hover_tile: Option<TileRef>,
	/// 0x19ec, the city it shows
	#[hash(skip)]
	pub city: Option<CityRef>,
	/// 0x19f0, its buttons, whose ids (Control::id) the button handler
	/// tells apart (CityForm's button ids): the production's of a class of
	/// its own, which draws the production's picture.
	#[hash(skip)]
	pub production_button: Embedded<CityProductionButton>,
	/// 0x20c4
	#[hash(skip)]
	pub city_view_button: Embedded<Button>,
	/// 0x2798
	#[hash(skip)]
	pub close_button: Embedded<Button>,
	/// 0x2e6c
	#[hash(skip)]
	pub next_button: Embedded<Button>,
	/// 0x3540
	#[hash(skip)]
	pub previous_button: Embedded<Button>,
	/// 0x3c14
	#[hash(skip)]
	pub hurry_button: Embedded<Button>,
	/// 0x42e8
	#[hash(skip)]
	pub draft_button: Embedded<Button>,
	/// 0x49bc
	#[hash(skip)]
	pub governor_button: Embedded<Button>,
	/// 0x5090, the strategic resources', past 8 of them
	#[hash(skip)]
	pub resources_button: Embedded<Button>,
	/// 0x5764, cut from City Screen\background.pcx; its size places the
	/// screen's parts around the screen's middle.
	#[hash(skip)]
	pub background: Held<Sprite>,
	/// 0x5790, the buttons' pictures (normal, under the mouse, pressed)
	#[hash(skip)]
	pub hurry_pictures: [Held<Sprite>; 3],
	/// 0x5814
	#[hash(skip)]
	pub governor_pictures: [Held<Sprite>; 3],
	/// 0x5898
	#[hash(skip)]
	pub draft_pictures: [Held<Sprite>; 3],
	/// 0x591c
	#[hash(skip)]
	pub production_pictures: [Held<Sprite>; 3],
	/// 0x59a0, PopHead
	#[hash(skip)]
	pub citizens_head: Held<Sprite>,
	/// 0x59cc, a surface that only its constructor and destructor touch
	#[hash(skip)]
	pub surface_59cc: Surface,
	/// 0x5c84, the icons, 25 in a row of City Screen\icons.pcx (CityForm's
	/// icons)
	#[hash(skip)]
	pub icons: [Held<Sprite>; 25],
	/// 0x60d0, of icons42
	#[hash(skip)]
	pub large_icons: [Held<Sprite>; 4],
	/// 0x6180, which only its constructor and destructor touch
	#[hash(skip)]
	pub sprite_6180: Sprite,
	/// 0x61ac
	#[hash(skip)]
	pub resources_pictures: [Held<Sprite>; 3],
	/// 0x6230, the pictures of the previous, the next, the City View's and
	/// the close buttons, three each
	#[hash(skip)]
	pub previous_pictures: [Held<Sprite>; 3],
	/// 0x62b4
	#[hash(skip)]
	pub next_pictures: [Held<Sprite>; 3],
	/// 0x6338
	#[hash(skip)]
	pub city_view_pictures: [Held<Sprite>; 3],
	/// 0x63bc
	#[hash(skip)]
	pub close_pictures: [Held<Sprite>; 3],
	/// 0x6440, the bars: the bottom bar and its alpha, the top bar and its
	/// alpha, the queue's box (City Screen\queue_box), drawn into the
	/// production queue's window, and the queue's bar
	#[hash(skip)]
	pub bottom_bar: Held<Sprite>,
	/// 0x646c
	#[hash(skip)]
	pub bottom_alpha: Held<Sprite>,
	/// 0x6498
	#[hash(skip)]
	pub top_bar: Held<Sprite>,
	/// 0x64c4
	#[hash(skip)]
	pub top_alpha: Held<Sprite>,
	/// 0x64f0
	#[hash(skip)]
	pub queue_box: Held<Sprite>,
	/// 0x651c
	#[hash(skip)]
	pub queue_bar: Held<Sprite>,
	/// 0x6548, arrays of sprites of the heap (new[]), which the art's loads
	/// delete and make anew: the improvements' icons, a building each
	/// (CityForm::load_improvement_art, of its owner's era and culture),
	/// small and large, and the luxuries' icons (CityForm::load_art), cells
	/// of 22 pixels. Each sprite is an entry of the engine's sprites.
	#[hash(skip)]
	pub improvement_icons_small: Option<Vec<SpriteRef>>,
	/// 0x654c
	#[hash(skip)]
	pub improvement_icons_large: Option<Vec<SpriteRef>>,
	/// 0x6550
	#[hash(skip)]
	pub luxury_icons: Option<Vec<SpriteRef>>,
	pub pad1: [u8; 0x6664 - 0x6554],
	/// 0x6664, sprites that only its constructor and destructor touch
	#[hash(skip)]
	pub sprite_6664: Sprite,
	/// 0x6690
	#[hash(skip)]
	pub sprite_6690: Sprite,
	/// 0x66bc, the boxes (left, top, right, bottom) of its parts, which its
	/// start-up places around the screen's middle, and of its buttons,
	/// which its art's load places
	pub citizens_box: [i32; 4],
	/// 0x66cc, the shields' (their heading, their icons, and the regions of
	/// the waste and the net shields, its halves)
	pub shields_box: [i32; 4],
	/// 0x66dc, of no height, which only its start-up writes
	pub unknown_66dc: [i32; 4],
	/// 0x66ec
	pub surplus_box: [i32; 4],
	/// 0x66fc
	pub eaten_box: [i32; 4],
	/// 0x670c, the commerce's (its heading), then the rows of the tax, the
	/// science and the luxuries, the corruption's, and the stocks of food
	/// and shields: the mouse's regions 4 to 9
	pub commerce_box: [i32; 4],
	/// 0x671c
	pub tax_box: [i32; 4],
	/// 0x672c
	pub science_box: [i32; 4],
	/// 0x673c
	pub luxury_box: [i32; 4],
	/// 0x674c
	pub corruption_box: [i32; 4],
	/// 0x675c
	pub food_box: [i32; 4],
	/// 0x676c
	pub shields_stock_box: [i32; 4],
	/// 0x677c, the buttons', which the art's load makes them at
	pub production_box: [i32; 4],
	/// 0x678c
	pub city_view_box: [i32; 4],
	/// 0x679c, which no code of the exe reads or writes
	pub unknown_679c: [i32; 4],
	/// 0x67ac
	pub close_box: [i32; 4],
	/// 0x67bc
	pub previous_box: [i32; 4],
	/// 0x67cc
	pub next_box: [i32; 4],
	/// 0x67dc
	pub draft_box: [i32; 4],
	/// 0x67ec
	pub governor_box: [i32; 4],
	/// 0x67fc
	pub resources_box: [i32; 4],
	/// 0x680c
	pub hurry_box: [i32; 4],
	/// 0x681c, the improvements' (their heading), two only its start-up
	/// writes, the culture's, the units' in the city, the pollution's,
	/// three more only its start-up writes, the production queue's
	/// window's (which its start-up makes it at) and the map's
	pub improvements_box: [i32; 4],
	/// 0x682c
	pub unknown_682c: [i32; 4],
	/// 0x683c
	pub culture_box: [i32; 4],
	/// 0x684c
	pub units_box: [i32; 4],
	/// 0x685c
	pub pollution_box: [i32; 4],
	/// 0x686c
	pub unknown_686c: [i32; 4],
	/// 0x687c
	pub unknown_687c: [i32; 4],
	/// 0x688c
	pub unknown_688c: [i32; 4],
	/// 0x689c
	pub queue_window_box: [i32; 4],
	/// 0x68ac
	pub map_box: [i32; 4],
	/// 0x68bc, of the units in the city
	#[hash(skip)]
	pub units_scroll_bar: Embedded<ScrollBar>,
	/// 0x7c7c, its lists (each a tagged list box of a class of its own): the
	/// production list of what the city can build, the production queue
	/// and the improvements' list
	#[hash(skip)]
	pub production_list: Embedded<ProductionList>,
	/// 0x8364
	#[hash(skip)]
	pub queue_list: Embedded<CityList>,
	/// 0x8a4c
	#[hash(skip)]
	pub improvements_list: Embedded<ImprovementsList>,
	/// 0x9134, the production queue's
	#[hash(skip)]
	pub queue_window: Embedded<Form>,
	pub pad2: [u8; 0x96ac - 0x96a8],
	/// 0x96ac, the units in the city: the first of their rows shown
	/// (cleared as it opens, scrolled by the wheel and the scroll bar), and
	/// the rows past those shown, which the draw sets
	pub first_unit_row: i32,
	/// 0x96b0
	pub units_rows: i32,
	/// 0x96b4, the mouse's: a unit's tip shown, the citizens to be drawn
	/// anew, the citizen it was over (-1 for none), the unit's row it was
	/// over (-1 for none), the region of the screen it is over (-1 for none)
	/// and the cursor set (the preferences' 0x80000's)
	pub tip_shown: u8,
	/// 0x96b5
	pub citizens_due: u8,
	pub pad3: [u8; 0x96b8 - 0x96b6],
	/// 0x96b8
	pub hover_citizen: i32,
	/// 0x96bc
	pub hover_unit_row: i32,
	/// 0x96c0
	pub hover_region: i32,
	/// 0x96c4
	pub cursor_set: u8,
	pub pad4: [u8; 0x96c8 - 0x96c5],
	/// 0x96c8, of the unit it builds, an entry of the engine's animations
	/// (the units' art loads into it by its place): constructed where the
	/// original constructs it, since its class's constructor draws from the
	/// game's random numbers.
	#[hash(skip)]
	pub unit_animation: Held<Animation>,
	/// 0x9850, Text\labels.txt's lines (blocks of the heap): the screen's
	/// labels (CityForm's labels), the city's name's, the culture's, the
	/// queue's and the garrison's sections, and a copy of a line
	#[hash(skip)]
	pub section_labels: [Option<Vec<u8>>; 19],
	/// 0x989c
	#[hash(skip)]
	pub city_name_texts: [Option<Vec<u8>>; 3],
	/// 0x98a8
	#[hash(skip)]
	pub culture_texts: [Option<Vec<u8>>; 2],
	/// 0x98b0, its title, its title with Shift, and its empty row
	#[hash(skip)]
	pub queue_texts: [Option<Vec<u8>>; 3],
	/// 0x98bc, the units' heading, then their menu's commands
	#[hash(skip)]
	pub garrison_texts: [Option<Vec<u8>>; 5],
	/// 0x98d0
	#[hash(skip)]
	pub line_copy: Option<Vec<u8>>,
	pub pad5: [u8; 0x99d8 - 0x98d4],
	/// 0x99d8, -1 as the mouse's cursor is put back; no code of the exe
	/// reads it
	pub unknown_99d8: i32,
	/// 0x99dc, City Screen\queuebase.pcx
	#[hash(skip)]
	pub queue_base: Held<Sprite>,
}

impl CityForm {
	pub const size: u32 = 0x9a08;

	// CityForm::Path: the pictures that `paths` keeps the paths of, by
	// their index there (CityForm::load_art): City Screen's icons42,
	// background, draft, bottom bar and its alpha, top bar and its alpha,
	// govern, hurry, icons, luxuries, PopHead, buttons, prod, queue bar,
	// queuebase and queue box, Text\labels.txt, and xandview twice: for the
	// City View's and the close buttons, and for the strategic resources'
	// button.
	pub const icons42_path: usize = 0;
	pub const background_path: usize = 1;
	pub const draft_path: usize = 2;
	pub const bottom_bar_path: usize = 3;
	pub const bottom_alpha_path: usize = 4;
	pub const top_bar_path: usize = 5;
	pub const top_alpha_path: usize = 6;
	pub const govern_path: usize = 7;
	pub const hurry_path: usize = 8;
	pub const icons_path: usize = 9;
	pub const luxuries_path: usize = 10;
	pub const pophead_path: usize = 11;
	pub const buttons_path: usize = 12;
	pub const prod_path: usize = 13;
	pub const queue_bar_path: usize = 14;
	pub const queuebase_path: usize = 15;
	pub const queue_box_path: usize = 16;
	pub const labels_path: usize = 17;
	pub const xandview_path: usize = 18;
	pub const resources_path: usize = 19;

	// CityForm::Icon: its icons (`icons`), by what the screen draws them
	// for: the sign of the science's row, the commerce, the corruption, the
	// shields, the food of the surplus and the food eaten, the stocks'
	// empty shields and food and the food a starving city loses, the
	// pollution, and the signs of the luxuries' and the tax's rows.
	pub const science_icon: usize = 1;
	pub const commerce_icon: usize = 2;
	pub const corruption_icon: usize = 3;
	pub const shield_icon: usize = 4;
	pub const food_icon: usize = 6;
	pub const food_eaten_icon: usize = 7;
	pub const empty_shield_icon: usize = 8;
	pub const empty_food_icon: usize = 9;
	pub const lost_food_icon: usize = 10;
	pub const pollution_icon: usize = 11;
	pub const luxury_icon: usize = 12;
	pub const tax_icon: usize = 24;

	// CityForm::ButtonId: the buttons' ids, which the button handler
	// (CityForm::button) is told.
	pub const production_id: i32 = 0x21e;
	pub const city_view_id: i32 = 0x21f;
	pub const close_id: i32 = 0x221;
	pub const next_id: i32 = 0x222;
	pub const previous_id: i32 = 0x223;
	pub const hurry_id: i32 = 0x224;
	pub const draft_id: i32 = 0x225;
	pub const governor_id: i32 = 0x226;
	pub const resources_id: i32 = 0x227;

	// CityForm::Label: its section's labels (`section_labels`) that the
	// code reads by their place: the strategic resources' popup's title,
	// the luxuries' heading, and the texts of the production's turns,
	// before the count and after it for one turn and for more.
	pub const resources_label: usize = 0;
	pub const improvements_label: usize = 1;
	pub const production_label: usize = 2;
	pub const food_label: usize = 3;
	pub const commerce_label: usize = 4;
	pub const luxuries_label: usize = 5;
	pub const culture_label: usize = 6;
	pub const pollution_label: usize = 7;
	/// After each heading's number and the culture's.
	pub const per_turn_label: usize = 8;
	/// Before the turns to grow.
	pub const growth_label: usize = 9;
	pub const turns_before_label: usize = 10;
	pub const turn_label: usize = 11;
	pub const turns_label: usize = 12;
	/// After each rate, in tenths times ten.
	pub const percent_label: usize = 13;
	/// The food kept as the city grows, over the stock's line.
	pub const granary_label: usize = 16;
	/// In place of the turns to grow, where the food falls short.
	pub const starving_label: usize = 17;
	/// Where the food is just enough.
	pub const stagnant_label: usize = 18;

	// CityForm::Slot: the vtable's slots of its own that the hand-written
	// code calls (the window's are Window::Slot): the change of the units'
	// scroll bar (CityForm::units_scroll, with its id and position).
	pub const scroll_units_slot: u32 = 0xe8;

	/// Its sprites, which are entries of the engine's sprites, made with it
	/// zero-filled.
	fn sprites(&self) -> impl Iterator<Item = Held<Sprite>> + '_ {
		[self.background, self.citizens_head]
			.into_iter()
			.chain(self.hurry_pictures)
			.chain(self.governor_pictures)
			.chain(self.draft_pictures)
			.chain(self.production_pictures)
			.chain(self.icons)
			.chain(self.large_icons)
			.chain(self.resources_pictures)
			.chain(self.previous_pictures)
			.chain(self.next_pictures)
			.chain(self.city_view_pictures)
			.chain(self.close_pictures)
			.chain([
				self.bottom_bar,
				self.bottom_alpha,
				self.top_bar,
				self.top_alpha,
				self.queue_box,
				self.queue_bar,
				self.queue_base,
			])
	}
}

/// A sprite held by value, made zero-filled in the engine's sprites.
fn held_sprite(es: &mut EngineState) -> Held<Sprite> {
	Held(es.sprites.insert(Sprite::default()))
}

fn held_sprites<const N: usize>(es: &mut EngineState) -> [Held<Sprite>; N] {
	std::array::from_fn(|_| held_sprite(es))
}

impl WindowClass for CityForm {
	const CLASS: ClassId = ClassId::CityForm;
	fn zeroed(windows: &mut Windows, es: &mut EngineState) -> Self {
		Self {
			form: Form::zeroed(windows, es),
			paths: std::array::from_fn(|_| FixedString::new()),
			unknown_19c4: 0,
			list_shown: 0,
			pad0: [0; 0x19cc - 0x19c6],
			queue_shown: 0,
			is_open: 0,
			adding_to_queue: 0,
			yields_dirty: 0,
			unknown_19d0: 0,
			era: 0,
			art_era: 0,
			culture_group: 0,
			art_culture_group: 0,
			opener: 0,
			hover_tile: None,
			city: None,
			production_button: windows.make::<CityProductionButton>(es),
			city_view_button: windows.make::<Button>(es),
			close_button: windows.make::<Button>(es),
			next_button: windows.make::<Button>(es),
			previous_button: windows.make::<Button>(es),
			hurry_button: windows.make::<Button>(es),
			draft_button: windows.make::<Button>(es),
			governor_button: windows.make::<Button>(es),
			resources_button: windows.make::<Button>(es),
			background: held_sprite(es),
			hurry_pictures: held_sprites(es),
			governor_pictures: held_sprites(es),
			draft_pictures: held_sprites(es),
			production_pictures: held_sprites(es),
			citizens_head: held_sprite(es),
			surface_59cc: Surface::default(),
			icons: held_sprites(es),
			large_icons: held_sprites(es),
			sprite_6180: Sprite::default(),
			resources_pictures: held_sprites(es),
			previous_pictures: held_sprites(es),
			next_pictures: held_sprites(es),
			city_view_pictures: held_sprites(es),
			close_pictures: held_sprites(es),
			bottom_bar: held_sprite(es),
			bottom_alpha: held_sprite(es),
			top_bar: held_sprite(es),
			top_alpha: held_sprite(es),
			queue_box: held_sprite(es),
			queue_bar: held_sprite(es),
			improvement_icons_small: None,
			improvement_icons_large: None,
			luxury_icons: None,
			pad1: [0; 0x6664 - 0x6554],
			sprite_6664: Sprite::default(),
			sprite_6690: Sprite::default(),
			citizens_box: [0; 4],
			shields_box: [0; 4],
			unknown_66dc: [0; 4],
			surplus_box: [0; 4],
			eaten_box: [0; 4],
			commerce_box: [0; 4],
			tax_box: [0; 4],
			science_box: [0; 4],
			luxury_box: [0; 4],
			corruption_box: [0; 4],
			food_box: [0; 4],
			shields_stock_box: [0; 4],
			production_box: [0; 4],
			city_view_box: [0; 4],
			unknown_679c: [0; 4],
			close_box: [0; 4],
			previous_box: [0; 4],
			next_box: [0; 4],
			draft_box: [0; 4],
			governor_box: [0; 4],
			resources_box: [0; 4],
			hurry_box: [0; 4],
			improvements_box: [0; 4],
			unknown_682c: [0; 4],
			culture_box: [0; 4],
			units_box: [0; 4],
			pollution_box: [0; 4],
			unknown_686c: [0; 4],
			unknown_687c: [0; 4],
			unknown_688c: [0; 4],
			queue_window_box: [0; 4],
			map_box: [0; 4],
			units_scroll_bar: windows.make::<ScrollBar>(es),
			production_list: windows.make::<ProductionList>(es),
			queue_list: windows.make::<CityList>(es),
			improvements_list: windows.make::<ImprovementsList>(es),
			queue_window: windows.make::<Form>(es),
			pad2: [0; 0x96ac - 0x96a8],
			first_unit_row: 0,
			units_rows: 0,
			tip_shown: 0,
			citizens_due: 0,
			pad3: [0; 0x96b8 - 0x96b6],
			hover_citizen: 0,
			hover_unit_row: 0,
			hover_region: 0,
			cursor_set: 0,
			pad4: [0; 0x96c8 - 0x96c5],
			unit_animation: Held(es.animations.insert(Animation::default())),
			section_labels: Default::default(),
			city_name_texts: Default::default(),
			culture_texts: Default::default(),
			queue_texts: Default::default(),
			garrison_texts: Default::default(),
			line_copy: None,
			pad5: [0; 0x99d8 - 0x98d4],
			unknown_99d8: 0,
			queue_base: held_sprite(es),
		}
	}
	fn embedded(&self, out: &mut Vec<WindowId>) {
		self.form.embedded(out);
		out.extend([
			self.production_button.id,
			self.city_view_button.id,
			self.close_button.id,
			self.next_button.id,
			self.previous_button.id,
			self.hurry_button.id,
			self.draft_button.id,
			self.governor_button.id,
			self.resources_button.id,
			self.units_scroll_bar.id,
			self.production_list.id,
			self.queue_list.id,
			self.improvements_list.id,
			self.queue_window.id,
		]);
	}
	fn dropped(&self, es: &mut EngineState) {
		self.form.dropped(es);
		for sprite in self.sprites() {
			es.sprites.remove(sprite.0);
		}
		for array in [
			&self.improvement_icons_small,
			&self.improvement_icons_large,
			&self.luxury_icons,
		] {
			for &sprite in array.iter().flatten() {
				es.sprites.remove(sprite);
			}
		}
		es.animations.remove(self.unit_animation.0);
	}
}

impl WindowClass for CityProductionButton {
	const CLASS: ClassId = ClassId::CityProductionButton;
	fn zeroed(windows: &mut Windows, es: &mut EngineState) -> Self {
		Self {
			button: Button::zeroed(windows, es),
		}
	}
	fn embedded(&self, out: &mut Vec<WindowId>) {
		self.button.embedded(out);
	}
	fn dropped(&self, es: &mut EngineState) {
		self.button.dropped(es);
	}
}

impl WindowClass for CityList {
	const CLASS: ClassId = ClassId::CityList;
	fn zeroed(windows: &mut Windows, es: &mut EngineState) -> Self {
		Self {
			tagged_list_box: TaggedListBox::zeroed(windows, es),
		}
	}
	fn embedded(&self, out: &mut Vec<WindowId>) {
		self.tagged_list_box.embedded(out);
	}
	fn dropped(&self, es: &mut EngineState) {
		self.tagged_list_box.dropped(es);
	}
}

impl WindowClass for ImprovementsList {
	const CLASS: ClassId = ClassId::ImprovementsList;
	fn zeroed(windows: &mut Windows, es: &mut EngineState) -> Self {
		Self {
			city_list: CityList::zeroed(windows, es),
		}
	}
	fn embedded(&self, out: &mut Vec<WindowId>) {
		self.city_list.embedded(out);
	}
	fn dropped(&self, es: &mut EngineState) {
		self.city_list.dropped(es);
	}
}

impl WindowClass for ProductionList {
	const CLASS: ClassId = ClassId::ProductionList;
	fn zeroed(windows: &mut Windows, es: &mut EngineState) -> Self {
		Self {
			city_list: CityList::zeroed(windows, es),
		}
	}
	fn embedded(&self, out: &mut Vec<WindowId>) {
		self.city_list.embedded(out);
	}
	fn dropped(&self, es: &mut EngineState) {
		self.city_list.dropped(es);
	}
}

/// `civ3::MpWorkTile`: the network's message of a tile of the city's
/// worked or not (mp_message_make's head, then its fields).
#[derive(Fields, Clone, Copy, Debug, Default)]
#[save(none)]
pub struct MpWorkTile {
	pub head: MessageHead,
	/// 0x30, the city's
	pub owner: u32,
	/// 0x34, the tile's among the city's 21
	pub index: i32,
	/// 0x38, its id
	pub city: i32,
}

impl MpWorkTile {
	pub const kind: MessageKind = MessageKind::work_tile;
}

/// `civ3::MpSellImprovement`: an improvement sold.
#[derive(Fields, Clone, Copy, Debug, Default)]
#[save(none)]
pub struct MpSellImprovement {
	pub head: MessageHead,
	/// 0x30, its id
	pub city: i32,
	/// 0x34
	pub building: i32,
	/// 0x38, its sender's last argument
	pub flag: u8,
	pub pad0: [u8; 3],
}

impl MpSellImprovement {
	pub const kind: MessageKind = MessageKind::sell_improvement;
}

/// `civ3::MpClearQueue`: the queue emptied.
#[derive(Fields, Clone, Copy, Debug, Default)]
#[save(none)]
pub struct MpClearQueue {
	pub head: MessageHead,
	/// 0x30, its id
	pub city: i32,
}

impl MpClearQueue {
	pub const kind: MessageKind = MessageKind::clear_queue;
}

/// `civ3::LuxuryEntry`: a luxury the city screen draws.
#[derive(Fields, Clone, Copy, Debug, PartialEq, Eq)]
#[save(none)]
pub struct LuxuryEntry {
	/// 0x0, a GOOD record's index, -1 for a reset one
	pub good: i32,
	/// 0x4, its icon (biq::Resource::icon), 1000 for a reset one
	pub icon: i32,
}

/// `civ3::LuxuryList`, the luxuries the city screen draws: a static
/// std::vector of {good, icon} pairs (`luxury_list`, which the C runtime's
/// initialiser 0x0041c7d0 constructs), empty as its zeroed storage is
/// before then.
pub type LuxuryList = Vec<LuxuryEntry>;

/// `civ3::ui::CityProductionText`: the production's two lines, which
/// `CityForm::print_production` writes.
#[derive(Fields, Clone, Debug, Default)]
#[save(none)]
pub struct CityProductionText {
	pub order: FixedString<0x100>,
	pub turns: FixedString<0x100>,
}

/// Index shared by the cursor sprite and hotspot arrays.
pub const city_cursor_index: u32 = 13;

#[cfg(test)]
mod tests {
	use super::*;
	use civ3_base::layout::OriginalLayout;

	#[test]
	fn layouts() {
		assert_eq!(CityForm::LAYOUT.size, CityForm::size);
		assert_eq!(CityProductionButton::LAYOUT.size, 0x6d4);
		assert_eq!(CityList::LAYOUT.size, 0x6e8);
		assert_eq!(ProductionList::LAYOUT.size, 0x6e8);
		assert_eq!(ImprovementsList::LAYOUT.size, 0x6e8);
		for (path, at) in [
			("paths", 0x0574),
			("unknown_19c4", 0x19c4),
			("list_shown", 0x19c5),
			("queue_shown", 0x19cc),
			("is_open", 0x19cd),
			("adding_to_queue", 0x19ce),
			("yields_dirty", 0x19cf),
			("unknown_19d0", 0x19d0),
			("era", 0x19d4),
			("art_era", 0x19d8),
			("culture_group", 0x19dc),
			("art_culture_group", 0x19e0),
			("opener", 0x19e4),
			("hover_tile", 0x19e8),
			("city", 0x19ec),
			("production_button", 0x19f0),
			("city_view_button", 0x20c4),
			("close_button", 0x2798),
			("next_button", 0x2e6c),
			("previous_button", 0x3540),
			("hurry_button", 0x3c14),
			("draft_button", 0x42e8),
			("governor_button", 0x49bc),
			("resources_button", 0x5090),
			("background", 0x5764),
			("hurry_pictures", 0x5790),
			("governor_pictures", 0x5814),
			("draft_pictures", 0x5898),
			("production_pictures", 0x591c),
			("citizens_head", 0x59a0),
			("surface_59cc", 0x59cc),
			("icons", 0x5c84),
			("large_icons", 0x60d0),
			("sprite_6180", 0x6180),
			("resources_pictures", 0x61ac),
			("previous_pictures", 0x6230),
			("next_pictures", 0x62b4),
			("city_view_pictures", 0x6338),
			("close_pictures", 0x63bc),
			("bottom_bar", 0x6440),
			("bottom_alpha", 0x646c),
			("top_bar", 0x6498),
			("top_alpha", 0x64c4),
			("queue_box", 0x64f0),
			("queue_bar", 0x651c),
			("improvement_icons_small", 0x6548),
			("improvement_icons_large", 0x654c),
			("luxury_icons", 0x6550),
			("sprite_6664", 0x6664),
			("sprite_6690", 0x6690),
			("citizens_box", 0x66bc),
			("shields_box", 0x66cc),
			("unknown_66dc", 0x66dc),
			("surplus_box", 0x66ec),
			("eaten_box", 0x66fc),
			("commerce_box", 0x670c),
			("tax_box", 0x671c),
			("science_box", 0x672c),
			("luxury_box", 0x673c),
			("corruption_box", 0x674c),
			("food_box", 0x675c),
			("shields_stock_box", 0x676c),
			("production_box", 0x677c),
			("city_view_box", 0x678c),
			("unknown_679c", 0x679c),
			("close_box", 0x67ac),
			("previous_box", 0x67bc),
			("next_box", 0x67cc),
			("draft_box", 0x67dc),
			("governor_box", 0x67ec),
			("resources_box", 0x67fc),
			("hurry_box", 0x680c),
			("improvements_box", 0x681c),
			("unknown_682c", 0x682c),
			("culture_box", 0x683c),
			("units_box", 0x684c),
			("pollution_box", 0x685c),
			("unknown_686c", 0x686c),
			("unknown_687c", 0x687c),
			("unknown_688c", 0x688c),
			("queue_window_box", 0x689c),
			("map_box", 0x68ac),
			("units_scroll_bar", 0x68bc),
			("production_list", 0x7c7c),
			("queue_list", 0x8364),
			("improvements_list", 0x8a4c),
			("queue_window", 0x9134),
			("first_unit_row", 0x96ac),
			("units_rows", 0x96b0),
			("tip_shown", 0x96b4),
			("citizens_due", 0x96b5),
			("hover_citizen", 0x96b8),
			("hover_unit_row", 0x96bc),
			("hover_region", 0x96c0),
			("cursor_set", 0x96c4),
			("unit_animation", 0x96c8),
			("section_labels", 0x9850),
			("city_name_texts", 0x989c),
			("culture_texts", 0x98a8),
			("queue_texts", 0x98b0),
			("garrison_texts", 0x98bc),
			("line_copy", 0x98d0),
			("unknown_99d8", 0x99d8),
			("queue_base", 0x99dc),
		] {
			assert_eq!(
				civ3_base::layout::offset_of(&CityForm::LAYOUT, path),
				at,
				"{path}"
			);
		}
		assert_eq!(MpWorkTile::LAYOUT.size, 0x3c);
		assert_eq!(civ3_base::original_offset!(MpWorkTile, "owner"), 0x30);
		assert_eq!(civ3_base::original_offset!(MpWorkTile, "index"), 0x34);
		assert_eq!(civ3_base::original_offset!(MpWorkTile, "city"), 0x38);
		assert_eq!(MpSellImprovement::LAYOUT.size, 0x3c);
		assert_eq!(
			civ3_base::original_offset!(MpSellImprovement, "building"),
			0x34
		);
		assert_eq!(civ3_base::original_offset!(MpSellImprovement, "flag"), 0x38);
		assert_eq!(MpClearQueue::LAYOUT.size, 0x34);
		assert_eq!(LuxuryEntry::LAYOUT.size, 8);
		assert_eq!(CityProductionText::LAYOUT.size, 0x200);
		assert_eq!(
			civ3_base::original_offset!(CityProductionText, "turns"),
			0x100
		);
	}
}
