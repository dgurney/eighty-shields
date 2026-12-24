//! What a unit shows, its selection on the main screen, and its type's
//! icon in the Civilopedia's icons.

use civ3_base::FixedString;
use civ3_base::literals::source::STR_PEDIA_ICONS;
use civ3_engine::files::{text_open, text_read_line};
use civ3_engine::graphics::snippets::{text_param_int, text_param_string};
use civ3_engine::text::text_fields::text_read_number;

use crate::biq::unit_type::UnitPrototype;
use crate::interface::{Popup, PopupEnd, PopupKind};
use crate::net::multiplayer::is_multiplayer;
use crate::scenario::Scenario;
use crate::source_literals::{STR_PEDIA_SEPARATOR, STR_UNIT_ICON_SCIENTIFIC};
use crate::state::{Cx, GameState, find_unit, scenario};
use crate::unit::{Unit, UnitRef};

mod source_literals {
	pub const STR_ALREADY_MOVED: &[u8] = b"ALREADYMOVED";
	pub const STR_CONFIRM_CANCEL_TERRAFORM: &[u8] = b"CONFIRMCANCELTERRAFORM";
	pub const STR_UNIT_ICON: &[u8] = b"UNITICON_";
}
use source_literals::*;

const NONE: u32 = 0xFFFF_FFFF;
/// The flag of unit_icon_index's third argument that asks for a scientific
/// leader's icon.
const SCIENTIFIC_ICON: u32 = 2;

/// Whether it is in an army: its container's ability 0x12.
fn in_army(cx: &Cx<'_>, unit: UnitRef) -> bool {
	find_unit(cx.gs, cx.gs.units[unit].container)
		.is_some_and(|army| Unit::has_ability(cx.gs, army, UnitPrototype::ARMY as i32))
}

