//! The City View's window (`crate::aerial_view`): its life and its art's
//! freeing, its opening, its city's site and plan, and its methods.

use civ3_base::literals::source::STR_NONE;
use civ3_engine::flc::{Sprite, SpriteRef};
use civ3_engine::pcx::{Buffer, BufferOwner};
use civ3_engine::regions::{UiRect, WindowId};
use civ3_game::audio_policy::play_civ_sound;
use civ3_game::biq::building::civilopedia_kind;
use civ3_game::city::{City, CityRef};
use civ3_game::game::Game;
use civ3_game::map::Tile;
use civ3_game::map::map::neighbor_offset;
use civ3_game::state::{GameState, map, player, scenario};

use crate::aerial_view::CityView;
use crate::aerial_view_parts::lot;
use crate::civilopedia::Civilopedia;
use crate::controls::FlatButton;
use crate::controls::ui_styles::font_get;
use crate::dispatch;
use crate::engine::form::{GraphicWindow, SurfaceAt, Window};
use crate::engine::text::text_markup::SurfaceTextMarkup;
use crate::engine::window::window_statics::{ExitDestroyer, at_exit};
use crate::engine::window::window_tooltip::tooltip_hide;
use crate::popup::popup_reset::close_popups;
use crate::state::UiCx;

/// The keys that close it.
const KEY_ESCAPE: i32 = 0x1b;
const KEY_RETURN: i32 = 0xd;

fn view<'a>(cx: &'a UiCx<'_>, id: WindowId) -> &'a CityView {
	cx.ui.windows.part::<CityView>(id)
}

fn view_mut<'a>(cx: &'a mut UiCx<'_>, id: WindowId) -> &'a mut CityView {
	cx.ui.windows.part_mut::<CityView>(id)
}

/// The hit map's pixel under (x, y), a building's index or 255 off them,
/// which `hovered` takes (-1 for 255).
fn pixel_under(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) -> u32 {
	let hit_map = view(cx, id).hit_map.0;
	let mut map = std::mem::take(&mut cx.es.surfaces[hit_map]);
	let pixel = map.get_pixel(cx.es, x as u32, y as u32);
	cx.es.surfaces[hit_map] = map;
	let v = view_mut(cx, id);
	v.hovered = pixel as i32;
	if pixel == 0xff {
		v.hovered = -1;
	}
	pixel
}

fn arrow_back(cx: &mut UiCx<'_>, id: WindowId) {
	if view(cx, id).cursor_set == 0 {
		return;
	}
	Window::set_cursor(cx, id, Window::ARROW_CURSOR);
	view_mut(cx, id).cursor_set = 0;
}

/// The building's page of the Civilopedia, after its sound (a click's,
/// which a right click asks for as the left one does).
fn open_page(cx: &mut UiCx<'_>, building_id: i32) {
	let kind = civilopedia_kind(cx.gs, building_id as u32);
	let pedia = cx.ui.civilopedia.id;
	let link = Civilopedia::entry_index(cx.ui, pedia, building_id, kind as i32);
	Civilopedia::view_entry(cx, pedia, link, true);
}

/// The background's terrain for the city's tile's base terrain.
fn terrain_for(gs: &GameState, x: i32, y: i32) -> i32 {
	let tile = map::tile_at(gs, x, y);
	match gs.tiles[tile].base_terrain() {
		Tile::DESERT => CityView::DESERT,
		Tile::PLAINS => CityView::PLAINS,
		Tile::TUNDRA => CityView::TUNDRA,
		_ => CityView::GRASSLAND,
	}
}

/// A sprite of the heap deleted (its vtable's slot 0), where there is one.
pub fn delete_sprite(cx: &mut UiCx<'_>, sprite: Option<SpriteRef>) {
	let Some(sprite) = sprite else {
		return;
	};
	if let Some(mut s) = cx.es.sprites.remove(sprite) {
		s.destruct(cx.es);
	}
}

/// A slot of the view's deleted (`delete_sprite`), and cleared.
macro_rules! delete {
	($cx:expr, $id:expr, $($slot:tt)+) => {{
		let sprite = view_mut($cx, $id).$($slot)+.take();
		delete_sprite($cx, sprite);
	}};
}

