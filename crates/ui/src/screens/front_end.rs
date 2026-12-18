//! The front end (`crate::front_end`): the world setup screen's and the
//! player setup screen's art, the world setup's run and input, the
//! title's art, a new game from the main menu, the Conquests screen's
//! choice, the version's line, and the main menu's run of the game's
//! start.

use civ3_base::FixedString;
use civ3_base::crt::format::{Arg, sprintf};
use civ3_base::crt::streams::{fclose, fopen};
use civ3_base::crt::strings::{read_unsigned_decimal, same_ignoring_case};
use civ3_base::literals::source::{
	STR_CIVILOPEDIA_DESCRIPTION_BOX, STR_NO_SOUND, STR_RB, STR_VERSION_TXT, STR_ZERO,
	VERSION_LETTER, VERSION_MAJOR, VERSION_MINOR,
};
use civ3_base::text::cstr;
use civ3_base::x86::ftol;
use civ3_engine::audio::{SoundDevice, SoundDevicePlace, SoundProxy, sound_open_device};
use civ3_engine::drawing::Font;
use civ3_engine::files::{TextReader, text_open, text_read_line};
use civ3_engine::flc::{ByteAt, Sprite, SpriteRef};
use civ3_engine::pcx::{Buffer, BufferOwner};
use civ3_engine::regions::{UiRect, WindowId};
use civ3_engine::text::text_fields::text_read_field;
use civ3_game::audio_policy::{apply_mixer_volumes, play_civ_sound};
use civ3_game::biq::civilization::GameRace;
use civ3_game::biq::world_size::WorldSize;
use civ3_game::engine::text::text_fields::init_new_labels;
use civ3_game::game::Game;
use civ3_game::interface::Network;
use civ3_game::prefs;
use civ3_game::replay::ReplaySystem;
use civ3_game::scenario::Scenario;
use civ3_game::state::scenario as records;
use civ3_game::tutorial::Civ3Tutorial;

use crate::advisor_culture::CultureAdvisor;
use crate::advisor_domestic::DomesticAdvisor;
use crate::advisor_foreign::ForeignAdvisor;
use crate::advisor_military::MilitaryAdvisor;
use crate::advisor_trade::TradeAdvisor;
use crate::art_loader::{Art, copy_from, cut_from, draw_sprite};
use crate::controls::FlatButton;
use crate::controls::control_art::load_box_sprites;
use crate::controls::picker::{
	combo_set_default_button_sprites, combo_set_default_top_bar_sprites,
};
use crate::controls::ui_styles::{font_get, ui_styles_init};
use crate::controls::window::window_show;
use crate::credits::Credits;
use crate::dispatch;
use crate::engine::form::{BackgroundHook, GraphicWindow, SurfaceAt, Window};
use crate::engine::text::text_alignment::SurfaceTextAlignment;
use crate::front_end::WorldSetup;
use crate::game::save::save_dialogs::load_game_dialog;
use crate::hall_of_fame_screen::CampaignRecordWindow;
use crate::main::main_screen_view::input_resume;
use crate::main_screen::{Console, GameInterface};
use crate::mp::mp_lobby::{mp_session_address_copy, read_net_name};
use crate::mp::mp_setup_start::mp_setup_screen;
use crate::mp_lobby::NetLobbyWindow;
use crate::mp_setup_screen::NetSetupWindow;
use crate::net::layer::{host_begin, host_game};
use crate::net::mp_setup;
use crate::net::setup::setup_resets::game_type_reset;
use crate::net::state::clear_slots;
use crate::player_setup::PlayerSetup;
use crate::popup::BasePopup;
use crate::popup::popup_reset::close_popups;
use crate::screens::main_menu::main_menu_choose;
use crate::source_literals::{STR_DASH, STR_LOCATION};
use crate::state::UiCx;
use crate::text_field::EditBox;
use crate::windows::Held;

mod source_literals {
	pub const MP_GUID: [u8; 16] = [
		0xf0, 0x88, 0x61, 0x88, 0x9c, 0xf8, 0xc2, 0x46, 0x95, 0xf4, 0x98, 0x34, 0xaf, 0xc4, 0xb8,
		0xc6,
	];
	pub const STR_CHECK_BOXES: &[u8] = b"art\\3checkboxes-USE.pcx";
	pub const STR_CHOOSE_DEFAULT: &[u8] = b"CHOOSEDEFAULT";
	pub const STR_COMBO_BUTTONS: &[u8] = b"art\\interface\\x_comboButtons.pcx";
	pub const STR_COMBO_TOPBAR: &[u8] = b"art\\interface\\x_comboTopbar.pcx";
	pub const STR_GRAND_CHOICE: &[u8] = b"GrandChoice";
	pub const STR_MAIN_VOLUME: &[u8] = b"Main Volume";
	pub const STR_MP_BAD_VERSION: &[u8] = b"MP_BAD_VERSION";
	pub const STR_MP_CHOOSE_GAMETYPE: &[u8] = b"MP_CHOOSE_GAMETYPE";
	pub const STR_MP_GAME_CANCELLED: &[u8] = b"MP_GAME_CANCELLED";
	pub const STR_MP_GAME_FULL: &[u8] = b"MP_GAME_FULL";
	pub const STR_MP_GOT_KICKED: &[u8] = b"MP_GOT_KICKED";
	pub const STR_MP_QUICK: &[u8] = b"Mpquick";
	pub const STR_MUSIC_VOLUME: &[u8] = b"Music Volume";
	pub const STR_OK_CLOSE_STATES: &[u8] = b"Art\\X-o_ALLstates-sprite.pcx";
	pub const STR_PLAYER_SETUP_BACKGROUND: &[u8] = b"art\\playersetup\\playerSetup.pcx";
	pub const STR_PLAYER_SETUP_CUSTOM_LEADER: &[u8] = b"art\\playersetup\\customleadbutton.pcx";
	pub const STR_PLAYER_SETUP_LEADER: &[u8] = b"art\\playersetup\\wholeader.pcx";
	pub const STR_POPUP_BACKGROUND: &[u8] = b"art\\PopUpAndMenuBackground.pcx";
	pub const STR_REMARK: &[u8] = b"REMARK";
	pub const STR_SFX_VOLUME: &[u8] = b"SFX Volume";
	pub const STR_TITLE_ALPHA: &[u8] = b"art\\x_title buttons alpha.PCX";
	pub const STR_TITLE_BACKGROUND: &[u8] = b"Art\\civ3complete_TITLE_bkgrnd.pcx";
	pub const STR_TITLE_BUTTONS: &[u8] = b"art\\civ3complete_TITLE_buttons.pcx";
	pub const STR_VERSION_NUMBER: &[u8] = b"%d.%02d%c";
	pub const STR_WIDEST_LETTER: &[u8] = b"W";
	pub const STR_WORLD_SETUP_AGE: &[u8] = b"art\\worldsetup\\age.pcx";
	pub const STR_WORLD_SETUP_BACKGROUND: &[u8] = b"art\\worldsetup\\background.pcx";
	pub const STR_WORLD_SETUP_CLIMATE: &[u8] = b"art\\worldsetup\\climate.pcx";
	pub const STR_WORLD_SETUP_LANDMASS_LARGE: &[u8] = b"art\\worldsetup\\landmassWaterlarge.pcx";
	pub const STR_WORLD_SETUP_LANDMASS_LIT: &[u8] =
		b"art\\worldsetup\\landmassWatersmallrollovers.pcx";
	pub const STR_WORLD_SETUP_LANDMASS_PRESSED: &[u8] =
		b"art\\worldsetup\\landmassWatersmalldepress.pcx";
	pub const STR_WORLD_SETUP_LANDMASS_SMALL: &[u8] = b"art\\worldsetup\\landmassWatersmall.pcx";
	pub const STR_WORLD_SETUP_LIT: &[u8] = b"art\\worldsetup\\climtempagerollovers.pcx";
	pub const STR_WORLD_SETUP_PRESSED: &[u8] = b"art\\worldsetup\\climtempagedepress.pcx";
	pub const STR_WORLD_SETUP_TEMPERATURE: &[u8] = b"art\\worldsetup\\temperature.pcx";
}
use source_literals::*;

/// The sounds of a world size's or the barbarians' choice and of the
/// others', and of the screen's acceptance and cancelling.
const SOUND_SIZE: u32 = 0x1b;
const SOUND_WORLD: u32 = 0x1c;
const SOUND_ACCEPT: u32 = 0;
const SOUND_CANCEL: u32 = 1;
const KEY_RETURN: i32 = 0xd;
const KEY_ESCAPE: i32 = 0x1b;

fn label(cx: &UiCx<'_>, offset: u32) -> Vec<u8> {
	civ3_game::state::labels::get(cx.gs, cx.es, offset)
		.unwrap_or_default()
		.to_vec()
}

fn screen_size(cx: &UiCx<'_>) -> (i32, i32) {
	(cx.gs.scenario.screen_width, cx.gs.scenario.screen_height)
}

/// The width and height of a frame's surface's image (its jgl surface's),
/// 0 without one.
fn image_size(cx: &UiCx<'_>, surface: &Buffer) -> (i32, i32) {
	match surface.jgl_buffer {
		Some(jgl) => {
			let image = &cx.es.jgl_state.surfaces[jgl];
			(image.width() as i32, image.height() as i32)
		}
		None => (0, 0),
	}
}

fn sprite_size(cx: &UiCx<'_>, sprite: SpriteRef) -> (i32, i32) {
	let s = &cx.es.sprites[sprite];
	(s.width, s.height)
}

