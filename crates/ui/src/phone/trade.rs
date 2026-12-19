//! Keep the partners and goods in the advisor's order. Put the names of
//! resources and trade partners beside the icons in place of hover tips.
use super::advisors::{Command, cmd, tab};
use super::paint::{Align, INK, Paint, Picture, UMBER};
use super::pieces::{centered, inset};
use super::{Layout, Phone};
use crate::advisors::advisor_trade::{deal_items, listed, others, spare_count};
use crate::labels::text;
use crate::state::UiCx;
use civ3_game::city::City;
use civ3_game::player::Leader;
use civ3_game::state::scenario;
use civ3_window::Rect;

pub fn nation(cx: &UiCx<'_>, k: i32) -> String {
	let p = &cx.gs.players[k as usize];
	if p.custom_formal_name.is_empty() {
		text(scenario::civilization(cx.gs, p.race).name.view())
	} else {
		text(p.custom_formal_name.view())
	}
}

pub fn draw(cx: &UiCx<'_>, phone: &Phone, page: &mut Layout, r: Rect) {
	let section = phone.advisors.tab;
	for (i, caption) in ["Resources", "Partners", "Cities"].into_iter().enumerate() {
		let i = i as i32;
		page.tab(
			Rect::sized(r.left + i * r.width() / 3, r.top, r.width() / 3, 46),
			caption,
			i == section,
			tab(i),
		);
	}
	let area = Rect::sized(r.left + 3, r.top + 49, r.width() - 6, r.height() - 50);
	let offset = phone.offset;
	let me = cx.ui.screen_player();
	let goods = 0..cx.gs.scenario.resource_count;
	let mut entries = Vec::new();
	let a = &cx.gs.players[me as usize];
	let empty = match section {
		0 => {
			for g in goods {
				let local = if a.has_local_resource(g) {
					spare_count(cx, me, g) + 1
				} else {
					0
				};
				let import = Leader::count_resource_imports(cx.gs, me, g);
				let export = Leader::count_resource_exports(cx.gs, me, g);
				if local + import + export == 0 {
					continue;
				}
				let mut info = Vec::new();
				if local > 0 {
					info.push(format!("Local  {local}"));
				}
				for (incoming, total) in [(true, import), (false, export)] {
					if total == 0 {
						continue;
					}
					let names: Vec<_> = others(cx)
						.into_iter()
						.filter(|&p| {
							let (from, to) = if incoming { (p, me) } else { (me, p) };
							deal_items(cx, from, to)
								.into_iter()
								.any(|[kind, good, _]| matches!(kind, 5 | 6) && good == g)
						})
						.map(|p| nation(cx, p))
						.collect();
					let label = if incoming { "From" } else { "To" };
					info.push(if names.is_empty() {
						format!("{}  {total}", if incoming { "Import" } else { "Export" })
					} else {
						format!("{label} {}", names.join(", "))
					});
				}
				entries.push((
					text(scenario::resource(cx.gs, g).name.view()),
					info.join("  ·  "),
					vec![g],
					Command::Resource(g),
				));
			}
			"No strategic or luxury resources"
		}
		1 => {
			let mut partners: Vec<_> = others(cx).into_iter().filter(|&k| listed(cx, k)).collect();
			partners.sort_by_key(|&k| {
				(
					!Leader::trades_resource_with(cx.gs, me, k),
					!Leader::can_trade_with(cx.gs, me, k, true),
				)
			});
			for k in partners {
				let status = if a.at_war[k as usize] != 0 {
					"At war"
				} else if a.embargoes[k as usize] != 0
					|| cx.gs.players[k as usize].embargoes[me as usize] != 0
				{
					"Embargo"
				} else if Leader::trades_resource_with(cx.gs, me, k) {
					"Trading"
				} else if Leader::can_trade_with(cx.gs, me, k, true) {
					"Trade route"
				} else {
					"No trade route"
				};
				let sells = goods
					.clone()
					.filter(|&g| Leader::can_export_resource_to(cx.gs, k, me, g, true, true, true))
					.collect();
				entries.push((
					nation(cx, k),
					String::from(status),
					sells,
					Command::Trade(k),
				));
			}
			"No known trade partners"
		}
		_ => {
			for k in 0..=cx.gs.city_list.last {
				let Some(city) = cx.gs.city_list.object(k) else {
					continue;
				};
				let c = &cx.gs.cities[city];
				if c.owner as i32 != me {
					continue;
				}
				let linked = City::reaches_capital(cx.gs, city);
				let local = if linked {
					vec![]
				} else {
					goods
						.clone()
						.filter(|&g| c.resources & (1 << (g & 31)) != 0)
						.collect()
				};
				entries.push((
					text(c.name.view()),
					String::from(if linked { "Connected" } else { "Unconnected" }),
					local,
					Command::Open(k),
				));
			}
			entries.sort_by_key(|v| v.1 != "Unconnected");
			"No cities"
		}
	};
	if entries.is_empty() {
		page.center(area, empty, 17, UMBER);
		return;
	}
	let widest = entries.iter().map(|v| v.2.len() as i32).max().unwrap_or(0);
	let cols = if section != 1 && area.width() >= 564 && (section == 0 || widest == 0) {
		2
	} else {
		1
	};
	let contact = if section == 1 { 109 } else { 0 };
	let capacity = (((area.width() - 46) * 61 / 100 - contact - 16) / 44).max(1);
	let stride = 57 + ((widest - 1).max(0) / capacity) * 44;
	let (list, y, stride) = page.rows(
		area,
		offset,
		(entries.len() as i32 + cols - 1) / cols,
		stride,
	);
	let w = list.width() / cols;
	page.clip = list;
	for (i, (name, details, items, command)) in entries.into_iter().enumerate() {
		let i = i as i32;
		let row = Rect::sized(
			list.left + i % cols * w,
			list.top + i / cols * stride - y,
			w,
			stride,
		);
		if row.intersect(list).empty() {
			continue;
		}
		let action = cmd(command);
		if page.hit(row, action) {
			page.fill(inset(row, 1, 1), 0x6ec88724);
		}
		let x = row.left + if section == 0 { 55 } else { 6 };
		let room = if section == 1 || section == 2 && widest > 0 {
			w * 39 / 100
		} else {
			row.right - x - 6
		};
		let colour = if matches!(
			details.as_str(),
			"At war" | "No trade route" | "Unconnected" | "Embargo"
		) {
			0xff9d1c09
		} else {
			UMBER
		};
		page.label(
			Rect::sized(x, row.top + 1, room, 29),
			name,
			17,
			true,
			INK,
			Align::Left,
		);
		page.label(
			Rect::sized(x, row.top + 29, room, 23),
			details,
			14,
			false,
			colour,
			Align::Left,
		);
		let start = if section == 0 {
			row.left + 1
		} else {
			row.left + room + 8
		};
		let step = if section == 0 {
			49
		} else {
			((row.right - 5 - start - contact) / capacity).clamp(44, 49)
		};
		for (j, g) in items.into_iter().enumerate() {
			let j = j as i32;
			let cell = Rect::sized(
				start + j % capacity * step,
				row.top + 6 + j / capacity * 44,
				step,
				44,
			);
			resource(cx, page, g, cell);
			page.hit(cell, cmd(Command::Resource(g)));
		}
		if section == 1 {
			page.button(
				Rect::sized(row.right - 108, row.top + 3, 108, 49),
				"Contact",
				action,
			);
		}
		page.divider(Rect::sized(row.left + 4, row.bottom - 2, w - 9, 2));
	}
	page.clip = page.device.bounds();
}

pub fn resource(cx: &UiCx<'_>, page: &mut Layout, g: i32, area: Rect) {
	let good = scenario::resource(cx.gs, g);
	if let Some(pic) = cx
		.gs
		.scenario
		.map
		.renderer
		.resource_sprites
		.as_ref()
		.and_then(|v| v.get(good.icon as usize))
		.and_then(|s| Picture::from_sprite(cx.es, s))
	{
		page.paint(centered(area, 44, 44), Paint::Snapshot(pic.into()));
	}
}
