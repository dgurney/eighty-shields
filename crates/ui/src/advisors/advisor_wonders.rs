//! The wonders screen (F7) and the paint of the splash that fades in the
//! picture of a wonder as it is built.

use civ3_base::crt::strings::write_decimal;
use civ3_base::literals::source::STR_SPACE;
use civ3_base::x86::ftol;
use civ3_engine::files::TextReader;
use civ3_engine::flc::{Sprite, SpriteRef};
use civ3_engine::graphics::drawing::{as_holder, jgl_and_global};
use civ3_engine::pcx::{Buffer, BufferClass};
use civ3_engine::regions::{UiRect, WindowId};
use civ3_engine::text::text_helpers::text_spread;
use civ3_game::biq::building::{Building, civilopedia_kind};
use civ3_game::city::City;
use civ3_game::game::Game;
use civ3_game::net::multiplayer::is_multiplayer;
use civ3_game::player::Leader;
use civ3_game::state::{GameState, labels, player, scenario};
use civ3_jgl::surface::JglBuffer;

use crate::advisor_wonders::WonderWindow;
use crate::art::interface_art::line_or_empty;
use crate::art_loader::{Art, cut_from, draw_sprite};
use crate::civilopedia::Civilopedia;
use crate::controls::FlatButton;
use crate::controls::context_menu_items::window_dismiss;
use crate::controls::ui_styles::font_get;
use crate::controls::window::window_show;
use crate::dispatch;
use crate::engine::form::{GraphicWindow, SurfaceAt, Window};
use crate::engine::text::text_alignment::SurfaceTextAlignment;
use crate::engine::text::text_flow::SurfaceTextFlow;
use crate::interface_art::BuildingIcon;
use crate::main::main_gui::{clear_colour, sprite_onto};
use crate::popup::popup_reset::close_popups;
use crate::scroll_bar::ScrollBar;
use crate::state::UiCx;
use crate::wonder_splash::WonderSplash;

mod source_literals {
	pub const STR_ART_WONDERS_BACKGROUND: &[u8] = b"art\\Advisors\\wonders_background.pcx";
	pub const STR_ART_WONDERS_BOX: &[u8] = b"art\\Advisors\\WondersBox.pcx";
	pub const STR_ART_WONDERS_BOX_OVERLAY: &[u8] = b"art\\Advisors\\WondersBoxOverlay.pcx";
	pub const STR_WONDER_WIN: &[u8] = b"WONDER_WIN";
}
use source_literals::*;

/// The labels of #WONDER_WIN, by their lines.
#[derive(Clone, Copy)]
enum WonderLabel {
	Title,
	OwnerLabel,
	YearLabel,
	CityLabel,
	BuilderLabel,
}

// The colours are RGB555's: the originals ask `JGLSys::screen_mask` (slot 0xb4)
// for each, even black, which answers 0 (jgl's surface format).
const BLACK: u32 = 0x80000000;

fn screen<'a>(cx: &'a UiCx<'_>, id: WindowId) -> &'a WonderWindow {
	cx.ui.windows.part::<WonderWindow>(id)
}

fn screen_mut<'a>(cx: &'a mut UiCx<'_>, id: WindowId) -> &'a mut WonderWindow {
	cx.ui.windows.part_mut::<WonderWindow>(id)
}

fn surface(id: WindowId) -> SurfaceAt {
	SurfaceAt::Form(id)
}

/// The last first page: two rows across, six to a page.
fn last_page(count: i32) -> i32 {
	(count - 7) / 2 + 1
}

/// The first of the page's boxes that holds a place, or -1.
fn row_at(cx: &UiCx<'_>, id: WindowId, x: i32, y: i32) -> i32 {
	for k in 0..6 {
		let screen_data = &screen(cx, id).boxes[k];
		if x >= screen_data.left
			&& x <= screen_data.right
			&& y <= screen_data.bottom
			&& y >= screen_data.top
		{
			return k as i32;
		}
	}
	-1
}