/// The text the global reader's parse position (prefs_line_cursor) points at, to
/// its NUL.
fn prefs_text(cx: &UiCx<'_>) -> Vec<u8> {
	let ByteAt(at) = cx
		.es
		.prefs_line_cursor
		.expect("the start-up's statics point prefs_line_cursor into the reader's line");
	let line = cx
		.es
		.text_reader
		.line
		.as_deref()
		.expect("the global reader has its line from its static constructor");
	cstr::view(&line[at as usize..]).to_vec()
}

/// An engine surface of the arena (a window's own surface held by value)
/// made of the screen's size and filled with colour 0xff: the setup
/// screens' hit maps.
fn make_hit_map(cx: &mut UiCx<'_>, hit_map: civ3_engine::pcx::BufferRef) {
	let (w, h) = screen_size(cx);
	cx.with_surface(SurfaceAt::Engine(hit_map), |calls, s| {
		s.init(calls, w as u32, h as u32, 8, 1, 0);
		s.fill(BufferOwner::es(calls), 0, 0, w as u32, h as u32, 0xff);
	});
}

/// A button of a setup screen: made at (x, 0x2da) of its first picture's
/// size, its three pictures, its tooltip the label `tip`, closed.
fn setup_button(
	cx: &mut UiCx<'_>,
	parent: WindowId,
	control: WindowId,
	id: i32,
	x: i32,
	pictures: [SpriteRef; 3],
	tooltip: &[u8],
) {
	let (w, h) = sprite_size(cx, pictures[0]);
	FlatButton::create_button(cx, control, None, id, x, 0x2da, w, h, Some(parent), 0);
	let b = cx.ui.windows.part_mut::<FlatButton>(control);
	for k in 0..3 {
		b.images[k] = Some(pictures[k]);
	}
	FlatButton::set_bubble_text(cx, control, Some(tooltip));
}

fn selected_size(cx: &mut UiCx<'_>, choice: i32) -> i32 {
	let count = cx.gs.scenario.size_choices();
	WorldSize::index(choice).map_or_else(
		|| cx.es.rand.rand() as i32 % count,
		|index| index.clamp(0, count - 1),
	)
}

impl WorldSetup {
	fn world_setup<'a>(cx: &'a UiCx<'_>, id: WindowId) -> &'a WorldSetup {
		cx.ui.windows.part::<WorldSetup>(id)
	}

	fn world_setup_mut<'a>(cx: &'a mut UiCx<'_>, id: WindowId) -> &'a mut WorldSetup {
		cx.ui.windows.part_mut::<WorldSetup>(id)
	}

	/// The world setup screen's art (0x005dcf70): the pictures of
	/// art\worldsetup cut (the background, by whose size the window is put
	/// in the middle of the screen, and nothing more where that fails; the
	/// landmass and water's nine and their buttons; the climate's, the
	/// temperature's and the age's three each and their buttons), its
	/// fonts, its own surface filled; its choices from the new game's
	/// settings (the last game's actual ones for a new game, `new_game`);
	/// its Continue and Back buttons; and the seed's field, its colours by
	/// the screen's pixel format. The world is not read.
	pub fn init(cx: &mut UiCx<'_>, id: WindowId, new_game: u8) {
		// The pictures' surface, the window's rectangle and the seed's
		// digits, where the original's frame has them.
		let mut surface = Buffer::new(cx);
		WorldSetup::load_art_on(cx, id, new_game, &mut surface);
		surface.destruct(cx);
	}

