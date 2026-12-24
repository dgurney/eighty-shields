//! Study the original chart at a readable scale, or choose advances by
//! name. Both paths use the research goals, including the Shift queue.
use super::paint::{Align, INK, UMBER};
use super::pieces::{centered, inset};
use super::{Action, Layout, Lens, Phone, Viewport};
use crate::advisor_tree::{TechChooser, TechDisplay};
use crate::civilopedia::PediaItem;
use crate::labels::text;
use crate::state::UiCx;
use civ3_engine::regions::WindowId;
use civ3_game::player::Leader;
use civ3_game::state::scenario;
use civ3_window::Rect;

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub(super) enum Command {
	Era(i32),
	Page(i32),
	Select(i32, bool),
}
fn action(cmd: Command) -> Action {
	Action::Science(cmd)
}

pub fn handle(cx: &mut UiCx<'_>, cmd: Command) {
	let phone = cx.ui.phone.as_mut().unwrap();
	let Some(f) = phone.focus else {
		return;
	};
	match cmd {
		Command::Era(k) => {
			phone.offset = 0;
			TechChooser::button(cx, f.id, k);
		}
		Command::Page(tab) => {
			phone.offset = 0;
			phone.advisors.tab = tab;
		}
		Command::Select(tech, append) => {
			phone.offset = 0;
			if !append {
				phone.advisors.tree_era = None;
			}
			TechChooser::select_tech(cx, f.id, tech, append);
		}
	}
}

fn tree(
	cx: &UiCx<'_>,
	chart: &TechChooser,
	rows: &[TechDisplay],
	phone: &mut Phone,
	page: &mut Layout,
	area: Rect,
) {
	let bounds = Rect::sized(67, 63, 921, 646);
	let viewport = Viewport {
		bounds,
		area,
		fit: true,
	};
	// Open on the active research. In another era start with the whole
	// tree. Reading the queue or the Civilopedia should leave it in place.
	if phone.advisors.tree_era != Some(chart.era) {
		phone.advisors.tree_era = Some(chart.era);
		phone.lens = Lens::default();
		if let Some(row) = rows.iter().find(|r| r.off_chart == 0 && r.order == 1) {
			let tech = scenario::tech(cx.gs, row.tech as i32);
			let sprite = &cx.es.sprites[chart.boxes[row.box_style() * 16 + chart.era as usize].0];
			phone.lens.zoom = 2;
			let s = viewport.view(&phone.lens).source;
			phone.lens.pan(
				bounds,
				s,
				tech.x + sprite.width / 2 - (s.left + s.right) / 2,
				tech.y + sprite.height / 2 - (s.top + s.bottom) / 2,
			);
		}
	}
	page.show_sheet(&phone.lens, viewport);
}

