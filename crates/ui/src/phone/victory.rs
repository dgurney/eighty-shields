//! The victory screen aggregates alliances and hides unknown rivals as
//! it lays out the original table. Use those cells and sorted ranks, so
//! scenarios with unusual ways to win use the same comparisons.
use super::paint::{Align, Assets, INK, Paint, UMBER};
use super::pieces::inset;
use super::{Action, Layout, Phone, dialog::clean};
use crate::classes::ClassId;
use crate::labels::text;
use crate::state::UiCx;
use crate::victory_status::HistographView as History;
use crate::victory_status_text::label as l;
use civ3_engine::regions::WindowId;
use civ3_window::{Rect, phone::View};

#[derive(Default)]
struct Condition {
	line: i32,
	name: String,
	requirement: String,
	goal: String,
	own: String,
	value: String,
	rival: String,
	best: String,
}

impl Condition {
	fn section(&self) -> bool {
		self.requirement.is_empty()
			&& self.goal.is_empty()
			&& self.own.is_empty()
			&& self.rival.is_empty()
	}
	fn cells(&self) -> [(String, String); 3] {
		let goal = format!("{} {}", self.requirement, self.goal);
		let header = |s: &str| {
			let s = s.trim_end_matches(':');
			if let Some((city, nation)) = s.split_once('(')
				&& !city.is_empty()
			{
				format!("{} ({nation}", city.trim_end())
			} else {
				s.to_owned()
			}
		};
		[
			(header(&self.name), goal.trim().to_owned()),
			(header(&self.own), self.value.clone()),
			(header(&self.rival), self.best.clone()),
		]
	}
}

#[derive(Default)]
pub(crate) struct Victory {
	origin: Option<(i32, i32)>,
	nation: String,
	conditions: Vec<Condition>,
	dates: Vec<(i32, String)>,
	pub legend: Vec<(i32, u16, String)>,
	pub ranks: Vec<(i32, String, String)>,
	pub total: i32,
	summary: Vec<(String, String)>,
	pub help: String,
}

impl Victory {
	pub fn date(&mut self, y: i32, value: &[u8]) {
		let mut label = text(value);
		if (label.ends_with("BC") || label.ends_with("AD"))
			&& label[..label.len() - 2].ends_with(|c: char| c.is_ascii_digit())
		{
			label.insert(label.len() - 2, ' ');
		}
		self.dates.push((y, label));
	}

	pub fn begin(&mut self, left: i32, first: i32, nation: &[u8]) {
		self.origin = Some((left, first));
		self.nation = text(nation);
	}
	pub fn cell(&mut self, x: i32, y: i32, label: &[u8]) {
		let Some((left, first)) = self.origin else {
			return;
		};
		let col = x - left;
		if y < first || col == 0x96 {
			return;
		}
		if self.conditions.last().is_none_or(|r| r.line != y) {
			self.conditions.push(Condition {
				line: y,
				..Default::default()
			});
		}
		let row = self.conditions.last_mut().unwrap();
		let dest = match col {
			0xa7 | 0xb1 => &mut row.name,
			0x174 => &mut row.requirement,
			0x1a6 => &mut row.goal,
			0x1c4 => &mut row.own,
			0x29b => &mut row.value,
			0x2b9 => &mut row.rival,
			0x3a4 => &mut row.best,
			_ => return,
		};
		*dest = clean(&text(label));
	}
	pub fn value(&mut self, label: Option<&[u8]>, number: &[u8]) {
		self.summary.push((
			clean(&text(label.unwrap_or_default())),
			clean(&text(number)),
		));
	}
}

const RANK: i32 = 31;

pub fn scroll(cx: &mut UiCx<'_>) {
	let phone = cx.ui.phone.as_ref().unwrap();
	let Some(f) = phone.focus.filter(|f| f.class == ClassId::HistographView) else {
		return;
	};
	let s = cx.ui.windows.part::<History>(f.id);
	if s.page == History::STATUS || phone.chooser.is_some() {
		return;
	}
	let top = (phone.offset / RANK).min((phone.victory.total - History::RANKING_ROWS).max(0));
	if s.scroll != top {
		History::scroll_dragged(cx, f.id, top);
	}
}

pub fn handle(cx: &mut UiCx<'_>, ch: u8) {
	let Some(f) = cx.ui.phone.as_ref().and_then(|p| p.focus) else {
		return;
	};
	History::on_key(cx, f.id, ch.into(), 0);
}

