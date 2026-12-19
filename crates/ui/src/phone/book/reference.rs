//! The Civilopedia can have more links than fit in the two original
//! scroll bars. Use the book's complete index in both directions so all
//! the advances, production choices and resources are within reach.
use super::super::{
	Layout,
	paint::{Align, INK, UMBER},
	pieces::{centered, inset},
};
use super::{Book, Item, Library};
use crate::civilopedia::{
	civilopedia_terrains::terrain_of, civilopedia_units::upgrade_to,
	civilopedia_worker_jobs::job_of,
};
use crate::civilopedia_page::{
	commerce_icon, culture_icon, food_icon, label, resource, shield_icon,
};
use crate::labels::text;
use crate::state::UiCx;
use civ3_engine::flc::SpriteRef;
use civ3_game::{biq::unit_type::UnitPrototype, labels as l, state::scenario};
use civ3_window::Rect;

const LINK: u32 = 0xff0a4299;
const ROW: i32 = 48;
const RIBBON: i32 = 25;

struct Stat {
	label: String,
	values: Vec<(String, Option<SpriteRef>)>,
}

enum Block {
	Stats(Vec<Stat>),
	Links(String, Vec<i32>),
	Pair([(String, i32); 2]),
	Advances {
		place: i32,
		requires: Vec<i32>,
		allows: Vec<i32>,
	},
}

#[derive(Default)]
pub(super) struct Sheet(Vec<Block>);

fn name(cx: &UiCx<'_>, id: u32) -> String {
	text(&label(cx, id).unwrap_or_default())
}