fn close_screen(cx: &mut UiCx<'_>, id: WindowId) {
	dispatch::release_modal(cx, id);
	dispatch::hide(cx, id);
	GraphicWindow::close(cx, id);
}

fn set_font(cx: &mut UiCx<'_>, id: WindowId, font: Option<civ3_engine::drawing::FontRef>) {
	let s = &mut cx.ui.windows.part_mut::<GraphicWindow>(id).surface;
	s.set_font(cx.es, font, None, None, None);
}

fn set_style(cx: &mut UiCx<'_>, id: WindowId, color: u32) {
	let s = &mut cx.ui.windows.part_mut::<GraphicWindow>(id).surface;
	s.set_text_color(color, u32::MAX, 2, 2);
}

fn temp_clear(cx: &mut UiCx<'_>) {
	cx.es.temp_str.data_mut()[0] = 0;
}

fn temp(cx: &UiCx<'_>) -> Vec<u8> {
	cx.es.temp_str.view().to_vec()
}

fn label(cx: &UiCx<'_>, id: WindowId, which: WonderLabel) -> civ3_base::FixedString<0x104> {
	screen(cx, id).labels[which as usize]
}

/// A game's label, as the text buffer gives it, or none.
fn game_label(cx: &UiCx<'_>, offset: u32) -> Vec<u8> {
	labels::get(cx.gs, cx.es, offset)
		.unwrap_or_default()
		.to_vec()
}

/// Whether a city of the player's builds the wonder.
pub fn player_building_wonder(gs: &GameState, player_slot: i32, building: i32) -> bool {
	let id = player(gs, player_slot as u32).id;
	for k in 0..=gs.city_list.last {
		let Some(city) = gs.city_list.object(k) else {
			continue;
		};
		let city = &gs.cities[city];
		if i32::from(city.owner) == id && city.order.r#type == 1 && city.order.id == building {
			return true;
		}
	}
	false
}

impl WonderSplash {
	/// `void on_redraw()`, slot 0x58: its picture, tinted while it fades in and
	/// marked done once it has, its text and its name, in a grey that
	/// darkens as it fades in.
	pub fn on_redraw(cx: &mut UiCx<'_>, id: WindowId) {
		let colour = clear_colour(cx, surface(id));
		GraphicWindow::fill(cx, id, colour);
		let (background, picture, mut movie) = {
			let splash = cx.ui.windows.part::<WonderSplash>(id);
			(splash.background, splash.picture, splash.movie)
		};
		if let Some(background) = background {
			draw_sprite(cx, background, surface(id), 0, 0, None);
		}
		GraphicWindow::fill_area(cx, id, &mut movie, BLACK);
		let (left, top) = (movie.left as u32, movie.top as u32);
		let fade = cx.ui.windows.part::<WonderSplash>(id).fade;
		if let Some(picture) = picture {
			sprite_onto(cx, picture, surface(id), |calls, s, d| {
				let es = civ3_engine::pcx::BufferOwner::es(calls);
				if fade.get() == 1.0 {
					s.draw_254(es, Some(d), left, top, None)
				} else {
					s.draw_translucent(es, Some(d), left, top, fade.stored(), None, 0)
				}
			});
		}
		let splash = cx.ui.windows.part_mut::<WonderSplash>(id);
		if splash.fade.get() >= 1.0 {
			splash.fade.set(1.0);
			splash.faded = 1;
		}
		let font = font_get(cx, 0x10, 0);
		set_font(cx, id, font);
		set_style(cx, id, BLACK);
		let text = cx.ui.windows.part::<WonderSplash>(id).text;
		Buffer::draw_wrapped_at(cx, surface(id), Some(text.view()), 0x133, 0x21f, 0x154);
		temp_clear(cx);
		let font = font_get(cx, 0x18, 0);
		set_font(cx, id, font);
		let building = cx.ui.windows.part::<WonderSplash>(id).building;
		let name = scenario::building(cx.gs, building).name;
		cx.es.temp_append(name.view());
		// From white as it starts to black as it has faded in.
		let splash = cx.ui.windows.part::<WonderSplash>(id);
		let mut level = 0u32;
		if splash.faded == 0 {
			let fade = f64::from(splash.fade.get());
			level = ftol(255.0 - fade * 255.0) as u32 & 0xff;
		}
		let five = level >> 3;
		let color = BLACK | five << 10 | five << 5 | five;
		set_style(cx, id, color);
		let text = temp(cx);
		Buffer::draw_text_centered(
			cx,
			surface(id),
			&text,
			0x14e,
			0x1bc,
			0x161,
			text.len() as i32,
		);
	}
}