	fn load_art_on(cx: &mut UiCx<'_>, id: WindowId, new_game: u8, surface: &mut Buffer) {
		let mut digits = FixedString::<12>::new();
		let (screen_w, screen_h) = screen_size(cx);
		surface.init(cx, screen_w as u32, screen_h as u32, 0, 1, 0);
		let read = |cx: &mut UiCx<'_>, surface: &mut Buffer, name: &[u8]| {
			let path = Art::resolve(cx, name);
			surface.load_pcx(cx, &path, None, 0, 0x100, 1);
		};
		let cut = |cx: &mut UiCx<'_>,
		           surface: &mut Buffer,
		           sprite: Held<Sprite>,
		           x: i32,
		           y: i32,
		           w: i32,
		           h: i32| {
			copy_from(cx, sprite.0, surface, x, y, w, h, 1, 1);
		};
		// The background, whole, and the window made its size in the
		// middle of the screen (none where that fails).
		read(cx, surface, STR_WORLD_SETUP_BACKGROUND);
		let (w, h) = image_size(cx, surface);
		if cx.gs.scenario.size_choices() > WorldSize::LEGACY_COUNT {
			// Extend the parchment into the gaps above and below it. Moving
			// its edges intact keeps the bevel and the buttons at native size.
			let lift = Self::SIZE_PANEL_LIFT as u32;
			surface.copy_area(cx.es, Some(surface), 108, 87, 108, 87 - lift, 174, 66);
			surface.copy_area(cx.es, Some(surface), 108, 228, 108, 240, 174, 32);
		}
		let background = WorldSetup::world_setup(cx, id).background;
		cut(cx, surface, background, 0, 0, w, h);
		let (bw, bh) = sprite_size(cx, background.0);
		let left = (screen_w - bw) / 2;
		let top = (screen_h - bh) / 2;
		let mut rect = UiRect {
			left,
			top,
			right: bw + left,
			bottom: bh + top,
		};
		if GraphicWindow::set_rect(cx, id, Some(&mut rect), None, 0, None, None, None) != 0 {
			return;
		}
		// The landmass and water's nine large pictures (three by three),
		// and their small buttons' plain, lit and pressed nine.
		read(cx, surface, STR_WORLD_SETUP_LANDMASS_LARGE);
		let pictures = WorldSetup::world_setup(cx, id).landmass_pictures;
		for k in 0..9 {
			cut(
				cx,
				surface,
				pictures[k as usize],
				k % 3 * 0x12d + 1,
				k / 3 * 0x113 + 1,
				0x12c,
				0xc8,
			);
		}
		let buttons = WorldSetup::world_setup(cx, id).landmass_buttons;
		for (name, at) in [
			(STR_WORLD_SETUP_LANDMASS_SMALL, 0),
			(STR_WORLD_SETUP_LANDMASS_LIT, 18),
			(STR_WORLD_SETUP_LANDMASS_PRESSED, 9),
		] {
			read(cx, surface, name);
			for k in 0..9 {
				cut(
					cx,
					surface,
					buttons[at + k as usize],
					1 + 0x4c * k,
					1,
					0x4b,
					0x32,
				);
			}
		}
		// The climate's, temperature's and age's three large pictures each,
		// and their small buttons, plain, lit and pressed.
		let w = WorldSetup::world_setup(cx, id);
		let landscapes = [
			(
				STR_WORLD_SETUP_CLIMATE,
				w.climate_pictures,
				w.climate_buttons,
				1,
			),
			(
				STR_WORLD_SETUP_TEMPERATURE,
				w.temperature_pictures,
				w.temperature_buttons,
				0x7c,
			),
			(STR_WORLD_SETUP_AGE, w.age_pictures, w.age_buttons, 0x119),
		];
		for (path, pictures, buttons, _) in &landscapes {
			read(cx, surface, path);
			for k in 0..3 {
				cut(
					cx,
					surface,
					pictures[k as usize],
					1 + 0x12d * k,
					1,
					0x12c,
					0xc8,
				);
				cut(
					cx,
					surface,
					buttons[k as usize],
					1 + 0x4c * k,
					0x153,
					0x4b,
					0x32,
				);
			}
		}
		for (name, state) in [(STR_WORLD_SETUP_LIT, 6), (STR_WORLD_SETUP_PRESSED, 3)] {
			read(cx, surface, name);
			for (_, _, buttons, button_y) in &landscapes {
				for k in 0..3 {
					cut(
						cx,
						surface,
						buttons[state + k as usize],
						1 + 0x4c * k,
						*button_y,
						0x4b,
						0x32,
					);
				}
			}
		}
		surface.close(cx.es);
		let title = font_get(cx, 0x18, 0);
		let heading = font_get(cx, 0xe, 0);
		let choice = font_get(cx, 0xe, 0);
		let w = WorldSetup::world_setup_mut(cx, id);
		w.title_font = title;
		w.heading_font = heading;
		w.choice_font = choice;
		// Its own surface of the screen's size, filled with colour 0xff.
		let hit_map = w.hit_map.0;
		make_hit_map(cx, hit_map);
		WorldSetup::world_setup_mut(cx, id).hovered = -1;
		// The choices: a new game's from the settings it last ended with
		// (conquests.ini's ActualWorld*), a scenario's from those chosen.
		let settings = &cx.gs.new_game;
		let chosen = if new_game != 0 {
			[
				settings.final_ocean_coverage,
				settings.final_landmass,
				settings.final_aridity,
				settings.final_age,
				settings.final_temperature,
				settings.final_world_size,
				settings.final_barbarian_activity + 1,
			]
		} else {
			[
				settings.ocean_coverage,
				settings.landmass,
				settings.aridity,
				settings.age,
				settings.temperature,
				settings.world_size,
				settings.barbarian_activity + 1,
			]
		};
		let count = cx.gs.scenario.size_choices();
		let w = WorldSetup::world_setup_mut(cx, id);
		w.ocean_coverage = chosen[0];
		w.landmass = chosen[1];
		w.aridity = chosen[2];
		w.age = chosen[3];
		w.temperature = chosen[4];
		w.world_size = if chosen[5] > count {
			WorldSize::LEGACY_COUNT - 1
		} else {
			chosen[5]
		};
		let index = WorldSize::index(w.world_size).unwrap_or(0);
		w.first_size = (index + 1 - Self::VISIBLE_SIZES).max(0);
		w.barbarian_activity = chosen[6];
		// Its OK (Continue) and back buttons, their tooltips copied into
		// the screen first.
		let (ok, back) = (w.ok_button.id, w.back_button.id);
		let tip = label(cx, civ3_game::labels::CONTINUE_LABEL);
		let w = WorldSetup::world_setup_mut(cx, id);
		w.ok_tip.data_mut()[0] = 0;
		w.ok_tip.assign(cstr::view(&tip));
		let tip = w.ok_tip.view().to_vec();
		let sprites = cx.ui.ok_button_sprites;
		setup_button(cx, id, ok, 0, 0x3c0, sprites, &tip);
		dispatch::hide(cx, ok);
		let tip = label(cx, civ3_game::labels::BACK);
		let w = WorldSetup::world_setup_mut(cx, id);
		w.back_tip.data_mut()[0] = 0;
		w.back_tip.assign(cstr::view(&tip));
		let tip = w.back_tip.view().to_vec();
		let sprites = cx.ui.close_button_sprites;
		setup_button(cx, id, back, -1, 0x3de, sprites, &tip);
		dispatch::hide(cx, back);
		// The seed's field: as wide as 11 W's, after "Enter Seed: ", with
		// the new game's seed (its name, or its number where the name is
		// "0"), or "0" for a scenario's.
		let seed = WorldSetup::world_setup(cx, id).seed_field.id;
		let font = WorldSetup::world_setup(cx, id)
			.heading_font
			.expect("the font table has the headings' font");
		let w = Font::width(cx.es, font, STR_WIDEST_LETTER) as i32;
		let enter = label(cx, civ3_game::labels::ENTER_SEED);
		let x = Font::width(cx.es, font, &enter) as i32;
		EditBox::init(
			cx,
			seed,
			(x + 0x267) as u32,
			0x18,
			w * 11,
			0x14,
			Some(id),
			0,
		);
		let mut text = STR_ZERO.get().to_vec();
		if new_game != 0 {
			let settings = &cx.gs.new_game;
			text = settings.seed_name.view().to_vec();
			if settings.seed != 0 && text == STR_ZERO.get() {
				digits.assign((settings.seed as u32).to_string().as_bytes());
				text = digits.view().to_vec();
			}
		}
		EditBox::set_text(cx, seed, Some(&mut text));
		EditBox::set_text_limit(cx, seed, 10);
		// The field's colours, RGB555's (the original asks `JGLSys::screen_mask`,
		// slot 0xb4, for each, even black, which answers 0), and its text's
		// style and font.
		let field = cx.ui.windows.part_mut::<EditBox>(seed);
		field.background = 0x80007fdb_u32 as i32;
		SurfaceAt::Form(seed)
			.get(cx)
			.set_text_color(0x80000000, !0, 2, 2);
		let field = cx.ui.windows.part_mut::<EditBox>(seed);
		field.frame_dark = 0x800056b2_u32 as i32;
		field.frame_light = 0x800056b2_u32 as i32;
		field.selected_text = 0x80000000_u32 as i32;
		field.selected_background = 0x80005b36_u32 as i32;
		dispatch::on_dialog_focus(cx, seed, 1);
		cx.ui.windows.part_mut::<EditBox>(seed).padding = 4;
		let heading = WorldSetup::world_setup(cx, id).heading_font;
		let es: &civ3_engine::state::EngineState = cx.es;
		cx.ui
			.windows
			.part_mut::<GraphicWindow>(seed)
			.surface
			.set_font(es, heading, None, None, None);
		dispatch::show(cx, seed, 0);
		dispatch::redraw(cx, seed);
	}

	/// The world setup screen run (0x005dcd50): its art and window for the
	/// map's world (`load_art`, `new_game`: a new game's rather than a
	/// scenario's), opened, run; then its choices kept in the new game's
	/// settings (conquests.ini's World*): the seed's text copied (10 bytes)
	/// and its number, or, for a text with anything but zeroes that is
	/// none, a hash of it (h * 33 + c); a random world size (5) drawn from
	/// rand; and each choice, clamped, made the world's. Its art released;
	/// it returns its result (-1 cancelled).
	pub fn show(cx: &mut UiCx<'_>, id: WindowId, new_game: u8) -> i32 {
		WorldSetup::init(cx, id, new_game);
		window_show(cx, id, 0);
		let w = WorldSetup::world_setup(cx, id);
		let (ok, back) = (w.ok_button.id, w.back_button.id);
		dispatch::show(cx, ok, 0);
		dispatch::show(cx, back, 0);
		close_popups(cx, false);
		dispatch::set_modal(cx, id, 0, None, None);
		let w = WorldSetup::world_setup(cx, id).clone();
		let settings = &mut cx.gs.new_game;
		settings.aridity = w.aridity;
		settings.barbarian_activity = w.barbarian_activity - 1;
		settings.landmass = w.landmass;
		settings.ocean_coverage = w.ocean_coverage;
		settings.temperature = w.temperature;
		settings.age = w.age;
		settings.world_size = w.world_size;
		let text = cx
			.ui
			.windows
			.part::<EditBox>(w.seed_field.id)
			.text
			.clone()
			.expect("the seed's field has its text");
		let seed_text = cstr::view(&text).to_vec();
		cx.gs.new_game.seed_name.assign_n(&seed_text, 10);
		let mut seed = read_unsigned_decimal(&text) as i32;
		if seed == 0 && seed_text.iter().any(|&c| c != b'0') {
			for &c in &seed_text {
				seed = (seed as u32)
					.wrapping_mul(33)
					.wrapping_add(i32::from(c as i8) as u32) as i32;
			}
		}
		cx.gs.new_game.seed = seed;
		let size = selected_size(cx, w.world_size);
		if w.world_size == WorldSize::RANDOM {
			WorldSetup::world_setup_mut(cx, id).world_size = WorldSize::choice(size);
		}
		let world = &mut cx.gs.scenario.map.world;
		world.world_size = size;
		world.ocean_coverage = w.ocean_coverage.clamp(0, 4);
		world.aridity = w.aridity.clamp(0, 3);
		world.age = w.age.clamp(0, 3);
		world.landmass = w.landmass.clamp(0, 3);
		world.temperature = w.temperature.clamp(0, 3);
		world.chosen_barbarian_activity = (w.barbarian_activity - 1).clamp(-1, 4);
		WorldSetup::release_art(cx, id);
		WorldSetup::world_setup(cx, id).result
	}

	/// The hit map's spot at (x, y).
	fn spot_at(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) -> u32 {
		let hit_map = WorldSetup::world_setup(cx, id).hit_map.0;
		let mut lent = std::mem::take(&mut cx.es.surfaces[hit_map]);
		let spot = lent.get_pixel(cx.es, x as u32, y as u32);
		cx.es.surfaces[hit_map] = lent;
		spot
	}

	fn finish(cx: &mut UiCx<'_>, id: WindowId, result: i32, sound: u32) {
		WorldSetup::world_setup_mut(cx, id).result = result;
		play_civ_sound(&mut cx.rules(), sound);
		dispatch::hide(cx, id);
	}

	fn scroll_sizes(cx: &mut UiCx<'_>, id: WindowId, delta: i32) {
		let last = (cx.gs.scenario.size_choices() - Self::VISIBLE_SIZES).max(0);
		let w = Self::world_setup_mut(cx, id);
		let first = (w.first_size + delta).clamp(0, last);
		if first != w.first_size {
			w.first_size = first;
			w.hovered = -1;
			dispatch::redraw(cx, id);
		}
	}

	pub fn on_mouse_wheel(cx: &mut UiCx<'_>, id: WindowId, delta: i32, x: i32, y: i32) -> u32 {
		let bottom = Self::EXTENDED_TOP + (Self::VISIBLE_SIZES + 1) * Self::ROW_HEIGHT;
		if (112..278).contains(&x) && (Self::EXTENDED_TOP..bottom).contains(&y) {
			Self::scroll_sizes(cx, id, -delta.signum());
		}
		0
	}

	/// The mouse (its vtable's 0x6c): the spot under it kept, with the
	/// sound of a new one, and the screen refreshed where that changed.
	pub fn r#move(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) {
		let before = WorldSetup::world_setup(cx, id).hovered;
		let spot = WorldSetup::spot_at(cx, id, x, y);
		let w = WorldSetup::world_setup_mut(cx, id);
		w.hovered = spot as i32;
		if spot == 0xff {
			w.hovered = -1;
		}
		let hovered = w.hovered;
		if hovered == before {
			return;
		}
		dispatch::redraw(cx, id);
	}

	/// A click (its vtable's 0x74): a world size's or the barbarians'
	/// choice with one sound, the others with another; a random climate,
	/// temperature or age makes the other two random, and a chosen one
	/// after a random one makes them the middle.
	pub fn left_up(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) {
		type S = WorldSetup;
		let spot = WorldSetup::spot_at(cx, id, x, y) as i32;
		WorldSetup::world_setup_mut(cx, id).hovered = spot;
		let sound = |cx: &mut UiCx<'_>, s: u32| {
			play_civ_sound(&mut cx.rules(), s);
		};
		if spot == S::SPOT_SIZE_UP || spot == S::SPOT_SIZE_DOWN {
			Self::scroll_sizes(cx, id, if spot == S::SPOT_SIZE_UP { -1 } else { 1 });
			return;
		}
		if spot < S::SPOT_BARBARIANS || spot == S::SPOT_SIZE_RANDOM {
			let count = cx.gs.scenario.size_choices();
			let w = Self::world_setup_mut(cx, id);
			w.world_size = if spot == S::SPOT_SIZE_RANDOM || spot == count {
				WorldSize::RANDOM
			} else {
				WorldSize::choice(w.first_size + spot)
			};
			sound(cx, SOUND_SIZE);
		} else if spot < S::SPOT_LANDMASS {
			WorldSetup::world_setup_mut(cx, id).barbarian_activity = spot - S::SPOT_BARBARIANS;
			sound(cx, SOUND_SIZE);
		} else if spot < S::SPOT_CLIMATE {
			sound(cx, SOUND_WORLD);
			let w = WorldSetup::world_setup_mut(cx, id);
			if w.hovered == S::SPOT_LANDMASS_RANDOM {
				w.landmass = S::RANDOM_CHOICE;
				w.ocean_coverage = S::RANDOM_CHOICE;
			} else {
				// The nine by water across and landmass down, the
				// landmass's rows from the largest.
				let n = w.hovered - S::SPOT_LANDMASS;
				w.ocean_coverage = n % 3;
				w.landmass = n / 3;
				if n / 3 != S::RANDOM_CHOICE {
					w.landmass = 2 - n / 3;
				}
			}
		} else if spot < S::SPOT_TEMPERATURE {
			let chosen = spot - S::SPOT_CLIMATE;
			let w = WorldSetup::world_setup_mut(cx, id);
			if chosen == S::RANDOM_CHOICE {
				if w.aridity != S::RANDOM_CHOICE {
					w.temperature = S::RANDOM_CHOICE;
					w.age = S::RANDOM_CHOICE;
				}
			} else if w.aridity == S::RANDOM_CHOICE {
				w.temperature = 1;
				w.age = 1;
			}
			w.aridity = chosen;
			sound(cx, SOUND_WORLD);
		} else if spot < S::SPOT_AGE {
			let w = WorldSetup::world_setup_mut(cx, id);
			if w.temperature == S::RANDOM_CHOICE {
				w.aridity = 1;
				w.age = 1;
			}
			w.temperature = spot - S::SPOT_TEMPERATURE;
			sound(cx, SOUND_WORLD);
			let w = WorldSetup::world_setup_mut(cx, id);
			if w.temperature != S::RANDOM_CHOICE {
				w.temperature = 2 - w.temperature;
			}
		} else if spot < S::SPOT_END {
			let w = WorldSetup::world_setup_mut(cx, id);
			if w.age == S::RANDOM_CHOICE {
				w.aridity = 1;
				w.temperature = 1;
			}
			w.age = spot - S::SPOT_AGE;
			sound(cx, SOUND_WORLD);
		} else {
			WorldSetup::world_setup_mut(cx, id).hovered = -1;
		}
		dispatch::redraw(cx, id);
	}

	/// A key (its vtable's 0x8c): Return accepts (0) and Escape cancels
	/// (-1), each with its sound, closing the screen. 1.
	pub fn on_key(cx: &mut UiCx<'_>, id: WindowId, key: i32) -> u32 {
		if key == KEY_RETURN {
			WorldSetup::finish(cx, id, 0, SOUND_ACCEPT);
		} else if key == KEY_ESCAPE {
			WorldSetup::finish(cx, id, -1, SOUND_CANCEL);
		}
		1
	}

	/// A button (its vtable's 0xd4): Continue (0) accepts and Back (-1)
	/// cancels, as the keys do.
	pub fn command(cx: &mut UiCx<'_>, id: WindowId, button: i32) {
		if button == -1 {
			WorldSetup::finish(cx, id, -1, SOUND_CANCEL);
		} else if button == 0 {
			WorldSetup::finish(cx, id, 0, SOUND_ACCEPT);
		}
	}
}