/// Whether the plan's table has a lot of building `building_id`: of its 13 rows of
/// 17 lots, or, as the original reads 14 rows of 18 at the table's stride,
/// also the next row's first lot after each row and the next plan's first
/// row and lot after them.
fn has_lot(cx: &UiCx<'_>, layout: i32, building_id: i32, overread: bool) -> bool {
	let extra = i32::from(overread);
	(0..CityView::ROWS + extra).any(|row| {
		(0..CityView::COLUMNS + extra).any(|column| lot(cx.ui, layout, row, column) == building_id)
	})
}

/// The held sprite's destructor, of a sprite the engine's arena holds.
fn destruct_sprite(cx: &mut UiCx<'_>, sprite: SpriteRef) {
	let mut s = std::mem::take(&mut cx.es.sprites[sprite]);
	s.destruct(cx.es);
	cx.es.sprites[sprite] = s;
}

impl CityView {
	/// The view's constructor, its members': its form, its close button,
	/// its hit map, its background, its spare sprite and its terrain's
	/// sprites. The original's also constructs a sprite at 0x1820, the fifth
	/// piece's place: its vtable in pieces[4] and its other fields over
	/// pieces[5] to pieces[13]. Nothing reads them before the start-up's
	/// `CityView::init` zeroes all fourteen pieces, and the destructor's
	/// release of what is left there reads only pieces the art's freeing
	/// has cleared, so neither is written here.
	pub fn construct(cx: &mut UiCx<'_>, id: WindowId) {
		GraphicWindow::construct(cx, id);
		set_vtables(cx, id);
		let view_data = view(cx, id);
		let (close, hit_map, background, spare) = (
			view_data.close_button.id,
			view_data.hit_map.0,
			view_data.background.0,
			view_data.spare_sprite.0,
		);
		let terrain = view_data.terrain_sprites;
		FlatButton::construct(cx, close);
		let surface = Buffer::new(cx);
		cx.es.surfaces[hit_map] = surface;
		cx.es.sprites[background] = Sprite::new();
		cx.es.sprites[spare] = Sprite::new();
		for row in terrain {
			for sprite in row {
				cx.es.sprites[sprite.0] = Sprite::new();
			}
		}
	}

	/// Its destructor: the art freed, then its members' destructors. The
	/// original releases the sprite at the fifth piece's place between the
	/// spare sprite's and the background's: after `free_art` its JGL
	/// sprite, path and palette (pieces[5] to pieces[7]) are none, so it
	/// frees nothing, and its size and origin (pieces[8] to pieces[13]) are
	/// zero, which it writes again.
	pub fn destruct(cx: &mut UiCx<'_>, id: WindowId) {
		set_vtables(cx, id);
		CityView::free_art(cx, id);
		let view_data = view(cx, id);
		let (close, hit_map, background, spare) = (
			view_data.close_button.id,
			view_data.hit_map.0,
			view_data.background.0,
			view_data.spare_sprite.0,
		);
		let terrain = view_data.terrain_sprites;
		for row in terrain.iter().rev() {
			for sprite in row.iter().rev() {
				destruct_sprite(cx, sprite.0);
			}
		}
		destruct_sprite(cx, spare);
		destruct_sprite(cx, background);
		cx.with_surface(SurfaceAt::Engine(hit_map), |calls, s| s.destruct(calls));
		FlatButton::destruct(cx, close);
		GraphicWindow::destruct(cx, id);
	}

	/// The art freed (0x00407a70; the scenario's run, as the game ends, and the
	/// destructor): every sprite of the heap deleted but the one at the
	/// walls' fifth place, which the destructor releases in place, and no
	/// building's art taken.
	pub fn free_art(cx: &mut UiCx<'_>, id: WindowId) {
		for k in 0..CityView::ART_SLOTS as usize {
			let v = view_mut(cx, id);
			v.art_taken[k] = 0;
			v.art_of[k] = CityView::NO_ART;
			delete!(cx, id, building_sprites[k]);
			delete!(cx, id, building_shadows[k]);
		}
		for k in 0..8 {
			delete!(cx, id, plot_sprites[k]);
			delete!(cx, id, plot_shadows[k]);
		}
		for k in 0..6 {
			delete!(cx, id, low_tower_sprites[k]);
			delete!(cx, id, low_tower_shadows[k]);
			if k < 4 {
				delete!(cx, id, high_tower_sprites[k]);
				delete!(cx, id, high_tower_shadows[k]);
			}
		}
		for k in 0..12 {
			delete!(cx, id, house_sprites[k]);
			delete!(cx, id, house_shadows[k]);
		}
		for k in 0..18 {
			delete!(cx, id, road_sprites[k]);
		}
		// The fifth piece is left where the original's destructor releases
		// the sprite it constructed in its place (`CityView::destruct`).
		// (The original then deletes the third and fourth pieces again where
		// they are not null, which this loop has made them.)
		for k in 0..14 {
			if k != 4 {
				delete!(cx, id, pieces[k]);
			}
		}
	}

