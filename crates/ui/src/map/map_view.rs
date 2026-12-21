//! The main screen's view of the map: where a tile is drawn, the unit the
//! screen shows on a tile, a city's box on the map and the screen's shake.

use civ3_base::FixedString;
use civ3_base::crt::strings::write_decimal;
use civ3_base::literals::source::{STR_CLOSE_PAREN, STR_DASH_DASH, STR_OPEN_PAREN, STR_SPACE};
use civ3_base::text::cstr;
use civ3_engine::drawing::FontRef;
use civ3_engine::flc::SpriteRef;
use civ3_engine::pcx::{Buffer, BufferOwner, Clip};
use civ3_engine::regions::WindowId;
use civ3_game::city::{City, CityOrder};
use civ3_game::game::{Game, clamp_int};
use civ3_game::net::multiplayer::is_multiplayer;
use civ3_game::player::Leader;
use civ3_game::state::{GameState, find_city, find_unit, units};
use civ3_game::unit::{Unit, UnitRef};

use crate::city::city_draw::draw_espionage_icons;
use crate::controls::ui_styles::font_get;
use crate::engine::form::{SurfaceAt, Window};
use crate::engine::text::text_flow::SurfaceTextFlow;
use crate::engine::text::text_markup::SurfaceTextMarkup;
use crate::engine::window::window_helpers::{jgl_surface_of, reset_clip, surface_clip};
use crate::main::main_screen_mouse::player_has_explored_tile;
use crate::main_screen::Console;
use crate::map::map_renderer::{screen, set_clip, tile_height, tile_width, with_engine_sprite};
use crate::source_literals::STR_COLON;
use crate::state::UiCx;

impl Console {
	/// The screen's point of the tile (x, y): its place from the first tile
	/// shown, wrapped once, and the short way round where that is more than
	/// half the map; half a tile a step, less the middle tile's place within
	/// its half tile, by the zoom asked anew for each.
	pub fn tile_to_point(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) -> (i32, i32) {
		let gs = &*cx.gs;
		let map = &gs.scenario.map;
		let (width, height, flags) = (map.width, map.height, map.wrap_flags);
		let screen = cx.ui.windows.part::<Console>(id);
		let mut dx = (x as u32 - screen.screen_tile_left as u32) as i32;
		if flags & civ3_game::map::Civ3World::WRAPS_X != 0 {
			if dx < 0 {
				dx += width;
			} else if dx >= width {
				dx -= width;
			}
		}
		let mut dy = (y as u32 - screen.screen_tile_top as u32) as i32;
		if flags & civ3_game::map::Civ3World::WRAPS_Y != 0 {
			if dy < 0 {
				dy += height;
			} else if dy >= height {
				dy -= height;
			}
		}
		if dx > width / 2 {
			dx -= width;
		}
		if dy > height / 2 {
			dy -= height;
		}
		let w = tile_width(gs);
		let sx = ((w / 2) as u32 * (dx as u32 - 1) - (screen.scroll_x % (w / 2)) as u32) as i32;
		let h = tile_height(gs);
		let sy = ((h / 2) as u32 * (dy as u32 - 1) - (screen.scroll_y % (h / 2)) as u32) as i32;
		(sx, sy)
	}

