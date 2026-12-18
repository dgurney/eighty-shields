//! The splash of a wonder built: its window made and run, and its key,
//! buttons, idle and pointer.

use civ3_base::FixedString;
use civ3_engine::files::TextReader;
use civ3_engine::flc::{Sprite, SpriteRef};
use civ3_engine::graphics::snippets::{text_param_link, text_param_string};
use civ3_engine::pcx::Buffer;
use civ3_engine::regions::WindowId;
use civ3_game::audio_policy::play_civ_sound;
use civ3_game::biq::building::civilopedia_kind;
use civ3_game::city::CityRef;
use civ3_game::game::Game;
use civ3_game::player::Leader;
use civ3_game::player::player_names::leader_title;
use civ3_game::scenario::Scenario;
use civ3_game::state::scenario;

use crate::aerial_view::CityView;
use crate::city::city_form_methods::city_form;
use crate::civilopedia::Civilopedia;
use crate::controls::FlatButton;
use crate::controls::window::window_show;
use crate::dispatch;
use crate::engine::form::{GraphicWindow, Window};
use crate::state::UiCx;
use crate::wonder_splash::WonderSplash;

const STR_WON_SPLASH: &[u8] = b"WON_SPLASH_";
const STR_WONDER_BACKGROUND: &[u8] = b"art\\wonder splash\\wonderBackground.pcx";
const STR_WONDERS_EYE: &[u8] = b"art\\interface\\wondersEye.pcx";
const STR_WONDERSPLASH: &[u8] = b"WONDERSPLASH";

const NONE: u32 = 0xFFFFFFFF;
// The window's style, the eye's three frames on wondersEye.pcx (0x42 by
// 0x30, from y 1 in steps of 0x30) and the splash's sound.
const SPLASH_STYLE: u32 = 0x1000020;
const EYE_WIDTH: i32 = 0x42;
const EYE_HEIGHT: i32 = 0x30;
const SPLASH_SOUND: u32 = 0x28;
const SPLASH_W: i32 = 0x400;
const SPLASH_H: i32 = 0x300;
const LINE_SIZE: usize = 0x104;

fn splash<'a>(cx: &'a UiCx<'_>, id: WindowId) -> &'a WonderSplash {
	cx.ui.windows.part::<WonderSplash>(id)
}

fn splash_mut<'a>(cx: &'a mut UiCx<'_>, id: WindowId) -> &'a mut WonderSplash {
	cx.ui.windows.part_mut::<WonderSplash>(id)
}

/// A sprite of the heap (new Sprite): an entry of the engine's sprites,
/// constructed.
fn new_sprite(cx: &mut UiCx<'_>) -> SpriteRef {
	cx.es.sprites.insert(Sprite::new())
}

/// The sprite of the whole surface, as its jgl surface's size gives it,
/// none without one; the original reads the jgl surface again before the
/// width.
fn whole(cx: &mut UiCx<'_>, surface: &mut Buffer, sprite: SpriteRef) {
	let (mut width, mut height) = (0, 0);
	if let Some(jgl) = surface.jgl_buffer {
		height = cx.es.jgl_state.surfaces[jgl].height();
		if let Some(jgl) = surface.jgl_buffer {
			width = cx.es.jgl_state.surfaces[jgl].width();
		}
	}
	let mut s = std::mem::take(&mut cx.es.sprites[sprite]);
	s.extract_private_palette(
		cx.es,
		Some(surface),
		0,
		0,
		width as i32,
		height as i32,
		1,
		1,
	);
	cx.es.sprites[sprite] = s;
}

fn resolve(cx: &mut UiCx<'_>, name: &[u8]) -> Vec<u8> {
	Scenario::resolve(&mut cx.rules(), name, true).to_vec()
}