	/// The art released (0x00415ed0; the start-up, and the close button and keys as it
	/// closes): the hit map's surface, the roads', buildings', houses' and
	/// walls' sprites, and no building hovered; the plots' and towers' stay.
	pub fn clean_memory(cx: &mut UiCx<'_>, id: WindowId) {
		let hit_map = view(cx, id).hit_map.0;
		let mut map = std::mem::take(&mut cx.es.surfaces[hit_map]);
		map.close(cx.es);
		cx.es.surfaces[hit_map] = map;
		view_mut(cx, id).hovered = -1;
		for k in 0..18 {
			delete!(cx, id, road_sprites[k]);
		}
		for k in 0..CityView::ART_SLOTS as usize {
			delete!(cx, id, building_sprites[k]);
			delete!(cx, id, building_shadows[k]);
		}
		for k in 0..12 {
			delete!(cx, id, house_sprites[k]);
			delete!(cx, id, house_shadows[k]);
		}
		// (As in the art's freeing, the original deletes the third and fourth
		// pieces again, which are null by then.)
		for k in 0..14 {
			delete!(cx, id, pieces[k]);
		}
	}

	/// The size of the plan (0x00415cf0): the one the city's size gives (0 to the first
	/// city level's maximum, 1 to the second's, 2 above), or a larger one
	/// where the city has a building that the largest plan has a lot for and
	/// its own has none (its search reads one row and one lot past the plan,
	/// into the next plan's table and, for the largest, what follows it).
	pub fn determine_city_size(cx: &mut UiCx<'_>, id: WindowId) {
		let city = view(cx, id).city.expect("the City View's city");
		let max_size = |gs: &GameState, level: usize| gs.scenario.rules.city_level_max_size[level];
		let size = cx.gs.cities[city].population.size;
		let mut layout = if size > max_size(cx.gs, 1) {
			2
		} else {
			i32::from(size > max_size(cx.gs, 0))
		};
		// A plan lacks a building the city has where the largest plan has a
		// lot for it and the plan none. The original asks it of the largest
		// too (whether the city has each building, whose calls the tester
		// logs), which it takes either way.
		const LARGEST: i32 = 2;
		loop {
			let mut lacks = false;
			for building_id in 0..cx.gs.scenario.building_count {
				if view(cx, id).city_has(cx.gs, building_id)
					&& layout < LARGEST
					&& has_lot(cx, LARGEST, building_id, false)
					&& !has_lot(cx, layout, building_id, true)
				{
					lacks = true;
				}
			}
			if !lacks {
				break;
			}
			layout += 1;
		}
		view_mut(cx, id).layout = layout;
	}

	/// `void delete_instance(uint32_t)`, slot 0x0: the destructor, and the
	/// storage freed where `free`.
	pub fn delete_instance(cx: &mut UiCx<'_>, id: WindowId, free: bool) {
		CityView::destruct(cx, id);
		if free {
			cx.ui.windows.free(cx.es, id);
		}
	}

	/// `void delete_owned(uint32_t)`: the surface's deleting destructor,
	/// which jumps to the window's with the same flag.
	pub fn delete_owned(cx: &mut UiCx<'_>, id: WindowId, free: bool) {
		CityView::delete_instance(cx, id, free);
	}

