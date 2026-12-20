//! Empire reports. Read the rankings and construction records from their
//! own draw routines, including unfinished wonders and unknown rivals.
use crate::advisor_spaceship::SpaceShipView;
use crate::advisors::advisor_spaceship::{ALL_PARTS, INFO_SPOT, LAUNCH_SPOT};
use crate::civilopedia::PediaItem;
use civ3_engine::regions::WindowId;
use civ3_game::player::Leader;
use civ3_game::state::scenario;
use civ3_window::{Rect, input::key};

use super::paint::{Align, Art, INK, Paint, Picture, UMBER};
use super::pieces::{centered, inset};
use super::{Action, Focus, Layout, Phone, trade};
use crate::advisor_demographics::Demographics;
use crate::advisor_wonders::WonderWindow;
use crate::advisors::advisor_culture::building_entry;
use crate::classes::ClassId;
use crate::labels::text;
use crate::state::UiCx;

#[derive(Default)]
pub(crate) struct Reports {
	pub turns: [i32; 10],
	pub wonders: [(i32, i32, bool, u16); 6],
	pub statistics: [String; 13],
	pub monuments: [Vec<i32>; 5],
	city: Option<usize>,
	resume: Option<(WindowId, i32)>,
}

impl Reports {
	pub(super) fn change_focus(
		&mut self,
		old: Option<Focus>,
		new: Option<Focus>,
		offset: i32,
	) -> Option<i32> {
		let report = |f: &Focus| {
			matches!(
				f.class,
				ClassId::Demographics | ClassId::WonderWindow | ClassId::SpaceShipView
			)
		};
		if let Some(f) = old.filter(report) {
			self.resume = Some((f.id, offset));
		}
		if let Some(f) = new.filter(report) {
			if let Some((id, k)) = self.resume.take()
				&& id == f.id
			{
				return Some(k);
			}
			self.city = None;
		}
		if new.is_some_and(|f| matches!(f.class, ClassId::GameInterface | ClassId::Console)) {
			self.resume = None;
		}
		None
	}
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub(super) enum Command {
	City(Option<usize>),
	Space(i32),
}

pub fn handle(cx: &mut UiCx<'_>, cmd: Command) {
	let phone = cx.ui.phone.as_mut().unwrap();
	match cmd {
		Command::Space(part) => {
			if let Some(f) = phone.focus {
				SpaceShipView::select(cx, f.id, part);
			}
		}
		Command::City(city) => {
			phone.offset = 0;
			phone.reports.city = city;
		}
	}
}

pub fn heading(page: &mut Layout, label: &str) -> Rect {
	heading_with_close(page, label, Action::Key(key::ESCAPE))
}
pub fn heading_with_close(page: &mut Layout, label: &str, close: Action) -> Rect {
	super::setup::ground(page, None);
	let safe = page.device.safe;
	let bar = Rect::sized(safe.left + 3, safe.top, safe.width() - 6, 49);
	page.image(
		inset(bar, 0, 2),
		Art("Art/interface/x_pref background.pcx", ""),
		209,
		14,
		610,
		47,
	);
	page.center(inset(bar, 55, 0), label, 21, INK);
	page.confirm(Rect::sized(bar.right - 47, bar.top, 47, 48), false, close);
	Rect::sized(
		bar.left,
		bar.bottom,
		bar.width(),
		safe.bottom - bar.bottom - 5,
	)
}

pub fn draw(cx: &UiCx<'_>, f: Focus, phone: &mut Phone, page: &mut Layout) -> bool {
	match f.class {
		ClassId::SpaceShipView => spaceship(cx, f.id, phone, page),
		ClassId::WonderWindow => wonders(cx, f.id, phone, page),
		ClassId::Demographics => demographics(cx, f.id, phone, page),
		_ => return false,
	}
	true
}

fn picture(cx: &UiCx<'_>, id: WindowId, page: &mut Layout, source: Rect, target: Rect) {
	if !target.intersect(page.clip).empty()
		&& let Some(pic) = Picture::window(cx, id, Some(source), false)
	{
		page.paint(target, Paint::Snapshot(pic.into()));
	}
}

fn demographic_city(cx: &UiCx<'_>, id: WindowId, page: &mut Layout, r: Rect, i: usize) {
	picture(
		cx,
		id,
		page,
		Rect::sized(59, 94 + 122 * i as i32, 156, 94),
		r,
	);
}

fn demographics(cx: &UiCx<'_>, id: WindowId, phone: &mut Phone, page: &mut Layout) {
	let f = cx.ui.windows.part::<Demographics>(id);
	let label = |index: u32| text(f.labels[index as usize].view());
	let body = heading(
		page,
		&format!(
			"{}   ·   {}",
			label(Demographics::TOP_CITIES),
			label(Demographics::TITLE)
		),
	);
	let split = body.left + body.width() * 42 / 100;
	let left = Rect::sized(body.left, body.top, split - body.left - 3, body.height());
	let right = Rect::sized(split + 3, body.top, body.right - split - 3, body.height());
	page.paper(left);
	page.paper(right);
	let city_page = |i| Action::Report(Command::City(i));
	for (i, &number) in f.best_cities.iter().enumerate() {
		let Some(key) = cx.gs.city_list.object(number) else {
			continue;
		};
		let c = &cx.gs.cities[key];
		let pad = ((left.height() - 5 * 44) / 2).min(4);
		let y = |k| left.top + pad + (left.height() - 2 * pad) * k / 5;
		let row = Rect::sized(
			left.left + 5,
			y(i as i32),
			left.width() - 10,
			y(i as i32 + 1) - y(i as i32),
		);
		if page.hit(row, city_page(Some(i))) {
			page.fill(inset(row, 1, 1), 0x6cdc8c35);
		}
		let size = (row.height() - 4)
			.min(row.width() / 4)
			.min((row.width() - 142) * 3 / 5);
		let art = Rect::sized(row.left + 1, row.top + 1, size * 5 / 3, size);
		demographic_city(cx, id, page, art, i);
		let w = row.right - art.right - 6;
		page.label(
			Rect::sized(art.right + 3, row.top, w, row.height() / 2),
			format!("{} · {}", text(c.name.view()), c.population.size),
			16,
			true,
			INK,
			Align::Left,
		);
		let n = phone.reports.monuments[i].len();
		let line = Rect::sized(
			art.right + 3,
			row.top + row.height() / 2 - 2,
			w,
			row.height() / 2,
		);
		let count = if n == 1 { "wonder" } else { "wonders" };
		let nation = trade::nation(cx, c.owner as i32);
		let caption = format!("{nation} · {n} {count}");
		if phone.assets.measure(&caption, 13, false) > line.width() {
			page.label(
				Rect::sized(line.left, line.top, w - 40, line.height()),
				nation,
				14,
				false,
				UMBER,
				Align::Left,
			);
			page.label(
				Rect::sized(line.right - 40, line.top, 20, line.height()),
				n.to_string(),
				14,
				true,
				UMBER,
				Align::Right,
			);
			let icon = Rect::sized(line.right - 18, line.top + (line.height() - 16) / 2, 16, 16);
			page.image(
				icon,
				Art("Art/Civilopedia/Icons/wonderssmall.pcx", ""),
				0,
				0,
				32,
				32,
			);
		} else {
			page.label(line, caption, 14, false, UMBER, Align::Left);
		}
		if i < 4 {
			page.divider(Rect::sized(row.left, row.bottom - 2, row.width(), 2));
		}
	}
	let stats = inset(right, 5, 5);
	let rank = (stats.width() / 7).max(38);
	let width = (stats.width() - rank) / 2;
	page.fill(
		Rect::sized(stats.left, stats.top, width, stats.height()),
		0x60efca5a,
	);
	page.fill(
		Rect::sized(stats.left + width, stats.top, width, stats.height()),
		0x4adbaf61,
	);
	page.fill(
		Rect::sized(stats.right - rank, stats.top, rank, stats.height()),
		0x6fa5c656,
	);
	let y = |k| stats.top + k * stats.height() / 14;
	let h = y(1) - y(0);
	page.center(
		Rect::sized(stats.left, stats.top, width, h),
		"Measure",
		14,
		UMBER,
	);
	page.center(
		Rect::sized(stats.left + width, stats.top, width, h),
		"Value",
		14,
		UMBER,
	);
	page.center(
		Rect::sized(stats.right - rank, stats.top, rank, h),
		label(Demographics::RANK),
		14,
		UMBER,
	);
	for (i, &place) in f.ranks.iter().enumerate() {
		let top = y(i as i32 + 1);
		let ink = if place == 1 { 0xff116083 } else { INK };
		let title = text(f.labels[Demographics::STATISTICS as usize + i].view());
		page.label(
			Rect::sized(stats.left + 4, top, width - 7, h),
			title,
			14,
			false,
			ink,
			Align::Left,
		);
		if place == -1 {
			continue;
		}
		let value = match phone.reports.statistics[i].as_str() {
			"1 children" => "1 child".to_owned(),
			"1 tons" => "1 ton".to_owned(),
			"1 years" => "1 year".to_owned(),
			"1 megatons" => "1 megaton".to_owned(),
			value
				if value.ends_with("square miles")
					&& phone.assets.measure(value, 12, true) > width - 2 =>
			{
				value.replace("square miles", "sq. mi.")
			}
			value => value.to_owned(),
		};
		page.center(
			Rect::sized(stats.left + width + 1, top, width - 2, h),
			value,
			14,
			ink,
		);
		page.center(
			Rect::sized(stats.right - rank, top, rank, h),
			place.to_string(),
			14,
			ink,
		);
	}
	if let Some(i) = phone.reports.city
		&& let Some(key) = cx.gs.city_list.object(f.best_cities[i])
	{
		let city = &cx.gs.cities[key];
		let list = &phone.reports.monuments[i];
		let r = page.window(
			&text(city.name.view()),
			530,
			258.max(list.len() as i32 * 49 + 64),
			city_page(None),
		);
		let col = Rect::sized(r.left, r.top, 153, r.height());
		demographic_city(cx, id, page, Rect::sized(col.left, col.top + 1, 150, 90), i);
		page.center(
			Rect::sized(col.left, col.top + 96, 150, 30),
			trade::nation(cx, city.owner as i32),
			16,
			INK,
		);
		page.center(
			Rect::sized(col.left, col.top + 128, 150, 30),
			format!("Size  {}", city.population.size),
			16,
			UMBER,
		);
		let (r, y, h) = page.rows(
			Rect::sized(col.right + 6, r.top, r.right - col.right - 6, r.height()),
			phone.offset,
			list.len() as i32,
			48,
		);
		if list.is_empty() {
			page.center(r, "No wonders", 16, UMBER);
		}
		page.clip = r;
		for (j, &k) in list.iter().enumerate() {
			let row = Rect::sized(r.left, r.top + j as i32 * h - y, r.width(), h);
			if page.hit(row, super::book::building(cx, k)) {
				page.fill(inset(row, 0, 1), 0x63c68d34);
			}
			let art = Rect::sized(
				230 + (j % 8) as i32 * 33,
				100 + i as i32 * 122 + (j / 8) as i32 * 33,
				32,
				32,
			);
			picture(
				cx,
				id,
				page,
				art,
				Rect::sized(row.left + 1, row.top + 3, 41, 41),
			);
			page.label(
				Rect::sized(row.left + 47, row.top, row.width() - 51, h),
				text(scenario::building(cx.gs, k).name.view()),
				16,
				true,
				INK,
				Align::Left,
			);
			page.divider(Rect::sized(row.left, row.bottom - 2, row.width(), 2));
		}
		page.clip = page.device.bounds();
	}
}

pub fn scroll(cx: &mut UiCx<'_>) {
	let phone = cx.ui.phone.as_ref().unwrap();
	let Some(f) = phone.focus.filter(|f| f.class == ClassId::WonderWindow) else {
		return;
	};
	let s = cx.ui.windows.part::<WonderWindow>(f.id);
	let top = phone.first_row().min(((s.count + 1) / 2 - 3).max(0));
	if s.top != top {
		WonderWindow::scrolled(cx, f.id, top);
	}
}

fn wonders(cx: &UiCx<'_>, id: WindowId, phone: &Phone, page: &mut Layout) {
	let f = cx.ui.windows.part::<WonderWindow>(id);
	let r = heading(page, &text(f.labels[0].view()));
	if f.count == 0 {
		page.paper(r);
		page.center(r, "No wonders yet", 17, UMBER);
		return;
	}
	let (list, y, h) = page.rows(
		r,
		phone.offset,
		(f.count + 1) / 2,
		(r.height() / 2).min(176),
	);
	let width = list.width() / 2;
	page.clip = list;
	for (i, &k) in f.shown.iter().enumerate() {
		if k < 0 {
			continue;
		}
		let (owner, city, building_it, tint) = phone.reports.wonders[i];
		let Some(city) = cx.gs.city_list.object(city) else {
			continue;
		};
		let row = Rect::sized(
			list.left + (i % 2) as i32 * width,
			list.top + (f.top + (i / 2) as i32) * h - y,
			width,
			h,
		);
		if row.intersect(list).empty() {
			continue;
		}
		let frame = inset(row, 5, 6);
		page.paper(frame);
		let body = inset(frame, 4, 4);
		let strip = Rect::sized(body.left, body.top, body.width(), 32);
		page.fill(strip, 0x91000000 | civ3_render2d::rgb555_to_rgb(tint));
		if page.hit(row, super::book::building(cx, k)) {
			page.fill(body, 0x6beba84d);
		}
		page.center(
			inset(strip, 4, 0),
			text(scenario::building(cx.gs, k).name.view()),
			17,
			INK,
		);
		let size = (body.height() - 38).min(body.width() * 39 / 100);
		let photo = Rect::sized(body.left + 3, body.bottom - 4 - size, size, size);
		let start = 402 * (i % 2) as i32;
		let top = 202 * (i / 2) as i32;
		picture(
			cx,
			id,
			page,
			Rect::sized(131 + start, 148 + top, 128, 128),
			photo,
		);
		page.bevel(photo, 0xff3d2c11, 0xffa59354);
		let x = photo.right + 5;
		let details = Rect::sized(x, strip.bottom, body.right - x - 2, body.height() - 32);
		let crest = (details.width() / 4)
			.clamp(24, 43)
			.min(details.height() / 2);
		let head = Rect::sized(details.left, details.top + 1, details.width(), crest);
		let p = &cx.gs.players[owner as usize];
		if let Some(&sprite) = cx
			.ui
			.leader_pictures
			.get((3 * (p.era + 4 * p.race)) as usize)
		{
			page.sprite(
				cx,
				centered(Rect::sized(head.left, head.top, crest, crest), crest, crest),
				sprite,
			);
		}
		page.center(
			Rect::sized(head.left + crest, head.top, head.width() - crest, crest),
			trade::nation(cx, owner),
			16,
			UMBER,
		);
		let year = building_entry(cx.gs, city, k).year;
		let date = if building_it {
			super::label(cx, 0x158)
		} else {
			format!(
				"{} {}",
				year.unsigned_abs(),
				super::label(cx, if year < 0 { 0x4a8 } else { 0x4ac })
			)
		};
		let h = (details.height() - crest - 1) / 2;
		page.center(
			Rect::sized(x, head.bottom, details.width(), h),
			text(cx.gs.cities[city].name.view()),
			16,
			INK,
		);
		page.label(
			Rect::sized(x, head.bottom + h, details.width(), h),
			date,
			15,
			false,
			UMBER,
			Align::Center,
		);
	}
	page.clip = page.device.bounds();
}
fn spaceship(cx: &UiCx<'_>, id: WindowId, phone: &Phone, page: &mut Layout) {
	let f = cx.ui.windows.part::<SpaceShipView>(id);
	if f.loaded == 0 {
		return;
	}
	let command = |k| Action::Report(Command::Space(k));
	let done = f.built & ALL_PARTS == ALL_PARTS;
	let me = cx.ui.screen_player();
	let safe = page.device.safe;
	super::setup::ground(page, None);
	let left = Rect::sized(
		safe.left + 4,
		safe.top + 3,
		safe.width() * 46 / 100 - 5,
		safe.height() - 6,
	);
	let head = Rect::sized(left.left, left.top, left.width(), 44);
	page.center(
		head,
		format!(
			"Spaceship   ·   {} / 10",
			(f.built & ALL_PARTS).count_ones()
		),
		19,
		INK,
	);
	let buttons = Rect::sized(left.left, left.bottom - 49, left.width(), 49);
	let blueprint = Rect::sized(
		left.left,
		head.bottom,
		left.width(),
		buttons.top - head.bottom - 2,
	);
	page.paper(blueprint);
	let frame = inset(blueprint, 4, 4);
	page.fill(frame, 0xff12142b);
	let view = super::Lens::default().view(Rect::sized(34, 37, 918, 666), frame);
	page.paint(view.target, Paint::Cutout);
	page.views.push(view);
	let middle = buttons.left + buttons.width() * 55 / 100;
	page.button(
		Rect::sized(buttons.left, buttons.top, middle - buttons.left, 49),
		&super::label(cx, 0x72c),
		command(INFO_SPOT),
	);
	page.button(
		Rect::sized(middle, buttons.top, buttons.right - middle, 49),
		&super::label(cx, 0x6ec),
		if done {
			command(LAUNCH_SPOT)
		} else {
			Action::None
		},
	);
	let right = Rect::sized(
		left.right + 6,
		left.top,
		safe.right - left.right - 10,
		left.height(),
	);
	page.paper(right);
	let title = Rect::sized(right.left + 4, right.top + 2, right.width() - 8, 44);
	page.center(inset(title, 46, 0), super::label(cx, 0x6e0), 20, INK);
	if f.locked == 0 {
		page.confirm(
			Rect::sized(title.right - 46, title.top, 46, 44),
			false,
			Action::Key(key::ESCAPE),
		);
	}
	let area = Rect::sized(
		title.left,
		title.bottom,
		title.width(),
		right.bottom - title.bottom - 5,
	);
	let prefix = format!("{} ", super::label(cx, 0x710));
	let (list, y, h) = page.rows(area, phone.offset, 10, 53);
	page.clip = list;
	for (i, k) in [6, 7, 8, 9, 4, 5, 0, 1, 2, 3].into_iter().enumerate() {
		let row = Rect::sized(list.left, list.top - y + h * i as i32, list.width(), h);
		if row.intersect(list).empty() {
			continue;
		}
		let b = f.building[k];
		if !(0..cx.gs.scenario.building_count).contains(&b) {
			continue;
		}
		let part = scenario::building(cx.gs, b);
		let tech = part.required_tech;
		let complete = f.built >> k & 1 != 0;
		let needs = tech != -1 && !Leader::has_tech(cx.gs, me, tech);
		let action = if complete {
			super::book::building(cx, b)
		} else if needs {
			super::book::article(cx, PediaItem::TECH, tech)
		} else {
			command(k as i32)
		};
		let status = if complete {
			super::label(cx, 0x6f4)
		} else if needs {
			format!(
				"{} {}",
				super::label(cx, 0x6e8),
				text(scenario::tech(cx.gs, tech).name.view())
			)
		} else if let Some(city) = cx.gs.city_list.object(f.city[k]) {
			let name = text(cx.gs.cities[city].name.view());
			if f.slot[k] == 0 {
				format!(
					"{name}  ·  {}",
					super::pieces::turns(phone.reports.turns[k])
				)
			} else {
				format!("{name}  ·  {} {}", super::label(cx, 0x70c), f.slot[k] + 1)
			}
		} else {
			"Choose a city".to_owned()
		};
		if page.hit(row, action) {
			page.fill(row, 0x82e0a960);
		} else if complete {
			page.fill(row, 0x4337ab58);
		}
		page.divider(row);
		let name = text(part.name.view());
		page.label(
			Rect::sized(row.left + 8, row.top + 3, row.width() - 14, 23),
			name.strip_prefix(&prefix).unwrap_or(&name),
			16,
			true,
			INK,
			Align::Left,
		);
		page.label(
			Rect::sized(row.left + 8, row.top + 24, row.width() - 14, 22),
			status,
			15,
			false,
			if needs { 0xff2a4b7a } else { UMBER },
			Align::Left,
		);
		if !complete && !needs && f.city[k] >= 0 {
			let w = row.width() - 16;
			page.fill(Rect::sized(row.left + 8, row.bottom - 6, w, 4), 0xffcab683);
			page.fill(
				Rect::sized(
					row.left + 8,
					row.bottom - 6,
					(w as f32 * f.progress[k].get()) as i32,
					4,
				),
				0xff1d587e,
			);
		}
	}
	page.clip = page.device.bounds();
}
