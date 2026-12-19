//! The espionage screen (`crate::advisor_espionage`), which finds the
//! control under the pointer by a pixel of a surface of its own.

use civ3_base::crt::format::{Arg, sprintf};
use civ3_engine::flc::{Sprite, SpriteRef};
use civ3_engine::pcx::{Buffer, BufferOwner, BufferRef};
use civ3_engine::regions::{UiRect, WindowId};
use civ3_game::city::CityRef;
use civ3_game::espionage::EspionageMissionDetails;
use civ3_game::game::Game;
use civ3_game::player::{Espionage, Leader};
use civ3_game::scenario::Scenario;
use civ3_game::state::{GameState, game::player_in_game, scenario};

use crate::advisor_espionage::EspionageWindow;
use crate::advisors::advisor_base::{screen_player, set_class, sound};
use crate::civilopedia::Civilopedia;
use crate::controls::FlatButton;
use crate::controls::scroll_bar::scroll_bar_defaults_large;
use crate::controls::ui_styles::font_get;
use crate::controls::window::{window_hide, window_show};
use crate::dispatch;
use crate::engine::form::{GraphicWindow, SurfaceAt, Window};
use crate::engine::text::text_alignment::SurfaceTextAlignment;
use crate::engine::window::window_tooltip::tooltip_hide;
use crate::main_screen::Console;
use crate::popup::popup_reset::close_popups;
use crate::scroll_bar::ScrollBar;
use crate::state::UiCx;
use crate::windows::Held;

mod source_literals {
	pub const STR_ART_ESPIONAGE_BACKGROUND: &[u8] = b"art\\espionage\\x_espionagebkg.pcx";
	pub const STR_ART_ESPIONAGE_PARTS: &[u8] = b"art\\espionage\\x_espionage parts.pcx";
	pub const STR_ART_ESPIONAGE_PARTS2: &[u8] = b"art\\espionage\\x_espionage parts2.pcx";
	pub const STR_ESPIONAGE_COST: &[u8] = b" (%d %s)";
	pub const STR_GCON_ESPIONAGE_MISSIONS: &[u8] = b"GCON_Espionage_Missions";
	civ3_base::string!(pub STR_MOUSEOVERRIGHT = b"mouseoverright");
	civ3_base::string!(pub STR_SPACE = b" ");
	pub const STR_HYPHEN: &[u8] = b"-";
}
use source_literals::*;

/// The city cursor's place among the screen's cursors.
const CITY_CURSOR_INDEX: usize = 13;

fn screen<'a>(cx: &'a UiCx<'_>, id: WindowId) -> &'a EspionageWindow {
	cx.ui.windows.part::<EspionageWindow>(id)
}

fn screen_mut<'a>(cx: &'a mut UiCx<'_>, id: WindowId) -> &'a mut EspionageWindow {
	cx.ui.windows.part_mut::<EspionageWindow>(id)
}

fn screen_w(cx: &UiCx<'_>) -> i32 {
	cx.gs.scenario.screen_width
}

fn screen_h(cx: &UiCx<'_>) -> i32 {
	cx.gs.scenario.screen_height
}

fn sprite_width(cx: &UiCx<'_>, sprite: Held<Sprite>) -> i32 {
	cx.es.sprites[sprite.0].width
}

fn sprite_height(cx: &UiCx<'_>, sprite: Held<Sprite>) -> i32 {
	cx.es.sprites[sprite.0].height
}

/// The screen's corner, centred; its size is the background sprite's.
fn left_of(cx: &UiCx<'_>, id: WindowId) -> i32 {
	(screen_w(cx) - sprite_width(cx, screen(cx, id).background)) / 2
}

fn top_of(cx: &UiCx<'_>, id: WindowId) -> i32 {
	(screen_h(cx) - sprite_height(cx, screen(cx, id).background)) / 2
}

/// The civilization a row lists: its place among the civilizations; the
/// place before the first (no row selected) reads the field before them,
/// the count, as the original does.
fn civ_at(screen: &EspionageWindow, k: i32) -> i32 {
	if k == -1 {
		return screen.civ_count;
	}
	screen.civs[k as u32 as usize]
}

/// The civilization selected.
fn civ_selected(cx: &UiCx<'_>, id: WindowId) -> i32 {
	let screen = screen(cx, id);
	civ_at(screen, screen.selected)
}

/// Whether the screen's player has explored the city's tile.
fn city_known(gs: &GameState, mine: i32, city: CityRef) -> bool {
	let map = &gs.scenario.map;
	let half = map.width >> 1;
	let city_data = &gs.cities[city];
	let index = ((half as u32)
		.wrapping_mul(u32::from(city_data.y as u16))
		.wrapping_add(u32::from(city_data.x as u16) >> 1))
		& 0xffff;
	let tile = map.tile(gs, index as i32);
	gs.tiles[tile].explored & civ3_base::x86::bit(gs.players[mine as usize].id) != 0
}

/// The agent a civilization's row starts with: the diplomat where the slot
/// allows one, else the spy, or none.
fn first_agent(cx: &UiCx<'_>) -> i32 {
	let p = screen_player(cx);
	if Espionage::is_available(cx.gs, p, 0) != 0 {
		return 0;
	}
	if Espionage::is_available(cx.gs, p, 1) != 0 {
		1
	} else {
		-1
	}
}

/// The cities of the civilization selected that the player knows.
fn count_cities(cx: &mut UiCx<'_>, id: WindowId) {
	let mine = screen_player(cx);
	let civ = civ_selected(cx, id);
	let count = (0..=cx.gs.city_list.last)
		.filter_map(|k| cx.gs.city_list.object(k))
		.filter(|&at| i32::from(cx.gs.cities[at].owner) == civ && city_known(cx.gs, mine, at))
		.count();
	screen_mut(cx, id).city_count = count as i32;
}

/// The list's scroll bar, shown where the cities take more than its rows.
fn show_cities_bar(cx: &mut UiCx<'_>, id: WindowId) {
	let bar = screen(cx, id).bars[1].id;
	let count = screen(cx, id).city_count;
	if count > 0xd {
		screen_mut(cx, id).first_shown[1] = 0;
		ScrollBar::set_range(cx, bar, 0, count - 0xd);
		dispatch::show(cx, bar, 0);
	} else {
		dispatch::hide(cx, bar);
	}
}

