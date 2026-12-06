//! The main screen's view of the map: where a tile is drawn, the unit the
//! screen shows on a tile, a city's box on the map and the screen's shake.

use civ3_base::FixedString;
use civ3_base::crt::strings::write_decimal;
use civ3_base::literals::source::{str_close_paren, str_dash_dash, str_open_paren, str_space};
use civ3_base::text::cstr;
use civ3_engine::drawing::DrawingFontRef;
use civ3_engine::flc::SpriteRef;
use civ3_engine::pcx::{Clip, Surface, SurfaceOwner};
use civ3_engine::regions::WindowId;
use civ3_game::city::{City, CityOrder};
use civ3_game::game::{Game, clamp_int};
use civ3_game::net::multiplayer::is_multiplayer;
use civ3_game::player::Player;
use civ3_game::state::{GameState, find_city, find_unit, units};
use civ3_game::unit::{Unit, UnitRef};

use crate::city::city_draw::draw_hud_icon;
use crate::controls::ui_styles::font_get;
use crate::engine::form::{SurfaceAt, Window};
use crate::engine::text::text_flow::SurfaceTextFlow;
use crate::engine::text::text_markup::SurfaceTextMarkup;
use crate::engine::window::window_helpers::{jgl_surface_of, reset_clip};
use crate::main::main_screen_mouse::player_has_explored_tile;
use crate::main_screen::MainScreen;
use crate::map::map_renderer::{
	get_clip, screen, set_clip, tile_height, tile_width, with_engine_sprite,
};
use crate::source_literals::str_colon;
use crate::state::UiCx;

