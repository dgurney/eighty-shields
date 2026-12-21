//! City labels follow the map but keep a fixed type size. The map pass
//! supplies only what this player is allowed to see, including wrapped copies.
use super::paint::{Align, Assets, BLACK, GOLD, Paint, TextStyle, WHITE};
use super::pieces::{centered, inset};
use super::{Action, Layout};
use crate::engine::form::GraphicWindow;
use crate::map::map_renderer::tile_height;
use crate::state::UiCx;
use civ3_game::{city::City, game::Game};
use civ3_window::{Rect, phone::View};

pub(crate) struct Banner {
	pub x: i32,
	pub y: i32,
	pub top: i32,
	pub name: String,
	pub city_name: String,
	pub order: String,
	pub population: i32,
	pub size_color: u16,
	pub owner_color: u16,
	pub own: bool,
	pub governor: u32,
	pub icons: [i32; 3],
}

const SIZE: i32 = 32;

// Unlike paged lists, a label scrolls continuously through the edge.
fn caption(page: &mut Layout, area: Rect, text: &str, size: i32, bold: bool, color: u32) {
	page.paint(
		area,
		Paint::Label(
			text.into(),
			TextStyle {
				size,
				bold,
				color,
				align: Align::Center,
				allow_partial: true,
			},
		),
	);
}

pub(super) fn draw(
	cx: &UiCx<'_>,
	page: &mut Layout,
	assets: &mut Assets,
	banners: &[Banner],
	view: View,
) {
	let s = view.source;
	let d = view.target;
	let screen_x = |x: i32| d.left + ((x - s.left) * d.width()).div_euclid(s.width());
	let screen_y = |y: i32| d.top + ((y - s.top) * d.height()).div_euclid(s.height());
	let window = cx.ui.windows.part::<GraphicWindow>(cx.ui.turn_window());
	let units = window
		.surface
		.jgl_buffer
		.map(|id| &cx.es.jgl_state.surfaces[id]);

	let tile = tile_height(cx.gs) * d.height() / s.height();
	let full_height = (tile - 1).clamp(32, 39);

	// The map pass supplies the desktop label's top edge. Let the
	// controls and screen edges clip it as the tile scrolls past.
	for b in banners {
		let x = screen_x(b.x);
		let top = screen_y(b.top);
		let order = &b.order;
		let height = if order.is_empty() { 29 } else { full_height };
		if top >= page.clip.bottom || top + height <= page.clip.top {
			continue;
		}
		// In crowded rows share the space between city centres. Use
		// distances in map pixels so rounding during a pan can't
		// change the width or switch between short and full names.
		let room = banners
			.iter()
			.filter(|other| {
				other.x != b.x && (other.top - b.top).abs() * d.height() < full_height * s.height()
			})
			.map(|other| (other.x - b.x).abs() * d.width() / s.width() - 2)
			.fold(page.device.safe.width(), i32::min);
		let icon = if b.icons[0] >= 0 { SIZE } else { 0 };
		let margin = SIZE + icon + 12;
		let name = if assets.measure(&b.name, 12, true) + margin > room {
			&b.city_name
		} else {
			&b.name
		};
		let words = assets
			.measure(name, 14, true)
			.max(assets.measure(order, 13, false));
		let width = (words.max(58) + margin).min(room.max(margin + 32));
		let area = Rect::sized(x - width / 2, top, width, height);
		let visible = area.intersect(page.clip);
		if visible.empty() {
			continue;
		}
		let hit = Rect::sized(area.left, top + (height - 44) / 2, width, 44);
		let pressed = page.hit(hit, Action::Banner(b.x, b.y, b.own));
		let color = 0xee000000 | civ3_render2d::rgb555_to_rgb(b.owner_color);
		let border = if pressed { GOLD } else { 0xff201708 };
		let body = Rect::sized(
			area.left + SIZE,
			area.top,
			area.width() - SIZE - icon,
			area.height(),
		);
		page.fill(area, 0x78090300);
		page.fill(body, 0x86151009);
		let size = Rect::sized(area.left, area.top, SIZE, area.height());
		page.fill(size, color);
		let pop = b.population.to_string();
		let ink = 0xff000000 | civ3_render2d::rgb555_to_rgb(b.size_color);
		if cx.gs.game.preferences & Game::CITY_POPULATION_SHADOW != 0 {
			let shadow = Rect::sized(size.left + 2, size.top + 2, SIZE - 2, height - 2);
			caption(page, shadow, &pop, 18, true, BLACK);
		}
		caption(page, inset(size, 1, 1), &pop, 18, true, ink);
		if b.governor & 1 != 0 {
			page.bevel(inset(size, 1, 1), WHITE, WHITE);
		}
		page.fill(Rect::sized(body.left, body.top, 1, body.height()), border);
		if !order.is_empty() {
			let split = (height + 1) / 2;
			let lower = Rect::sized(body.left, body.top + split, body.width(), height - split);
			page.fill(lower, 0x89613627);
			page.fill(Rect::sized(body.left, lower.top, body.width(), 1), color);
			if b.governor & City::MANAGE_PRODUCTION != 0 {
				page.bevel(inset(lower, 1, 1), WHITE, WHITE);
			}
			caption(page, inset(lower, 4, 0), order, 13, false, WHITE);
			caption(
				page,
				Rect::sized(body.left + 4, body.top + 1, body.width() - 8, split - 1),
				name,
				14,
				true,
				WHITE,
			);
		} else {
			caption(page, inset(body, 4, 1), name, 14, true, WHITE);
		}
		if icon != 0 {
			let badge = Rect::sized(body.right, body.top, icon, body.height());
			page.fill(badge, color);
			let side = badge.height().min(30);
			for &i in b.icons.iter().filter(|&&i| i >= 0) {
				page.sprite(
					cx,
					centered(badge, side, side),
					cx.ui.espionage_icons[i as usize],
				);
			}
			if let Some(&i) = b.icons.iter().find(|&&i| i == 0 || i == 2) {
				let badge_hit = Rect::sized(badge.right - 44, hit.top, 44, 44);
				if page.hit(badge_hit, Action::CityIcon(i)) {
					page.bevel(inset(badge, 1, 1), GOLD, GOLD);
				}
			}
		}
		page.bevel(inset(area, 1, 1), 0x38ffffff, 0x61000000);
		page.bevel(area, border, border);

		if let Some(units) = units {
			show_units(page, units, view, visible);
		}
	}
}