/// The screen run anew on row `row`, unless the network game is paused.
fn reopen(cx: &mut UiCx<'_>, id: WindowId, row: i32) {
	if civ3_game::net::multiplayer::is_multiplayer(cx.gs) && cx.gs.mp_peer.paused != 0 {
		let text = label(cx, 0x80);
		let main_screen = cx.ui.console.id;
		let gui = cx.ui.windows.part::<Console>(main_screen).game_interface.id;
		crate::main_screen::GameInterface::add_message(cx, gui, &text, -1, -1);
		return;
	}
	EspionageWindow::setup(cx, id, row);
	window_show(cx, id, 0);
	let (ok, close) = (screen(cx, id).ok_button.id, screen(cx, id).close_button.id);
	dispatch::show(cx, ok, 0);
	dispatch::show(cx, close, 0);
	close_popups(cx, false);
	dispatch::set_modal(cx, id, 0, None, None);
}

/// The sprite of a control: 1 hovered, 2 on, else 0.
fn state_of(hovered: bool, on: bool) -> usize {
	if hovered {
		1
	} else if on {
		2
	} else {
		0
	}
}

/// The control under the pointer, from the second surface's pixel.
fn hover_at(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) {
	let hit = screen(cx, id).hit_surface.0;
	let pixel = cx.with_surface(SurfaceAt::Engine(hit), |calls, s| {
		s.get_pixel(BufferOwner::es(calls), x as u32, y as u32)
	});
	screen_mut(cx, id).hover = if pixel == 0xff { -1 } else { pixel as i32 };
}

/// The part of the screen where the missions are.
fn over_missions(x: i32, y: i32, x0: i32, y0: i32) -> bool {
	x > x0 + 0x183 && x < x0 + 0x2a8 && y > y0 + 0x5e && y < y0 + 0x1bf
}

/// A label of the game's labels by its byte offset, empty without one.
fn label(cx: &UiCx<'_>, offset: u32) -> Vec<u8> {
	civ3_game::state::labels::get(cx.gs, cx.es, offset)
		.unwrap_or_default()
		.to_vec()
}

/// A label, or none where the labels have no text for it.
fn label_or_none(cx: &UiCx<'_>, offset: u32) -> Option<Vec<u8>> {
	civ3_game::state::labels::get(cx.gs, cx.es, offset).map(<[u8]>::to_vec)
}

/// A sprite drawn onto an engine surface, its pixels of `key` left out.
fn draw_keyed(cx: &mut UiCx<'_>, sprite: SpriteRef, onto: BufferRef, x: i32, y: i32, key: i32) {
	if let Some(phone) = cx.ui.phone.as_mut() {
		phone.spy.keys |= 1u64 << key;
	}
	cx.engine(|calls, _| {
		calls.with_sprite(sprite, |calls, sprite| {
			calls.with_surface(onto, |calls, surface| {
				sprite.draw_mono(calls, Some(surface), x as u32, y as u32, key as u32, None)
			})
		})
	});
}

/// The screen's art read from a file into the frame's surface.
fn read_art(cx: &mut UiCx<'_>, surface: &mut Buffer, name: &[u8]) {
	let path = Scenario::resolve(&mut cx.rules(), name, true).to_vec();
	surface.load_pcx(cx, &path, None, 0, 0x100, 1);
}

/// A part of the frame's surface copied into a sprite of the screen.
fn copy(
	cx: &mut UiCx<'_>,
	surface: &mut Buffer,
	sprite: Held<Sprite>,
	x: i32,
	y: i32,
	w: i32,
	h: i32,
) {
	let mut lent = std::mem::take(&mut cx.es.sprites[sprite.0]);
	lent.extract_private_palette(cx.es, Some(surface), x, y, w, h, 1, 1);
	cx.es.sprites[sprite.0] = lent;
}

impl EspionageWindow {
	/// The screen's members: its form, a sprite (0x574), two buttons (0x5a0
	/// and 0xc74), four arrays of sprites, two scroll bars (0x158c) and its
	/// surface (0x3dc8), and its vtables; its byte at 0x40a0 clear.
	pub fn construct(cx: &mut UiCx<'_>, id: WindowId) {
		GraphicWindow::construct(cx, id);
		set_class(
			cx,
			id,
			civ3_base::vtable!(ESPIONAGE_WINDOW_VTABLE),
			civ3_base::vtable!(ESPIONAGE_WINDOW_PART_VTABLE),
		);
		let screen_data = screen(cx, id);
		let (background, ok, close, bars) = (
			screen_data.background,
			screen_data.ok_button.id,
			screen_data.close_button.id,
			screen_data.bars,
		);
		let sprites: Vec<Held<Sprite>> = screen_data.sprites().skip(1).collect();
		let hit = screen_data.hit_surface;
		cx.es.sprites[background.0] = Sprite::new();
		FlatButton::construct(cx, ok);
		FlatButton::construct(cx, close);
		for sprite in sprites {
			cx.es.sprites[sprite.0] = Sprite::new();
		}
		for bar in bars {
			ScrollBar::construct(cx, bar.id);
		}
		let surface = Buffer::new(cx);
		cx.es.surfaces[hit.0] = surface;
		screen_mut(cx, id).open = 0;
	}

	/// Its destructor is its members', the last first, then its form's.
	pub fn destruct(cx: &mut UiCx<'_>, id: WindowId) {
		set_class(
			cx,
			id,
			civ3_base::vtable!(ESPIONAGE_WINDOW_VTABLE),
			civ3_base::vtable!(ESPIONAGE_WINDOW_PART_VTABLE),
		);
		let screen_data = screen(cx, id);
		let (background, ok, close, bars) = (
			screen_data.background,
			screen_data.ok_button.id,
			screen_data.close_button.id,
			screen_data.bars,
		);
		let sprites: Vec<Held<Sprite>> = screen_data.sprites().skip(1).collect();
		let hit = screen_data.hit_surface;
		let mut surface = std::mem::take(&mut cx.es.surfaces[hit.0]);
		surface.destruct(cx);
		cx.es.surfaces[hit.0] = surface;
		for bar in bars.iter().rev() {
			ScrollBar::destruct(cx, bar.id);
		}
		for sprite in sprites.iter().rev() {
			destruct_sprite(cx, *sprite);
		}
		FlatButton::destruct(cx, close);
		FlatButton::destruct(cx, ok);
		destruct_sprite(cx, background);
		GraphicWindow::destruct(cx, id);
	}

