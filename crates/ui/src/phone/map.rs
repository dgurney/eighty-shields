//! The map is live, including battles and the route preview. Read the
//! original HUD's open command slots, art and labels, never a second set
//! of rules for what the selected unit may do.
pub(super) mod guide;

use std::sync::Arc;

use civ3_engine::animation::Animation;
use civ3_engine::flc::Sprite;
use civ3_engine::pcx::Buffer;
use civ3_engine::regions::{UiRect, WindowId};
use civ3_engine::state::EngineState;
use civ3_game::biq::unit_type::UnitPrototype;
use civ3_game::map::Civ3World;
use civ3_game::map::map::city_at;
use civ3_game::net::multiplayer::is_multiplayer;
use civ3_game::state::scenario;
use civ3_game::unit::{Unit, UnitRef};
use civ3_window::{
	Rect,
	phone::{self, View},
};

use crate::animator_state::{ConsoleMessageAt, ConsoleRender};
use crate::controls::BaseButton;
use crate::engine::form::{GraphicWindow, Window};
use crate::engine::window::event_sink::{can_pan_map, scroll_map, set_map_zoom};
use crate::labels::text;
use crate::main::main_screen_mouse::COMMAND_GO_TO;
use crate::main_screen::{CommandButton, Console, GameInterface};
use crate::map::map_renderer::{tile_height, tile_width};
use crate::map_view::MiniMap;
use crate::state::{InterfaceState, UiCx};
use crate::windows::Part;

use super::paint::{
	Align, Art, Assets, BLACK, GOLD, INK, IVORY, MESSAGE_SHADE, Paint, Picture, UMBER, WHITE,
};
use super::pieces::{centered, inset};
use super::{Action, Drag, Layout, Panel, Phone};

const MENU: Art = Art(
	"Art/interface/menuButtons.pcx",
	"Art/interface/menuButtonsAlpha.pcx",
);
const ORDER: Art = Art(
	"Conquests/Art/interface/NormButtons.PCX",
	"Conquests/Art/interface/ButtonAlpha.pcx",
);
const PUSHED: Art = Art(
	"Conquests/Art/interface/highlightedbuttons.PCX",
	"Conquests/Art/interface/ButtonAlpha.pcx",
);
const SHELL: Art = Art(
	"Art/interface/nextturn states color.pcx",
	"Art/interface/nextturn states alpha.pcx",
);
const END_TURN: &str = "End Turn";

#[derive(Default)]
pub(crate) struct Status {
	pub unit: Vec<String>,
	portrait: Option<Arc<Picture>>,
	pub empire: Vec<String>,
	pub turns_left: String,
}

impl Status {
	pub fn clear(&mut self) {
		self.unit.clear();
		self.portrait = None;
		self.empire.clear();
		self.turns_left.clear();
	}

	pub fn capture_unit(
		&mut self,
		es: &EngineState,
		surface: &Buffer,
		sprite: &Sprite,
		area: UiRect,
	) {
		let x = area.left + (area.right - area.left) / 2 - sprite.trimmed_width / 2;
		let y = area.top + (area.bottom - area.top) / 2 - sprite.trimmed_height / 2;
		self.portrait = Picture::unit(es, surface, sprite, x, y).map(Arc::new);
	}
}