impl WonderWindow {
	/// `void on_redraw()`, slot 0x58: its background, title and the page of
	/// rows, and its scroll bar where the rows pass a page.
	pub fn on_redraw(cx: &mut UiCx<'_>, id: WindowId) {
		let mut lines = std::mem::take(&mut cx.es.opengl_renderer);
		cx.with_surface(surface(id), |calls, s| {
			lines.set_draw_surface(civ3_engine::pcx::BufferOwner::es(calls), Some(s));
		});
		cx.es.opengl_renderer = lines;
		let background = screen(cx, id).background.0;
		draw_sprite(cx, background, surface(id), 0, 0, None);
		let font = font_get(cx, 0x18, 0);
		set_font(cx, id, font);
		set_style(cx, id, BLACK);
		temp_clear(cx);
		let title = label(cx, id, WonderLabel::Title);
		cx.es.temp_append(title.view());
		text_spread(cx.es.temp_str.data_mut(), 0x20, 2);
		let mut b = UiRect {
			left: 0xf7,
			top: 0x15,
			right: 0x309,
			bottom: 0x2f,
		};
		let text = temp(cx);
		Buffer::draw_text_in_rect(cx, surface(id), &text, &mut b, text.len() as i32);
		WonderWindow::fill(cx, id);
		let count = screen(cx, id).count;
		let bar = screen(cx, id).scroll.id;
		if count > 6 {
			ScrollBar::set_range(cx, bar, 0, last_page(count));
			let top = screen(cx, id).top;
			ScrollBar::set_position(cx, bar, top);
			dispatch::show(cx, bar, 0);
		} else {
			dispatch::hide(cx, bar);
		}
	}