impl Sheet {
	pub(super) fn new(cx: &UiCx<'_>, lib: &Library, book: &mut Book, item: &Item) -> Self {
		let mut sheet = Self::default();
		if item.shown_more != 0
			|| matches!(
				item.kind,
				Item::CONCEPT_KIND | Item::CIVILIZATION | Item::INVALID
			) {
			return sheet;
		}
		if book.requires.is_empty() {
			book.requires.resize_with(lib.count as usize, Vec::new);
			for i in 0..lib.count {
				for to in lib.entry(i).entry().allowed_places() {
					book.requires[to as usize].push(i);
				}
			}
		}
		let mut requires = book.requires[item.place as usize].clone();
		requires.sort_by_key(|&k| lib.entry(k).entry().kind != Item::TECH);
		let mut allowed = item.allowed_places().collect::<Vec<_>>();
		let mut stats = Vec::new();
		let mut stat = |key, value: i32, icon| {
			stats.push(Stat {
				label: name(cx, key),
				values: vec![(value.to_string(), icon)],
			})
		};
		let mut related = None;
		let k = item.record;
		match item.kind {
			Item::TECH => {
				let techs = allowed.partition_point(|&e| lib.entry(e).entry().kind == Item::TECH);
				if techs > 0 && !requires.is_empty() {
					sheet.0.push(Block::Advances {
						place: item.place,
						requires: std::mem::take(&mut requires),
						allows: allowed.drain(..techs).collect(),
					});
				}
			}
			Item::UNIT => {
				let u = scenario::unit_type(cx.gs, k);
				stat(l::COST, u.shield_cost, Some(shield_icon(cx)));
				if u.population_cost != 0 {
					stat(l::POPULATION_COST, u.population_cost, None);
				}
				stat(l::ATTACK, u.attack, None);
				stat(l::DEFENSE, u.defence, None);
				if u.unit_class == UnitPrototype::AIR {
					stat(l::OPERATIONAL_RANGE, u.operational_range, None);
				} else {
					stat(l::MOVEMENT, u.movement, None);
				}
				if u.bombard_strength != 0 {
					stat(l::BOMBARD, u.bombard_strength, None);
					stat(l::BOMBARD_RANGE, u.bombard_range, None);
					stat(l::RATE_OF_FIRE, u.rate_of_fire, None);
				}
				if u.air_defence > 0 {
					stat(l::ANTI_AIR_DEFENSE, u.air_defence, None);
				}
				if u.capacity != 0 {
					stat(l::TRANSPORT_CAPACITY, u.capacity, None);
				}
				related = upgrade_to(cx, k).map(|p| (l::UPGRADES_TO, p));
			}
			Item::IMPROVEMENT | Item::GREAT_WONDER | Item::SMALL_WONDER => {
				let b = scenario::building(cx.gs, k);
				stat(l::COST, b.cost.wrapping_mul(10), Some(shield_icon(cx)));
				stat(l::MAINTENANCE, b.maintenance, Some(commerce_icon(cx)));
				if b.culture != 0 {
					stats.push(Stat {
						label: format!("{} {}", name(cx, l::CULTURE), name(cx, l::PER_TURN)),
						values: vec![(b.culture.to_string(), Some(culture_icon(cx)))],
					});
				}
				related = lib
					.link(Item::TECH, b.obsolete_by)
					.map(|p| (l::MADE_OBSOLETE_BY, p));
			}
			Item::WORKER_JOB => stat(l::BASE_TURNS, job_of(cx, item.place).turns, None),
			Item::TERRAIN => {
				let t = terrain_of(cx, item.place);
				stat(l::MOVEMENT_COST, t.movement_cost, None);
				stats.push(Stat {
					label: name(cx, l::DEFENSIVE_BONUS),
					values: vec![(format!("{}%", t.defence_bonus), None)],
				});
				let commerce = if k == cx.gs.scenario.terrain_count {
					format!("+{}", t.commerce)
				} else {
					t.commerce.to_string()
				};
				stats.push(Stat {
					label: name(cx, l::BASE_TILE_YIELD),
					values: vec![
						(t.food.to_string(), Some(food_icon(cx))),
						(t.shields.to_string(), Some(shield_icon(cx))),
						(commerce, Some(commerce_icon(cx))),
					],
				});
				for (label, value, icon) in [
					(l::IRRIGATION_BONUS, t.irrigation_bonus, food_icon(cx)),
					(l::MINING_BONUS, t.mining_bonus, shield_icon(cx)),
					(l::ROAD_BONUS, t.road_bonus, commerce_icon(cx)),
				] {
					stats.push(Stat {
						label: name(cx, label),
						values: vec![(format!("+{value}"), Some(icon))],
					});
				}
			}
			Item::BONUS_RESOURCE | Item::LUXURY_RESOURCE | Item::STRATEGIC_RESOURCE => {
				let g = resource(cx, k);
				let values = [
					(g.food, food_icon(cx)),
					(g.shields, shield_icon(cx)),
					(g.commerce, commerce_icon(cx)),
				]
				.map(|(v, s)| (format!("+{v}"), Some(s)))
				.into();
				stats.push(Stat {
					label: name(cx, l::TILE_BONUS),
					values,
				});
				// Resource pages group spaceship parts under one concept.
				let mut spaceship = false;
				allowed.retain_mut(|p| {
					let e = lib.entry(*p).entry();
					if e.kind != Item::IMPROVEMENT
						|| scenario::building(cx.gs, e.record).spaceship_part == -1
					{
						return true;
					}
					if let Some(at) = lib.place_of_key(b"GCON_Spaceship") {
						*p = at;
						return !std::mem::replace(&mut spaceship, true);
					}
					true
				});
			}
			_ => {}
		}
		if !stats.is_empty() {
			sheet.0.push(Block::Stats(stats));
		}
		if let Some((id, p)) = related {
			if requires.len() == 1 {
				sheet.0.push(Block::Pair([
					(name(cx, id), p),
					(name(cx, l::REQUIRES_HEADING), requires.pop().unwrap()),
				]));
			} else {
				sheet.0.push(Block::Links(name(cx, id), vec![p]));
			}
		}
		if !requires.is_empty() {
			sheet
				.0
				.push(Block::Links(name(cx, l::REQUIRES_HEADING), requires));
		}
		let kind = |p: i32| lib.entry(p).entry().kind;
		for group in allowed.chunk_by(|a, b| kind(*a) == kind(*b)) {
			let id = match kind(group[0]) {
				Item::TECH => l::ADVANCES,
				Item::UNIT => l::UNITS_SECTION,
				Item::IMPROVEMENT => l::CITY_IMPROVEMENTS,
				Item::GREAT_WONDER => l::GREAT_WONDERS,
				Item::SMALL_WONDER => l::SMALL_WONDERS,
				Item::WORKER_JOB => l::WORKER_ACTIONS,
				Item::GOVERNMENT => l::GOVERNMENTS,
				Item::CONCEPT_KIND => l::SPACESHIP_COMPONENTS,
				_ => l::RESOURCES,
			};
			sheet.0.push(Block::Links(
				format!("{}  ·  {}", name(cx, l::ALLOWS_HEADING), name(cx, id)),
				group.to_vec(),
			));
		}
		sheet
	}

