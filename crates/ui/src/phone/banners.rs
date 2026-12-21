//! City labels follow the map but keep a fixed type size. The map pass
//! supplies only what this player is allowed to see, including wrapped copies.
use super::paint::{Align, Assets, GOLD, WHITE};
use super::pieces::{centered, inset};
use super::{Action, Layout};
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

// A diagonal step only sweeps part of its width through a given
// row. The empty corners can still hold a city name.
fn swept(start: Rect, end: Rect, row: Rect) -> Rect {
	if start == end {
		return start;
	}
	let (a, b) = if start.top <= end.top {
		(start, end)
	} else {
		(end, start)
	};
	let mut span = a.union(b);
	let dx = b.left - a.left;
	let dy = b.top - a.top;
	if dx != 0 && dy != 0 && row.top < b.bottom && row.bottom > a.top {
		let first = dx * (row.top - a.bottom).max(0);
		let last = dx * (row.bottom - a.top).min(dy);
		span.left = a.left + first.min(last).div_euclid(dy);
		span.right = a.right + (first.max(last) + dy - 1).div_euclid(dy);
	}
	span
}

// Find the free interval that contains the chosen anchor. A caption
// may shift within it, but never cross a unit and point at another city.
fn fit(
	x: i32,
	safe: Rect,
	area: Rect,
	touch: Rect,
	minimum: i32,
	obstacles: impl Iterator<Item = Rect>,
) -> Option<Rect> {
	let (mut left, mut right) = (safe.left, safe.right);
	for r in obstacles {
		if r.bottom <= touch.top || r.top >= touch.bottom {
			continue;
		}
		if r.right <= x {
			left = left.max(r.right);
		} else if r.left >= x {
			right = right.min(r.left);
		} else {
			return None;
		}
	}
	let width = area.width().min(right - left);
	if width < minimum || x < left || x > right {
		return None;
	}
	let start = (x - width / 2).clamp(left, right - width);
	Some(Rect::sized(start, area.top, width, area.height()))
}

fn pointer(page: &mut Layout, area: Rect, x: i32, y: i32, border: u32, color: u32) {
	let across = (area.left - x).max(x - area.right) > (area.top - y).max(y - area.bottom);
	let tip = if across {
		y.clamp(area.top + 9, area.bottom - 10)
	} else {
		if area.top > y && (area.left + area.width() / 2).abs_diff(x) <= 16 {
			return;
		}
		x.clamp(area.left + 9, area.right - 10)
	};
	for n in 0..8 {
		let slice = |width: i32| {
			if across {
				let col = if area.right < x {
					area.right + n
				} else {
					area.left - n - 1
				};
				Rect::sized(col, tip - width, 1, 2 * width + 1)
			} else {
				let row = if area.bottom < y {
					area.bottom + n
				} else {
					area.top - n - 1
				};
				Rect::sized(tip - width, row, 2 * width + 1, 1)
			}
		};
		page.fill(slice(8 - n), border);
		if n < 7 {
			page.fill(slice(7 - n), color);
		}
	}
}

