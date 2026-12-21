//! Keep the city's worked land live. The figures come from the original
//! city's redraw, including its rounding, specialists and scenario rules.
mod population;

use std::sync::Arc;

use civ3_engine::regions::WindowId;
use civ3_game::city::{City, CityRef};
use civ3_game::labels as l;
use civ3_game::state::{GameState, scenario};
use civ3_window::{Rect, phone::View};

use super::book;
use crate::city::city_form_methods::{controls_inline, unit_icon};
use crate::city::city_form_units::{
	STR_GCON_CORRUPTION, STR_GCON_HURRY_PRODUCTION, STR_GCON_MOODS, STR_GCON_POLLUTION,
};
use crate::city_form::CityManagementWindow as Form;
use crate::civilopedia::PediaItem;
use crate::dispatch;
use crate::labels::text;
use crate::list_box::{ClickOnlyListBox, ListBox, ListBoxBase};
use crate::source_literals::{
	STR_GCON_COMMERCE, STR_GCON_CULTURE, STR_GCON_FOOD, STR_GCON_HAPPY_FACES, STR_GCON_RESEARCH,
	STR_GCON_SHIELDS,
};
use crate::state::UiCx;
use civ3_base::literals::source::STR_GCON_TREASURY;

use super::dialog::{items, open};
use super::paint::{Align, Art, INK, Paint, Picture, UMBER};
use super::pieces::{centered, inset};
use super::{Action, Focus, Layout, Phone};

const BUTTONS: Art = Art("Art/city screen/cityMgmtButtons.pcx", "");
const ICONS: Art = Art("Art/city screen/CityIcons.pcx", "");
const FADE: Art = Art(
	"Art/city screen/BottomFadeBar.pcx",
	"Art/city screen/BottomFadeBarAlpha.pcx",
);

#[derive(Clone, Copy, Debug, PartialEq, Eq, Default)]
pub(super) enum Section {
	#[default]
	City,
	Fields,
	Citizens,
	Improvements,
	Garrison,
	Resources,
	Ledger,
}

#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub(super) enum ProductionTab {
	#[default]
	Change,
	Add,
	Queue,
}

#[derive(Default, Clone, Copy)]
struct Picker {
	tab: ProductionTab,
	filter: Option<i32>,
}

#[derive(Default)]
pub(crate) struct CityScreen {
	pub painted: Option<CityRef>,
	pub owned: bool,
	pub founded: String,
	pub people: String,
	pub empire: String,
	pub granary: bool,
	pub population: population::Population,
	pub luxuries: Vec<(i32, i32)>,
	pub production: String,
	pub turns: String,
	pub population_note: Option<String>,
	pub growth: String,
	pub shields: i32,
	pub food: i32,
	pub culture: i32,
	pub income: [i32; 3],
	section: Section,
	detail_offset: i32,
	available: Vec<i32>,
	picker: Option<Picker>,
}

impl CityScreen {
	pub fn open(&mut self) {
		self.painted = None;
		self.section = Section::City;
		self.detail_offset = 0;
		self.picker = None;
	}

	// Selling an improvement can open a menu, a confirmation and
	// a Civilopedia entry while the city underneath stays open.
	pub(super) fn remember(&mut self, f: Focus, offset: i32) {
		if self.section != Section::City && f.class == crate::classes::ClassId::CityManagementWindow
		{
			self.detail_offset = offset;
		}
	}

