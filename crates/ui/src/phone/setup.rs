//! The same setup choices and spot numbers as the PCX hit maps. Keep the
//! original earth, terrain previews, animated leader and difficulty ramp.
use civ3_engine::{flc::SpriteRef, regions::WindowId};
use civ3_game::biq::world_size::WorldSize;
use civ3_game::{labels as l, state::scenario};
use civ3_window::{Rect, phone::View};

use super::dialog::{self, Choice, Picker};
use super::label as name;
use super::paint::{Align, Art, BLACK, INK, UMBER};
use super::pieces::{centered, inset};
use super::{Action, Layout, Phone};
use crate::front_end::WorldSetup;
use crate::labels::text;
use crate::player_setup::{PlayerSetup, PlayerSetupComboBox};
use crate::screens::player_setup::{
	civ_of, civilization_count, difficulty_count, has_human_leader, leader_at, players,
};
use crate::screens::player_setup_draw::{may_take, player_setup_all_rules, rule_enabled};
use crate::screens::player_setup_input::fixed;
use crate::source_literals::PLAYER_SETUP_RULE_BITS;
use crate::state::UiCx;

const WORLD: Art = Art("Conquests/Art/WorldSetup/background.pcx", "");
const PLAYER: Art = Art("Conquests/Art/PlayerSetup/playerSetup.pcx", "");