impl WonderSplash {
	/// The splash of wonder `building` built in `city`: a window of 1024 by
	/// 768 in the middle of the screen, of the background picture, the
	/// wonder's icon (PediaIcons.txt's WON_SPLASH_<its civilopedia key>, an
	/// error where it has none), the WONDERSPLASH text of the script with
	/// the owner's leader's title, the city's and the wonder's names, and
	/// the eye's and Close's buttons; the map centred on the city, the
	/// sound played, the window run. The surface, the text reader and the
	/// line's buffer are at their places in the original's frame.
	pub fn play(cx: &mut UiCx<'_>, id: WindowId, building: i32, city: Option<CityRef>) {
		// Every caller passes the city that built the wonder.
		let city = city.expect("the wonder's city");
		let mut surface = Buffer::new(cx);
		let mut reader = TextReader::new();
		let mut line = FixedString::<LINE_SIZE>::new();
		let (sw, sh) = (cx.gs.scenario.screen_width, cx.gs.scenario.screen_height);
		let main = cx.ui.console.id;
		GraphicWindow::init(
			cx,
			id,
			(sw - SPLASH_W) / 2,
			(sh - SPLASH_H) / 2,
			SPLASH_W,
			SPLASH_H,
			None,
			SPLASH_STYLE,
			Some(main),
			None,
			None,
		);
		let s = splash_mut(cx, id);
		s.city = Some(city);
		s.building = building;
		s.fade = civ3_base::F32::new(0.0);
		s.faded = 0;
		s.city_cursor_set = 0;
		let path = resolve(cx, STR_WONDER_BACKGROUND);
		surface.load_pcx(cx, &path, None, 0, 0x100, 1);
		let background = new_sprite(cx);
		splash_mut(cx, id).background = Some(background);
		whole(cx, &mut surface, background);
		reader.init(0x820);
		// The icon's key: WON_SPLASH_ and the wonder's civilopedia entry.
		line.data_mut()[0] = 0;
		line.append(STR_WON_SPLASH);
		let key = scenario::building(cx.gs, building)
			.civilopedia
			.view()
			.to_vec();
		line.append(&key);
		splash_mut(cx, id).picture = None;
		let icons = resolve(cx, civ3_base::literals::source::STR_PEDIA_ICONS);
		let key = line.view().to_vec();
		if !reader.open(cx.es, Some(&icons), Some(&key)) {
			line.data_mut()[0] = 0;
			let text = reader.read_line().unwrap_or_default().to_vec();
			civ3_io::cp1252::copy_bounded(line.data_mut(), &text);
			let path = resolve(cx, line.view());
			if surface.load_pcx(cx, &path, None, 0, 0x100, 1) == 0 {
				let picture = new_sprite(cx);
				splash_mut(cx, id).picture = Some(picture);
				whole(cx, &mut surface, picture);
			}
		} else {
			let icons = resolve(cx, civ3_base::literals::source::STR_PEDIA_ICONS);
			text_param_string(cx.es, 0, &icons, NONE as i32, NONE as i32);
			text_param_string(cx.es, 1, line.view(), NONE as i32, NONE as i32);
			crate::popup::error_message::error_message(
				cx,
				civ3_base::literals::source::STR_PEDIA_ICONS_MISSING_ENTRY,
				1,
			);
		}
		let own = i32::from(cx.gs.cities[city].owner);
		let government = cx.gs.players[own as usize].government;
		let gender = Leader::leader_gender(cx.gs, own);
		let title = leader_title(&mut cx.rules(), government, gender).to_vec();
		text_param_string(cx.es, 0, &title, NONE as i32, NONE as i32);
		let name = cx.gs.cities[city].name.view().to_vec();
		text_param_string(cx.es, 1, &name, NONE as i32, NONE as i32);
		let kind = civilopedia_kind(cx.gs, building as u32);
		let pedia = cx.ui.civilopedia.id;
		let link = Civilopedia::entry_index(cx.ui, pedia, building, kind as i32) as u32;
		let name = scenario::building(cx.gs, building).name.view().to_vec();
		text_param_link(cx.es, 0, &name, link as i32);
		let script_file = cx.es.script_file.get();
		let script = resolve(cx, script_file);
		if !reader.open(cx.es, Some(&script), Some(STR_WONDERSPLASH)) {
			line.data_mut()[0] = 0;
			let text = reader.read_line().unwrap_or_default().to_vec();
			civ3_io::cp1252::copy_bounded(line.data_mut(), &text);
			cx.es.temp_str.data_mut()[0] = 0;
		}
		let mut out = *cx.es.temp_str;
		crate::engine::graphics::snippets::process_text_snippet(cx, line.view(), out.data_mut());
		*cx.es.temp_str = out;
		let text = cx.es.temp_str.view().to_vec();
		let s = splash_mut(cx, id);
		s.text.data_mut()[0] = 0;
		s.text.append(&text);
		let path = resolve(cx, STR_WONDERS_EYE);
		surface.load_pcx(cx, &path, None, 0, 0x100, 2);
		let eye = splash(cx, id).eye;
		for (k, sprite) in eye.iter().enumerate() {
			let mut s = std::mem::take(&mut cx.es.sprites[sprite.0]);
			s.extract(
				cx.es,
				Some(&surface),
				1,
				1 + k as i32 * EYE_HEIGHT,
				EYE_WIDTH,
				EYE_HEIGHT,
				1,
				1,
			);
			cx.es.sprites[sprite.0] = s;
		}
		let (x, y) = {
			let city_data = &cx.gs.cities[city];
			(i32::from(city_data.x), i32::from(city_data.y))
		};
		crate::main_screen::Console::center_on(cx, main, x, y, 0, 0);
		// Each button made the size of a sprite, its three pictures from
		// `images`, hidden until the window is open.
		let make_button = |cx: &mut UiCx<'_>,
		                   button: WindowId,
		                   button_id: i32,
		                   x: i32,
		                   y: i32,
		                   size: SpriteRef,
		                   images: [SpriteRef; 3]| {
			let (width, height) = {
				let s = &cx.es.sprites[size];
				(s.width, s.height)
			};
			FlatButton::create_button(
				cx,
				button,
				None,
				button_id,
				x,
				y,
				width,
				height,
				Some(id),
				0,
			);
			cx.ui.windows.part_mut::<FlatButton>(button).images = images.map(Some);
			dispatch::hide(cx, button);
		};
		let eye_button = splash(cx, id).eye_button.id;
		let eye_size = {
			let screen = city_form(cx);
			cx.ui
				.windows
				.part::<crate::city_form::CityManagementWindow>(screen)
				.city_view_pictures[0]
				.0
		};
		make_button(cx, eye_button, 0, 0x288, 0x21a, eye_size, eye.map(|s| s.0));
		let close_button = splash(cx, id).close_button.id;
		let close_images = cx.ui.close_button_sprites;
		make_button(
			cx,
			close_button,
			1,
			0x2a6,
			0x26c,
			close_images[0],
			close_images,
		);
		splash_mut(cx, id).fade_started = civ3_core::timer::milliseconds();
		play_civ_sound(&mut cx.rules(), SPLASH_SOUND);
		window_show(cx, id, 0);
		if cx.gs.scenario.game_setup.is_scenario != 0 {
			dispatch::hide(cx, eye_button);
		} else {
			dispatch::show(cx, eye_button, 0);
		}
		dispatch::show(cx, close_button, 0);
		crate::popup::popup_reset::close_popups(cx, false);
		dispatch::set_modal(cx, id, 0, None, None);
		reader.destruct();
		surface.destruct(cx);
	}
}