impl PlayerSetup {
	fn player_setup<'a>(cx: &'a UiCx<'_>, id: WindowId) -> &'a PlayerSetup {
		cx.ui.windows.part::<PlayerSetup>(id)
	}

	fn player_setup_mut<'a>(cx: &'a mut UiCx<'_>, id: WindowId) -> &'a mut PlayerSetup {
		cx.ui.windows.part_mut::<PlayerSetup>(id)
	}

	/// The player setup screen's art (0x005819d0): the pictures of
	/// art\playersetup cut (the background, by whose size the window is put
	/// in the middle of the screen, and nothing more where that fails; the
	/// leader's frame, the custom leader's button, and the Civilopedia's
	/// description box), its fonts and surfaces; its choices from the new
	/// game's settings (the civilization the last game's actual one for a
	/// new game, `new_game`, or random where it is none or not playable;
	/// the rules masked; the game's flags' low 18 bits set), the
	/// civilizations listed; its Continue, Back, Description and Game
	/// Limits buttons; a scenario's human leader [guess] and turn limit;
	/// and the chosen civilization's leader animated.
	pub fn init(cx: &mut UiCx<'_>, id: WindowId, new_game: u8) {
		// The pictures' surface and the window's rectangle, where the
		// original's frame has them.
		let mut surface = Buffer::new(cx);
		PlayerSetup::load_art_on(cx, id, new_game, &mut surface);
		surface.destruct(cx);
	}

	fn load_art_on(cx: &mut UiCx<'_>, id: WindowId, new_game: u8, surface: &mut Buffer) {
		let (screen_w, screen_h) = screen_size(cx);
		surface.init(cx, screen_w as u32, screen_h as u32, 0, 1, 0);
		let read = |cx: &mut UiCx<'_>, surface: &mut Buffer, name: &[u8]| {
			let path = Art::resolve(cx, name);
			surface.load_pcx(cx, &path, None, 0, 0x100, 1);
		};
		let cut = |cx: &mut UiCx<'_>,
		           surface: &mut Buffer,
		           sprite: SpriteRef,
		           x: i32,
		           y: i32,
		           w: i32,
		           h: i32| {
			copy_from(cx, sprite, surface, x, y, w, h, 1, 1);
		};
		let whole = |cx: &mut UiCx<'_>, surface: &mut Buffer, sprite: SpriteRef| {
			let (w, h) = image_size(cx, surface);
			cut(cx, surface, sprite, 0, 0, w, h);
		};
		// The background, by whose size the window is put in the middle of
		// the screen (nothing more where that fails).
		read(cx, surface, STR_PLAYER_SETUP_BACKGROUND);
		let background = PlayerSetup::player_setup(cx, id).background.0;
		whole(cx, surface, background);
		let (bw, bh) = sprite_size(cx, background);
		let left = (screen_w - bw) / 2;
		let top = (screen_h - bh) / 2;
		let mut rect = UiRect {
			left,
			top,
			right: bw + left,
			bottom: bh + top,
		};
		if GraphicWindow::set_rect(cx, id, Some(&mut rect), None, 0, None, None, None) != 0 {
			return;
		}
		// The leader's frame, the description box's three parts and the
		// custom leader's button's three.
		read(cx, surface, STR_PLAYER_SETUP_LEADER);
		let frame = PlayerSetup::player_setup(cx, id).leader_frame.0;
		whole(cx, surface, frame);
		read(cx, surface, STR_CIVILOPEDIA_DESCRIPTION_BOX);
		let boxes = PlayerSetup::player_setup(cx, id).description_box;
		for k in 0..3 {
			cut(
				cx,
				surface,
				boxes[k as usize].0,
				1 + 0x67 * k,
				1,
				0x66,
				0x11,
			);
		}
		read(cx, surface, STR_PLAYER_SETUP_CUSTOM_LEADER);
		let buttons = PlayerSetup::player_setup(cx, id).custom_leader_buttons;
		for k in 0..3 {
			cut(
				cx,
				surface,
				buttons[k as usize].0,
				1 + 0xc5 * k,
				1,
				0xc4,
				0x5a,
			);
		}
		surface.close(cx.es);
		let fonts = [
			font_get(cx, 0x18, 0),
			font_get(cx, 0x10, 0),
			font_get(cx, 0xe, 0),
		];
		let player_setup = PlayerSetup::player_setup_mut(cx, id);
		player_setup.title_font = fonts[0];
		player_setup.heading_font = fonts[1];
		player_setup.text_font = fonts[2];
		let hit_map = player_setup.hit_map.0;
		make_hit_map(cx, hit_map);
		// The choices from the new game's settings: the difficulty, the
		// player's civilization (the last game's actual one for a new game;
		// the scenario's count, its random, where it is none or not
		// playable), the aggression, the rules (masked by those the screen
		// offers [guess]), the turn limit and the victory conditions.
		let settings = &cx.gs.new_game;
		let difficulty = settings.difficulty;
		let mut civilization = if new_game != 0 {
			settings.final_civs[0]
		} else {
			settings.factions[0]
		};
		let aggression = settings.aggression;
		let civs = cx.gs.scenario.civilization_count;
		if civilization <= 0
			|| civilization > civs
			|| !cx.gs.scenario.game_setup.is_playable(civilization)
		{
			civilization = cx.gs.scenario.civilization_count;
		}
		cx.gs.new_game.rules &= !0x20000;
		let settings = &cx.gs.new_game;
		let victory = [
			settings.victory_point_limit,
			settings.cities_to_eliminate,
			settings.one_city_culture,
			settings.all_cities_culture,
			settings.domination_terrain,
			settings.domination_population,
			settings.points_wonders,
			settings.points_kills,
			settings.points_advances,
			settings.points_cities,
			settings.points_locations,
			settings.points_princess,
			settings.gold_for_capture,
		];
		let (rules, turn_limit) = (settings.rules, settings.turn_limit);
		let player_setup = PlayerSetup::player_setup_mut(cx, id);
		player_setup.difficulty = difficulty;
		player_setup.civilization = civilization;
		player_setup.aggression = aggression;
		player_setup.rules = rules;
		player_setup.turn_limit = turn_limit;
		player_setup.victory = victory;
		cx.gs.game.flags |= 0x3ffff;
		let leader_surface = PlayerSetup::player_setup(cx, id).leader_surface.0;
		cx.with_surface(SurfaceAt::Engine(leader_surface), |calls, s| {
			s.init(calls, 0xc8, 0xf0, 0, 1, 0)
		});
		PlayerSetup::init_opponents(cx, id, new_game);
		// Its Continue and Back buttons, their tooltips through temp_str.
		let button = |cx: &mut UiCx<'_>,
		              control: WindowId,
		              button_id: i32,
		              x: i32,
		              pictures: [SpriteRef; 3],
		              ok: bool,
		              tip: u32| {
			cx.es.temp_str.data_mut()[0] = 0;
			let player_setup = PlayerSetup::player_setup_mut(cx, id);
			let tooltip = if ok {
				&mut player_setup.ok_tip
			} else {
				&mut player_setup.back_tip
			};
			tooltip.data_mut()[0] = 0;
			let text = label(cx, tip);
			cx.es.temp_str.assign(cstr::view(&text));
			let temp = cx.es.temp_str.view().to_vec();
			let player_setup = PlayerSetup::player_setup_mut(cx, id);
			let tooltip = if ok {
				&mut player_setup.ok_tip
			} else {
				&mut player_setup.back_tip
			};
			tooltip.assign(&temp);
			let tip = tooltip.view().to_vec();
			setup_button(cx, id, control, button_id, x, pictures, &tip);
			cx.ui
				.windows
				.part_mut::<FlatButton>(control)
				.tooltip_delay_ms = 0;
			dispatch::hide(cx, control);
		};
		let p = PlayerSetup::player_setup(cx, id);
		let (ok, back, description, limits) = (
			p.ok_button.id,
			p.back_button.id,
			p.description_button.id,
			p.limits_button.id,
		);
		let sprites = cx.ui.ok_button_sprites;
		button(
			cx,
			ok,
			0,
			0x3c0,
			sprites,
			true,
			civ3_game::labels::CONTINUE_LABEL,
		);
		let sprites = cx.ui.close_button_sprites;
		button(cx, back, -1, 0x3de, sprites, false, civ3_game::labels::BACK);
		// Its two text buttons on the description box's parts, centred at
		// 0x202: Description and Game Limits (label 0x8c).
		let text_button =
			|cx: &mut UiCx<'_>, control: WindowId, button_id: i32, y: i32, text: u32| {
				let boxes = PlayerSetup::player_setup(cx, id)
					.description_box
					.map(|sprite| sprite.0);
				let (w, h) = sprite_size(cx, boxes[0]);
				let text = label(cx, text);
				FlatButton::create_button(
					cx,
					control,
					Some(&text),
					button_id,
					0x202 - w / 2,
					y,
					w,
					h,
					Some(id),
					0,
				);
				let b = cx.ui.windows.part_mut::<FlatButton>(control);
				for k in 0..3 {
					b.images[k] = Some(boxes[k]);
				}
				let main_font = font_get(cx, 0xe, 0);
				let es: &civ3_engine::state::EngineState = cx.es;
				cx.ui
					.windows
					.part_mut::<GraphicWindow>(control)
					.surface
					.set_font(es, main_font, None, None, None);
				dispatch::redraw(cx, control);
				dispatch::hide(cx, control);
			};
		text_button(cx, description, 1, 0x181, civ3_game::labels::DESCRIPTION);
		text_button(cx, limits, 2, 0x1a9, 0x8c);
		// The scenario's civilizations made anew.
		let player_setup = PlayerSetup::player_setup_mut(cx, id);
		player_setup.free_civs = None;
		player_setup.fixed_players = 0;
		// A scenario's human leader [guess], where it has leaders: its name
		// and gender where it has its own, its civilization unless any (-2).
		let leader = cx.gs.scenario.first_human_player;
		if cx.gs.scenario.leader_count > 0 && leader > -1 {
			PlayerSetup::make_civ_list(cx, id);
			let lead = records::record(cx.gs.scenario.leaders.as_deref(), leader).clone();
			if lead.custom_civ_data != 0 {
				let custom = &mut PlayerSetup::player_setup_mut(cx, id).custom_leader;
				custom.leader_name.assign_truncated(lead.name.view());
				custom.gender = lead.gender;
			}
			PlayerSetup::count_civs(cx, id);
			if lead.difficulty != -2 {
				PlayerSetup::player_setup_mut(cx, id).difficulty = lead.difficulty;
			}
		}
		let setup = &cx.gs.scenario.game_setup;
		if setup.use_time_limit as u32 != 0 {
			let limit = setup.turn_limit;
			PlayerSetup::player_setup_mut(cx, id).turn_limit = limit;
		}
		PlayerSetup::setup_scenario_game_rules(cx, id);
		// The chosen civilization's leader, animated, but for random (the
		// count).
		let civilization = PlayerSetup::player_setup(cx, id).civilization;
		if civilization < cx.gs.scenario.civilization_count {
			PlayerSetup::player_setup_mut(cx, id).leader_time = civ3_core::timer::milliseconds();
			let (era, mood) = (
				cx.ui.player_setup_leader_era,
				cx.ui.player_setup_leader_mood,
			);
			let mut art = PlayerSetup::player_setup(cx, id).leader.clone();
			art.init(cx, civilization, true, era);
			art.reset();
			art.set_happy_percent(mood);
			PlayerSetup::player_setup_mut(cx, id).leader = art;
		}
		PlayerSetup::init_opponent_combo_boxes(cx, id);
	}
}