#[derive(Clone, Copy, Debug, PartialEq, Eq, Default)]
pub(super) enum Tab {
	#[default]
	Civilizations,
	Rivals,
	Rules,
	Difficulty,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub(super) enum Setting {
	Size,
	Barbarians,
	Land,
	Climate,
	Temperature,
	Age,
}

#[derive(Default)]
pub(crate) struct Setup {
	pub leader: String,
	pub waiting_for_portrait: bool,
	tab: Tab,
	offsets: [i32; 4],
	setting: Option<Setting>,
}

impl Phone {
	pub(crate) fn player_setup_redrawn(&mut self, id: WindowId, random: bool) {
		// Redrawing the form replaces the portrait with the background.
		// Only Random has its picture before the next animation poll.
		self.setup.waiting_for_portrait = !random;
		if self.focus.is_some_and(|f| f.id == id) {
			self.release_views();
		}
	}
}

impl Setup {
	pub fn reset(&mut self) {
		self.tab = Tab::Civilizations;
		self.offsets.fill(0);
		self.setting = None;
	}
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub(super) enum Command {
	Tab(Tab),
	Setting(Option<Setting>),
	World(i32),
	Size(i32),
	Player(i32),
	Rival(i32),
}

pub fn handle(cx: &mut UiCx<'_>, cmd: Command) {
	let phone = cx.ui.phone.as_mut().unwrap();
	let Some(f) = phone.focus else {
		return;
	};
	let id = f.id;
	phone.setup.setting = None;
	match cmd {
		Command::Tab(tab) => {
			phone.setup.offsets[phone.setup.tab as usize] = phone.offset;
			phone.setup.tab = tab;
			phone.offset = phone.setup.offsets[tab as usize];
		}
		Command::Setting(setting) => {
			phone.setup.setting = setting;
			let s = cx.ui.windows.part::<WorldSetup>(id);
			let height = phone.layout.as_ref().unwrap().device.safe.height() - 66;
			phone.offset = match setting {
				Some(Setting::Size) => {
					let n = cx.gs.scenario.size_choices();
					let index = WorldSize::index(s.world_size).unwrap_or(n);
					super::pieces::reveal_row(height, 46, n + 1, index)
				}
				Some(Setting::Barbarians) => {
					super::pieces::reveal_row(height, 46, 6, s.barbarian_activity)
				}
				_ => 0,
			};
		}
		Command::World(k) => {
			phone.offset = 0;
			WorldSetup::select_spot(cx, id, k);
		}
		Command::Size(index) => {
			phone.offset = 0;
			let first = (index + 1 - WorldSetup::VISIBLE_SIZES).max(0);
			cx.ui.windows.part_mut::<WorldSetup>(id).first_size = first;
			WorldSetup::select_spot(cx, id, index - first);
		}
		Command::Player(k) => PlayerSetup::select_spot(cx, id, k),
		Command::Rival(i) => {
			let picker = cx.ui.windows.part::<PlayerSetup>(id).pickers[i as usize].picker;
			PlayerSetupComboBox::prepare_choices(cx, picker);
			dialog::handle(cx, Choice::Choose(Some(Picker::Control(picker))));
		}
	}
}

fn cmd(command: Command) -> Action {
	Action::Setup(command)
}
fn control(id: WindowId) -> Action {
	Action::Dialog(Choice::Control(id))
}
fn setting(which: Setting) -> Action {
	cmd(Command::Setting(Some(which)))
}
fn choice(k: i32) -> Action {
	cmd(Command::Player(k))
}

fn size(cx: &UiCx<'_>, index: i32) -> String {
	let name = scenario::record(cx.gs.scenario.world_sizes.as_deref(), index).name;
	text(name.view())
}

pub(super) fn ground(page: &mut Layout, except: Option<Rect>) {
	let area = page.device.bounds();
	let paint = |page: &mut Layout, part: Rect| {
		if part.empty() {
			return;
		}
		// Subdue the setup screen's woven backing under the smaller labels.
		let mut y = part.top;
		while y < part.bottom {
			let h = 29.min(part.bottom - y);
			page.image(
				Rect::sized(part.left, y, part.width(), h),
				WORLD,
				6,
				701,
				931,
				h * 2,
			);
			y += h;
		}
		page.fill(part, 0x78dfcaa1);
	};
	if let Some(r) = except {
		for part in [
			Rect::sized(0, 0, r.left, area.height()),
			Rect::sized(r.right, 0, area.right - r.right, area.height()),
			Rect::sized(r.left, 0, r.width(), r.top),
			Rect::sized(r.left, r.bottom, r.width(), area.bottom - r.bottom),
		] {
			paint(page, part);
		}
	} else {
		paint(page, area);
	}
}

fn world_label(cx: &UiCx<'_>, choice: Setting) -> String {
	name(
		cx,
		match choice {
			Setting::Size => 0x810,
			Setting::Barbarians => 0x814,
			Setting::Land => 0x82c,
			Setting::Climate => 0x848,
			Setting::Temperature => 0x858,
			Setting::Age => 0x868,
		},
	)
}

fn climate_name(cx: &UiCx<'_>, choice: Setting, k: i32) -> String {
	if k == WorldSetup::RANDOM_CHOICE {
		return name(cx, 0x884);
	}
	let from = match choice {
		Setting::Temperature => 0x85c,
		Setting::Age => 0x86c,
		_ => 0x84c,
	};
	name(cx, from + 4 * k as u32)
}

fn land_labels(cx: &UiCx<'_>, spot: i32) -> (String, String) {
	let kind = name(cx, 0x83c + 4 * (spot / 3) as u32);
	let water = name(cx, 0x830 + 4 * (spot % 3) as u32);
	(kind, water)
}

fn land_name(cx: &UiCx<'_>, spot: i32) -> String {
	if spot == 9 {
		return name(cx, 0x884);
	}
	let (kind, water) = land_labels(cx, spot);
	format!("{kind}  ·  {water}")
}

fn preview(cx: &UiCx<'_>, page: &mut Layout, area: Rect, sprite: SpriteRef) {
	// The desktop prints a heading on a pale strip starting at row 179
	// of each 200-pixel picture. The phone has its own captions.
	let clip = page.clip;
	page.clip = clip.intersect(area);
	let height = (area.height() * 200 + 178) / 179;
	page.sprite(
		cx,
		Rect::sized(area.left, area.top, area.width(), height),
		sprite,
	);
	page.clip = clip;
}

pub(super) fn world(cx: &UiCx<'_>, id: WindowId, phone: &mut Phone, page: &mut Layout) {
	let s = cx.ui.windows.part::<WorldSetup>(id);
	let safe = page.device.safe;
	ground(page, None);
	let w = safe.width();
	let label = Rect::sized(safe.left + 2, safe.top + 1, w / 2 - 5, 46);
	page.image(label, WORLD, 0, 16, 422, 35);
	page.center(inset(label, 6, 0), name(cx, 0x80c), 21, INK);
	let seed = Rect::sized(label.right + 7, label.top, w - w / 2 - 8, 46);
	page.image(seed, WORLD, 603, 16, 421, 35);
	let prompt = 110;
	page.center(
		Rect::sized(seed.left, seed.top, prompt, 46),
		name(cx, l::ENTER_SEED),
		16,
		INK,
	);
	page.field(
		cx,
		Rect::sized(seed.left + prompt, seed.top, seed.width() - prompt, 46),
		s.seed_field.id,
	);
	let foot = safe.bottom - 49;
	let body = Rect::sized(safe.left + 2, safe.top + 50, w - 5, foot - safe.top - 54);
	let left = Rect::sized(
		body.left,
		body.top,
		body.width() * 50 / 100 - 3,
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
	let prefs = inset(left, 5, 4);
	let sh = if prefs.height() >= 220 { 57 } else { 46 };
	let size_name = WorldSize::index(s.world_size).map_or_else(|| name(cx, 0x884), |i| size(cx, i));
	let barbarian = |i: i32| name(cx, if i == 5 { 0x884 } else { 0x818 + i as u32 * 4 });
	for (i, (k, value)) in [
		(Setting::Size, size_name),
		(Setting::Barbarians, barbarian(s.barbarian_activity)),
	]
	.into_iter()
	.enumerate()
	{
		let area = Rect::sized(
			prefs.left + i as i32 * prefs.width() / 2,
			prefs.top,
			prefs.width() / 2,
			sh,
		);
		if page.hit(area, setting(k)) {
			page.fill(area, 0x77d88427);
		}
		page.label(
			Rect::sized(area.left + 3, area.top, area.width() - 6, sh / 2),
			world_label(cx, k),
			14,
			false,
			UMBER,
			Align::Center,
		);
		let field = Rect::sized(
			area.left + 3,
			area.top + sh / 2 - 1,
			area.width() - 32,
			sh / 2,
		);
		let value = if k == Setting::Barbarians
			&& s.barbarian_activity == 0
			&& phone.assets.measure(&value, 12, true) > field.width()
		{
			name(cx, l::NONE)
		} else {
			value
		};
		page.center(field, value, 17, INK);
		page.picker_arrow(Rect::sized(area.right - 29, field.top, 28, sh / 2), 26);
	}
	let pic = Rect::sized(
		prefs.left + 3,
		prefs.top + sh,
		prefs.width() - 6,
		prefs.height() - sh - 30,
	);
	let chosen = if s.landmass == 3 {
		9
	} else {
		(2 - s.landmass) * 3 + s.ocean_coverage
	};
	preview(
		cx,
		page,
		pic,
		s.landmass_pictures[if chosen == 9 {
			0
		} else {
			(s.ocean_coverage * 3 + 2 - s.landmass) as usize
		}]
		.0,
	);
	page.bevel(pic, 0xff473f2c, 0xfffff8cc);
	let land = Rect::sized(pic.left, pic.top, pic.width(), pic.height() + 30);
	if page.hit(land, setting(Setting::Land)) {
		page.fill(land, 0x6fffbe46);
	}
	page.center(
		Rect::sized(pic.left, pic.bottom, pic.width() - 30, 30),
		land_name(cx, chosen),
		17,
		INK,
	);
	page.picker_arrow(Rect::sized(pic.right - 30, pic.bottom, 30, 30), 26);
	let r = inset(right, 5, 5);
	let options = [
		(
			Setting::Climate,
			s.aridity,
			&s.climate_pictures,
			WorldSetup::SPOT_CLIMATE,
		),
		(
			Setting::Temperature,
			if s.temperature == 3 {
				3
			} else {
				2 - s.temperature
			},
			&s.temperature_pictures,
			WorldSetup::SPOT_TEMPERATURE,
		),
		(Setting::Age, s.age, &s.age_pictures, WorldSetup::SPOT_AGE),
	];
	for (i, (k, selected, pictures, _)) in options.iter().enumerate() {
		let area = Rect::sized(
			r.left,
			r.top + r.height() * i as i32 / 3,
			r.width(),
			r.height() / 3,
		);
		let pw = (area.height() * 5 / 3)
			.min(area.width() * 46 / 100)
			.min(area.width() - 130);
		let pic = inset(Rect::sized(area.left, area.top, pw, area.height()), 2, 3);
		preview(
			cx,
			page,
			pic,
			pictures[if *selected == 3 {
				0
			} else {
				*selected as usize
			}]
			.0,
		);
		page.bevel(pic, 0xff4a3921, 0xfffff7b7);
		if page.hit(area, setting(*k)) {
			page.fill(area, 0x77d88427);
		}
		let h = area.height() / 2;
		page.label(
			Rect::sized(pic.right + 5, area.top, area.right - pic.right - 37, h),
			world_label(cx, *k),
			15,
			false,
			UMBER,
			Align::Center,
		);
		page.center(
			Rect::sized(
				pic.right + 5,
				area.top + h - 6,
				area.right - pic.right - 37,
				h,
			),
			climate_name(cx, *k, *selected),
			18,
			INK,
		);
		page.picker_arrow(
			Rect::sized(area.right - 31, area.top, 30, area.height()),
			26,
		);
		if i < 2 {
			page.divider(Rect::sized(area.left, area.bottom - 1, area.width(), 2));
		}
	}
	let bw = w / 2;
	page.button(
		Rect::sized(safe.left, foot, bw, 48),
		&name(cx, l::BACK),
		control(s.back_button.id),
	);
	page.button(
		Rect::sized(safe.right - bw, foot, bw, 48),
		&name(cx, l::CONTINUE_LABEL),
		control(s.ok_button.id),
	);
	let Some(k) = phone.setup.setting else {
		return;
	};
	let close = cmd(Command::Setting(None));
	let title = world_label(cx, k);
	if matches!(k, Setting::Size | Setting::Barbarians) {
		let n = if k == Setting::Size {
			cx.gs.scenario.size_choices() + 1
		} else {
			6
		};
		let list = page.overlay(&title, 437, n * 46 + 60, close);
		let (r, y, h) = page.rows(list, phone.offset, n, 46);
		page.clip = r;
		for i in 0..n {
			let (name, selected, change) = if k == Setting::Barbarians {
				(
					barbarian(i),
					s.barbarian_activity == i,
					Command::World(WorldSetup::SPOT_BARBARIANS + i),
				)
			} else if i == n - 1 {
				(
					name(cx, 0x884),
					s.world_size == WorldSize::RANDOM,
					Command::World(WorldSetup::SPOT_SIZE_RANDOM),
				)
			} else {
				(
					size(cx, i),
					s.world_size == WorldSize::choice(i),
					Command::Size(i),
				)
			};
			page.row(
				Rect::sized(r.left, r.top + i * h - y, r.width(), h),
				&name,
				selected,
				cmd(change),
			);
		}
	} else if k == Setting::Land {
		let area = page.overlay(&title, 696, 468, close);
		let h = (area.height() - 45) / 3;
		let w = area.width() / 3;
		for n in 0..9 {
			let cell = Rect::sized(area.left + n % 3 * w, area.top + n / 3 * h, w, h);
			let pic = Rect::sized(cell.left + 3, cell.top + 2, w - 6, h - 4);
			preview(
				cx,
				page,
				pic,
				s.landmass_pictures[(n % 3 * 3 + n / 3) as usize].0,
			);
			if page.hit(cell, cmd(Command::World(WorldSetup::SPOT_LANDMASS + n))) || n == chosen {
				page.bevel(pic, 0xffffda68, 0xfff4cd67);
				page.bevel(inset(pic, 1, 1), 0xffffda68, 0xfff4cd67);
			}
			let height = if pic.width() < 191 { 32 } else { 22 };
			let banner = Rect::sized(
				pic.left + 2,
				pic.bottom - height - 2,
				pic.width() - 4,
				height,
			);
			if n == chosen {
				let size = (banner.top - pic.top - 3).min(28);
				page.jewel(
					Rect::sized(pic.left + 3, pic.top + 2, size, size),
					true,
					false,
				);
			}
			page.fill(banner, if n == chosen { 0xeed4f3fc } else { 0xeef9efce });
			if height == 32 {
				let (kind, water) = land_labels(cx, n);
				let line = |y| Rect::sized(banner.left, banner.top + y, banner.width(), 16);
				page.center(line(0), kind, 14, INK);
				page.center(line(16), water, 14, INK);
			} else {
				page.center(inset(banner, 2, 0), land_name(cx, n), 14, INK);
			}
		}
		page.tab(
			Rect::sized(area.left, area.bottom - 44, area.width(), 44),
			&name(cx, 0x884),
			chosen == 9,
			cmd(Command::World(WorldSetup::SPOT_LANDMASS_RANDOM)),
		);
	} else if let Some((_, selected, pictures, start)) = options.iter().find(|p| p.0 == k) {
		let area = page.overlay(&title, 756, 277, close);
		let w = area.width() / 3;
		for i in 0..3 {
			let cell = Rect::sized(area.left + i * w, area.top, w, area.height() - 46);
			let pic = Rect::sized(cell.left + 3, cell.top + 4, w - 6, cell.height() - 39);
			preview(cx, page, pic, pictures[i as usize].0);
			let pressed = page.hit(cell, cmd(Command::World(start + i)));
			if i == *selected || pressed {
				page.fill(Rect::sized(cell.left, pic.bottom, w, 32), 0x554088a0);
			}
			page.center(
				Rect::sized(cell.left, pic.bottom, w, 32),
				climate_name(cx, k, i),
				16,
				INK,
			);
		}
		page.tab(
			Rect::sized(area.left, area.bottom - 44, area.width(), 44),
			"Random climate, temperature, and age",
			s.aridity == 3,
			cmd(Command::World(WorldSetup::SPOT_CLIMATE + 3)),
		);
	}
	page.clip = page.device.bounds();
}
fn civ(cx: &UiCx<'_>, k: i32) -> String {
	if k == civilization_count(cx) || k < 0 {
		name(cx, 0x884)
	} else if k == 0 {
		name(cx, 0x354)
	} else {
		text(scenario::civilization(cx.gs, k).name.view())
	}
}

pub(super) enum RuleControl {
	Checkbox,
	Defaults,
	Locked,
}

impl Layout {
	pub(super) fn rule(
		&mut self,
		cx: &UiCx<'_>,
		area: Rect,
		label: &str,
		checked: bool,
		action: Action,
		control: RuleControl,
	) {
		let pressed = self.hit(area, action);
		let (state, color) = if checked {
			(2, 0x01d7)
		} else if pressed {
			(1, 0x5960)
		} else {
			(0, 0)
		};
		let slot = Rect::sized(area.left, area.top, 35, area.height());
		// Default Rules restores a preset. Only the individual rules are
		// independent checkboxes, and scenarios can lock some of them.
		match control {
			RuleControl::Checkbox => {
				self.sprite(cx, centered(slot, 22, 22), cx.ui.check_box_sprites[state])
			}
			RuleControl::Defaults => self.sprite(
				cx,
				centered(slot, 25, 25),
				cx.ui.round_button_sprites[state],
			),
			RuleControl::Locked => (),
		}
		let text = Rect {
			left: slot.right,
			right: area.right - 4,
			..area
		};
		self.label(
			centered(text, text.width(), text.height().min(40)),
			label,
			16,
			true,
			BLACK | civ3_render2d::rgb555_to_rgb(color),
			Align::Left,
		);
	}
}

fn aggression(cx: &UiCx<'_>, k: i32) -> String {
	name(cx, 0x4c0 + k as u32 * 4)
}

pub(super) fn aggression_choices(cx: &UiCx<'_>, id: WindowId) -> (Vec<(String, i32)>, i32) {
	let first = civilization_count(cx) + difficulty_count(cx) + 0x16;
	let choices = (0..5).map(|k| (aggression(cx, k), first + k)).collect();
	(
		choices,
		first + cx.ui.windows.part::<PlayerSetup>(id).aggression,
	)
}

pub(super) fn player(cx: &UiCx<'_>, id: WindowId, phone: &mut Phone, page: &mut Layout) {
	let s = cx.ui.windows.part::<PlayerSetup>(id);
	let safe = page.device.safe;
	let count = civilization_count(cx);
	let diff = difficulty_count(cx);
	let left = (safe.width() * 29 / 100).clamp(155, 242);
	let panel = Rect::sized(safe.left + 3, safe.top + 3, left - 5, safe.height() - 6);
	let body = Rect::sized(
		safe.left + left + 4,
		safe.top + 2,
		safe.width() - left - 7,
		safe.height() - 54,
	);
	let height = (panel.height() - 146).min((panel.width() - 10) * 6 / 5);
	let frame = Rect::sized(
		panel.left + (panel.width() - height * 5 / 6) / 2,
		panel.top + 5,
		height * 5 / 6,
		height,
	);
	ground(page, Some(frame));
	page.views.push(View {
		source: Rect::sized(414, 25, 200, 240),
		target: frame,
	});
	page.hit(frame, choice(count + 1));
	page.bevel(inset(frame, -1, -1), 0xff53402e, 0xffffedb6);
	page.bevel(inset(frame, -2, -2), 0xff322514, 0xff79633d);
	let info = Rect::sized(
		panel.left,
		frame.bottom + 5,
		panel.width(),
		panel.bottom - frame.bottom - 51,
	);
	page.paper(info);
	if page.hit(info, choice(count + 1)) {
		page.fill(inset(info, 3, 3), 0x66e8a034);
	}
	let leader = dialog::clean(&phone.setup.leader);
	let leader = if leader.is_empty() || leader.starts_with("? ?") || leader.contains("??") {
		civ(cx, s.civilization)
	} else {
		leader
	};
	let lines = phone.assets.wrap(&leader, info.width() - 18, 15, true);
	let h = (info.height() - 6) / (lines.len() as i32).max(1);
	for (i, line) in lines.into_iter().enumerate() {
		page.center(
			Rect::sized(
				info.left + 5,
				info.top + 3 + i as i32 * h,
				info.width() - 10,
				h,
			),
			line,
			h.clamp(12, 16),
			INK,
		);
	}
	let desc = if (1..count).contains(&s.civilization) {
		control(s.description_button.id)
	} else {
		Action::None
	};
	page.button(
		Rect::sized(panel.left, panel.bottom - 44, panel.width(), 44),
		&name(cx, l::CIVILOPEDIA),
		desc,
	);
	page.paper(body);
	let b = inset(body, 5, 4);
	let tabs = [
		(0x880, Tab::Civilizations),
		(0x894, Tab::Rivals),
		(0x898, Tab::Rules),
		(0x888, Tab::Difficulty),
	];
	// On the smallest screens let Civilization use the space Rules
	// doesn't need so every tab can use the full setup heading.
	let stops = if b.width() < 430 {
		[0, 36, 56, 72, 100]
	} else {
		[0, 25, 50, 75, 100]
	};
	for (i, (offset, tab)) in tabs.into_iter().enumerate() {
		let x = |k: usize| b.left + stops[k] * b.width() / 100;
		let area = Rect::sized(x(i), b.top, x(i + 1) - x(i), 44);
		page.tab(
			area,
			&name(cx, offset),
			phone.setup.tab == tab,
			cmd(Command::Tab(tab)),
		);
	}
	let foot = body.bottom + 2;
	let bw = (body.width() / 4).min(135);
	page.button(
		Rect::sized(body.left, foot, bw, 48),
		&name(cx, l::BACK),
		control(s.back_button.id),
	);
	page.button(
		Rect::sized(body.right - bw, foot, bw, 48),
		"Start Game",
		control(s.ok_button.id),
	);
	let difficulty = |k: i32| text(scenario::difficulty(cx.gs, k).name.view());
	if (0..diff).contains(&s.difficulty) {
		let r = Rect::sized(body.left + bw + 4, foot, body.width() - 2 * bw - 8, 48);
		page.center(r, difficulty(s.difficulty), 17, INK);
	}
	let mut list = Rect::sized(b.left, b.top + 47, b.width(), b.height() - 47);
	let mut options = Vec::new();
	let mut cols = if list.width() >= 344 { 2 } else { 1 };
	match phone.setup.tab {
		Tab::Civilizations => {
			let available: Vec<_> = (1..count).filter(|&k| may_take(cx, id, k)).collect();
			if available.len() > 1 && may_take(cx, id, count) {
				options.push((civ(cx, count), s.civilization == count, choice(count)));
			}
			for k in available {
				options.push((civ(cx, k), s.civilization == k, choice(k)));
			}
			if list.width() >= 509 {
				cols = 3;
			}
		}
		Tab::Rivals => {
			let mut any = false;
			for i in 0..players(cx) {
				let fixed = fixed(cx, id, i);
				any |= !fixed;
				let k = civ_of(cx, id, i);
				let action = if fixed {
					Action::None
				} else {
					cmd(Command::Rival(i))
				};
				options.push((
					format!("{}.  {}", i + 1, civ(cx, k)),
					k != 0 && k != count,
					action,
				));
			}
			if any {
				page.button(
					Rect::sized(list.left, list.bottom - 44, list.width(), 44),
					&name(cx, 0x8e8),
					choice(diff + count + 0x15),
				);
				list.bottom -= 46;
			}
		}
		Tab::Rules => {
			let base = count + diff + 2;
			let width = list.width() / 2;
			page.divider(Rect::sized(list.left, list.bottom - 47, list.width(), 2));
			if rule_enabled(cx, 18) {
				page.rule(
					cx,
					Rect::sized(list.left, list.bottom - 44, width, 44),
					&name(cx, 0x8e4),
					s.rules == player_setup_all_rules()
						|| s.rules & PLAYER_SETUP_RULE_BITS[18] as u32 != 0,
					choice(base + 18),
					RuleControl::Defaults,
				);
			}
			if dialog::open(cx, s.limits_button.id) {
				page.button(
					Rect::sized(list.right - width, list.bottom - 44, width, 44),
					&name(cx, 0x8c),
					control(s.limits_button.id),
				);
			}
			list.bottom -= 47;
			for i in 0..18 {
				let bit = PLAYER_SETUP_RULE_BITS[i as usize] as u32;
				let enabled = rule_enabled(cx, i);
				let action = if enabled {
					choice(base + i)
				} else {
					Action::None
				};
				options.push((name(cx, 0x89c + i as u32 * 4), s.rules & bit != 0, action));
			}
			if list.width() < 474 {
				cols = 1;
			}
		}
		Tab::Difficulty => {
			cols = 2;
			let own = if has_human_leader(cx) {
				leader_at(cx, cx.gs.scenario.first_human_player).map_or(-2, |l| l.difficulty)
			} else {
				-2
			};
			let n = diff.max(1);
			let band = Rect::sized(list.left, list.top, list.width(), 12);
			page.image(band, PLAYER, 85, 689, 852, 16);
			if (0..diff).contains(&s.difficulty) {
				let x = list.left + list.width() * (s.difficulty * 2 + 1) / (2 * n);
				page.bevel(Rect::sized(x - 7, band.top, 14, 12), INK, INK);
			}
			list.top += 14;
			for k in 0..diff {
				if own != -2 && own != k {
					continue;
				}
				options.push((difficulty(k), s.difficulty == k, choice(count + 2 + k)));
			}
			// Keep the aggression setting visible alongside the difficulty
			// levels, even on a phone that only fits two rows.
			let field = Rect::sized(list.left, list.bottom - 46, list.width(), 46);
			page.dropdown_field(
				field,
				format!("{}  ·  {}", name(cx, 0x4bc), aggression(cx, s.aggression)),
				Picker::Aggression(id),
				true,
			);
			list.bottom = field.top;
		}
	}
	let rows = (options.len() as i32 + cols - 1) / cols;
	let (r, y, h) = page.rows(list, phone.offset, rows, 46);
	let w = r.width() / cols;
	page.clip = r;
	for (i, (caption, selected, a)) in options.iter().enumerate() {
		let i = i as i32;
		let area = Rect::sized(r.left + i % cols * w, r.top + i / cols * h - y, w, h);
		if area.intersect(r).empty() {
			continue;
		}
		if phone.setup.tab == Tab::Rules {
			let control = if *a == Action::None {
				RuleControl::Locked
			} else {
				RuleControl::Checkbox
			};
			page.rule(cx, area, caption, *selected, *a, control);
		} else {
			page.row(area, caption, *selected, *a);
		}
	}
	page.clip = page.device.bounds();
}