/// The splash's pictures deleted (the icon's, then the background's), the
/// window closed, its slot 0x114 called and the cursor put back.
fn close_splash(cx: &mut UiCx<'_>, id: WindowId) {
	for picture in [splash(cx, id).picture, splash(cx, id).background] {
		let Some(sprite) = picture else {
			continue;
		};
		let mut s = std::mem::take(&mut cx.es.sprites[sprite]);
		s.destruct(cx.es);
		cx.es.sprites.remove(sprite);
	}
	let s = splash_mut(cx, id);
	s.picture = None;
	s.background = None;
	dispatch::hide(cx, id);
	dispatch::release_modal(cx, id);
	GraphicWindow::close(cx, id);
}

fn in_movie(cx: &UiCx<'_>, id: WindowId, x: i32, y: i32) -> bool {
	let movie = &splash(cx, id).movie;
	movie.left <= x && x <= movie.right && y <= movie.bottom && movie.top <= y
}

impl WonderSplash {
	/// Its key (slot 0x8c): Escape closes it with sound 1, and Enter with
	/// sound 0; where the start-up's byte 0x1a72 is set Enter closes it
	/// with both, the second finding nothing left to delete.
	pub fn on_key(cx: &mut UiCx<'_>, id: WindowId, key: i32) -> i32 {
		if key == 0x1b || (key == 0xd && cx.gs.scenario.game_setup.is_scenario != 0) {
			play_civ_sound(&mut cx.rules(), 1);
			close_splash(cx, id);
		}
		if key == 0xd {
			play_civ_sound(&mut cx.rules(), 0);
			close_splash(cx, id);
		}
		1
	}