	pub(super) fn restore(&self, new: Focus) -> Option<i32> {
		(self.section != Section::City
			&& new.class == crate::classes::ClassId::CityManagementWindow)
			.then_some(self.detail_offset)
	}
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub(super) enum Command {
	Button(i32),
	Section(Section),
	Tile(i32, i32, bool),
	Person(i32),
	Unit(i32),
	Improvement(i32),
	Rename,
	Order(i32, bool),
	QueueRow(i32),
	Remove(i32),
	Tab(ProductionTab),
	Filter(Option<i32>),
}

fn action(command: Command) -> Action {
	Action::City(command)
}
fn button(id: i32) -> Action {
	action(Command::Button(id))
}
fn section(v: Section) -> Action {
	action(Command::Section(v))
}

pub(super) fn handle(cx: &mut UiCx<'_>, cmd: Command) {
	let id = cx.ui.city_management.id;
	let form = cx.ui.windows.part::<Form>(id);
	let Some(city) = form.city else {
		return;
	};
	let list = form.production_list.id;
	let queue = form.queue_list.id;
	let phone = cx.ui.phone.as_mut().unwrap();
	if !matches!(
		cmd,
		Command::Person(_)
			| Command::Order(_, true)
			| Command::Remove(_)
			| Command::Unit(_)
			| Command::Improvement(_)
	) {
		phone.offset = 0;
	}
	match cmd {
		Command::Button(b) => {
			if b == Form::PRODUCTION_ID {
				phone.city.picker = (form.list_shown == 0).then(Picker::default);
			}
			Form::button(cx, id, b);
		}
		Command::Section(next) => {
			phone.city.section = next;
			if next == Section::Resources {
				phone.city.available = (0..cx.gs.scenario.resource_count)
					.rev()
					.filter(|&k| City::has_resource(cx.gs, city, k))
					.collect();
			}
		}
		Command::Tile(x, y, hold) => {
			if hold {
				Form::on_right_click(cx, id, x as u32, y as u32);
			} else {
				Form::left_up(cx, id, x, y);
			}
		}
		Command::Person(x) => {
			Form::left_up(cx, id, x, form.citizens_box[1] + 20);
			crate::engine::window::window_tooltip::tooltip_hide(cx);
		}
		Command::Filter(kind) => phone.city.picker.get_or_insert_default().filter = kind,
		Command::Tab(tab) => phone.city.picker.get_or_insert_default().tab = tab,
		_ if !controls_inline(cx, city) => (),
		Command::Rename => {
			crate::main::main_screen_map_actions::rename_city(cx, id, city);
			redraw(cx, id);
		}
		Command::Unit(i) => Form::handle_garrison_menu(cx, id, 512, 300, i),
		Command::Improvement(k) => Form::handle_improvement_right_click(cx, id, k),
		Command::QueueRow(row) => {
			ListBox::set_selected_pos(cx, queue, row, 1);
			let screen = &mut cx.ui.phone.as_mut().unwrap().city;
			screen.picker.get_or_insert_default().tab = ProductionTab::Add;
		}
		Command::Remove(row) => {
			if row >= 0 && row < cx.gs.cities[city].queue_count {
				Form::queue_set(cx, id, 0, -1, row, false);
			}
		}
		Command::Order(row, adding) => {
			if !open(cx, list)
				|| !available(cx, list, row, adding)
				|| (adding && cx.gs.cities[city].queue_count >= City::QUEUE_CAPACITY)
			{
				return;
			}
			cx.ui.windows.part_mut::<Form>(id).adding_to_queue = u8::from(adding);
			ListBox::set_selected_pos(cx, list, row, 1);
			if adding && cx.gs.cities[city].queue_count == City::QUEUE_CAPACITY {
				let phone = cx.ui.phone.as_mut().unwrap();
				phone.city.picker.get_or_insert_default().tab = ProductionTab::Queue;
				phone.offset = 0;
			}
			if !adding {
				cx.ui.phone.as_mut().unwrap().city.picker = None;
				if cx.ui.windows.part::<Form>(id).list_shown != 0 {
					Form::button(cx, id, Form::PRODUCTION_ID);
				}
			}
			redraw(cx, id);
		}
	}
}

fn redraw(cx: &mut UiCx<'_>, id: WindowId) {
	// The production label is part of the map below the city form.
	let main = cx.ui.console.id;
	cx.ui
		.windows
		.part_mut::<crate::main_screen::Console>(main)
		.render
		.map_redraw = 1;
	dispatch::redraw(cx, main);
	dispatch::redraw(cx, id);
}

pub(super) fn draw(cx: &UiCx<'_>, f: Focus, phone: &mut Phone, page: &mut Layout) -> bool {
	if f.id == cx.ui.governor.id {
		super::dialog::backdrop(cx, phone, page);
		governor(cx, page, f.id, phone.offset);
		return true;
	}
	let id = cx.ui.city_management.id;
	let form = cx.ui.windows.part::<Form>(id);
	if f.id != id {
		return false;
	}
	let Some(city) = form.city else {
		return false;
	};
	let state = &phone.city;
	let safe = page.device.safe;
	if state.section == Section::Fields && state.owned {
		fields(cx, page, city);
		return true;
	}
	let top = if safe.height() < 330 { 46 } else { 54 };
	let bottom = if safe.height() < 330 { 46 } else { 51 };
	let w = (safe.width() * 37 / 100).clamp(218, 324);
	let bar = safe.right - w;
	let map = Rect::sized(
		safe.left,
		safe.top + top,
		bar - safe.left,
		safe.height() - top - bottom,
	);
	// The city is centred on (512,320). Include the entire diamond
	// and extend the surrounding terrain under the screen's cutout.
	let land = Rect {
		bottom: map.bottom - 46,
		..map
	};
	let sw = (276 * land.width() / land.height()).clamp(532, 1024);
	let sh = (sw * land.height() / land.width()).clamp(272, 364);
	let extra = (sw * safe.left / map.width()).min((1024 - sw) / 2);
	let edge = extra * map.width() / sw;
	let view = View {
		source: Rect::sized(512 - sw / 2 - extra, 464 - sh, sw + extra, sh),
		target: Rect::sized(
			land.left - edge,
			land.top,
			land.width() + edge,
			land.height(),
		),
	};
	page.views.push(view);
	// The last strip of terrain behind the citizens ends just
	// before the desktop city's baked-in footer at game pixel 508.
	let strip = Rect::sized(view.target.left, land.bottom, view.target.width(), 46);
	page.views.push(View {
		source: Rect::sized(view.source.left, 464, view.source.width(), 43),
		target: strip,
	});
	if state.owned {
		page.hit(land, Action::CityTiles(view));
	}
	let d = page.device;
	let header = Rect::sized(0, 0, d.width, map.top);
	let footer = Rect::sized(0, map.bottom, d.width, d.height - map.bottom);
	for r in [
		header,
		footer,
		Rect::sized(bar, map.top, d.width - bar, map.height()),
		Rect::sized(0, map.top, map.left - edge, map.height()),
	] {
		if !r.empty() {
			page.tile(r, super::pieces::PAPER, Rect::sized(5, 5, 934, 556));
		}
	}
	page.image(
		Rect::sized(map.left - edge, map.bottom - 13, map.width() + edge, 14),
		FADE,
		0,
		0,
		1024,
		20,
	);
	page.fill(strip, 0x48271808);
	page.bevel(
		Rect {
			bottom: map.bottom,
			..view.target
		},
		0xff876338,
		0xfff9eed1,
	);
	let mut citizens = inset(
		Rect {
			left: safe.left,
			..strip
		},
		1,
		1,
	);
	if state.owned {
		let compact = map.width() < 350;
		let area = Rect::sized(safe.left + 2, strip.top, if compact { 71 } else { 99 }, 46);
		citizens.left = area.right;
		page.button(area, "Work tiles", section(Section::Fields));
	}
	page.divider(Rect::sized(0, map.bottom, d.width, 2));
	let city_data = &cx.gs.cities[city];
	let title = Rect::sized(safe.left, safe.top, map.width(), top);
	let arrows = state.owned && cx.gs.players[city_data.owner as usize].city_count > 1;
	let name = if arrows { inset(title, 48, 0) } else { title };
	let held = state.owned && page.hit(name, action(Command::Rename));
	let city_name = text(city_data.name.view());
	let size = city_data.population.size;
	let label = format!("{city_name}  ·  {size}");
	let ink = if held { UMBER } else { INK };
	let name = inset(name, 2, 0);
	if phone.assets.measure(&label, 12, true) > name.width() {
		page.center(name, label, 18, ink);
	} else {
		let first = Rect {
			bottom: name.top + top / 2 + 3,
			..name
		};
		let second = Rect {
			top: first.bottom - 1,
			..name
		};
		page.center(first, label, 21, ink);
		let dates = format!("{}   ·   {}", state.founded, state.people);
		let caption = if phone.assets.measure(&dates, 12, false) <= name.width() {
			&dates
		} else {
			&state.people
		};
		page.label(second, caption, 14, false, UMBER, Align::Center);
	}
	for (left, button_id, x, sprite_width, space) in [
		(title.left, Form::PREVIOUS_ID, 1, 42, 48),
		(title.right - 48, Form::NEXT_ID, 44, 42, 48),
		(safe.right - 109, Form::CITY_VIEW_ID, 87, 66, 61),
		(safe.right - 48, Form::CLOSE_ID, 154, 42, 48),
	] {
		if !arrows && matches!(button_id, Form::PREVIOUS_ID | Form::NEXT_ID) {
			continue;
		}
		if button_id == Form::CITY_VIEW_ID && !open(cx, form.city_view_button.id) {
			continue;
		}
		let rect = Rect::sized(left, title.top, space, title.height());
		let pressed = page.hit(rect, button(button_id));
		let a = centered(rect, if sprite_width == 66 { 58 } else { 39 }, 42);
		page.image(
			a,
			BUTTONS,
			x,
			if pressed { 97 } else { 1 },
			sprite_width,
			46,
		);
	}
	let cw = w - if open(cx, form.city_view_button.id) {
		109
	} else {
		48
	};
	let culture = city_data.culture[city_data.owner as usize];
	let totals = Rect::sized(bar, safe.top, cw, top);
	page.hit(totals, section(Section::Ledger));
	page.explain(totals, book::topic(cx, STR_GCON_CULTURE));
	icon(
		page,
		Rect::sized(
			bar + 2,
			safe.top + if cw < 134 { 1 } else { (top - 25) / 2 },
			25,
			25,
		),
		18,
	);
	page.center(
		Rect::sized(bar + 26, safe.top + 1, cw - 27, top / 2),
		format!("Culture +{}", city_data.culture_income),
		15,
		INK,
	);
	let (gap, divider) = if cw < 134 { (1, "/") } else { (26, " / ") };
	page.label(
		Rect::sized(bar + gap, safe.top + top / 2 - 2, cw - gap - 1, top / 2),
		format!("{culture}{divider}{}", state.culture),
		14,
		false,
		UMBER,
		Align::Center,
	);
	page.divider(Rect::sized(bar, map.top - 1, w, 2));
	report(
		cx,
		page,
		&mut phone.assets,
		state,
		form,
		city,
		Rect::sized(bar + 6, map.top + 4, w - 10, map.height() - 8),
	);
	let mut tabs = vec![
		("Citizens".to_owned(), section(Section::Citizens)),
		(
			super::label(cx, l::CITY_IMPROVEMENTS),
			section(Section::Improvements),
		),
		("Garrison".to_owned(), section(Section::Garrison)),
		(super::label(cx, l::RESOURCES), section(Section::Resources)),
	];
	for (name, cmd, key) in [
		(
			l::CONTACT_GOVERNOR,
			Form::GOVERNOR_ID,
			form.governor_button.id,
		),
		(l::HURRY_PRODUCTION, Form::HURRY_ID, form.hurry_button.id),
		(l::DRAFT_CITIZEN, Form::DRAFT_ID, form.draft_button.id),
	] {
		if state.owned && open(cx, key) {
			tabs.push((super::label(cx, name), button(cmd)));
		}
	}
	// Share the spare width only after the longest word on every tab
	// fits inside its border. All seven commands can appear together.
	let widths: Vec<_> = tabs
		.iter()
		.map(|(name, _)| (phone.assets.two_line_width(name, 12, true) + 6).max(44))
		.collect();
	let mut free = safe.width() - widths.iter().sum::<i32>();
	let mut x = safe.left;
	for (i, (caption, a)) in tabs.iter().enumerate() {
		let extra = free / (tabs.len() - i) as i32;
		free -= extra;
		let area = Rect::sized(x, map.bottom + 2, widths[i] + extra, bottom - 2);
		page.tab(area, caption, false, *a);
		if *a == button(Form::HURRY_ID) {
			page.explain(area, book::topic(cx, STR_GCON_HURRY_PRODUCTION));
		}
		x = area.right;
	}
	state.population.strip(cx, page, citizens);
	if form.list_shown != 0 && open(cx, form.production_list.id) {
		production(cx, page, form, city, state, phone.offset);
	} else if state.section != Section::City {
		details(cx, page, form, city, state, phone.offset);
	}
	true
}

// Even the shortest phone can give each neighbouring tile a full
// finger's height when assigning workers. The map and its yielding
// tiles still belong to the city window, at the same game coordinates.
fn fields(cx: &UiCx<'_>, page: &mut Layout, city: CityRef) {
	let d = page.device;
	let safe = d.safe;
	let map = Rect::sized(safe.left, safe.top + 48, safe.width(), safe.height() - 48);
	let sw = (276 * map.width() / map.height()).clamp(532, 1024);
	let sh = (sw * map.height() / map.width()).clamp(272, 364);
	let side = (1024 - sw) / 2;
	let left = (side * map.width() / sw).min(map.left);
	let right = (side * map.width() / sw).min(d.width - map.right);
	let extra_left = left * sw / map.width();
	let extra_right = right * sw / map.width();
	let target = Rect::sized(
		map.left - left,
		map.top,
		map.width() + left + right,
		map.height(),
	);
	let source = Rect::sized(
		512 - sw / 2 - extra_left,
		464 - sh,
		sw + extra_left + extra_right,
		sh,
	);
	let view = View { source, target };
	page.views.push(view);
	page.hit(map, Action::CityTiles(view));
	page.tile(
		d.bounds(),
		super::pieces::PAPER,
		Rect::sized(2, 2, 1000, 320),
	);
	page.paint(target, Paint::Cutout);
	page.bevel(target, 0xff876338, 0xfff9eed1);
	let c = &cx.gs.cities[city];
	let width = (safe.width() / 7).clamp(76, 110);
	let title = Rect::sized(safe.left, safe.top, safe.width() - 3 * width - 50, 48);
	page.center(
		title,
		format!("{}  ·  {}", text(c.name.view()), c.population.size),
		20,
		INK,
	);
	for (i, (k, stat)) in [
		(6, City::FOOD_SURPLUS),
		(4, City::SHIELDS_NET),
		(2, City::COMMERCE_NET),
	]
	.into_iter()
	.enumerate()
	{
		let x = title.right + i as i32 * width;
		icon(page, Rect::sized(x, title.top + 4, 38, 38), k);
		let n = c.yields[stat as usize];
		page.center(
			Rect::sized(x + 38, title.top, width - 38, 48),
			format!("{n:+}"),
			17,
			if n < 0 { 0xff9b100c } else { INK },
		);
	}
	let close = Rect::sized(safe.right - 48, safe.top, 48, 48);
	page.dismiss = section(Section::City);
	let pressed = page.hit(close, page.dismiss);
	page.image(
		centered(close, 39, 42),
		BUTTONS,
		154,
		if pressed { 97 } else { 1 },
		42,
		46,
	);
}

pub(super) fn icon(page: &mut Layout, rect: Rect, k: i32) {
	page.image(rect, ICONS, 1 + 31 * k, 1, 30, 30);
}

fn meter(page: &mut Layout, area: Rect, value: i32, limit: i32, full: i32, empty: i32) {
	if limit <= 0 {
		return;
	}
	let count = (area.width() / 14).clamp(3, 20).min(limit);
	let cell = area.width() / count;
	let start = area.left + (area.width() - count * cell) / 2;
	let balance = i64::from(value.clamp(0, limit)) * i64::from(count);
	let limit = i64::from(limit);
	let clip = page.clip;
	for i in 0..count {
		let r = Rect::sized(start + i * cell, area.top, cell, area.height());
		let part = (balance - i64::from(i) * limit).clamp(0, limit);
		let size = (cell * 7 / 4).min(26);
		let tile = centered(r, size, size);
		if part < limit {
			icon(page, tile, empty);
		}
		if part > 0 {
			if part < limit {
				// The sprite has transparent margins. Fill the painted
				// half so the last shield never looks finished a turn early.
				let span = size / 2;
				let filled = ((i64::from(span) * part / limit) as i32).clamp(2, span - 2);
				page.clip.right = page.clip.right.min(r.left + (cell - span) / 2 + filled);
			}
			icon(page, tile, full);
			page.clip = clip;
		}
	}
}

// Shield estimates bottom out at one turn. A settler or worker
// can sit there for several turns while the city grows. Without
// surplus food the game can instead ask to abandon the city.
pub(crate) fn population_note(gs: &GameState, city: CityRef, turns: i32) -> Option<String> {
	let c = &gs.cities[city];
	if turns != 1 || c.order.r#type != City::UNIT {
		return None;
	}
	let cost = scenario::unit_type(gs, c.order.id).population_cost;
	if cost < c.population.size || cost == 0 {
		return None;
	}
	Some(if c.yields[City::FOOD_SURPLUS as usize] > 0 {
		format!("Requires city size {}", cost + 1)
	} else {
		format!(
			"Costs {cost} {}",
			if cost == 1 { "citizen" } else { "citizens" }
		)
	})
}