	pub(super) fn height(&self, w: i32) -> i32 {
		self.0.iter().map(|b| b.height(w)).sum()
	}

	pub(super) fn draw(
		&self,
		cx: &UiCx<'_>,
		lib: &Library,
		book: &mut Book,
		page: &mut Layout,
		bounds: Rect,
	) {
		let w = bounds.width();
		let mut y = bounds.top;
		for block in &self.0 {
			let r = Rect::sized(bounds.left, y, w, block.height(w));
			y = r.bottom;
			if r.intersect(page.clip).empty() {
				continue;
			}
			match block {
				Block::Stats(stats) => {
					let columns = stat_columns(stats, w);
					let cell = w / columns;
					page.divider(r);
					for (i, s) in stats.iter().enumerate() {
						let i = i as i32;
						let area = Rect::sized(
							r.left + i % columns * cell,
							r.top + 2 + i / columns * 32,
							cell,
							32,
						);
						if area.intersect(page.clip).height() >= 26 {
							if i / columns % 2 == 0 {
								page.fill(area, 0x0d90634c);
							}
							s.draw(cx, page, inset(area, 9, 6));
						}
					}
				}
				Block::Pair(groups) => {
					let columns = link_columns(w).min(2);
					for (i, (heading, place)) in groups.iter().enumerate() {
						let i = i as i32;
						let x = r.left + i % columns * (w / columns);
						let y = r.top + i / columns * (RIBBON + ROW);
						ribbon(page, Rect::sized(x, y, w / columns, RIBBON), heading);
						let item = lib.entry(*place).entry();
						book.link(
							cx,
							page,
							Rect::sized(x, y + RIBBON, w / columns, ROW),
							item,
							&text(item.name.view()),
							LINK,
						);
					}
				}
				Block::Links(label, items) => {
					ribbon(page, r, label);
					let cols = link_columns(w);
					for (i, &k) in items.iter().enumerate() {
						let i = i as i32;
						let row = Rect::sized(
							r.left + i % cols * (w / cols),
							r.top + RIBBON + i / cols * ROW,
							w / cols,
							ROW,
						);
						let item = lib.entry(k).entry();
						book.link(cx, page, row, item, &text(item.name.view()), LINK);
					}
				}
				Block::Advances {
					place,
					requires,
					allows,
				} => {
					let entries = [(l::REQUIRES_HEADING, requires), (l::ALLOWS_HEADING, allows)];
					if w < 474 {
						let mut y = r.top;
						for (id, group) in entries {
							if group.is_empty() {
								continue;
							}
							ribbon(page, Rect::sized(r.left, y, w, RIBBON), &name(cx, id));
							y += RIBBON;
							for &k in group {
								let item = lib.entry(k).entry();
								book.link(
									cx,
									page,
									Rect::sized(r.left, y, w, ROW),
									item,
									&text(item.name.view()),
									LINK,
								);
								y += ROW;
							}
						}
						continue;
					}
					let middle = (r.left + r.right) / 2;
					let mid = (r.top + RIBBON + r.bottom) / 2;
					let span = (w - 82) / 2;
					for (i, (id, group)) in entries.into_iter().enumerate() {
						let right = i == 1;
						let left = if right {
							middle + 41
						} else {
							middle - 41 - span
						};
						ribbon(page, Rect::sized(left, r.top, span, RIBBON), &name(cx, id));
						let branch = if right { middle + 32 } else { middle - 32 };
						let top = mid - group.len() as i32 * ROW / 2;
						line(page, middle, mid, branch, mid);
						line(
							page,
							branch,
							top + ROW / 2,
							branch,
							mid + (group.len() as i32 - 1) * ROW / 2,
						);
						for (j, &k) in group.iter().enumerate() {
							let row = Rect::sized(left, top + j as i32 * ROW, span, ROW);
							let item = lib.entry(k).entry();
							line(
								page,
								branch,
								row.top + ROW / 2,
								if right { row.left } else { row.right },
								row.top + ROW / 2,
							);
							book.link(cx, page, row, item, &text(item.name.view()), LINK);
						}
					}
					book.picture(
						cx,
						page,
						Rect::sized(middle - 24, mid - 24, 48, 48),
						lib.entry(*place).entry(),
					);
				}
			}
		}
	}
}