	pub fn open_on(cx: &mut UiCx<'_>, id: WindowId, row: i32) {
		reopen(cx, id, row);
	}

	/// The screen made ready on row `row` (-1 for the first): its art read,
	/// its window over the whole screen, its buttons, its surface of the
	/// controls' indexes, the civilizations it lists and its scroll bars.
	pub fn setup(cx: &mut UiCx<'_>, id: WindowId, row: i32) {
		// The surface, where the original's frame has it.
		let mut surface = Buffer::new(cx);
		EspionageWindow::setup_with(cx, id, row, &mut surface);
		surface.destruct(cx);
	}

	fn setup_with(cx: &mut UiCx<'_>, id: WindowId, row: i32, surface: &mut Buffer) {
		let screen_data = screen_mut(cx, id);
		screen_data.open = 1;
		screen_data.cursor_set = 0;
		let (w, h) = (screen_w(cx) as u32, screen_h(cx) as u32);
		surface.init(cx, w, h, 0, 1, 0);
		let screen_data = screen(cx, id);
		let (background, rows, cities, buttons, icons) = (
			screen_data.background,
			screen_data.row_sprites,
			screen_data.city_sprites,
			screen_data.button_sprites,
			screen_data.intelligence_icons,
		);
		read_art(cx, surface, STR_ART_ESPIONAGE_BACKGROUND);
		let (w, h) = surface.jgl_buffer.map_or((0, 0), |jgl| {
			let art = &cx.es.jgl_state.surfaces[jgl];
			(art.width(), art.height())
		});
		copy(cx, surface, background, 0, 0, w as i32, h as i32);
		read_art(cx, surface, STR_ART_ESPIONAGE_PARTS);
		copy(cx, surface, rows[0], 2, 0, 0x141, 0x30);
		copy(cx, surface, rows[2], 2, 0x38, 0x141, 0x30);
		copy(cx, surface, rows[1], 2, 0x150, 0x141, 0x30);
		for (k, &city) in cities.iter().enumerate() {
			copy(cx, surface, city, 1, 0xc3 + 0x23 * k as i32, 0x100, 0x18);
		}
		copy(cx, surface, buttons[0], 0x123, 0xf9, 0x18, 0x18);
		copy(cx, surface, buttons[3], 0x123, 0x11b, 0x18, 0x18);
		copy(cx, surface, icons[0], 1, 0x79, 0x18, 0x18);
		copy(cx, surface, icons[1], 1, 0x9e, 0x18, 0x18);
		read_art(cx, surface, STR_ART_ESPIONAGE_PARTS2);
		copy(cx, surface, buttons[1], 0, 0, 0x18, 0x18);
		copy(cx, surface, buttons[2], 0, 0x19, 0x18, 0x18);
		surface.close(cx.es);

		let (x0, y0) = (left_of(cx, id), top_of(cx, id));
		// The screen's rectangle, where the original's frame has it.
		let mut rect = UiRect {
			left: 0,
			top: 0,
			right: screen_w(cx),
			bottom: screen_h(cx),
		};
		if GraphicWindow::set_rect(cx, id, Some(&mut rect), None, 0, None, None, None) != 0 {
			return;
		}
		screen_mut(cx, id).restart = 0;
		GraphicWindow::fill(cx, id, 0x80000000);
		let make_button = |cx: &mut UiCx<'_>,
		                   button: WindowId,
		                   button_id: i32,
		                   x: i32,
		                   sprites: [SpriteRef; 3],
		                   tooltip: u32| {
			let (width, height) = (
				cx.es.sprites[sprites[0]].width,
				cx.es.sprites[sprites[0]].height,
			);
			FlatButton::create_button(
				cx,
				button,
				None,
				button_id,
				x,
				y0 + 0x2da,
				width,
				height,
				Some(id),
				0,
			);
			cx.ui.windows.part_mut::<FlatButton>(button).images = sprites.map(Some);
			let tip = label_or_none(cx, tooltip);
			FlatButton::set_bubble_text(cx, button, tip.as_deref());
			cx.ui
				.windows
				.part_mut::<FlatButton>(button)
				.tooltip_delay_ms = 0;
			dispatch::hide(cx, button);
		};
		let (ok, close) = (screen(cx, id).ok_button.id, screen(cx, id).close_button.id);
		let (ok_sprites, close_sprites) = (cx.ui.ok_button_sprites, cx.ui.close_button_sprites);
		make_button(cx, ok, 0, x0 + 0x3c0, ok_sprites, 0x374);
		make_button(cx, close, -1, x0 + 0x3de, close_sprites, 0x378);
		screen_mut(cx, id).hover = -1;
		let hit = screen(cx, id).hit_surface.0;
		let (w, h) = (screen_w(cx) as u32, screen_h(cx) as u32);
		cx.engine(|calls, _| {
			calls.with_surface(hit, |calls, s| {
				s.init(calls, w, h, 8, 1, 0);
				s.fill(BufferOwner::es(calls), 0, 0, w, h, 0xff);
			})
		});

		// The civilizations it lists: the others in the game that the player
		// has met, or all of them with the debug bits' 4 outside a network
		// game.
		screen_mut(cx, id).civ_count = 0;
		let mine = screen_player(cx);
		for player in 0..32 {
			screen_mut(cx, id).civs[player as usize] = -1;
			if !player_in_game(cx.gs, cx.gs.players[player as usize].id)
				|| player == 0
				|| player == mine
			{
				continue;
			}
			if cx.gs.players[mine as usize].contact[player as usize] & 1 == 0
				&& (civ3_game::net::multiplayer::is_multiplayer(cx.gs)
					|| cx.gs.game.debug_bits & 4 != 4)
			{
				continue;
			}
			let screen_data = screen_mut(cx, id);
			screen_data.civs[screen_data.civ_count as usize] = player;
			screen_data.civ_count += 1;
		}
		let count = screen(cx, id).civ_count;
		let selected = if row == -1 {
			if count != 0 { 0 } else { -1 }
		} else {
			row
		};
		let agent = if selected == -1 { -1 } else { first_agent(cx) };
		let screen_data = screen_mut(cx, id);
		screen_data.selected = selected;
		screen_data.chosen = if selected == -1 {
			-1
		} else {
			civ_at(screen_data, selected)
		};
		screen_data.target = -1;
		screen_data.mission = -1;
		screen_data.level = -1;
		screen_data.agent = agent;
		screen_data.city_count = 0;
		let bars = screen_data.bars;
		scroll_bar_defaults_large(cx);
		screen_mut(cx, id).first_shown[1] = 0;
		ScrollBar::create(
			cx,
			bars[1].id,
			x0 + 0x3d1,
			y0 + 0x6a,
			0x14,
			0x138,
			Some(id),
			1,
			0,
		);
		if count != 0 {
			count_cities(cx, id);
		}
		show_cities_bar(cx, id);
		if count > 10 {
			let last = count - 10;
			let first = if row == -1 { 0 } else { row.min(last) };
			screen_mut(cx, id).first_shown[0] = first;
			let bar = bars[0].id;
			ScrollBar::create(cx, bar, x0 + 0xe, y0 + 0x5f, 0x14, 0x24e, Some(id), 0, 0);
			ScrollBar::set_range(cx, bar, 0, count - 10);
			ScrollBar::set_position(cx, bar, first);
		}
	}