impl MainScreen {
	/// The screen's point (sx, sy) of the tile (x, y): its place from the
	/// first tile shown, wrapped once, and the short way round where that
	/// is more than half the map; half a tile a step, less the middle
	/// tile's place within its half tile, by the zoom asked anew for each.
	pub fn tile_to_point(
		cx: &mut UiCx<'_>,
		id: WindowId,
		x: i32,
		y: i32,
		sx: &mut i32,
		sy: &mut i32,
	) {
		let gs = &*cx.gs;
		let map = &gs.scenario.map;
		let (width, height, flags) = (map.width, map.height, map.wrap_flags);
		let screen = cx.ui.windows.part::<MainScreen>(id);
		let mut dx = (x as u32 - screen.screen_tile_left as u32) as i32;
		if flags & civ3_game::map::Map::wraps_x != 0 {
			if dx < 0 {
				dx += width;
			} else if dx >= width {
				dx -= width;
			}
		}
		let mut dy = (y as u32 - screen.screen_tile_top as u32) as i32;
		if flags & civ3_game::map::Map::wraps_y != 0 {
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
		*sx = ((w / 2) as u32 * (dx as u32 - 1) - (screen.scroll_x % (w / 2)) as u32) as i32;
		let h = tile_height(gs);
		*sy = ((h / 2) as u32 * (dy as u32 - 1) - (screen.scroll_y % (h / 2)) as u32) as i32;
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
		let (screen_player, current) = {
			let screen = cx.ui.windows.part::<MainScreen>(id);
			(
				screen.screen_player,
				screen.current_unit_holder.current_unit,
			)
		};
		let gs = &mut *cx.gs;
		let map = &gs.scenario.map;
		if x < 0 || x >= map.width || y < 0 || y >= map.height {
			return None;
		}
		let index = map.tile_index(x, y);
		// The best defender of each class: land, sea and air.
		let mut best: [Option<UnitRef>; 3] = [None; 3];
		let mut strength_of = [0i32; 3];
		if gs.scenario.map.in_bounds(x, y) {
			let tile = gs.scenario.map.tile(gs, index);
			let mut stack = units::Stack { next: &mut next };
			let mut id = stack.first(gs, tile);
			while id != -1 {
				let found = find_unit(gs, id);
				let considered = 'unit: {
					let Some(u) = found else {
						break 'unit None;
					};
					if Some(u) == except {
						break 'unit None;
					}
					if Unit::containing_army(gs, u).is_some() {
						break 'unit None;
					}
					let unit = &gs.units[u];
					if unit.group_move != 0 && unit.has_escorters() {
						break 'unit None;
					}
					// One that moves or fights [guess] is the one shown.
					if unit.unknown_24e != 0 || unit.unknown_1dc != 0 || unit.moving != 0 {
						return Some(u);
					}
					if !Unit::is_visible_to(gs, u, screen_player, 1) {
						if is_multiplayer(gs) {
							gs.game.debug_bits &= !0xc;
						}
						let a = gs.units[u].animation.kind;
						if gs.game.debug_bits & 8 != 8 && a != 3 && a != 4 && a != 6 {
							break 'unit None;
						}
					}
					let unit = &gs.units[u];
					let a = unit.animation.kind;
					if (3..=6).contains(&a) || a == 9 {
						return Some(u);
					}
					if Some(u) == current && unit.owner == screen_player && unit.automated == 0 {
						return Some(u);
					}
					if unit.container != -1 {
						break 'unit None;
					}
					let hp = clamp_int(Unit::max_hit_points(gs, u) - gs.units[u].damage, 0, 9999);
					// Its defence with its fortification's bonus, by its
					// hit points.
					let mut bonus = 0;
					let r#type = gs.units[u].r#type;
					let class = civ3_game::state::scenario::unit_type(gs, r#type).unit_class;
					if let Some(army) = Unit::containing_army(gs, u) {
						bonus = Unit::fortification_bonus(gs, army);
					} else if class == civ3_game::biq::unit_type::UnitType::land {
						let (ux, uy) = (gs.units[u].x, gs.units[u].y);
						let m = &gs.scenario.map;
						let t = m.tile(gs, m.tile_index(ux, uy));
						if gs.tiles[t].is_water() == 0 && gs.units[u].state == Unit::fortified {
							let used = gs.units[u].moves_used;
							let left = Unit::max_move_points(gs, u) - used;
							if clamp_int(left, 0, 9999) > 0 {
								bonus = gs.scenario.rules.fortification_defence_bonus;
							}
						}
					}
					let strength = ((Unit::defence_strength(gs, u) as u32
						* (bonus + 100) as u32
						* hp as u32) as i32)
						/ 100;
					if !(0..=2).contains(&class) {
						break 'unit None;
					}
					Some((u, strength, class as usize))
				};
				if let Some((u, strength, class)) = considered
					&& civ3_game::fighter::Fighter::prefer_defender(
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
		let [land, sea, air] = best;
		let tile = gs.scenario.map.tile(gs, index);
		if gs.tiles[tile].is_water() != 0 {
			return sea.or(air).or(land);
		}
		land.or(sea).or(air)
	}

	/// Its cities' boxes on the map (C3X's Main_Screen_Form_draw_city_hud):
	/// of each city the screen player has explored (or with the debug bits'
	/// 8) on the screen, its name (with its civilization's adjective where
	/// the preferences say), its growth and production for the player's own
	/// cities, its size, its HUD icon and the trade icons above it, on
	/// `surface` (the screen's own where none), unless the advisors show.
	pub fn draw_city_hud(cx: &mut UiCx<'_>, id: WindowId, surface: Option<SurfaceAt>) {
		const never: i32 = 9999;
		let target = surface.unwrap_or(SurfaceAt::Form(id));
		let advisors = cx.ui.advisors.id;
		if Window::shown(cx, advisors) != 0 {
			return;
		}
		let mut clip = Clip::default();
		get_clip(cx, target, &mut clip);
		reset_clip(cx, target);
		cx.with_surface(target, |calls, s| {
			let es = calls.es();
			let mut gl = std::mem::take(&mut es.opengl_renderer);
			gl.init(es, Some(s));
			gl.set_opacity(0xff);
			gl.set_color(0x8000_0000);
			gl.set_line_width(1);
			es.opengl_renderer = gl;
		});
		// The colours are RGB555's: the original asks jgl's IsRGB565 (slot
		// 0xb4) for each, even for black, which answers 0 (jgl's
		// SurfaceFormat).
		const white: u32 = 0x8000_7fff;
		let style = |cx: &mut UiCx<'_>, color: u32| {
			cx.with_surface(target, |_, s| s.set_style0(color, 0xffff_ffff, 2, 2));
		};
		let font = |cx: &mut UiCx<'_>, f: Option<DrawingFontRef>| {
			cx.with_surface(target, |calls, s| {
				s.set_font(calls.es(), f, None, None, None);
			});
		};
		let shadow_font = |cx: &mut UiCx<'_>, shadow: u32| {
			let f = font_get(cx, 0x10, shadow as i32);
			font(cx, f);
		};
		let text_width = |cx: &mut UiCx<'_>, text: &[u8]| -> i32 {
			Surface::text_width(cx, target, Some(text)) as i32
		};
		let draw_text = |cx: &mut UiCx<'_>, text: &[u8], rect: &mut Clip| {
			let n = cstr::view(text).len() as i32;
			Surface::draw_text_in_rect(cx, target, text, rect, n);
		};
		let tint = |cx: &mut UiCx<'_>, rect: &Clip, color: u32, percent: u32| {
			if let Some(jgl) = jgl_surface_of(cx, target) {
				let (state, mut global) = civ3_engine::graphics::drawing::jgl_and_global(cx.es);
				civ3_jgl::surface::Surface::tint(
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
			if v == never {
				to.append(str_dash_dash.get());
			} else {
				let mut digits = [0u8; 12];
				write_decimal(&mut digits, v);
				to.append(cstr::view(&digits));
			}
		};
		let screen_player = cx.ui.windows.part::<MainScreen>(id).screen_player;
		let last = cx.gs.city_list.last;
		for i in 0..=last {
			let Some(city) = find_city(cx.gs, i) else {
				continue;
			};
			let (city_x, city_y, owner_index) = {
				let c = &cx.gs.cities[city];
				(i32::from(c.x), i32::from(c.y), i32::from(c.owner))
			};
			if !Game::has_debug_bit(cx.gs, 8)
				&& player_has_explored_tile(
					cx.gs,
					screen_player as u32 & 0xff,
					city_x as u32,
					city_y,
				) == 0
			{
				continue;
			}
			if cx
				.ui
				.windows
				.part::<MainScreen>(id)
				.tile_on_screen(cx.gs, city_x, city_y, 0, 0)
				== 0
				&& city_x != 0
			{
				continue;
			}
			let (mut sx, mut sy) = (0, 0);
			MainScreen::tile_to_point(cx, id, city_x, city_y, &mut sx, &mut sy);
			sy += 10;
			let city_font = cx.ui.windows.part::<MainScreen>(id).city_font;
			font(cx, city_font);
			// Its name, and its civ's adjective.
			let mut name_line = FixedString::<256>::new();
			name_line.append(cx.gs.cities[city].name.view());
			if cx.gs.game.preferences & 0x0020_0000 != 0 {
				name_line.append(str_space.get());
				name_line.append(str_open_paren.get());
				let adjective = Player::civ_adjective(cx.gs, owner_index);
				name_line.append(cstr::view(&adjective));
				name_line.append(str_close_paren.get());
			}
			// The turns it takes to grow and its production, of the
			// player's own cities or with the debug bits' 8, which a
			// network game clears.
			let mut own = owner_index as u32 == screen_player as u32;
			if !own {
				if is_multiplayer(cx.gs) {
					cx.gs.game.debug_bits &= !0xc;
				}
				own = cx.gs.game.debug_bits & 8 == 8;
			}
			let mut growth = 0;
			let mut order_line = FixedString::<256>::new();
			let mut width;
			if own {
				name_line.append(str_space.get());
				name_line.append(str_colon.get());
				let surplus = cx.gs.cities[city].yields[City::food_surplus as usize];
				if surplus <= 0 {
					growth = never;
				} else {
					let factor = Player::food_cost_factor(cx.gs, owner_index, false) as u32;
					let food = cx.gs.cities[city].food as u32;
					let level = City::size_level(cx.gs, city) as u32;
					growth = (((level + 1) * factor * 2 - food) as i32) / surplus;
					let level = City::size_level(cx.gs, city) as u32;
					let needed = ((level * 2 + 2) * factor - food) as i32;
					if (((surplus as u32) * (growth as u32)) as i32) < needed {
						growth += 1;
					}
					if growth == 0 {
						growth = if City::requires_improvement_to_grow(cx.gs, city) != -1 {
							never
						} else {
							1
						};
					} else if growth < 1 {
						growth = 1;
					}
				}
				number(&mut name_line, growth);
				let mut order = CityOrder::default();
				{
					let (mut t, mut o) = (0, 0);
					cx.gs.cities[city].get_order(Some(&mut t), Some(&mut o));
					order.r#type = t;
					order.id = o;
				}
				if order.r#type == City::improvement || order.r#type == City::unit {
					let name = if order.r#type == City::improvement {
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
					order_line.append(str_space.get());
					order_line.append(str_colon.get());
					let turns = City::order_turns(cx.gs, city, &mut order, true);
					number(&mut order_line, turns);
				}
				let order_width = text_width(cx, order_line.view());
				let name_width = text_width(cx, name_line.view());
				width = if name_width > order_width {
					text_width(cx, name_line.view())
				} else {
					text_width(cx, order_line.view())
				};
			} else {
				width = text_width(cx, name_line.view());
			}
			width += 0xc;
			if width & 1 != 0 {
				width += 1;
			}
			let half = width / 2;
			let icon = City::has_hud_icon(&mut cx.rules(), city);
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
			style(cx, white);
			tint(cx, &name_box, 0x8000_0000, 0x32);
			draw_text(cx, name_line.view(), &mut name_box);
			let band = rect(left, right, top(0xa), top(0xb));
			let owner_color = Player::color(&mut cx.rules(), owner_index);
			tint(cx, &band, owner_color, 0x19);
			let mut order_box = rect(left, right, top(0xb), top(0x15));
			tint(cx, &order_box, 0x8000_24a5, 0x19);
			let mut size_box = rect(left - 0x18, left, top(0), top(0x15));
			let owner_color = Player::color(&mut cx.rules(), owner_index);
			tint(cx, &size_box, owner_color, 0x19);
			// A frame where the governor manages it [guess]: bit 0x10 the
			// production, bit 1 the citizens.
			let governor_frame = |cx: &mut UiCx<'_>, b: &Clip| {
				cx.with_surface(target, |calls, s| {
					s.draw_frame_at(
						calls.es(),
						(b.left - 1) as u32,
						(b.top - 1) as u32,
						(b.right - 1) as u32,
						b.bottom as u32,
						white,
						white,
					);
				});
			};
			let governor = cx.gs.cities[city].governor;
			if own {
				if governor & 0x10 != 0 {
					governor_frame(cx, &order_box);
				}
				style(cx, white);
				draw_text(cx, order_line.view(), &mut order_box);
			}
			// Its size, shadowed, in the colour of its growth.
			let mut size_text = FixedString::<48>::new();
			let mut digits = [0u8; 12];
			write_decimal(&mut digits, cx.gs.cities[city].population.size);
			size_text.append(cstr::view(&digits));
			if cx.gs.game.preferences & 0x0200_0000 != 0 {
				shadow_font(cx, 1);
				style(cx, 0x8000_0000);
				draw_text(cx, size_text.view(), &mut size_box);
			}
			shadow_font(cx, 0);
			if own {
				if governor & 1 != 0 {
					governor_frame(cx, &size_box);
				}
				if growth != never {
					style(cx, white);
				} else if cx.gs.cities[city].yields[City::food_surplus as usize] < 0 {
					style(cx, 0x8000_7c00);
				} else {
					style(cx, 0x8000_7fe0);
				}
			} else {
				style(cx, white);
			}
			draw_text(cx, size_text.view(), &mut size_box);
			if icon {
				let icon_box = rect(right, right + 0x18, top(0), top(0x15));
				let owner_color = Player::color(&mut cx.rules(), owner_index);
				tint(cx, &icon_box, owner_color, 0x19);
				let (y, x) = (top(2), right + 2);
				draw_hud_icon(cx, city, target, x, y);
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
			if City::has_barracks(cx.gs, city) as u8 != 0
				&& owner_index as u32 == screen(cx).screen_player as u32
			{
				let sprite = cx.ui.barracks_icon;
				let off = offset(cx, sprite);
				let y = h + sy - 0x11;
				icon_at(cx, sprite, off + w + sx - 0x19, y);
			}
		}
		cx.with_surface(target, |_, s| s.set_style0(white, 0x8000_0000, 1, 1));
		let map_font = cx.ui.windows.part::<MainScreen>(id).map_font;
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
		let from = surface.hold_dc();
		let to = surface.hold_dc();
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
	let screen = cx.ui.main_screen.id;
	let turn_window = cx.ui.windows.part::<MainScreen>(screen).turn_window.id;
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
