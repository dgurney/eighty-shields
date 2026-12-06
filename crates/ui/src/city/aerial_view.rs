//! The City View's window (`crate::aerial_view`): its life and its art's
//! freeing, its opening, its city's site and plan, and its methods.

use civ3_base::literals::source::str_none;
use civ3_engine::feedback::{feedback_on, feedback_play, feedback_stop};
use civ3_engine::flc::{Sprite, SpriteRef};
use civ3_engine::pcx::{Surface, SurfaceOwner};
use civ3_engine::regions::{UiRect, WindowId};
use civ3_game::audio_policy::play_sound_effect;
use civ3_game::biq::building::{Building, civilopedia_kind};
use civ3_game::city::{City, CityRef};
use civ3_game::map::Tile;
use civ3_game::map::map::neighbor_offset;
use civ3_game::state::{GameState, map, player, scenario};

use crate::aerial_view::AerialView;
use crate::aerial_view_parts::{lot, owner_era};
use crate::civilopedia::Civilopedia;
use crate::controls::Button;
use crate::controls::ui_styles::font_get;
use crate::dispatch;
use crate::engine::form::{Form, SurfaceAt, Window};
use crate::engine::text::text_markup::SurfaceTextMarkup;
use crate::engine::window::window_statics::{ExitDestroyer, at_exit};
use crate::engine::window::window_tooltip::tooltip_hide;
use crate::popup::popup_reset::close_popups;
use crate::state::UiCx;

civ3_base::string!(str_mouseoverbuilding = b"mouseoverbuilding");
civ3_base::string!(str_mouseoverwonder = b"mouseoverwonder");

/// The arrow, the cursor the view goes back to off a building.
const arrow_cursor: i32 = 0x7f00;
/// The keys that close it.
const key_escape: i32 = 0x1b;
const key_return: i32 = 0xd;

fn view<'a>(cx: &'a UiCx<'_>, id: WindowId) -> &'a AerialView {
	cx.ui.windows.part::<AerialView>(id)
}

fn view_mut<'a>(cx: &'a mut UiCx<'_>, id: WindowId) -> &'a mut AerialView {
	cx.ui.windows.part_mut::<AerialView>(id)
}

fn is_wonder(gs: &GameState, b: i32) -> bool {
	let kind = scenario::building(gs, b).characteristics;
	kind & Building::wonder != 0 || kind & Building::small_wonder != 0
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
	Window::set_cursor(cx, id, arrow_cursor);
	view_mut(cx, id).cursor_set = 0;
}

/// The building's page of the Civilopedia, after its sound (a click's,
/// which a right click asks for as the left one does).
fn open_page(cx: &mut UiCx<'_>, b: i32) {
	let kind = civilopedia_kind(cx.gs, b as u32);
	let pedia = cx.ui.civilopedia.id;
	let link = Civilopedia::linked_entry(cx.ui, pedia, b, kind as i32);
	Civilopedia::show_entry(cx, pedia, link, 1);
}

/// The background's terrain for the city's tile's base terrain.
fn terrain_for(gs: &GameState, x: i32, y: i32) -> i32 {
	let tile = map::tile_at(gs, x, y);
	match gs.tiles[tile].base_terrain() {
		Tile::desert => AerialView::desert,
		Tile::plains => AerialView::plains,
		Tile::tundra => AerialView::tundra,
		_ => AerialView::grassland,
	}
}

/// A sprite of the heap deleted (its vtable's slot 0), and its slot
/// cleared.
pub fn delete_sprite(cx: &mut UiCx<'_>, slot: &mut Option<SpriteRef>) {
	let Some(sprite) = slot.take() else {
		return;
	};
	if let Some(mut s) = cx.es.sprites.remove(sprite) {
		s.vector_deleting_destructor(cx.es, 1);
	}
}

/// A slot of the view's deleted (`delete_sprite`).
macro_rules! delete {
	($cx:expr, $id:expr, $($slot:tt)+) => {{
		let mut slot = view_mut($cx, $id).$($slot)+.take();
		delete_sprite($cx, &mut slot);
	}};
}

/// Whether the plan's table has a lot of building `b`: of its 13 rows of
/// 17 lots, or, as the original reads 14 rows of 18 at the table's stride,
/// also the next row's first lot after each row and the next plan's first
/// row and lot after them.
fn has_lot(cx: &UiCx<'_>, layout: i32, b: i32, overread: bool) -> bool {
	let extra = i32::from(overread);
	for row in 0..AerialView::rows + extra {
		for column in 0..AerialView::columns + extra {
			if lot(cx.ui, layout, row, column) == b {
				return true;
			}
		}
	}
	false
}