	/// A city row's state: 1 hovered, 2 the target, 0 available, or 3 not
	/// one the mission can aim at.
	pub fn city_state(cx: &UiCx<'_>, id: WindowId, city: CityRef, row: i32) -> i32 {
		let screen_data = screen(cx, id);
		let mission = screen_data.mission;
		if mission == -1 {
			return 3;
		}
		let civ = &cx.gs.players[civ_selected(cx, id) as usize];
		if scenario::government(cx.gs, civ.government).immune_to == mission {
			return 3;
		}
		let city_id = cx.gs.cities[city].id;
		// These missions aim at any city; the others only at the capital.
		if mission != 1 && mission != 6 && mission != 7 {
			return if city_id == civ.capital { 2 } else { 3 };
		}
		if screen_data.hover - 0x29 == row {
			return 1;
		}
		if city_id == screen_data.target { 2 } else { 0 }
	}

	/// `void on_redraw()`, slot 0x58. The colours are RGB555's: the original asks
	/// `JGLSys::screen_mask` (slot 0xb4) for each, even black, which answers 0.
	pub fn on_redraw(cx: &mut UiCx<'_>, id: WindowId) {
		if let Some(phone) = cx.ui.phone.as_mut() {
			phone.spy.keys = 0;
		}
		let chosen = screen(cx, id).chosen;
		if chosen > 0 && !player_in_game(cx.gs, cx.gs.players[chosen as usize].id) {
			dispatch::hide(cx, id);
			reopen(cx, id, -1);
			return;
		}
		let mine = screen_player(cx);
		if !player_in_game(cx.gs, cx.gs.players[mine as usize].id) {
			screen_mut(cx, id).open = 0;
			dispatch::hide(cx, id);
			return;
		}
		let surface = SurfaceAt::Form(id);
		let screen_data = screen(cx, id);
		let hit = screen_data.hit_surface.0;
		let (background, rows, cities, buttons) = (
			screen_data.background,
			screen_data.row_sprites,
			screen_data.city_sprites,
			screen_data.button_sprites,
		);
		let plain = screen_data.plain_button().0;
		let (embassy_icon, spy_icon) = (screen_data.embassy_icon().0, screen_data.spy_icon().0);
		let (x0, y0) = (left_of(cx, id), top_of(cx, id));
		let style = |cx: &mut UiCx<'_>, color: u32| {
			cx.ui
				.windows
				.part_mut::<GraphicWindow>(id)
				.surface
				.set_text_color(color, !0u32, 2, 2);
		};
		let black = |cx: &mut UiCx<'_>| style(cx, 0x80000000);
		let yellow = |cx: &mut UiCx<'_>| style(cx, 0x80007fd9);
		let white = |cx: &mut UiCx<'_>| style(cx, 0x80007fff);
		let grey = |cx: &mut UiCx<'_>| style(cx, 0x800056b5);
		let font = |cx: &UiCx<'_>, size: i32| font_get(cx, size, 0);
		let set_font = |cx: &mut UiCx<'_>, size: i32| {
			let f = font(cx, size);
			cx.ui
				.windows
				.part_mut::<GraphicWindow>(id)
				.surface
				.set_font(cx.es, f, None, None, None);
		};
		let text = |cx: &mut UiCx<'_>, at: &[u8], x: i32, y: i32| {
			let at = civ3_base::text::cstr::view(at);
			Buffer::draw_text(cx, surface, at, x as u32, y as u32, at.len() as i32) as i32
		};
		let label_text = |cx: &mut UiCx<'_>, offset: u32, x: i32, y: i32| {
			label_or_none(cx, offset).map_or(x, |at| text(cx, &at, x, y))
		};
		let text_at = |cx: &mut UiCx<'_>, with, at: &[u8], x: i32, y: i32| {
			let at = civ3_base::text::cstr::view(at);
			Buffer::draw_text_at(cx, surface, with, at, x as u32, y as u32, at.len() as i32);
		};
		let draw_sprite = |cx: &mut UiCx<'_>, sprite: SpriteRef, x: i32, y: i32| {
			crate::controls::button_input::draw_sprite(cx, sprite, surface, x, y);
		};
		let yes_no = |yes: bool| if yes { 0xbe4 } else { 0xbe0 };
		let gold = |cx: &UiCx<'_>| {
			let me = &cx.gs.players[mine as usize];
			me.gold_key.wrapping_add(me.gold_rest)
		};

		draw_sprite(cx, background.0, x0, y0);
		let (w, h) = (screen_w(cx) as u32, screen_h(cx) as u32);
		cx.engine(|calls, _| {
			calls.with_surface(hit, |calls, s| {
				s.fill(BufferOwner::es(calls), 0, 0, w, h, 0xff)
			})
		});
		black(cx);
		let center = sprite_width(cx, background) / 2 + x0;
		let title_font = font(cx, 0x18);
		if let Some(title) = label_or_none(cx, 0xba0) {
			let title = civ3_base::text::cstr::view(&title).to_vec();
			Buffer::draw_text_centered_at_with_font(
				cx,
				surface,
				title_font,
				&title,
				center as u32,
				(y0 + 0x14) as u32,
				title.len() as i32,
			);
		}
		set_font(cx, 0x12);
		label_text(cx, 0xba4, x0 + 0x18b, y0 + 0x55);
		label_text(cx, 0xba8, x0 + 0x18b, y0 + 0x89);
		label_text(cx, 0xbac, x0 + 0x2c7, y0 + 0x55);
		label_text(cx, 0xbb0, x0 + 0x2c7, y0 + 0x1f4);
		cx.es.temp_str.data_mut()[0] = 0;
		let name = Leader::civ_formal_name(&mut cx.rules(), mine);
		cx.es.temp_str.append(&name);
		cx.es.temp_str.append(STR_SPACE.get());
		cx.es.temp_str.append(STR_HYPHEN);
		cx.es.temp_str.append(STR_SPACE.get());
		let words = label(cx, 0xbb4);
		cx.es.temp_str.append(&words);
		let temp = cx.es.temp_str.view().to_vec();
		text(cx, &temp, x0 + 0x18b, y0 + 0x1f4);
		set_font(cx, 0x10);
		label_text(cx, 0x24c, x0 + 0x193, y0 + 0x20c);
		cx.es.temp_str.data_mut()[0] = 0;
		let digits = gold(cx).to_string();
		if let Some(phone) = cx.ui.phone.as_mut() {
			phone.spy.gold.clone_from(&digits);
		}
		cx.es.temp_str.assign(digits.as_bytes());
		cx.es.temp_str.append(STR_SPACE.get());
		let words = label(cx, 0x360);
		cx.es.temp_str.append(&words);
		let temp = cx.es.temp_str.view().to_vec();
		text(cx, &temp, x0 + 0x19a, y0 + 0x229);

		// What the player's civilization has: its four lines, each a yellow
		// label and a white answer after it.
		let lines_x = x0 + 0x193;
		yellow(cx);
		let after = label_text(cx, 0xbb8, lines_x, y0 + 0x249);
		white(cx);
		let knows = Leader::has_tech_flag(cx.gs, mine, 1);
		if let Some(phone) = cx.ui.phone.as_mut() {
			phone.spy.assets[0] = knows;
		}
		label_text(cx, yes_no(knows), after + 6, y0 + 0x249);
		yellow(cx);
		label_text(cx, 0xbbc, lines_x, y0 + 0x262);
		white(cx);
		let knows = player_knows_building_with_flags(cx.gs, mine, 0x80);
		if let Some(phone) = cx.ui.phone.as_mut() {
			phone.spy.assets[1] = knows;
		}
		label_text(cx, yes_no(knows), after + 6, y0 + 0x262);
		yellow(cx);
		let after_2 = label_text(cx, 0xbc0, lines_x, y0 + 0x27b);
		white(cx);
		let has = Leader::count_wonders_with_small_flag(cx.gs, mine, 0x80, None) != 0;
		if let Some(phone) = cx.ui.phone.as_mut() {
			phone.spy.assets[2] = has;
		}
		label_text(cx, yes_no(has), after_2 + 6, y0 + 0x27b);
		yellow(cx);
		let after_3 = label_text(cx, 0xbc4, lines_x, y0 + 0x294);
		white(cx);
		let government = cx.gs.players[mine as usize].government;
		let spy_level = scenario::government(cx.gs, government).spy_level;
		let level_name = scenario::record(cx.gs.scenario.experience.as_deref(), spy_level)
			.name
			.view()
			.to_vec();
		text(cx, &level_name, after_3 + 6, y0 + 0x294);
		yellow(cx);

		// The civilizations' rows: as many as the players but the player and
		// the barbarians, of which it shows ten.
		let others = |cx: &UiCx<'_>| {
			civ3_game::city::city_queries::count_bits(cx.gs.game.active_players) as i32 - 2
		};
		let pedia = cx.ui.civilopedia.id;
		let first = screen(cx, id).first_shown[0];
		for k in first..others(cx) {
			let screen_data = screen(cx, id);
			let row = k - screen_data.first_shown[0];
			if row >= 10 {
				break;
			}
			let (y, x) = (y0 + 0x5c + row * 0x3a, x0 + 0x34);
			let state = state_of(screen_data.hover == k, screen_data.selected == k);
			draw_sprite(cx, rows[state].0, x, y);
			if k >= screen(cx, id).civ_count {
				let name = label_or_none(cx, 0xbc8);
				let with = font(cx, 0x10);
				if let Some(name) = name {
					text_at(cx, with, &name, x + 0x3a, y + 0x12);
				}
				continue;
			}
			let civ = screen(cx, id).civs[k as usize];
			let race = cx.gs.players[civ as usize].race;
			let link = Civilopedia::entry_index(cx.ui, pedia, race, 0xc);
			Civilopedia::draw_entry_icon(cx, link, x + 6, y + 6, id);
			let name = Civilopedia::entry_name(cx, pedia, link).unwrap_or_default();
			let with = font(cx, 0x10);
			text_at(cx, with, &name, x + 0x3a, y + 0x12);
			draw_keyed(cx, rows[0].0, hit, x, y, k);
			let me = &cx.gs.players[mine as usize];
			let (embassy, spy) = (me.embassy[civ as usize], me.spy[civ as usize]);
			if embassy != 0 {
				draw_sprite(cx, embassy_icon, x + 0x100, y + 0xe);
			}
			if spy != 0 {
				draw_sprite(cx, spy_icon, x + 0x122, y + 0xe);
			}
		}

		// The two agents' buttons: on where the player has that agent and a
		// civilization is selected.
		let (agent_x, buttons_y) = (x0 + 0x192, y0 + 0x6b);
		let plain_width = |cx: &UiCx<'_>| cx.es.sprites[plain].width;
		let agent_button = |cx: &mut UiCx<'_>, k: i32, name: u32, text_x: i32| {
			let x = agent_x + if k != 0 { 0x7d } else { 0 };
			let screen_data = screen(cx, id);
			let (selected, hover, agent) =
				(screen_data.selected, screen_data.hover, screen_data.agent);
			if selected != -1 && Espionage::is_available(cx.gs, mine, k) != 0 {
				yellow(cx);
				draw_sprite(
					cx,
					buttons[state_of(hover - 0x36 == k, agent == k)].0,
					x,
					buttons_y,
				);
				draw_keyed(cx, plain, hit, x, buttons_y, 0x36 + k);
			} else {
				grey(cx);
				draw_sprite(cx, plain, x, buttons_y);
			}
			let to = plain_width(cx) + agent_x + text_x;
			let at = label_or_none(cx, name);
			let with = font(cx, 0xe);
			if let Some(at) = at {
				text_at(cx, with, &at, to, buttons_y + 6);
			}
		};
		agent_button(cx, 0, 0x108, 5);
		agent_button(cx, 1, 0xbcc, 0x82);

		// The missions, each lit where the agent chosen can run it.
		let can_run = |cx: &UiCx<'_>, k: i32, m: i32| {
			let me = &cx.gs.players[mine as usize];
			let kind = if k == 0 {
				me.diplomat_espionage.kind
			} else {
				me.spy_espionage.kind
			};
			if scenario::record(cx.gs.scenario.espionage.as_deref(), m).performed_by & kind == 0 {
				return false;
			}
			// Where the player has no embassy or spy there yet, these two ask
			// about the player itself.
			let civ = civ_selected(cx, id);
			let target = if (m == 0 && me.embassy[civ as usize] == 0)
				|| (m == 4 && me.spy[civ as usize] == 0)
			{
				mine
			} else {
				civ
			};
			Espionage::can_perform_mission(cx.gs, mine, k, m, target)
		};
		for m in 0..9 {
			let y = y0 + 0xa1 + m * (sprite_height(cx, buttons[3]) + 8);
			set_font(cx, 0xe);
			cx.es.temp_str.data_mut()[0] = 0;
			let name = scenario::record(cx.gs.scenario.espionage.as_deref(), m)
				.name
				.view()
				.to_vec();
			cx.es.temp_str.append(&name);
			let agent = screen(cx, id).agent;
			let lit = (agent == 0
				&& can_run(cx, 0, m)
				&& cx.gs.players[mine as usize].at_war[civ_selected(cx, id) as usize] == 0)
				|| (agent == 1 && can_run(cx, 1, m));
			if lit {
				yellow(cx);
				let screen_data = screen(cx, id);
				let state = state_of(screen_data.hover - 0x20 == m, screen_data.mission == m);
				draw_sprite(cx, buttons[state].0, agent_x, y);
				draw_keyed(cx, plain, hit, agent_x, y, m + 0x20);
			} else {
				grey(cx);
				draw_sprite(cx, plain, agent_x, y);
			}
			let temp = cx.es.temp_str.view().to_vec();
			let at = plain_width(cx) + agent_x + 5;
			text(cx, &temp, at, y + 6);
		}

		// The cities: the selected civilization's that the player knows, from
		// the first shown, noted by row for a click.
		black(cx);
		let (mut shown, mut city_id) = (0, 0);
		let mut city: Option<CityRef> = None;
		for row in 0..0xd {
			let y = y0 + 0x6a + sprite_height(cx, cities[0]) * row;
			let x = x0 + 0x2ce;
			if shown >= screen(cx, id).city_count {
				screen_mut(cx, id).row_cities[row as usize] = -1;
				draw_sprite(cx, cities[3].0, x, y);
				continue;
			}
			while city_id <= cx.gs.city_list.last {
				city = cx.gs.city_list.object(city_id);
				let Some(at) = city else {
					city_id += 1;
					continue;
				};
				let selected = screen(cx, id).selected;
				if selected != -1
					&& i32::from(cx.gs.cities[at].owner) != civ_at(screen(cx, id), selected)
				{
					city_id += 1;
					continue;
				}
				if city_known(cx.gs, mine, at) {
					let first = screen(cx, id).first_shown[1];
					let was = shown;
					shown += 1;
					if was >= first {
						break;
					}
				}
				city_id += 1;
			}
			screen_mut(cx, id).row_cities[row as usize] = city_id;
			// A count of the cities from before one of them was lost leaves
			// the search past the list's end on an empty place, which the
			// original reads as a city; the row is drawn as one past the
			// cities.
			let Some(at) = city else {
				draw_sprite(cx, cities[3].0, x, y);
				city_id += 1;
				continue;
			};
			let state = EspionageWindow::city_state(cx, id, at, row);
			draw_sprite(cx, cities[state as usize].0, x, y);
			if state != 3 {
				draw_keyed(cx, cities[0].0, hit, x, y, row + 0x29);
			}
			let with = font(cx, 0xe);
			let name = cx.gs.cities[at].name.view().to_vec();
			text_at(cx, with, &name, x0 + 0x2d8, y + 6);
			city_id += 1;
		}

		// The levels' buttons, each with its cost where the player can pay
		// it.
		let s = screen(cx, id);
		let mission = s.mission;
		let leveled = mission == 2 || mission == 5 || mission == 7 || mission == 8 || mission == 3;
		let levels_x = x0 + 0x2d8;
		const PERCENTS: [i32; 3] = [100, 150, 200];
		for k in 0..3 {
			let y = y0 + 0x20e + 0x20 * k;
			let screen_data = screen(cx, id);
			let (target, agent) = (screen_data.target, screen_data.agent);
			let cost = if target == -1 {
				-1
			} else {
				let slot = i32::from(agent == 1);
				let base = Espionage::mission_cost(cx.gs, mine, slot, mission, target);
				let percent = if leveled { PERCENTS[k as usize] } else { 100 };
				base.wrapping_mul(percent) / 100
			};
			if let Some(phone) = cx.ui.phone.as_mut() {
				phone.spy.cost[k as usize] = cost;
			}
			if target != -1 && cost > 0 && cost <= gold(cx) && (k == 2 || leveled) {
				yellow(cx);
				draw_keyed(cx, plain, hit, levels_x, y, k + 0x38);
				let screen_data = screen(cx, id);
				let state = state_of(screen_data.hover - 0x38 == k, screen_data.level == k);
				draw_sprite(cx, buttons[state].0, levels_x, y);
			} else {
				grey(cx);
				draw_sprite(cx, plain, levels_x, y);
			}
			let end = label_text(
				cx,
				0xbd0 + 4 * k as u32,
				plain_width(cx) + levels_x + 5,
				y + 6,
			);
			if cost > 0 {
				cx.es.temp_str.data_mut()[0] = 0;
				let gold_word = label_or_none(cx, 0x360);
				let formatted = sprintf(
					STR_ESPIONAGE_COST,
					&[Arg::Int(cost as u32), Arg::Text(gold_word.as_deref())],
				);
				cx.es.temp_str.assign(&formatted);
				let temp = cx.es.temp_str.view().to_vec();
				text(cx, &temp, end, y + 6);
			}
		}

		// The go and leave buttons, on once a level is chosen.
		let last_y = y0 + 0x280;
		let last_button = |cx: &mut UiCx<'_>, x: i32, key: i32, name: u32| {
			if screen(cx, id).level != -1 {
				yellow(cx);
				draw_keyed(cx, plain, hit, x, last_y, key);
				let state = usize::from(screen(cx, id).hover == key);
				draw_sprite(cx, buttons[state].0, x, last_y);
			} else {
				grey(cx);
				draw_sprite(cx, plain, x, last_y);
			}
			let at = plain_width(cx) + x + 5;
			label_text(cx, name, at, last_y + 6);
		};
		last_button(cx, levels_x, 0x3b, 0xbdc);
		last_button(cx, levels_x + 0x82, 0x3c, 0x378);
	}

	/// Its close (slot 8): the window and its scroll bars closed; where it
	/// was shown, its sound, and its surface, sprites and buttons released.
	pub fn close_screen(cx: &mut UiCx<'_>, id: WindowId) {
		let shown = Window::shown(cx, id) != 0;
		window_hide(cx, id);
		let bars = screen(cx, id).bars;
		dispatch::hide(cx, bars[0].id);
		screen_mut(cx, id).first_shown[0] = 0;
		dispatch::hide(cx, bars[1].id);
		screen_mut(cx, id).first_shown[1] = 0;
		if !shown {
			return;
		}
		sound(cx, 0);
		let screen_data = screen(cx, id);
		let hit = screen_data.hit_surface.0;
		let released: Vec<Held<Sprite>> = screen_data
			.row_sprites
			.iter()
			.chain(&screen_data.city_sprites)
			.chain(&screen_data.button_sprites)
			.copied()
			.chain([screen_data.embassy_icon(), screen_data.spy_icon()])
			.collect();
		let (ok, close, background) = (
			screen_data.ok_button.id,
			screen_data.close_button.id,
			screen_data.background,
		);
		let mut surface = std::mem::take(&mut cx.es.surfaces[hit]);
		surface.close(cx.es);
		cx.es.surfaces[hit] = surface;
		for sprite in released {
			release_sprite(cx, sprite);
		}
		dispatch::reset(cx, ok);
		dispatch::reset(cx, close);
		release_sprite(cx, background);
		GraphicWindow::close(cx, id);
	}

	/// A button (slot 0xd4): OK (0) and the close (-1) leave.
	pub fn on_button(cx: &mut UiCx<'_>, id: WindowId, button: i32) {
		if button != -1 && button != 0 {
			return;
		}
		screen_mut(cx, id).open = 0;
		dispatch::hide(cx, id);
	}

	/// A key (slot 0x8c): Return and Escape leave.
	pub fn on_key(cx: &mut UiCx<'_>, id: WindowId, key: i32) {
		if key == 0xd || key == 0x1b {
			screen_mut(cx, id).open = 0;
			dispatch::hide(cx, id);
		}
	}

	/// A scroll bar's position: the civilizations' (0) or the cities' first
	/// row shown.
	pub fn scrolled(cx: &mut UiCx<'_>, id: WindowId, bar: i32, position: i32) {
		screen_mut(cx, id).first_shown[bar as usize] = position;
		dispatch::redraw(cx, id);
	}

	/// The wheel (slot 0x64), over the civilizations' or the cities' list
	/// where its scroll bar is shown: a row up or down.
	pub fn on_wheel(cx: &mut UiCx<'_>, id: WindowId, delta: i32, x: i32, y: i32) {
		let bars = screen(cx, id).bars;
		let bar = if (0..=0x184).contains(&x) && (0x3e..=0x2c8).contains(&y) {
			0
		} else if (0x2be..=0x3f0).contains(&x) && (0x5e..=0x1a9).contains(&y) {
			1
		} else {
			return;
		};
		if Window::shown(cx, bars[bar].id) == 0 {
			return;
		}
		tooltip_hide(cx);
		let screen_data = screen(cx, id);
		let mut position = screen_data.first_shown[bar];
		if delta > 0 {
			if position <= 0 {
				return;
			}
			position -= 1;
		} else {
			if delta == 0 {
				return;
			}
			let last = if bar == 1 {
				screen_data.city_count - 0xd
			} else {
				screen_data.civ_count - 0xa
			};
			if position >= last {
				return;
			}
			position += 1;
		}
		screen_mut(cx, id).first_shown[bar] = position;
		ScrollBar::set_position(cx, bars[bar].id, position);
		dispatch::redraw(cx, id);
	}

	/// A move (slot 0x6c): the control under it, the city cursor and the
	/// sound over a civilization or the missions.
	pub fn on_move(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) {
		let before = screen(cx, id).hover;
		let (x0, y0) = (left_of(cx, id), top_of(cx, id));
		hover_at(cx, id, x, y);
		let now = screen(cx, id).hover;
		if over_missions(x, y, x0, y0) || (now != before && now != -1 && now < 0x20) {
			if cx.gs.game.preferences & Game::CIVILOPEDIA_BOOK_CURSOR != 0
				&& screen(cx, id).cursor_set == 0
			{
				let image = cx.ui.cursor_sprites[CITY_CURSOR_INDEX];
				let (hot_x, hot_y) = (
					cx.ui.cursor_hot_x[CITY_CURSOR_INDEX],
					cx.ui.cursor_hot_y[CITY_CURSOR_INDEX],
				);
				Window::set_cursor_image(cx, id, Some(image), hot_x, hot_y);
				screen_mut(cx, id).cursor_set = 1;
			}
		} else if !(0..=0x20).contains(&now) && screen(cx, id).cursor_set != 0 {
			Window::set_cursor(cx, id, Window::ARROW_CURSOR);
			screen_mut(cx, id).cursor_set = 0;
		}
		if before != now {
			dispatch::redraw(cx, id);
		}
	}

	/// A right release: the Civilopedia's page on the missions over them,
	/// and a civilization's over its row.
	pub fn on_right(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) {
		let (x0, y0) = (left_of(cx, id), top_of(cx, id));
		hover_at(cx, id, x, y);
		let pedia = cx.ui.civilopedia.id;
		if over_missions(x, y, x0, y0) {
			let entry = Civilopedia::find_key(cx, pedia, STR_GCON_ESPIONAGE_MISSIONS);
			Civilopedia::view_entry(cx, pedia, entry, true);
		}
		let hover = screen(cx, id).hover;
		if hover == -1 || hover >= 0x20 {
			return;
		}
		let civ = screen(cx, id).civs[hover as usize];
		let race = cx.gs.players[civ as usize].race;
		let link = Civilopedia::entry_index(cx.ui, pedia, race, 0xc);
		Civilopedia::view_entry(cx, pedia, link, true);
	}

	/// A left release (slot 0x74): the control under it chosen; the go
	/// button starts the mission and the screen runs anew, as the leave
	/// button runs it.
	pub fn on_left(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) {
		hover_at(cx, id, x, y);
		let hit = screen(cx, id).hover;
		Self::select(cx, id, hit);
	}

	pub(crate) fn select(cx: &mut UiCx<'_>, id: WindowId, hit: i32) {
		if hit == -1 {
			return;
		}
		if hit < 0x20 && hit != screen(cx, id).selected {
			let agent = first_agent(cx);
			let screen_data = screen_mut(cx, id);
			screen_data.selected = hit;
			screen_data.chosen = screen_data.civs[hit as usize];
			screen_data.target = -1;
			screen_data.mission = -1;
			screen_data.level = -1;
			screen_data.agent = agent;
			count_cities(cx, id);
			show_cities_bar(cx, id);
		}
		if (0x36..0x38).contains(&hit) && hit - 0x36 != screen(cx, id).agent {
			let screen_data = screen_mut(cx, id);
			screen_data.agent = hit - 0x36;
			screen_data.target = -1;
			screen_data.mission = -1;
			screen_data.level = -1;
		}
		if (0x20..0x29).contains(&hit) && hit - 0x20 != screen(cx, id).mission {
			let m = hit - 0x20;
			let capital = cx.gs.players[civ_selected(cx, id) as usize].capital;
			let screen_data = screen_mut(cx, id);
			screen_data.mission = m;
			screen_data.level = -1;
			screen_data.target = if m == 1 || m == 6 || m == 7 {
				-1
			} else {
				capital
			};
		}
		if (0x29..0x36).contains(&hit) {
			let screen_data = screen_mut(cx, id);
			let city = screen_data.row_cities[(hit - 0x29) as usize];
			if city != screen_data.target {
				screen_data.target = city;
				screen_data.level = -1;
			}
		}
		if (0x38..0x3b).contains(&hit) {
			screen_mut(cx, id).level = hit - 0x38;
		}
		if !(0x3b..0x3d).contains(&hit) {
			dispatch::redraw(cx, id);
			return;
		}
		dispatch::hide(cx, id);
		if hit == 0x3b {
			let screen_data = screen(cx, id);
			let (target, chosen, level, mission, agent) = (
				screen_data.target,
				screen_data.chosen,
				screen_data.level,
				screen_data.mission,
				screen_data.agent,
			);
			let city = cx.gs.city_list.object(target);
			if civ_selected(cx, id) == chosen
				&& player_in_game(cx.gs, cx.gs.players[chosen as usize].id)
				&& city.is_some_and(|city| i32::from(cx.gs.cities[city].owner) == chosen)
			{
				let choice = EspionageMissionDetails {
					city: target,
					level,
				};
				let mine = screen_player(cx);
				let slot = i32::from(agent != 0);
				Espionage::start_mission(
					&mut cx.rules(),
					mine,
					slot,
					mission,
					chosen,
					Some(choice),
				);
			}
		}
		if civ3_game::net::multiplayer::is_multiplayer(cx.gs) && hit == 0x3b {
			screen_mut(cx, id).restart = 1;
			return;
		}
		let row = if civ_selected(cx, id) == screen(cx, id).chosen {
			screen(cx, id).selected
		} else {
			-1
		};
		reopen(cx, id, row);
	}

	/// `void delete_instance(uint32_t)`, slot 0x0: its destructor, and its
	/// storage freed where `free`.
	pub fn delete_instance(cx: &mut UiCx<'_>, id: WindowId, free: bool) {
		EspionageWindow::destruct(cx, id);
		if free {
			cx.ui.windows.free(cx.es, id);
		}
	}

	/// The same from the second base's vtable (0x66c5cc, slot 0xc).
	pub fn delete_owned(cx: &mut UiCx<'_>, id: WindowId, free: bool) {
		EspionageWindow::delete_instance(cx, id, free);
	}
}

