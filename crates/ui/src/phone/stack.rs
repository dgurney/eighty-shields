//! Keep passengers next to their carrier even when a large stack fills
//! several pages.
use civ3_game::state::scenario;
use civ3_game::unit::{Unit, UnitRef};
use civ3_window::Rect;

use crate::labels::text;
use crate::main_screen::{Console, GameInterface};
use crate::state::UiCx;

use super::paint::{Align, INK, UMBER};
use super::pieces::{centered, inset};
use super::{Action, Layout, Phone};

fn selected(cx: &UiCx<'_>) -> Option<UnitRef> {
	cx.ui
		.windows
		.part::<Console>(cx.ui.console.id)
		.current_unit_holder
		.current_unit
		.filter(|&k| cx.gs.units.contains(k))
}

pub(super) fn at_unit(cx: &UiCx<'_>, active: UnitRef) -> Vec<UnitRef> {
	let a = &cx.gs.units[active];
	let mut units = Vec::new();
	if !cx.gs.scenario.map.in_bounds(a.x, a.y) {
		return units;
	}
	let tile = civ3_game::state::map::tile_at(cx.gs, a.x, a.y);
	let mut next = 0;
	let mut stack = civ3_game::state::units::Stack { next: &mut next };
	let mut id = stack.first(cx.gs, tile);
	while id != -1 {
		if let Some(k) = cx.gs.unit_list.object(id)
			&& cx.gs.units[k].owner == cx.ui.screen_player()
		{
			units.push(k);
		}
		id = stack.after(cx.gs);
	}
	units
}

pub(super) fn count(cx: &UiCx<'_>) -> usize {
	selected(cx).map_or(0, |active| at_unit(cx, active).len())
}

pub(super) fn activate(cx: &mut UiCx<'_>, k: UnitRef) {
	if let Some(active) = selected(cx)
		&& at_unit(cx, active).contains(&k)
		&& k != active
		&& Unit::containing_army(cx.gs, k).is_none()
	{
		Unit::select(&mut cx.rules(), k);
	}
}

pub(super) fn name(cx: &UiCx<'_>, k: UnitRef) -> String {
	let u = &cx.gs.units[k];
	if u.name.is_empty() {
		text(scenario::unit_type(cx.gs, u.r#type).name.view())
	} else {
		text(u.name.view())
	}
}

pub(super) fn draw(cx: &UiCx<'_>, phone: &Phone, page: &mut Layout) {
	let Some(active) = selected(cx) else {
		return;
	};
	let units = at_unit(cx, active);
	let a = &cx.gs.units[active];
	let caption = super::label(cx, civ3_game::labels::UNITS_SECTION);
	let title = if let Some(tile) = phone.status.unit.last() {
		format!("{tile}  ·  {caption} ({})", units.len())
	} else {
		caption
	};
	let body = page.dialog(&title, 682, 60 + units.len() as i32 * 58);
	let (list, offset, h) = page.rows(body, phone.offset, units.len() as i32, 55);
	page.clip = list;
	let focus = if a.container >= 0 { a.container } else { a.id };
	let mut members = units;
	members.sort_by_key(|&k| {
		let u = &cx.gs.units[k];
		let group = if u.container < 0 { u.id } else { u.container };
		(group != focus, group, u.container >= 0)
	});
	for (i, &k) in members.iter().enumerate() {
		let row = Rect::sized(list.left, list.top + i as i32 * h - offset, list.width(), h);
		if row.intersect(list).empty() {
			continue;
		}
		let u = &cx.gs.units[k];
		let proto = scenario::unit_type(cx.gs, u.r#type);
		let moved = matches!(u.orders, Unit::NO_ORDERS | Unit::EXHAUSTED)
			&& u.job < 0
			&& Unit::moves_left(cx.gs, k) == 0;
		let in_army = Unit::containing_army(cx.gs, k).is_some();
		page.explain(
			row,
			super::book::article(cx, crate::civilopedia::PediaItem::UNIT, u.r#type),
		);
		let action = if k == active || in_army || moved {
			Action::None
		} else {
			Action::Map(super::map::Command::Activate(k))
		};
		if page.hit(row, action) || k == active {
			page.fill(inset(row, 1, 1), 0x5545a6bf);
		}
		page.divider(Rect::sized(row.left, row.bottom - 2, row.width(), 2));
		let indent = if u.container >= 0 { 19 } else { 0 };
		page.picture(
			centered(
				Rect::sized(row.left + indent, row.top, 52, row.height()),
				48,
				48,
			),
			phone.assets.unit_icon(cx, u.r#type, u.owner, u.leader_kind),
		);
		let mut note = if let Some(carrier) = cx
			.gs
			.unit_list
			.object(u.container)
			.filter(|v| cx.gs.units[*v].owner == u.owner)
		{
			if in_army {
				name(cx, carrier)
			} else {
				format!("Aboard {}", name(cx, carrier))
			}
		} else if u.job >= 0 {
			text(
				scenario::record(cx.gs.scenario.worker_jobs.as_deref(), u.job)
					.order
					.view(),
			)
		} else if Unit::current_cargo(cx.gs, k) > 0 {
			let count = Unit::current_cargo(cx.gs, k);
			let cargo = format!("{count} {}", if count == 1 { "unit" } else { "units" });
			if proto.has_ability(civ3_game::biq::unit_type::UnitPrototype::ARMY as i32) {
				cargo
			} else {
				format!("Carrying {cargo}")
			}
		} else if !u.name.is_empty() {
			text(proto.name.view())
		} else {
			String::new()
		};
		if Unit::attack_strength(cx.gs, k) > 0 || Unit::defence_strength(cx.gs, k) > 0 {
			if !note.is_empty() {
				note.push_str(" · ");
			}
			let level = text(
				scenario::record(cx.gs.scenario.experience.as_deref(), u.experience)
					.name
					.view(),
			);
			note.push_str(&level);
			if !in_army {
				let hp = Unit::max_hit_points(cx.gs, k);
				note.push_str(&format!("  {}/{hp}", hp - u.damage));
			}
		}
		let state = if k == active {
			"Selected"
		} else if in_army {
			"In army"
		} else if moved {
			"No moves left"
		} else if u.orders == Unit::FORTIFIED {
			"Fortified"
		} else {
			""
		};
		let x = row.left + 53 + indent;
		let stats = 116;
		let width = row.right - x - stats - 2;
		let height = if note.is_empty() && state.is_empty() {
			h
		} else {
			h / 2
		};
		page.label(
			Rect::sized(x, row.top + 3, width, height - 2),
			super::trade::with_nationality(cx, name(cx, k), u.owner, u.race),
			16,
			true,
			INK,
			Align::Left,
		);
		page.center(
			Rect::sized(row.right - stats, row.top + 3, stats, height - 2),
			text(&GameInterface::calculate_combat_info(cx, k)),
			15,
			INK,
		);
		if !note.is_empty() {
			page.label(
				Rect::sized(x, row.top + height - 2, width, height - 1),
				note,
				14,
				false,
				UMBER,
				Align::Left,
			);
		}
		if !state.is_empty() {
			page.center(
				Rect::sized(row.right - stats, row.top + height - 2, stats, height - 1),
				state,
				14,
				UMBER,
			);
		}
	}
}
