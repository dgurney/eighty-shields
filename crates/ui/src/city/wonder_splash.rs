//! The splash of a wonder built: its window made and run, and its key,
//! buttons, idle and pointer.

use civ3_base::FixedString;
use civ3_engine::files::TextReader;
use civ3_engine::flc::{Sprite, SpriteRef};
use civ3_engine::graphics::snippets::{text_param_link, text_param_string};
use civ3_engine::pcx::Surface;
use civ3_engine::regions::WindowId;
use civ3_game::audio_policy::play_sound_effect;
use civ3_game::biq::building::civilopedia_kind;
use civ3_game::city::CityRef;
use civ3_game::player::Player;
use civ3_game::player::player_names::leader_title;
use civ3_game::scenario::Scenario;
use civ3_game::state::scenario;

use crate::aerial_view::AerialView;
use crate::city::city_form_methods::city_form;
use crate::civilopedia::Civilopedia;
use crate::controls::Button;
use crate::controls::window::window_open;
use crate::dispatch;
use crate::engine::form::{Form, Window};
use crate::state::UiCx;
use crate::wonder_splash::WonderSplash;

civ3_base::string!(str_won_splash = b"WON_SPLASH_");
civ3_base::string!(str_wonder_background = b"art\\wonder splash\\wonderBackground.pcx");
civ3_base::string!(str_wonders_eye = b"art\\interface\\wondersEye.pcx");
civ3_base::string!(str_wondersplash = b"WONDERSPLASH");