/// The interface's art loaded as the title screen first shows
/// (0x0054b180): the popups' background hook set, then each picture whose
/// path (as the scenario resolves it) differs from the one it last read:
/// the popups' and menus' background (a surface the popups take), the
/// title's background, its three buttons and their alpha, the OK and close
/// buttons' states (and the popups' table of them), the check boxes'
/// states; the controls' styles and sizes [guess]; the popups' own art
/// (load_box_sprites); and the combo boxes' top bar and buttons. A failed
/// read of the background or a combo box's picture ends it.
pub fn load_interface(cx: &mut UiCx<'_>) {
	// The pictures' surface and the combo boxes' three sprites, where the
	// original's frame has them.
	let mut surface = Buffer::new(cx);
	title_load_art_on(cx, &mut surface);
	surface.destruct(cx);
}

/// The paths the title's art keeps of the pictures it read last.
#[derive(Clone, Copy)]
enum Loaded {
	PopupBackground,
	TitleBackground,
	TitleButtons,
	TitleAlpha,
	OkCloseStates,
	CheckBoxes,
	ComboTopbar,
	ComboButtons,
}

fn loaded_path<'a>(cx: &'a mut UiCx<'_>, loaded: Loaded) -> &'a mut FixedString<0x104> {
	let ui = &mut *cx.ui;
	match loaded {
		Loaded::PopupBackground => &mut ui.loaded_popup_background,
		Loaded::TitleBackground => &mut ui.loaded_title_background,
		Loaded::TitleButtons => &mut ui.loaded_title_buttons,
		Loaded::TitleAlpha => &mut ui.loaded_title_alpha,
		Loaded::OkCloseStates => &mut ui.loaded_ok_close_states,
		Loaded::CheckBoxes => &mut ui.loaded_check_boxes,
		Loaded::ComboTopbar => &mut ui.loaded_combo_topbar,
		Loaded::ComboButtons => &mut ui.loaded_combo_buttons,
	}
}

/// A picture's path, where the scenario resolves it to another than the
/// one kept at `loaded` (kept there anew), else none.
fn changed(cx: &mut UiCx<'_>, name: &[u8], loaded: Loaded) -> Option<Vec<u8>> {
	let path = Art::resolve(cx, name);
	let kept = loaded_path(cx, loaded);
	if same_ignoring_case(cstr::view(&path), kept.view()) {
		return None;
	}
	kept.assign(cstr::view(&path));
	Some(path)
}