	/// Opens the view on `city` (0x00407800; none, or a game set up for the
	/// scenario's editor, does nothing): its era, its art, its window over
	/// the middle of the screen, run until it closes.
	pub fn goto_city(cx: &mut UiCx<'_>, id: WindowId, city: Option<CityRef>) {
		let Some(target) = city else {
			return;
		};
		if cx.gs.scenario.game_setup.is_scenario != 0 {
			return;
		}
		let era = player(cx.gs, u32::from(cx.gs.cities[target].owner)).era;
		let v = view_mut(cx, id);
		v.cursor_set = 0;
		v.era = era;
		v.river_mouth = 0;
		CityView::set_city(cx, id, city);
		CityView::load_water_art(cx, id);
		let hit_map = view(cx, id).hit_map.0;
		cx.with_surface(SurfaceAt::Engine(hit_map), |calls, s| {
			s.init(calls, 0x400, 0x300, 8, 1, 0)
		});
		let width = cx.gs.scenario.screen_width;
		let height = cx.gs.scenario.screen_height;
		cx.with_surface(SurfaceAt::Engine(hit_map), |calls, s| {
			s.fill(calls.es(), 0, 0, width as u32, height as u32, 0xff)
		});
		let v = view_mut(cx, id);
		v.hovered = -1;
		v.last_hovered = -1;
		v.lot_override = [CityView::EMPTY; 13 * 17];
		v.landmark_twice = [-1; 0xff];
		let main_screen = cx.ui.console.id;
		GraphicWindow::init(
			cx,
			id,
			(width - 0x400) / 2,
			(height - 0x300) / 2,
			0x400,
			0x300,
			Some(STR_NONE),
			0x4020,
			Some(main_screen),
			None,
			None,
		);
		dispatch::show(cx, id, 0);
		close_popups(cx, false);
		dispatch::set_modal(cx, id, 0, None, None);
	}

	/// The city's site and art (0x00415b80): its plan's size, its culture's art, its
	/// terrain and water, the roads' and the buildings' art.
	pub fn set_city(cx: &mut UiCx<'_>, id: WindowId, city: Option<CityRef>) {
		view_mut(cx, id).city = city;
		let Some(city) = city else {
			return;
		};
		CityView::determine_city_size(cx, id);
		let race = player(cx.gs, u32::from(cx.gs.cities[city].owner)).race;
		let culture = scenario::civilization(cx.gs, race).culture_group;
		if view(cx, id).culture != culture {
			view_mut(cx, id).culture = culture;
		}
		CityView::compute_city_terrain_and_water(cx, id, city, true);
		CityView::load_roads(cx, id);
		CityView::load_buildings(cx, id);
		view_mut(cx, id).word_after_roads = 0;
	}

	/// The terrain and water around the city (`Water`) (0x004157a0), and whether the
	/// terrain changed, which reloads the background and the roads' art (the
	/// roads' grid made anew with them where `initial`).
	pub fn compute_city_terrain_and_water(
		cx: &mut UiCx<'_>,
		id: WindowId,
		city: CityRef,
		initial: bool,
	) -> bool {
		let (cx_, cy_) = {
			let city_data = &cx.gs.cities[city];
			(i32::from(city_data.x), i32::from(city_data.y))
		};
		// neighbor_offset's outputs.
		let (mut dx, mut dy) = (0, 0);
		let mut neighbour = |n: i32| {
			(dx, dy) = neighbor_offset(n);
			(cx_ + dx, cy_ + dy)
		};
		view_mut(cx, id).near_river = 0;
		let terrain_at =
			|gs: &GameState, x: i32, y: i32| gs.tiles[map::tile_at(gs, x, y)].terrain_type();
		// The water among the city's tile and the eight around it.
		let mut water_tiles = 0;
		for n in 0..9 {
			let (x, y) = neighbour(n);
			if cx.gs.scenario.map.in_bounds(x, y) && terrain_at(cx.gs, x, y) >= Tile::COAST {
				water_tiles += 1;
			}
		}
		// A river in the city's 21 tiles, one through a flood plain where the
		// city's own tile is desert or flood plain, and the sea within them
		// where none is next to the city.
		let (mut river, mut flood_plain, mut far_sea) = (false, false, false);
		for n in 0..21 {
			let (x, y) = neighbour(n);
			if !cx.gs.scenario.map.in_bounds(x, y) {
				continue;
			}
			let tile = map::tile_at(cx.gs, x, y);
			if cx.gs.tiles[tile].has_river() {
				river = true;
				view_mut(cx, id).near_river = 1;
				if terrain_at(cx.gs, x, y) == Tile::FLOOD_PLAIN {
					let own = terrain_at(cx.gs, cx_, cy_);
					if own == Tile::DESERT || own == Tile::FLOOD_PLAIN {
						flood_plain = true;
					}
				}
			}
			if water_tiles == 0 && terrain_at(cx.gs, x, y) >= Tile::COAST {
				far_sea = true;
			}
		}
		let terrain = terrain_for(cx.gs, cx_, cy_);
		let changed = view(cx, id).terrain != terrain;
		if changed {
			view_mut(cx, id).terrain = terrain;
			CityView::set_background_art(cx, id, !initial);
			CityView::load_roads(cx, id);
		}
		let mut water = if river && flood_plain {
			if water_tiles >= 1 {
				view_mut(cx, id).river_mouth = 1;
			}
			CityView::FLOOD_PLAIN
		} else if water_tiles >= 5 {
			CityView::WIDE_COAST
		} else if water_tiles >= 3 {
			CityView::COAST
		} else if water_tiles >= 1 {
			CityView::NARROW_COAST
		} else if river {
			if far_sea {
				CityView::RIVER_AND_SEA
			} else {
				CityView::BY_RIVER
			}
		} else {
			CityView::INLAND
		};
		if City::can_trade_via_water(cx.gs, city) {
			water += CityView::WATER_TRADE;
		}
		view_mut(cx, id).water = water;
		changed
	}