/// It leaves its group and its orders, a ship fortified or on air superiority updates
/// its sight, and a unit leaves its transport where it stands on its own
/// element.
fn wake_up(cx: &mut Cx<'_>, unit: UnitRef) {
	if cx.gs.units[unit].stack_move != 0 {
		Unit::remove_from_stack(cx, unit);
	}
	let unit_data = &cx.gs.units[unit];
	let ship = scenario::unit_type(cx.gs, unit_data.r#type).unit_class == UnitPrototype::SEA;
	let watching =
		ship && (unit_data.orders == Unit::FORTIFIED || unit_data.orders == Unit::AIR_SUPERIORITY);
	Unit::ai_wake(cx, unit);
	if watching {
		Unit::spot_all(cx, unit, false, false, true);
	}
	let unit_data = &cx.gs.units[unit];
	if unit_data.container != -1 {
		let map = &cx.gs.scenario.map;
		let index = (((map.width >> 1) as u32)
			.wrapping_mul(unit_data.y as u32)
			.wrapping_add((unit_data.x as u32 & 0xFFFF) >> 1)
			& 0xFFFF) as i32;
		let here = map.tile(cx.gs, index);
		let sea = scenario::unit_type(cx.gs, unit_data.r#type).unit_class == UnitPrototype::SEA;
		if cx.gs.tiles[here].is_water() == sea {
			Unit::exit_transport(cx, unit, -1, -1);
		}
	}
}

/// Its moves left, or ALREADYMOVED on the map where it has none: whether it
/// has any.
fn has_moves(cx: &mut Cx<'_>, unit: UnitRef) -> bool {
	let used = cx.gs.units[unit].moves_used;
	let left = (Unit::max_move_points(cx.gs, unit) as u32).wrapping_sub(used as u32) as i32;
	if left <= 0 {
		let (x, y) = (cx.gs.units[unit].x, cx.gs.units[unit].y);
		cx.ui.redraw_explored_tile(cx.gs, cx.es, x, y);
		cx.ui.map_message(cx.gs, cx.es, x, y, STR_ALREADY_MOVED, 0);
		return false;
	}
	true
}

impl Unit {
	/// What it shows: its selection by the screen's player, and its type's icon
	/// (cdecl: the type, the player and a flag of 2 for a scientific leader's).
	///
	/// Its selection by the screen's player: none of a unit in an army (its
	/// container's ability 0x12). A worker at a job is first asked whether to
	/// cut it short (the job's order and turns left; the first answer goes on,
	/// another ends it); in a network game its waking is sent instead; else it
	/// leaves its group and its orders, a ship fortified or on air superiority updates
	/// its sight, a unit leaves its transport where it stands on its own
	/// element, and it is selected, or told it has already moved.
	pub fn select(cx: &mut Cx<'_>, unit: UnitRef) {
		if in_army(cx, unit) {
			return;
		}
		let job = cx.gs.units[unit].job;
		if job != -1 {
			let mut popup = Popup::new(cx, PopupKind::Own);
			let order = scenario::record(cx.gs.scenario.worker_jobs.as_deref(), job).order;
			text_param_string(cx.es, 0, order.view(), NONE as i32, NONE as i32);
			let turns = Unit::job_turns_left(cx, unit, job);
			text_param_int(cx.es, 0, turns);
			popup.text(cx, STR_CONFIRM_CANCEL_TERRAFORM, NONE as i32, None, 0);
			let choice = popup.show(cx) as u32;
			popup.end(cx, PopupEnd::Destroy);
			popup.release(cx);
			if choice != 0 {
				return;
			}
		}
		if is_multiplayer(cx.gs) {
			cx.ui.send_unit_activate(cx.gs, cx.es, unit);
			return;
		}
		wake_up(cx, unit);
		if !has_moves(cx, unit) {
			return;
		}
		cx.ui.select_unit(cx.gs, cx.es, Some(unit), 1);
	}

	/// Its waking where nothing holds it: selected for the screen's player.
	///
	/// When free of the network action lock and outside an army, it leaves
	/// its group and its orders, a ship fortified or on air superiority updates its
	/// sight, a unit leaves its transport where it stands on its own element,
	/// and the screen's player's is selected, or told it has already moved.
	pub fn activate(cx: &mut Cx<'_>, unit: UnitRef) {
		if cx.gs.units[unit].battle.network_action_lock != 0 {
			return;
		}
		if in_army(cx, unit) {
			return;
		}
		wake_up(cx, unit);
		if cx.gs.units[unit].owner != cx.ui.screen_player() {
			return;
		}
		if !has_moves(cx, unit) {
			return;
		}
		cx.ui.select_unit(cx.gs, cx.es, Some(unit), 0);
	}
}

/// The icon of a type for a player (cdecl): the number of its PediaIcons entry
/// UNITICON_<the type's Civilopedia entry>, with _SCI for a scientific
/// leader's (`flags` 2), then _<the player's era's Civilopedia entry>, else
/// without the era, else the type's own icon.
pub fn icon_index(cx: &mut Cx<'_>, r#type: i32, player: i32, flags: u32) -> i32 {
	let file = Scenario::resolve(cx, STR_PEDIA_ICONS, true).to_vec();
	let era = crate::state::player(cx.gs, player as u32).era;
	icon_for_era(cx.gs, r#type, era, flags, |key| {
		if text_open(cx.es, Some(&file), Some(key)) {
			return None;
		}
		text_read_line(cx.es);
		Some(text_read_number(cx.es) as i32)
	})
}

/// A separate reader can resolve the same art without moving the game's
/// text cursor while a window is open.
pub fn icon_for_era(
	gs: &GameState,
	r#type: i32,
	era: i32,
	flags: u32,
	mut lookup: impl FnMut(&[u8]) -> Option<i32>,
) -> i32 {
	let mut name = FixedString::<260>::new();
	let prototype = scenario::unit_type(gs, r#type);
	let entry = prototype.civilopedia_entry;
	let icon = prototype.icon;
	let start = |name: &mut FixedString<260>| {
		name.assign(STR_UNIT_ICON);
		name.append(entry.view());
		if flags & SCIENTIFIC_ICON != 0 {
			name.append(STR_UNIT_ICON_SCIENTIFIC);
		}
	};
	start(&mut name);
	name.append(STR_PEDIA_SEPARATOR);
	name.append(
		scenario::record(gs.scenario.eras.as_deref(), era)
			.civilopedia_entry
			.view(),
	);
	if let Some(index) = lookup(name.view()) {
		return index;
	}
	start(&mut name);
	lookup(name.view()).unwrap_or(icon)
}
