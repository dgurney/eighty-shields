//! Use the same check boxes, pickers and volume ranges that the original
//! settings dialog saves and rolls back on Cancel.
use super::dialog::{self, Choice};
use super::paint::{Align, INK, UMBER};
use super::pieces::{centered, inset};
use super::{Action, Focus, Layout, Phone};
use crate::check_box::CheckBoxState;
use crate::classes::ClassId;
use crate::labels::text;
use crate::preferences_screen::PreferencesWindow;
use crate::screens::player_setup::label;
use crate::screens::remaster_settings::{BOX_LABELS, RemasterSettingsDialog};
use crate::scroll_bar::ScrollBar;
use crate::state::UiCx;
use civ3_engine::regions::WindowId;
use civ3_window::Rect;

pub fn draw(cx: &UiCx<'_>, f: Focus, phone: &mut Phone, page: &mut Layout) -> bool {
	match f.class {
		ClassId::PreferencesWindow => preferences(cx, f.id, phone, page),
		ClassId::RemasterSettingsDialog => remaster(cx, f.id, phone, page),
		_ => return false,
	}
	true
}

fn heading(page: &mut Layout, label: &str, ok: WindowId, cancel: WindowId) -> Rect {
	let d = page.device;
	let safe = d.safe;
	super::setup::ground(page, None);
	let banner = Rect::sized(safe.left + 2, safe.top + 1, safe.width() - 4, 48);
	page.image(
		banner,
		super::paint::Art("Art/interface/x_pref background.pcx", ""),
		209,
		14,
		610,
		47,
	);
	page.center(inset(banner, 53, 0), label, 20, INK);
	page.confirm(
		Rect::sized(banner.left, banner.top, 48, 48),
		false,
		Action::Dialog(Choice::Control(cancel)),
	);
	page.confirm(
		Rect::sized(banner.right - 48, banner.top, 48, 48),
		true,
		Action::Dialog(Choice::Control(ok)),
	);
	let rect = Rect::sized(
		banner.left,
		banner.bottom + 2,
		banner.width(),
		safe.bottom - banner.bottom - 5,
	);
	page.paper(rect);
	inset(rect, 7, 5)
}

impl Layout {
	pub fn check(&mut self, cx: &UiCx<'_>, area: Rect, label: &str, checked: bool, action: Action) {
		let pressed = self.hit(area, action);
		if pressed {
			self.fill(inset(area, 2, 2), 0x6edf9e38);
		}
		let sprite = cx.ui.check_box_sprites[if checked { 2 } else { pressed as usize }];
		self.sprite(
			cx,
			centered(Rect::sized(area.left, area.top, 43, area.height()), 26, 26),
			sprite,
		);
		self.label(
			Rect::sized(area.left + 43, area.top, area.width() - 48, area.height()),
			label,
			16,
			true,
			INK,
			Align::Left,
		);
	}
}

fn preferences(cx: &UiCx<'_>, id: WindowId, phone: &Phone, page: &mut Layout) {
	let p = cx.ui.windows.part::<PreferencesWindow>(id);
	let name = |n| {
		label(cx, n)
			.map(|s| dialog::clean(&text(&s)))
			.unwrap_or_default()
	};
	let mut body = heading(page, &name(0xb88), p.ok_button.id, p.cancel_button.id);
	let tab = phone.settings_tab;
	let width = body.width() / 4;
	for k in 0..3 {
		page.tab(
			Rect::sized(body.left + k * width, body.top, width, 46),
			&name(0xb8c + k as u32 * 4),
			k == tab,
			Action::Preferences(k),
		);
	}
	page.button(
		Rect::sized(body.left + 3 * width, body.top, width, 46),
		"Remaster",
		Action::Click(144, 738),
	);
	body.top += 49;
	let check = |page: &mut Layout, area, i: usize| {
		let id = p.boxes[i].id;
		page.check(
			cx,
			area,
			&name(0xb00 + 4 * i as u32),
			CheckBoxState::any_checked(cx, id),
			Action::Dialog(Choice::Check(id, 0)),
		);
	};
	if tab == 2 {
		let height = (body.height() / 3).min(86);
		let list = centered(body, body.width() - 8, height * 3);
		for (i, slider) in [p.main_slider.id, p.music_slider.id, p.effects_slider.id]
			.into_iter()
			.enumerate()
		{
			let row = Rect::sized(
				list.left,
				list.top + i as i32 * height,
				list.width(),
				height,
			);
			check(
				page,
				Rect::sized(row.left, row.top, row.width() / 3, height),
				i + 30,
			);
			let bar = cx.ui.windows.part::<ScrollBar>(slider);
			let pos = bar.position;
			let pct = (pos * 100 + bar.maximum / 2) / bar.maximum.max(1);
			let band = Rect::sized(
				row.left + row.width() / 3 + 9,
				row.top,
				row.width() * 2 / 3 - 83,
				height,
			);
			let track = inset(band, 12, 0);
			let pressed = page.hit(band, Action::Slider(slider, track));
			let r = centered(track, track.width(), 11);
			page.fill(r, 0xffd5c7a6);
			page.bevel(r, 0xff644a24, 0xfffffbef);
			let used = pos * r.width() / bar.maximum.max(1);
			page.fill(
				Rect::sized(r.left + 1, r.top + 2, (used - 1).max(0), 7),
				0xff498680,
			);
			page.jewel(
				Rect::sized(r.left + used - 14, band.top, 28, height),
				true,
				pressed,
			);
			page.center(
				Rect::sized(band.right, row.top, 64, height),
				format!("{pct}%"),
				16,
				UMBER,
			);
			if i != 2 {
				page.divider(Rect::sized(row.left, row.bottom - 2, row.width(), 2));
			}
		}
		return;
	}
	let (start, end) = if tab == 0 { (0, 16) } else { (16, 30) };
	let cols = if body.width() >= 613 { 2 } else { 1 };
	let rows = (end - start + cols - 1) / cols;
	let (r, y, h) = page.rows(body, phone.offset, rows + i32::from(tab == 0), 46);
	page.clip = r;
	let w = r.width() / cols;
	for i in start..end {
		let j = i - start;
		let a = Rect::sized(r.left + j % cols * w, r.top + j / cols * h - y, w, h);
		if !a.intersect(r).empty() {
			check(page, a, i as usize);
		}
	}
	if tab == 0 {
		let y = r.top + rows * h - y;
		page.divider(Rect::sized(r.left, y, r.width(), 2));
		page.center(
			Rect::sized(r.left, y + 2, r.width() / 2, h - 2),
			name(0xafc),
			16,
			INK,
		);
		page.picker(
			cx,
			Rect::sized(r.left + r.width() / 2, y + 2, r.width() / 2, h - 2),
			p.speed_picker.picker,
		);
	}
	page.clip = page.device.bounds();
}