const none: u32 = 0xFFFFFFFF;
// The window's style, the eye's three frames on wondersEye.pcx (0x42 by
// 0x30, from y 1 in steps of 0x30) and the splash's sound.
const splash_style: u32 = 0x1000020;
const eye_width: i32 = 0x42;
const eye_height: i32 = 0x30;
const splash_sound: u32 = 0x28;
const splash_w: i32 = 0x400;
const splash_h: i32 = 0x300;
const line_size: usize = 0x104;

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
fn whole(cx: &mut UiCx<'_>, surface: &mut Surface, sprite: SpriteRef) {
	let (mut width, mut height) = (0, 0);
	if let Some(jgl) = surface.jgl_surface {
		height = cx.es.jgl_state.surfaces[jgl].get_height();
		if let Some(jgl) = surface.jgl_surface {
			width = cx.es.jgl_state.surfaces[jgl].get_width();
		}
	}
	let mut s = std::mem::take(&mut cx.es.sprites[sprite]);
	s.copy_surface(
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
		let mut surface = Surface::new(cx);
		let mut reader = TextReader::new();
		let mut line = FixedString::<line_size>::new();
		let (sw, sh) = (cx.gs.scenario.screen_width, cx.gs.scenario.screen_height);
		let main = cx.ui.main_screen.id;
		Form::create(
			cx,
			id,
			(sw - splash_w) / 2,
			(sh - splash_h) / 2,
			splash_w,
			splash_h,
			None,
			splash_style,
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
		let path = resolve(cx, str_wonder_background.get());
		surface.read_pcx(cx, &path, None, 0, 0x100, 1);
		let background = new_sprite(cx);
		splash_mut(cx, id).background = Some(background);
		whole(cx, &mut surface, background);
		reader.init(0x820);
		// The icon's key: WON_SPLASH_ and the wonder's civilopedia entry.
		line.data_mut()[0] = 0;
		line.append(str_won_splash.get());
		let key = scenario::building(cx.gs, building)
			.civilopedia
			.view()
			.to_vec();
		line.append(&key);
		splash_mut(cx, id).picture = None;
		let icons = resolve(cx, civ3_base::literals::source::str_pedia_icons.get());
		let key = line.view().to_vec();
		if !reader.open(cx.es, Some(&icons), Some(&key)) {
			line.data_mut()[0] = 0;
			let text = reader.read_line().unwrap_or_default().to_vec();
			civ3_io::cp1252::copy_bounded(line.data_mut(), &text);
			let path = resolve(cx, line.view());
			if surface.read_pcx(cx, &path, None, 0, 0x100, 1) == 0 {
				let picture = new_sprite(cx);
				splash_mut(cx, id).picture = Some(picture);
				whole(cx, &mut surface, picture);
			}
		} else {
			let icons = resolve(cx, civ3_base::literals::source::str_pedia_icons.get());
			text_param_string(cx.es, 0, &icons, none as i32, none as i32);
			text_param_string(cx.es, 1, line.view(), none as i32, none as i32);
			crate::popup::error_message::error_message(
				cx,
				civ3_base::literals::source::str_pedia_icons_missing_entry.get(),
				1,
			);
		}
		let own = i32::from(cx.gs.cities[city].owner);
		let government = cx.gs.players[own as usize].government;
		let gender = Player::leader_gender(cx.gs, own);
		let title = leader_title(&mut cx.rules(), government, gender).to_vec();
		text_param_string(cx.es, 0, &title, none as i32, none as i32);
		let name = cx.gs.cities[city].name.view().to_vec();
		text_param_string(cx.es, 1, &name, none as i32, none as i32);
		let kind = civilopedia_kind(cx.gs, building as u32);
		let pedia = cx.ui.civilopedia.id;
		let link = Civilopedia::linked_entry(cx.ui, pedia, building, kind as i32) as u32;
		let name = scenario::building(cx.gs, building).name.view().to_vec();
		text_param_link(cx.es, 0, &name, link as i32);
		let script_file = cx.es.script_file.get();
		let script = resolve(cx, script_file);
		if !reader.open(cx.es, Some(&script), Some(str_wondersplash.get())) {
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
		let path = resolve(cx, str_wonders_eye.get());
		surface.read_pcx(cx, &path, None, 0, 0x100, 2);
		let eye = splash(cx, id).eye;
		for (k, sprite) in eye.iter().enumerate() {
			let mut s = std::mem::take(&mut cx.es.sprites[sprite.0]);
			s.from_surface(
				cx.es,
				Some(&surface),
				1,
				1 + k as i32 * eye_height,
				eye_width,
				eye_height,
				1,
				1,
			);
			cx.es.sprites[sprite.0] = s;
		}
		let (x, y) = {
			let c = &cx.gs.cities[city];
			(i32::from(c.x), i32::from(c.y))
		};
		crate::main_screen::MainScreen::center_on(cx, main, x, y, 0, 0, 0);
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
			Button::create_button(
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
			cx.ui.windows.part_mut::<Button>(button).images = images.map(Some);
			dispatch::close(cx, button);
		};
		let eye_button = splash(cx, id).eye_button.id;
		let eye_size = {
			let screen = city_form(cx);
			cx.ui
				.windows
				.part::<crate::city_form::CityForm>(screen)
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
		play_sound_effect(&mut cx.rules(), splash_sound);
		window_open(cx, id, 0);
		if cx.gs.scenario.game_setup.unknown_1a72 != 0 {
			dispatch::close(cx, eye_button);
		} else {
			dispatch::open(cx, eye_button, 0);
		}
		dispatch::open(cx, close_button, 0);
		crate::popup::popup_reset::close_popups(cx, false);
		dispatch::run(cx, id, 0, None, None);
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
	dispatch::close(cx, id);
	dispatch::end_modal(cx, id);
	Form::reset_form(cx, id);
}

fn in_movie(cx: &UiCx<'_>, id: WindowId, x: i32, y: i32) -> bool {
	let movie = &splash(cx, id).movie;
	movie.left <= x && x <= movie.right && y <= movie.bottom && movie.top <= y
}

impl WonderSplash {
	/// Its key (slot 0x8c): Escape closes it with sound 1, and Enter with
	/// sound 0; where the start-up's byte 0x1a72 is set Enter closes it
	/// with both, the second finding nothing left to delete.
	pub fn on_key(cx: &mut UiCx<'_>, id: WindowId, modifiers: u32, key: i32) -> i32 {
		if key == 0x1b || (key == 0xd && cx.gs.scenario.game_setup.unknown_1a72 != 0) {
			play_sound_effect(&mut cx.rules(), 1);
			close_splash(cx, id);
		}
		if key == 0xd {
			play_sound_effect(&mut cx.rules(), 0);
			close_splash(cx, id);
		}
		1
	}

	/// Its button (slot 0xd4): the eye's (0) opens the city's view with
	/// sound 7; either closes it.
	pub fn button(cx: &mut UiCx<'_>, id: WindowId, button: i32) {
		if button == 0 {
			play_sound_effect(&mut cx.rules(), 7);
			let aerial = cx.ui.aerial_view.id;
			let city = splash(cx, id).city;
			AerialView::open_on(cx, aerial, city);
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
			dispatch::refresh(cx, id);
			splash_mut(cx, id).fade_started = civ3_core::timer::milliseconds();
		}
		1
	}

	/// The pointer's move (slot 0x6c): the city cursor over the movie where
	/// the preferences' 0x80000 has it, the arrow off it.
	pub fn r#move(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) {
		if in_movie(cx, id, x, y) {
			if cx.gs.game.preferences & 0x80000 == 0 || splash(cx, id).city_cursor_set != 0 {
				return;
			}
			let index = crate::city_form::city_cursor_index as usize;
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
		Window::set_cursor(cx, id, 0x7f00);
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
		let link = Civilopedia::linked_entry(cx.ui, pedia, building as i32, kind as i32) as u32;
		Civilopedia::show_entry(cx, pedia, link as i32, 1);
	}
}
