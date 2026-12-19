//! The culture meter, ranking and building history come from F5. Keeping
//! the advisor's row order also preserves its tie breaking when sorting.
use super::advisors::{self, Command as Advisor};
use super::paint::{Align, INK, UMBER};
use super::pieces::{centered, inset};
use super::{Action, Layout, Phone};
use crate::advisor_culture::CultureAdvisor;
use crate::advisors::advisor_culture::{building_entry, choose_column};
use crate::city_form::CityManagementWindow;
use crate::labels::text;
use crate::state::UiCx;
use civ3_engine::regions::WindowId;
use civ3_game::state::scenario;
use civ3_window::Rect;

#[derive(Default)]
pub(crate) struct Culture {
	pub points: [[i32; 2]; 8],
	pub progress: [f32; 8],
	pub buildings: Vec<i32>,
	pub(super) details: Option<(i32, i32)>,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub(super) enum Command {
	Back,
	Select(i32),
	Sort(i32),
	Help,
	View,
}

fn cmd(command: Command) -> Action {
	Action::Culture(command)
}

pub(super) fn handle(cx: &mut UiCx<'_>, command: Command) {
	let phone = cx.ui.phone.as_mut().unwrap();
	let Some(f) = phone.focus else {
		return;
	};
	let id = f.id;
	match command {
		Command::Back => phone.offset = phone.advisors.culture.details.take().map_or(0, |(_, k)| k),
		Command::Sort(col) => {
			phone.offset = 0;
			choose_column(cx, id, col);
			CultureAdvisor::scrolled(cx, id, 0, 0);
		}
		Command::Select(k) => {
			let Some(city) = cx.gs.city_list.object(k) else {
				return;
			};
			phone.advisors.culture.details = Some((k, phone.offset));
			phone.offset = 0;
			CultureAdvisor::select_city(cx, id, city);
			CultureAdvisor::scrolled(cx, id, 1, 0);
		}
		Command::Help => CultureAdvisor::on_right_click(cx, id, 510, 121),
		Command::View => CultureAdvisor::command(cx, id, 0),
	}
}

pub fn scroll(cx: &mut UiCx<'_>, id: WindowId) {
	let phone = cx.ui.phone.as_ref().unwrap();
	let f = cx.ui.windows.part::<CultureAdvisor>(id);
	if phone.advisors.culture.details.is_some() {
		return;
	}
	let top = phone.first_row().min((f.city_count - 8).max(0));
	if f.first_city != top {
		CultureAdvisor::scrolled(cx, id, 0, top);
	}
}

pub fn draw(cx: &UiCx<'_>, id: WindowId, phone: &Phone, page: &mut Layout, r: Rect) {
	let f = cx.ui.windows.part::<CultureAdvisor>(id);
	let label = |index: usize| text(f.labels[index].view());
	let a = &phone.advisors.culture;
	if let Some((number, _)) = a.details
		&& let Some(key) = cx.gs.city_list.object(number)
	{
		let c = &cx.gs.cities[key];
		let head = Rect::sized(r.left, r.top, r.width(), 47);
		page.button(
			Rect::sized(head.left, head.top, 90, 47),
			&super::label(cx, civ3_game::labels::BACK),
			cmd(Command::Back),
		);
		page.center(
			Rect::sized(head.left + 92, head.top, head.width() - 268, 47),
			text(c.name.view()),
			19,
			UMBER,
		);
		page.button(
			Rect::sized(head.right - 174, head.top, 88, 47),
			"Open City",
			advisors::cmd(Advisor::Open(c.id)),
		);
		let view = if cx.gs.scenario.game_setup.is_scenario == 0 {
			cmd(Command::View)
		} else {
			Action::None
		};
		page.button(
			Rect::sized(head.right - 86, head.top, 86, 47),
			&super::label(cx, civ3_game::labels::AERIAL_VIEW),
			view,
		);
		let total = c.culture[c.owner as usize];
		page.center(
			Rect::sized(r.left, head.bottom, r.width(), 38),
			format!(
				"{}   {total}     ·     +{} {}     ·     {}   {}",
				label(0),
				c.culture_income,
				super::label(cx, civ3_game::labels::PER_TURN),
				label(7),
				c.culture_level
			),
			16,
			INK,
		);
		let area = Rect::sized(r.left + 4, r.top + 87, r.width() - 8, r.height() - 89);
		if a.buildings.is_empty() {
			page.center(
				area,
				"No improvements or Wonders produce culture here.",
				17,
				UMBER,
			);
			return;
		}
		let (list, y, h) = page.rows(area, phone.offset, a.buildings.len() as i32, 50);
		let form = cx
			.ui
			.windows
			.part::<CityManagementWindow>(cx.ui.city_management.id);
		page.clip = list;
		for (i, &id) in a.buildings.iter().enumerate() {
			let row = Rect::sized(list.left, list.top + i as i32 * h - y, list.width(), h);
			if row.intersect(list).empty() {
				continue;
			}
			if page.hit(row, super::book::building(cx, id)) {
				page.fill(inset(row, 1, 1), 0x6ab98223);
			}
			if let Some(&sprite) = form
				.improvement_icons_small
				.as_ref()
				.and_then(|v| v.get(id as usize))
			{
				page.sprite(
					cx,
					centered(Rect::sized(row.left, row.top, 56, h), 46, 44),
					sprite,
				);
			}
			let info = building_entry(cx.gs, key, id);
			let date = format!(
				"{} {}",
				info.year.unsigned_abs(),
				if info.year < 0 { "BC" } else { "AD" }
			);
			let w = row.width() / 4;
			page.label(
				Rect::sized(row.left + 59, row.top, row.width() - 2 * w - 65, h),
				text(scenario::building(cx.gs, id).name.view()),
				17,
				true,
				INK,
				Align::Left,
			);
			page.center(
				Rect::sized(row.right - w * 2, row.top, w, h),
				date,
				15,
				UMBER,
			);
			page.center(
				Rect::sized(row.right - w, row.top, w, h),
				format!("{} culture", info.culture),
				16,
				0xff402270,
			);
			page.divider(Rect::sized(row.left, row.bottom - 2, row.width(), 2));
		}
		page.clip = page.device.bounds();
		return;
	}
	let me = cx.ui.screen_player();
	let total = cx.gs.players[me as usize].culture.total;
	let summary = Rect::sized(r.left, r.top, r.width() - 119, 45);
	page.center(
		summary,
		format!(
			"{} {total}    ·    {} {}",
			label(22),
			f.city_count,
			label(20)
		),
		17,
		UMBER,
	);
	page.hit(summary, cmd(Command::Help));
	page.sort(
		Rect::sized(summary.right, r.top, 119, 45),
		"Founded",
		f.column == 0,
		f.ascending[0] == 0,
		cmd(Command::Sort(0)),
	);
	let body = Rect::sized(r.left + 2, r.top + 93, r.width() - 4, r.height() - 95);
	let (list, y, h) = page.rows(body, phone.offset, f.city_count, 46);
	let compact = list.width() < 535;
	let columns = if compact {
		[0, 12, 27, 45, 57, 83, 100]
	} else {
		[0, 26, 40, 54, 65, 85, 100]
	};
	// The sort buttons sit above the scroll arrows. On a narrow list
	// let the last heading extend over that gap, keeping the figures
	// themselves inside the list.
	let columns = if list.width() < 381 {
		[0, 44, 98, 163, 207, 306, list.width().max(370)]
	} else {
		columns.map(|n| list.width() * n / 100)
	}
	.map(|x| list.left + x);
	let cell = |j: usize, top, h| Rect::sized(columns[j], top, columns[j + 1] - columns[j], h);
	let headings = [
		super::label(cx, 0x538),
		label(0),
		label(7),
		super::label(cx, civ3_game::labels::PER_TURN),
		label(3),
		label(5),
	];
	for (i, name) in headings.into_iter().enumerate() {
		let col = i as i32 + 1;
		page.sort(
			cell(i, r.top + 45, 46),
			&name,
			f.column == col,
			f.ascending[i + 1] == 0,
			cmd(Command::Sort(col)),
		);
	}
	page.clip = list;
	for row in 0..8 {
		let k = f.first_city + row;
		if k >= f.city_count {
			break;
		}
		let Some(key) = cx.gs.city_list.object(f.city_ids[k as usize]) else {
			continue;
		};
		let c = &cx.gs.cities[key];
		let top = list.top + k * h - y;
		let area = Rect::sized(list.left, top, list.width(), h);
		if area.intersect(list).empty() {
			continue;
		}
		let pressed = page.hit(area, cmd(Command::Select(c.id)));
		if pressed || f.selected_row == k {
			page.fill(
				inset(area, 1, 1),
				if pressed { 0x79ce852a } else { 0x4267a4be },
			);
		}
		// In the narrow table use the first line for the name. Keep
		// all five figures aligned with their column headings below it.
		let name = if compact {
			Rect::sized(area.left + 5, area.top, area.width() - 10, h / 2)
		} else {
			inset(cell(0, top, 32), 5, 0)
		};
		page.label(name, text(c.name.view()), 16, true, INK, Align::Left);
		let bar = Rect::sized(name.left, top + 32, cell(0, top, h).width() - 10, 9);
		page.fill(bar, 0xffe6d9ba);
		page.bevel(bar, 0xff8e7646, 0xfffffbdf);
		let width = ((bar.width() - 2) as f32 * a.progress[row as usize].clamp(0., 1.)) as i32;
		page.fill(
			Rect::sized(bar.left + 1, bar.top + 1, width, bar.height() - 2),
			0xffd5bf54,
		);
		let [buildings, wonders] = a.points[row as usize];
		for (j, n) in [
			c.culture[me as usize],
			c.culture_level,
			c.culture_income,
			buildings,
			wonders,
		]
		.into_iter()
		.enumerate()
		{
			let color = [INK, INK, 0xff37247c, 0xff676312, 0xffaf3a10][j];
			let value_top = if compact { name.bottom } else { top };
			page.center(
				cell(j + 1, value_top, area.bottom - value_top),
				n.to_string(),
				16,
				color,
			);
		}
		page.divider(Rect::sized(area.left, area.bottom - 2, area.width(), 2));
	}
	page.clip = page.device.bounds();
}
