//! Show the same two armies as F3, one at a time. The unit lists come
//! from the advisor, whose visibility rules differ from the city lists.
use civ3_engine::regions::WindowId;
use civ3_game::city::City;
use civ3_game::net::multiplayer::is_multiplayer;
use civ3_game::player::Leader;
use civ3_game::state::scenario;
use civ3_game::unit::{Unit, UnitRef};
use civ3_window::Rect;

use super::advisors::{self, Command as Advisor};
use super::paint::{Align, Assets, INK, UMBER};
use super::pieces::{centered, inset};
use super::trade::nation;
use super::{Action, Layout, Phone};
use crate::advisor_military::MilitaryAdvisor;
use crate::advisors::advisor_military::screen;
use crate::advisors::advisor_military_draw::has_military_map;
use crate::labels::text;
use crate::main_screen::GameInterface;
use crate::state::UiCx;

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub(super) enum Group {
	City(i32),
	Family(i32),
}

#[derive(Default)]
pub(super) struct Roster {
	rival: bool,
	group: Option<(Group, i32)>,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub(super) enum Command {
	Rival(bool),
	Tab(i32),
	Group(Option<Group>),
	Locate(UnitRef),
	Menu(UnitRef),
}

fn cmd(command: Command) -> Action {
	Action::Military(command)
}

pub(super) fn handle(cx: &mut UiCx<'_>, command: Command) {
	let phone = cx.ui.phone.as_mut().unwrap();
	let Some(f) = phone.focus else {
		return;
	};
	let state = &mut phone.advisors.military;
	let id = f.id;
	match command {
		Command::Group(next) => {
			let old = state.group.take();
			state.group = next.map(|k| (k, phone.offset));
			phone.offset = old.map_or(0, |(_, pos)| pos);
		}
		Command::Locate(unit) => {
			MilitaryAdvisor::locate(cx, unit);
		}
		Command::Menu(unit) => MilitaryAdvisor::unit_right_click_menu(cx, id, 380, 270, Some(unit)),
		Command::Rival(_) | Command::Tab(_) => {
			state.group = None;
			phone.offset = 0;
			match command {
				Command::Rival(other) => {
					state.rival = other;
					if other {
						if phone.advisors.tab == 4 {
							phone.advisors.tab = 0;
						}
						let r = screen(cx, id).chooser_box;
						MilitaryAdvisor::left_click(
							cx,
							id,
							(r.left + r.right) / 2,
							(r.top + r.bottom) / 2,
						);
					}
				}
				Command::Tab(tab) => phone.advisors.tab = tab,
				_ => unreachable!(),
			}
			let phone = cx.ui.phone.as_ref().unwrap();
			let tab = phone.advisors.tab;
			let s = screen(cx, id);
			let other = phone.advisors.military.rival && s.shown_player > 0;
			if tab < 2 {
				let r = s.tabs[2 * other as usize + tab as usize];
				MilitaryAdvisor::left_click(cx, id, (r.left + r.right) / 2, (r.top + r.bottom) / 2);
			}
		}
	}
}

fn can_locate(cx: &UiCx<'_>, owner: i32) -> bool {
	owner == cx.ui.screen_player()
		|| has_military_map(cx, owner)
		|| !is_multiplayer(cx.gs) && cx.gs.game.debug_bits & 8 != 0
}

fn garrison(cx: &UiCx<'_>, id: i32) -> Vec<UnitRef> {
	let mut result = Vec::new();
	let Some(key) = cx.gs.city_list.object(id) else {
		return result;
	};
	let city = &cx.gs.cities[key];
	let tile = civ3_game::state::map::tile_at(cx.gs, city.x.into(), city.y.into());
	let mut next = 0;
	let mut stack = civ3_game::state::units::Stack { next: &mut next };
	let mut unit = stack.first(cx.gs, tile);
	while unit != -1 {
		if let Some(u) = cx.gs.unit_list.object(unit) {
			result.push(u);
		}
		unit = stack.after(cx.gs);
	}
	result
}

fn army_summary(
	page: &mut Layout,
	assets: &mut Assets,
	area: Rect,
	fields: [(String, String, u32); 3],
) {
	let widths = fields.each_ref().map(|(caption, value, _)| {
		assets
			.measure(caption, 12, true)
			.max(assets.measure(value, 12, true))
			+ 8
	});
	let spare = area.width() - widths.iter().sum::<i32>();
	let mut x = area.left;
	for (i, (mut caption, value, color)) in fields.into_iter().enumerate() {
		if spare < 0 {
			let line = Rect::sized(
				area.left + 6,
				area.top + i as i32 * 15,
				area.width() - 10,
				15,
			);
			let split = line.right - assets.measure(&value, 12, true);
			let label = Rect {
				right: split - 3,
				..line
			};
			if caption == "Army Support Cost" && assets.measure(&caption, 12, false) > label.width()
			{
				caption = "Support Cost".into();
			}
			page.label(label, caption, 13, false, color, Align::Left);
			page.label(
				Rect {
					left: split,
					..line
				},
				value,
				12,
				true,
				color,
				Align::Right,
			);
		} else {
			let w = widths[i] + spare / 3;
			page.center(Rect::sized(x + 3, area.top, w - 6, 21), caption, 14, color);
			page.center(
				Rect::sized(x + 3, area.top + 20, w - 6, 25),
				value,
				17,
				color,
			);
			x += w;
		}
	}
}

pub fn draw(cx: &UiCx<'_>, id: WindowId, phone: &mut Phone, page: &mut Layout, r: Rect) {
	let form = screen(cx, id);
	let me = cx.ui.screen_player();
	let p = &cx.gs.players[me as usize];
	let name = |k: usize| text(form.section_labels[k].view()).trim().to_owned();
	let state = &phone.advisors.military;
	let other = state.rival && form.shown_player > 0 && form.shown_player != me;
	let who = if other { form.shown_player } else { me };
	let tab = phone.advisors.tab;
	let available = form.shown_player > 0 && form.shown_player != me;
	let header = Rect::sized(r.left, r.top, r.width(), 46);
	// Keep both civilization names legible. With two long names the
	// army figures fit better as three rows beside the selector.
	let home = nation(cx, me);
	let away = if available {
		nation(cx, form.shown_player)
	} else {
		"Rivals".to_owned()
	};
	let usual = (header.width() / 5).min(((header.width() - 300) / 2).max(64));
	let tab_width = |text_width: i32| usual.max(text_width + 10).min(header.width() / 3);
	let home_w = tab_width(phone.assets.two_line_width(&home, 12, true));
	let away_text = phone.assets.two_line_width(&away, 12, true);
	let away_w = tab_width(away_text);
	page.tab(
		Rect::sized(header.left, r.top, home_w, 46),
		&home,
		!other,
		cmd(Command::Rival(false)),
	);
	let rival = Rect::sized(header.left + home_w, r.top, away_w, 46);
	if available && away_w >= away_text + 30 {
		page.tab(rival, "", other, cmd(Command::Rival(true)));
		page.center(
			Rect::sized(rival.left + 2, rival.top, away_w - 30, 46),
			away,
			15,
			INK,
		);
		page.picker_arrow(Rect::sized(rival.right - 27, rival.top, 24, 46), 22);
	} else {
		page.tab(
			rival,
			&away,
			other,
			if available {
				cmd(Command::Rival(true))
			} else {
				Action::None
			},
		);
	}
	let stats = Rect::sized(rival.right, r.top, header.right - rival.right, 46);
	if other {
		let leader = &cx.gs.players[who as usize];
		let relation = name(if p.at_war[who as usize] != 0 { 4 } else { 5 });
		let government = text(scenario::government(cx.gs, leader.government).name.view());
		page.center(stats, format!("{government}    ·    {relation}"), 17, UMBER);
	} else {
		let total = p.unit_count - Leader::maintenance_free_units(cx.gs, me);
		let allowed = Leader::units_supported_for_free(cx.gs, me, p.government);
		let cost = Leader::unit_support_cost(cx.gs, me, p.government);
		let cost = format!("{cost} {}", name(15));
		army_summary(
			page,
			&mut phone.assets,
			stats,
			[
				(name(22), total.to_string(), UMBER),
				(name(23), allowed.to_string(), 0xff21620f),
				(name(24), cost, 0xffa51b0d),
			],
		);
	}
	let body = Rect::sized(r.left + 3, r.top + 94, r.width() - 6, r.height() - 96);
	let offset = phone.offset;
	let row_group = state.group.map(|(g, _)| g);
	let rows = if other {
		&form.shown_rows
	} else {
		&form.our_rows
	};
	let families = rows
		.rows
		.iter()
		.take(rows.row_count as usize)
		.filter(|v| v.count > 0);
	if let Some(group) = row_group {
		let (title, members) = match group {
			Group::City(k) => {
				let Some(city) = cx.gs.city_list.object(k) else {
					return;
				};
				(text(cx.gs.cities[city].name.view()), garrison(cx, k))
			}
			Group::Family(kind) => {
				let title = text(scenario::unit_type(cx.gs, kind).name.view());
				let members = families
					.filter(|row| row.r#type == kind)
					.flat_map(|row| row.units.iter().take(row.count as usize))
					.filter_map(|&id| cx.gs.unit_list.object(id))
					.collect();
				(title, members)
			}
		};
		page.button(
			Rect::sized(r.left, r.top + 47, 101, 46),
			&super::label(cx, civ3_game::labels::BACK),
			cmd(Command::Group(None)),
		);
		let heading = Rect::sized(r.left + 105, r.top + 47, r.width() - 108, 46);
		let title = format!("{}  ({})", title, members.len());
		if let Group::City(k) = group
			&& !other
		{
			advisors::city_link(page, heading, k, title);
		} else {
			page.center(heading, title, 18, UMBER);
		}
		units(cx, page, &phone.assets, body, offset, &members, false);
		return;
	}
	let w = r.width() / 5;
	for (i, caption) in ["Cities", "Units", "Captured Units", "Lost Units", "Leaders"]
		.into_iter()
		.enumerate()
	{
		let i = i as i32;
		let a = if i == 4 && other {
			Action::None
		} else {
			cmd(Command::Tab(i))
		};
		page.tab(
			Rect::sized(r.left + i * w, r.top + 47, w, 46),
			caption,
			i == tab,
			a,
		);
	}
	if tab == 0 {
		let cities: Vec<_> = (0..=cx.gs.city_list.last)
			.filter_map(|k| cx.gs.city_list.object(k))
			.filter(|&key| cx.gs.cities[key].owner as i32 == who && can_locate(cx, who))
			.collect();
		if cities.is_empty() {
			let message = if can_locate(cx, who) {
				"No cities to show".to_owned()
			} else {
				name(12)
			};
			page.center(body, message, 16, UMBER);
			return;
		}
		let (list, y, h) = page.rows(body, offset, cities.len() as i32, 52);
		page.clip = list;
		for (i, &key) in cities.iter().enumerate() {
			let row = Rect::sized(list.left, list.top + i as i32 * h - y, list.width(), h);
			if row.intersect(list).empty() {
				continue;
			}
			let city = &cx.gs.cities[key];
			let group = Group::City(city.id);
			let action = cmd(Command::Group(Some(group)));
			let name_width = row.width() * 33 / 100;
			let pressed = page.hit(row, action);
			if pressed {
				page.fill(inset(row, 1, 1), 0x6aca8423);
			}
			if !other {
				advisors::city_link(
					page,
					Rect::sized(row.left, row.top + 2, name_width, h - 4),
					city.id,
					text(city.name.view()),
				);
			} else {
				page.center(
					Rect::sized(row.left, row.top, name_width, h),
					text(city.name.view()),
					16,
					INK,
				);
			}
			let count = garrison(cx, city.id);
			let production = city.order.r#type == City::UNIT;
			let production_width = 148;
			let room =
				row.width() - name_width - 51 - if production { production_width } else { 0 };
			for (i, &unit) in count.iter().take((room / 43).max(0) as usize).enumerate() {
				let u = &cx.gs.units[unit];
				let area = Rect::sized(row.left + name_width + i as i32 * 43, row.top, 43, h);
				page.picture(
					centered(area, 40, 40),
					phone.assets.unit_icon(cx, u.r#type, u.owner, u.leader_kind),
				);
			}
			page.count_arrow(
				Rect::sized(row.left + name_width + room, row.top, 49, h),
				count.len() as i32,
			);
			if production {
				let col = Rect::sized(row.right - production_width, row.top, production_width, h);
				page.fill(inset(col, 1, 3), 0x4ab48741);
				page.center(
					Rect::sized(col.left, col.top, col.width() - 46, h),
					name(0),
					14,
					UMBER,
				);
				page.picture(
					centered(Rect::sized(col.right - 46, col.top, 46, h), 40, 40),
					phone.assets.unit_icon(cx, city.order.id, who, 0),
				);
				if !other {
					page.hit(col, advisors::cmd(Advisor::Production(city.id)));
				}
			}
			page.divider(Rect::sized(row.left, row.bottom - 2, row.width(), 2));
		}
	} else if tab == 1 {
		let families: Vec<_> = families.collect();
		if families.is_empty() || rows.player != Some(who) {
			let message = if other && !can_locate(cx, who) {
				name(11)
			} else {
				"No units to show".to_owned()
			};
			page.center(body, message, 16, UMBER);
			return;
		}
		let cols = if body.width() > 520 { 2 } else { 1 };
		let (list, y, h) = page.rows(body, offset, (families.len() as i32 + cols - 1) / cols, 48);
		let width = list.width() / cols;
		page.clip = list;
		for (i, family) in families.into_iter().enumerate() {
			let k = family.r#type;
			let i = i as i32;
			let row = Rect::sized(
				list.left + i % cols * width,
				list.top + i / cols * h - y,
				width,
				h,
			);
			if row.intersect(list).empty() {
				continue;
			}
			if page.hit(row, cmd(Command::Group(Some(Group::Family(k))))) {
				page.fill(inset(row, 1, 1), 0x6aca8423);
			}
			page.picture(
				centered(Rect::sized(row.left, row.top, 52, h), 40, 40),
				phone.assets.unit_icon(cx, k, who, 0),
			);
			page.label(
				Rect::sized(row.left + 54, row.top, width - 111, h),
				text(scenario::unit_type(cx.gs, k).name.view()),
				16,
				true,
				INK,
				Align::Left,
			);
			page.count_arrow(Rect::sized(row.right - 56, row.top, 55, h), family.count);
			page.divider(Rect::sized(row.left + 4, row.bottom - 2, width - 8, 2));
		}
	} else {
		let mut members = Vec::new();
		for id in 0..=cx.gs.unit_list.last {
			let Some(unit) = cx.gs.unit_list.object(id) else {
				continue;
			};
			let u = &cx.gs.units[unit];
			if match tab {
				2 => MilitaryAdvisor::unit_captured(cx, who, unit),
				3 => {
					u.race == cx.gs.players[who as usize].race
						&& MilitaryAdvisor::unit_captured(cx, u.owner, unit)
				}
				_ => u.owner == me && Unit::is_leader(cx.gs, unit),
			} {
				members.push(unit);
			}
		}
		units(
			cx,
			page,
			&phone.assets,
			body,
			offset,
			&members,
			tab == 2 || tab == 3,
		);
	}
	page.clip = page.device.bounds();
}

fn units(
	cx: &UiCx<'_>,
	page: &mut Layout,
	assets: &Assets,
	area: Rect,
	offset: i32,
	members: &[UnitRef],
	captured: bool,
) {
	if members.is_empty() {
		page.center(area, "No units to show", 16, UMBER);
		return;
	}
	let (list, y, h) = page.rows(area, offset, members.len() as i32, 55);
	page.clip = list;
	for (i, &unit) in members.iter().enumerate() {
		let row = Rect::sized(list.left, list.top + i as i32 * h - y, list.width(), h);
		if row.intersect(list).empty() {
			continue;
		}
		let u = &cx.gs.units[unit];
		let kind = scenario::unit_type(cx.gs, u.r#type);
		let name = if u.name.view().is_empty() {
			text(kind.name.view())
		} else {
			text(u.name.view())
		};
		let can = can_locate(cx, u.owner);
		let mut label = String::new();
		if captured {
			label = text(scenario::civilization(cx.gs, u.race).name.view());
			if u.owner != cx.ui.screen_player() {
				label.push_str(&format!("   ·   {}", nation(cx, u.owner)));
			}
		} else if can {
			label = if let Some(city) = civ3_game::map::map::city_at(cx.gs, u.x, u.y) {
				text(cx.gs.cities[city].name.view())
			} else {
				format!("({}, {})", u.x, u.y)
			};
		}
		let locate = if can {
			cmd(Command::Locate(unit))
		} else {
			Action::None
		};
		if page.hit(row, locate) {
			page.fill(inset(row, 1, 1), 0x6aca8423);
		}
		page.picture(
			centered(Rect::sized(row.left, row.top, 55, h), 40, 40),
			assets.unit_icon(cx, u.r#type, u.owner, u.leader_kind),
		);
		let own = u.owner == cx.ui.screen_player();
		let space = row.width() - 60 - if own { 96 } else { 0 };
		let width = if can { space - 92 } else { space };
		let compact = width < 200;
		let title = if compact { space } else { width };
		page.label(
			Rect::sized(row.left + 57, row.top + h / 2 - 26, title, 27),
			name,
			17,
			true,
			INK,
			Align::Left,
		);
		page.label(
			Rect::sized(row.left + 57, row.top + h / 2 + 1, width, 24),
			label,
			14,
			false,
			UMBER,
			Align::Left,
		);
		if can {
			page.center(
				Rect::sized(
					row.left + 57 + width,
					if compact { row.top + h / 2 } else { row.top },
					92,
					if compact { h / 2 } else { h },
				),
				text(&GameInterface::calculate_combat_info(cx, unit)),
				14,
				INK,
			);
		}
		if own {
			page.button(
				Rect::sized(row.right - 97, row.top + 2, 97, h - 4),
				"Orders",
				cmd(Command::Menu(unit)),
			);
		}
		page.divider(Rect::sized(row.left, row.bottom - 2, row.width(), 2));
	}
	page.clip = page.device.bounds();
}
