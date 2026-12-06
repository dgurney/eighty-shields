//! The colonies' labels drawn on the map's surface, as the map renderer
//! draws it.

use civ3_base::FixedString;
use civ3_base::literals::source as literals;
use civ3_engine::graphics::drawing::{as_holder, jgl_and_global};
use civ3_engine::pcx::{Clip, Surface};
use civ3_engine::regions::WindowId;
use civ3_game::map::Map;
use civ3_game::player::Player;
use civ3_game::state::scenario;
use civ3_jgl::surface::Surface as JglSurface;

use crate::engine::form::{SurfaceAt, Window};
use crate::engine::text::text_flow::SurfaceTextFlow;
use crate::engine::text::text_markup::SurfaceTextMarkup;
use crate::main::main_screen::label_at;
use crate::main::main_screen_city_site::lines_on;
use crate::main_screen::MainScreen;
use crate::map::map_renderer::with_resource_sprite;
use crate::state::UiCx;

/// Text label offset and RGB555 box colors (the original queries IsRGB565,
/// which returns 0).
const colony_label: u32 = 0xacc;
const name_back: u32 = 0x8000_0000;
/// "GOOD"
const good_record: u32 = 0x444f_4f47;

/// The pixels of `rect` on `dest` mixed with `color`, where it has a jgl
/// surface.
fn fill(cx: &mut UiCx<'_>, dest: SurfaceAt, rect: &Clip, color: u32, percent: i32) {
	let Some(jgl) = dest.get(cx).jgl_surface else {
		return;
	};
	let (state, mut global) = jgl_and_global(cx.es);
	JglSurface::tint(
		state,
		jgl,
		Some(rect),
		color as i32,
		percent,
		as_holder(&mut global),
	);
}

fn style(cx: &mut UiCx<'_>, dest: SurfaceAt) {
	dest.get(cx).set_style0(0x80007fff, 0xffffffff, 2, 2);
}

