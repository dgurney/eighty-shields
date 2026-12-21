//! End-of-game screens. The animations and replay events still run in
//! their own windows, so the phone never advances the log or its RNG.
use super::paint::{Align, INK, Paint, Picture, UMBER};
use super::pieces::{centered, inset};
use super::{Action, Focus, Layout, Phone, dialog, reports, trade};
use crate::check_box::CheckBoxState;
use crate::classes::ClassId;
use crate::end_screens::{RankView, VictoryScreen};
use crate::hall_of_fame_screen::{CampaignRecordWindow, HallOfFame, HallRect};
use crate::labels::text;
use crate::replay_screen::ReplayScreen;
use crate::state::UiCx;
use civ3_engine::regions::WindowId;
use civ3_game::labels as l;
use civ3_window::{Rect, phone::View};
use std::sync::Arc;

#[derive(Default)]
pub(crate) struct Ending {
	pub date: String,
	pub location: (i32, i32),
	pub replay_request: Option<u32>,
	pub civs: Vec<String>,
	pub scores: Vec<(u16, [String; 5])>,
	pub titles: [String; RankView::BULB_COUNT as usize + 1],
	pub lit: Option<usize>,
	pub next_campaign: Option<i32>,
	filter: bool,
	chart: bool,
	picture: Option<Arc<Picture>>,
}