fn line(page: &mut Layout, x: i32, y: i32, to_x: i32, to_y: i32) {
	page.fill(
		Rect::sized(
			x.min(to_x),
			y.min(to_y),
			(x - to_x).abs() + 1,
			(y - to_y).abs() + 1,
		),
		UMBER,
	);
}

fn ribbon(page: &mut Layout, r: Rect, label: &str) {
	page.divider(r);
	let width = (r.width() / 2).max(286).min(r.width() - 4);
	let tab = Rect::sized(r.left, r.top + 2, width, RIBBON - 4);
	if tab.intersect(page.clip).height() < tab.height() {
		return;
	}
	page.fill(tab, 0xbafffff8);
	page.bevel(tab, 0xfffcf6e0, 0xffad956d);
	page.center(inset(tab, 4, 0), label, 14, UMBER);
}

fn link_columns(w: i32) -> i32 {
	(w / 203).max(1)
}

fn stat_columns(stats: &[Stat], w: i32) -> i32 {
	if w < 435 || stats.len() == 1 || stats.iter().any(|s| s.values.len() > 1) {
		1
	} else {
		2
	}
}

impl Block {
	fn height(&self, w: i32) -> i32 {
		let n = |count: usize, cols: i32| (count as i32 + cols - 1) / cols;
		match self {
			Block::Stats(stats) => n(stats.len(), stat_columns(stats, w)) * 32 + 4,
			Block::Links(_, items) => RIBBON + n(items.len(), link_columns(w)) * ROW,
			Block::Pair(_) => n(2, link_columns(w)) * (RIBBON + ROW),
			Block::Advances {
				requires, allows, ..
			} if w < 474 => [requires, allows]
				.into_iter()
				.filter(|v| !v.is_empty())
				.map(|v| RIBBON + v.len() as i32 * ROW)
				.sum(),
			Block::Advances {
				requires, allows, ..
			} => RIBBON + ROW * requires.len().max(allows.len()) as i32 + 6,
		}
	}
}

impl Stat {
	fn draw(&self, cx: &UiCx<'_>, page: &mut Layout, area: Rect) {
		let cell = if self.values.len() > 1 {
			(area.width() / 5).min(70)
		} else if self.values[0].1.is_none() {
			44
		} else {
			62
		};
		let right = area.right - self.values.len() as i32 * cell;
		page.label(
			Rect::sized(area.left, area.top, right - area.left - 1, area.height()),
			&self.label,
			15,
			false,
			INK,
			Align::Left,
		);
		for (i, (value, icon)) in self.values.iter().enumerate() {
			let x = right + i as i32 * cell;
			let width = if let Some(s) = icon {
				page.sprite(
					cx,
					centered(
						Rect::sized(x + cell - 22, area.top, 22, area.height()),
						21,
						21,
					),
					*s,
				);
				cell - 25
			} else {
				cell
			};
			page.label(
				Rect::sized(x, area.top, width, area.height()),
				value,
				16,
				true,
				INK,
				Align::Right,
			);
		}
	}
}