	/// The unit the screen shows on the tile (x, y), but `except`: one that
	/// moves or fights; one fighting (kinds 3 to 6 and 9); the selected unit
	/// of the screen player's, not automated; else the best defender of the
	/// tile's water or land, then of the others (land, sea, air), of the
	/// units the screen player sees in no army or transport. None off the
	/// map.
	pub fn unit_at(
		cx: &mut UiCx<'_>,
		id: WindowId,
		x: i32,
		y: i32,
		except: Option<UnitRef>,
	) -> Option<UnitRef> {
		// The tile's next unit's slot, where the original's frame has it.
		let mut next = 0;
		let (screen_player, current, in_battle) = {
			let screen = cx.ui.windows.part::<Console>(id);
			(
				screen.screen_player,
				screen.current_unit_holder.current_unit,
				screen.render.battle_shown & 1 != 0,
			)
		};
		let gs = &mut *cx.gs;
		let map = &gs.scenario.map;
		if !(0..map.width).contains(&x) || !(0..map.height).contains(&y) {
			return None;
		}
		let index = map.tile_index(x, y);
		// The best defender of each class: land, sea and air.
		let mut best: [Option<UnitRef>; 3] = [None; 3];
		let mut strength_of = [0i32; 3];
		let mut selected = None;
		if gs.scenario.map.in_bounds(x, y) {
			let tile = gs.scenario.map.tile(gs, index);
			let mut stack = units::Stack { next: &mut next };
			let mut id = stack.first(gs, tile);
			while id != -1 {
				let found = find_unit(gs, id);
				let considered = 'unit: {
					let Some(unit_ref) = found else {
						break 'unit None;
					};
					if Some(unit_ref) == except {
						break 'unit None;
					}
					if Unit::containing_army(gs, unit_ref).is_some() {
						break 'unit None;
					}
					let unit = &gs.units[unit_ref];
					let active = unit.in_battle_animation != 0
						|| unit.animating_action != 0
						|| unit.moving != 0;
					// While a battle is shown, a moving or fighting unit takes
					// precedence over group-move hiding and over an idle
					// selected unit earlier in the tile's stack.
					if in_battle && active {
						return Some(unit_ref);
					}
					if unit.stack_move != 0 && unit.has_protectors() {
						break 'unit None;
					}
					if active {
						return Some(unit_ref);
					}
					if !Unit::is_visible_to(gs, unit_ref, screen_player, 1) {
						if is_multiplayer(gs) {
							gs.game.debug_bits &= !0xc;
						}
						let a = gs.units[unit_ref].animation.status.current_animation;
						if gs.game.debug_bits & 8 != 8 && a != 3 && a != 4 && a != 6 {
							break 'unit None;
						}
					}
					let unit = &gs.units[unit_ref];
					let a = unit.animation.status.current_animation;
					if (3..=6).contains(&a) || a == 9 {
						return Some(unit_ref);
					}
					if Some(unit_ref) == current
						&& unit.owner == screen_player
						&& unit.automated == 0
					{
						if !in_battle {
							return Some(unit_ref);
						}
						selected = Some(unit_ref);
						break 'unit None;
					}
					if unit.container != -1 {
						break 'unit None;
					}
					let hp = clamp_int(
						Unit::max_hit_points(gs, unit_ref) - gs.units[unit_ref].damage,
						0,
						9999,
					);
					// Its defence with its fortification's bonus, by its
					// hit points.
					let mut bonus = 0;
					let r#type = gs.units[unit_ref].r#type;
					let class = civ3_game::state::scenario::unit_type(gs, r#type).unit_class;
					if let Some(army) = Unit::containing_army(gs, unit_ref) {
						bonus = Unit::fortification_bonus(gs, army);
					} else if class == civ3_game::biq::unit_type::UnitPrototype::LAND {
						let (ux, uy) = (gs.units[unit_ref].x, gs.units[unit_ref].y);
						let m = &gs.scenario.map;
						let t = m.tile(gs, m.tile_index(ux, uy));
						if !gs.tiles[t].is_water() && gs.units[unit_ref].orders == Unit::FORTIFIED {
							let used = gs.units[unit_ref].moves_used;
							let left = Unit::max_move_points(gs, unit_ref) - used;
							if clamp_int(left, 0, 9999) > 0 {
								bonus = gs.scenario.rules.fortification_defence_bonus;
							}
						}
					}
					let strength = ((Unit::defence_strength(gs, unit_ref) as u32
						* (bonus + 100) as u32
						* hp as u32) as i32)
						/ 100;
					if !(0..=2).contains(&class) {
						break 'unit None;
					}
					Some((unit_ref, strength, class as usize))
				};
				if let Some((u, strength, class)) = considered
					&& civ3_game::battle_manager::BattleManager::is_best_defensive_unit(
						gs,
						u,
						strength,
						best[class],
						strength_of[class],
						false,
					) {
					strength_of[class] = strength;
					best[class] = Some(u);
				}
				let mut stack = units::Stack { next: &mut next };
				id = stack.after(gs);
			}
		}
		if selected.is_some() {
			return selected;
		}
		let [land, sea, air] = best;
		let tile = gs.scenario.map.tile(gs, index);
		if gs.tiles[tile].is_water() {
			return sea.or(air).or(land);
		}
		land.or(sea).or(air)
	}