	/// Its rows counted anew (0x1f30) and those of the page drawn: each
	/// wonder that a player in the game has, then the same wonder that a
	/// city of that player builds, where the screen's player knows that
	/// player.
	pub fn fill(cx: &mut UiCx<'_>, id: WindowId) {
		let screen_data = screen_mut(cx, id);
		screen_data.count = 0;
		screen_data.shown = [-1; 6];
		let mut shown = 0usize;
		let mut row = |cx: &mut UiCx<'_>, player_slot: i32, building_id: i32, building_it: bool| {
			let (top, count) = (screen(cx, id).top, screen(cx, id).count);
			if count >= top + top && count < top + top + 6 {
				WonderWindow::draw_row(cx, id, player_slot, building_id, building_it);
				screen_mut(cx, id).shown[shown] = building_id;
				shown += 1;
			}
			screen_mut(cx, id).count += 1;
		};
		for building_id in 0..cx.gs.scenario.building_count {
			if scenario::building(cx.gs, building_id).characteristics & Building::WONDER == 0 {
				continue;
			}
			for player_slot in 0..32 {
				let who = player(cx.gs, player_slot as u32);
				if cx.gs.game.active_players & (1u32 << (who.id & 31)) == 0 {
					continue;
				}
				if Leader::has_wonder(cx.gs, player_slot, building_id) {
					row(cx, player_slot, building_id, false);
				}
				if !player_building_wonder(cx.gs, player_slot, building_id) {
					continue;
				}
				let me = cx.ui.screen_player();
				if me == player_slot
					|| player(cx.gs, me as u32).contact[player_slot as usize] & 1 != 0
				{
					row(cx, player_slot, building_id, true);
				}
			}
		}
	}

	/// A row: the player's colour and leader, the wonder's picture and
	/// name, and who has it and since when, or who builds it and where.
	pub fn draw_row(
		cx: &mut UiCx<'_>,
		id: WindowId,
		player_id: i32,
		building: i32,
		building_it: bool,
	) {
		// The picture's surface and sprite, where the original's frame has
		// them.
		let mut picture = Buffer::new(cx);
		let mut sprite = Sprite::new();
		let count = screen(cx, id).count;
		let y = 202 * (count / 2 - screen(cx, id).top);
		let x = if count % 2 != 0 { 0x192 } else { 0 };
		let draw = |cx: &mut UiCx<'_>, what: SpriteRef, at_x: i32, at_y: i32| {
			draw_sprite(cx, what, surface(id), at_x as u32, at_y as u32, None);
		};
		let b = UiRect {
			left: x + 0x7c,
			top: y + 0x6f,
			right: x + 0x7c + 0x14e,
			bottom: y + 0x6f + 0xa9,
		};
		let (row_back, row_front) = (screen(cx, id).row_back.0, screen(cx, id).row_front.0);
		draw(cx, row_back, x + 0x68, y + 0x64);
		let color = Leader::color(&mut cx.rules(), player_id);
		if let Some(jgl) = cx.ui.windows.part::<GraphicWindow>(id).surface.jgl_buffer {
			let (state, mut global) = jgl_and_global(cx.es);
			JglBuffer::tint(
				state,
				jgl,
				Some(&b),
				color as i32,
				0x32,
				as_holder(&mut global),
			);
		}
		draw(cx, row_front, x + 0x68, y + 0x64);
		// The player's civilization's head, by its era.
		let who = player(cx.gs, player_id as u32);
		let head = 3 * ((who.era as u32).wrapping_add(4u32.wrapping_mul(who.race as u32)));
		let leader = cx.ui.leader_pictures[head as usize];
		sprite_onto(cx, leader, surface(id), |calls, s, d| {
			s.draw_scaled(
				calls,
				Some(d),
				(x + 0x18a) as u32,
				(y + 0x75) as u32,
				1,
				1,
				2,
				None,
			)
		});
		let art_name = BuildingIcon::file_name(cx, building, player_id, true);
		let path = Art::resolve(cx, &art_name);
		let (art_x, art_y) = (x + 0x83, y + 0x94);
		if picture.load_pcx(cx, &path, None, 0, 0x100, 2) == 0 {
			sprite.extract(cx.es, Some(&picture), 0, 0, 0x80, 0x80, 1, 1);
			cx.with_surface(surface(id), |calls, s| {
				sprite.draw(calls, Some(s), art_x as u32, art_y as u32, None)
			});
			picture.close(cx.es);
		}
		let lines = &mut cx.es.opengl_renderer;
		lines.set_line_alpha(0xff);
		lines.set_line_color(BLACK);
		lines.set_line_width(1);
		lines.draw_line(art_x - 1, art_y, art_x + 0x81, art_y);
		lines.draw_line(art_x, art_y, art_x, art_y + 0x80);
		lines.draw_line(art_x - 1, art_y + 0x80, art_x + 0x7f, art_y + 0x80);
		lines.draw_line(art_x + 0x80, art_y, art_x + 0x80, art_y + 0x80);
		set_style(cx, id, BLACK);
		let big = font_get(cx, 0x10, 1);
		temp_clear(cx);
		let name = scenario::building(cx.gs, building).name;
		cx.es.temp_append(name.view());
		let text = temp(cx);
		Buffer::draw_text_centered_in(
			cx,
			surface(id),
			big,
			&text,
			(x + 0x68) as u32,
			(y + 0x7c) as u32,
			0x172,
			text.len() as i32,
		);
		let text_x = x + 0x118;
		let mut text_y = y + 0xba;
		temp_clear(cx);
		// The player's city that builds or has it. Without one, the last
		// slot's city, whoever's, as the original's register holds it on
		// leaving its walk. The list is never empty here: the fill draws a
		// row only for a city it found. The original then keeps the player
		// in that register.
		let mut at = None;
		for k in 0..=cx.gs.city_list.last {
			at = cx.gs.city_list.object(k);
			let Some(city) = at else {
				continue;
			};
			let city_data = &cx.gs.cities[city];
			if i32::from(city_data.owner) != player_id {
				continue;
			}
			if city_data.order.r#type == 1 && city_data.order.id == building {
				break;
			}
			if City::has_improvement(cx.gs, city, building, true) {
				break;
			}
		}
		let city = at.expect("the fill draws a row only for a city it found");
		if let Some(phone) = cx.ui.phone.as_mut() {
			let slot = (count - 2 * cx.ui.windows.part::<WonderWindow>(id).top) as usize;
			phone.reports.wonders[slot] =
				(player_id, cx.gs.cities[city].id, building_it, color as u16);
		}
		let small = font_get(cx, 0xc, 0);
		if City::has_improvement(cx.gs, city, building, true) {
			let owner = label(cx, id, WonderLabel::OwnerLabel);
			cx.es.temp_append(owner.view());
			cx.es.temp_append(STR_SPACE.get());
			let noun = Leader::civ_noun(&mut cx.rules(), player_id);
			cx.es.temp_append(&noun);
			let text = temp(cx);
			Buffer::draw_text_at(
				cx,
				surface(id),
				small,
				&text,
				text_x as u32,
				text_y as u32,
				text.len() as i32,
			);
		}
		text_y += 0x19;
		temp_clear(cx);
		if !building_it {
			// The year it was built in, and BC or AD.
			let year_label = label(cx, id, WonderLabel::YearLabel);
			cx.es.temp_append(year_label.view());
			cx.es.temp_append(STR_SPACE.get());
			let year = cx.gs.cities[city]
				.buildings
				.entries
				.as_ref()
				.expect("a city's buildings are made with the scenario's")[building as usize]
				.year;
			let end = cx.es.temp_str.view().len();
			write_decimal(
				&mut cx.es.temp_str.data_mut()[end..],
				if year < 0 { year.wrapping_neg() } else { year },
			);
			cx.es.temp_append(STR_SPACE.get());
			let era = game_label(cx, if year < 0 { 0x4a8 } else { 0x4ac });
			cx.es.temp_append(&era);
			set_font(cx, id, small);
			let text = temp(cx);
			Buffer::draw_wrapped_at(cx, surface(id), Some(&text), text_x, text_y, 0xae);
		} else {
			let builder = label(cx, id, WonderLabel::BuilderLabel);
			cx.es.temp_append(builder.view());
			cx.es.temp_append(STR_SPACE.get());
			let owner = i32::from(cx.gs.cities[city].owner);
			let noun = Leader::civ_noun(&mut cx.rules(), owner);
			cx.es.temp_append(&noun);
			set_font(cx, id, small);
			let text = temp(cx);
			Buffer::draw_wrapped_at(cx, surface(id), Some(&text), text_x, text_y - 0x19, 0xae);
		}
		text_y += 0x19;
		temp_clear(cx);
		let city_label = label(cx, id, WonderLabel::CityLabel);
		cx.es.temp_append(city_label.view());
		cx.es.temp_append(STR_SPACE.get());
		let name = cx.gs.cities[city].name;
		cx.es.temp_append(name.view());
		let text = temp(cx);
		Buffer::draw_text_at(
			cx,
			surface(id),
			small,
			&text,
			text_x as u32,
			text_y as u32,
			text.len() as i32,
		);
		// Then the sprite's destructor and the picture's.
		sprite.destruct(cx.es);
		picture.destruct(cx);
	}

	/// `uint32_t on_key_click(uint32_t, int32_t)`, slot 0x8c: Escape and Enter
	/// close it; a function key but F7 closes it too and is kept (0x1f4c)
	/// for what opened the screen.
	pub fn on_key_click(cx: &mut UiCx<'_>, id: WindowId, key: i32) -> u32 {
		if key == 0x1b || key == 0xd {
			close_screen(cx, id);
		}
		// F1 to F12.
		if (key.wrapping_sub(0x70) as u32) <= 0xb && key != 0x76 {
			close_screen(cx, id);
			screen_mut(cx, id).kept_key = key as u32;
		}
		1
	}

	/// A click on a row with a wonder opens its page of the Civilopedia.
	pub fn click(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) {
		let k = row_at(cx, id, x, y);
		if k < 0 {
			return;
		}
		let screen_data = screen(cx, id).shown[k as usize];
		if screen_data <= 0 {
			return;
		}
		let kind = civilopedia_kind(cx.gs, screen_data as u32);
		let civilopedia = cx.ui.civilopedia.id;
		let entry = Civilopedia::entry_index(cx.ui, civilopedia, screen_data, kind as i32) as u32;
		Civilopedia::view_entry(cx, civilopedia, entry as i32, true);
	}

	/// Its scroll bar moved: its first row.
	pub fn scrolled(cx: &mut UiCx<'_>, id: WindowId, position: i32) {
		screen_mut(cx, id).top = position;
		dispatch::redraw(cx, id);
	}

	/// Its button (id 4) closes it.
	pub fn button(cx: &mut UiCx<'_>, id: WindowId, button: i32) {
		if button == 4 {
			close_screen(cx, id);
		}
	}

	/// The mouse's wheel: a row of two up or down, within the pages.
	pub fn wheel(cx: &mut UiCx<'_>, id: WindowId, delta: i32, x: u32, y: u32) {
		let _ = (x, y);
		let top = screen(cx, id).top;
		if delta > 0 {
			if top <= 0 {
				return;
			}
			screen_mut(cx, id).top = top - 1;
		} else {
			if top >= last_page(screen(cx, id).count) {
				return;
			}
			screen_mut(cx, id).top = top + 1;
		}
		dispatch::redraw(cx, id);
	}

	/// `void on_mouse_move(uint32_t, uint32_t)`, slot 0x6c: the hand cursor
	/// over a row with a wonder, where the game's preference has it.
	pub fn on_mouse_move(cx: &mut UiCx<'_>, id: WindowId, raw_x: u32, raw_y: u32) {
		let (x, y) = (raw_x as i32, raw_y as i32);
		let k = row_at(cx, id, x, y);
		if k >= 0 && screen(cx, id).shown[k as usize] > 0 {
			if cx.gs.game.preferences & Game::CIVILOPEDIA_BOOK_CURSOR == 0
				|| screen(cx, id).hand != 0
			{
				return;
			}
			let (sprite, hot_x, hot_y) = (
				cx.ui.cursor_sprites[13],
				cx.ui.cursor_hot_x[13],
				cx.ui.cursor_hot_y[13],
			);
			Window::set_cursor_image(cx, id, Some(sprite), hot_x, hot_y);
			screen_mut(cx, id).hand = 1;
		} else if screen(cx, id).hand != 0 {
			Window::set_cursor(cx, id, Window::ARROW_CURSOR);
			screen_mut(cx, id).hand = 0;
		}
	}

	/// (0x005d0520) Its art (the background, a row's box and the box's
	/// overlay, each of the scenario's), its window, 1024 by 768 in the
	/// screen's middle, its five labels (labels.txt's WONDER_WIN), no rows
	/// shown, its scroll bar made and closed at the top, its six rows' boxes
	/// (two across, three down) and its button (id 4, the advisors' close
	/// sprites, "Exit" its tooltip) made and closed. 1.
	pub fn init(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		// The surface and the text reader, where the original's frame has
		// them.
		let mut surface_storage = Buffer::new(cx);
		let mut reader = TextReader::new();
		let art = |cx: &mut UiCx<'_>,
		           buffer: &mut Buffer,
		           name: &[u8],
		           sprite: SpriteRef,
		           w: i32,
		           h: i32| {
			let path = Art::resolve(cx, name);
			buffer.load_pcx(cx, &path, None, 0, 0x100, 2);
			cut_from(cx, sprite, buffer, 0, 0, w, h, 1, 1);
		};
		let (background, row_back, row_front) = {
			let screen_data = screen(cx, id);
			(
				screen_data.background.0,
				screen_data.row_back.0,
				screen_data.row_front.0,
			)
		};
		art(
			cx,
			&mut surface_storage,
			STR_ART_WONDERS_BACKGROUND,
			background,
			0x400,
			0x300,
		);
		art(
			cx,
			&mut surface_storage,
			STR_ART_WONDERS_BOX,
			row_back,
			0x172,
			200,
		);
		art(
			cx,
			&mut surface_storage,
			STR_ART_WONDERS_BOX_OVERLAY,
			row_front,
			0x172,
			200,
		);
		surface_storage.close(cx.es);
		let centred = |dimension: i32, size: i32| (dimension - size) / 2;
		let main_screen = cx.ui.console.id;
		let (width, height) = (cx.gs.scenario.screen_width, cx.gs.scenario.screen_height);
		GraphicWindow::init(
			cx,
			id,
			centred(width, 0x400),
			centred(height, 0x300),
			0x400,
			0x300,
			None,
			0x20,
			Some(main_screen),
			None,
			None,
		);
		for k in 0..5 {
			screen_mut(cx, id).labels[k].data_mut()[0] = 0;
		}
		reader.init(0x104);
		let file = cx.es.labels_file.get();
		let labels_path = Art::resolve(cx, file);
		if !reader.open(cx.es, Some(&labels_path), Some(STR_WONDER_WIN)) {
			for k in 0..5 {
				let line = line_or_empty(reader.read_line());
				civ3_io::cp1252::copy_bounded(screen_mut(cx, id).labels[k].data_mut(), &line);
			}
		}
		reader.close();
		screen_mut(cx, id).shown = [-1; 6];
		let bar = screen(cx, id).scroll.id;
		ScrollBar::create(cx, bar, 0x38c, 100, 0x14, 0x25c, Some(id), 0, 0);
		dispatch::hide(cx, bar);
		screen_mut(cx, id).top = 0;
		for k in 0..6 {
			let (column, row) = (k % 2, (k / 2) as i32);
			screen_mut(cx, id).boxes[k] = UiRect {
				left: if column != 0 { 0x1fa } else { 0x68 },
				top: row * 0xca + 100,
				right: if column != 0 { 0x36c } else { 0x1da },
				bottom: row * 0xca + 300,
			};
		}
		let button = screen(cx, id).close_button.id;
		FlatButton::create_button(cx, button, None, 4, 0x3b8, 0x2ce, 0x48, 0x30, Some(id), 0);
		let pictures = cx.ui.advisor_close_sprites;
		cx.ui.windows.part_mut::<FlatButton>(button).images = pictures.map(Some);
		temp_clear(cx);
		let exit = game_label(cx, 0x6f0);
		cx.es.temp_str.assign(&exit);
		let tip = temp(cx);
		FlatButton::set_bubble_text(cx, button, Some(&tip));
		dispatch::hide(cx, button);
		reader.destruct();
		surface_storage.destruct(cx);
		1
	}

	/// (0x005d08a0) The screen shown and run: the right-click menu dismissed
	/// in a network game, no key kept, the screen set up and opened with its
	/// button, the popups closed and the screen run; then a key it kept
	/// posted to the game's window, and forgotten.
	pub fn show(cx: &mut UiCx<'_>, id: WindowId) {
		let menu = cx.ui.right_click_menu.id;
		if is_multiplayer(cx.gs) && Window::shown(cx, menu) != 0 {
			window_dismiss(cx, menu);
		}
		screen_mut(cx, id).kept_key = 0;
		WonderWindow::init(cx, id);
		window_show(cx, id, 0);
		let button = screen(cx, id).close_button.id;
		dispatch::show(cx, button, 0);
		close_popups(cx, false);
		dispatch::set_modal(cx, id, 0, None, None);
		let key = screen(cx, id).kept_key;
		if key != 0 {
			civ3_window::post_key_down(key);
			screen_mut(cx, id).kept_key = 0;
		}
	}

	/// The screen's vtables, as its constructor and destructor write them.
	fn set_class(cx: &mut UiCx<'_>, id: WindowId) {
		cx.ui.windows.window_mut(id).vtable = civ3_base::vtable!(WONDER_WINDOW_VTABLE);
		cx.ui
			.windows
			.part_mut::<GraphicWindow>(id)
			.surface
			.buffer_vtable = BufferClass {
			vtable: civ3_base::vtable!(WONDER_WINDOW_PART_VTABLE),
			owner_window: Some(id),
		};
	}

	/// Its constructor, its members': its form, its three sprites (0x574,
	/// 0x5a0 and 0x5cc), its scroll bar (0x5f8) and its button (0x1f54), and
	/// its vtables.
	pub fn construct(cx: &mut UiCx<'_>, id: WindowId) {
		GraphicWindow::construct(cx, id);
		WonderWindow::set_class(cx, id);
		let (sprites, bar, button) = {
			let screen_data = screen(cx, id);
			(
				[
					screen_data.background.0,
					screen_data.row_back.0,
					screen_data.row_front.0,
				],
				screen_data.scroll.id,
				screen_data.close_button.id,
			)
		};
		for sprite in sprites {
			cx.es.sprites[sprite] = Sprite::new();
		}
		ScrollBar::construct(cx, bar);
		FlatButton::construct(cx, button);
	}

	/// Its destructor, its members': its button, its scroll bar and its
	/// sprites, then its form's.
	pub fn destruct(cx: &mut UiCx<'_>, id: WindowId) {
		WonderWindow::set_class(cx, id);
		let (sprites, bar, button) = {
			let screen_data = screen(cx, id);
			(
				[
					screen_data.background.0,
					screen_data.row_back.0,
					screen_data.row_front.0,
				],
				screen_data.scroll.id,
				screen_data.close_button.id,
			)
		};
		FlatButton::destruct(cx, button);
		ScrollBar::destruct(cx, bar);
		for &sprite in sprites.iter().rev() {
			let mut lent = std::mem::take(&mut cx.es.sprites[sprite]);
			lent.destruct(cx.es);
			cx.es.sprites[sprite] = lent;
		}
		GraphicWindow::destruct(cx, id);
	}

	/// `void delete_instance(uint32_t)`, slot 0x0: its destructor, and its
	/// storage freed where `free`.
	pub fn delete_instance(cx: &mut UiCx<'_>, id: WindowId, free: bool) {
		WonderWindow::destruct(cx, id);
		if free {
			cx.ui.windows.free(cx.es, id);
		}
	}

	/// `void delete_owned(uint32_t)`: the same through the vtable of the
	/// form's surface, at 0x274.
	pub fn delete_owned(cx: &mut UiCx<'_>, id: WindowId, free: bool) {
		WonderWindow::delete_instance(cx, id, free);
	}
}
