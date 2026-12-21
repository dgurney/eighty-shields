//! The list box owns the file order and the selection loads the scenario.
//! Keep its preview live while the file list is scrolled independently.
use super::dialog::{self, Choice};
use super::paint::{Align, INK, Paint, UMBER};
use super::pieces::{centered, inset};
use super::{Action, Layout, Lens, Phone, setup};
use crate::labels::text;
use crate::list_box::ListBoxBase;
use crate::scenario_list::ScenarioScreen;
use crate::state::UiCx;
use civ3_engine::regions::WindowId;
use civ3_game::game::Game;
use civ3_window::{Rect, phone::View};

#[derive(Default)]
pub(crate) struct Scenarios {
	pub rules: Vec<String>,
	list: Option<i32>,
	initial: bool,
}
impl Scenarios {
	pub fn reset(&mut self) {
		self.list = None;
		self.initial = true;
	}
}

pub fn details(cx: &mut UiCx<'_>, show: bool) {
	let p = cx.ui.phone.as_mut().unwrap();
	if show {
		p.scenarios.list = Some(p.offset);
		p.offset = 0;
	} else {
		p.offset = p.scenarios.list.take().unwrap_or(0);
	}
}

pub fn draw(cx: &UiCx<'_>, id: WindowId, phone: &mut Phone, page: &mut Layout) {
	let f = cx.ui.windows.part::<ScenarioScreen>(id);
	let selected = cx.ui.windows.part::<ListBoxBase>(f.list.id).selected;
	let files = dialog::items(cx, f.list.id);
	let label = |k: usize| dialog::clean(&text(f.labels[k].view()));
	let file = files
		.get(selected as usize)
		.map(|p| p.0.as_str())
		.unwrap_or_default();
	let sc = &cx.gs.scenario;
	let mut title = text(sc.version.title.view());
	if title.is_empty() {
		title = file.to_string();
	}
	let about = dialog::clean(&text(sc.version.description.view()));
	let kind = label(if Game::is_mod(cx.gs, 2) { 6 } else { 7 });
	let mut stats = Vec::new();
	let players = if sc.leader_count > 0 && sc.first_human_player > -1 {
		sc.leader_count
	} else if sc.sections_loaded[1] != 0 {
		sc.map.civ_count
	} else {
		0
	};
	if players > 0 {
		stats.push(format!("{} {players}", label(4)));
	}
	if sc.sections_loaded[1] != 0 {
		stats.push(format!("{} {} × {}", label(5), sc.map.width, sc.map.height));
	}
	let stats = stats.join("   ·   ");
	let button = |key| Action::Dialog(Choice::Control(key));
	setup::ground(page, None);
	let safe = page.device.safe;
	let bar = Rect::sized(safe.left + 4, safe.top, safe.width() - 8, 48);
	page.center(inset(bar, 52, 0), label(10), 21, INK);
	page.confirm(
		Rect::sized(bar.right - 46, bar.top, 46, 48),
		false,
		button(f.close_button.id),
	);
	let body = Rect::sized(
		bar.left,
		bar.bottom,
		bar.width(),
		safe.bottom - bar.bottom - 5,
	);
	let left = Rect::sized(
		body.left,
		body.top,
		body.width() * 46 / 100 - 4,
		body.height(),
	);
	let right = Rect::sized(
		left.right + 6,
		body.top,
		body.right - left.right - 6,
		body.height(),
	);
	page.paper(left);
	page.paper(right);
	let a = inset(left, 5, 5);
	let count = files.len() as i32;
	if phone.scenarios.initial && selected >= 0 {
		phone.offset = super::pieces::reveal_row(a.height(), 45, count, selected);
		phone.scenarios.initial = false;
	}
	let (list, y, row_height) =
		page.rows(a, phone.scenarios.list.unwrap_or(phone.offset), count, 45);
	page.clip = list;
	for (i, (name, _)) in files.iter().enumerate() {
		let row = Rect::sized(
			list.left,
			list.top - y + row_height * i as i32,
			list.width(),
			row_height,
		);
		if row.intersect(list).empty() {
			continue;
		}
		let display = name
			.rsplit_once('.')
			.filter(|(_, ext)| matches!(ext.to_ascii_lowercase().as_str(), "biq" | "bix" | "bic"))
			.map_or(name.as_str(), |v| v.0);
		page.row(
			row,
			display,
			i as i32 == selected,
			Action::Dialog(Choice::List(f.list.id, i as i32)),
		);
	}
	page.clip = page.device.bounds();
	let r = inset(right, 7, 6);
	let head = Rect::sized(r.left, r.top, r.width(), 33);
	page.center(head, &title, 19, UMBER);
	let controls = Rect::sized(r.left, r.bottom - 49, r.width(), 49);
	let half = controls.width() / 2;
	let more = Action::ScenarioDetails(true);
	page.button(
		Rect::sized(controls.left, controls.top, half, 49),
		"Details",
		more,
	);
	page.button(
		Rect::sized(controls.left + half, controls.top, half, 49),
		&super::label(cx, 0x470),
		if file.is_empty() {
			Action::None
		} else {
			button(f.ok_button.id)
		},
	);
	let info = Rect::sized(r.left, head.bottom, r.width(), controls.top - head.bottom);
	let art = Rect::sized(
		info.left,
		info.top,
		info.width(),
		info.height() - if stats.is_empty() { 0 } else { 29 },
	);
	if f.previewed == 2 {
		let source = Rect::sized(623, 531, 230, 110);
		let view = Lens::default().view(source, inset(art, 3, 2));
		page.paint(view.target, Paint::Cutout);
		page.views.push(View {
			source,
			target: view.target,
		});
		page.bevel(view.target, 0xff79633d, 0xfffff7e1);
	} else {
		let prompt = if !about.is_empty() {
			&about
		} else {
			&label(if f.previewed == 1 { 3 } else { 2 })
		};
		let lines = phone.assets.wrap(prompt, art.width() - 10, 15, false);
		let count = lines.len().min((art.height() / 21) as usize);
		let content = centered(art, art.width() - 6, count as i32 * 21);
		for (i, line) in lines.iter().take(count).enumerate() {
			let line = if i + 1 == count && count < lines.len() {
				format!("{line}…")
			} else {
				line.clone()
			};
			page.label(
				Rect::sized(
					content.left,
					content.top + i as i32 * 21,
					content.width(),
					21,
				),
				line,
				15,
				false,
				INK,
				Align::Center,
			);
		}
	}
	if !stats.is_empty() {
		page.center(
			Rect::sized(info.left, art.bottom, info.width(), 29),
			&stats,
			15,
			UMBER,
		);
	}
	page.hit(info, more);
	if phone.scenarios.list.is_none() {
		return;
	}
	let modal = page.overlay(&title, 684, 690, Action::ScenarioDetails(false));
	let mut lines = Vec::new();
	let mut paragraph = |s: &str, bold: bool| {
		if s.is_empty() {
			return;
		}
		for line in phone.assets.wrap(s, modal.width() - 62, 16, bold) {
			lines.push((line, bold));
		}
	};
	paragraph(file, true);
	paragraph(&stats, false);
	paragraph(&about, false);
	paragraph(&kind, true);
	let setup = &sc.game_setup;
	if setup.default_victory_conditions != 0 {
		paragraph(&label(9), false);
	}
	if setup.use_default_rules != 0 {
		paragraph(&label(8), false);
	}
	for rule in &phone.scenarios.rules {
		paragraph(rule, false);
	}
	let (r, y) = page.list(modal, phone.offset, lines.len() as i32 * 24);
	page.clip = r;
	for (i, (line, bold)) in lines.into_iter().enumerate() {
		let row = Rect::sized(r.left + 7, r.top + i as i32 * 24 - y, r.width() - 14, 24);
		page.label(
			row,
			line,
			16,
			bold,
			if bold { UMBER } else { INK },
			Align::Left,
		);
	}
	page.clip = page.device.bounds();
}