// The original draws units over the city names. Expose those pixels
// of the live map and pass touches through to it too.
fn show_units(page: &mut Layout, units: &civ3_jgl::surface::JglBuffer, view: View, visible: Rect) {
	let s = view.source;
	let d = view.target;
	// Invert View::point at the boundary between two source pixels.
	let screen_x = |x: i32| d.left + ((x - s.left) * d.width() + (s.width() - 1) / 2) / s.width();
	let screen_y = |y: i32| d.top + ((y - s.top) * d.height() + (s.height() - 1) / 2) / s.height();
	let key = (units.clear_colour() as u16).to_le_bytes();
	let (left, top) = view.point(visible.left, visible.top);
	let (right, bottom) = view.point(visible.right - 1, visible.bottom - 1);
	units.with_pixels(|data, layout| {
		for y in top..=bottom {
			let row = &data[y as usize * layout.stride..];
			let (pixels, _) = row[left as usize * 2..(right + 1) as usize * 2].as_chunks::<2>();
			let mut x = left;
			for run in pixels.chunk_by(|a, b| (*a == key) == (*b == key)) {
				let end = x + run.len() as i32;
				if run[0] != key {
					let span = Rect {
						left: screen_x(x),
						right: screen_x(end),
						top: screen_y(y),
						bottom: screen_y(y + 1),
					}
					.intersect(visible);
					page.paint(span, Paint::Cutout);
					page.hit(span, Action::Terrain(view));
				}
				x = end;
			}
		}
	});
}