/// A sprite of the screen's released.
fn release_sprite(cx: &mut UiCx<'_>, sprite: Held<Sprite>) {
	let mut lent = std::mem::take(&mut cx.es.sprites[sprite.0]);
	lent.close(cx.es);
	cx.es.sprites[sprite.0] = lent;
}

/// A sprite of the screen's destroyed.
fn destruct_sprite(cx: &mut UiCx<'_>, sprite: Held<Sprite>) {
	let mut lent = std::mem::take(&mut cx.es.sprites[sprite.0]);
	lent.destruct(cx.es);
	cx.es.sprites[sprite.0] = lent;
}

/// Whether a player knows a building with any of the small wonders' flags:
/// one that needs no tech, or one whose tech the player has.
pub fn player_knows_building_with_flags(gs: &GameState, player: i32, flags: u32) -> bool {
	let id = gs.players[player as usize].id;
	(0..gs.scenario.building_count).any(|b| {
		let record = scenario::building(gs, b);
		if record.small_wonder_flags & flags == 0 {
			return false;
		}
		let tech = record.required_tech;
		if tech == -1 {
			return true;
		}
		let known = gs
			.game
			.players_with_tech
			.as_ref()
			.and_then(|bits| bits.get(tech as u32 as usize))
			.copied()
			.unwrap_or(0);
		tech != gs.scenario.tech_count && known as u32 & civ3_base::x86::bit(id) != 0
	})
}

/// The scroll bars forward their notice to slot 0xe4 of the same window.
pub fn window_scroll_notice(cx: &mut UiCx<'_>, id: WindowId, bar: u32, position: u32) -> u32 {
	dispatch::on_scrolled(cx, id, bar as i32, position as i32)
}