/// The held sprite's destructor, of a sprite the engine's arena holds.
fn destruct_sprite(cx: &mut UiCx<'_>, sprite: SpriteRef) {
	let mut s = std::mem::take(&mut cx.es.sprites[sprite]);
	s.destruct(cx.es);
	cx.es.sprites[sprite] = s;
}

impl AerialView {
	/// The view's constructor, its members': its form, its close button,
	/// its hit map, its background, its spare sprite and its terrain's
	/// sprites. The original's also constructs a sprite at 0x1820, the fifth
	/// piece's place: its vtable in pieces[4] and its other fields over
	/// pieces[5] to pieces[13]. Nothing reads them before the start-up's
	/// `AerialView::init` zeroes all fourteen pieces, and the destructor's
	/// release of what is left there reads only pieces the art's freeing
	/// has cleared, so neither is written here.
	pub fn construct(cx: &mut UiCx<'_>, id: WindowId) {
		Form::construct(cx, id);
		set_vtables(cx, id);
		let v = view(cx, id);
		let (close, hit_map, background, spare) = (
			v.close_button.id,
			v.hit_map.0,
			v.background.0,
			v.spare_sprite.0,
		);
		let terrain = v.terrain_sprites;
		Button::construct(cx, close);
		let surface = Surface::new(cx);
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
		AerialView::free_art(cx, id);
		let v = view(cx, id);
		let (close, hit_map, background, spare) = (
			v.close_button.id,
			v.hit_map.0,
			v.background.0,
			v.spare_sprite.0,
		);
		let terrain = v.terrain_sprites;
		for row in terrain.iter().rev() {
			for sprite in row.iter().rev() {
				destruct_sprite(cx, sprite.0);
			}
		}
		destruct_sprite(cx, spare);
		destruct_sprite(cx, background);
		cx.with_surface(SurfaceAt::Engine(hit_map), |calls, s| s.destruct(calls));
		Button::destruct(cx, close);
		Form::destruct(cx, id);
	}