	/// Tile coordinates of `coord` (including wrapped copies when `wraps`) that
	/// fall inside `min..=max`.
	fn wrapped_coords(
		coord: i32,
		size: i32,
		wraps: bool,
		min: i32,
		max: i32,
	) -> impl Iterator<Item = i32> {
		let (first, step) = if wraps && size > 0 {
			let k0 = (min - coord + size - 1).div_euclid(size);
			(coord + k0 * size, size)
		} else {
			(coord, i32::MAX)
		};
		let mut next = first;
		std::iter::from_fn(move || {
			if next < min || next > max {
				return None;
			}
			let current = next;
			next = next.saturating_add(step);
			Some(current)
		})
	}

	/// Its cities' boxes on the map (C3X's Main_Screen_Form_draw_city_hud):
	/// of each city the screen player has explored (or with the debug bits'
	/// 8) on the screen, its name (with its civilization's adjective where
	/// the preferences say), its growth and production for the player's own
	/// cities, its size, its HUD icon and the trade icons above it, on
	/// `surface` (the screen's own where none), unless the advisors show.
	pub fn draw_city_hud(cx: &mut UiCx<'_>, id: WindowId, surface: Option<SurfaceAt>) {
		const NEVER: i32 = 9999;
		let target = surface.unwrap_or(SurfaceAt::Form(id));
		let advisors = cx.ui.advisors.id;
		if Window::shown(cx, advisors) != 0 {
			return;
		}
		let clip = surface_clip(cx, target).unwrap_or_default();
		reset_clip(cx, target);
		cx.with_surface(target, |calls, s| {
			let es = calls.es();
			let mut gl = std::mem::take(&mut es.opengl_renderer);
			gl.set_draw_surface(es, Some(s));
			gl.set_line_alpha(0xff);
			gl.set_line_color(0x8000_0000);
			gl.set_line_width(1);
			es.opengl_renderer = gl;
		});
		// The colours are RGB555's: the original asks `JGLSys::screen_mask` (slot
		// 0xb4) for each, even for black, which answers 0 (jgl's
		// BufferFormat).
		const WHITE: u32 = 0x8000_7fff;
		let style = |cx: &mut UiCx<'_>, color: u32| {
			cx.with_surface(target, |_, s| s.set_text_color(color, 0xffff_ffff, 2, 2));
		};
		let font = |cx: &mut UiCx<'_>, f: Option<FontRef>| {
			cx.with_surface(target, |calls, s| {
				s.set_font(calls.es(), f, None, None, None);
			});
		};
		let shadow_font = |cx: &mut UiCx<'_>, shadow: u32| {
			let f = font_get(cx, 0x10, shadow as i32);
			font(cx, f);
		};
		let text_width = |cx: &mut UiCx<'_>, text: &[u8]| -> i32 {
			Buffer::text_width(cx, target, Some(text)) as i32
		};
		let draw_text = |cx: &mut UiCx<'_>, text: &[u8], rect: &mut Clip| {
			let n = cstr::view(text).len() as i32;
			Buffer::draw_text_in_rect(cx, target, text, rect, n);
		};
		let tint = |cx: &mut UiCx<'_>, rect: &Clip, color: u32, percent: u32| {
			if let Some(jgl) = jgl_surface_of(cx, target) {
				let (state, mut global) = civ3_engine::graphics::drawing::jgl_and_global(cx.es);
				civ3_jgl::surface::JglBuffer::tint(
					state,
					jgl,
					Some(rect),
					color as i32,
					percent as i32,
					civ3_engine::graphics::drawing::as_holder(&mut global),
				);
			}
		};
		let number = |to: &mut FixedString<256>, v: i32| {
			if v == NEVER {
				to.append(STR_DASH_DASH);
			} else {
				let mut digits = [0u8; 12];
				write_decimal(&mut digits, v);
				to.append(cstr::view(&digits));
			}
		};
		let (screen_player, tile_left, tile_right, tile_top, tile_bottom, scroll_x, scroll_y) = {
			let console = cx.ui.windows.part::<Console>(id);
			(
				console.screen_player,
				console.screen_tile_left,
				console.screen_tile_right,
				console.screen_tile_top,
				console.screen_tile_bottom,
				console.scroll_x,
				console.scroll_y,
			)
		};
		let (map_w, map_h, wraps_x, wraps_y) = {
			let map = &cx.gs.scenario.map;
			(
				map.width,
				map.height,
				map.wrap_flags & civ3_game::map::Civ3World::WRAPS_X != 0,
				map.wrap_flags & civ3_game::map::Civ3World::WRAPS_Y != 0,
			)
		};
		let (tw, th) = (tile_width(cx.gs), tile_height(cx.gs));
		// Pad beyond the tile bounds so city boxes and trade icons clip
		// smoothly at every screen edge instead of popping out early.
		let (tx_min, tx_max) = (tile_left - 6, tile_right + 6);
		let (ty_min, ty_max) = (tile_top - 4, tile_bottom + 2);
		let last = cx.gs.city_list.last;
		for i in 0..=last {
			let Some(city) = find_city(cx.gs, i) else {
				continue;
			};
			let (city_x, city_y, owner_index) = {
				let city_data = &cx.gs.cities[city];
				(
					i32::from(city_data.x),
					i32::from(city_data.y),
					i32::from(city_data.owner),
				)
			};
			if !Game::has_debug_bit(cx.gs, 8)
				&& !player_has_explored_tile(
					cx.gs,
					screen_player as u32 & 0xff,
					city_x as u32,
					city_y,
				) {
				continue;
			}
			let in_original = cx
				.ui
				.windows
				.part::<Console>(id)
				.tile_on_screen(cx.gs, city_x, city_y, 0, 0)
				|| city_x == 0;
			let original_point =
				in_original.then(|| Console::tile_to_point(cx, id, city_x, city_y));
			for ty in Self::wrapped_coords(city_y, map_h, wraps_y, ty_min, ty_max) {
				for tx in Self::wrapped_coords(city_x, map_w, wraps_x, tx_min, tx_max) {
					let sx = ((tx as u32 - tile_left as u32 - 1) * (tw / 2) as u32
						- (scroll_x % (tw / 2)) as u32) as i32;
					let raw_sy = ((ty as u32 - tile_top as u32 - 1) * (th / 2) as u32
						- (scroll_y % (th / 2)) as u32) as i32;
					let record_state = original_point == Some((sx, raw_sy));
					let mut sy = raw_sy + 10;
					let city_font = cx.ui.windows.part::<Console>(id).city_font;
					font(cx, city_font);
					// Its name, and its civ's adjective.
					let mut name_line = FixedString::<256>::new();
					name_line.append(cx.gs.cities[city].name.view());
					if cx.gs.game.preferences & Game::COLOR_BLIND_HELP != 0 {
						name_line.append(STR_SPACE.get());
						name_line.append(STR_OPEN_PAREN.get());
						let adjective = Leader::civ_adjective(cx.gs, owner_index);
						name_line.append(cstr::view(&adjective));
						name_line.append(STR_CLOSE_PAREN.get());
					}
					// The turns it takes to grow and its production, of the
					// player's own cities or with the debug bits' 8. Only clear
					// multiplayer debug bits for the original's canonical city
					// pass so padded edge labels never alter game state.
					let own = owner_index as u32 == screen_player as u32 || {
						if record_state && is_multiplayer(cx.gs) {
							cx.gs.game.debug_bits &= !0xc;
						}
						!is_multiplayer(cx.gs) && cx.gs.game.debug_bits & 8 == 8
					};
					let mut order_line = FixedString::<256>::new();
					let mut phone_order = None;
					// The turns to grow, read only for the player's own cities.
					let (growth, width) = if own {
						name_line.append(STR_SPACE.get());
						name_line.append(STR_COLON);
						let surplus = cx.gs.cities[city].yields[City::FOOD_SURPLUS as usize];
						let growth = if surplus <= 0 {
							NEVER
						} else {
							let factor = Leader::food_cost_factor(cx.gs, owner_index, false) as u32;
							let food = cx.gs.cities[city].food as u32;
							let level = City::size_level(cx.gs, city) as u32;
							let mut growth = (((level + 1) * factor * 2 - food) as i32) / surplus;
							let level = City::size_level(cx.gs, city) as u32;
							let needed = ((level * 2 + 2) * factor - food) as i32;
							if (((surplus as u32) * (growth as u32)) as i32) < needed {
								growth += 1;
							}
							if growth != 0 {
								growth.max(1)
							} else if City::requires_improvement_to_grow(cx.gs, city) != -1 {
								NEVER
							} else {
								1
							}
						};
						number(&mut name_line, growth);
						let mut order: CityOrder = cx.gs.cities[city].order;
						if order.r#type == City::IMPROVEMENT || order.r#type == City::UNIT {
							let name = if order.r#type == City::IMPROVEMENT {
								civ3_game::state::scenario::building(cx.gs, order.id)
									.name
									.view()
									.to_vec()
							} else {
								civ3_game::state::scenario::unit_type(cx.gs, order.id)
									.name
									.view()
									.to_vec()
							};
							order_line.append(&name);
							order_line.append(STR_SPACE.get());
							order_line.append(STR_COLON);
							let turns = City::order_turns(cx.gs, city, &mut order, true);
							number(&mut order_line, turns);
							if cx.ui.phone.is_some()
								&& let Some(note) =
									crate::phone::population_note(cx.gs, city, turns)
							{
								phone_order =
									Some(format!("{} · {note}", crate::labels::text(&name)));
							}
						}
						let order_width = text_width(cx, order_line.view());
						let name_width = text_width(cx, name_line.view());
						let width = if name_width > order_width {
							text_width(cx, name_line.view())
						} else {
							text_width(cx, order_line.view())
						};
						(growth, width)
					} else {
						(0, text_width(cx, name_line.view()))
					};
					let mut width = width + 0xc;
					if width & 1 != 0 {
						width += 1;
					}
					let half = width / 2;
					let icon = City::shows_espionage_icons(&mut cx.rules(), city);
					let icon_width = if icon { 0x18 } else { 0 };
					// The tile's size by the zoom, and the box's edges by it: the
					// name's left and right, its line's top, and 0x15 below; the
					// size's box is 0x18 to the left, the icon's to the right.
					let (w, h) = (tile_width(cx.gs), tile_height(cx.gs));
					let left = w / 2 - half + sx;
					let right = w / 2 + half + sx;
					let top = |below: i32| h / 4 * 7 / 2 + below + sy;
					// The frame.
					let (outer_left, outer_right) = (left - 0x18, right + icon_width);
					let (line_top, line_bottom) = (top(0), top(0x15));
					let owner_color = Leader::text_dark_color(&mut cx.rules(), owner_index);
					let governor = cx.gs.cities[city].governor;
					let shrinking = cx.gs.cities[city].yields[City::FOOD_SURPLUS as usize] < 0;
					let size_color = if !own || growth != NEVER {
						WHITE
					} else if shrinking {
						0x8000_7c00
					} else {
						0x8000_7fe0
					};
					if cx.ui.phone.is_none() {
						{
							let gl = &mut cx.es.opengl_renderer;
							gl.draw_line(outer_left, line_top, outer_right, line_top);
							gl.draw_line(outer_left, line_top, outer_left, line_bottom);
							gl.draw_line(outer_right, line_top, outer_right, line_bottom);
							gl.draw_line(outer_left, line_bottom, outer_right, line_bottom);
						}
						let rect = |l: i32, r: i32, t: i32, b: i32| Clip {
							left: l,
							top: t,
							right: r,
							bottom: b,
						};
						// The name on black, over a band of the owner's colour and the
						// production's box.
						let mut name_box = rect(left, right, top(0), top(0xa));
						style(cx, WHITE);
						tint(cx, &name_box, 0x8000_0000, 0x32);
						draw_text(cx, name_line.view(), &mut name_box);
						let band = rect(left, right, top(0xa), top(0xb));
						tint(cx, &band, owner_color, 0x19);
						let mut order_box = rect(left, right, top(0xb), top(0x15));
						tint(cx, &order_box, 0x8000_24a5, 0x19);
						let mut size_box = rect(left - 0x18, left, top(0), top(0x15));
						tint(cx, &size_box, owner_color, 0x19);
						// A frame where the governor manages it [guess]: bit 0x10 the
						// production, bit 1 the citizens.
						let governor_frame = |cx: &mut UiCx<'_>, b: &Clip| {
							cx.with_surface(target, |calls, s| {
								s.draw_box(
									calls.es(),
									(b.left - 1) as u32,
									(b.top - 1) as u32,
									(b.right - 1) as u32,
									b.bottom as u32,
									WHITE,
									WHITE,
								);
							});
						};
						if own {
							if governor & City::MANAGE_PRODUCTION != 0 {
								governor_frame(cx, &order_box);
							}
							style(cx, WHITE);
							draw_text(cx, order_line.view(), &mut order_box);
						}
						// Its size, shadowed, in the colour of its growth.
						let mut size_text = FixedString::<48>::new();
						let mut digits = [0u8; 12];
						write_decimal(&mut digits, cx.gs.cities[city].population.size);
						size_text.append(cstr::view(&digits));
						if cx.gs.game.preferences & Game::CITY_POPULATION_SHADOW != 0 {
							shadow_font(cx, 1);
							style(cx, 0x8000_0000);
							draw_text(cx, size_text.view(), &mut size_box);
						}
						shadow_font(cx, 0);
						if own && governor & 1 != 0 {
							governor_frame(cx, &size_box);
						}
						style(cx, size_color);
						draw_text(cx, size_text.view(), &mut size_box);
						if icon {
							let icon_box = rect(right, right + 0x18, top(0), top(0x15));
							tint(cx, &icon_box, owner_color, 0x19);
						}
					}
					let mut icons = [-1; 3];
					if icon {
						let (y, x) = (top(2), right + 2);
						let saved_hud = (!record_state).then(|| {
							let city_data = &cx.gs.cities[city];
							(city_data.hud_icons, city_data.hud_drawn)
						});
						draw_espionage_icons(cx, city, target, x, y);
						let hud = &cx.gs.cities[city].hud_icons;
						icons = [hud[0], hud[3], hud[6]];
						if let Some((hud_icons, hud_drawn)) = saved_hud {
							let city_data = &mut cx.gs.cities[city];
							city_data.hud_icons = hud_icons;
							city_data.hud_drawn = hud_drawn;
						}
					}
					// Acquiring a village can redraw the new territory before
					// the town has its first citizen or a production order.
					if let Some(phone) = &mut cx.ui.phone
						&& cx.gs.cities[city].population.size != 0
					{
						phone.banners.push(crate::phone::Banner {
							x: sx + w / 2,
							y: raw_sy + h / 2,
							top: line_top,
							name: crate::labels::text(name_line.view()),
							city_name: crate::labels::text(cx.gs.cities[city].name.view()),
							order: phone_order
								.unwrap_or_else(|| crate::labels::text(order_line.view())),
							population: cx.gs.cities[city].population.size,
							size_color: size_color as u16,
							owner_color: owner_color as u16,
							own,
							governor: if own { governor } else { 0 },
							icons,
						});
					}
					// The trade icons, above the box: the harbour's, the airport's
					// and the barracks', of the screen's player's own cities.
					let zoomed = cx.gs.scenario.map_zoomed != 0;
					let offset = |cx: &UiCx<'_>, sprite: SpriteRef| {
						if zoomed {
							cx.es.sprites[sprite].trimmed_width
						} else {
							0
						}
					};
					let icon_at = |cx: &mut UiCx<'_>, sprite: SpriteRef, x: i32, y: i32| {
						with_engine_sprite(cx, sprite, target, |calls, sprite, s| {
							sprite.draw(calls, Some(s), x as u32, y as u32, None);
						});
					};
					sy -= 10;
					if City::can_trade_via_water(cx.gs, city) {
						let sprite = cx.ui.harbour_icon;
						let off = offset(cx, sprite);
						icon_at(cx, sprite, sx - off, h + sy - 0x11);
					}
					if City::can_trade_via_air(cx.gs, city) {
						let sprite = cx.ui.airport_icon;
						let off = offset(cx, sprite);
						let y = h + sy - 0x11;
						icon_at(cx, sprite, off + w + sx - 0x19, y);
					}
					sy -= 0x12;
					if City::has_barracks(cx.gs, city)
						&& owner_index as u32 == screen(cx).screen_player as u32
					{
						let sprite = cx.ui.barracks_icon;
						let off = offset(cx, sprite);
						let y = h + sy - 0x11;
						icon_at(cx, sprite, off + w + sx - 0x19, y);
					}
				}
			}
		}
		cx.with_surface(target, |_, s| s.set_text_color(WHITE, 0x8000_0000, 1, 1));
		let map_font = cx.ui.windows.part::<Console>(id).map_font;
		font(cx, map_font);
		set_clip(cx, target, Some(&clip));
	}
}