fn title_load_art_on(cx: &mut UiCx<'_>, surface: &mut Buffer) {
	cx.ui.popup_background_hook = Some(BackgroundHook::PopupPaintBackground);
	let read = |cx: &mut UiCx<'_>, into: &mut Buffer, path: &[u8]| {
		into.load_pcx(cx, path, None, 0, 0x100, 2)
	};
	let cut = |cx: &mut UiCx<'_>,
	           surface: &Buffer,
	           sprite: SpriteRef,
	           x: i32,
	           y: i32,
	           w: i32,
	           h: i32,
	           flag: u32| {
		cut_from(cx, sprite, surface, x, y, w, h, 1, flag);
	};
	// The popups' and menus' background, a surface of its own that the
	// popups take (a failed read ends it all).
	if let Some(path) = changed(cx, STR_POPUP_BACKGROUND, Loaded::PopupBackground) {
		let background = cx.ui.popup_background_surface;
		let mut lent = std::mem::take(&mut cx.es.surfaces[background]);
		let failed = read(cx, &mut lent, &path);
		cx.es.surfaces[background] = lent;
		if failed != 0 {
			return;
		}
		cx.ui.popup_backgrounds[0] = Some(SurfaceAt::Engine(background));
	}
	// The title's background, whole.
	if let Some(path) = changed(cx, STR_TITLE_BACKGROUND, Loaded::TitleBackground) {
		read(cx, surface, &path);
		let (w, h) = image_size(cx, surface);
		let title = cx.ui.title_background_sprite;
		cut(cx, surface, title, 0, 0, w, h, 0);
		surface.close(cx.es);
	}
	// Its three buttons, side by side, and their alpha.
	if let Some(path) = changed(cx, STR_TITLE_BUTTONS, Loaded::TitleButtons) {
		read(cx, surface, &path);
		for k in 0..3 {
			let (w, _) = image_size(cx, surface);
			let button = cx.ui.title_button_sprites[k as usize];
			cut(cx, surface, button, w / 3 * k, 0, 0x27, 0x27, 0);
		}
		surface.close(cx.es);
	}
	if let Some(path) = changed(cx, STR_TITLE_ALPHA, Loaded::TitleAlpha) {
		read(cx, surface, &path);
		let alpha = cx.ui.title_button_sprites[3];
		cut(cx, surface, alpha, 0, 0, 0x26, 0x26, 0);
		surface.close(cx.es);
	}
	// The popups' and the buttons' first row of art, the states' fills,
	// from the control styles.
	let styles = cx.ui.control_styles;
	for art in [&mut cx.ui.popup_button_art, &mut cx.es.button_art] {
		art.state_fills[1] = Some(styles[1]);
		art.state_fills[2] = Some(styles[2]);
		art.state_fills[0] = Some(styles[0]);
	}
	let metrics = &mut cx.ui.control_metrics;
	metrics.after_title_height[0] = 0x23;
	metrics.before_title_height[0] = 0x23;
	metrics.title_height = 0x23;
	cx.ui.window_frame_settings.title_height = 0x23;
	let metrics = &mut cx.ui.control_metrics;
	metrics.after_title_height[2] = 0xa;
	metrics.after_title_height[1] = 0xa;
	metrics.before_title_height[2] = 0xa;
	metrics.before_title_height[1] = 0xa;
	// The OK and close buttons' three states each, which the popups' table
	// of their images takes.
	if let Some(path) = changed(cx, STR_OK_CLOSE_STATES, Loaded::OkCloseStates) {
		if read(cx, surface, &path) == 0 {
			let (ok, close) = (cx.ui.ok_button_sprites, cx.ui.close_button_sprites);
			let mut k = 0;
			let mut x = 1;
			while x < 0x6d {
				cut(cx, surface, ok[k], x, 1, 0x14, 0x14, 1);
				cut(cx, surface, close[k], x + 0x14, 1, 0x10, 0x14, 1);
				x += 0x24;
				k += 1;
			}
			for k in 0..3 {
				cx.ui.popup_button_images[0][k] = Some(ok[k]);
				cx.ui.popup_button_images[1][k] = Some(close[k]);
			}
		}
		surface.close(cx.es);
	}
	// The check boxes' three states.
	if let Some(path) = changed(cx, STR_CHECK_BOXES, Loaded::CheckBoxes) {
		read(cx, surface, &path);
		let boxes = cx.ui.check_box_sprites;
		for k in 0..3 {
			cut(cx, surface, boxes[k], 1 + 0x10 * k as i32, 1, 0x10, 0x10, 1);
		}
		for k in 0..3 {
			cx.ui.check_box_images[k] = Some(boxes[k]);
		}
		surface.close(cx.es);
	}
	load_box_sprites(cx);
	// The combo boxes' top bar and buttons, three sprites each made on the
	// heap and handed over (a failed read ends it all).
	let combo = |cx: &mut UiCx<'_>,
	             surface: &mut Buffer,
	             name: &[u8],
	             loaded: Loaded,
	             at: fn(i32, i32) -> [i32; 4],
	             take: fn(&mut UiCx<'_>, &[Option<SpriteRef>; 3])| {
		let Some(path) = changed(cx, name, loaded) else {
			return true;
		};
		if read(cx, surface, &path) != 0 {
			return false;
		}
		let (_, h) = image_size(cx, surface);
		let mut parts = [None; 3];
		for k in 0..3 {
			let sprite = cx.es.sprites.insert(Sprite::new());
			parts[k] = Some(sprite);
			let [x, y, w, sh] = at(k as i32, h);
			cut(cx, surface, sprite, x, y, w, sh, 1);
		}
		take(cx, &parts);
		surface.close(cx.es);
		true
	};
	if !combo(
		cx,
		surface,
		STR_COMBO_TOPBAR,
		Loaded::ComboTopbar,
		|k, h| [1 + 0x55 * k, 0, 0x54, h],
		combo_set_default_top_bar_sprites,
	) {
		return;
	}
	combo(
		cx,
		surface,
		STR_COMBO_BUTTONS,
		Loaded::ComboButtons,
		|k, _| [1 + 0x14 * k, 1, 0x13, 0x14],
		combo_set_default_button_sprites,
	);
}

/// A new game from the main menu (0x0054ea40), of `mode` (0 a new game,
/// 1, 3 a scenario's, 2 a quick start): the first two, and a scenario
/// without its own world (the scenario's 0x84c), run the world setup
/// screen, and again each time the setup (game_set_up) is cancelled; the
/// others clamp the new game's settings into the map's world, a random
/// world size (5) drawn from rand. Whether it was cancelled (the world
/// setup, or the setup without the screen).
pub fn map_menu(cx: &mut UiCx<'_>, mode: i32) -> bool {
	// The world setup screen's slot, where the original's frame has it:
	// each pass makes the screen over what the last one left there.
	let mut slot: Option<WindowId> = None;
	let cancelled = main_menu_new_game_in(cx, mode, &mut slot);
	if let Some(screen) = slot {
		cx.ui.windows.free(cx.es, screen);
	}
	cancelled
}

fn main_menu_new_game_in(cx: &mut UiCx<'_>, mode: i32, slot: &mut Option<WindowId>) -> bool {
	// Translate Random from the shared preferences only once. After Back,
	// the same number can be a civilization chosen in this scenario.
	let roster_size = cx.gs.scenario.civilization_count;
	if mode == 3 && roster_size > GameRace::LEGACY_LIMIT {
		for civ in &mut cx.gs.new_game.factions {
			if *civ == GameRace::LEGACY_LIMIT {
				*civ = roster_size;
			}
		}
	}
	let interactive =
		mode == 1 || mode == 0 || (mode == 3 && cx.gs.scenario.sections_loaded[1] == 0);
	loop {
		if interactive {
			let screen = *slot.get_or_insert_with(|| cx.ui.windows.make::<WorldSetup>(cx.es).id);
			WorldSetup::construct(cx, screen);
			let result = WorldSetup::show(cx, screen, u8::from(mode == 0));
			WorldSetup::destruct(cx, screen);
			if result == -1 {
				if cx.gs.new_game.world_size > WorldSize::RANDOM {
					cx.gs.new_game.world_size = WorldSize::LEGACY_COUNT - 1;
				}
				return true;
			}
		} else {
			let settings = cx.gs.new_game.clone();
			let size = if mode == 3 && cx.gs.scenario.size_choices() > WorldSize::LEGACY_COUNT {
				cx.gs.scenario.map.world.world_size
			} else {
				selected_size(cx, settings.world_size)
			};
			let world = &mut cx.gs.scenario.map.world;
			world.aridity = settings.aridity.clamp(0, 3);
			world.chosen_barbarian_activity = settings.barbarian_activity.clamp(-1, 4);
			world.landmass = settings.landmass.clamp(0, 3);
			world.ocean_coverage = settings.ocean_coverage.clamp(0, 4);
			world.temperature = settings.temperature.clamp(0, 3);
			world.age = settings.age.clamp(0, 3);
			world.world_size = size;
		}
		if civ3_game::new_game::config_game(&mut cx.rules(), mode) == 0 {
			return false;
		}
		if !interactive {
			return true;
		}
	}
}

impl CampaignRecordWindow {
	/// Whether the Conquests screen's choice can be played: its scenario's
	/// file (campaign_path, at its 0x1aa8) opens for reading.
	pub fn chosen(cx: &mut UiCx<'_>, id: WindowId) -> bool {
		let path = cx.ui.windows.part::<CampaignRecordWindow>(id).next_path;
		let Some(file) = fopen(path.view(), STR_RB.get()) else {
			return false;
		};
		fclose(file);
		true
	}
}

/// Draws version_line at the screen's bottom left, as the title screen and
/// the main menu show it.
pub fn draw_version_line(cx: &mut UiCx<'_>, surface: SurfaceAt) {
	let len = format_version_line(cx);
	// Kept inside the host's safe area, where an iPad's rounded corner and
	// home indicator would otherwise clip the original's bottom-left corner.
	let safe = civ3_window::display::safe_area();
	let font = cx.ui.font_table.get(0xc, 0);
	let line = cx.ui.version_line.view().to_vec();
	Buffer::draw_text_at(
		cx,
		surface,
		font,
		&line,
		(safe.left + 1) as u32,
		(safe.bottom - 0xd) as u32,
		len,
	);
}

/// Appends the optional remark and build details to the game's version
/// and returns the length of the resulting line.
pub fn format_version_line(cx: &mut UiCx<'_>) -> i32 {
	const CAP: usize = 0x100;
	let mut line = [0u8; CAP];
	let mut len = 0usize;
	let append = |line: &mut [u8; CAP], len: &mut usize, text: &[u8]| {
		if *len >= CAP - 1 || text.is_empty() {
			return;
		}
		let n = text.len().min(CAP - 1 - *len);
		line[*len..*len + n].copy_from_slice(&text[..n]);
		*len += n;
		line[*len] = 0;
	};
	let version = cx.ui.version_text.view().to_vec();
	append(&mut line, &mut len, &version);
	if !cx.ui.version_remark.is_empty() {
		append(&mut line, &mut len, STR_DASH);
		let remark = cx.ui.version_remark.view().to_vec();
		append(&mut line, &mut len, &remark);
	}
	let suffix = civ3_core::version::title_suffix();
	if !suffix.is_empty() {
		while len > 0 && line[len - 1] == b' ' {
			len -= 1;
			line[len] = 0;
		}
		append(&mut line, &mut len, suffix.as_bytes());
	}
	cx.ui.version_line.data_mut()[..=len].copy_from_slice(&line[..=len]);
	len as i32
}