pub(super) fn draw(
	cx: &UiCx<'_>,
	page: &mut Layout,
	assets: &mut Assets,
	banners: &[Banner],
	view: View,
	previous: Option<&Layout>,
) {
	let s = view.source;
	let d = view.target;
	let screen_x = |x: i32| d.left + ((x - s.left) * d.width()).div_euclid(s.width());
	let screen_y = |y: i32| d.top + ((y - s.top) * d.height()).div_euclid(s.height());
	// A fixed gap puts an elevated label under the wrong town on
	// the overview, and on top of the buildings at close range.
	let tile = screen_y(tile_height(cx.gs)) - screen_y(0);
	let roof = (3 * tile / 4).max(28);
	let screen = cx
		.ui
		.windows
		.part::<crate::main_screen::Console>(cx.ui.console.id);
	let render = &screen.render;
	let visible = &render.timers[..render.timer_count as usize];
	let mut figures = Vec::new();
	for unit in screen
		.current_unit_holder
		.current_unit
		.iter()
		.chain(visible.iter().flatten())
	{
		let Some(u) = cx.gs.units.get(*unit) else {
			continue;
		};
		let (x, y) = super::map::project(cx, u.x, u.y);
		let selected =
			render.battle_shown & 1 == 0 && Some(*unit) == screen.current_unit_holder.current_unit;
		// Include the selection ring and flag, which scale with the
		// underlying terrain even though the labels stay legible.
		let radius = if selected { tile * 5 / 9 } else { tile / 3 };
		let above = tile * 7 / 12;
		let below = if selected { tile * 2 / 9 } else { tile / 11 };
		let bounds = |x, y| {
			Rect::sized(
				screen_x(x) - radius,
				screen_y(y) - above,
				radius * 2,
				above + below,
			)
		};
		let start = bounds(x, y);
		let end = if u.moving != 0 {
			// A move keeps the old tile until the last frame. Reserve
			// the step up front, including a step across the map seam.
			// Animation coordinates stay at full scale on the overview.
			let a = &u.animation.status;
			let scale = if cx.gs.scenario.map_zoomed != 0 { 2 } else { 1 };
			let dx = (a.requested_x - (u.x + 1) * 64) / scale;
			let dy = (a.requested_y - (u.y + 1) * 32) / scale;
			bounds(x + dx, y + dy)
		} else {
			start
		};
		figures.push((start, end));
	}
	// The controls reserve their real touch bounds, including the
	// optional multiplayer clock and chat, before labels are placed.
	let mut occupied: Vec<_> = page
		.hits
		.iter()
		.filter(|(_, a)| !matches!(a, Action::Terrain(_)))
		.map(|(r, _)| *r)
		.collect();
	let field = page.device.safe;
	let orders = field.bottom - 74;
	// Locate City and the advisor screens bring a city to the centre.
	// Give that city the first choice of space in a crowded region.
	let mut cities: Vec<_> = banners.iter().collect();
	cities.sort_by_key(|b| {
		let dx = screen_x(b.x) - page.device.width / 2;
		let dy = screen_y(b.y) - page.device.height / 2;
		dx * dx + dy * dy
	});
	let in_view = |x: i32, y: i32| {
		y >= field.top - 8 && y < field.bottom && x >= field.left - 45 && x <= field.right + 45
	};
	for b in cities {
		let x = screen_x(b.x);
		let y = screen_y(b.y);
		let top = screen_y(b.top);
		if !in_view(x, y) {
			continue;
		}
		// During other players' turns the bottom row between the
		// minimap and the hourglass is free for cities along that edge.
		let mut safe = field;
		if y < orders || screen.current_unit_holder.current_unit.is_some() {
			safe.bottom = orders;
		}
		let name = &b.name;
		let order = &b.order;
		let icon = if b.icons[0] >= 0 { SIZE } else { 0 };
		let label = assets.measure(name, 14, true);
		let words = label.max(assets.measure(order, 13, false));
		// A custom name can leave the growth estimate and the owner's
		// adjective off the end. Reserve enough space even at the
		// smallest type size before trying the compact banner.
		let margin = SIZE + icon + 8;
		let name_min = (assets.measure(name, 12, true) + margin).max(44);
		let city_min = (assets.measure(&b.city_name, 12, true) + margin).max(44);
		let minimum = name_min.max(assets.measure(order, 12, false) + margin);
		let usual = words.clamp(58, (safe.width() / 3).clamp(197, 225));
		let width = ((usual + margin).max(minimum) + 4).min(safe.width());
		let height = if order.is_empty() { 29 } else { 39 };
		// A one-line label has the same touch height as a full one,
		// including when it sits flush against the edge of the safe area.
		let target = |r: Rect| {
			let bottom = if r.bottom <= orders {
				orders
			} else {
				safe.bottom
			};
			Rect::sized(
				r.left,
				((r.top + r.bottom) / 2 - 22).clamp(safe.top, bottom - 44),
				r.width(),
				44,
			)
		};
		let obstacles = |row| {
			occupied.iter().copied().chain(
				figures
					.iter()
					.map(move |&(start, end)| swept(start, end, row)),
			)
		};
		let clear = |r: Rect| {
			let row = target(r);
			r.intersect(safe) == r && obstacles(row).all(|p| row.intersect(p).empty())
		};
		// A gap between two units crossing the same tile can last a
		// single frame. Keep the existing position while it fits.
		let prior = previous.and_then(|old| {
			old.city_labels
				.iter()
				.find(|(at, _)| *at == (b.x, b.y))
				.map(|(_, r)| *r)
		});
		// If a unit enters the row, first make room along that row.
		// A vertical nudge can put the label in the unit's next step.
		let prior = prior.and_then(|r| {
			if clear(r) {
				return Some(r);
			}
			if x < r.left || x > r.right || r.intersect(safe) != r {
				return None;
			}
			let row = target(r);
			fit(x, safe, r, row, city_min, obstacles(row))
		});
		let retain =
			|w, h, min| prior.filter(|r| (min..=w).contains(&r.width()) && r.height() == h);
		// Moving diagonally leaves a different gap on every row.
		// Prefer a centred name, then the widest space still close
		// enough to identify this tile.
		let place = |at, h, width: i32, min| {
			let left = (x - width / 2).clamp(safe.left, safe.right - width);
			let mut best = None;
			for gap in 0..=tile / 3 {
				let y = if at >= y { at + gap } else { at - gap };
				let near = Rect::sized(left, y, width, h);
				if near.intersect(safe) != near {
					break;
				}
				if clear(near) {
					return Some(near);
				}
				let row = target(near);
				if best.is_none_or(|r: Rect| r.width() < width)
					&& let Some(room) = fit(x, safe, near, row, min, obstacles(row))
					&& best.is_none_or(|r| room.width() > r.width())
				{
					best = Some(room);
				}
			}
			best
		};
		// On a short display a unit stationed in the city can leave
		// just one row of space above the orders. Keep its city's tap
		// target available even when the normal gap does not fit.
		let snug = (orders - height - 2).clamp(y + 19, y + 30);
		// In a north-south pair the lower city may have space only
		// above it. Let it have that space if both can fit above.
		let lower = banners.iter().any(|other| {
			let (ox, oy) = (screen_x(other.x), screen_y(other.y));
			oy > y
				&& oy + 63 > safe.bottom
				&& oy - roof - 44 < top + 44
				&& (ox - x).abs() < width
				&& in_view(ox, oy)
		});
		let edge = (y - roof).min(orders - 2);
		let above = || place(edge - height, height, width, minimum);
		let below =
			|| place(top, height, width, minimum).or_else(|| place(snug, height, width, minimum));
		let first = || {
			retain(width, height, minimum).or_else(|| {
				if lower {
					above().or_else(below)
				} else {
					below().or_else(above)
				}
			})
		};
		// Dropping the project also frees its horizontal space. Keep
		// the owner's name and growth time whenever they still fit.
		let one_line = |width, min| {
			retain(width, 27, min)
				.or_else(|| place(y + 25, 27, width, min))
				.or_else(|| place(top, 27, width, min))
				.or_else(|| place(edge - 27, 27, width, min))
		};
		let short = (label.max(56) + 12 + SIZE + icon).min(width);
		// A column of units can fill both rows. Keep the pointer
		// alongside the city and clear of its selection ring.
		let beside = |width: i32, h: i32, min: i32| {
			let gap = tile * 5 / 9 + 8;
			let mut left = safe;
			let mut right = safe;
			left.right = safe.right.min(x - gap);
			right.left = safe.left.max(x + gap);
			let sides = [(left.right, left), (right.left, right)];
			let middle = y - h / 2;
			for gap in 0..=tile / 2 {
				let mut best = None;
				for at in [middle + gap, middle - gap] {
					if at < safe.top || at + h > safe.bottom {
						continue;
					}
					let area = Rect::sized(x, at, width, h);
					let row = target(area);
					for (anchor, space) in sides {
						if space.width() >= min
							&& let Some(room) = fit(anchor, space, area, row, min, obstacles(row))
							&& best.is_none_or(|r: Rect| room.width() > r.width())
						{
							best = Some(room);
						}
					}
				}
				if best.is_some() {
					return best;
				}
			}
			None
		};
		// Expand a shortened label once the player gets control.
		// Otherwise a brief gap between attacks can flash the full name.
		let busy = screen.turn_waiting == 0 || render.battle_shown != 0 || render.moving_count > 0;
		let keep = prior.filter(|r| busy && r.height() == 27 && r.width() >= city_min);
		let Some(area) = keep
			.or_else(first)
			.or_else(|| one_line(short, name_min))
			.or_else(|| {
				if city_min >= name_min {
					return None;
				}
				let compact =
					(assets.measure(&b.city_name, 14, true).max(56) + margin + 4).min(short);
				one_line(compact, city_min)
			})
			.or_else(|| beside(width, height, minimum))
			.or_else(|| beside(short, 27, city_min))
		else {
			continue;
		};
		page.city_labels.push(((b.x, b.y), area));
		let name = if area.width() < name_min {
			&b.city_name
		} else {
			name
		};
		let hit = target(area);
		occupied.push(hit);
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
			page.shadow(inset(size, 1, 1), &pop, 18, ink, Align::Center);
		} else {
			page.center(inset(size, 1, 1), pop, 18, ink);
		}
		if b.governor & 1 != 0 {
			page.bevel(inset(size, 1, 1), WHITE, WHITE);
		}
		page.fill(Rect::sized(body.left, body.top, 1, body.height()), border);
		if area.height() > 30 {
			let lower = Rect::sized(body.left, body.top + 20, body.width(), body.height() - 20);
			page.fill(lower, 0x89613627);
			page.fill(Rect::sized(body.left, lower.top, body.width(), 1), color);
			if b.governor & City::MANAGE_PRODUCTION != 0 {
				page.bevel(inset(lower, 1, 1), WHITE, WHITE);
			}
			page.label(inset(lower, 4, 0), order, 13, false, WHITE, Align::Center);
			page.center(
				Rect::sized(body.left + 4, body.top + 1, body.width() - 8, 19),
				name,
				14,
				WHITE,
			);
		} else {
			page.center(inset(body, 4, 1), name, 14, WHITE);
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
		pointer(page, area, x, y, border, color);
	}
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn diagonal_steps_leave_room_beside_the_path_in_either_direction() {
		let a = Rect::sized(0, 0, 10, 10);
		let b = Rect::sized(100, 50, 10, 10);
		let row = Rect::sized(0, 15, 110, 10);
		let path = Rect::sized(10, 15, 50, 10);
		assert_eq!(swept(a, b, row).intersect(row), path);
		assert_eq!(swept(b, a, row).intersect(row), path);
		let c = Rect::sized(100, 0, 10, 10);
		let d = Rect::sized(0, 50, 10, 10);
		assert_eq!(swept(c, d, row).intersect(row), Rect::sized(50, 15, 50, 10));
	}

	#[test]
	fn fit_the_name_and_population_between_units() {
		let safe = Rect::sized(62, 0, 750, 308);
		let area = Rect::sized(597, 277, 103, 29);
		let touch = Rect::sized(597, 264, 103, 44);
		let units = [Rect::sized(555, 231, 46, 47), Rect::sized(695, 231, 46, 47)];
		let place = |min| fit(648, safe, area, touch, min, units.into_iter());
		assert_eq!(place(92), Some(Rect::sized(601, 277, 94, 29)));
		assert_eq!(place(95), None);
	}
}