pub fn draw(cx: &UiCx<'_>, id: WindowId, phone: &mut Phone, page: &mut Layout) {
	let f = cx.ui.windows.part::<History>(id);
	let status = f.page == History::STATUS;
	let area = super::reports::heading(page, "");
	let w = area.width() / 4;
	let head = Rect::sized(area.left, area.top - 49, w, 48);
	page.picker(cx, head, f.pickers[0].picker);
	if status {
		let title = super::label(cx, l::TITLE);
		let caption = title
			.split_once(" -- ")
			.map_or(title.as_str(), |(_, name)| name);
		page.center(
			Rect::sized(head.right + 4, head.top, area.width() - w - 56, 48),
			caption,
			21,
			INK,
		);
		conditions(
			cx,
			&phone.victory,
			&mut phone.assets,
			page,
			area,
			phone.offset,
		);
		return;
	}
	page.center(
		Rect::sized(head.right, head.top, area.width() - w - 149, 48),
		super::label(cx, l::HISTOGRAPH),
		21,
		INK,
	);
	if cx.gs.scenario.game_setup.base_time_unit == 0 {
		let unit = if f.axis == History::TURNS {
			0x758
		} else {
			0x75c
		};
		let axis = format!("{} {}", super::label(cx, 0x754), super::label(cx, unit));
		page.button(
			Rect::sized(area.right - 149, head.top, 99, 48),
			&axis,
			Action::Victory(b'm'),
		);
	}
	let right = area.width() * 43 / 100;
	let a = Rect::sized(area.left, area.top, area.width() - right - 6, area.height());
	let b = Rect::sized(area.right - right, area.top, right, area.height());
	page.paper(a);
	page.paper(b);
	let v = &phone.victory;
	// Scenarios can include the month or day in the first and last dates.
	let date_width = v
		.dates
		.iter()
		.map(|(_, label)| phone.assets.measure(label, 13, false))
		.fold(70, i32::max)
		.min(a.width() / 2);
	let graph = Rect::sized(
		a.left + date_width + 7,
		a.top + 8,
		a.width() - date_width - 14,
		a.height() - 16,
	);
	let source = Rect::sized(142, 95, 603, 571);
	page.paint(graph, Paint::Cutout);
	page.views.push(View {
		source,
		target: graph,
	});
	page.bevel(graph, 0xff977242, 0xfffaffef);
	let mut last = None;
	for (y, label) in &v.dates {
		let top =
			(graph.top + graph.height() * y / source.height() - 10).clamp(a.top + 4, a.bottom - 24);
		if *y != source.height() && (top + 22 > a.bottom - 24 || last.is_some_and(|k| top - k < 22))
		{
			continue;
		}
		last = Some(top);
		page.label(
			Rect::sized(a.left + 3, top, date_width, 20),
			label,
			13,
			false,
			INK,
			Align::Right,
		);
	}
	let header = Rect::sized(b.left + 4, b.top + 3, b.width() - 8, 46);
	let w = if f.page == History::SCORE {
		let label = if f.turn_scores == 0 {
			super::label(cx, 0x77c)
		} else {
			super::label(cx, l::CURRENT_TURN_SCORE)
		};
		page.tab(
			Rect::sized(header.right - 100, header.top, 100, 46),
			label.trim_end_matches(':'),
			f.turn_scores != 0,
			Action::Victory(b't'),
		);
		header.width() - 100
	} else {
		header.width()
	};
	page.center(
		Rect::sized(header.left, header.top, w, 46),
		super::label(cx, l::RANKING).trim_end_matches(':'),
		17,
		INK,
	);
	let area = Rect::sized(
		header.left,
		header.bottom,
		header.width(),
		b.bottom - header.bottom - 4,
	);
	let help = phone
		.assets
		.wrap(&clean(&v.help), area.width() - 62, 14, false);
	let summary = v
		.summary
		.iter()
		.map(|(name, score)| {
			let width = phone.assets.measure(score, 15, true).clamp(43, 75);
			let lines = phone.assets.wrap(
				name.trim_end_matches(':'),
				area.width() - width - 65,
				14,
				true,
			);
			let height = RANK.max(lines.len() as i32 * 18 + 4);
			(lines, score, width, height)
		})
		.collect::<Vec<_>>();
	let height =
		RANK * v.total + summary.iter().map(|t| t.3).sum::<i32>() + help.len() as i32 * 21 + 12;
	let overlap = summary
		.iter()
		.map(|row| row.3)
		.max()
		.unwrap_or(RANK)
		.max(RANK);
	let (r, y) = page.list_step(area, phone.offset, height, (area.height() - overlap).max(1));
	page.clip = r;
	let mut top = r.top - y + RANK * f.scroll;
	for (k, name, score) in &v.ranks {
		if top < r.top {
			top += RANK;
			continue;
		}
		if top + RANK > r.bottom {
			break;
		}
		if let Some((_, colour, _)) = v.legend.iter().find(|t| t.0 == *k) {
			let swatch = Rect::sized(r.left + 4, top + 6, 19, 19);
			page.fill(swatch, 0xff000000 | civ3_render2d::rgb555_to_rgb(*colour));
			page.bevel(swatch, 0xff8a601b, 0xfff9f1d8);
		}
		page.label(
			Rect::sized(r.left + 28, top, r.width() - 92, RANK),
			name,
			15,
			*k == cx.ui.screen_player(),
			INK,
			Align::Left,
		);
		page.label(
			Rect::sized(r.right - 66, top, 62, RANK),
			score,
			15,
			true,
			INK,
			Align::Right,
		);
		page.divider(Rect::sized(r.left, top + RANK - 2, r.width(), 2));
		top += RANK;
	}
	top = r.top - y + RANK * v.total;
	for (i, (lines, score, width, height)) in summary.into_iter().enumerate() {
		if top < r.top || top + height > r.bottom {
			top += height;
			continue;
		}
		if i == 0 {
			page.fill(Rect::sized(r.left, top, r.width(), height), 0x6adbaf57);
		}
		let mut y = top + (height - 18 * lines.len() as i32) / 2;
		for line in lines {
			page.label(
				Rect::sized(r.left + 5, y, r.width() - width - 15, 18),
				line,
				14,
				i == 0,
				UMBER,
				Align::Left,
			);
			y += 18;
		}
		page.label(
			Rect::sized(r.right - width - 6, top, width + 2, height),
			score,
			15,
			true,
			INK,
			Align::Right,
		);
		top += height;
	}
	for line in help {
		page.label(
			Rect::sized(r.left + 4, top + 6, r.width() - 8, 21),
			line,
			14,
			false,
			INK,
			Align::Left,
		);
		top += 21;
	}
	page.clip = page.device.bounds();
}