impl Phone {
	pub(crate) fn set_unit_icon(cx: &mut UiCx<'_>, unit: UnitRef) {
		if let Some(phone) = &cx.ui.phone {
			let u = &cx.gs.units[unit];
			let icon = phone.assets.unit_icon(cx, u.r#type, u.owner, u.leader_kind);
			cx.ui.phone.as_mut().unwrap().status.portrait = icon.map(Arc::new);
		}
	}
}

// The map draws the label. Only its espionage icon intercepts map input.
pub(crate) struct CityLabel {
	pub x: i32,
	pub y: i32,
	pub bounds: Rect,
	pub city_name: String,
	pub icon: Option<(i32, i32)>,
}

fn projected_rect(view: View, rect: Rect) -> Rect {
	let s = view.source;
	let d = view.target;
	let x = |p: i32| d.left + ((p - s.left) * d.width()).div_euclid(s.width());
	let y = |p: i32| d.top + ((p - s.top) * d.height()).div_euclid(s.height());
	Rect {
		left: x(rect.left),
		top: y(rect.top),
		right: x(rect.right),
		bottom: y(rect.bottom),
	}
	.intersect(d)
}

#[derive(Default)]
pub(super) struct Map {
	zoom: i32,
	offset: (i32, i32),
	edges: Rect,
	unit: Option<(i32, i32, i32)>,
	selection: Selection,
	notices: Vec<NoticePosition>,
	following: bool,
	pub(super) target: Option<(i32, i32)>,
	controls_on_top: bool,
	route: Route,
	order: String,
}

struct NoticePosition {
	slot: ConsoleMessageAt,
	shown_at: u32,
	anchor: (i32, i32),
	area: Rect,
}

#[derive(Default)]
struct Selection {
	unit: Option<UnitRef>,
	portrait: Option<Arc<Picture>>,
	lines: Vec<String>,
	count: usize,
	orders: Vec<Order>,
}

impl Selection {
	fn update(&mut self, cx: &UiCx<'_>, status: &Status) {
		// Taking a village can show a map message between placing the
		// town and removing its settler. The settler has no more orders.
		let Some(selected) = selected_unit(cx).filter(|u| {
			u.animation.status.current_animation != Animation::BUILD
				|| city_at(cx.gs, u.x, u.y).is_none()
		}) else {
			*self = Self::default();
			return;
		};
		let unit = console(cx).current_unit_holder.current_unit;
		// A strike borrows the unit's coordinates to fly its sprite.
		// Even after it lands the HUD can still describe the flight
		// path while the accompanying effect finishes.
		if self.unit == unit
			&& (selected.in_battle_animation != 0
				|| !cx.ui.animator().battle_effects.items.is_empty())
		{
			return;
		}
		self.unit = unit;
		self.portrait.clone_from(&status.portrait);
		self.lines.clone_from(&status.unit);
		self.count = super::stack::count(cx);
		self.orders = orders(cx.ui, hud(cx));
	}
}

#[derive(Clone, Copy, Default, PartialEq)]
enum Route {
	#[default]
	Direct,
	Checking,
	Blocked,
	Path(i32),
}

impl Route {
	fn can_commit(self, c: &Console) -> bool {
		matches!(self, Self::Direct | Self::Path(_))
			&& c.mode != 0
			&& c.goto_shown != 0
			&& c.invalid_target_cursor == 0
	}
}

fn stack_order(g: &GameInterface, index: usize) -> String {
	caption(&text(g.labels[24 + index].view()))
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub(super) enum Command {
	Button(i32),
	Order(i32, u32),
	Select(i32, i32, bool),
	DoubleTap,
	Destination { x: i32, y: i32, go_to: Option<i32> },
	Icon(i32, bool),
	Activate(civ3_game::unit::UnitRef),
	Center,
	FindTarget,
	Locate { x: i32, y: i32, dragging: bool },
	EndTurn,
	Cancel,
	Commit,
	Pan(i32, i32),
	Zoom(i32, i32, i32),
}

struct Order {
	slot: i32,
	icon: i32,
	command: u32,
	name: String,
}

fn orders(ui: &InterfaceState, g: &GameInterface) -> Vec<Order> {
	let mut orders = Vec::new();
	for (i, b) in g.command_buttons.iter().enumerate() {
		let Some(o) = ui.windows.get(b.id) else {
			continue;
		};
		if o.window.style & Window::OPEN_STYLE == 0 {
			continue;
		}
		let Some(cb) = CommandButton::of(&o.class) else {
			continue;
		};
		let tip = BaseButton::of(&o.class)
			.and_then(|b| b.tooltip.as_deref())
			.unwrap_or_else(|| g.command_text(cb.text).view());
		orders.push(Order {
			slot: i as i32,
			icon: cb.text - 6,
			command: cb.command,
			name: if cb.command == UnitPrototype::TELEPORT_ACTION
				&& tip.eq_ignore_ascii_case(b"unused control")
			{
				"Teleport".to_owned()
			} else {
				caption(&text(tip))
			},
		});
	}
	orders.sort_by_key(|o| match o.icon {
		21 => 0,
		4 => 1,
		22 => 2,
		23 => 3,
		25 => 4,
		26 => 5,
		11 | 37 => 6,
		38 => 7,
		39 => 8,
		40 => 9,
		7 | 8 => 10,
		12..=16 | 19 => 11,
		2 => 12,
		1 => 13,
		0 => 14,
		3 => 100,
		_ => 15 + o.icon,
	});
	orders
}

// Parentheses mark key bindings but also enclose job times and conditions.
fn caption(label: &str) -> String {
	let mut label = label.replace('^', " ");
	for unit in ["turns", "turn"] {
		if let Some(i) = label.find(unit)
			&& label[..i].ends_with(|c: char| c.is_ascii_digit())
		{
			label.insert(i, ' ');
		}
	}
	let mut start = 0;
	while let Some(at) = label[start..].find('(') {
		let i = start + at;
		let Some(len) = label[i..].find(')') else {
			break;
		};
		let end = i + len + 1;
		let key = &label[i + 1..end - 1];
		let letter = key.len() == 1 && key.as_bytes()[0].is_ascii_alphabetic();
		if letter
			&& (i == 0
				|| !label[..i].ends_with(' ')
				|| label[end..].starts_with(char::is_alphabetic))
		{
			let key = if label[..i].ends_with(char::is_alphabetic) {
				key.to_ascii_lowercase()
			} else {
				key.to_owned()
			};
			label.replace_range(i..end, &key);
		} else if key.starts_with("Shift-")
			|| key.starts_with("Ctrl-")
			|| matches!(key, "Spacebar" | "X, J")
			|| letter
		{
			label.replace_range(i..end, "");
		} else {
			start = end;
		}
	}
	let name = label
		.split_whitespace()
		.collect::<Vec<_>>()
		.join(" ")
		.replace(" :", ":");
	// The Civilopedia spells out the task behind abbreviated
	// tooltips. Leave a scenario's replacement orders alone.
	match name.as_str() {
		"Wait" => "Wait (until end of turn)".to_owned(),
		"Hold: Skip turn" => "Hold: Skip this unit’s turn".to_owned(),
		"Colony to" => "Build Road Then Colony".to_owned(),
		"Automate: Build Trade" => "Automate: Build Trade Network".to_owned(),
		"Road to" => "Road to: Select destination".to_owned(),
		"Rail to" => "Rail to: Select destination".to_owned(),
		"Sentry (Enemy only)" => "Sentry (Until Enemy Contact)".to_owned(),
		"Automate: No Altering/This City Only" => {
			"Automate: No Altering / This City Only".to_owned()
		}
		_ => name,
	}
}

impl Order {
	// Omit only the next step and worker job time on the map. A sentry
	// condition or the task after "Automate" is part of the order.
	fn action(&self) -> &str {
		match self.name.as_str() {
			"Hold: Skip this unit’s turn" => return "Skip unit’s turn",
			"Wait (until end of turn)" => return "Wait",
			_ => {}
		}
		if let Some((action, hint)) = self.name.split_once(": ")
			&& matches!(
				hint,
				"Select destination"
					| "Select a target"
					| "Choose new airbase"
					| "Select a landing zone"
					| "Choose a target"
					| "Pick a recon zone"
					| "Control the skies"
					| "Choose a new base"
					| "Pick an enemy city"
			) {
			return action;
		}
		if let Some((job, time)) = self.name.rsplit_once(" (")
			&& let Some((n, unit)) = time.split_once(' ')
			&& matches!(unit, "turns)" | "turn)")
			&& n.parse::<u32>().is_ok()
		{
			return job;
		}
		&self.name
	}

	fn icon(&self, page: &mut Layout, area: Rect, icon: Rect, full: bool) -> bool {
		let pressed = page.hit(area, Action::Map(Command::Order(self.slot, self.command)));
		if full && pressed {
			page.fill(area, 0x88daa34a);
		}
		let art = if pressed { PUSHED } else { ORDER };
		page.image(icon, art, self.icon % 8 * 32, self.icon / 8 * 32, 32, 32);
		pressed
	}

	fn draw(&self, page: &mut Layout, assets: &mut Assets, area: Rect) {
		let icon = centered(Rect::sized(area.left, area.top, 48, area.height()), 40, 40);
		self.icon(page, area, icon, true);
		let label = Rect::sized(area.left + 51, area.top, area.width() - 56, area.height());
		if let Some((first, second)) = self
			.name
			.split_once(": ")
			.or_else(|| self.name.strip_suffix(')')?.split_once(" ("))
		{
			// A mission title or a condition can need two lines by
			// itself. Leave room for the other half of the command.
			let h = if assets.measure(first, 12, true) > label.width() {
				32
			} else if assets.measure(second, 12, false) > label.width() {
				label.height() - 32
			} else {
				label.height() / 2
			};
			page.label(
				Rect {
					bottom: label.top + h,
					..label
				},
				first,
				15,
				true,
				INK,
				Align::Left,
			);
			page.label(
				Rect {
					top: label.top + h,
					..label
				},
				second,
				14,
				false,
				UMBER,
				Align::Left,
			);
		} else {
			page.label(label, &self.name, 15, true, INK, Align::Left);
		}
	}
}

fn quick_icon(area: Rect, lines: i32) -> Rect {
	let side = if lines == 1 { 43 } else { 35 };
	Rect::sized(
		(area.left + area.right - side) / 2,
		area.top + 6 - 4 * (lines - 1),
		side,
		side,
	)
}

fn quick_label(area: Rect, lines: i32) -> Rect {
	let h = if lines == 1 { 19 } else { 32 };
	Rect::sized(area.left + 3, area.bottom - h, area.width() - 6, h)
}

// Share the space with the unit scroll. Prefer a single line when it fits,
// then wrap whole words. Keep any longer command in the Orders list.
fn quick_widths(assets: &mut Assets, orders: &[Order], room: i32) -> Vec<i32> {
	let mut widths = Vec::new();
	let mut used = 55;
	for order in orders.iter().take(6).take_while(|o| o.icon != 3) {
		let width = (assets.two_line_width(order.action(), 12, true) + 6).max(55);
		used += width;
		if used > room {
			break;
		}
		widths.push(width);
	}
	widths.push(55);
	widths
}

fn quick_bar(
	assets: &mut Assets,
	page: &mut Layout,
	area: Rect,
	orders: &[Order],
	mut widths: Vec<i32>,
) {
	let count = widths.len() as i32;
	let mut lines = 1;
	let single: Vec<_> = orders
		.iter()
		.take(widths.len() - 1)
		.map(|o| (assets.measure(o.action(), 12, true) + 6).max(49))
		.chain([55])
		.collect();
	if single.iter().sum::<i32>() <= area.width() {
		widths = single;
	} else {
		lines = 2;
	}
	let minimum = widths.iter().sum::<i32>();
	let extra = (area.width() - minimum).min(count * 18);
	let mut x = area.left + (area.width() - minimum - extra) / 2;
	for (i, w) in widths.into_iter().enumerate() {
		let width = w + extra / count + i32::from((i as i32) < extra % count);
		let cell = Rect::sized(x, area.top, width, area.height());
		x += width;
		if i as i32 + 1 != count {
			let order = &orders[i];
			let pressed = order.icon(page, cell, quick_icon(cell, lines), false);
			page.shadow(
				quick_label(cell, lines),
				order.action(),
				14,
				if pressed { GOLD } else { WHITE },
				Align::Center,
			);
		} else {
			let pressed = page.hit(cell, Action::Panel(Panel::Orders));
			let icon = quick_icon(cell, lines);
			page.image(
				icon,
				if pressed { PUSHED } else { ORDER },
				7 * 32,
				7 * 32,
				32,
				32,
			);
			page.center(icon, "•••", 16, INK);
			page.shadow(quick_label(cell, lines), "Orders", 14, IVORY, Align::Center);
		}
	}
}

fn console<'a>(cx: &'a UiCx<'_>) -> &'a Console {
	cx.ui.windows.part(cx.ui.console.id)
}

#[derive(Clone, Copy)]
pub(crate) enum MapUpdate {
	// A cursor change can drain paints between terrain and units.
	// Stopping timers during dialog construction can likewise
	// repaint the map between an order and its confirmation.
	Deferred,
	Refresh,
	Follow(UnitRef),
}

// A synchronous animation call can pump more events, including another
// animation. Its reason for drawing belongs to this call only.
pub(crate) fn with_map_update<R>(
	cx: &mut UiCx<'_>,
	update: MapUpdate,
	draw: impl FnOnce(&mut UiCx<'_>) -> R,
) -> R {
	let previous = cx
		.ui
		.phone
		.as_mut()
		.and_then(|p| p.map_update.replace(update));
	let result = draw(cx);
	if let Some(phone) = &mut cx.ui.phone {
		phone.map_update = previous;
	}
	result
}

// The turn loop pumps messages after a unit runs out of moves and
// between clearing and replacing the selection. Only a game frame
// can confirm that no unit is left and show the end-turn button.
pub(super) fn commands_ready(cx: &UiCx<'_>) -> bool {
	let screen = console(cx);
	if screen.turn_waiting == 0 {
		return true;
	}
	match screen.current_unit_holder.current_unit {
		Some(unit) => Unit::can_move(cx.gs, unit),
		None => cx
			.ui
			.phone
			.as_ref()
			.is_none_or(|p| !p.is_map() || p.map.unit.is_none()),
	}
}

pub(super) fn ready(cx: &UiCx<'_>) -> bool {
	// Only the offline turn loop clears the loading flag. In a
	// network game the opening steps synchronize the players before
	// the first selection, including when resuming a saved game.
	let started = if is_multiplayer(cx.gs) {
		cx.gs.mp_peer.started()
	} else {
		console(cx).loading == 0
	};
	// The console outlives the game. A closing menu can pump a
	// repaint before handing its choice to the caller, and city
	// management restores the normal map after hiding its window.
	started
		&& cx.gs.quit_game == 0
		&& cx.ui.menu_open.is_none()
		&& cx.gs.scenario.map.renderer.city.is_none()
		&& cx.ui.animator().map_redraw == 0
		&& !matches!(
			cx.ui.phone.as_ref().and_then(|p| p.map_update),
			Some(MapUpdate::Deferred)
		)
}

pub(super) fn can_present(cx: &UiCx<'_>, queued: bool) -> bool {
	let phone = cx.ui.phone.as_deref();
	let update = phone.and_then(|p| p.map_update);
	let active = phone.filter(|p| p.is_map()).and_then(|p| p.layout.as_ref());
	// Clearing a stack's orders can visit a different tile for each
	// unit. Refresh poses in the current view without moving the camera
	// until the next action or the return to player control.
	if matches!(update, Some(MapUpdate::Refresh)) {
		let c = console(cx);
		return active.is_some_and(|p| p.map_scroll == (c.scroll_x, c.scroll_y))
			&& commands_ready(cx);
	}
	if active.is_some() {
		return !queued || commands_ready(cx);
	}
	// Closing a dialog invalidates the desktop even when another
	// dialog follows. Only restore the map from a queued paint if
	// it is taking input. The animator presents its own frames.
	if queued {
		return cx.ui.engine_pump_mask == 0 && console(cx).turn_waiting != 0 && commands_ready(cx);
	}
	// A move can reach its destination in the first update after a
	// modal wait. Updating a unit at rest doesn't start a new scene.
	!matches!(update, Some(MapUpdate::Follow(unit)) if cx.gs.units[unit].animation.status.is_done())
}

fn hud<'a>(cx: &'a UiCx<'_>) -> &'a GameInterface {
	cx.ui.windows.part(cx.ui.game_interface())
}

fn selected_unit<'a>(cx: &'a UiCx<'_>) -> Option<&'a Unit> {
	cx.gs
		.units
		.get(console(cx).current_unit_holder.current_unit?)
}

fn active_unit(cx: &UiCx<'_>) -> Option<(i32, i32, i32)> {
	selected_unit(cx).map(|u| (u.id, u.x, u.y))
}

pub(super) fn project(cx: &UiCx<'_>, x: i32, y: i32) -> (i32, i32) {
	let c = console(cx);
	let m = &cx.gs.scenario.map;
	let project = |tile: i32, half: i32, scroll: i32, limit: i32, wrap: bool, size: i32| {
		let p = (tile + 1) * half - scroll;
		if wrap {
			let range = limit * half;
			(p - size / 2 + range / 2).rem_euclid(range) + size / 2 - range / 2
		} else if p == size && tile == limit - 1 {
			// A centre exactly on the bottom or right boundary still
			// belongs to this tile one pixel inside the framebuffer.
			size - 1
		} else {
			p
		}
	};
	(
		project(
			x,
			tile_width(cx.gs) / 2,
			c.scroll_x,
			m.width,
			m.wrap_flags & Civ3World::WRAPS_X != 0,
			phone::GAME.width as i32,
		),
		project(
			y,
			tile_height(cx.gs) / 2,
			c.scroll_y,
			m.height,
			m.wrap_flags & Civ3World::WRAPS_Y != 0,
			phone::GAME.height as i32,
		),
	)
}

// An explicit map destination (for instance locating an army in F3)
// takes precedence over following the unit that still has the move.
pub(crate) fn centered_on(cx: &mut UiCx<'_>, x: i32, y: i32) {
	if cx.ui.phone.is_none() || cx.gs.no_game_running != 0 {
		return;
	}
	let unit = active_unit(cx);
	let (sx, sy) = project(cx, x, y);
	let state = &mut cx.ui.phone.as_mut().unwrap().map;
	state.unit = unit;
	state.following = unit.is_some_and(|(_, a, b)| a == x && b == y);
	state.offset = (
		sx - phone::GAME.width as i32 / 2,
		sy - phone::GAME.height as i32 / 2,
	);
}

impl Map {
	// Three intermediate levels per doubling. Above the overview
	// use the game's full-size tiles, below it use its half-size art.
	fn scale(zoom: i32) -> f32 {
		1.1 * (zoom as f32 / 3.).exp2()
	}

	fn coarse(&self) -> bool {
		self.zoom < -1
	}

	// At a non-wrapping edge the native camera stops with half of
	// the last tile visible. Let the player pull it out from under
	// the controls without scrolling the renderer off its map.
	fn margins(cx: &UiCx<'_>, device: phone::Device) -> Rect {
		let map = &cx.gs.scenario.map;
		let screen = console(cx);
		let safe = device.safe;
		let hw = tile_width(cx.gs) / 2;
		let hh = tile_height(cx.gs) / 2;
		let bounds = phone::GAME.rect();
		let mut r = device.bounds();
		if map.wrap_flags & Civ3World::WRAPS_X == 0 {
			if screen.scroll_x <= hw {
				r.left = safe.left + 28;
			}
			if screen.scroll_x + bounds.width() >= hw * map.width {
				r.right = safe.right - 28;
			}
		}
		if map.wrap_flags & Civ3World::WRAPS_Y == 0 {
			if screen.scroll_y <= hh {
				r.top = safe.top + 86;
			}
			if screen.scroll_y + bounds.height() >= hh * map.height {
				r.bottom = safe.bottom - 104;
			}
		}
		r
	}

	fn frame(&self, area: Rect) -> Rect {
		let scale = Self::scale(self.zoom) * if self.coarse() { 2. } else { 1. };
		let scale = scale
			.max(area.width() as f32 / phone::GAME.width as f32)
			.max(area.height() as f32 / phone::GAME.height as f32);
		let w = (area.width() as f32 / scale).round() as i32;
		let h = (area.height() as f32 / scale).round() as i32;
		let bounds = phone::GAME.rect();
		let left = (bounds.width() - w) / 2;
		let top = (bounds.height() - h) / 2;
		let edges = self.edges.intersect(area);
		let r = if edges.empty() { area } else { edges };
		let x = (left + self.offset.0).clamp(
			-r.left * w / area.width(),
			bounds.width() - r.right * w / area.width(),
		);
		let y = (top + self.offset.1).clamp(
			-r.top * h / area.height(),
			bounds.height() - r.bottom * h / area.height(),
		);
		Rect::sized(x, y, w, h)
	}

	pub(super) fn view(&self, area: Rect) -> View {
		let frame = self.frame(area);
		let source = frame.intersect(phone::GAME.rect());
		let x = |p: i32| {
			area.left + ((p - frame.left) * area.width() + frame.width() / 2) / frame.width()
		};
		let y = |p: i32| {
			area.top + ((p - frame.top) * area.height() + frame.height() / 2) / frame.height()
		};
		let target = Rect {
			left: x(source.left),
			top: y(source.top),
			right: x(source.right),
			bottom: y(source.bottom),
		};
		View { source, target }
	}

	fn follow(&mut self, cx: &UiCx<'_>, area: Rect) {
		if self.coarse() != (cx.gs.scenario.map_zoomed != 0) {
			self.zoom = if self.coarse() { 0 } else { -3 };
		}
		// During a strike the unit's coordinates are the start of
		// its flight, which can be outside the visible map. Keep
		// the action in view as its sprite flies over the target.
		if selected_unit(cx).is_some_and(|u| u.in_battle_animation != 0) {
			return;
		}
		let unit = active_unit(cx);
		if self.unit != unit {
			self.unit = unit;
			self.target = None;
			self.following = true;
		}
		if !self.following {
			return;
		}
		self.offset = (0, 0);
		if let Some((_, x, y)) = unit {
			let (sx, sy) = project(cx, x, y);
			let r = self.view(area).source;
			if !super::contains(inset(r, r.width() / 5, r.height() / 4), sx, sy) {
				let bounds = phone::GAME.rect();
				self.offset = (sx - bounds.width() / 2, sy - bounds.height() / 2);
			}
		}
	}
}

fn snapshot(cx: &UiCx<'_>, page: &mut Layout, source: Rect, area: Rect) {
	let window = cx.ui.windows.part::<GraphicWindow>(cx.ui.game_interface());
	if let Some(buffer) = window
		.surface
		.jgl_buffer
		.and_then(|b| cx.es.jgl_state.surfaces.get(b))
		&& let Some(pic) = Picture::capture(buffer, source)
	{
		page.paint(area, Paint::Snapshot(pic.into()));
	}
}

// Project the live camera onto the navigator after scaling its art.
// Drawing the neighbouring copies also handles a box crossing either seam.
fn sight(cx: &UiCx<'_>, page: &mut Layout, source: Rect, target: Rect, visible: Rect) {
	let nav = &hud(cx).navigator;
	let screen = console(cx);
	let map = &cx.gs.scenario.map;
	let world = (
		map.width * tile_width(cx.gs) / 2,
		map.height * tile_height(cx.gs) / 2,
	);
	if nav.width <= 0 || nav.height <= 0 || world.0 <= 0 || world.1 <= 0 {
		return;
	}
	let map_rect = Rect::sized(
		target.left + (nav.place[0] - source.left) * target.width() / source.width(),
		target.top + (nav.place[1] - source.top) * target.height() / source.height(),
		nav.width * target.width() / source.width(),
		nav.height * target.height() / source.height(),
	);
	let r = Rect::sized(
		map_rect.left
			+ (screen.scroll_x + visible.left - tile_width(cx.gs) / 2) * map_rect.width() / world.0,
		map_rect.top
			+ (screen.scroll_y + visible.top - tile_height(cx.gs) / 2) * map_rect.height()
				/ world.1,
		(visible.width() * map_rect.width() / world.0).max(3),
		(visible.height() * map_rect.height() / world.1).max(3),
	);
	let clip = page.clip;
	page.clip = clip.intersect(map_rect).intersect(target);
	let copies = |flag| {
		if map.wrap_flags & flag != 0 {
			-1..=1
		} else {
			0..=0
		}
	};
	for i in copies(Civ3World::WRAPS_X) {
		for j in copies(Civ3World::WRAPS_Y) {
			let box_ = Rect::sized(
				r.left + i * map_rect.width(),
				r.top + j * map_rect.height(),
				r.width(),
				r.height(),
			);
			if box_.intersect(page.clip).empty() {
				continue;
			}
			page.bevel(inset(box_, -1, -1), 0x8c000000, 0x8c000000);
			page.bevel(box_, WHITE, WHITE);
		}
	}
	page.clip = clip;
}

fn minimap(cx: &UiCx<'_>, page: &mut Layout, area: Rect, large: bool) {
	if let Some(view) = draw_minimap(cx, page, area, large, page.views[0].source) {
		page.hit(
			if large { view.target } else { area },
			Action::Navigator(view),
		);
	}
}

fn draw_minimap(
	cx: &UiCx<'_>,
	page: &mut Layout,
	area: Rect,
	large: bool,
	visible: Rect,
) -> Option<View> {
	let r = hud(cx).navigator_rect;
	let source = Rect::sized(r[0], r[1], r[2] - r[0], r[3] - r[1]);
	if source.empty() {
		return None;
	}
	let target = inset(area, if large { 17 } else { 12 }, 7);
	let art = Art(
		"Art/interface/box left color.pcx",
		"Art/interface/box left alpha.pcx",
	);
	page.image(area, art, 0, 0, 280, 130);
	snapshot(cx, page, source, target);
	sight(cx, page, source, target, visible);
	Some(View { source, target })
}

// Frame the start tile in the space the introduction leaves visible.
// Only move this crop. Closing the popup restores the player's camera.
pub(super) fn introduction(cx: &UiCx<'_>, phone: &mut Phone, page: &mut Layout, frame: Rect) {
	let d = page.device;
	let safe = d.safe;
	let view = phone.map.view(d.bounds());
	let left = frame.left - safe.left;
	let below = safe.bottom - frame.bottom;
	let game = phone::GAME.rect();
	let (source, target) = if frame.top - safe.top < below {
		// Show the start tile and its neighbours at up to native size.
		// The initial unit is drawn upwards from the centre of its tile.
		let w = (game.width() * below / 94).clamp(d.width.min(game.width()), game.width());
		let h = game.height() * w / game.width();
		let (dx, dy) = phone.map.offset;
		let centre = (frame.bottom + safe.bottom) / 2 + h / 64;
		let x = (d.width - w) / 2 - dx * w / game.width();
		let y = centre - h / 2 - dy * h / game.height();
		(game, Rect::sized(x, y, w, h))
	} else {
		(view.source, view.target)
	};
	if phone.backdrop.as_ref().is_none_or(|b| b.area != target) {
		phone.backdrop = Picture::map(cx, source).map(|image| super::Backdrop {
			area: target,
			image: image.into(),
		});
	}
	page.fill(d.bounds(), BLACK);
	if let Some(background) = &phone.backdrop {
		page.paint(background.area, Paint::Snapshot(background.image.clone()));
	}
	if hud(cx).open == 0 {
		return;
	}
	let span = if frame.top - safe.top >= 42 {
		37
	} else {
		(left / 3).min(37)
	};
	if span >= 15 {
		for i in 0..3 {
			let icon = Rect::sized(safe.left + i * span, safe.top + 10, span - 2, span - 3);
			page.image(icon, MENU, i * 37, 0, 33, 31);
		}
	}
	// The popup can cover a whole corner on a short screen. Keep
	// the navigator and status scroll intact wherever they're exposed.
	let width = (safe.width() / 5)
		.clamp(104, 162)
		.min(left.max(below * 2) - 4);
	if width >= 80 {
		let area = Rect::sized(safe.left, safe.bottom - width / 2, width, width / 2);
		draw_minimap(cx, page, area, false, view.source);
	}
	if below < 48 {
		return;
	}
	let height = (below - 4).min(78);
	let size = if height < 62 { 11 } else { 12 };
	let lines = phone.status.empire.iter().take(2);
	let w = lines
		.clone()
		.map(|s| phone.assets.measure(s, size, false) + 44)
		.max()
		.unwrap_or(0)
		.clamp(182, safe.width() / 2 - 22);
	let area = Rect::sized(safe.right - w, safe.bottom - height, w, height);
	let paper = page.scroll(area);
	let y = if height >= 62 {
		page.image(
			Rect::sized(area.left - 3, area.top - 4, 39, 23),
			SHELL,
			0,
			0,
			47,
			28,
		);
		if let Some(label) = phone.status.unit.first() {
			let line = Rect::sized(paper.left, area.top + 8, paper.width(), 15);
			page.label(line, label, 12, false, BLACK, Align::Right);
		}
		area.bottom - 39
	} else {
		(area.top + area.bottom - 30) / 2
	};
	for (i, label) in lines.enumerate() {
		let row = Rect::sized(paper.left, y + 15 * i as i32, paper.width(), 15);
		page.label(row, label, size, false, BLACK, Align::Center);
	}
}

pub(super) fn empire_width(cx: &UiCx<'_>, safe: Rect) -> i32 {
	let mp = is_multiplayer(cx.gs) || cx.gs.game.is_offline_mp != 0;
	let warming = if (1..=3).contains(&cx.gs.game.warming_level) {
		34
	} else {
		0
	};
	(286 + warming).min(safe.width() - if mp { 264 } else { 148 })
}

fn empire(cx: &UiCx<'_>, phone: &mut Phone, page: &mut Layout) {
	let safe = page.device.safe;
	let g = hud(cx);
	let width = empire_width(cx, safe);
	let warming = cx.gs.game.warming_level;
	let sun = (1..=3).contains(&warming);
	let room = width - 38 - if sun { 34 } else { 0 };
	let lines = &phone.status.empire;
	let amount = lines
		.get(1)
		.or_else(|| lines.first())
		.map_or("", String::as_str);
	let tech = lines
		.get(2)
		.map(|s| if s.is_empty() { &lines[0] } else { s });
	let tech = tech.map(|s| s.replace(" -- ", " · ")).unwrap_or_default();
	let mut balance = amount.to_owned();
	if phone.assets.measure(amount, 12, true) > room {
		balance = amount.replace(" per turn", "/turn").replace("   ", " · ");
	}
	// A scenario may date each turn by month. Leave the income and
	// research estimates visible even with a long date or a Golden Age.
	let split = amount
		.split_once("   ")
		.filter(|_| phone.assets.measure(&balance, 12, true) > room);
	let first = if split.is_some() { 32 } else { 18 };
	let second = if phone.assets.measure(&tech, 12, false) > room {
		32
	} else {
		18
	};
	let box_ = Rect::sized(safe.right - width, safe.top + 1, width, first + second + 19);
	page.scroll(box_);
	if page.hit(box_, Action::Panel(Panel::Empire)) {
		page.fill(inset(box_, 17, 9), 0x66cc9033);
	}
	let mut box_ = box_;
	if sun {
		let sun = g.image(GameInterface::GLOBAL_WARMING_IMAGES + warming as u32 - 1);
		page.sprite(cx, Rect::sized(box_.left + 17, box_.top + 10, 34, 34), sun);
		box_.left += 34;
	}
	let line = Rect::sized(box_.left + 19, box_.top + 9, room, first);
	if let Some((date, treasury)) = split {
		page.center(
			Rect {
				bottom: line.top + 16,
				..line
			},
			date,
			14,
			INK,
		);
		let mut gold = treasury.to_owned();
		if phone.assets.measure(&gold, 12, true) > room {
			gold = gold.replace(" per turn", "/turn");
		}
		page.center(
			Rect {
				top: line.top + 16,
				..line
			},
			gold,
			14,
			INK,
		);
	} else {
		page.center(line, balance, 15, INK);
	}
	page.label(
		Rect::sized(box_.left + 19, box_.top + 9 + first, room, second),
		tech,
		14,
		false,
		UMBER,
		Align::Center,
	);
	for (i, id) in [
		g.menu_button.id,
		g.civilopedia_button.id,
		g.advisors_button.id,
	]
	.into_iter()
	.enumerate()
	{
		if cx.ui.windows.window(id).style & Window::OPEN_STYLE == 0 {
			continue;
		}
		let r = Rect::sized(safe.left + i as i32 * 48, safe.top + 3, 48, 48);
		let pressed = page.hit(r, Action::Map(Command::Button(7 + i as i32)));
		page.image(
			centered(r, 43, 41),
			MENU,
			i as i32 * 37,
			if pressed { 120 } else { 0 },
			33,
			31,
		);
	}
}

// The desktop draws all styles in a map report with one font. Its
// text renderer consumes style marks and draws a doubled mark once.
fn report_text(bytes: &[u8]) -> String {
	super::prose::plain(&text(bytes))
}

// The animator owns the messages and their lifetimes. Anchor them
// over the same tiles, clamped to the smaller portion actually shown.
fn notices(cx: &UiCx<'_>, page: &mut Layout, phone: &mut Phone, view: View, strip: Option<Rect>) {
	let screen = console(cx);
	let render = &screen.render;
	let safe = page.device.safe;
	let s = view.source;
	let d = view.target;
	let assets = &mut phone.assets;
	let mut previous = std::mem::take(&mut phone.map.notices);
	if render.message_count == 0 {
		return;
	}
	let point = |(x, y): (i32, i32)| {
		(
			d.left + (x - s.left) * d.width() / s.width(),
			d.top + (y - s.top) * d.height() / s.height(),
		)
	};
	let mut occupied = Vec::new();
	let mut labels = Vec::new();
	let mut pieces = Vec::new();
	let tile = tile_height(cx.gs) * d.height() / s.height();
	// An ambush is announced over the attacker's starting tile.
	// Reserve both tiles and the approach between them throughout combat.
	let battle = &cx.gs.scenario.battle_manager;
	let fight = (render.battle_shown & 1 != 0
		&& battle.attacker.is_some()
		&& battle.defender.is_some())
	.then(|| {
		let unit = |x, y| {
			let (x, y) = point(project(cx, x, y));
			Rect::sized(x - tile, y - tile, 2 * tile, tile + tile / 3)
		};
		unit(battle.attacker_x, battle.attacker_y).union(unit(battle.defender_x, battle.defender_y))
	});
	// A raid on a civilian or a passing shot can happen outside a
	// battle. Use the animator's visible units and stable tile positions
	// so a changing pose doesn't move the notice.
	for &k in render.timers[..render.timer_count as usize]
		.iter()
		.flatten()
	{
		let u = &cx.gs.units[k];
		if u.animation.visible != 0 {
			let (x, y) = point(project(cx, u.x, u.y));
			let area = Rect::sized(x - tile / 2, y - tile * 3 / 4, tile, tile);
			if !area.intersect(safe).empty() {
				pieces.push(area);
			}
		}
	}
	for label in &phone.city_labels {
		let r = projected_rect(view, label.bounds).intersect(safe);
		if !r.empty() {
			labels.push(r);
			let (x, y) = point((label.x, label.y));
			pieces.push(Rect::sized(x - tile, y - tile * 3 / 4, tile * 2, tile));
		}
	}
	occupied.extend(strip);
	let log = is_multiplayer(cx.gs).then(|| hud(cx));
	let messages = &render.messages[..render.message_count as usize];
	// Reserve the places of other live notices before making room for
	// a new one. A reused slot or a moving camera needs a new position.
	previous.retain(|p| {
		let m = &screen.console_messages[p.slot.0 as usize];
		m.shown != 0
			&& m.on_screen != 0
			&& m.shown_at == p.shown_at
			&& messages.contains(&Some(p.slot))
			&& point(project(cx, m.x, m.y)) == p.anchor
	});
	for (index, entry) in messages.iter().enumerate().rev() {
		let Some(k) = entry else { continue };
		// Expiring a message shifts the queue but leaves the later
		// indices intact. A reused slot may still have an old entry.
		if messages[index + 1..].contains(entry) {
			continue;
		}
		let m = &screen.console_messages[k.0 as usize];
		let prior = previous
			.iter()
			.position(|p| p.slot == *k)
			.map(|i| previous.swap_remove(i));
		if m.shown == 0 || m.on_screen == 0 || m.text.is_empty() {
			continue;
		}
		// A report that has reached Messages stays there when new
		// results arrive. Bringing it back over the map would show
		// the same event again each time the preview changes.
		if log.is_some_and(|g| super::players::has_report(g, m.text.view())) {
			continue;
		}
		let (x, y) = point(project(cx, m.x, m.y));
		let message = report_text(m.text.view());
		let width = (assets.measure(&message, 15, false) + 24).min(safe.width());
		let lines = assets.wrap(&message, width - 22, 15, false);
		let height = lines.len() as i32 * 18 + 10;
		let left = (x - width / 2).clamp(safe.left, safe.right - width);
		let low = safe.top + 56;
		let high = safe.bottom - 77 - height;
		let above = y - height - 50;
		let below = y + 22;
		// Prefer a lower position for the second message on a tile.
		// Keep its chosen position when the first expires.
		let preferred = if let Some(position) = prior {
			position.area.top
		} else if m.lowered == 0 && y >= low + height + 23 {
			above
		} else {
			below
		};
		// Try both sides of the event and the gaps between notices
		// and city names. Never discard an event just to avoid a label.
		let gaps = occupied
			.iter()
			.chain(previous.iter().map(|p| &p.area))
			.chain(&labels)
			.chain(
				pieces
					.iter()
					.filter(|r| r.right > left && r.left < left + width),
			)
			.chain(&fight)
			.flat_map(|r| [r.top - 3 - height, r.bottom + 3]);
		let Some(rect) = [preferred, below, above, low, high]
			.into_iter()
			.chain(gaps)
			.filter(|&y| y >= low && y <= high)
			.map(|y| Rect::sized(left, y, width, height))
			.filter(|r| occupied.iter().all(|other| r.intersect(*other).empty()))
			.min_by_key(|r| {
				let overlap: i32 = labels
					.iter()
					.map(|label| {
						let shared = r.intersect(*label);
						shared.width() * shared.height()
					})
					.sum();
				(
					fight.map_or(0, |area| r.intersect(area).height()),
					overlap,
					previous.iter().any(|p| !r.intersect(p.area).empty()),
					r.bottom > y - 40 && r.top < y + 16,
					pieces.iter().any(|piece| !r.intersect(*piece).empty()),
					r.top.abs_diff(preferred),
				)
			})
		else {
			continue;
		};
		let top = rect.top;
		occupied.push(rect);
		phone.map.notices.push(NoticePosition {
			slot: *k,
			shown_at: m.shown_at,
			anchor: (x, y),
			area: rect,
		});
		// Leave room between notices without shading the gaps.
		page.fill(inset(rect, 10, 5), MESSAGE_SHADE);
		for (i, line) in lines.iter().enumerate() {
			page.label(
				Rect::sized(left + 11, top + 5 + i as i32 * 18, width - 22, 18),
				line,
				15,
				false,
				0xff000000 | civ3_render2d::rgb555_to_rgb(m.color as u16),
				Align::Center,
			);
		}
	}
}

fn unit(
	cx: &UiCx<'_>,
	phone: &mut Phone,
	page: &mut Layout,
	mut area: Rect,
	max_width: i32,
) -> i32 {
	let g = hud(cx);
	if phone.map.selection.unit.is_none() {
		const WIDTH: i32 = 47;
		const HEIGHT: i32 = 28;
		const GAP: i32 = 10;
		let paper = page.scroll(area);
		let waiting = g.end_turn_prompt_active != 0
			&& phone.players.can_end(cx, console(cx).turn_waiting != 0);
		// The game's prompt alternates orange and blue independently of touch.
		let (label, state, action) = if waiting {
			(
				END_TURN.into(),
				g.end_turn_picture,
				Action::Map(Command::EndTurn),
			)
		} else {
			(super::label(cx, 0x358), 0, Action::None)
		};
		if page.hit(area, action) {
			page.fill(paper, 0x55cc9734);
		}
		// Keep the shell in place when the longer waiting message wraps.
		let width = WIDTH + GAP + phone.assets.measure(END_TURN, 17, true);
		let mut content = centered(paper, width.min(paper.width()), 40);
		let shell = Rect::sized(
			content.left,
			(content.top + content.bottom - HEIGHT) / 2,
			WIDTH,
			HEIGHT,
		);
		page.image(shell, SHELL, state * WIDTH, 0, WIDTH, HEIGHT);
		content.left = shell.right + GAP;
		page.center(content, label, 17, INK);
		return area.width();
	}
	let lines = &phone.map.selection.lines;
	let (name, rank) = match lines.as_slice() {
		[name, rank, _, _] => (name.as_str(), Some(rank.as_str())),
		[name, ..] if let Some((kind, origin)) = name.rsplit_once(" (") => {
			(kind, Some(origin.trim_end_matches(')')))
		}
		[name, ..] => (name.as_str(), None),
		_ => return area.width(),
	};
	let [.., strength, terrain] = lines.as_slice() else {
		return area.width();
	};
	let labels = [
		(name, if rank.is_none() { 16 } else { 15 }, true, INK),
		(rank.unwrap_or(""), 13, false, UMBER),
		(strength.as_str(), 14, true, UMBER),
		(terrain.as_str(), 14, false, INK),
	];
	// Names chosen by the player may need two lines. Use the slack
	// beside the orders first. Never drop a quick order to fit a name.
	let widths = labels.map(|(s, _, bold, _)| phone.assets.measure(s, 12, bold));
	let widest = widths.into_iter().max().unwrap();
	area.left = area.right - (widest + 82).clamp(area.width(), max_width);
	let width = area.width() - 82;
	let two_lines = widths.iter().any(|&w| w > width);
	let heights = std::array::from_fn::<_, 4, _>(|i| {
		if i == 1 && rank.is_none() {
			0
		} else if widths[i] > width {
			32
		} else if rank.is_some() || two_lines {
			15
		} else {
			18
		}
	});
	let height: i32 = heights.iter().sum();
	area.top = area.top.min(area.bottom - height - 20);
	let paper = page.scroll(area);
	let count = phone.map.selection.count;
	let column = Rect::sized(paper.left, paper.top, 40, paper.height());
	let mut portrait = centered(column, column.width(), column.height().min(56));
	let target = Rect::sized(area.left, area.top, 66, area.height());
	if page.hit(target, Action::Panel(Panel::Stack)) {
		page.fill(column, 0x55cc9734);
	}
	if count > 1 {
		let tag = Rect::sized(portrait.left + 6, portrait.bottom - 16, 28, 16);
		portrait.bottom = tag.top - 1;
		page.fill(tag, 0xe7392211);
		page.bevel(tag, 0xffffe095, 0xff6a4422);
		page.center(tag, count.to_string(), 13, IVORY);
	}
	if let Some(pic) = &phone.map.selection.portrait {
		page.paint(pic.fit(portrait), Paint::Snapshot(pic.clone()));
	}
	let x = target.right;
	page.hit(
		Rect::sized(x, area.top, width + 16, area.height()),
		Action::Map(Command::Center),
	);
	let mut y = area.top + (area.height() - height) / 2;
	for ((label, size, bold, color), h) in labels.into_iter().zip(heights) {
		if h > 0 {
			page.label(
				Rect::sized(x, y, width, h),
				label,
				size,
				bold,
				color,
				Align::Left,
			);
			y += h;
		}
	}
	area.width()
}
// A dark strip of the game's woven cloth distinguishes the end
// of the map from unexplored territory. The thin brass rule follows
// only the exposed sides, leaving all the terrain visible.
pub(super) fn border(page: &mut Layout, map: Rect) {
	let area = page.device.bounds();
	if map == area {
		return;
	}
	super::setup::ground(page, Some(map));
	page.fill(area, 0xd422150d);
	page.paint(map, Paint::Cutout);
	for (i, c) in [
		(1, 0xff180f07),
		(2, 0xffb98a46),
		(3, 0xffffeca7),
		(4, 0xff614118),
	] {
		page.bevel(inset(map, -i, -i), c, c);
	}
}

pub(super) fn draw(cx: &UiCx<'_>, phone: &mut Phone, page: &mut Layout) {
	let d = page.device;
	let safe = d.safe;
	let state = &mut phone.map;
	page.map_scroll = (console(cx).scroll_x, console(cx).scroll_y);
	state.edges = Map::margins(cx, d);
	state.follow(cx, d.bounds());
	let view = state.view(d.bounds());
	border(page, view.target);
	page.views.push(view);
	page.hit(d.bounds(), Action::Terrain(view));
	let g = hud(cx);
	if g.open == 0 {
		return;
	}
	let mw = (safe.width() / 6).clamp(104, 141);
	let uw = (safe.width() / 4).clamp(183, 206);
	let top = safe.bottom - 74;
	if console(cx).mode == 0 {
		state.selection.update(cx, &phone.status);
		state.target = None;
		state.controls_on_top = false;
		state.order.clear();
		for label in &phone.city_labels {
			if let Some((left, icon)) = label.icon {
				let badge = Rect {
					left,
					..label.bounds
				};
				page.hit(projected_rect(view, badge), Action::CityIcon(icon));
			}
		}
		for i in 0..55 {
			page.fill(
				Rect::sized(0, top + 19 + i, d.width, 1),
				((i * 3 + 5) as u32) << 24 | 0x170e04,
			);
		}
		page.fill(
			Rect::sized(0, safe.bottom, d.width, d.height - safe.bottom),
			0xaa170e04,
		);
		minimap(
			cx,
			page,
			Rect::sized(safe.left, safe.bottom - 69, mw, 68),
			false,
		);
		if !phone.status.turns_left.is_empty() {
			let line = Rect::sized(safe.left, top - 21, mw, 26);
			page.fill(inset(line, 3, 1), 0xbc291d0b);
			page.shadow(
				inset(line, 5, 0),
				&phone.status.turns_left,
				15,
				GOLD,
				Align::Center,
			);
		}
		let room = safe.width() - mw - 4;
		let widths = quick_widths(&mut phone.assets, &state.selection.orders, room - uw);
		let uw = unit(
			cx,
			phone,
			page,
			Rect::sized(safe.right - uw, top, uw, 74),
			room - widths.iter().sum::<i32>(),
		);
		let span = room - uw;
		if is_multiplayer(cx.gs) && cx.gs.mp_peer.paused != 0 {
			let paused = Rect::sized(safe.left + mw, top + 14, span, 51);
			page.button(paused, "Game paused", Action::Panel(Panel::Players));
		} else if !phone.map.selection.orders.is_empty() {
			quick_bar(
				&mut phone.assets,
				page,
				Rect::sized(safe.left + mw, top + 5, span, 69),
				&phone.map.selection.orders,
				widths,
			);
		}
		empire(cx, phone, page);
		super::players::status(cx, phone, page);
		let strip = super::players::message_strip(cx, phone, page, g, view);
		notices(cx, page, phone, view, strip);
	} else {
		// During targeting the route, range grid, and destination rings
		// must stay visible even when the target is just below a city.
		let target = state.target;
		let point = target.map(|(x, y)| project(cx, x, y));
		let visible = point.is_some_and(|(x, y)| super::contains(view.source, x, y));
		// Stay on the new edge until the destination reaches it, even
		// when the finger crosses the same tile boundary repeatedly.
		// Never move the minimap out from under a navigator drag.
		let navigating = phone.panel == Panel::Closed
			&& matches!(page.pressed.map(|p| p.action), Some(Action::Navigator(_)));
		if !navigating && let Some((_, y)) = point.filter(|_| visible) {
			if y >= view.point(safe.left, safe.bottom - 82).1 {
				state.controls_on_top = true;
			} else if y <= view.point(safe.left, safe.top + 82).1 {
				state.controls_on_top = false;
			}
		}
		let controls_on_top = state.controls_on_top;
		// The live path already marks the turn count. Wait until lift
		// to offer confirmation or report an unreachable destination.
		let dragging = go_to_mode(console(cx).mode)
			&& matches!(
				page.pressed.map(|p| p.drag),
				Some(Drag::Destination { moved: true, .. })
			);
		const MARGIN: i32 = 16;
		const CANCEL: i32 = 50;
		const RESERVE: i32 = 2 * MARGIN + CANCEL;
		let w = (safe.width() - 2 * (mw + 4))
			.clamp(290, 408)
			.max(phone.assets.measure(&state.order, 13, false) + RESERVE)
			.min(safe.width() - mw - 4);
		let mut order = state.order.clone();
		if !dragging && let Some((x, y)) = point {
			if let Some(city) = phone.city_labels.iter().find(|c| (c.x, c.y) == (x, y)) {
				if !order.is_empty() {
					order.push_str(" · ");
				}
				order.push_str(&city.city_name);
			}
			if let Route::Path(n) = state.route
				&& n > 1
			{
				let plus = if console(cx).mode == 0x12 { "+" } else { "" };
				if !order.is_empty() {
					order.push_str(" · ");
				}
				order.push_str(&format!(
					"{n}{plus} {}",
					super::label(cx, civ3_game::labels::TURNS)
				));
			}
		}
		let intro = if order.is_empty() {
			0
		} else if phone.assets.measure(&order, 12, false) > w - RESERVE {
			32
		} else {
			18
		};
		let height = 38 + intro.max(18);
		let left = (safe.left + (safe.width() - w) / 2).max(safe.left + mw + 2);
		let area = Rect::sized(
			left,
			if controls_on_top {
				safe.top + 1
			} else {
				safe.bottom - height - 1
			},
			w,
			height,
		);
		minimap(
			cx,
			page,
			Rect::sized(
				safe.left,
				if controls_on_top {
					safe.top + 2
				} else {
					safe.bottom - 63
				},
				mw,
				62,
			),
			false,
		);
		page.scroll(area);
		let valid = !dragging && visible && state.route.can_commit(console(cx));
		let mut hint = if dragging {
			"Release to review"
		} else if target.is_none() {
			"Tap a destination"
		} else if state.route == Route::Blocked {
			"No route"
		} else if state.route == Route::Checking {
			"Checking route"
		} else if valid {
			"Confirm order"
		} else {
			"Invalid target"
		};
		if let Some(target) = target
			&& !valid
			&& console(cx).mode_range >= 0
			&& let Some((_, x, y)) = active_unit(cx)
		{
			let map = &cx.gs.scenario.map;
			if (map.distance_x(x, target.0) + map.distance_y(y, target.1)) / 2
				> console(cx).mode_range
			{
				hint = "Out of range";
			}
		}
		// The scroll sits over selectable tiles. Its prompt must never
		// retarget an order, even while the destination is invalid.
		page.hit(area, Action::None);
		let label = Rect::sized(area.left + MARGIN, area.top, w - RESERVE, height);
		let action = if target.is_some() && !visible {
			hint = "Show destination";
			Action::Map(Command::FindTarget)
		} else if valid {
			Action::Map(Command::Commit)
		} else {
			Action::None
		};
		let info = inset(label, 0, 9);
		if action != Action::None && page.hit(label, action) {
			page.fill(info, 0x66daa34a);
		}
		if intro > 0 {
			page.label(
				Rect::sized(info.left, info.top, info.width(), intro),
				order,
				14,
				false,
				UMBER,
				Align::Center,
			);
		}
		page.center(
			Rect::sized(
				info.left,
				info.top + intro,
				info.width(),
				info.height() - intro,
			),
			hint,
			17,
			if action == Action::None {
				INK
			} else {
				0xff184f84
			},
		);
		page.confirm(
			Rect::sized(
				label.right,
				area.top + (height - CANCEL) / 2,
				CANCEL,
				CANCEL,
			),
			false,
			Action::Map(Command::Cancel),
		);
	}
	match phone.panel {
		Panel::Closed | Panel::Guide(_) => (),
		Panel::Players | Panel::Messages => super::players::draw(cx, phone, page, g),
		Panel::Orders => order_list(cx, phone, page),
		Panel::World => world(cx, page),
		Panel::Stack => super::stack::draw(cx, phone, page),
		Panel::Empire => nation(cx, phone, page),
		Panel::Turn => {
			let r = page.dialog(END_TURN, 420, 166);
			page.center(
				Rect::sized(r.left, r.top, r.width(), 50),
				"End your turn with units still active?",
				16,
				INK,
			);
			page.button(
				Rect::sized(r.left, r.bottom - 50, r.width() / 2, 50),
				&super::label(cx, civ3_game::labels::CANCEL),
				Action::Panel(Panel::Closed),
			);
			page.button(
				Rect::sized(r.left + r.width() / 2, r.bottom - 50, r.width() / 2, 50),
				END_TURN,
				Action::Map(Command::EndTurn),
			);
		}
	}
}

fn order_list(cx: &UiCx<'_>, phone: &mut Phone, page: &mut Layout) {
	let selection = &phone.map.selection;
	let orders = &selection.orders;
	let name = selection.lines.first().map_or("Unit", String::as_str);
	let g = hud(cx);
	let mut group = Vec::new();
	for i in 0..2 {
		if cx.ui.windows.window(g.navigator_buttons[6 + i].id).style & Window::OPEN_STYLE != 0 {
			group.push((
				stack_order(g, i),
				Action::Map(Command::Button(i as i32 + 16)),
			));
		}
	}
	let cols = if page.device.safe.width() >= 657 {
		3
	} else {
		2
	};
	let total = (orders.len() + group.len()) as i32;
	let rows = (total + cols - 1) / cols;
	let body = page.dialog(&format!("{name}  ·  Orders"), 740, 60 + rows * 49);
	let (r, offset, h) = page.rows(body, phone.offset, rows, 48);
	let clip = page.clip;
	page.clip = r;
	for i in 0..total {
		let x = r.left + i % cols * (r.width() / cols);
		let y = r.top + (i / cols) * h - offset;
		let cell = Rect::sized(x, y, r.width() / cols, h);
		if cell.intersect(r).empty() {
			continue;
		}
		page.fill(Rect::sized(x, y + h - 1, cell.width() - 5, 1), 0x526d4920);
		if let Some(order) = orders.get(i as usize) {
			order.draw(page, &mut phone.assets, cell);
		} else {
			let (name, action) = &group[i as usize - orders.len()];
			page.button(cell, name, *action);
		}
	}
	page.clip = clip;
}

fn world(cx: &UiCx<'_>, page: &mut Layout) {
	let mut r = page.dialog("World Map", 844, 374);
	r.bottom = r.bottom.max(r.top + 5 * 44);
	let aiming = console(cx).mode != 0;
	let width = (r.width() - 192).min(r.height() * 2);
	// On narrow screens the five controls need more height than the map.
	let height = r.height().min(width * 2 / 3);
	let map = Rect::sized(r.left, r.top + (r.height() - height) / 2, width, height);
	minimap(cx, page, map, true);
	let x = map.right + 6;
	let side = r.right - x;
	let g = hud(cx);
	let height = r.height() / if aiming { 2 } else { 5 };
	let territory = g.navigator.shown == Some(g.navigator.territory.0);
	page.button(
		Rect::sized(x, r.top, side, height),
		&text(g.labels[if territory { 8 } else { 9 }].view()),
		Action::Map(Command::Button(0)),
	);
	if aiming {
		page.button(
			Rect::sized(x, r.top + height, side, height),
			"Return to unit",
			Action::Map(Command::Center),
		);
	} else {
		for (i, n, filter) in [
			(1, 10, if g.city_mode == 0 { 22 } else { 23 }),
			(3, 13, if g.unit_mode == 0 { 18 } else { 19 }),
		] {
			let enabled = n == 10 || active_unit(cx).is_some();
			let action = |id| {
				if enabled {
					Action::Map(Command::Button(id))
				} else {
					Action::None
				}
			};
			let caption = super::label(
				cx,
				if n == 10 {
					0x700
				} else {
					civ3_game::labels::UNITS_SECTION
				},
			);
			page.button(
				Rect::sized(x, r.top + i * height, side, height),
				text(g.labels[filter].view()).trim(),
				action(n + 1),
			);
			let y = r.top + (i + 1) * height;
			let dir = if enabled { INK } else { 0xff867b63 };
			page.center(Rect::sized(x + 48, y, side - 96, height), caption, 15, dir);
			for (left, command, src) in [(x, n, 1), (x + side - 48, n + 2, 44)] {
				let area = Rect::sized(left, y, 48, height);
				let pressed = page.hit(area, action(command));
				page.city_arrow(area, src == 44, pressed);
			}
		}
	}
}

fn nation(cx: &UiCx<'_>, phone: &Phone, page: &mut Layout) {
	let g = hud(cx);
	let mut items = Vec::new();
	for (i, button) in g.screen_buttons.iter().enumerate() {
		let label = text(g.labels[10 + i].view());
		if cx.ui.windows.window(button.id).style & Window::OPEN_STYLE != 0 {
			items.push((label, Action::Map(Command::Button(i as i32 + 1))));
		} else if matches!(i, 3 | 4) {
			items.push((label, Action::Key(if i == 3 { 0x77 } else { 0x79 })));
		}
	}
	items.extend([
		("Wonders of the World".to_owned(), Action::Key(0x76)),
		("Demographics".to_owned(), Action::Key(0x7a)),
	]);
	let cols = 4;
	let rows = (items.len() as i32 + cols - 1) / cols;
	let lines = phone.status.empire.len() as i32;
	let available = page.device.safe.height() - 120;
	let step = ((available - rows * 44 - 4) / lines.max(1)).clamp(18, 22);
	let summary = lines * step + 4;
	let h = ((available - summary) / rows).clamp(44, 49);
	let r = page.dialog("Empire", 677, summary + rows * h + 114);
	let (list, y) = page.list(
		Rect::sized(r.left, r.top, r.width(), r.height() - 52),
		phone.offset,
		summary + rows * h,
	);
	page.clip = list;
	for (i, line) in phone.status.empire.iter().enumerate() {
		page.center(
			Rect::sized(
				list.left,
				list.top + i as i32 * step - y,
				list.width(),
				step,
			),
			line,
			16,
			INK,
		);
	}
	for (i, (caption, action)) in items.iter().enumerate() {
		let i = i as i32;
		let width = list.width() / cols.min(items.len() as i32 - i / cols * cols);
		page.button(
			Rect::sized(
				list.left + i % cols * width,
				list.top + summary + i / cols * h - y,
				width,
				h,
			),
			caption,
			*action,
		);
	}
	page.clip = page.device.bounds();
	let event = cx
		.gs
		.scenario
		.map
		.in_bounds(hud(cx).message_x[0], hud(cx).message_y[0]);
	let width = r.width() / if event { 2 } else { 1 };
	if event {
		page.button(
			Rect::sized(r.left, r.bottom - 48, width, 48),
			"Next event",
			Action::Players(super::players::Command::Event),
		);
	}
	let can_end = phone.players.can_end(
		cx,
		console(cx).turn_waiting != 0 || active_unit(cx).is_some(),
	);
	let end = if !can_end {
		Action::None
	} else if active_unit(cx).is_some() {
		Action::Panel(Panel::Turn)
	} else {
		Action::Map(Command::EndTurn)
	};
	page.button(
		Rect::sized(r.right - width, r.bottom - 48, width, 48),
		END_TURN,
		end,
	);
}

// The map menu switches between the two native tile sizes. An
// unchanged scroll origin would double the world coordinate beneath
// the centre of a phone's crop when switching to smaller tiles.
pub(crate) fn toggle_zoom(cx: &mut UiCx<'_>) {
	let phone = cx.ui.phone.as_ref().unwrap();
	let level = if phone.map.coarse() { 0 } else { -3 };
	zoom(cx, level - phone.map.zoom, None);
}

fn zoom(cx: &mut UiCx<'_>, step: i32, point: Option<(i32, i32)>) {
	let phone = cx.ui.phone.as_ref().unwrap();
	// The map menu has already closed when its zoom command runs.
	let device = civ3_window::display::phone_device().unwrap();
	let area = device.bounds();
	let (x, y) = point.unwrap_or((area.width() / 2, area.height() / 2));
	let fit = area.width() as f32 / phone::GAME.width as f32;
	let min = (-6..0)
		.find(|&n| Map::scale(n) * 2. >= fit * 0.94)
		.unwrap_or(-1);
	let next = (phone.map.zoom + step).clamp(min, 3);
	if phone.map.zoom == next {
		return;
	}
	// Anchor the terrain under the fingers in world pixels. Switching
	// tile sets can both re-centre the map and wrap across an edge.
	let before = phone.map.frame(area);
	let anchor = |map: &Map| {
		if x == area.width() / 2 && y == area.height() / 2 {
			// The menu zoom keeps an exposed edge in place. Otherwise
			// zooming back in can tuck the last tile under the controls.
			let fixed = |old: i32, span: i32, start: i32, size: i32, limit: i32| {
				if old < 0 {
					start - old * size / span
				} else if old + span > limit {
					start + (limit - old) * size / span
				}
				// An odd-sized crop starts half a pixel early.
				else {
					start + size - size / 2
				}
			};
			let r = map.frame(area);
			(
				fixed(
					before.left,
					before.width(),
					r.left,
					r.width(),
					phone::GAME.width as i32,
				),
				fixed(
					before.top,
					before.height(),
					r.top,
					r.height(),
					phone::GAME.height as i32,
				),
			)
		} else {
			map.view(area).point(x, y)
		}
	};
	let at = anchor(&phone.map);
	let factor = if phone.map.coarse() { 2 } else { 1 };
	let origin = (
		(at.0 + console(cx).scroll_x) * factor,
		(at.1 + console(cx).scroll_y) * factor,
	);
	let coarse = next < -1;
	let resized = phone.map.coarse() != coarse;
	if resized && !set_map_zoom(cx, !coarse) {
		return;
	}
	let edges = Map::margins(cx, device);
	let state = &mut cx.ui.phone.as_mut().unwrap().map;
	state.following = false;
	state.zoom = next;
	state.edges = edges;
	state.offset = (0, 0);
	let here = anchor(state);
	let scale = if coarse { 2 } else { 1 };
	let map = &cx.gs.scenario.map;
	let adjust = |delta: i32, wrap, len: i32| {
		if wrap {
			(delta + len / 2).rem_euclid(len) - len / 2
		} else {
			delta
		}
	};
	let dx = adjust(
		origin.0 / scale - console(cx).scroll_x - here.0,
		map.wrap_flags & Civ3World::WRAPS_X != 0,
		map.width * tile_width(cx.gs) / 2,
	);
	let dy = adjust(
		origin.1 / scale - console(cx).scroll_y - here.1,
		map.wrap_flags & Civ3World::WRAPS_Y != 0,
		map.height * tile_height(cx.gs) / 2,
	);
	if pan(cx, dx, dy) || resized {
		ConsoleRender::update_states(cx);
	}
}

fn pan(cx: &mut UiCx<'_>, dx: i32, dy: i32) -> bool {
	let phone = cx.ui.phone.as_ref().unwrap();
	let area = civ3_window::display::phone_device().unwrap().bounds();
	let r = phone.map.frame(area);
	let base = centered(phone::GAME.rect(), r.width(), r.height());
	let (ox, oy) = (r.left - base.left, r.top - base.top);
	let (x, y) = (console(cx).scroll_x, console(cx).scroll_y);
	let redraw = scroll_map(cx, ox + dx, oy + dy);
	let map = &cx.gs.scenario.map;
	let adjust = |wrap, delta: i32, offset: i32| if wrap { 0 } else { offset - delta };
	let offset = (
		adjust(
			map.wrap_flags & Civ3World::WRAPS_X != 0,
			console(cx).scroll_x - x,
			ox + dx,
		),
		adjust(
			map.wrap_flags & Civ3World::WRAPS_Y != 0,
			console(cx).scroll_y - y,
			oy + dy,
		),
	);
	cx.ui.phone.as_mut().unwrap().map.offset = offset;
	redraw
}

fn go_to_mode(mode: i32) -> bool {
	matches!(mode, 1 | 0x12)
}

// A step onto a transport or into combat goes through move_unit, even
// when the pathfinder draws no path. Check just the terrain in that
// case. One member of a mixed group may be able to cross on its own.
fn route(cx: &mut UiCx<'_>, x: i32, y: i32) -> Route {
	let c = console(cx);
	let mode = c.mode;
	if !go_to_mode(mode) {
		return Route::Direct;
	}
	let Some(unit) = c.current_unit_holder.current_unit else {
		return Route::Blocked;
	};
	let u = &cx.gs.units[unit];
	let (ox, oy) = (u.x, u.y);
	if (ox, oy) == (x, y) {
		return Route::Blocked;
	}
	if cx.gs.scenario.map.neighbor_index(ox, oy, x, y, 9) == -1 {
		return Route::Checking;
	}
	if Unit::cannot_get_to(&mut cx.rules(), unit, ox, oy, x, y, true) == 0 {
		return Route::Direct;
	}
	if mode == 0x12 && console(cx).joining_ctrl == 0 {
		let kind = cx.gs.units[unit].r#type;
		let class = scenario::unit_type(cx.gs, kind).unit_class;
		for k in super::stack::at_unit(cx, unit) {
			let v = &cx.gs.units[k];
			if v.r#type != kind
				&& v.container == -1
				&& v.orders == 0
				&& Unit::moves_left(cx.gs, k) > 0
				&& scenario::unit_type(cx.gs, v.r#type).unit_class == class
				&& Unit::cannot_get_to(&mut cx.rules(), k, ox, oy, x, y, true) == 0
			{
				return Route::Direct;
			}
		}
	}
	Route::Blocked
}

impl Phone {
	// Input can change the destination again before the animator draws
	// it. Keep the current controls paired with the path still on screen.
	pub(super) fn awaiting_path(&self, cx: &UiCx<'_>) -> bool {
		let c = console(cx);
		self.map.route == Route::Checking
			&& c.dragging != 0
			&& self.map.target == Some((c.drag[2], c.drag[3]))
	}

	// Consume the search that draws the path. A second search here
	// would disturb the game's cached paths.
	pub(crate) fn route_drawn(&mut self, x: i32, y: i32, turns: Option<i32>) {
		if self.map.route == Route::Checking && self.map.target == Some((x, y)) {
			self.map.route = turns.map_or(Route::Blocked, Route::Path);
			self.next_frame = 0;
		}
	}
}

// A route stays attached to its tile as the player scrolls or zooms.
// Keep the game's cursor over that tile for its own target checks.
fn aim(cx: &mut UiCx<'_>) {
	let Some((tx, ty)) = cx.ui.phone.as_ref().and_then(|p| p.map.target) else {
		return;
	};
	if console(cx).mode == 0 {
		return;
	}
	let (x, y) = project(cx, tx, ty);
	let screen = cx.ui.console.id;
	Console::r#move(cx, screen, x, y);
	if super::contains(phone::GAME.rect(), x, y) {
		Console::mode_path(cx, screen);
	}
}

// A camera move or a settler's placement overlay can leave the terrain
// dirty between inputs. Finish that frame before the readiness check
// so a drag's release or a quick second tap reaches the map.
pub(super) fn finish_input_frame(cx: &mut UiCx<'_>) {
	if cx.ui.phone.as_ref().is_some_and(|p| {
		p.is_map() && p.map_update.is_none() && (p.pressed.is_some() || p.map.target.is_some())
	}) && cx.ui.animator().map_redraw != 0
		&& can_pan_map(cx)
	{
		ConsoleRender::update_states(cx);
	}
}

// A drag on the active unit or its destination moves the route. Decide
// this at touch-down so panning across either one never starts an order.
pub(super) fn drag(cx: &mut UiCx<'_>, action: Action, x: i32, y: i32) -> Drag {
	let map = &cx.ui.phone.as_ref().unwrap().map;
	let mode = console(cx).mode;
	let go_to = if mode == 0 {
		let Some(order) = map
			.selection
			.orders
			.iter()
			.find(|o| o.command == COMMAND_GO_TO)
		else {
			return Drag::Control;
		};
		Some(order.slot)
	} else {
		None
	};
	let target = map.target;
	match action {
		Action::Map(Command::Order(_, COMMAND_GO_TO)) | Action::Panel(Panel::Stack) => (),
		Action::Terrain(view) if super::contains(view.target, x, y) => {
			let (x, y) = view.point(x, y);
			let tile = map_tile(cx, x, y);
			let on_unit = (mode == 0 || go_to_mode(mode))
				&& active_unit(cx).is_some_and(|(_, ux, uy)| {
					// The sprite rises above the diamond containing its feet.
					let (px, py) = project(cx, ux, uy);
					let h = tile_height(cx.gs);
					tile == Some((ux, uy))
						|| ((x - px).abs() <= h / 4 && (0..=3 * h / 4).contains(&(py - y)))
				});
			let on_target = target.is_some() && target == tile;
			if !on_unit && !on_target {
				return if mode == 0 {
					Drag::Control
				} else {
					Drag::PanWhileAiming
				};
			}
		}
		_ => return Drag::Control,
	}
	Drag::Destination {
		go_to,
		moved: false,
	}
}

fn start_order(cx: &mut UiCx<'_>, slot: i32, expected: u32) {
	let id = hud(cx).command_buttons[slot as usize].id;
	if cx.ui.windows.window(id).style & Window::OPEN_STYLE != 0
		&& cx.ui.windows.part::<CommandButton>(id).command == expected
		&& active_unit(cx).is_some()
	{
		let label = orders(cx.ui, hud(cx))
			.into_iter()
			.find(|o| o.slot == slot)
			.map(|o| o.action().to_owned())
			.unwrap_or_default();
		GameInterface::button_press(cx, cx.ui.game_interface(), slot);
		if console(cx).mode != 0 {
			cx.ui.phone.as_mut().unwrap().map.order = label;
		}
	}
}

fn map_tile(cx: &mut UiCx<'_>, x: i32, y: i32) -> Option<(i32, i32)> {
	let (tx, ty, on_map) = Console::pixel_to_tile(cx, cx.ui.console.id, x, y);
	on_map.then_some((tx, ty))
}

fn preview(cx: &mut UiCx<'_>, (tx, ty): (i32, i32), go_to: Option<i32>) {
	if console(cx).mode == 0 {
		let Some(slot) = go_to else { return };
		// Moving a few points on the same tile isn't a move order.
		if selected_unit(cx).is_some_and(|u| (u.x, u.y) == (tx, ty)) {
			return;
		}
		start_order(cx, slot, COMMAND_GO_TO);
		if console(cx).mode == 0 {
			return;
		}
	}
	if cx.ui.phone.as_ref().unwrap().map.target == Some((tx, ty)) {
		return;
	}
	let route = route(cx, tx, ty);
	let map = &mut cx.ui.phone.as_mut().unwrap().map;
	map.route = route;
	map.target = Some((tx, ty));
	aim(cx);
}

impl Map {
	// Dropping the unit back on its own tile or switching to a pinch
	// cancels the preview that this gesture started.
	pub(super) fn drop_unit(&self, cancel: bool) -> Action {
		if let Some(tile) = self.target
			&& (cancel || self.unit.is_some_and(|(_, x, y)| (x, y) == tile))
		{
			return Action::Map(Command::Cancel);
		}
		Action::None
	}
}

fn commit(cx: &mut UiCx<'_>) {
	let map = &cx.ui.phone.as_ref().unwrap().map;
	let Some(target) = map.target else { return };
	if !map.route.can_commit(console(cx)) {
		return;
	}
	let (x, y) = project(cx, target.0, target.1);
	if map_tile(cx, x, y) == Some(target) {
		cx.ui.phone.as_mut().unwrap().map.target = None;
		Console::left_up(cx, cx.ui.console.id, x, y);
	}
}

pub(super) fn handle(cx: &mut UiCx<'_>, command: Command) {
	if !can_pan_map(cx) {
		return;
	}
	let screen = cx.ui.console.id;
	let gui = cx.ui.game_interface();
	let phone = cx.ui.phone.as_mut().unwrap();
	phone.panel = match command {
		Command::Locate { dragging: true, .. } => phone.panel,
		Command::Button(0 | 11 | 14) => Panel::World,
		_ => Panel::Closed,
	};
	phone.offset = 0;
	match command {
		Command::Activate(k) => super::stack::activate(cx, k),
		Command::Order(slot, expected) => start_order(cx, slot, expected),
		Command::Button(n) => {
			if matches!(n, 10 | 12 | 13 | 15) {
				phone.map.following = false;
				phone.map.offset = (0, 0);
			}
			GameInterface::button_press(cx, gui, GameInterface::FIRST_BUTTON + n);
			if matches!(n, 16 | 17) && console(cx).mode != 0 {
				cx.ui.phone.as_mut().unwrap().map.order = stack_order(hud(cx), (n - 16) as usize);
			}
		}
		Command::Center => {
			if let Some((_, x, y)) = active_unit(cx) {
				Console::center_on(cx, screen, x, y, 0, 0);
			}
			aim(cx);
		}
		Command::FindTarget => {
			if let Some((x, y)) = phone.map.target {
				Console::center_on(cx, screen, x, y, 0, 0);
			}
			aim(cx);
		}
		Command::EndTurn => {
			let g = hud(cx);
			GameInterface::clicked_on_unit_info(
				cx,
				gui,
				g.status_left + 15,
				(g.status_top + g.status_bottom) / 2 + 12,
			);
		}
		Command::Locate { x, y, dragging } => {
			let Some((x, y)) = hud(cx).minimap_point(x, y) else {
				return;
			};
			MiniMap::navigate(cx, gui, x, y, !dragging);
			aim(cx);
		}
		Command::Zoom(step, x, y) => {
			zoom(cx, step, Some((x, y)));
			aim(cx);
		}
		Command::Pan(x, y) => {
			phone.map.following = false;
			if pan(cx, x, y) {
				ConsoleRender::update_states(cx);
			}
			aim(cx);
		}
		Command::Cancel => {
			phone.map.target = None;
			let (x, y) = (console(cx).mouse_x, console(cx).mouse_y);
			Console::handle_right_click(cx, screen, x, y);
			if console(cx).mode != 0 {
				Console::mode_reset(cx, screen);
			}
		}
		Command::Commit => commit(cx),
		Command::Icon(icon, hold) => {
			if hold {
				Console::city_icon_help(cx, icon);
			} else {
				let id = cx.ui.espionage_window.id;
				crate::advisor_espionage::EspionageWindow::open_on(cx, id, -1);
			}
		}
		Command::Destination { x, y, go_to } => {
			if let Some(tile) = map_tile(cx, x, y) {
				preview(cx, tile, go_to);
			}
		}
		Command::DoubleTap => {
			// The first tap may have centred the map. Use the original
			// target even if a different tile is now under the finger.
			let c = console(cx);
			if c.mode != 0 {
				return;
			}
			let tile = c
				.clicked_city
				.and_then(|k| cx.gs.cities.get(k))
				.map(|city| (i32::from(city.x), i32::from(city.y)))
				.or_else(|| {
					c.clicked_unit
						.and_then(|k| cx.gs.units.get(k))
						.map(|u| (u.x, u.y))
				});
			if let Some((tx, ty)) = tile {
				let (x, y) = project(cx, tx, ty);
				Console::double_click(cx, screen, x, y);
			}
		}
		Command::Select(x, y, hold) => {
			let c = cx.ui.windows.part_mut::<Console>(screen);
			c.mouse_x = x;
			c.mouse_y = y;
			if hold {
				Console::handle_right_click(cx, screen, x, y);
			} else if console(cx).mode != 0 {
				let Some(tile) = map_tile(cx, x, y) else {
					return;
				};
				if go_to_mode(console(cx).mode)
					&& cx.ui.phone.as_ref().unwrap().map.target == Some(tile)
				{
					commit(cx);
				} else {
					preview(cx, tile, None);
				}
			} else {
				let map = &mut cx.ui.phone.as_mut().unwrap().map;
				map.following = false;
				Console::left_down(cx, screen, x, y);
				Console::left_up(cx, screen, x, y);
			}
		}
	}
}
#[derive(Default)]
pub(crate) struct Tile {
	pub name: String,
	pub resource: String,
	pub yields: Option<[i32; 3]>,
}

pub fn info(cx: &UiCx<'_>, id: WindowId, phone: &mut Phone, page: &mut Layout) {
	super::dialog::backdrop(cx, phone, page);
	let close = Action::Dialog(super::dialog::Choice::Control(
		cx.ui
			.windows
			.part::<crate::screen_statics::TileStatsWindow>(id)
			.close_button
			.id,
	));
	let tile = &phone.tile;
	let Some(yields) = tile.yields else {
		let body = page.window(
			&super::label(cx, civ3_game::labels::TERRAIN_INFO),
			408,
			127,
			close,
		);
		page.center(body, &tile.name, 18, INK);
		return;
	};
	let title = if tile.resource.is_empty() {
		tile.name.clone()
	} else {
		format!("{}  ·  {}", tile.name, tile.resource)
	};
	let body = page.window(&title, 483, 202, close);
	let w = body.width() / 2;
	let art = centered(
		Rect::sized(body.left, body.top, w, body.height()),
		w - 6,
		(w - 6) * 68 / 130,
	);
	if let Some(pic) = Picture::window(cx, id, Some(Rect::sized(63, 20, 130, 68)), false) {
		page.paint(art, Paint::Snapshot(pic.into()));
		page.bevel(art, 0xff71522b, 0xfffffaff);
	}
	let h = body.height() / 3;
	for (i, (label, icon)) in [(0x238, 6), (0x23c, 4), (0x240, 24)]
		.into_iter()
		.enumerate()
	{
		let row = Rect::sized(body.left + w + 13, body.top + i as i32 * h, w - 17, h);
		super::city::icon(
			page,
			centered(Rect::sized(row.left, row.top, 40, h), 31, 31),
			icon,
		);
		page.label(
			Rect::sized(row.left + 42, row.top, row.width() - 78, h),
			super::label(cx, label),
			16,
			true,
			UMBER,
			Align::Left,
		);
		page.center(
			Rect::sized(row.right - 34, row.top, 34, h),
			yields[i].to_string(),
			18,
			INK,
		);
		if i < 2 {
			page.divider(Rect::sized(row.left, row.bottom, row.width(), 2));
		}
	}
	page.hit(body, close);
}

#[cfg(test)]
mod tests {
	use super::{Order, caption, report_text};

	#[test]
	fn map_reports_hide_style_marks_and_keep_escaped_brackets() {
		assert_eq!(
			report_text(b"Only [combat] units can capture cities and improvements."),
			"Only combat units can capture cities and improvements."
		);
		assert_eq!(report_text(b"{A} [[city]] {{name}}"), "A [city] {name}");
	}

	#[test]
	fn stack_moves_keep_their_scope() {
		assert_eq!(caption("Move Units In Stack (X, J)"), "Move Units In Stack");
		assert_eq!(
			caption("Move Units of Same Type^in Stack (Ctrl-X, Ctrl-J)"),
			"Move Units of Same Type in Stack"
		);
	}

	#[test]
	fn order_conditions_and_job_times_are_distinct_from_shortcuts() {
		for (tooltip, full, quick) in [
			("(B)uild City", "Build City", "Build City"),
			(
				"Build (R)oad (3turns)",
				"Build Road (3 turns)",
				"Build Road",
			),
			("Build (M)ine (1turn)", "Build Mine (1 turn)", "Build Mine"),
			(
				"(G)o to: Select destination",
				"Go to: Select destination",
				"Go to",
			),
			("Un(L)oad", "Unload", "Unload"),
			(
				"Hold (Spacebar): Skip turn",
				"Hold: Skip this unit’s turn",
				"Skip unit’s turn",
			),
			("(W)ait", "Wait (until end of turn)", "Wait"),
			(
				"Sentry (Enemy only) (Shift-Y)",
				"Sentry (Until Enemy Contact)",
				"Sentry (Until Enemy Contact)",
			),
			(
				"Automate:^Clear Wetlands (Shift-W)",
				"Automate: Clear Wetlands",
				"Automate: Clear Wetlands",
			),
			(
				"Automate:^Build Trade (Ctrl-N)",
				"Automate: Build Trade Network",
				"Automate: Build Trade Network",
			),
			(
				"Airlif(T): Choose new airbase (Shift-T)",
				"Airlift: Choose new airbase",
				"Airlift",
			),
			(
				"Guard: North Gate (2)",
				"Guard: North Gate (2)",
				"Guard: North Gate (2)",
			),
		] {
			let order = Order {
				name: caption(tooltip),
				slot: 0,
				icon: 0,
				command: 0,
			};
			assert_eq!(order.name, full, "{tooltip}");
			assert_eq!(order.action(), quick, "{tooltip}");
		}
	}
}
