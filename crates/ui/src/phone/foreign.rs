//! Keep the diplomatic web drawn by the game. Project each head's actual
//! hit box onto the dial so the treaty lines and highlights stay aligned.
use super::dialog::{Choice, open};
use super::paint::{Align, INK, Paint, UMBER};
use super::pieces::{centered, inset};
use super::trade::nation;
use super::{Action, Layout, Phone};
use crate::advisor_foreign::ForeignAdvisor;
use crate::state::UiCx;
use civ3_engine::regions::{UiRect, WindowId};
use civ3_window::{Rect, phone::View};

#[derive(Default)]
pub(crate) struct Foreign {
	pub names: [String; 8],
	pub deals: Vec<(bool, String)>,
	pub compare: bool,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub(super) enum Command {
	Leader(usize),
	Read(usize),
	Contact(usize),
	Compare,
	Mode(usize),
}

fn cmd(command: Command) -> Action {
	Action::Foreign(command)
}
fn middle(r: UiRect) -> (i32, i32) {
	((r.left + r.right) / 2, (r.top + r.bottom) / 2)
}

pub fn handle(cx: &mut UiCx<'_>, cmd: Command) {
	let id = cx.ui.foreign_advisor.id;
	let phone = cx.ui.phone.as_mut().unwrap();
	phone.offset = 0;
	let state = &mut phone.advisors.foreign;
	let f = cx.ui.windows.part::<ForeignAdvisor>(id);
	match cmd {
		Command::Leader(i) => {
			let (x, y) = middle(f.leader_boxes[i]);
			let compare = state.compare;
			ForeignAdvisor::select(cx, id, x, y, compare);
		}
		Command::Compare => state.compare = !state.compare,
		Command::Read(i) => {
			let (x, y) = middle(f.leader_boxes[i]);
			ForeignAdvisor::on_right(cx, id, x, y);
		}
		Command::Contact(i) => {
			let (x, y) = middle(f.leader_boxes[i]);
			ForeignAdvisor::on_double(cx, id, x, y);
		}
		Command::Mode(n) => {
			let (x, y) = middle(f.tab_boxes[n]);
			let leader = selection(f).map(|k| middle(f.leader_boxes[k]));
			state.compare = false;
			ForeignAdvisor::on_left(cx, id, x, y);
			if n == 2
				&& let Some((x, y)) = leader
			{
				ForeignAdvisor::on_left(cx, id, x, y);
			}
		}
	}
}

fn selection(f: &ForeignAdvisor) -> Option<usize> {
	let mut selected = f
		.record
		.compared_flags
		.iter()
		.enumerate()
		.filter(|(k, flag)| **flag != 0 && f.record.compared[*k] >= 0);
	let (i, _) = selected.next()?;
	if selected.next().is_none() {
		Some(i)
	} else {
		None
	}
}

pub fn draw(cx: &UiCx<'_>, id: WindowId, phone: &mut Phone, page: &mut Layout, r: Rect) {
	let f = cx.ui.windows.part::<ForeignAdvisor>(id);
	let state = &phone.advisors.foreign;
	let size = (r.height() - 21).min(r.width() * 49 / 100);
	let src = Rect::sized(94, 87, 642, 642);
	let target = Rect::sized(r.left, r.top + (r.height() - size - 21) / 2, size, size);
	let transform = View {
		source: target,
		target: src,
	};
	page.paint(target, Paint::Cutout);
	page.views.push(View {
		source: src,
		target,
	});
	let selected = selection(f);
	let side = (117 * size / 642).max(44);
	let portraits = f.leader_boxes.map(|b| {
		let (x, y) = middle(b);
		let (x, y) = transform.point(x, y);
		Rect::sized(x - side / 2, y - side / 2, side, side)
	});
	for (i, &rect) in portraits.iter().enumerate() {
		let player = f.record.compared[i];
		if player < 0 || state.names[i].is_empty() {
			continue;
		}
		// The portrait and caption act as one button. Where the ring
		// is tight, tuck the name against the foot of the portrait
		// before it reaches the next leader's face.
		let x = rect.left + side / 2;
		let mut column = target;
		let mut top = rect.bottom;
		for p in portraits {
			if p.top >= rect.bottom {
				top = top.min(p.top - 19);
			}
			if p.top < rect.bottom && rect.top < p.bottom {
				let split = (x + p.left + side / 2) / 2;
				if p.left > rect.left {
					column.right = column.right.min(split);
				}
				if p.left < rect.left {
					column.left = column.left.max(split);
				}
			}
		}
		let nation = nation(cx, player);
		let w = (phone.assets.measure(&nation, 14, true) + 5)
			.clamp((size * 26 / 100).min(74), (size * 35 / 100).min(104))
			.min(column.width());
		let left = (x - w / 2).clamp(column.left, column.right - w);
		let name = Rect::sized(left, top, w, 19);
		let pressed = page.hit(rect.union(name), cmd(Command::Leader(i)));
		let active = f.record.compared_flags[i] != 0;
		page.fill(
			name,
			if pressed {
				0xffeed685
			} else if active {
				0xff563211
			} else {
				0xddfff1ce
			},
		);
		page.center(
			name,
			nation,
			14,
			if active && !pressed { 0xffffe39b } else { INK },
		);
	}
	let alone = f.record.compared[1..].iter().all(|&k| k < 0);
	if alone {
		let y = target.top + target.height() * 2 / 3;
		page.center(
			Rect::sized(target.left, y - 51, size, 48),
			"No foreign contacts",
			16,
			UMBER,
		);
		page.button(
			centered(Rect::sized(target.left, y, size, 48), size.min(184), 46),
			"Agreements",
			super::book::topic(cx, b"GCON_Agreements"),
		);
	}
	let col = Rect::sized(
		target.right + 6,
		r.top,
		r.right - target.right - 6,
		r.height().max(220),
	);
	let mode = f.record.mode as usize;
	let right = col.right;
	let band = ((col.height() - 88) / 3).min(46);
	let mut heading = Rect::sized(col.left, col.top, col.width(), band);
	if let Some(i) = selected
		&& i > 0
	{
		heading.right -= 89;
		page.button(
			Rect::sized(heading.right, col.top, 89, band),
			"Contact",
			cmd(Command::Contact(i)),
		);
	}
	let count = f
		.record
		.compared_flags
		.iter()
		.enumerate()
		.filter(|(k, flag)| **flag != 0 && f.record.compared[*k] >= 0)
		.count();
	let summary = if count > 1 {
		format!("{count} leaders selected")
	} else {
		"Select a leader".to_owned()
	};
	let label = selected.map_or(summary.as_str(), |i| state.names[i].as_str());
	page.center(inset(heading, 2, 0), label, 16, UMBER);
	if let Some(i) = selected {
		page.hit(heading, cmd(Command::Read(i)));
	}
	let width = col.width() / 3;
	for (i, label) in ["Treaties", "Trades", "Details"].into_iter().enumerate() {
		page.tab(
			Rect::sized(col.left + i as i32 * width, col.top + band, width, band),
			label,
			i == mode,
			cmd(Command::Mode(i)),
		);
	}
	let extra = open(cx, f.more_civs_button.id);
	let mut lower = Rect::sized(col.left, col.bottom - band, col.width(), band);
	let list_area = Rect::sized(
		col.left,
		col.top + 2 * band,
		col.width(),
		col.height() - 3 * band,
	);
	if extra {
		lower.right -= 86;
		page.button(
			Rect::sized(lower.right, lower.top, 86, band),
			"More",
			Action::Dialog(Choice::Control(f.more_civs_button.id)),
		);
	}
	if mode == 2 {
		let (list, y, h) = page.rows(list_area, phone.offset, state.deals.len() as i32, 44);
		if state.deals.is_empty() {
			page.center(
				list,
				if !alone && f.deals_of < 0 {
					"Choose a trading partner"
				} else {
					"No deals in force"
				},
				16,
				UMBER,
			);
		}
		page.clip = list;
		for (i, (ours, line)) in state.deals.iter().enumerate() {
			let row = Rect::sized(list.left, list.top + i as i32 * h - y, list.width(), h);
			let name = if *ours { "Give" } else { "Receive" };
			page.label(
				Rect::sized(row.left + 4, row.top, 66, h),
				name,
				14,
				true,
				if *ours { UMBER } else { 0xff1d5162 },
				Align::Left,
			);
			page.label(
				Rect::sized(row.left + 73, row.top, row.width() - 77, h),
				line,
				16,
				false,
				INK,
				Align::Left,
			);
			page.divider(Rect::sized(row.left, row.bottom - 2, row.width(), 2));
		}
		page.clip = page.device.bounds();
		if let Some(i) = selected {
			page.button(lower, "Civilopedia", cmd(Command::Read(i)));
		}
		return;
	}
	let relations = [
		"War",
		"Peace",
		"Protection",
		"Passage",
		"Alliance",
		"Locked alliance",
	];
	let routes = ["Trading", "Trade route", "Embargo"];
	let (labels, colors, marks, first): (&[&str], &[u32], &[u8], usize) = if mode == 0 {
		(
			&relations,
			&[
				0xffc12419, 0xff293cb6, 0xff077778, 0xff2e7605, 0xffcc670a, 0xff686969,
			],
			&f.record.mode_0_boxes,
			0,
		)
	} else {
		(
			&routes,
			&[0xff293cb6, 0xff978320, 0xffcc670a],
			&f.record.mode_1_boxes,
			6,
		)
	};
	let cols = if list_area.width() >= 291 && mode == 0 {
		2
	} else {
		1
	};
	let (list, off, h) = page.rows(list_area, phone.offset, labels.len() as i32 / cols, 44);
	page.clip = list;
	let width = list.width() / cols;
	for (i, &label) in labels.iter().enumerate() {
		let row = Rect::sized(
			list.left + i as i32 % cols * width,
			list.top + i as i32 / cols * h - off,
			width,
			h,
		);
		let id = f.check_boxes[first + i].id;
		page.check(
			cx,
			row,
			label,
			marks[i] != 0,
			Action::Dialog(Choice::Check(id, 0)),
		);
		let dot = Rect::sized(row.left + 6, row.bottom - 7, 30, 4);
		page.fill(dot, colors[i]);
	}
	page.clip = page.device.bounds();
	let w = lower.width() / 3;
	for (i, (label, b)) in [("All", f.box_all), ("None", f.box_none)]
		.into_iter()
		.enumerate()
	{
		let (x, y) = middle(b);
		page.button(
			Rect::sized(col.left + i as i32 * w, lower.top, w, band),
			label,
			Action::Click(x, y),
		);
	}
	let start = col.left + 2 * w;
	let button = Rect::sized(
		start,
		lower.top,
		right - start - if extra { 86 } else { 0 },
		band,
	);
	page.tab(button, "Compare", state.compare, cmd(Command::Compare));
}