	/// `void on_redraw()`, slot 0x58 (0x00411610): where it is shown, its plan
	/// chosen, cleared to black, its background and terrain, its close
	/// button made in its box with the exit's pictures, and the roads, the
	/// water and the city.
	pub fn on_redraw(cx: &mut UiCx<'_>, id: WindowId) {
		if Window::shown(cx, id) == 0 {
			return;
		}
		CityView::determine_city_size(cx, id);
		// Black: the original asks `JGLSys::screen_mask` (slot 0xb4) first and
		// doesn't use the answer.
		GraphicWindow::fill(cx, id, 0x80000000);
		CityView::set_background_art(cx, id, false);
		let background = view(cx, id).background.0;
		cx.engine(|calls, ui| {
			calls.with_sprite(background, |calls, s| {
				let dest = &ui.windows.part::<GraphicWindow>(id).surface;
				s.draw_254(calls.es(), Some(dest), 0, 0, None);
			});
		});
		let (terrain, water) = (view(cx, id).terrain, view(cx, id).water);
		CityView::draw_water_art(cx, id, terrain, water);
		let close = view(cx, id).close_button.id;
		let close_box = view(cx, id).close_box;
		let (left, top) = (close_box[0], close_box[1]);
		FlatButton::create_button(
			cx,
			close,
			Some(STR_NONE),
			2,
			left,
			top,
			close_box[2] - left,
			close_box[3] - top,
			Some(id),
			0,
		);
		let exit = cx.ui.exit_x_sprites;
		let button = cx.ui.windows.part_mut::<FlatButton>(close);
		for (image, sprite) in button.images.iter_mut().zip(exit) {
			*image = Some(sprite);
		}
		dispatch::redraw(cx, close);
		CityView::plan_roads(cx, id);
		CityView::draw_roads(cx, id);
		CityView::draw_main_road(cx, id);
		CityView::draw_city(cx, id);
	}

