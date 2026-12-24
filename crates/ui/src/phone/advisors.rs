//! The six advisors share the portraits on the left, the current advisor's
//! animated advice, and the original form's can-close and switch logic.
use civ3_engine::regions::WindowId;
use civ3_game::city::City;
use civ3_game::state::scenario;
use civ3_window::{Rect, input::key};

use super::paint::{Align, Art, Caption, Face, INK, UMBER};
use super::pieces::{centered, inset};
use super::{Action, Focus, Layout, Phone};
use crate::advisor_base::AdvisorChild;
use crate::advisor_domestic::DomesticAdvisor;
use crate::advisors::advisor_domestic::{choose_column, may_mobilize};
use crate::advisors_form::AdvisorWindow;
use crate::classes::ClassId;
use crate::dispatch;
use crate::labels::text;
use crate::main_screen::Console;
use crate::state::UiCx;

fn index(class: ClassId) -> Option<usize> {
	match class {
		ClassId::DomesticAdvisor => Some(0),
		ClassId::TradeAdvisor => Some(1),
		ClassId::MilitaryAdvisor => Some(2),
		ClassId::ForeignAdvisor => Some(3),
		ClassId::CultureAdvisor => Some(4),
		ClassId::TechChooser => Some(5),
		_ => None,
	}
}

fn advisor_title(cx: &UiCx<'_>, form: &AdvisorWindow, which: usize) -> String {
	let name = text(form.tab_names[which].view());
	let word = text(form.tab_names[6].view());
	if cx.es.language == 4 {
		format!("{word}: {name}")
	} else {
		format!("{name} {word}")
	}
}

fn domestic_label(form: &DomesticAdvisor, index: usize) -> String {
	text(form.labels[index].view())
		.trim_matches([' ', ':'])
		.to_owned()
}

#[derive(Default)]
pub(crate) struct Advisors {
	pub income: [i32; 5],
	pub expenses: [i32; 7],
	pub treasury: i32,
	pub net: i32,
	pub research: String,
	pub city_info: [[i32; 6]; 9],
	pub tech_names: std::collections::HashMap<i32, String>,
	pub(super) tree_era: Option<u32>,
	saved: Option<(WindowId, i32)>,
	pub(super) tab: i32,
	pub(super) military: super::military::Roster,
	pub foreign: super::foreign::Foreign,
	pub culture: super::culture::Culture,
	advice: bool,
}

impl Advisors {
	pub(super) fn remember(&mut self, f: Focus, offset: i32) {
		// The Cultural Advisor keeps its eight native rows when switching
		// advisors. Restore the phone's position within those rows too.
		if f.class == ClassId::CultureAdvisor && self.culture.details.is_none() {
			self.culture.list_offset = offset;
		}
		if index(f.class).is_some() {
			self.saved = Some((f.id, offset));
		}
	}