	/// The art freed (0x00407a70; the scenario's run, as the game ends, and the
	/// destructor): every sprite of the heap deleted but the one at the
	/// walls' fifth place, which the destructor releases in place, and no
	/// building's art taken.
	pub fn free_art(cx: &mut UiCx<'_>, id: WindowId) {
		for k in 0..AerialView::art_slots as usize {
			let v = view_mut(cx, id);
			v.art_taken[k] = 0;
			v.art_of[k] = AerialView::no_art;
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
		// the sprite it constructed in its place (`AerialView::destruct`).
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
	pub fn release_art(cx: &mut UiCx<'_>, id: WindowId) {
		let hit_map = view(cx, id).hit_map.0;
		let mut map = std::mem::take(&mut cx.es.surfaces[hit_map]);
		map.release_surface(cx.es);
		cx.es.surfaces[hit_map] = map;
		view_mut(cx, id).hovered = -1;
		for k in 0..18 {
			delete!(cx, id, road_sprites[k]);
		}
		for k in 0..AerialView::art_slots as usize {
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
	pub fn choose_layout(cx: &mut UiCx<'_>, id: WindowId) {
		let city = view(cx, id).city.expect("the City View's city");
		let max_size = |gs: &GameState, level: usize| gs.scenario.rules.city_level_max_size[level];
		let size = cx.gs.cities[city].population.size;
		let mut layout = if size > max_size(cx.gs, 1) {
			2
		} else if size > max_size(cx.gs, 0) {
			1
		} else {
			0
		};
		// A plan lacks a building the city has where the largest plan has a
		// lot for it and the plan none. The original asks it of the largest
		// too (whether the city has each building, whose calls the tester
		// logs), which it takes either way.
		const largest: i32 = 2;
		loop {
			let mut lacks = false;
			for b in 0..cx.gs.scenario.building_count {
				if view(cx, id).city_has(cx.gs, b)
					&& layout < largest
					&& has_lot(cx, largest, b, false)
					&& !has_lot(cx, layout, b, true)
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
	/// storage freed for flag 1.
	pub fn delete_instance(cx: &mut UiCx<'_>, id: WindowId, flags: u32) {
		AerialView::destruct(cx, id);
		if flags & 1 != 0 {
			cx.ui.windows.free(cx.es, id);
		}
	}

	/// `void delete_owned(uint32_t)`: the surface's deleting destructor,
	/// which jumps to the window's with the same flag.
	pub fn delete_owned(cx: &mut UiCx<'_>, id: WindowId, flags: u32) {
		AerialView::delete_instance(cx, id, flags);
	}

	/// Opens the view on `city` (0x00407800; none, or a game set up for the
	/// scenario's editor, does nothing): its era, its art, its window over
	/// the middle of the screen, run until it closes.
	pub fn open_on(cx: &mut UiCx<'_>, id: WindowId, city: Option<CityRef>) {
		let Some(target) = city else {
			return;
		};
		if cx.gs.scenario.game_setup.unknown_1a72 != 0 {
			return;
		}
		let era = player(cx.gs, u32::from(cx.gs.cities[target].owner)).era;
		let v = view_mut(cx, id);
		v.cursor_set = 0;
		v.era = era;
		v.river_mouth = 0;
		AerialView::set_city(cx, id, city);
		AerialView::load_terrain(cx, id);
		let hit_map = view(cx, id).hit_map.0;
		cx.with_surface(SurfaceAt::Engine(hit_map), |calls, s| {
			s.init(calls, 0x400, 0x300, 8, 1, 0, 0)
		});
		let width = cx.gs.scenario.screen_width;
		let height = cx.gs.scenario.screen_height;
		cx.with_surface(SurfaceAt::Engine(hit_map), |calls, s| {
			s.fill(calls.es(), 0, 0, width as u32, height as u32, 0xff)
		});
		let v = view_mut(cx, id);
		v.hovered = -1;
		v.last_hovered = -1;
		v.lot_override = [AerialView::empty; 13 * 17];
		v.landmark_twice = [-1; 0xff];
		let main_screen = cx.ui.main_screen.id;
		Form::create(
			cx,
			id,
			(width - 0x400) / 2,
			(height - 0x300) / 2,
			0x400,
			0x300,
			Some(str_none.get()),
			0x4020,
			Some(main_screen),
			None,
			None,
		);
		dispatch::open(cx, id, 0);
		close_popups(cx, false);
		dispatch::run(cx, id, 0, None, None);
	}

	/// The city's site and art (0x00415b80): its plan's size, its culture's art, its
	/// terrain and water, the roads' and the buildings' art.
	pub fn set_city(cx: &mut UiCx<'_>, id: WindowId, city: Option<CityRef>) {
		view_mut(cx, id).city = city;
		let Some(city) = city else {
			return;
		};
		AerialView::choose_layout(cx, id);
		let race = player(cx.gs, u32::from(cx.gs.cities[city].owner)).race;
		let culture = scenario::civilization(cx.gs, race).culture_group;
		if view(cx, id).culture != culture {
			view_mut(cx, id).culture = culture;
		}
		AerialView::read_site(cx, id, city, 1);
		AerialView::load_roads(cx, id);
		AerialView::load_buildings(cx, id);
		view_mut(cx, id).unknown_2948 = 0;
	}

	/// The terrain and water around the city (`Water`) (0x004157a0), and whether the
	/// terrain changed; `initial` reloads the background whatever it was.
	pub fn read_site(cx: &mut UiCx<'_>, id: WindowId, city: CityRef, initial: u8) -> u8 {
		let (cx_, cy_) = {
			let c = &cx.gs.cities[city];
			(i32::from(c.x), i32::from(c.y))
		};
		// neighbor_offset's outputs.
		let (mut dx, mut dy) = (0, 0);
		let mut neighbour = |n: i32| {
			neighbor_offset(n, &mut dx, &mut dy);
			(cx_ + dx, cy_ + dy)
		};
		view_mut(cx, id).near_river = 0;
		let terrain_at =
			|gs: &GameState, x: i32, y: i32| gs.tiles[map::tile_at(gs, x, y)].terrain_type();
		// The water among the city's tile and the eight around it.
		let mut water_tiles = 0;
		for n in 0..9 {
			let (x, y) = neighbour(n);
			if cx.gs.scenario.map.in_bounds(x, y) && terrain_at(cx.gs, x, y) >= Tile::coast {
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
			if cx.gs.tiles[tile].has_river() != 0 {
				river = true;
				view_mut(cx, id).near_river = 1;
				if terrain_at(cx.gs, x, y) == Tile::flood_plain {
					let own = terrain_at(cx.gs, cx_, cy_);
					if own == Tile::desert || terrain_at(cx.gs, cx_, cy_) == Tile::flood_plain {
						flood_plain = true;
					}
				}
			}
			if water_tiles == 0 && terrain_at(cx.gs, x, y) >= Tile::coast {
				far_sea = true;
			}
		}
		let mut changed = 0;
		if view(cx, id).terrain != terrain_for(cx.gs, cx_, cy_) {
			let terrain = terrain_for(cx.gs, cx_, cy_);
			if view(cx, id).terrain != terrain || initial == 0 {
				view_mut(cx, id).terrain = terrain;
				let era = owner_era(cx.gs, view(cx, id));
				AerialView::load_background(cx, id, era, u8::from(initial == 0));
				AerialView::load_roads(cx, id);
			}
			changed = 1;
		}
		let mut water = if river && flood_plain {
			if water_tiles >= 1 {
				view_mut(cx, id).river_mouth = 1;
			}
			AerialView::flood_plain
		} else if water_tiles >= 5 {
			AerialView::wide_coast
		} else if water_tiles >= 3 {
			AerialView::coast
		} else if water_tiles >= 1 {
			AerialView::narrow_coast
		} else if river {
			if far_sea {
				AerialView::river_and_sea
			} else {
				AerialView::by_river
			}
		} else {
			AerialView::inland
		};
		if City::can_trade_via_water(cx.gs, city) {
			water += AerialView::water_trade;
		}
		view_mut(cx, id).water = water;
		changed
	}

	/// `void paint()`, slot 0x58 (0x00411610): where it is shown, its plan
	/// chosen, cleared to black, its background and terrain, its close
	/// button made in its box with the exit's pictures, and the roads, the
	/// water and the city.
	pub fn paint(cx: &mut UiCx<'_>, id: WindowId) {
		if Window::shown(cx, id) == 0 {
			return;
		}
		AerialView::choose_layout(cx, id);
		// Black: the original asks jgl's IsRGB565 (slot 0xb4) first and
		// doesn't use the answer.
		Form::clear(cx, id, 0x80000000);
		let era = owner_era(cx.gs, view(cx, id));
		AerialView::load_background(cx, id, era, 0);
		let background = view(cx, id).background.0;
		cx.engine(|calls, ui| {
			calls.with_sprite(background, |calls, s| {
				let dest = &ui.windows.part::<Form>(id).surface;
				s.draw_direct(calls.es(), Some(dest), 0, 0, None);
			});
		});
		let (terrain, water) = (view(cx, id).terrain, view(cx, id).water);
		AerialView::draw_terrain(cx, id, terrain, water);
		let close = view(cx, id).close_button.id;
		let close_box = view(cx, id).close_box;
		let (left, top) = (close_box[0], close_box[1]);
		Button::create_button(
			cx,
			close,
			Some(str_none.get()),
			2,
			left,
			top,
			close_box[2] - left,
			close_box[3] - top,
			Some(id),
			0,
		);
		let exit = cx.ui.exit_x_sprites;
		let button = cx.ui.windows.part_mut::<Button>(close);
		for k in 0..3 {
			button.images[k] = Some(exit[k]);
		}
		dispatch::refresh(cx, close);
		AerialView::plan_roads(cx, id);
		AerialView::draw_roads(cx, id);
		AerialView::draw_water(cx, id);
		AerialView::draw_city(cx, id);
	}

	/// `void mouse_move(uint32_t, uint32_t)`, slot 0x6c (0x00415430): the building under
	/// the mouse named in a tip, with the city cursor and its sound, as the
	/// mouse comes onto it; the arrow back off them.
	pub fn mouse_move(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: u32) {
		let (x, y) = (a0 as i32, a1 as i32);
		// The tip's rectangle.
		let mut rect = UiRect::default();
		if pixel_under(cx, id, x, y) == 0xff {
			arrow_back(cx, id);
		}
		if view(cx, id).hovered == -1 {
			tooltip_hide(cx);
			arrow_back(cx, id);
			// The original stops the building's sound here where the sounds
			// are on and the building is one of the scenario's, which -1 never
			// is: it only asks whether they are on.
			if view(cx, id).hovered != view(cx, id).last_hovered {
				feedback_on(cx.es);
			}
			view_mut(cx, id).last_hovered = -1;
			arrow_back(cx, id);
		}
		let now = view(cx, id).hovered;
		if now == view(cx, id).last_hovered || now == -1 {
			return;
		}
		let font = font_get(cx, 0xc, 0);
		let surface = &mut cx.ui.windows.part_mut::<Form>(id).surface;
		surface.set_font(cx.es, font, None, None, None);
		tooltip_hide(cx);
		let temp = cx.es.temp_str.view().to_vec();
		let width = Surface::text_width(cx, SurfaceAt::Form(id), Some(&temp)) as i32;
		rect.left = x;
		rect.top = y;
		rect.right = width + x;
		rect.bottom = y + 0xc;
		Window::invalidate(cx, id, &mut rect);
		if now >= 0 && now < cx.gs.scenario.building_count {
			let name = scenario::building(cx.gs, now).name.view().to_vec();
			Window::show_tip(cx, id, Some(&name), Some(&rect));
			if cx.gs.game.preferences & 0x80000 != 0 && view(cx, id).cursor_set == 0 {
				// The city cursor, the screen's thirteenth.
				let (sprite, hot_x, hot_y) = (
					cx.ui.cursor_sprites[13],
					cx.ui.cursor_hot_x[13],
					cx.ui.cursor_hot_y[13],
				);
				Window::set_cursor_image(cx, id, Some(sprite), hot_x, hot_y);
				view_mut(cx, id).cursor_set = 1;
			}
			if feedback_on(cx.es) != 0 {
				// (The original asks twice whether the sounds are on.)
				let wonder = is_wonder(cx.gs, now);
				if feedback_on(cx.es) != 0 {
					feedback_play(if wonder {
						str_mouseoverwonder.get()
					} else {
						str_mouseoverbuilding.get()
					});
				}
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
		if b < 0 || b >= cx.gs.scenario.building_count {
			feedback_stop(str_mouseoverbuilding.get());
			return;
		}
		if feedback_on(cx.es) != 0 {
			feedback_stop(if is_wonder(cx.gs, b) {
				str_mouseoverwonder.get()
			} else {
				str_mouseoverbuilding.get()
			});
		}
		open_page(cx, b);
	}

	/// `void right_up(uint32_t, uint32_t)`, slot 0x80 (0x00415680): a right click on a building, as
	/// the left one.
	pub fn right_up(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: u32) {
		let (x, y) = (a0 as i32, a1 as i32);
		tooltip_hide(cx);
		let b = pixel_under(cx, id, x, y) as i32;
		if b == 0xff || b < 0 || b >= cx.gs.scenario.building_count {
			return;
		}
		// A wonder's sound only where the sounds are on, as the left
		// button's.
		let on = feedback_on(cx.es) != 0;
		let kind = scenario::building(cx.gs, b).characteristics;
		let wonder = (on && kind & Building::wonder != 0) || kind & Building::small_wonder != 0;
		feedback_stop(if wonder {
			str_mouseoverwonder.get()
		} else {
			str_mouseoverbuilding.get()
		});
		open_page(cx, b);
	}

	/// The close button (id 2) pressed (0x00415000): its sound, the art released, and
	/// the view closed.
	pub fn command(cx: &mut UiCx<'_>, id: WindowId, button: i32) {
		if button != 2 {
			return;
		}
		play_sound_effect(&mut cx.rules(), 7);
		AerialView::release_art(cx, id);
		dispatch::close(cx, id);
	}

	/// `uint32_t key_down(uint32_t, int32_t)`, slot 0x8c (0x00415750): Escape and Return
	/// close it, as its button does but without the sound; another key
	/// draws it again. 1.
	pub fn key_down(cx: &mut UiCx<'_>, id: WindowId, a0: u32, key: i32) -> u32 {
		if key != key_escape && key != key_return {
			dispatch::refresh(cx, id);
			return 1;
		}
		view_mut(cx, id).lot_override = [AerialView::empty; 13 * 17];
		AerialView::release_art(cx, id);
		dispatch::close(cx, id);
		1
	}
}

/// The view's vtables, as its constructor and destructor write them.
fn set_vtables(cx: &mut UiCx<'_>, id: WindowId) {
	cx.ui.windows.window_mut(id).vtable = civ3_base::vtable!(aerial_view_vtable);
	cx.ui
		.windows
		.part_mut::<Form>(id)
		.surface
		.surface_vtable
		.vtable = civ3_base::vtable!(aerial_view_surface_vtable);
}

/// The global view's static constructor (0x00406df0, which the C runtime's
/// table of initialisers runs), and its destructor registered.
pub fn aerial_view_static_init(cx: &mut UiCx<'_>) -> u32 {
	let id = cx.ui.aerial_view.id;
	AerialView::construct(cx, id);
	at_exit(cx, ExitDestroyer::aerial_view_static_destruct)
}

pub fn aerial_view_static_destruct(cx: &mut UiCx<'_>) {
	let id = cx.ui.aerial_view.id;
	AerialView::destruct(cx, id);
}

#[cfg(test)]
mod tests;