	/// `void on_mouse_move(uint32_t, uint32_t)`, slot 0x6c (0x00415430): the building under
	/// the mouse named in a tip, with the city cursor and its sound, as the
	/// mouse comes onto it; the arrow back off them.
	pub fn on_mouse_move(cx: &mut UiCx<'_>, id: WindowId, x: u32, y: u32) {
		let (x, y) = (x as i32, y as i32);
		if pixel_under(cx, id, x, y) == 0xff {
			arrow_back(cx, id);
		}
		if view(cx, id).hovered == -1 {
			tooltip_hide(cx);
			arrow_back(cx, id);
			view_mut(cx, id).last_hovered = -1;
			arrow_back(cx, id);
		}
		let now = view(cx, id).hovered;
		if now == view(cx, id).last_hovered || now == -1 {
			return;
		}
		let font = font_get(cx, 0xc, 0);
		let surface = &mut cx.ui.windows.part_mut::<GraphicWindow>(id).surface;
		surface.set_font(cx.es, font, None, None, None);
		tooltip_hide(cx);
		let temp = cx.es.temp_str.view().to_vec();
		let width = Buffer::text_width(cx, SurfaceAt::Form(id), Some(&temp)) as i32;
		// The tip's rectangle.
		let mut rect = UiRect {
			left: x,
			top: y,
			right: width + x,
			bottom: y + 0xc,
		};
		Window::invalidate(cx, id, &mut rect);
		if (0..cx.gs.scenario.building_count).contains(&now) {
			let name = scenario::building(cx.gs, now).name.view().to_vec();
			Window::show_tip(cx, id, Some(&name), Some(&rect));
			if cx.gs.game.preferences & Game::CIVILOPEDIA_BOOK_CURSOR != 0
				&& view(cx, id).cursor_set == 0
			{
				// The city cursor, the screen's thirteenth.
				let (sprite, hot_x, hot_y) = (
					cx.ui.cursor_sprites[13],
					cx.ui.cursor_hot_x[13],
					cx.ui.cursor_hot_y[13],
				);
				Window::set_cursor_image(cx, id, Some(sprite), hot_x, hot_y);
				view_mut(cx, id).cursor_set = 1;
			}
		}
		let v = view_mut(cx, id);
		v.last_hovered = v.hovered;
	}

	/// A click on a building (slot 0x74, 0x00414f30): its sound stopped and its page of
	/// the Civilopedia.
	pub fn left_up(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) {
		tooltip_hide(cx);
		let b = pixel_under(cx, id, x, y) as i32;
		if b == 0xff {
			return;
		}
		if !(0..cx.gs.scenario.building_count).contains(&b) {
			return;
		}
		open_page(cx, b);
	}

	/// `void on_right_click(uint32_t, uint32_t)`, slot 0x80 (0x00415680): a right click on a building, as
	/// the left one.
	pub fn on_right_click(cx: &mut UiCx<'_>, id: WindowId, x: u32, y: u32) {
		let (x, y) = (x as i32, y as i32);
		tooltip_hide(cx);
		let b = pixel_under(cx, id, x, y) as i32;
		if b == 0xff || !(0..cx.gs.scenario.building_count).contains(&b) {
			return;
		}
		open_page(cx, b);
	}

	/// The close button (id 2) pressed (0x00415000): its sound, the art released, and
	/// the view closed.
	pub fn command(cx: &mut UiCx<'_>, id: WindowId, button: i32) {
		if button != 2 {
			return;
		}
		play_civ_sound(&mut cx.rules(), 7);
		CityView::clean_memory(cx, id);
		dispatch::hide(cx, id);
	}

	/// `uint32_t on_key_click(uint32_t, int32_t)`, slot 0x8c (0x00415750): Escape and Return
	/// close it, as its button does but without the sound; another key
	/// draws it again. 1.
	pub fn on_key_click(cx: &mut UiCx<'_>, id: WindowId, key: i32) -> u32 {
		if key != KEY_ESCAPE && key != KEY_RETURN {
			dispatch::redraw(cx, id);
			return 1;
		}
		view_mut(cx, id).lot_override = [CityView::EMPTY; 13 * 17];
		CityView::clean_memory(cx, id);
		dispatch::hide(cx, id);
		1
	}
}

/// The view's vtables, as its constructor and destructor write them.
fn set_vtables(cx: &mut UiCx<'_>, id: WindowId) {
	cx.ui.windows.window_mut(id).vtable = civ3_base::vtable!(CITY_VIEW_VTABLE);
	cx.ui
		.windows
		.part_mut::<GraphicWindow>(id)
		.surface
		.buffer_vtable
		.vtable = civ3_base::vtable!(CITY_VIEW_SURFACE_VTABLE);
}

/// The global view's static constructor (0x00406df0, which the C runtime's
/// table of initialisers runs), and its destructor registered.
pub fn aerial_view_static_init(cx: &mut UiCx<'_>) {
	let id = cx.ui.city_view.id;
	CityView::construct(cx, id);
	at_exit(cx, ExitDestroyer::CityViewStaticDestruct);
}

pub fn aerial_view_static_destruct(cx: &mut UiCx<'_>) {
	let id = cx.ui.city_view.id;
	CityView::destruct(cx, id);
}

#[cfg(test)]
mod tests;