fn conditions(
	cx: &UiCx<'_>,
	v: &Victory,
	assets: &mut Assets,
	page: &mut Layout,
	area: Rect,
	offset: i32,
) {
	page.paper(area);
	let a = inset(area, 5, 5);
	let body = Rect::sized(a.left, a.top + 34, a.width(), a.height() - 34);
	// A comparison stays together, including a long city and civilization
	// pair. Give every column the same baselines when one wraps.
	let narrow = (body.width() - 46) / 3;
	let rows = v
		.conditions
		.iter()
		.map(|row| {
			let cells = row.cells();
			let mut label_h = 22;
			let mut value_h = 24;
			for (i, (label, value)) in cells.iter().enumerate() {
				if assets.measure(label, 14, i == 0) > narrow - 6 {
					label_h = 36;
				}
				if assets.measure(value, 14, true) > narrow - 6 {
					value_h = 36;
				}
			}
			let h = if row.section() {
				32
			} else {
				label_h + value_h + 4
			};
			(row, cells, label_h, h)
		})
		.collect::<Vec<_>>();
	let height = rows.iter().map(|r| r.3).sum();
	let overlap = rows.iter().map(|r| r.3).max().unwrap_or_default();
	let (r, y) = page.list_step(body, offset, height, (body.height() - overlap).max(1));
	let w = r.width() / 3;
	let x = r.left;
	for (i, title) in [
		super::label(cx, l::TO_WIN),
		v.nation.clone(),
		super::label(cx, l::RIVALS),
	]
	.into_iter()
	.enumerate()
	{
		page.center(Rect::sized(x + i as i32 * w, a.top, w, 33), title, 17, INK);
	}
	page.clip = r;
	let mut top = r.top - y;
	for (row, cells, label_h, h) in rows {
		let rect = Rect::sized(x, top, r.width(), h);
		top = rect.bottom;
		if rect.top < r.top {
			continue;
		}
		if rect.bottom > r.bottom {
			break;
		}
		if row.section() {
			page.fill(rect, 0x68d5ad5d);
			page.label(inset(rect, 7, 0), &row.name, 16, true, UMBER, Align::Left);
		} else {
			page.fill(Rect::sized(x + w, rect.top, w, h), 0x232e80ab);
			for (i, (label, value)) in cells.into_iter().enumerate() {
				let left = x + w * i as i32 + 3;
				page.label(
					Rect::sized(left, rect.top + 2, w - 6, label_h),
					label,
					15,
					i == 0,
					INK,
					Align::Center,
				);
				page.center(
					Rect::sized(left, rect.top + 2 + label_h, w - 6, h - label_h - 4),
					value,
					16,
					UMBER,
				);
			}
		}
		page.divider(rect);
	}
	page.clip = page.device.bounds();
}