pub fn slide(cx: &mut UiCx<'_>, id: WindowId, track: Rect, x: i32) {
	let Some(parent) = cx.ui.windows.window(id).parent else {
		return;
	};
	let bar = cx.ui.windows.part::<ScrollBar>(id);
	let which = bar.id as u32;
	let x = (x - track.left).clamp(0, track.width());
	let pos = bar.minimum + (x * (bar.maximum - bar.minimum) + track.width() / 2) / track.width();
	ScrollBar::set_position(cx, id, pos);
	PreferencesWindow::scrolled(cx, parent, which, pos);
}

fn remaster(cx: &UiCx<'_>, id: WindowId, phone: &Phone, page: &mut Layout) {
	let p = cx.ui.windows.part::<RemasterSettingsDialog>(id);
	let body = heading(
		page,
		"Remaster Settings",
		p.ok_button.id,
		p.cancel_button.id,
	);
	let mut choices = vec![
		("Starting Science", p.science_picker),
		("Starting Luxuries", p.luxury_picker),
	];
	if p.menu_music_shown {
		choices.push(("Menu Music", p.menu_music_picker));
	}
	// The handset has a fixed point scale and pans by direct manipulation.
	let boxes: Vec<_> = p
		.shown
		.iter()
		.enumerate()
		.filter(|(i, show)| **show && *i != 0)
		.map(|(i, _)| i)
		.collect();
	let cols = if body.width() >= 591 { 2 } else { 1 };
	let count = choices.len() as i32 + 1 + (boxes.len() as i32 + cols - 1) / cols;
	let (r, y, h) = page.rows(body, phone.offset, count, 46);
	page.clip = r;
	let mut top = r.top - y;
	for (i, (caption, picker)) in choices.into_iter().enumerate() {
		page.label(
			Rect::sized(r.left + 16, top, r.width() / 2 - 18, h),
			caption,
			16,
			true,
			INK,
			Align::Left,
		);
		page.picker(
			cx,
			Rect::sized(r.left + r.width() / 2, top, r.width() / 2 - 6, h),
			picker,
		);
		top += h;
		if i == 1 {
			page.center(
				Rect::sized(r.left + 7, top, r.width() - 14, h),
				"Taxes take the rest. The starting government limits each rate.",
				14,
				UMBER,
			);
			top += h;
		}
	}
	page.divider(Rect::sized(r.left, top, r.width(), 2));
	let (mut x, mut y) = (0, 0);
	crate::engine::form::Window::to_screen(cx, id, &mut x, &mut y);
	let w = r.width() / cols;
	for (j, i) in boxes.into_iter().enumerate() {
		let j = j as i32;
		let line = p.box_rows[i];
		let cell = Rect::sized(r.left + j % cols * w, top + 2 + j / cols * h, w, h - 2);
		page.check(
			cx,
			cell,
			&text(BOX_LABELS[i]),
			p.checked[i],
			Action::Click(x + 40, y + line.y + line.h / 2),
		);
	}
	page.clip = page.device.bounds();
}