	pub(super) fn restore(&mut self, new: Focus) -> i32 {
		self.advice = false;
		if index(new.class).is_some() {
			if let Some((id, old_offset)) = self.saved.take()
				&& id == new.id
			{
				return old_offset;
			}
			self.tab = 0;
			self.military = Default::default();
			self.foreign.compare = false;
			self.culture.details = None;
			if new.class == ClassId::CultureAdvisor {
				return self.culture.list_offset;
			}
		}
		if new.class == ClassId::Console {
			self.saved = None;
			self.culture.list_offset = 0;
		}
		0
	}
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub(super) enum Command {
	Advisor(i32),
	Advice(bool),
	More,
	Tab(i32),
	Sort(i32),
	Rate(i32),
	Open(i32),
	Production(i32),
	Trade(i32),
	Resource(i32),
}

pub(super) fn cmd(command: Command) -> Action {
	Action::Advisors(command)
}
pub(super) fn tab(n: i32) -> Action {
	cmd(Command::Tab(n))
}

pub(super) fn city_link(page: &mut Layout, area: Rect, number: i32, name: String) {
	if page.hit(area, cmd(Command::Open(number))) {
		page.fill(inset(area, 1, 1), 0x77df9942);
	}
	page.center(area, name, 17, 0xff143d81);
}

pub(super) fn handle(cx: &mut UiCx<'_>, command: Command) {
	let form = cx.ui.advisors.id;
	let phone = cx.ui.phone.as_mut().unwrap();
	let Some(f) = phone.focus else {
		return;
	};
	let id = f.id;
	match command {
		Command::Advisor(which) => crate::advisors::advisors_form::choose(cx, form, which),
		Command::Advice(open) => phone.advisors.advice = open,
		Command::More => AdvisorChild::word_box_click(cx, id, 900, 175),
		Command::Tab(tab) => {
			phone.offset = 0;
			phone.advisors.tab = tab;
			if f.class == ClassId::DomesticAdvisor && tab >= 2 {
				DomesticAdvisor::scrolled(cx, id, 0);
			}
		}
		Command::Trade(other) => crate::advisor_trade::TradeAdvisor::contact(cx, id, other),
		Command::Resource(good) => crate::advisors::advisor_trade::open_resource(cx, good),
		Command::Rate(n) => DomesticAdvisor::command(cx, id, n),
		Command::Sort(column) => {
			phone.offset = 0;
			cx.ui.windows.part_mut::<DomesticAdvisor>(id).first_city = 0;
			choose_column(cx, id, column);
		}
		Command::Open(number) => {
			if let Some(city) = cx.gs.city_list.object(number) {
				dispatch::hide(cx, id);
				City::zoom_to(&mut cx.rules(), city, 0x70 + index(f.class).unwrap() as i32);
			}
		}
		Command::Production(number) => {
			if let Some(city) = cx.gs.city_list.object(number) {
				Console::production_menu(cx, cx.ui.console.id, city, 650, 330);
				dispatch::redraw(cx, id);
			}
		}
	}
}

// Only the native rows have fully calculated special income and build
// times. Keep the nine original rows behind the phone's visible slice.
pub fn scroll(cx: &mut UiCx<'_>) {
	let phone = cx.ui.phone.as_ref().unwrap();
	if phone.advisors.advice {
		return;
	}
	let Some(f) = phone.focus else {
		return;
	};
	if f.class == ClassId::CultureAdvisor {
		super::culture::scroll(cx, f.id);
		return;
	}
	if f.class != ClassId::DomesticAdvisor || phone.advisors.tab < 2 {
		return;
	}
	let d = cx.ui.windows.part::<DomesticAdvisor>(f.id);
	let top = phone.first_row().min((i32::from(d.city_count) - 9).max(0));
	if top != i32::from(d.first_city) {
		DomesticAdvisor::scrolled(cx, f.id, top);
	}
}

pub fn draw(cx: &UiCx<'_>, f: Focus, phone: &mut Phone, page: &mut Layout) {
	let which = index(f.class).unwrap();

	let form = cx.ui.windows.part::<AdvisorWindow>(cx.ui.advisors.id);
	let frame = chrome(cx, form, page, which);
	match f.class {
		ClassId::DomesticAdvisor => domestic(cx, f.id, page, phone, frame),
		ClassId::TradeAdvisor => super::trade::draw(cx, f.id, phone, page, frame),
		ClassId::MilitaryAdvisor => super::military::draw(cx, f.id, phone, page, frame),
		ClassId::CultureAdvisor => super::culture::draw(cx, f.id, phone, page, frame),
		ClassId::ForeignAdvisor => super::foreign::draw(cx, f.id, phone, page, frame),
		ClassId::TechChooser => super::science::draw(cx, f.id, phone, page, frame),
		_ => unreachable!(),
	}
	if phone.advisors.advice {
		let message = cx
			.ui
			.advisor_ai
			.message(which as i32)
			.map(|s| text(s.view()))
			.unwrap_or_default();
		advice(
			cx,
			page,
			phone,
			which,
			Caption::script(&message.replace('^', " ")),
			cmd(Command::Advice(false)),
			cmd(Command::More),
		);
	}
}

pub(super) fn portrait(
	cx: &UiCx<'_>,
	form: &AdvisorWindow,
	page: &mut Layout,
	which: usize,
	r: Rect,
) {
	let era = cx.gs.players[cx.ui.screen_player() as usize].era;
	let k = 16 * which + (era * 4 + form.mood) as usize;
	if let Some(s) = form.advisor_pictures.get(k) {
		page.sprite(cx, r, s.0);
	}
}

fn chrome(cx: &UiCx<'_>, form: &AdvisorWindow, page: &mut Layout, which: usize) -> Rect {
	let safe = page.device.safe;
	super::setup::ground(page, None);
	let col = Rect::sized(safe.left, safe.top, 54, safe.height());
	let h = (col.height() / 6).min(62);
	let top = (col.top + col.bottom - 6 * h) / 2;
	for i in 0..6 {
		let area = Rect::sized(col.left, top + i * h, col.width(), h);
		let pressed = page.hit(area, cmd(Command::Advisor(i)));
		let sprite = form.tab_sprites[i as usize][if i as usize == which {
			2
		} else {
			pressed as usize
		}]
		.0;
		let side = (h - 1).min(53);
		page.sprite(cx, centered(area, side, side), sprite);
	}
	let left = col.right + 2;
	let width = safe.right - left - 3;
	let upper = Rect::sized(left, safe.top, width, 49);
	let band = Rect::sized(left, safe.top + 3, width - 161, 42);
	page.image(
		band,
		Art("Art/interface/x_pref background.pcx", ""),
		209,
		14,
		610,
		47,
	);
	page.center(inset(band, 6, 0), advisor_title(cx, form, which), 20, INK);
	let r = Rect::sized(upper.right - 160, upper.top, 111, 49);
	if page.hit(r, cmd(Command::Advice(true))) {
		page.fill(r, 0x77c98b45);
	}
	portrait(cx, form, page, which, Rect::sized(r.left, r.top, 64, 47));
	page.center(Rect::sized(r.left + 62, r.top, 49, 47), "Advice", 14, UMBER);
	page.confirm(
		Rect::sized(upper.right - 47, upper.top, 48, 48),
		false,
		Action::Key(key::ESCAPE),
	);
	let body = Rect::sized(left, upper.bottom, width, safe.bottom - upper.bottom - 4);
	page.paper(body);
	inset(body, 6, 5)
}

pub(super) fn more_label(cx: &UiCx<'_>, page: &mut Layout, area: Rect) {
	page.label(
		area,
		super::label(cx, civ3_game::labels::MORE),
		14,
		Face::Italic,
		0xffb61008,
		Align::Right,
	);
}

pub(super) fn advice(
	cx: &UiCx<'_>,
	page: &mut Layout,
	phone: &mut Phone,
	which: usize,
	message: Caption,
	close: Action,
	more: Action,
) {
	let form = cx.ui.windows.part::<AdvisorWindow>(cx.ui.advisors.id);
	let w = page.device.safe.width().min(607) - 10;
	let mut size = 16;
	let mut lines = message.wrap(&mut phone.assets, w - 175, size);
	while size > 12 && lines.len() as i32 * (size + 3) + 96 > page.device.safe.height() {
		size -= 1;
		lines = message.wrap(&mut phone.assets, w - 175, size);
	}
	let h = (lines.len() as i32 * 24 + 90).max(166);
	let r = page.overlay(&advisor_title(cx, form, which), w, h, close);
	if page.hit(r, more) {
		page.fill(r, 0x66e8a034);
	}
	let pic = Rect::sized(r.left, r.top + 2, 138, 102);
	portrait(cx, form, page, which, pic);
	more_label(
		cx,
		page,
		Rect::sized(pic.right + 6, r.bottom - 20, r.width() - 150, 20),
	);
	let h = (r.height() - 30) / (lines.len() as i32).max(1);
	for (i, line) in lines.into_iter().enumerate() {
		let line_h = h.min(24);
		page.label(
			Rect::sized(
				pic.right + 6,
				r.top + 5 + line_h * i as i32,
				r.width() - 150,
				line_h,
			),
			line,
			size,
			false,
			INK,
			Align::Left,
		);
	}
}

fn domestic(cx: &UiCx<'_>, id: WindowId, page: &mut Layout, phone: &mut Phone, body: Rect) {
	let form = cx.ui.windows.part::<DomesticAdvisor>(id);
	let a = &phone.advisors;
	let count = i32::from(form.city_count);
	if count == 0 {
		page.center(body, super::label(cx, 0x7dc), 18, UMBER);
		return;
	}
	let cols = [
		"Budget",
		"Income and Expenses",
		&format!("{}  ({count})", domestic_label(form, 19)),
		"Commerce",
		"Details",
	];
	let w = body.width() / cols.len() as i32;
	for (i, label) in cols.into_iter().enumerate() {
		let i = i as i32;
		page.tab(
			Rect::sized(body.left + i * w, body.top, w, 45),
			label,
			a.tab == i,
			tab(i),
		);
	}
	let r = Rect::sized(
		body.left + 3,
		body.top + 48,
		body.width() - 6,
		body.height() - 49,
	);
	match a.tab {
		0 => budget(cx, form, page, a, &mut phone.assets, r),
		1 => income_and_expenses(form, page, a, r),
		_ => cities(cx, form, page, a, r, phone.offset),
	}
}

pub fn rate(cx: &mut UiCx<'_>, science: bool, bar: Rect, x: i32) {
	let id = cx.ui.domestic_advisor.id;
	let value = ((x - bar.left).clamp(0, bar.width()) * 10 + bar.width() / 2) / bar.width();
	let p = &cx.gs.players[cx.ui.screen_player() as usize];
	let delta = value
		- if science {
			p.science_rate
		} else {
			p.luxury_rate
		};
	if delta == 0 {
		return;
	}
	if science {
		DomesticAdvisor::set_science(cx, id, delta);
	} else {
		DomesticAdvisor::set_luxury(cx, id, delta);
	}
}

fn budget(
	cx: &UiCx<'_>,
	form: &DomesticAdvisor,
	page: &mut Layout,
	a: &Advisors,
	assets: &mut super::paint::Assets,
	r: Rect,
) {
	let p = &cx.gs.players[cx.ui.screen_player() as usize];
	let h = (r.height() / 5).clamp(32, 51);
	let footer = h.max(44);
	let revenue = if r.height() - h - footer >= 136 {
		h.max(44)
	} else {
		0
	};
	let count_h = (r.height() - h - revenue - footer - 2) / 2;
	let w = r.width() / 2;
	let upper = Rect::sized(r.left, r.top, r.width(), h);
	let treasury = format!(
		"{} {} {}",
		text(form.labels[27].view()),
		a.treasury,
		domestic_label(form, 28)
	);
	let income = format!(
		"({:+} {})",
		a.net,
		super::label(cx, civ3_game::labels::PER_TURN)
	);
	let balance = format!("{treasury} {income}");
	let color = if a.net < 0 { 0xff9d2109 } else { 0xff2a621a };
	if assets.measure(&balance, 14, true) <= w {
		page.center(Rect::sized(upper.left, upper.top, w, h), balance, 17, color);
	} else {
		page.center(
			Rect::sized(upper.left, upper.top, w, h / 2),
			treasury,
			15,
			color,
		);
		page.center(
			Rect::sized(upper.left, upper.top + h / 2, w, h / 2),
			income,
			14,
			color,
		);
	}
	page.center(
		Rect::sized(upper.left + w, upper.top, w, h),
		&a.research,
		16,
		0xff682f60,
	);
	page.divider(Rect::sized(r.left, upper.bottom, r.width(), 2));
	let bw = 141;
	let left = r.left + bw + 48;
	let right = r.right - 122;
	for (i, (caption, n, icon)) in [
		(domestic_label(form, 24), p.science_rate, 1),
		(domestic_label(form, 29), p.luxury_rate, 12),
	]
	.into_iter()
	.enumerate()
	{
		let i = i as i32;
		let y = upper.bottom + i * count_h + 2;
		let button = |k| cmd(Command::Rate(k));
		page.image(
			centered(Rect::sized(r.left, y, 33, count_h), 28, 28),
			Art("Art/city screen/CityIcons.pcx", ""),
			1 + 31 * icon,
			1,
			30,
			30,
		);
		page.label(
			Rect::sized(r.left + 34, y, bw - 35, count_h),
			caption,
			17,
			true,
			INK,
			Align::Left,
		);
		page.button(
			Rect::sized(r.left + bw, y, 46, count_h),
			"–",
			button(i * 2 + 1),
		);
		page.button(Rect::sized(right + 3, y, 46, count_h), "+", button(i * 2));
		page.center(
			Rect::sized(right + 50, y, 71, count_h),
			format!("{}%", n * 10),
			18,
			INK,
		);
		let track = Rect::sized(left, y, right - left, count_h);
		let mid = (track.top + track.bottom) / 2;
		let bar = Rect::sized(left + 9, mid - 4, track.width() - 18, 9);
		page.hit(track, Action::Rate(i == 0, bar));
		page.fill(bar, 0xffdeceb1);
		page.bevel(bar, 0xff66553c, 0xfffffbf1);
		for pos in 0..=10 {
			let x = bar.left + pos * bar.width() / 10;
			let gold = if i == 0 { 0xff775588 } else { 0xffa38c1e };
			page.fill(Rect::sized(x, mid - 5, 1, 11), gold);
			if pos == n {
				page.image(
					Rect::sized(x - 17, mid - 17, 34, 34),
					Art("Art/city screen/CityIcons.pcx", ""),
					1 + 31 * icon,
					1,
					30,
					30,
				);
			}
		}
	}
	let y = upper.bottom + 2 + 2 * count_h;
	let color = |k| if k == 0 { 0xff215c19 } else { 0xff992907 };
	for (i, (label, value)) in [(0, a.income[4]), (5, a.expenses[6])]
		.into_iter()
		.enumerate()
	{
		if revenue == 0 {
			continue;
		}
		let b = Rect::sized(r.left + i as i32 * w, y, w, revenue);
		page.hit(b, tab(1));
		page.fill(inset(b, 2, 2), if i == 0 { 0x70c6df71 } else { 0x70f59578 });
		page.center(
			b,
			format!("{}  {value}", text(form.labels[label].view())),
			16,
			color(i),
		);
	}
	let panel = |b: civ3_engine::regions::UiRect| {
		Action::Click((b.left + b.right) / 2, (b.top + b.bottom) / 2)
	};
	let t = r.bottom - footer;
	let gov = text(scenario::government(cx.gs, p.government).name.view());
	page.button(
		Rect::sized(r.left, t, w, footer),
		&format!("{}: {gov}", domestic_label(form, 49)),
		panel(form.government_box),
	);
	let mode = text(form.labels[if p.mobilized == 0 { 51 } else { 52 }].view());
	page.button(
		Rect::sized(r.left + w, t, w, footer),
		&format!("{}: {mode}", domestic_label(form, 50)),
		if may_mobilize(cx) {
			panel(form.mobilize_box)
		} else {
			Action::None
		},
	);
}

fn income_and_expenses(form: &DomesticAdvisor, page: &mut Layout, a: &Advisors, r: Rect) {
	let w = r.width() / 2;
	let h = r.height() / 7;
	for (k, (names, values, colour)) in [
		(&[1, 3, 2, 4, 0][..], &a.income[..], 0xff215c19),
		(&[24, 29, 6, 7, 8, 9, 5][..], &a.expenses[..], 0xff982609),
	]
	.into_iter()
	.enumerate()
	{
		let col = Rect::sized(r.left + k as i32 * w, r.top, w, r.height());
		page.fill(
			inset(col, 2, 2),
			if k == 0 { 0x42c8e678 } else { 0x55faab91 },
		);
		for (i, (name, n)) in names.iter().zip(values).enumerate() {
			let total = i + 1 == values.len();
			let y = col.top + (if total { 6 } else { i as i32 }) * h;
			if total {
				page.divider(Rect::sized(col.left + 3, y, col.width() - 6, 2));
			}
			page.label(
				Rect::sized(col.left + 9, y, w - 67, h),
				domestic_label(form, *name),
				16,
				total,
				INK,
				Align::Left,
			);
			page.label(
				Rect::sized(col.right - 57, y, 48, h),
				n.to_string(),
				16,
				true,
				colour,
				Align::Right,
			);
		}
	}
}

fn cities(
	cx: &UiCx<'_>,
	form: &DomesticAdvisor,
	page: &mut Layout,
	a: &Advisors,
	r: Rect,
	offset: i32,
) {
	let n = i32::from(form.city_count);
	let mut body = r;
	body.top += 46;
	// A narrow production column needs two lines for a Wonder's
	// name and one for the time left to complete it.
	let (list, y, h) = page.rows(body, offset, n, if body.width() < 680 { 52 } else { 46 });
	let w = list.width();
	let city = (w * 25 / 100).clamp(98, 172);
	let last = if a.tab == 4 {
		(w / 5).min(155).min(w - city - 4 * 44 - 16)
	} else {
		(w * 26 / 100).min(181)
	}
	.min(w - city - 4 * 44);
	let fields = match a.tab {
		2 => [
			(8, "Size", None),
			(1, "Food Surplus", Some(6)),
			(2, "Shields", Some(4)),
			(3, "Commerce", Some(2)),
		],
		3 => [
			(5, "Happy", Some(12)),
			(4, "Maintenance", Some(24)),
			(6, "Science", Some(1)),
			(7, "Treasury", Some(2)),
		],
		_ => [
			(14, "Content", None),
			(11, "Food Eaten", Some(7)),
			(12, "Shields Wasted", Some(5)),
			(13, "Corruption", Some(3)),
		],
	};
	let value = (w - city - last) / 4;
	let head = |page: &mut Layout, x, w, col, name: &str, icon: Option<i32>| {
		let r = Rect::sized(x, r.top, w, 45);
		let use_icon = icon.is_some()
			&& w < match name {
				"Maintenance" => 101,
				"Commerce" | "Corruption" => 83,
				_ => 75,
			};
		page.sort(
			r,
			if use_icon { "" } else { name },
			col == form.column,
			form.ascending[col as usize] == 0,
			cmd(Command::Sort(col)),
		);
		if let Some(k) = icon.filter(|_| use_icon) {
			super::city::icon(page, centered(r, 34, 34), k);
		}
	};
	head(page, r.left, city, 9, "City", None);
	// Content needs a word where its neighbours can use icons.
	// Keep every heading wide enough to sort with one finger.
	let extra = if a.tab == 4 {
		(67 - value).clamp(0, 3 * (value - 44))
	} else {
		0
	};
	let edge = |i: i32| r.left + city + i * value + if i == 0 { 0 } else { (4 - i) * extra / 3 };
	for (i, (column, name, icon)) in fields.into_iter().enumerate() {
		let i = i as i32;
		head(page, edge(i), edge(i + 1) - edge(i), column, name, icon);
	}
	if a.tab == 4 {
		head(page, list.right - last, last, 0, "Founded", None);
	} else {
		head(page, list.right - last, last, 10, "Production", None);
	}
	let clip = page.clip;
	page.clip = list;
	for i in 0..9 {
		let index = i32::from(form.first_city) + i;
		let slot = Rect::sized(list.left, list.top + index * h - y, list.width(), h);
		if index >= n || slot.intersect(list).empty() {
			continue;
		}
		let number = i32::from(form.city_ids[index as usize]);
		let Some(id) = cx.gs.city_list.object(number) else {
			continue;
		};
		let c = &cx.gs.cities[id];
		let y = slot.top;
		let [upkeep, happy, content, science, tax, turns] = a.city_info[i as usize];
		let yields = |k: u32| c.yields[k as usize];
		let values = match a.tab {
			2 => [
				c.population.size.to_string(),
				format!("{:+}", yields(City::FOOD_SURPLUS)),
				yields(City::SHIELDS_NET).to_string(),
				yields(City::COMMERCE_NET).to_string(),
			],
			3 => [happy, upkeep, science, tax].map(|n| n.to_string()),
			_ => [
				content,
				yields(City::FOOD_EATEN),
				yields(City::SHIELD_WASTE),
				yields(City::CORRUPTION),
			]
			.map(|n| n.to_string()),
		};
		let name = Rect::sized(list.left, y, if a.tab == 4 { w } else { w - last }, h);
		if page.hit(name, cmd(Command::Open(number))) {
			page.fill(name, 0x77df9942);
		}
		let compact = w < 480;
		let name_w = if compact { w - last } else { city };
		let value_top = if compact { y + h / 2 } else { y };
		page.label(
			Rect::sized(
				list.left + 4,
				y,
				name_w - 8,
				if compact { h / 2 } else { h },
			),
			text(c.name.view()),
			15,
			true,
			INK,
			Align::Left,
		);
		for (k, v) in values.into_iter().enumerate() {
			let k = k as i32;
			page.center(
				Rect::sized(
					edge(k),
					value_top,
					edge(k + 1) - edge(k),
					slot.bottom - value_top,
				),
				v,
				16,
				INK,
			);
		}
		page.divider(Rect::sized(list.left, slot.bottom - 2, w, 2));
		let produce = Rect::sized(list.right - last, y, last, h);
		if a.tab == 4 {
			let year = c.founded.year;
			let date = if !c.founded.text.view().is_empty() {
				text(c.founded.text.view())
			} else {
				format!(
					"{} {}",
					year.unsigned_abs().max(1),
					if year < 0 { "BC" } else { "AD" }
				)
			};
			page.center(produce, date, 15, UMBER);
			continue;
		}
		if page.hit(produce, cmd(Command::Production(number))) {
			page.fill(produce, 0x77df9942);
		}
		let label = match c.order.r#type {
			City::IMPROVEMENT => text(scenario::building(cx.gs, c.order.id).name.view()),
			City::UNIT => text(scenario::unit_type(cx.gs, c.order.id).name.view()),
			_ => String::new(),
		};
		let title_h = if h >= 52 { h - 20 } else { h / 2 };
		page.center(
			Rect::sized(produce.left, y, last - 2, title_h),
			label,
			15,
			0xff194a7f,
		);
		page.label(
			Rect::sized(produce.left, y + title_h, last - 2, h - title_h),
			if turns >= 9999 {
				"—".to_owned()
			} else {
				super::pieces::turns(turns)
			},
			14,
			false,
			UMBER,
			Align::Center,
		);
	}
	page.clip = clip;
}