fn project(cx: &UiCx<'_>, kind: i32, index: i32) -> Action {
	match kind {
		City::UNIT => book::article(cx, PediaItem::UNIT, index),
		City::IMPROVEMENT => book::building(cx, index),
		_ => Action::None,
	}
}

fn report(
	cx: &UiCx<'_>,
	page: &mut Layout,
	assets: &mut super::paint::Assets,
	state: &CityScreen,
	form: &Form,
	city: CityRef,
	area: Rect,
) {
	let c = &cx.gs.cities[city];
	let yields = |k: u32| c.yields[k as usize];
	let w = area.width();
	let a = (area.height() * 45 / 100).max(79);
	let b = (area.height() * 30 / 100).max(55);
	let x = area.left;
	let y = area.top;
	let build = Rect::sized(x, y, w, a);
	let pressed = state.owned && page.hit(build, button(Form::PRODUCTION_ID));
	page.explain(build, project(cx, c.order.r#type, c.order.id));
	page.fill(build, if pressed { 0xffedc677 } else { 0x52349fb5 });
	page.bevel(build, 0xff9a8057, 0xfffff5db);
	let block = (a - 31).clamp(44, 76).min(w / 4);
	let p = Rect::sized(x + 3, y + 3, block, ((a - 26) * 2 / 3 - 6).min(block));
	let item = match c.order.r#type {
		City::UNIT => unit_icon(cx, scenario::unit_type(cx.gs, c.order.id).icon),
		City::IMPROVEMENT => form
			.improvement_icons_small
			.as_ref()
			.and_then(|v| v.get(c.order.id as usize))
			.copied(),
		_ => None,
	};
	let mut name = Rect::sized(
		x + block + 4,
		y + 1,
		w - block - if state.owned { 36 } else { 8 },
		(a - 26) / 3,
	);
	let turns = Rect::sized(name.left, name.bottom, name.width(), name.height());
	let current = if c.queue_count == 0 {
		state.production.clone()
	} else {
		format!("{}  +{}", state.production, c.queue_count)
	};
	// Move the picture beside the time estimate for long wonder names.
	let picture = if assets.measure(&current, 13, true) > name.width() {
		name.left = x + 4;
		let side = (turns.height() + 3).min(block);
		centered(
			Rect::sized(p.left, turns.top, block, turns.height()),
			side,
			side,
		)
	} else {
		centered(p, p.height(), p.height())
	};
	if let Some(icon) = item {
		page.sprite(cx, picture, icon);
	}
	if state.owned {
		page.picker_arrow(Rect::sized(build.right - 30, name.bottom - 13, 26, 26), 26);
	}
	page.label(name, current, 18, true, INK, Align::Left);
	let duration = if let Some(reason) = &state.population_note {
		reason
	} else if assets.measure(&state.turns, 12, false) > turns.width() {
		state
			.turns
			.strip_prefix("Complete in ")
			.unwrap_or(&state.turns)
	} else {
		&state.turns
	};
	page.label(turns, duration, 15, false, INK, Align::Left);
	let label = Rect::sized(x + 4, turns.bottom, w - 8, name.height());
	let rate = yields(City::SHIELDS_NET);
	let shields = c.shields_toward_order();
	let mut per_turn = |value: String| {
		let full = format!("{value} {}", super::label(cx, l::PER_TURN));
		if assets.measure(&full, 12, true) <= w - 8 {
			full
		} else {
			format!("{value}/{}", super::label(cx, l::TURN))
		}
	};
	let stats = if state.shields > 0 {
		per_turn(format!("{shields}/{} shields · {rate:+}", state.shields))
	} else {
		per_turn(format!("{rate} shields"))
	};
	page.center(label, stats, 14, UMBER);
	meter(
		page,
		Rect::sized(x + 6, build.bottom - 26, w - 12, 23),
		shields,
		state.shields,
		4,
		8,
	);
	let food = Rect::sized(x, build.bottom + 3, w, b - 4);
	page.hit(food, section(Section::Ledger));
	page.explain(food, book::topic(cx, STR_GCON_FOOD));
	let fh = (food.height() - 24).max(30) / 2;
	page.center(
		Rect::sized(x, food.top, w, fh),
		&state.growth,
		fh.min(16),
		if yields(City::FOOD_SURPLUS) < 0 {
			0xff9b100c
		} else {
			INK
		},
	);
	page.center(
		Rect::sized(x, food.top + fh, w, fh),
		per_turn(format!(
			"{}/{} food  ·  {:+}",
			c.food,
			state.food,
			yields(City::FOOD_SURPLUS)
		)),
		14,
		UMBER,
	);
	meter(
		page,
		Rect::sized(x + 6, food.bottom - 24, w - 12, 22),
		c.food,
		state.food,
		6,
		9,
	);
	// A granary retains the first half of a full food box.
	if state.granary {
		let line = Rect::sized(x + w / 2 - 1, food.bottom - 20, 2, 16);
		page.bevel(line, 0xff815126, 0xfffff8dd);
	}
	let r = Rect::sized(x, food.bottom, w, area.bottom - food.bottom);
	page.divider(r);
	page.hit(r, section(Section::Ledger));
	page.explain(r, book::topic(cx, STR_GCON_COMMERCE));
	let h = r.height() / 2;
	page.center(
		Rect::sized(x, r.top + 2, w, h),
		format!(
			"Commerce {}  ·  Corruption {}",
			yields(City::COMMERCE_NET),
			yields(City::CORRUPTION)
		),
		15,
		INK,
	);
	for (i, k) in [24, 1, 12].into_iter().enumerate() {
		let slot = Rect::sized(x + w * i as i32 / 3, r.top + h, w / 3, h);
		let pos = centered(slot, 60, h);
		icon(
			page,
			centered(Rect::sized(pos.left, pos.top, 28, h), 26, 26),
			k,
		);
		page.center(
			Rect::sized(pos.left + 28, pos.top, 32, h),
			state.income[i].to_string(),
			16,
			INK,
		);
	}
}
fn available(cx: &UiCx<'_>, list: WindowId, row: i32, adding: bool) -> bool {
	let orders = cx.ui.windows.part::<ClickOnlyListBox>(list);
	let Some(value) = orders.values.as_ref().and_then(|v| v.get(row as usize)) else {
		return false;
	};
	row < orders.count && (adding || *value == 0)
}

fn production(
	cx: &UiCx<'_>,
	page: &mut Layout,
	form: &Form,
	city: CityRef,
	state: &CityScreen,
	offset: i32,
) {
	let c = &cx.gs.cities[city];
	let title = format!("{}  ·  {}", text(c.name.view()), state.production);
	// The game can open the list itself. Only the touch picker
	// takes Escape away from the city window.
	let close = button(Form::PRODUCTION_ID);
	let body = if state.picker.is_some() {
		page.overlay(&title, 842, 520, close)
	} else {
		page.window(&title, 842, 520, close)
	};
	let picker = state.picker.unwrap_or_default();
	let mut rect = body;
	let count = c.queue_count;
	let queue_row = cx
		.ui
		.windows
		.part::<ListBoxBase>(form.queue_list.id)
		.selected
		.clamp(0, count);
	let label = if count == City::QUEUE_CAPACITY {
		"Queue full".into()
	} else if picker.tab == ProductionTab::Add {
		format!("Add to Production Queue (slot {})", queue_row + 2)
	} else {
		"Add to Production Queue".into()
	};
	let show = format!("Queue  {count}/{}", City::QUEUE_CAPACITY);
	let change = super::label(cx, l::CHANGE_PRODUCTION);
	for (i, (caption, tab)) in [
		(change.as_str(), ProductionTab::Change),
		(label.as_str(), ProductionTab::Add),
		(show.as_str(), ProductionTab::Queue),
	]
	.into_iter()
	.enumerate()
	{
		let area = Rect::sized(
			body.left + i as i32 * body.width() / 3,
			body.top,
			body.width() / 3,
			44,
		);
		page.tab(
			area,
			caption,
			picker.tab == tab,
			if tab == ProductionTab::Add && count == City::QUEUE_CAPACITY {
				Action::None
			} else {
				action(Command::Tab(tab))
			},
		);
	}
	rect.top += 47;
	let clip = page.clip;
	if picker.tab == ProductionTab::Queue {
		let list = items(cx, form.queue_list.id);
		let (r, y, h) = page.rows(rect, offset, list.len() as i32, 48);
		page.clip = r;
		for (i, (name, _)) in list.iter().enumerate() {
			let row = Rect::sized(r.left, r.top + i as i32 * h - y, r.width(), h);
			let real = (i as i32) < count;
			let width = if real { 110 } else { 0 };
			if real {
				page.button(
					Rect::sized(row.right - width, row.top, width, h),
					"Remove",
					action(Command::Remove(i as i32)),
				);
			}
			let slot = if count == City::QUEUE_CAPACITY {
				Action::None
			} else {
				action(Command::QueueRow(i as i32))
			};
			let project_area = Rect::sized(row.left, row.top, row.width() - width, h);
			page.row(project_area, name, i as i32 == queue_row, slot);
			if real {
				let order = c.queue[i];
				page.explain(project_area, project(cx, order.r#type, order.id));
			}
		}
		page.clip = clip;
		return;
	}
	let list = form.production_list.id;
	let rows = &cx.ui.windows.part::<ListBoxBase>(list).rows.list;
	let mut node = rows.first;
	let entries: Vec<_> = (0..rows.count)
		.filter_map(|row| {
			let n = cx.es.name_nodes.get(node?)?;
			node = n.next;
			let item = cx.es.name_items.get(n.item?)?;
			let kind = item.metadata as i32;
			if picker.filter.is_some_and(|k| k != kind) {
				return None;
			}
			Some((row, kind, n.id, text(item.name.as_deref()?)))
		})
		.collect();
	if rows.count > 8 {
		for (i, (name, filter)) in [
			(super::label(cx, 0xf0), None),
			(super::label(cx, l::UNITS_SECTION), Some(City::UNIT)),
			(
				super::label(cx, l::CITY_IMPROVEMENTS),
				Some(City::IMPROVEMENT),
			),
		]
		.into_iter()
		.enumerate()
		{
			let area = Rect::sized(
				rect.left + i as i32 * rect.width() / 3,
				rect.top,
				rect.width() / 3,
				44,
			);
			page.tab(
				area,
				&name,
				picker.filter == filter,
				action(Command::Filter(filter)),
			);
		}
		rect.top += 47;
	}
	let cols = if rect.width() >= 570 { 2 } else { 1 };
	let rows = (entries.len() as i32 + cols - 1) / cols;
	let (r, y, h) = page.rows(rect, offset, rows, 49);
	page.clip = r;
	for (i, (row, kind, id, name)) in entries.iter().enumerate() {
		let i = i as i32;
		let width = r.width() / cols;
		let area = Rect::sized(
			r.left + i % cols * width,
			r.top + i / cols * h - y,
			width,
			h,
		);
		if area.intersect(r).empty() {
			continue;
		}
		let adding = picker.tab == ProductionTab::Add;
		let usable = available(cx, list, *row, adding)
			&& (*kind != City::IMPROVEMENT
				|| !crate::city::city_form_methods::queued_or_built(cx, city, *id));
		page.explain(area, project(cx, *kind, *id));
		let selected = c.order.r#type == *kind && c.order.id == *id;
		if usable && page.hit(area, action(Command::Order(*row, adding))) {
			page.fill(inset(area, 2, 1), 0xbde2ad51);
		} else if selected {
			page.fill(inset(area, 2, 1), 0x554088a0);
		}
		let sprite = match *kind {
			City::UNIT => unit_icon(cx, scenario::unit_type(cx.gs, *id).icon),
			City::IMPROVEMENT => form
				.improvement_icons_small
				.as_ref()
				.and_then(|v| v.get(*id as usize))
				.copied(),
			_ => None,
		};
		let a = area.left;
		if let Some(sprite) = sprite {
			page.sprite(
				cx,
				Rect::sized(a + 3, area.top + (h - 42) / 2, 42, 42),
				sprite,
			);
		}
		let (title, turns) = name.split_once('|').unwrap_or((name, ""));
		let turns = if selected && !adding {
			state.population_note.as_deref().unwrap_or(turns)
		} else {
			turns
		};
		let (title, strength) = title.split_once("  ").unwrap_or((title, ""));
		let info = if selected {
			"Current Production"
		} else {
			strength
		};
		let colour = if usable { INK } else { 0xff766b58 };
		let w = if turns.is_empty() {
			0
		} else {
			(width / 3).min(88)
		};
		let mass = Rect::sized(
			a + 50,
			area.top + 2,
			width - 56 - w,
			if info.is_empty() { h - 6 } else { h / 2 },
		);
		page.label(mass, title, 16, true, colour, Align::Left);
		if !info.is_empty() {
			page.label(
				Rect::sized(mass.left, mass.bottom - 2, mass.width(), h / 2 - 2),
				info,
				14,
				false,
				UMBER,
				Align::Left,
			);
		}
		page.label(
			Rect::sized(area.right - w - 6, area.top, w, h - 2),
			turns,
			14,
			false,
			colour,
			Align::Right,
		);
		page.divider(Rect::sized(a + 3, area.bottom - 2, width - 7, 2));
	}
	page.clip = clip;
}

enum RowInfo {
	Text(String),
	Luxury(String, i32),
	Specialist([i32; 5]),
	Building(i32),
}

struct Row {
	icon: Option<Arc<Picture>>,
	name: String,
	info: RowInfo,
	cmd: Action,
	article: Action,
}

fn improvement(cx: &UiCx<'_>, page: &mut Layout, city: CityRef, building: i32, area: Rect) {
	let values = crate::city::city_form::improvement_yields(cx.gs, city, building);
	let granted = !City::has_improvement(cx.gs, city, building, false);
	let mut x = area.left;
	let count = values.iter().filter(|&&n| n > 0).count() as i32;
	let step = (area.width() / (count + if granted { 2 } else { 0 }).max(1)).min(54);
	for (k, n) in [17, 14, 18, 19].into_iter().zip(values) {
		if n <= 0 {
			continue;
		}
		let size = step.min(29);
		icon(
			page,
			Rect::sized(x - 3, area.top + (area.height() - size) / 2, size, size),
			k,
		);
		page.label(
			Rect::sized(x + size - 4, area.top, step - size + 4, area.height()),
			n.to_string(),
			15,
			true,
			UMBER,
			Align::Left,
		);
		x += step;
	}
	if granted || count == 0 {
		// Selling the local building leaves a wonder's copy in place.
		let label = if granted {
			"From a Wonder"
		} else {
			"No maintenance"
		};
		page.label(
			Rect::sized(x, area.top, area.right - x, area.height()),
			label,
			14,
			false,
			UMBER,
			Align::Left,
		);
	}
}

fn details(
	cx: &UiCx<'_>,
	page: &mut Layout,
	form: &Form,
	city: CityRef,
	state: &CityScreen,
	offset: i32,
) {
	let c = &cx.gs.cities[city];
	let mut entries = Vec::new();
	let heading = match state.section {
		Section::City | Section::Fields => return,
		Section::Citizens => {
			state.population.list(cx, state.owned, &mut entries);
			"Citizens"
		}
		Section::Improvements => {
			for (name, id) in items(cx, form.improvements_list.id) {
				let sprite = form
					.improvement_icons_small
					.as_ref()
					.and_then(|v| v.get(id as usize));
				let icon = sprite.and_then(|s| Picture::sprite(cx.es, *s));
				let article = book::building(cx, id);
				entries.push(Row {
					icon: icon.map(Arc::new),
					name,
					info: RowInfo::Building(id),
					article,
					cmd: if state.owned {
						action(Command::Improvement(id))
					} else {
						article
					},
				});
			}
			"Improvements"
		}
		Section::Garrison => {
			let tile = civ3_game::state::map::tile_at(cx.gs, c.x.into(), c.y.into());
			let mut next = 0;
			let mut stack = civ3_game::state::units::Stack { next: &mut next };
			let mut id = stack.first(cx.gs, tile);
			while id != -1 {
				if let Some(k) = cx.gs.unit_list.object(id) {
					let u = &cx.gs.units[k];
					let proto = scenario::unit_type(cx.gs, u.r#type);
					let icon = unit_icon(cx, proto.icon).and_then(|s| Picture::sprite(cx.es, s));
					let name = text(proto.name.view());
					let info = text(&crate::main_screen::GameInterface::calculate_combat_info(
						cx, k,
					));
					let article = book::article(cx, PediaItem::UNIT, u.r#type);
					entries.push(Row {
						icon: icon.map(Arc::new),
						name,
						info: RowInfo::Text(info),
						article,
						cmd: if state.owned {
							action(Command::Unit(entries.len() as i32))
						} else {
							article
						},
					});
				}
				id = stack.after(cx.gs);
			}
			"Garrison"
		}
		Section::Resources => {
			for &i in &state.available {
				let good = scenario::resource(cx.gs, i);
				let kind = if good.is_luxury() {
					"Luxury"
				} else if good.is_strategic() {
					"Strategic"
				} else {
					continue;
				};
				let count = cx.gs.players[c.owner as usize]
					.spare_resources
					.as_deref()
					.and_then(|v| v.get(i as usize))
					.map_or(0, |&k| i32::from(k))
					+ 1;
				let icon = cx
					.gs
					.scenario
					.map
					.renderer
					.resource_sprites
					.as_ref()
					.and_then(|v| v.get(good.icon as usize))
					.and_then(|s| Picture::from_sprite(cx.es, s));
				let article = book::article(cx, crate::civilopedia_page::resource_kind(good), i);
				let label = format!("{kind}  ·  {count}");
				let info = match state.luxuries.iter().find(|&&(id, _)| id == i) {
					Some(&(_, faces)) => RowInfo::Luxury(label, faces),
					None => RowInfo::Text(label),
				};
				entries.push(Row {
					icon: icon.map(Arc::new),
					name: text(good.name.view()),
					info,
					cmd: article,
					article,
				});
			}
			"Resources"
		}
		Section::Ledger => {
			let y = |k: u32| c.yields[k as usize];
			// The original labels for the halves of each bar are the
			// tooltips on the City Display's regions, not the bar headings.
			let regions = &cx.ui.windows.window(cx.ui.city_management.id).regions;
			let tip = |id| {
				regions
					.entries
					.as_deref()
					.unwrap_or_default()
					.iter()
					.take(regions.count as usize)
					.find(|r| r.id == id)
					.and_then(|r| r.tooltip.as_deref())
					.map(text)
					.unwrap_or_default()
			};
			for (icon, label, value, topic) in [
				(6, tip(0), y(City::FOOD_EATEN), STR_GCON_FOOD),
				(4, tip(2), y(City::SHIELDS_NET), STR_GCON_SHIELDS),
				(5, tip(3), y(City::SHIELD_WASTE), STR_GCON_CORRUPTION),
				(
					2,
					super::label(cx, 0x240),
					y(City::COMMERCE_NET),
					STR_GCON_COMMERCE,
				),
				(3, tip(7), y(City::CORRUPTION), STR_GCON_CORRUPTION),
				(24, tip(4), state.income[0], STR_GCON_TREASURY),
				(1, tip(5), state.income[1], STR_GCON_RESEARCH),
				(12, tip(6), state.income[2], STR_GCON_HAPPY_FACES),
				(
					11,
					super::label(cx, 0x234),
					City::total_pollution_probability(cx.gs, city),
					STR_GCON_POLLUTION,
				),
				(
					18,
					format!(
						"{} {}",
						super::label(cx, l::CULTURE),
						super::label(cx, l::PER_TURN)
					),
					c.culture_income,
					STR_GCON_CULTURE,
				),
			] {
				let note = if icon == 6 && state.granary {
					form.section_labels[Form::GRANARY_LABEL]
						.as_deref()
						.map(text)
						.unwrap_or_default()
				} else {
					String::new()
				};
				entries.push(Row {
					icon: Picture::sprite(cx.es, form.icons[icon].0).map(Arc::new),
					name: format!("{label}  {value}"),
					info: RowInfo::Text(note),
					cmd: book::topic(cx, topic),
					article: Action::None,
				});
			}
			"City output"
		}
	};
	let title = format!("{}  ·  {heading}", text(c.name.view()));
	let cols = if page.device.safe.width() >= 535 && entries.len() > 1 {
		2
	} else {
		1
	};
	let height = if state.section == Section::Improvements {
		64
	} else {
		53
	};
	let summary = if state.section == Section::Ledger {
		46
	} else {
		0
	};
	let h = (entries.len() as i32 + cols - 1) / cols * (height + 3) + summary;
	let mut body = page.overlay(
		&title,
		if cols == 2 { 676 } else { 427 },
		(h + 60).max(130),
		section(Section::City),
	);
	if summary > 0 {
		let facts = format!("{}   ·   {}", state.founded, state.people);
		for line in [&facts, &state.empire] {
			let row = Rect::sized(body.left, body.top, body.width(), summary / 2);
			page.label(row, line, 16, false, UMBER, Align::Center);
			body.top = row.bottom;
		}
		page.divider(body);
	}
	if entries.is_empty() {
		page.center(body, super::label(cx, l::NONE), 17, UMBER);
		return;
	}
	let (r, y, h) = page.rows(
		body,
		offset,
		(entries.len() as i32 + cols - 1) / cols,
		height,
	);
	let old = page.clip;
	page.clip = r;
	for (i, item) in entries.into_iter().enumerate() {
		let i = i as i32;
		let area = Rect::sized(
			r.left + i % cols * (r.width() / cols),
			r.top + i / cols * h - y,
			r.width() / cols,
			h,
		);
		if area.intersect(r).empty() {
			continue;
		}
		page.explain(area, item.article);
		if item.cmd != Action::None && page.hit(area, item.cmd) {
			page.fill(inset(area, 2, 2), 0x9ae89c3f);
		}
		if let Some(icon) = item.icon {
			page.paint(
				Rect::sized(area.left + 3, area.top + (h - 49) / 2, 49, 49),
				Paint::Snapshot(icon),
			);
		}
		let detail = match &item.info {
			RowInfo::Building(_) => 26,
			RowInfo::Text(s) if s.is_empty() => 0,
			_ => h / 2,
		};
		let a = area.left + 57;
		let w = area.right - a - 6;
		page.label(
			Rect::sized(a, area.top + 2, w, h - detail - 3),
			item.name,
			16,
			true,
			INK,
			Align::Left,
		);
		let r = Rect::sized(a, area.bottom - detail - 2, w, detail);
		match item.info {
			RowInfo::Building(id) => improvement(cx, page, city, id, r),
			RowInfo::Specialist(yields) => population::income(page, r, yields),
			RowInfo::Luxury(s, faces) => {
				page.label(r, s, 15, false, UMBER, Align::Left);
				for k in 0..faces {
					icon(
						page,
						centered(
							Rect::sized(r.left + 103 + 16 * k, r.top, 16, r.height()),
							32,
							32,
						),
						12,
					);
				}
			}
			RowInfo::Text(s) => page.label(r, s, 15, false, UMBER, Align::Left),
		}
		page.divider(Rect::sized(
			area.left + 3,
			area.bottom - 2,
			area.width() - 6,
			2,
		));
	}
	page.clip = old;
}
fn governor(cx: &UiCx<'_>, page: &mut Layout, id: WindowId, offset: i32) {
	use crate::check_box::CheckBoxState;
	use crate::governor::Governor;
	use civ3_window::input::key;
	let g = cx.ui.windows.part::<Governor>(id);
	let label = |k: u32| text(g.texts[k as usize].view());
	let body = page.window(&label(Governor::TITLE), 754, 870, Action::Key(key::ESCAPE));
	let (mut x, mut y) = (0, 0);
	crate::engine::form::Window::to_screen(cx, id, &mut x, &mut y);
	let w = body.width() / 2;
	for (i, (k, r)) in [
		(Governor::GENERAL_TITLE, g.general_tab_rect),
		(Governor::PRODUCTION_TITLE, g.production_tab_rect),
	]
	.into_iter()
	.enumerate()
	{
		let area = Rect::sized(body.left + i as i32 * w, body.top, w, 44);
		page.tab(
			area,
			&label(k),
			g.tab == i as i32,
			Action::Click(x + (r.left + r.right) / 2, y + (r.top + r.bottom) / 2),
		);
	}
	let check = g.defaults_box.id;
	let footer = Rect::sized(body.left, body.bottom - 46, body.width(), 46);
	page.row(
		Rect::sized(footer.left, footer.top, footer.width() - 154, 46),
		&super::label(cx, l::DEFAULT_SETTING_FOR_NEW_CITIES),
		CheckBoxState::state_pos(cx, check, 0),
		Action::Dialog(super::dialog::Choice::Check(check, 0)),
	);
	page.button(
		Rect::sized(footer.right - 151, footer.top, 151, 46),
		&super::label(cx, l::OK),
		Action::Key(key::ENTER),
	);
	let initial = if g.tab == 0 {
		Governor::FIRST_SETTING
	} else {
		Governor::FIRST_KIND
	};
	let count = if g.tab == 0 {
		Governor::GENERAL_ROWS
	} else {
		Governor::PRODUCTION_ROWS
	};
	let rows = Rect::sized(body.left, body.top + 47, body.width(), body.height() - 94);
	let (r, y, h) = page.rows(rows, offset, count, 45);
	let clip = page.clip;
	page.clip = r;
	let first = r.width() * 40 / 100;
	let second = (r.width() * 26 / 100).max(117);
	for i in 0..count {
		let rect = Rect::sized(r.left, r.top + i * h - y, r.width(), h);
		if rect.intersect(r).empty() {
			continue;
		}
		page.label(
			Rect::sized(r.left + 4, rect.top, first - 8, h),
			label(initial + i as u32),
			15,
			true,
			INK,
			Align::Left,
		);
		let picker = |j: i32| {
			if g.tab == 0 {
				g.general_pickers[j as usize].picker
			} else {
				g.production_pickers[j as usize].picker
			}
		};
		page.picker(
			cx,
			Rect::sized(r.left + first, rect.top, second, h),
			picker(i),
		);
		page.picker(
			cx,
			Rect::sized(
				r.left + first + second,
				rect.top,
				r.width() - first - second,
				h,
			),
			picker(i + count),
		);
	}
	page.clip = clip;
}