impl MainScreen {
	/// The colonies' labels drawn on `surface`, the map's, as the map
	/// renderer draws it (0x004e48d0), unless the advisors are shown: of
	/// each tile with a colony, a box of its owner's name ("Colony, " and
	/// its formal name) over a band of its colour, a band of its tile's
	/// resource where the owner knows its tech, framed, and a flag of the
	/// owner's colour with the resource's icon, shaded and plain.
	pub fn draw_colony_labels(cx: &mut UiCx<'_>, id: WindowId, surface: SurfaceAt) {
		let mut owner_text = FixedString::<0x100>::new();
		let mut good_text = FixedString::<0x100>::new();
		let (mut px, mut py) = (0, 0);
		let mut record_slot: Option<i32> = None;
		let mut name_box = Clip::default();
		let mut owner_band = Clip::default();
		let mut good_band = Clip::default();
		let mut flag_box = Clip::default();
		let advisors = cx.ui.advisors.id;
		if Window::shown(cx, advisors) != 0 {
			return;
		}
		let dest = surface;
		lines_on(cx, dest);
		let gl = &mut cx.es.opengl_renderer;
		gl.set_opacity(0xff);
		gl.set_color(0x8000_0000);
		gl.set_line_width(1);
		let has_tech = |cx: &UiCx<'_>, owner: i32, good: i32| {
			let tech = scenario::resource(cx.gs, good).required_tech;
			Player::has_tech(cx.gs, owner, tech)
		};
		let tile = |cx: &UiCx<'_>, i: i32| cx.gs.scenario.map.tile(cx.gs, i);
		let count = i32::from(cx.gs.scenario.map.tile_count as u16);
		for i in 0..count {
			if !cx.gs.tiles[tile(cx, i)].has_colony() {
				continue;
			}
			let mut has_good = false;
			good_text.chars[0] = 0;
			owner_text.chars[0] = 0;
			let city_font = cx.ui.windows.part::<MainScreen>(id).city_font;
			cx.with_surface(dest, |calls, s| {
				s.set_font(
					civ3_engine::pcx::SurfaceOwner::es(calls),
					city_font,
					None,
					None,
					None,
				)
			});
			if !cx.gs.tiles[tile(cx, i)].has_colony() {
				continue;
			}
			let building = i32::from(cx.gs.tiles[tile(cx, i)].get_building());
			let Some(colony) = cx.gs.colony_list.object(building) else {
				continue;
			};
			let label = label_at(cx, colony_label);
			owner_text.append(&label);
			owner_text.append(literals::str_comma_space.get());
			let building = &cx.gs.map_buildings[colony];
			let owner = i32::from(building.owner());
			let (colony_x, colony_y) = (i32::from(building.x()), i32::from(building.y()));
			let formal = Player::civ_formal_name(&mut cx.rules(), owner);
			owner_text.append(&formal);
			// Resource at colony tile (16-bit coordinate indexing matches the
			// original).
			let mut good = 0;
			let resource = |cx: &UiCx<'_>| {
				let map = &cx.gs.scenario.map;
				let index = ((map.width >> 1) as u32)
					.wrapping_mul(u32::from(colony_y as u16))
					.wrapping_add(u32::from(colony_x as u16) >> 1)
					& 0xffff;
				cx.gs.tiles[tile(cx, index as i32)].get_resource()
			};
			if resource(cx) > -1 {
				has_good = true;
				let r = resource(cx);
				let name = scenario::resource(cx.gs, r).name.view().to_vec();
				good_text.append(&name);
				good = resource(cx);
			}
			let screen = cx.ui.main_screen.id;
			MainScreen::tile_to_point(cx, screen, colony_x, colony_y, &mut px, &mut py);
			let top = py + 10;
			py = top;
			let owner_width = Surface::text_width(cx, dest, Some(owner_text.view())) as i32;
			let good_width = Surface::text_width(cx, dest, Some(good_text.view())) as i32;
			let wider = if good_width > owner_width {
				good_text
			} else {
				owner_text
			};
			let half = Surface::text_width(cx, dest, Some(wider.view())) as i32 / 2;
			let x = px;
			// Tile width and vertical box offset (7/16 of tile height).
			let zoom = cx.gs.scenario.map.zoomed(cx.gs);
			let width = if zoom { 0x40 } else { 0x80 };
			let below = ((if zoom { 0x20 } else { 0x40 }) / 4 * 7) / 2;
			let edge = |left: bool| if left { -half - 0x1c } else { half + 5 };
			let frame = |cx: &mut UiCx<'_>, left1: bool, dy1: i32, left2: bool, dy2: i32| {
				let (y2, x2) = (below + top + dy2, width / 2 + edge(left2) + x);
				let (y1, x1) = (below + top + dy1, width / 2 + edge(left1) + x);
				cx.es.opengl_renderer.draw_line(x1, y1, x2, y2);
			};
			frame(cx, true, 0, false, 0);
			frame(cx, true, 0, true, 0x15);
			frame(cx, false, 0, false, 0x15);
			frame(cx, true, 0x15, false, 0x15);
			let place = |rect: &mut Clip, left: i32, right: i32, top_by: i32, bottom_by: i32| {
				rect.left = width / 2 + left + x;
				rect.right = width / 2 + right + x;
				rect.top = below + top + top_by;
				rect.bottom = below + top + bottom_by;
			};
			place(&mut name_box, -half - 4, half + 4, 0, 0xa);
			style(cx, dest);
			fill(cx, dest, &name_box, name_back, 0x32);
			let length = owner_text.size() as i32;
			Surface::draw_text_in_rect(cx, dest, owner_text.view(), &mut name_box, length);
			place(&mut owner_band, -half - 4, half + 4, 0xa, 0xb);
			let color = Player::color(&mut cx.rules(), owner);
			fill(cx, dest, &owner_band, color, 0x19);
			place(&mut good_band, -half - 4, half + 4, 0xb, 0x15);
			fill(cx, dest, &good_band, 0x8000_24a5, 0x19);
			style(cx, dest);
			if has_good && has_tech(cx, owner, good) {
				let length = good_text.size() as i32;
				Surface::draw_text_in_rect(cx, dest, good_text.view(), &mut good_band, length);
			}
			place(&mut flag_box, -half - 0x1c, -half - 4, 0, 0x15);
			let color = Player::color(&mut cx.rules(), owner);
			fill(cx, dest, &flag_box, color, 0x19);
			if !has_good || !has_tech(cx, owner, good) {
				continue;
			}
			Map::scenario_record(cx.gs, good_record, good, Some(&mut record_slot));
			let Some(record) = record_slot else {
				continue;
			};
			let (fx, fy) = (flag_box.left, flag_box.top);
			let icon = scenario::resource(cx.gs, record).icon;
			let own = SurfaceAt::Form(cx.ui.main_screen.id);
			let shade = cx.es.resource_shade.clone().unwrap_or_default();
			with_resource_sprite(cx, icon, true, |cx, sprite| {
				cx.with_surface(own, |calls, surface| {
					sprite.draw_shaded_scaled(
						civ3_engine::pcx::SurfaceOwner::es(calls),
						Some(surface),
						fx as u32,
						fy as u32,
						&shade,
						1,
						1,
						2,
						None,
					)
				});
			});
			let (left, top) = (flag_box.left, flag_box.top);
			with_resource_sprite(cx, icon, false, |cx, sprite| {
				cx.with_surface(dest, |calls, surface| {
					sprite.draw_scaled(calls, Some(surface), left as u32, top as u32, 1, 1, 2, None)
				});
			});
		}
	}
}