/// The menu's choice and the network game's: the music's and the
/// effects' volumes, each its setting's share of the main one's (of 127).
fn volumes(cx: &mut UiCx<'_>) {
	let main =
		f64::from(prefs::read_int(&mut cx.rules(), STR_MAIN_VOLUME, 0x7f, 0)) * (1.0 / 127.0);
	let music = prefs::read_int(&mut cx.rules(), STR_MUSIC_VOLUME, 0x7f, 0);
	SoundDevice::mixer_set_volume(
		cx.es,
		SoundDevicePlace::Wave,
		0,
		ftol(f64::from(music) * main) as u32,
	);
	let effects = prefs::read_int(&mut cx.rules(), STR_SFX_VOLUME, 0x7f, 0);
	SoundDevice::mixer_set_volume(
		cx.es,
		SoundDevicePlace::Wave,
		1,
		ftol(f64::from(effects) * main) as u32,
	);
}

fn playing(cx: &mut UiCx<'_>, sound: civ3_engine::audio::SoundRef) -> bool {
	SoundProxy::wave_is_playing(cx.es, sound) != 0
}

fn fade(cx: &mut UiCx<'_>, sound: civ3_engine::audio::SoundRef, ms: u32) {
	SoundProxy::fade_out(cx.es, sound, ms);
}

/// The main menu (0x0054f5d0), from the start of the game: the volumes
/// from the preferences, the version and its remark (Text\version.txt),
/// the labels; then until a game starts or the game quits: the title drawn
/// (its background, the version, the copyright), the choice (a quick
/// start where `quick`, the network's where a game is being joined, else
/// the menu's; none or 10 quits, 1) kept as the setup's top menu, the
/// screens' state reset [guess], and the choice run: a new game (0), one of
/// the default rules asked first (1, the GrandChoice preference), a quick
/// start (2), a saved game (3), a scenario (4, 5), the conquests (6), the
/// preferences (7), a network game (8: its type, the session or lobby, or
/// a hotseat or e-mail game's names) and the credits (9). It returns the
/// game's quit code.
pub fn top_menu(cx: &mut UiCx<'_>, quick: u8) -> i32 {
	// The popup of the choice of the default rules, where the original's
	// frame has it: made over what its last showing left in its slot.
	let mut rules_popup: Option<WindowId> = None;
	// The text reader of the original's frame, which nothing reads.
	let mut reader = TextReader::new();
	let result = game_start_in(cx, quick, &mut rules_popup);
	reader.destruct();
	if let Some(popup) = rules_popup {
		cx.ui.windows.free(cx.es, popup);
	}
	result
}

