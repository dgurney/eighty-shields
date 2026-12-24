//! The native hit map already contains exactly the allowed missions,
//! targets, costs and agents. Keep its keys alongside the larger controls.
use super::paint::{Align, Art, INK, UMBER};
use super::pieces::{centered, inset};
use super::trade::nation;
use super::{Action, Layout, Phone, reports};
use crate::advisor_espionage::EspionageWindow;
use crate::classes::ClassId;
use crate::labels::text;
use crate::state::UiCx;
use civ3_engine::regions::WindowId;
use civ3_game::labels as l;
use civ3_game::state::scenario;
use civ3_window::Rect;

#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub(super) enum Stage {
	Nations,
	#[default]
	Missions,
	Cities,
	Cost,
}

#[derive(Default)]
pub(crate) struct Spy {
	pub keys: u64,
	pub cost: [i32; 3],
	pub assets: [bool; 3],
	pub gold: String,
	stage: Stage,
}

impl Spy {
	pub(super) fn reset(&mut self) {
		self.stage = Stage::Missions;
	}
	fn enabled(&self, key: i32) -> bool {
		self.keys & (1u64 << key) != 0
	}
	fn choose(&self, key: i32) -> Action {
		if self.enabled(key) {
			cmd(Command::Choose(key))
		} else {
			Action::None
		}
	}
	fn page(&self, f: &EspionageWindow) -> Stage {
		if f.selected < 0 {
			Stage::Nations
		} else {
			self.stage
		}
	}
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub(super) enum Command {
	Page(Stage),
	Choose(i32),
	Help,
}

fn cmd(command: Command) -> Action {
	Action::Espionage(command)
}
fn stage(next: Stage) -> Action {
	cmd(Command::Page(next))
}

pub fn handle(cx: &mut UiCx<'_>, cmd: Command) {
	let phone = cx.ui.phone.as_mut().unwrap();
	let Some(f) = phone.focus else {
		return;
	};
	let id = f.id;
	phone.offset = 0;
	match cmd {
		Command::Page(next) => {
			phone.spy.stage = next;
			if next == Stage::Cities {
				EspionageWindow::scrolled(cx, id, 1, 0);
			} else if next == Stage::Nations {
				EspionageWindow::scrolled(cx, id, 0, 0);
			}
		}
		Command::Choose(key) if phone.spy.enabled(key) => {
			phone.spy.stage = match key {
				0x20..=0x28 => {
					if matches!(key, 0x21 | 0x26 | 0x27) {
						Stage::Cities
					} else {
						Stage::Cost
					}
				}
				0x29..=0x35 | 0x38..=0x3a => Stage::Cost,
				_ => Stage::Missions,
			};
			EspionageWindow::select(cx, id, key);
			if matches!(key, 0x21 | 0x26 | 0x27) {
				EspionageWindow::scrolled(cx, id, 1, 0);
			}
		}
		Command::Help => EspionageWindow::on_right(cx, id, 465, 152),
		_ => (),
	}
}

const ROW: i32 = 47;

pub fn scroll(cx: &mut UiCx<'_>) {
	let phone = cx.ui.phone.as_ref().unwrap();
	let Some(focus) = phone.focus.filter(|f| f.class == ClassId::EspionageWindow) else {
		return;
	};
	let f = cx.ui.windows.part::<EspionageWindow>(focus.id);
	let (which, n) = match phone.spy.page(f) {
		Stage::Nations => (0, (f.civ_count - 10).max(0)),
		Stage::Cities => (1, (f.city_count - 13).max(0)),
		_ => return,
	};
	let top = phone.first_row().min(n);
	if top != f.first_shown[which] {
		EspionageWindow::scrolled(cx, focus.id, which as i32, top);
	}
}

fn portrait(cx: &UiCx<'_>, page: &mut Layout, k: i32, r: Rect) {
	let leader = &cx.gs.players[k as usize];
	if let Some(&sprite) = cx
		.ui
		.leader_pictures
		.get((3 * (leader.era + 4 * leader.race)) as usize)
	{
		page.sprite(cx, r, sprite);
	}
}

fn mission(cx: &UiCx<'_>, k: i32) -> String {
	if k < 0 {
		return String::new();
	}
	text(
		scenario::record(cx.gs.scenario.espionage.as_deref(), k)
			.name
			.view(),
	)
}

pub fn draw(cx: &UiCx<'_>, id: WindowId, phone: &Phone, page: &mut Layout) {
	let f = cx.ui.windows.part::<EspionageWindow>(id);
	let s = &phone.spy;
	let mode = s.page(f);
	let body = reports::heading(page, &super::label(cx, 0xba0));
	let left = Rect::sized(
		body.left,
		body.top,
		(body.width() * 32 / 100).max(196),
		body.height(),
	);
	let right = Rect::sized(
		left.right + 4,
		body.top,
		body.right - left.right - 4,
		body.height(),
	);
	let player = &cx.gs.players[cx.ui.screen_player() as usize];
	page.paper(left);
	page.paper(right);
	let left = inset(left, 5, 5);
	let r = inset(right, 5, 5);
	let list_area = Rect::sized(r.left, r.top + 49, r.width(), r.height() - 50);
	let head = Rect::sized(r.left, r.top, r.width(), 47);
	let flag = Rect::sized(
		left.left,
		left.top,
		left.width(),
		(left.height() - 174).clamp(44, 130),
	);
	page.image(
		flag,
		Art("Art/espionage/x_espionagebkg.pcx", ""),
		50,
		429,
		329,
		218,
	);
	page.fill(flag, 0x5bc5aa7d);
	let k = if f.selected >= 0 {
		f.civs[f.selected as usize]
	} else {
		cx.ui.screen_player()
	};
	let side = (flag.height() - 6).min(106);
	portrait(cx, page, k, centered(flag, side, side));
	let mut name = Rect::sized(left.left, flag.bottom + 1, left.width(), 46);
	if f.selected >= 0 {
		if player.embassy[k as usize] != 0 {
			page.sprite(
				cx,
				Rect::sized(flag.left + 3, flag.bottom - 35, 31, 31),
				f.embassy_icon().0,
			);
		}
		if player.spy[k as usize] != 0 {
			page.sprite(
				cx,
				Rect::sized(flag.right - 35, flag.bottom - 35, 31, 31),
				f.spy_icon().0,
			);
		}
		let picker = Rect {
			bottom: name.bottom,
			..flag
		};
		if page.hit(picker, stage(Stage::Nations)) {
			page.fill(picker, 0x66e8a034);
		}
		page.picker_arrow(
			Rect::sized(name.right - 30, name.top, 30, name.height()),
			24,
		);
		name = inset(name, 30, 0);
	}
	page.center(name, nation(cx, k), 16, UMBER);
	let stats = Rect::sized(
		left.left,
		flag.bottom + 48,
		left.width(),
		left.bottom - flag.bottom - 96,
	);
	let step = (stats.height() / 5).clamp(15, 23);
	let gov = scenario::government(cx.gs, player.government);
	let level = text(
		scenario::record(cx.gs.scenario.experience.as_deref(), gov.spy_level)
			.name
			.view(),
	);
	for (i, label) in [0x24c, 0xbb8, 0xbbc, 0xbc0, 0xbc4].into_iter().enumerate() {
		let value = match i {
			0 => format!("{} {}", s.gold, super::label(cx, l::GOLD_ITEM)),
			4 => level.clone(),
			_ => super::label(cx, if s.assets[i - 1] { 0xbe4 } else { 0xbe0 }),
		};
		let w = stats.width()
			- match i {
				0 => stats.width() / 2,
				4 => 70,
				_ => 36,
			};
		let y = stats.top + i as i32 * step;
		page.label(
			Rect::sized(stats.left + 3, y, w - 6, step),
			super::label(cx, label),
			14,
			false,
			INK,
			Align::Left,
		);
		page.label(
			Rect::sized(stats.left + w, y, stats.width() - w - 4, step),
			value,
			14,
			true,
			UMBER,
			Align::Right,
		);
	}
	page.button(
		Rect::sized(left.left, left.bottom - 46, left.width(), 46),
		&super::label(cx, l::CIVILOPEDIA),
		cmd(Command::Help),
	);

	let offset = phone.offset;
	match mode {
		Stage::Nations if f.civ_count == 0 => {
			page.center(head, "No foreign contacts", 18, UMBER);
			let y = list_area.top + (list_area.height() - 156) / 2;
			let strip = |top, h| Rect::sized(r.left, y + top, r.width(), h);
			page.sprite(cx, centered(strip(0, 52), 52, 52), f.embassy_icon().0);
			page.center(
				strip(54, 53),
				"Meet another civilization to send a diplomat.",
				16,
				INK,
			);
			page.button(
				centered(strip(110, 46), 190, 46),
				"Embassies",
				super::book::topic(cx, crate::source_literals::STR_GCON_EMBASSIES),
			);
		}
		Stage::Nations => {
			page.center(head, "Choose a civilization", 18, UMBER);
			let (list, y, h) = page.rows(list_area, offset, f.civ_count, ROW);
			page.clip = list;
			for i in 0..f.civ_count {
				let k = f.civs[i as usize];
				let row = Rect::sized(list.left, list.top + i * h - y, list.width(), h);
				if row.intersect(list).empty() {
					continue;
				}
				let pressed = page.hit(row, s.choose(i));
				if pressed || i == f.selected {
					page.fill(row, if pressed { 0x70ca8823 } else { 0x5565a9c5 });
				}
				portrait(cx, page, k, Rect::sized(row.left + 4, row.top + 3, 41, 41));
				let badges = i32::from(player.embassy[k as usize] != 0)
					+ i32::from(player.spy[k as usize] != 0);
				page.label(
					Rect::sized(row.left + 50, row.top, row.width() - 57 - 36 * badges, h),
					nation(cx, k),
					17,
					true,
					INK,
					Align::Left,
				);
				if player.embassy[k as usize] != 0 {
					page.sprite(
						cx,
						Rect::sized(row.right - 36 * badges - 1, row.top + 5, 35, 35),
						f.embassy_icon().0,
					);
				}
				if player.spy[k as usize] != 0 {
					page.sprite(
						cx,
						Rect::sized(row.right - 37, row.top + 5, 35, 35),
						f.spy_icon().0,
					);
				}
				page.divider(Rect::sized(row.left, row.bottom - 2, row.width(), 2));
			}
		}
		Stage::Missions => {
			let w = head.width() / 2;
			for (i, name) in [0x108, 0xbcc].into_iter().enumerate() {
				let i = i as i32;
				page.tab(
					Rect::sized(head.left + i * w, head.top, w, 47),
					&super::label(cx, name),
					f.agent == i,
					s.choose(0x36 + i),
				);
			}
			let cols = if r.width() >= 367 { 2 } else { 1 };
			let (list, y, h) = page.rows(list_area, offset, (9 + cols - 1) / cols, ROW);
			page.clip = list;
			for k in 0..9 {
				let width = list.width() / cols;
				let row = Rect::sized(
					list.left + k % cols * width,
					list.top + k / cols * h - y,
					width,
					h,
				);
				page.button(row, &mission(cx, k), s.choose(0x20 + k));
			}
		}
		Stage::Cities => {
			page.button(
				Rect::sized(head.left, head.top, 90, 47),
				&super::label(cx, l::BACK),
				stage(Stage::Missions),
			);
			page.center(
				Rect::sized(head.left + 94, head.top, head.width() - 98, 47),
				mission(cx, f.mission),
				18,
				UMBER,
			);
			if f.city_count <= 0 {
				page.center(list_area, "No known cities", 16, INK);
				return;
			}
			let (list, y, h) = page.rows(list_area, offset, f.city_count, ROW);
			page.clip = list;
			for (i, &number) in f.row_cities.iter().enumerate() {
				let Some(city) = cx.gs.city_list.object(number) else {
					continue;
				};
				let row = Rect::sized(
					list.left,
					list.top + (f.first_shown[1] + i as i32) * h - y,
					list.width(),
					h,
				);
				page.row(
					row,
					&text(cx.gs.cities[city].name.view()),
					number == f.target,
					s.choose(0x29 + i as i32),
				);
			}
		}
		Stage::Cost => {
			let before = if matches!(f.mission, 1 | 6 | 7) {
				Stage::Cities
			} else {
				Stage::Missions
			};
			page.button(
				Rect::sized(head.left, head.top, 90, 47),
				&super::label(cx, l::BACK),
				stage(before),
			);
			page.center(
				Rect::sized(head.left + 94, head.top, head.width() - 98, 47),
				mission(cx, f.mission),
				18,
				UMBER,
			);
			let name = cx
				.gs
				.city_list
				.object(f.target)
				.map(|key| text(cx.gs.cities[key].name.view()))
				.unwrap_or_default();
			// Keep the cost and the commit button in view together.
			let list = list_area;
			let compact = list.height() < 3 * 44 + 75;
			let name_h = if compact { 42 } else { 27 };
			let height = list.height() - name_h - 48;
			// "Immediately" is the longest choice. Keep its price
			// together on the second line on a short screen.
			let columns = [
				0,
				list.width() * 38 / 100,
				list.width() * 70 / 100,
				list.width(),
			];
			page.center(
				Rect::sized(list.left, list.top, list.width(), name_h),
				name,
				17,
				INK,
			);
			for (i, label) in [0xbd0, 0xbd4, 0xbd8].into_iter().enumerate() {
				let label = super::label(cx, label);
				let c = s.cost[i];
				let key = 0x38 + i as i32;
				let top = list.top + name_h;
				let row = if compact {
					Rect::sized(
						list.left + columns[i],
						top,
						columns[i + 1] - columns[i],
						height,
					)
				} else {
					Rect::sized(
						list.left,
						top + i as i32 * height / 3,
						list.width(),
						height / 3,
					)
				};
				let name = if c > 0 && compact {
					format!("{label} {c} {}", super::label(cx, l::GOLD))
				} else if c > 0 {
					format!("{label}    ·    {c} {}", super::label(cx, l::GOLD))
				} else {
					label
				};
				page.tab(row, &name, f.level == i as i32, s.choose(key));
			}
			let w = list.width() / 2;
			for (i, label) in [l::CANCEL, 0xbdc].into_iter().enumerate() {
				let row = Rect::sized(list.left + i as i32 * w, list.bottom - 47, w, 47);
				page.button(
					row,
					&super::label(cx, label),
					if i == 0 && f.level < 0 {
						stage(Stage::Missions)
					} else {
						s.choose(0x3c - i as i32)
					},
				);
			}
		}
	}
	page.clip = page.device.bounds();
}