/// The screen shaken (0x00553840): each axis's shake drawn anew one call,
/// turned round the next, so that the screen goes back; the main screen's
/// picture and then the turn window's drawn on itself, moved, through
/// their DCs (StretchBlt in the original).
pub fn screen_shake(cx: &mut UiCx<'_>) {
	let axis = |cx: &mut UiCx<'_>, value: i32, flip: u8| {
		if flip != 0 {
			-value
		} else {
			cx.es.rand.rand() as i32 % 4 - 2
		}
	};
	let ui = &*cx.ui;
	let (x, x_back) = (ui.shake_x, ui.shake_x_back);
	cx.ui.shake_x = axis(cx, x, x_back);
	let (y, y_back) = (cx.ui.shake_y, cx.ui.shake_y_back);
	cx.ui.shake_y = axis(cx, y, y_back);
	let (w, h) = (cx.gs.scenario.screen_width, cx.gs.scenario.screen_height);
	let blit = |cx: &mut UiCx<'_>, at: SurfaceAt| {
		let jgl = jgl_surface_of(cx, at).expect("the screen's surfaces have their jgl surfaces");
		let surface = &mut cx.es.jgl_state.surfaces[jgl];
		let from = surface.get_hdc();
		let to = surface.get_hdc();
		let (x, y) = (cx.ui.shake_x, cx.ui.shake_y);
		civ3_render2d::surface::blit(
			to,
			civ3_render2d::Rect {
				left: x,
				top: y,
				right: x + w,
				bottom: y + h,
			},
			from,
			civ3_render2d::Rect {
				left: 0,
				top: 0,
				right: w,
				bottom: h,
			},
		);
	};
	let screen = cx.ui.console.id;
	let turn_window = cx.ui.windows.part::<Console>(screen).turn_window.id;
	blit(cx, SurfaceAt::Form(screen));
	blit(cx, SurfaceAt::Form(turn_window));
	cx.ui.shake_x_back = u8::from(cx.ui.shake_x_back == 0);
	cx.ui.shake_y_back = u8::from(cx.ui.shake_y_back == 0);
}

/// Whether the tile at (x, y) has a city, by its index as the original
/// inlines tile_at's.
pub(crate) fn tile_has_city(gs: &GameState, x: i32, y: i32) -> bool {
	let map = &gs.scenario.map;
	let index = (((map.width >> 1) as u32 * y as u32 + ((x as u32 & 0xffff) >> 1)) & 0xffff) as i32;
	gs.tiles[map.tile(gs, index)].has_city()
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn wrapped_coords_finds_in_range_and_wrapped_copies() {
		let collect = |coord, size, wraps, min, max| -> Vec<i32> {
			Console::wrapped_coords(coord, size, wraps, min, max).collect()
		};
		assert_eq!(collect(99, 100, true, -5, 22), vec![-1]);
		assert_eq!(collect(50, 100, true, -5, 22), Vec::<i32>::new());
		assert_eq!(collect(10, 60, true, -5, 75), vec![10, 70]);
		assert_eq!(collect(10, 60, false, -5, 75), vec![10]);
		assert_eq!(collect(99, 100, false, -5, 22), Vec::<i32>::new());
	}
}