fn game_start_in(cx: &mut UiCx<'_>, quick: u8, rules_popup: &mut Option<WindowId>) -> i32 {
	let none: u32 = !0;
	let mut game_name = FixedString::<0x104>::new();
	let mut player_name = FixedString::<0x104>::new();
	let mut fallback = FixedString::<0x104>::new();
	let prefs_int = |cx: &mut UiCx<'_>, key: &[u8], fallback: i32| {
		prefs::read_int(&mut cx.rules(), key, fallback, 0)
	};
	let grand = prefs_int(cx, STR_GRAND_CHOICE, 0) == 0xd5b;
	let form = crate::popup::popup::popup_form(cx);
	let screen = cx.ui.console.id;
	GraphicWindow::fill(cx, screen, 0x80000000);
	prefs::read_setup(&mut cx.rules(), 0);
	volumes(cx);
	ReplaySystem::clear_list(cx.gs);
	cx.ui.list_part_image_defaults.flags &= !4;
	ui_styles_init(cx);
	// The version ("%d.%02d%c") and the remark of Text\version.txt.
	let version = sprintf(
		STR_VERSION_NUMBER,
		&[
			Arg::from(*VERSION_MAJOR.get()),
			Arg::from(VERSION_MINOR),
			Arg::from(i32::from(*VERSION_LETTER.get() as i8)),
		],
	);
	cx.ui.version_text.assign(&version);
	let version_file = Art::resolve(cx, STR_VERSION_TXT);
	if !text_open(cx.es, Some(&version_file), Some(STR_REMARK)) && text_read_line(cx.es).is_some() {
		let field = text_read_field(cx.es)
			.map(<[u8]>::to_vec)
			.unwrap_or_default();
		civ3_io::cp1252::copy_bounded(cx.ui.version_remark.data_mut(), &field);
	}
	Scenario::reset(&mut cx.rules());
	init_new_labels(&mut cx.rules());
	let surface = SurfaceAt::Form(screen);
	let (music, credits_track) = (cx.gs.menu_music, cx.gs.credits_music);
	'menu: loop {
		cx.ui.windows.part_mut::<Console>(screen).loading = 0;
		close_popups(cx, false);
		prefs::read_setup(&mut cx.rules(), 0);
		if cx.gs.new_game.top_menu == 0 && cx.gs.new_game.seed == 0 {
			cx.gs.new_game.top_menu = 1;
		}
		// The title: its background, the version and remark at the bottom
		// left, and the copyright's four lines under the middle.
		let title = cx.ui.title_background_sprite;
		cx.gs.game.is_offline_mp = 0;
		cx.gs.game.is_pbem = 0;
		let (screen_w, screen_h) = screen_size(cx);
		let (title_w, title_h) = sprite_size(cx, title);
		draw_sprite(
			cx,
			title,
			surface,
			((screen_w - title_w) / 2) as u32,
			((screen_h - title_h) / 2) as u32,
			None,
		);
		// White and black, RGB555's: the original asks `JGLSys::screen_mask`
		// (slot 0xb4) for each, which answers 0.
		let style =
			|cx: &mut UiCx<'_>, colour: u32| surface.get(cx).set_text_color(colour, none, 2, 2);
		style(cx, 0x80007fff);
		draw_version_line(cx, surface);
		style(cx, 0x80007fff);
		let x = (screen_w - title_w) / 2;
		let mut y = (screen_h - title_h) / 2 + 0x2c3;
		for line in [
			civ3_game::labels::COPYRIGHT_1,
			civ3_game::labels::COPYRIGHT_2,
			civ3_game::labels::COPYRIGHT_3,
			civ3_game::labels::COPYRIGHT_4,
		] {
			let font = cx.ui.font_table.get(0xa, 0);
			let text = label(cx, line);
			y = Buffer::draw_text_lines(cx, surface, font, &text, x, y, 0x400) as i32;
		}
		style(cx, 0x80000000);
		GraphicWindow::blit(cx, screen);
		// The choice: a quick start where asked (2), a game being joined
		// [guess] (8), else the menu's.
		let choice;
		if quick != 0 {
			choice = 2;
			cx.ui.keys_off = 0;
		} else if cx.ui.net.mp_join_pending != 0 {
			choice = 8;
			cx.ui.keys_off = 0;
		} else {
			cx.ui.main_menu_choice = none as i32;
			cx.ui.main_menu_shown = 1;
			cx.ui.keys_off = 0;
			if cx.gs.new_game.preferences & Game::MUSIC_ON != 0 {
				if playing(cx, credits_track) {
					fade(cx, credits_track, 0x7d0);
				}
				apply_mixer_volumes(&mut cx.rules());
				SoundProxy::wave_play(cx.es, music);
			}
			main_menu_choose(cx);
			choice = cx.ui.main_menu_choice;
			cx.ui.main_menu_shown = 0;
			if choice < 0 || choice == 10 {
				return 1;
			}
		}
		if choice == 8 && !civ3_net::AVAILABLE {
			BasePopup::clear_choices(cx, form, 0, 0);
			BasePopup::set_title(cx, form, Some(b"Multiplayer"));
			BasePopup::add_text(
				cx,
				form,
				Some(b"^Multiplayer is unavailable in the browser."),
				false,
			);
			BasePopup::exec(cx, form, 0, None);
			continue;
		}
		cx.gs.new_game.top_menu = choice;
		prefs::write_setup(&mut cx.rules());
		let ids = (
			cx.ui.domestic_advisor.id,
			cx.ui.trade_advisor.id,
			cx.ui.military_advisor.id,
			cx.ui.foreign_advisor.id,
			cx.ui.culture_advisor.id,
		);
		DomesticAdvisor::reset_for_game(cx, ids.0);
		TradeAdvisor::reset_for_game(cx, ids.1);
		MilitaryAdvisor::reset_for_game(cx, ids.2);
		ForeignAdvisor::reset_for_game(cx, ids.3);
		CultureAdvisor::reset_for_game(cx, ids.4);
		Civ3Tutorial::set_active(&mut cx.rules(), false);
		let load_default = |cx: &mut UiCx<'_>, with_third: bool| {
			Scenario::load_default(&mut cx.rules(), with_third) != 0
		};
		// A scenario's choices (five words of -1) and its load.
		let load_scenario = |cx: &mut UiCx<'_>, path: Option<&[u8]>, flag: u32| {
			let choices = [-1i32; 5].map(|c| c as u32);
			Scenario::load_custom(&mut cx.rules(), path, None, &choices, flag) != 0
		};
		let mp_end = |cx: &mut UiCx<'_>| {
			Network::host_end(cx.ui, cx.gs, cx.es);
		};
		let session = cx.ui.net_setup_window.id;
		let clear_player_records = |cx: &mut UiCx<'_>| NetSetupWindow::initialize_players(cx);
		// One of the network's messages (kicked, cancelled, full, a bad
		// version) in the game's popup.
		let message = |cx: &mut UiCx<'_>, r: i32| {
			let texts = [
				STR_MP_GOT_KICKED,
				STR_MP_GAME_CANCELLED,
				STR_MP_GAME_FULL,
				STR_MP_BAD_VERSION,
			];
			let script = cx.ui.script_path.view().to_vec();
			BasePopup::form_set_text(
				cx,
				form,
				&script,
				texts[(r - 2) as usize],
				-1,
				None,
				0,
				None,
			);
			BasePopup::exec(cx, form, 0, None);
		};
		// Whether the menu shows again (the choice came back to it), or
		// ends with the game it started.
		let mut again = false;
		match choice {
			0 => again = load_default(cx, true) || map_menu(cx, 0),
			1 => {
				if grand {
					let popup = *rules_popup.get_or_insert_with(|| {
						cx.ui.windows.make::<crate::popup::GamePopup>(cx.es).id
					});
					crate::popup::GamePopup::construct(cx, popup);
					let script = cx.ui.script_path.view().to_vec();
					BasePopup::set_text_key(cx, popup, &script, STR_CHOOSE_DEFAULT, -1, None, 0);
					let r = BasePopup::exec(cx, popup, 0, None) as u32;
					cx.gs.scenario.rules_kind = if r != 0 { 2 } else { 1 };
					crate::popup::GamePopup::destruct(cx, popup);
				}
				again = load_default(cx, true) || map_menu(cx, 1);
			}
			2 => {
				cx.gs.new_game.seed = 0;
				let scenario = &cx.gs.scenario;
				let rules = scenario.rules_kind;
				let same =
					scenario.loaded != 0 && rules != 0 && scenario.default_rules_kind == rules;
				let gui = cx.ui.game_interface();
				GameInterface::begin_progress(cx, gui, if same { 0x23 } else { 0x16 }, 1, None);
				again = load_default(cx, false) || map_menu(cx, 2);
				let gui = cx.ui.game_interface();
				let progress = cx.ui.windows.part::<GameInterface>(gui).progress.id;
				if cx.ui.windows.part::<GameInterface>(gui).progress_open != 0
					|| Window::shown(cx, progress) != 0
				{
					let cursor = cx.ui.windows.part::<GameInterface>(gui).saved_cursor;
					civ3_window::input::set_cursor(cursor);
					cx.ui.windows.part_mut::<GameInterface>(gui).progress_open = 0;
				}
				GraphicWindow::close(cx, progress);
			}
			3 => {
				again = load_game_dialog(cx, None) != 0;
				if !again {
					if cx.gs.start_pending != 0 {
						input_resume(cx);
						cx.gs.game.flags = cx.gs.new_game.rules;
					}
				} else if !playing(cx, music) {
					volumes(cx);
					SoundProxy::wave_play(cx.es, music);
				}
			}
			4 => again = load_scenario(cx, None, 0) || map_menu(cx, 3),
			5 => again = load_scenario(cx, None, 1) || map_menu(cx, 3),
			6 => {
				let campaigns = cx.ui.campaign_record_window.id;
				if load_default(cx, false)
					|| CampaignRecordWindow::show(cx, campaigns, 1) as u32 != 1
					|| !CampaignRecordWindow::chosen(cx, campaigns)
				{
					again = true;
				} else {
					let path = cx
						.ui
						.windows
						.part::<CampaignRecordWindow>(campaigns)
						.next_path;
					again = load_scenario(cx, Some(path.view()), 0) || map_menu(cx, 3);
				}
			}
			7 => {
				cx.ui.main_menu_shown = 1;
				Console::preferences(cx, screen);
				cx.ui.main_menu_shown = 0;
				again = true;
			}
			8 => 'network: {
				// A network game.
				cx.ui.mp_hotseat_chosen = 0;
				cx.ui.mp_email_chosen = 0;
				cx.ui.net.mp_setup.game_rules = 0;
				if cx.ui.sound_opened == 0 && prefs_int(cx, STR_NO_SOUND, 0) != 0 {
					let graphics = cx
						.es
						.window_graphics()
						.expect("the title has the graphics object");
					let _device = cx.es.jgl_state.graphsy_objects[graphics].window_handle();
					sound_open_device(cx.es, 2);
					let system = cx.gs.sound_system;
					crate::game::audio_policy::sound_set_up(cx);
					cx.gs.sound_system = system;
					cx.ui.sound_opened = 1;
				}
				cx.ui.network_setup_reset_word = 0;
				game_type_reset(cx, true);
				NetSetupWindow::initialize(cx, session);
				clear_player_records(cx);
				cx.ui.net.host.initialize();
				crate::net::civ3_peer::initialize(cx);
				load_default(cx, false);
				cx.gs.scenario.map.civ_count = mp_setup::SLOTS as i32;
				clear_slots(&mut cx.ui.net);
				// The original initializes the session's critical section
				// here and deletes it as the network game's choice ends; the
				// host lock that stands for it needs neither.
				cx.ui.mp_lock_held = 1;
				if cx.ui.net.mp_join_pending == 0 {
					// The game's type: on the Internet or a LAN (Location 1,
					// 0), hotseat (3) or by e-mail (4).
					let script = cx.ui.script_path.view().to_vec();
					BasePopup::form_set_text(
						cx,
						form,
						&script,
						STR_MP_CHOOSE_GAMETYPE,
						-1,
						None,
						0x40,
						None,
					);
					let r = BasePopup::exec(cx, form, 0, None);
					if !(0..=3).contains(&r) {
						if cx.gs.quit_game != 0 {
							return cx.gs.quit_game;
						}
						continue 'menu;
					}
					let location: i32 = match r {
						0 => 1,
						1 => 0,
						_ => -1,
					};
					if r == 2 {
						cx.ui.mp_hotseat_chosen = 1;
						cx.ui.net.mp_setup.game_type = mp_setup::HOTSEAT;
					} else if r == 3 {
						cx.ui.mp_email_chosen = 1;
						cx.ui.net.mp_setup.game_type = mp_setup::EMAIL;
					}
					if location != -1 {
						prefs::write_int(&mut cx.rules(), STR_LOCATION, location as u32, 0);
					}
				}
				host_begin(cx, Some(&MP_GUID));
				let mut bl = true;
				if cx.ui.net.mp_join_pending != 0 {
					// A game being joined [guess]: its address, and the
					// player's names or the session's. The original's strcpy
					// from a field of 0x104 into one of 0x100.
					let address = cx.ui.net.mp_join_address.view().to_vec();
					mp_session_address_copy(cx, &address);
					if cx.ui.net.mp_join_direct != 0 {
						clear_player_records(cx);
						let name = cx.ui.net.mp_join_name.view().to_vec();
						host_game(cx, &name, &address);
						cx.ui.net.mp_setup.game_type = cx.ui.net.mp_join_type;
					} else {
						let name = cx.ui.net.mp_join_name;
						let setup = cx.ui.windows.part_mut::<NetSetupWindow>(session);
						setup.session_name.assign(name.view());
						setup.session_name_flag = 0;
						setup.session_joining = 1;
					}
					let r = NetSetupWindow::show(cx, session);
					if r == 0 {
						mp_end(cx);
						clear_player_records(cx);
					} else if r == 1 {
						bl = false;
						prefs_int(cx, STR_MP_QUICK, 0);
						mp_setup_screen(cx);
					} else if (2..=5).contains(&r) {
						mp_end(cx);
						clear_player_records(cx);
						message(cx, r);
					}
					again = bl;
					break 'network;
				}
				// The lobby, or a hotseat or e-mail game's names (the
				// player's net name and "'s_Game" after it).
				let lobby = if cx.ui.mp_email_chosen == 0 && cx.ui.mp_hotseat_chosen == 0 {
					let lobby = cx.ui.net_lobby.id;
					NetLobbyWindow::run_screen(cx, lobby)
				} else {
					game_name.data_mut()[0] = 0;
					player_name.data_mut()[0] = 0;
					fallback.data_mut()[0] = 0;
					fallback.assign(cstr::view(&label(cx, 0x5c)));
					read_net_name(cx, fallback.view());
					player_name.assign(&prefs_text(cx));
					game_name.assign(player_name.view());
					cx.es.temp_str.data_mut()[0] = 0;
					let text = label(cx, 0x94);
					cx.es.temp_str.assign(cstr::view(&text));
					// Cut to the name's buffer, which a long labels.txt label
					// runs the original's on past.
					game_name.append_truncated(cx.es.temp_str.view());
					// The original's strcpy from a buffer of 0x104 into a
					// field of 0x100.
					mp_session_address_copy(cx, game_name.view());
					clear_player_records(cx);
					host_game(cx, player_name.view(), game_name.view());
					2
				};
				bl = lobby != 0;
				if bl {
					// The session, after which the lobby is done. The lobby's
					// results of GameSpy's rooms, 1 and 3, which went to
					// GameSpy's staging room (0x00497dc0) and then its query
					// reporting's end, never come: the lobby gives them only
					// where GameSpy's peer is connected, which the dropped
					// SDK's never is.
					cx.ui
						.windows
						.part_mut::<NetSetupWindow>(session)
						.session_joining = 0;
					let r = NetSetupWindow::show(cx, session);
					bl = r == 1;
					if (2..=5).contains(&r) {
						message(cx, r);
					}
				}
				clear_slots(&mut cx.ui.net);
				if cx.gs.game.is_offline_mp != 0 {
					if bl {
						mp_end(cx);
						again = false;
						break 'network;
					}
				} else if bl {
					prefs_int(cx, STR_MP_QUICK, 0);
					mp_setup_screen(cx);
					again = false;
					break 'network;
				}
				mp_end(cx);
				again = true;
			}
			9 => {
				if playing(cx, music) {
					fade(cx, music, 0x7d0);
				}
				if cx.gs.new_game.preferences & Game::MUSIC_ON != 0 {
					volumes(cx);
					SoundProxy::wave_play(cx.es, credits_track);
				}
				let credits = cx.ui.credits.id;
				Credits::show(cx, credits);
				if playing(cx, credits_track) {
					fade(cx, credits_track, 0x7d0);
				}
				again = true;
			}
			_ => {}
		}
		if !again {
			if cx.gs.quit_game == 0 && cx.gs.new_game.preferences & Game::MUSIC_ON != 0 {
				fade(cx, music, 0x1388);
			}
			return cx.gs.quit_game;
		}
		if cx.gs.quit_game != 0 {
			return cx.gs.quit_game;
		}
	}
}