	/// Its button (slot 0xd4): the eye's (0) opens the city's view with
	/// sound 7; either closes it.
	pub fn button(cx: &mut UiCx<'_>, id: WindowId, button: i32) {
		if button == 0 {
			play_civ_sound(&mut cx.rules(), 7);
			let aerial = cx.ui.city_view.id;
			let city = splash(cx, id).city;
			CityView::goto_city(cx, aerial, city);
		}
		close_splash(cx, id);
	}

	/// Its idle (slot 0x118): the network polled, and the picture's fade
	/// stepped and the window refreshed each 80 ms until the fade is done.
	pub fn idle(cx: &mut UiCx<'_>, id: WindowId) -> i32 {
		crate::net::poll::poll(cx);
		let s = splash(cx, id);
		if s.faded == 0 && civ3_core::timer::milliseconds().wrapping_sub(s.fade_started) > 0x50 {
			let fade = s.fade.get();
			splash_mut(cx, id).fade = civ3_base::F32::new((f64::from(fade) + 0.0625) as f32);
			dispatch::redraw(cx, id);
			splash_mut(cx, id).fade_started = civ3_core::timer::milliseconds();
		}
		1
	}

	/// The pointer's move (slot 0x6c): the city cursor over the movie where
	/// the preferences' 0x80000 has it, the arrow off it.
	pub fn r#move(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) {
		if in_movie(cx, id, x, y) {
			if cx.gs.game.preferences & Game::CIVILOPEDIA_BOOK_CURSOR == 0
				|| splash(cx, id).city_cursor_set != 0
			{
				return;
			}
			let index = crate::city_form::CITY_CURSOR_INDEX as usize;
			let (cursor, hot_x, hot_y) = (
				cx.ui.cursor_sprites[index],
				cx.ui.cursor_hot_x[index],
				cx.ui.cursor_hot_y[index],
			);
			Window::set_cursor_image(cx, id, Some(cursor), hot_x, hot_y);
			splash_mut(cx, id).city_cursor_set = 1;
			return;
		}
		if splash(cx, id).city_cursor_set == 0 {
			return;
		}
		Window::set_cursor(cx, id, Window::ARROW_CURSOR);
		splash_mut(cx, id).city_cursor_set = 0;
	}

	/// A click (slots 0x74 and 0x80) on the movie: the wonder's
	/// Civilopedia page.
	pub fn click(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) {
		if !in_movie(cx, id, x, y) {
			return;
		}
		let building = splash(cx, id).building as u32;
		let kind = civilopedia_kind(cx.gs, building);
		let pedia = cx.ui.civilopedia.id;
		let link = Civilopedia::entry_index(cx.ui, pedia, building as i32, kind as i32) as u32;
		Civilopedia::view_entry(cx, pedia, link as i32, true);
	}
}