pub fn draw(cx: &UiCx<'_>, id: WindowId, phone: &mut Phone, page: &mut Layout, area: Rect) {
	let chart = cx.ui.windows.part::<TechChooser>(id);
	let Some(rows) = chart.rows.as_ref() else {
		return;
	};
	let era = chart.era as usize;
	let eras = cx.gs.scenario.eras.as_deref().unwrap_or_default();
	let label = eras
		.get(era)
		.map_or_else(String::new, |v| text(v.name.view()));
	let era_width = (area.width() * 43 / 100).clamp(196, 300);
	for (i, x) in [area.left, area.left + era_width - 46]
		.into_iter()
		.enumerate()
	{
		let area = Rect::sized(x, area.top, 46, 46);
		let enabled = super::dialog::open(cx, chart.era_buttons[i].id)
			&& if i == 0 {
				era > 0
			} else {
				era + 1 < eras.len()
			};
		if enabled {
			let pressed = page.hit(area, action(Command::Era(i as i32)));
			page.city_arrow(area, i == 1, pressed);
		}
	}
	page.center(
		Rect::sized(area.left + 47, area.top, era_width - 94, 46),
		label,
		16,
		UMBER,
	);
	let w = (area.width() - era_width) / 3;
	let tab = phone.advisors.tab;
	for (i, name) in ["Advances", "Research Queue", "Tech Tree"]
		.into_iter()
		.enumerate()
	{
		let i = i as i32;
		let r = Rect::sized(area.left + era_width + i * w, area.top, w, 46);
		page.tab(
			r,
			name,
			i == tab,
			if i == 1 && chart.thief != -1 {
				Action::None
			} else {
				action(Command::Page(i))
			},
		);
	}
	let body = Rect::sized(area.left, area.top + 49, area.width(), area.height() - 49);
	if tab == 2 {
		tree(cx, chart, rows, phone, page, body);
		return;
	}
	let player = chart.player as i32;
	let mut choices = Vec::new();
	for (i, row) in rows
		.iter()
		.enumerate()
		.take(cx.gs.scenario.tech_count as usize)
	{
		let tech = i as i32;
		if row.off_chart != 0 || (tab == 1 && row.goal == 0) {
			continue;
		}
		let known = Leader::has_tech(cx.gs, player, tech);
		let available = if chart.thief != -1 {
			known && Leader::tech_available(cx.gs, chart.thief, tech)
		} else {
			Leader::tech_available(cx.gs, player, tech)
		};
		let goal = row.goal != 0;
		let kind = if goal {
			0
		} else if available {
			1
		} else if known {
			3
		} else {
			2
		};
		let mut name = phone
			.advisors
			.tech_names
			.get(&tech)
			.cloned()
			.unwrap_or_else(|| text(scenario::tech(cx.gs, tech).name.view()));
		if goal {
			name = name.replacen(".", ". ", 1);
		}
		choices.push((kind, row.order, name, tech));
	}
	choices.sort();
	if choices.is_empty() {
		page.center(
			body,
			if tab == 1 {
				"No research queued for this era. Open Advances to choose what to research."
			} else {
				"No advances in this era."
			},
			16,
			UMBER,
		);
		return;
	}
	let cols = if body.width() >= 623 { 2 } else { 1 };
	let (list, y, h) = page.rows(
		body,
		phone.offset,
		(choices.len() as i32 + cols - 1) / cols,
		61,
	);
	page.clip = list;
	let width = list.width() / cols;
	for (i, (kind, order, label, tech)) in choices.into_iter().enumerate() {
		let i = i as i32;
		let r = Rect::sized(
			list.left + i % cols * width,
			list.top + i / cols * h - y,
			width,
			h,
		);
		if r.intersect(list).empty() {
			continue;
		}
		let face = inset(r, 3, 2);
		let can_learn = if chart.thief != -1 {
			kind == 1
		} else {
			kind != 3 && chart.era as i32 <= cx.gs.players[player as usize].era
		};
		let add = can_learn && order < 1 && chart.thief == -1 && chart.queued > 0;
		let plus = if add { 48 } else { 0 };
		let info = super::book::article(cx, PediaItem::TECH, tech);
		let choice = if can_learn && tab != 1 {
			action(Command::Select(tech, false))
		} else {
			info
		};
		let pressed = page.hit(r, choice);
		page.explain(r, info);
		let tint = match kind {
			0 => 0x85e3da34,
			1 => 0x88fae88c,
			3 => 0x8263b5d5,
			_ => 0x50775838,
		};
		page.fill(face, if pressed { 0xbbdd9935 } else { tint });
		page.bevel(face, 0xff816641, 0xfffdf5db);
		let icon = Rect::sized(face.left + 2, face.top, 54, face.height());
		if let Some(sprite) = chart.icons.as_ref().and_then(|v| v.get(tech as usize)) {
			page.sprite(cx, centered(icon, 42, 42), *sprite);
		}
		page.hit(icon, info);
		let x = icon.right + 3;
		let width = face.right - x - plus - 3;
		page.label(
			Rect::sized(x, face.top + 1, width, face.height() / 2),
			label,
			16,
			true,
			INK,
			Align::Left,
		);
		let hint = if chart.thief != -1 {
			if can_learn {
				"Steal Technology"
			} else {
				"Unavailable"
			}
		} else {
			match kind {
				0 if tab == 1 => "Civilopedia",
				0 => "Research Goal",
				1 => "Research Now",
				3 => "Discovered",
				_ if can_learn => "Set Research Goal",
				_ => "Future Era",
			}
		};
		page.label(
			Rect::sized(x, face.top + face.height() / 2, width, face.height() / 2),
			hint,
			14,
			false,
			UMBER,
			Align::Left,
		);
		if add {
			page.button(
				Rect::sized(face.right - plus, face.top + 7, plus, 48),
				"+",
				action(Command::Select(tech, true)),
			);
		}
	}
	page.clip = page.device.bounds();
}