impl Ending {
	pub fn clear(&mut self) {
		self.filter = false;
		self.replay_request = None;
		self.chart = false;
		self.picture = None;
	}
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub(super) enum Command {
	Filter(bool),
	Chart(bool),
	Hall(i32, i32),
	Replay(u32),
	CloseReplay,
}
fn cmd(command: Command) -> Action {
	Action::End(command)
}

pub(super) fn handle(cx: &mut UiCx<'_>, command: Command) {
	let p = cx.ui.phone.as_mut().unwrap();
	let Some(f) = p.focus else {
		return;
	};
	match command {
		Command::Hall(x, y) => HallOfFame::left_down(cx, f.id, x, y),
		Command::Filter(value) => {
			p.offset = 0;
			p.end.filter = value;
		}
		Command::Chart(value) => {
			p.offset = 0;
			p.end.chart = value;
		}
		Command::Replay(button) => {
			p.offset = 0;
			if cx.ui.windows.part::<ReplayScreen>(f.id).popup_open != 0 {
				p.end.replay_request = Some(button);
			} else {
				seek(cx, f.id, button);
			}
		}
		Command::CloseReplay => ReplayScreen::command(cx, f.id, 0),
	}
}

pub(super) fn draw(cx: &UiCx<'_>, f: Focus, phone: &mut Phone, page: &mut Layout) -> bool {
	match f.class {
		ClassId::VictoryScreen => leaders(cx, f.id, phone, page),
		ClassId::ReplayScreen => replay(cx, f.id, phone, page),
		ClassId::RankView => ranking(cx, f.id, phone, page),
		ClassId::HallOfFame => hall(cx, f.id, phone, page),
		ClassId::CampaignRecordWindow => campaigns(cx, f.id, phone, page),
		ClassId::Credits => credits(cx, f.id, page),
		_ => return false,
	}
	true
}

fn leaders(cx: &UiCx<'_>, id: WindowId, phone: &mut Phone, page: &mut Layout) {
	use crate::screens::victory_screen::{in_game, leader_x, leader_y};
	use civ3_window::input::key;
	let f = cx.ui.windows.part::<VictoryScreen>(id);
	if phone.end.picture.is_none() {
		phone.end.picture = Picture::sprite(cx.es, f.picture.0).map(Arc::new);
	}
	let safe = page.device.safe;
	let bounds = page.device.bounds();
	let picture = &cx.es.sprites[f.picture.0];
	let w = (safe.height() * picture.width / picture.height).min(safe.width() - 205);
	let h = w * picture.height / picture.width;
	let room = (safe.width() - w).min(333);
	let area = centered(safe, w + room, safe.height());
	let art = Rect::sized(area.left, area.top + (area.height() - h) / 2, w, h);
	if let Some(pic) = &phone.end.picture {
		// Keep the portraits over the cutouts in the dartboard, the
		// spaceship and the other original victory illustrations.
		page.paint(
			centered(
				bounds,
				bounds.width(),
				bounds.width() * picture.height / picture.width,
			),
			Paint::Snapshot(pic.clone()),
		);
		page.fill(bounds, 0xc8180e05);
		page.paint(art, Paint::Snapshot(pic.clone()));
		page.bevel(art, 0xfffcdfa8, 0xff553519);
	}
	let speaker = f.speaker as usize;
	let speaking =
		!f.remark.is_empty() && f.leaders.get(speaker).is_some_and(|&leader| leader >= 0);
	let current = if speaking { speaker } else { 0 };
	let portrait = |page: &mut Layout, k: usize, r: Rect| {
		page.sprite(cx, r, f.leader_pictures[k].0);
		if f.kind == VictoryScreen::CULTURE && k > 0 && in_game(cx, f.leaders[k]) {
			page.sprite(cx, r, f.loved.0);
		}
	};
	for (k, &leader) in f.leaders.iter().enumerate() {
		if leader < 0 {
			continue;
		}
		let s = &cx.es.sprites[f.leader_pictures[k].0];
		let r = Rect::sized(
			art.left + leader_x(f.kind, k as u32) * w / picture.width,
			art.top + leader_y(f.kind, k as u32) * h / picture.height,
			s.width * w / picture.width,
			s.height * h / picture.height,
		);
		if k == current {
			page.fill(inset(r, -3, -3), 0xfffac655);
			page.bevel(inset(r, -4, -4), 0xfffcdfa8, 0xff4a2d0b);
		}
		portrait(page, k, r);
	}
	let close = Rect::sized(area.right - 49, area.top, 49, 49);
	page.confirm(close, false, Action::Key(key::ESCAPE));
	if f.leaders[current] < 0 {
		return;
	}
	let name = trade::nation(cx, f.leaders[current]);
	let right = Rect::sized(art.right + 5, area.top + 2, room - 7, area.height() - 4);
	let panel = Rect::sized(
		right.left,
		right.top + 48,
		right.width(),
		right.height() - 48,
	);
	let next = Action::Key(key::ENTER);
	let pressed = page.hit(panel, next);
	if f.leaders[0] >= 0 {
		let header = Rect::sized(right.left, right.top, close.left - right.left, 44);
		page.shadow(
			header,
			&trade::nation(cx, f.leaders[0]),
			18,
			super::paint::IVORY,
			Align::Center,
		);
	}
	page.scroll(panel);
	let inner = inset(panel, 23, 11);
	let base = Rect::sized(inner.left, inner.bottom - 46, inner.width(), 46);
	page.city_arrow(
		Rect::sized(base.right - 44, base.top, 44, 46),
		true,
		pressed,
	);
	page.center(
		Rect::sized(base.left, base.top, base.width() - 43, 46),
		"Next",
		15,
		UMBER,
	);
	let lines = if speaking {
		phone
			.assets
			.wrap(&text(f.remark.view()), inner.width() - 4, 15, false)
	} else {
		Vec::new()
	};
	let space = base.top - inner.top;
	let line_h = if lines.is_empty() {
		0
	} else {
		((space - 69) / lines.len() as i32).clamp(14, 20)
	};
	let text_h = line_h * lines.len() as i32;
	let a = Rect::sized(inner.left, inner.top, inner.width(), space - text_h - 28);
	let image = &cx.es.sprites[f.leader_pictures[current].0];
	let w = ((a.height() - 8) * image.width / image.height).min(a.width() - 6);
	if w > 24 {
		let r = centered(a, w, w * image.height / image.width);
		portrait(page, current, r);
		page.bevel(inset(r, -1, -1), 0xff573819, 0xfff9f2d5);
	}
	page.center(
		Rect::sized(inner.left, a.bottom, inner.width(), 28),
		name,
		17,
		UMBER,
	);
	for (i, line) in lines.iter().enumerate() {
		page.label(
			Rect::sized(
				inner.left,
				base.top - text_h + i as i32 * line_h,
				inner.width(),
				line_h,
			),
			line,
			line_h.min(15),
			false,
			INK,
			Align::Center,
		);
	}
}

pub(crate) fn seek(cx: &mut UiCx<'_>, id: WindowId, button: u32) {
	use civ3_game::replay::ReplaySystem;
	let f = cx.ui.windows.part_mut::<ReplayScreen>(id);
	let r = f.rects[button as usize];
	if matches!(button, ReplayScreen::FORWARD_RECT | ReplayScreen::PLAY_RECT) {
		// Loading adds an empty turn zero ahead of the saved log.
		// A step should still get to the first actual turn after any
		// number of saves. Never pass an event or a different date.
		let gs = &mut *cx.gs;
		while let Some(t) = f.turn
			&& gs.replay_turns[t].turn == 0
			&& gs.replay_turns[t].entry_count == 0
			&& let Some(at) = gs.replay.cursor
			&& let Some(next) = gs.replay_turn_nodes[at].next
			&& let Some(other) = gs.replay_turn_nodes[next].value
			&& gs.replay_turns[other].turn == 0
		{
			f.turn = ReplaySystem::advance_turn(gs);
		}
	}
	ReplayScreen::left_up(cx, id, (r.left + r.right) / 2, (r.top + r.bottom) / 2);
}

fn replay(cx: &UiCx<'_>, id: WindowId, phone: &Phone, page: &mut Layout) {
	let f = cx.ui.windows.part::<ReplayScreen>(id);
	let s = &phone.end;
	let area = reports::heading_with_close(page, "", cmd(Command::CloseReplay));
	let check_w = (area.width() / 3).clamp(170, 240);
	let title = Rect::sized(
		area.left + check_w,
		area.top - 49,
		area.width() - check_w - 54,
		49,
	);
	page.center(title, super::label(cx, l::REPLAY_TITLE), 21, INK);
	let w = area.width() * 54 / 100;
	let left = Rect::sized(area.left, area.top, w - 4, area.height());
	let right = Rect::sized(
		area.left + w + 3,
		area.top,
		area.width() - w - 3,
		area.height(),
	);
	page.paper(left);
	page.paper(right);
	let h = 48;
	let location = f.locate.id;
	page.check(
		cx,
		Rect::sized(left.left, area.top - 49, check_w, 48),
		&super::label(cx, l::REPLAY_SHOW_LOCATION),
		CheckBoxState::state_pos(cx, location, 0),
		Action::Dialog(dialog::Choice::Check(location, 0)),
	);
	page.center(
		Rect::sized(left.left + 6, left.top + 3, left.width() - 12, 32),
		&s.date,
		17,
		INK,
	);
	let buttons = Rect::sized(left.left + 5, left.bottom - 56, left.width() - 10, 52);
	let scene = Rect::sized(
		left.left + 5,
		left.top + 36,
		left.width() - 10,
		buttons.top - left.top - 53,
	);
	let map = Rect::sized(295, 142, 426, 202);
	let target = super::Lens::default().view(map, scene).target;
	page.fill(scene, 0xff0e2634);
	page.paint(target, Paint::Cutout);
	page.views.push(View {
		source: map,
		target,
	});
	if f.popup_open != 0 {
		let (x, y) = s.location;
		let x = target.left + x * target.width() / map.width();
		let y = target.top + y * target.height() / map.height();
		page.jewel(Rect::sized(x - 14, y - 14, 28, 28), true, true);
	}
	let progress = Rect::sized(scene.left, scene.bottom + 3, scene.width(), 10);
	page.paint(progress, Paint::Cutout);
	page.views.push(View {
		source: Rect::sized(299, 364, 419, 8),
		target: progress,
	});
	let step = buttons.width() / 5;
	for (i, (k, pic)) in [
		(ReplayScreen::REWIND_RECT, ReplayScreen::REWIND_PICTURES),
		(ReplayScreen::BACK_RECT, ReplayScreen::BACK_PICTURES),
		(ReplayScreen::STOP_RECT, ReplayScreen::STOP_PICTURES),
		(ReplayScreen::PLAY_RECT, ReplayScreen::PLAY_PICTURES),
		(ReplayScreen::FORWARD_RECT, ReplayScreen::FORWARD_PICTURES),
	]
	.into_iter()
	.enumerate()
	{
		let r = Rect::sized(buttons.left + i as i32 * step, buttons.top, step, 52);
		let pressed = page.hit(r, cmd(Command::Replay(k)));
		let index = if k == ReplayScreen::PLAY_RECT && f.playing != 0 {
			2
		} else {
			usize::from(pressed)
		};
		let sprite = f.buttons[pic as usize + index].0;
		if let Some(mut pic) = Picture::sprite(cx.es, sprite) {
			let w = (step - 4).min(62);
			let h = pic.replay_button_height(w);
			page.paint(centered(r, w, h), Paint::Snapshot(pic.into()));
		}
	}
	let a = inset(right, 4, 4);
	let half = a.width() / 2;
	page.tab(
		Rect::sized(a.left, a.top, half, h),
		"Events",
		!s.chart,
		cmd(Command::Chart(false)),
	);
	page.tab(
		Rect::sized(a.left + half, a.top, half, h),
		&super::label(cx, crate::victory_status_text::label::HISTOGRAPH),
		s.chart,
		cmd(Command::Chart(true)),
	);
	let body = Rect::sized(a.left, a.top + h, a.width(), a.height() - h);
	if s.chart {
		let field = Rect::sized(body.left, body.top, body.width(), 47);
		page.picker(cx, field, f.picker.picker);
		let r = Rect::sized(
			body.left + 2,
			field.bottom,
			body.width() - 4,
			body.height() - 49,
		);
		page.paint(r, Paint::Cutout);
		page.views.push(View {
			source: Rect::sized(166, 468, 320, 208),
			target: r,
		});
	} else {
		let events = dialog::items(cx, f.events.id);
		if events.is_empty() {
			page.center(body, "No events yet", 16, UMBER);
		}
		let (r, y, h) = page.rows(body, phone.offset, events.len() as i32, 42);
		page.clip = r;
		for (i, (event, _)) in events.into_iter().rev().enumerate() {
			let line = Rect::sized(r.left, r.top - y + i as i32 * h, r.width(), h);
			if line.top >= r.bottom {
				break;
			}
			if i == 0 {
				page.fill(line, 0x68dcb04c);
			}
			page.label(inset(line, 6, 0), event, 15, i == 0, INK, Align::Left);
			page.divider(line);
		}
		page.clip = page.device.bounds();
	}
}
fn ranking(cx: &UiCx<'_>, id: WindowId, phone: &Phone, page: &mut Layout) {
	let f = cx.ui.windows.part::<RankView>(id);
	let s = &phone.end;
	let area = reports::heading(page, &super::label(cx, l::RANK_VIEW_TITLE));
	let art = Rect::sized(419, 21, 456, 711);
	let right_w = (area.height() - 8) * art.width() / art.height() + 8;
	let left_w = (area.width() - right_w - 8).min(408);
	let both = centered(area, left_w + right_w + 8, area.height());
	let left = Rect::sized(both.left, both.top, left_w, both.height());
	let right = Rect::sized(both.right - right_w, both.top, right_w, both.height());
	page.paper(left);
	page.paper(right);
	let target = inset(right, 4, 4);
	page.paint(target, Paint::Cutout);
	page.views.push(View {
		source: art,
		target,
	});
	if f.phase < 2 {
		let advance = Action::Key(civ3_window::input::key::ENTER);
		page.hit(target, advance);
		page.button(
			Rect::sized(area.left, area.top - 49, 112, 48),
			"Skip",
			advance,
		);
	}
	let body = inset(left, 5, 5);
	// Reserve the final rows so each title appears above the previous one
	// without moving the titles already on screen.
	let count = RankView::result_bulb(cx) + 1;
	let h = ((body.height() - 6) / (count + 1)).clamp(18, 30);
	page.center(
		Rect::sized(body.left, body.top, body.width(), h + 6),
		super::label(cx, l::RANK_VIEW_HEADING),
		16,
		UMBER,
	);
	let rows = Rect::sized(
		body.left,
		body.top + h + 6,
		body.width(),
		body.height() - h - 6,
	);
	let (r, y, h) = page.rows(rows, phone.offset, count, h);
	page.clip = r;
	for (k, title) in s.titles.iter().enumerate().rev() {
		if title.is_empty() {
			continue;
		}
		let top = r.top - y + (count - 1 - k as i32) * h;
		let line = Rect::sized(r.left, top, r.width(), h);
		let lit = Some(k) == s.lit;
		if lit {
			page.sprite(cx, line, f.banners[1].0);
		}
		page.label(
			inset(line, 13, 0),
			title,
			15,
			lit,
			if lit { INK } else { UMBER },
			Align::Center,
		);
	}
	page.clip = page.device.bounds();
}

fn hall(cx: &UiCx<'_>, id: WindowId, phone: &Phone, page: &mut Layout) {
	let f = cx.ui.windows.part::<HallOfFame>(id);
	let label = |index: u32| text(f.labels[index as usize].view());
	let a = reports::heading(page, &label(HallOfFame::TITLE));
	let data = &phone.end;
	let pick = |r: HallRect| {
		cmd(Command::Hall(
			(r.left + r.right) / 2,
			(r.top + r.bottom) / 2,
		))
	};
	page.tab(
		Rect::sized(a.left, a.top - 49, a.width() / 4, 48),
		&super::label(cx, 0x720),
		data.filter,
		cmd(Command::Filter(!data.filter)),
	);
	page.paper(a);
	let area = inset(a, 5, 5);
	let col = |r: Rect, k: usize| r.left + r.width() * [0, 13, 35, 57, 75, 100][k] / 100;
	let (list, y, h) = page.rows(
		Rect::sized(area.left, area.top + 46, area.width(), area.height() - 46),
		phone.offset,
		data.scores.len() as i32,
		44,
	);
	for i in 0..HallOfFame::HEAD_COUNT as usize {
		let head = Rect::sized(col(list, i), area.top, col(list, i + 1) - col(list, i), 46);
		page.tab(
			head,
			&label(HallOfFame::FIRST_HEAD + i as u32),
			f.column == i as i32,
			pick(f.heads[i]),
		);
	}
	if data.scores.is_empty() {
		page.center(list, "No scores", 17, UMBER);
	}
	page.clip = list;
	for (i, (color, fields)) in data.scores.iter().enumerate() {
		let line = Rect::sized(list.left, list.top - y + i as i32 * h, list.width(), h);
		page.fill(
			inset(line, 1, 1),
			0x4c000000 | civ3_render2d::rgb555_to_rgb(*color),
		);
		for (j, caption) in fields.iter().enumerate() {
			let cell = Rect::sized(
				col(line, j) + 3,
				line.top,
				col(line, j + 1) - col(line, j) - 6,
				h,
			);
			page.label(cell, caption, 15, j < 2, INK, Align::Center);
		}
	}
	page.clip = page.device.bounds();
	if !data.filter {
		return;
	}
	let r = page.overlay(
		&label(HallOfFame::CIVILIZATIONS_HEAD),
		718,
		710,
		cmd(Command::Filter(false)),
	);
	let check = Rect::sized(r.left, r.top, 175, 46);
	let selected = f.shown_civilizations.iter().filter(|&&b| b != 0).count();
	page.check(
		cx,
		check,
		&label(HallOfFame::CHECK_BOX_LABEL),
		f.all_checked != 0,
		pick(f.check_box),
	);
	let summary = if selected == 0 || selected >= data.civs.len() {
		label(2)
	} else {
		format!("{selected} of {} civilizations", data.civs.len())
	};
	page.center(
		Rect::sized(check.right, check.top, r.right - check.right, 46),
		summary,
		15,
		UMBER,
	);
	let cols = if r.width() > 580 { 3 } else { 2 };
	let n = data.civs.len().min(f.civilizations.len()) as i32;
	let (body, y, h) = page.rows(
		Rect::sized(r.left, check.bottom, r.width(), r.height() - 46),
		phone.offset,
		(n + cols - 1) / cols,
		46,
	);
	page.clip = body;
	let w = body.width() / cols;
	for i in 0..n {
		let line = Rect::sized(body.left + i % cols * w, body.top + i / cols * h - y, w, h);
		let k = i as usize;
		page.row(
			line,
			&data.civs[k],
			f.shown_civilizations[k] != 0,
			pick(f.civilizations[k]),
		);
	}
	page.clip = page.device.bounds();
}
fn campaigns(cx: &UiCx<'_>, id: WindowId, phone: &Phone, page: &mut Layout) {
	let f = cx.ui.windows.part::<CampaignRecordWindow>(id);
	let label = |k: usize| text(cx.gs.campaign_labels[k].view());
	let frame = reports::heading(page, &label(0));
	let control = |id| Action::Dialog(dialog::Choice::Control(id));
	if dialog::open(cx, f.hall_of_fame_button.id) {
		page.button(
			Rect::sized(frame.left + 3, frame.top - 48, frame.width() / 4, 47),
			&label(1),
			control(f.hall_of_fame_button.id),
		);
	}
	page.paper(frame);
	let area = inset(frame, 6, 6);
	let record = &cx.gs.campaign_record;
	let height = if phone.end.next_campaign.is_some() {
		46
	} else {
		38
	};
	let (list, y, height) = page.rows(
		Rect::sized(area.left, area.top + 36, area.width(), area.height() - 36),
		phone.offset,
		record.count,
		height,
	);
	let cell = |i: usize, y, h| {
		let x = |col: usize| list.left + list.width() * [0, 38, 53, 79, 100][col] / 100;
		Rect::sized(x(i) + 5, y, x(i + 1) - x(i) - 10, h)
	};
	for (i, k) in [3, 6, 4, 5].into_iter().enumerate() {
		page.label(
			cell(i, area.top, 36),
			label(k),
			16,
			true,
			UMBER,
			Align::Left,
		);
	}
	page.divider(Rect::sized(list.left, list.top - 2, list.width(), 2));
	page.clip = list;
	for i in 0..record.count {
		let row = Rect::sized(list.left, list.top + i * height - y, list.width(), height);
		if row.intersect(list).empty() {
			continue;
		}
		let entry = record.entry(i);
		let score = civ3_game::save::hall_of_fame::score(entry.score, entry.difficulty);
		let next = phone.end.next_campaign == Some(i) && dialog::open(cx, f.next_button.id);
		if next {
			page.fill(row, 0x443d968f);
		}
		page.label(
			cell(0, row.top, height),
			text(&entry.name_text()),
			16,
			next,
			INK,
			Align::Left,
		);
		if score > 0 {
			for (k, s) in [
				score.to_string(),
				text(&entry.civilization_name_text()),
				text(&entry.difficulty_name_text()),
			]
			.into_iter()
			.enumerate()
			{
				page.label(cell(k + 1, row.top, height), s, 15, false, INK, Align::Left);
			}
		} else {
			let mut value = cell(1, row.top, height);
			value.right = cell(2, row.top, height).right;
			page.label(value, label(7), 15, false, UMBER, Align::Left);
			if next {
				page.button(
					cell(3, row.top, height),
					&label(8),
					control(f.next_button.id),
				);
			}
		}
		page.divider(row);
	}
	page.clip = page.device.bounds();
}

fn credits(cx: &UiCx<'_>, id: WindowId, page: &mut Layout) {
	let f = cx.ui.windows.part::<crate::credits::Credits>(id);
	let safe = page.device.safe;
	let game = civ3_window::phone::GAME.rect();
	// The text scrolls across the entire height. Keep the centre of
	// that roll large enough to read, and leave the picture fades intact.
	let width = if f.stage == 3 {
		(1024 * safe.width() / (f.max_line_width + 14).clamp(800, 1024)).min(page.device.width)
	} else {
		safe.width()
	};
	let h = if f.stage == 3 {
		(1024 * page.device.height / width).min(768)
	} else {
		768
	};
	let source = centered(game, 1024, h);
	let area = centered(safe, width, page.device.height);
	let view = super::Lens::default().view(source, area);
	let close = Action::Key(civ3_window::input::key::ESCAPE);
	page.views.push(view);
	page.confirm(Rect::sized(safe.right - 48, safe.top, 48, 48), false, close);
}
