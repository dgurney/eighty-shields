//! The main screen's map messages, its cycle of the units that can move,
//! the selection of a unit, the person's turn, its keys, and the popups of
//! its commands (a city's abandonment, a civilization's destruction, the
//! clean map's settings, the cities' list, a go-to's cities, a password's
//! change).

use civ3_base::FixedString;
use civ3_base::literals::source as literals;
use civ3_base::x86::wrapping_abs;
use civ3_core::timer::milliseconds;
use civ3_engine::graphics::snippets::text_param_string;
use civ3_engine::regions::WindowId;
use civ3_engine::ui::name_list::NameList;
use civ3_game::biq::unit_type::UnitPrototype;
use civ3_game::city::{City, CityRef};
use civ3_game::game::Game;
use civ3_game::map::map::city_at;
use civ3_game::net::multiplayer::is_multiplayer;
use civ3_game::player::Leader;
use civ3_game::state::{find_city, find_unit, map, scenario};
use civ3_game::unit::{Unit, UnitRef};
use civ3_game::unit_id_list::UnitIdNode;

use crate::advisor_demographics::Demographics;
use crate::advisor_espionage::EspionageWindow;
use crate::advisor_spaceship::SpaceShipView;
use crate::advisor_wonders::WonderWindow;
use crate::advisors_form::AdvisorWindow;
use crate::civilopedia::Civilopedia;
use crate::context_menu::PullDown;
use crate::controls::list_part::name_list_construct;
use crate::controls::window::{window_hide, window_show};
use crate::diplomacy_form::DiplomacyWindow;
use crate::dispatch;
use crate::engine::form::Window;
use crate::engine::window::message_pump::pump_frame;
use crate::engine::window::window_tooltip::tooltip_hide;
use crate::game_menu::MainMenu;
use crate::game_popup::AdvisorMessagePopup;
use crate::main_screen::{Console, ConsoleMessage, GameInterface, NoticeAction};
use crate::palace_view::PalaceView;
use crate::popup::{BasePopup, Dialogs, GamePopup};
use crate::preferences_screen::PreferencesWindow;
use crate::screen_statics::Civ3PullDown;
use crate::screens::screen_fit::screen_fit_on_map;
use crate::state::UiCx;
use crate::victory_status::HistographView;

mod source_literals {
	pub const STR_ABANDONBASE: &[u8] = b"ABANDONBASE";
	pub const STR_BRACKET_PAREN: &[u8] = b"] [(";
	pub const STR_CIV_DESTROYED: &[u8] = b"CIV_DESTROYED";
	pub const STR_CIV_DESTROYED_BY_CIV: &[u8] = b"CIV_DESTROYED_BY_CIV";
	pub const STR_CIV_DESTROYED_BY_PLAYER: &[u8] = b"CIV_DESTROYED_BY_PLAYER";
	pub const STR_CIV_DESTROYED_BY_PLAYER_NO_MODAL: &[u8] = b"CIV_DESTROYED_BY_PLAYER_NO_MODAL";
	pub const STR_CLEAN_MAP_PREFS: &[u8] = b"CLEAN_MAP_PREFS";
	pub const STR_CLOSE_BRACE: &[u8] = b"}";
	pub const STR_GOTO_CITY: &[u8] = b"GOTO_CITY";
	pub const STR_OPEN_BRACE: &[u8] = b"{";
	pub const STR_OPEN_BRACKET: &[u8] = b"[";
	pub const STR_PAREN_BRACKET: &[u8] = b")]";
	pub const STR_SUMMARY_PREFIX: &[u8] = b"SUMMARY_";
	pub const STR_VERBOSE_PREFIX: &[u8] = b"VERBOSE_";
}

/// The debug bit that Console::end_human_turn holds while the person's
/// turn waits without a unit to move (0x004dfcf3, 0x004dfe11): the screen's
/// next unit leaves out its pause for a unit off the screen (0x004dbd70),
/// and the interface shows the turn's end (0x00554860, 0x00555f80).
pub const DEBUG_TURN_END: u32 = 0x02;

/// The debug unit popup's mode, whose click on a tile creates the unit.
const CREATE_UNIT: i32 = 12;

const NONE: u32 = 0xffff_ffff;

/// The distance the cycle orders units by, from the larger and the smaller
/// of the two differences: as map_distance's, with halves rounded toward 0.
fn cycle_distance(dx: i32, dy: i32) -> i32 {
	let big = if dx > dy { dx } else { dy };
	let small = if dx < dy { dx } else { dy };
	big - ((dx + dy) / 2 - small + 1) / 2
}

/// A unit type's name, its record's at 8.
fn type_name(cx: &UiCx<'_>, r#type: i32) -> Vec<u8> {
	scenario::unit_type(cx.gs, r#type).name.view().to_vec()
}

/// A label's text by its byte offset in the labels' table, empty where the
/// table does not hold it.
pub(crate) fn label_at(cx: &UiCx<'_>, offset: u32) -> Vec<u8> {
	label_or_none(cx, offset).unwrap_or_default()
}

/// A label's text by its byte offset in the labels' table, or none (the
/// text buffer's null) where the table does not hold it, for callees that
/// take the null as no text.
pub(crate) fn label_or_none(cx: &UiCx<'_>, offset: u32) -> Option<Vec<u8>> {
	civ3_game::state::labels::get(cx.gs, cx.es, offset).map(<[u8]>::to_vec)
}

fn screen<'a>(cx: &'a UiCx<'_>, id: WindowId) -> &'a Console {
	cx.ui.windows.part::<Console>(id)
}

fn screen_mut<'a>(cx: &'a mut UiCx<'_>, id: WindowId) -> &'a mut Console {
	cx.ui.windows.part_mut::<Console>(id)
}

/// The debug bits asked for `bit`, the network game's bits cleared first
/// in a network game.
fn debug(cx: &mut UiCx<'_>, bit: u32) -> bool {
	if is_multiplayer(cx.gs) {
		cx.gs.game.debug_bits &= !Game::DEBUG_BITS_CLEARED_IN_MULTIPLAYER;
	}
	cx.gs.game.debug_bits & bit == bit
}

/// A game popup of the frame (the original's ZeroFilled one): made,
/// constructed, given to `f`, then destructed and freed where the frame's
/// scope ends.
pub(crate) fn frame_popup<T>(cx: &mut UiCx<'_>, f: impl FnOnce(&mut UiCx<'_>, WindowId) -> T) -> T {
	let popup = cx.ui.windows.make::<GamePopup>(cx.es).id;
	GamePopup::construct(cx, popup);
	let result = f(cx, popup);
	GamePopup::destruct(cx, popup);
	cx.ui.windows.free(cx.es, popup);
	result
}

/// A popup's text from the game's script (`set_script_text`, its slot
/// 0x170).
fn set_script_text(cx: &mut UiCx<'_>, popup: WindowId, key: &[u8], choice: u32, flags: u32) -> i32 {
	let script = cx.ui.script_path.view().to_vec();
	dispatch::start_popup(cx, popup, &script, key, choice as i32, None, flags, None)
}

/// A popup's text from the game's script through its non-virtual call
/// (`form_set_text`).
fn form_set_text(
	cx: &mut UiCx<'_>,
	popup: WindowId,
	key: &[u8],
	choice: i32,
	field: Option<&[u8]>,
	flags: u32,
) -> i32 {
	let script = cx.ui.script_path.view().to_vec();
	BasePopup::form_set_text(cx, popup, &script, key, choice, field, flags, None)
}

/// The choices of a popup.
fn choices(cx: &UiCx<'_>, popup: WindowId) -> WindowId {
	cx.ui.windows.part::<BasePopup>(popup).choices_storage.id
}

impl Console {
	/// A message of the script's `key` shown on the map at (`x`, `y`)
	/// (0x004ed220), with the sound 0x17: in the first slot that shows none
	/// or whose message has been shown its time (that one hidden first);
	/// none where all 50 show one still. `flag` is the show's
	/// (ConsoleMessage::set) [guess: whether it centres the map on it].
	pub fn set_message(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32, key: &[u8], flag: i32) {
		civ3_game::audio_policy::play_civ_sound(&mut cx.rules(), 0x17);
		for k in 0..50 {
			let screen = &mut screen_mut(cx, id).console_messages[k];
			if screen.shown != 0 {
				// Shown its time: unsigned, as the clock wraps.
				if milliseconds().wrapping_sub(screen.shown_at) <= screen.duration {
					continue;
				}
				screen.shown = 0;
			}
			ConsoleMessage::set(cx, id, k, x, y, key, flag != 0);
			return;
		}
	}

	/// The unit the cycle selects next (0x004dbd70, C3X's
	/// Main_Screen_Form_find_next_unit_for_cycling): from the cursor on,
	/// round the list once, the first of the screen player's units that can
	/// move, or none, completed_unit_cycle set where it went round. Outside
	/// a network game, where the unit is not on the screen, the map's
	/// messages are waited out and, unless the debug bits say not to, the
	/// animator waits 300 ms. Of a unit that escorts others, the one at the
	/// end of its escort chain.
	pub fn ready_search(cx: &mut UiCx<'_>, id: WindowId) -> Option<UnitRef> {
		screen_mut(cx, id).completed_unit_cycle = 0;
		let mut start = screen(cx, id).cycle_cursor;
		let mut found = None;
		loop {
			let screen_data = screen_mut(cx, id);
			match screen_data.cycle_cursor {
				None => {
					screen_data.cycle_cursor = screen_data.selectable.first;
					start = screen_data.selectable.last;
				}
				Some(cursor) if Some(cursor) == screen_data.selectable.last => {
					screen_data.completed_unit_cycle = 1;
					screen_data.cycle_cursor = screen_data.selectable.first;
				}
				Some(cursor) => {
					screen_data.cycle_cursor = screen_data.selectable.nodes[cursor].next
				}
			}
			let Some(cursor) = screen_data.cycle_cursor else {
				break;
			};
			let node_id = screen_data.selectable.nodes[cursor].id;
			let screen_player = screen_data.screen_player;
			if let Some(unit) = find_unit(cx.gs, node_id)
				&& cx.gs.units[unit].owner == screen_player
				&& Unit::can_move(cx.gs, unit)
			{
				found = Some(unit);
				break;
			}
			let screen_data = screen_mut(cx, id);
			if screen_data.cycle_cursor == start {
				screen_data.completed_unit_cycle = 1;
				break;
			}
		}
		if !is_multiplayer(cx.gs) {
			let shown = found.is_some_and(|u| {
				let (x, y) = (cx.gs.units[u].x, cx.gs.units[u].y);
				screen(cx, id).tile_on_screen(cx.gs, x, y, 5, 7)
			});
			if !shown {
				// The map's messages that are being drawn [guess] waited out.
				for k in 0..50 {
					while screen(cx, id).console_messages[k].waiting != 0 {
						pump_frame(cx);
					}
				}
				if is_multiplayer(cx.gs) {
					cx.gs.game.debug_bits &= !Game::DEBUG_BITS_CLEARED_IN_MULTIPLAYER;
				}
				if cx.gs.game.debug_bits & DEBUG_TURN_END == 0 {
					screen_mut(cx, id).render.battle_shown |= 1;
					if !is_multiplayer(cx.gs) {
						crate::animator_state::ConsoleRender::wait_draw(cx, 300, 0);
					}
					screen_mut(cx, id).render.battle_shown &= !1;
				}
			}
		}
		if let Some(f) = found
			&& cx.gs.units[f].stack_move != 0
		{
			let mut u = f;
			if cx.gs.units[u].protected_unit() != -1 {
				loop {
					let next = cx.gs.units[u].protected_unit();
					u = find_unit(cx.gs, next).expect("an escort chain's unit");
					if cx.gs.units[u].protected_unit() == -1 {
						break;
					}
				}
			}
			found = Some(u);
		}
		found
	}

	/// The list of the screen player's units that cycle built anew
	/// (0x004dbfc0, C3X's Main_Screen_Form_assemble_selectable_units): from
	/// the middle of the tiles shown, the nearest unit not yet listed, then
	/// the one nearest to it, and so on; units that can bombard first,
	/// measured by map_distance_x, the others by the x difference wrapped
	/// by hand.
	pub fn update_ready_units(cx: &mut UiCx<'_>, id: WindowId) {
		for unit_id in 0..=cx.gs.unit_list.last {
			if let Some(unit_ref) = find_unit(cx.gs, unit_id) {
				cx.gs.units[unit_ref].in_selection_cycle = 0;
			}
		}
		let screen_data = screen_mut(cx, id);
		let mut node = screen_data.selectable.first;
		while let Some(n) = node {
			let next = screen_data.selectable.nodes[n].next;
			// A node's slot 0, its deleting destructor.
			UnitIdNode::delete_with(&mut screen_data.selectable.nodes, n, true);
			node = next;
		}
		screen_data.selectable.first = None;
		screen_data.selectable.last = None;
		screen_data.selectable.count = 0;
		let mut prev: Option<UnitRef> = None;
		loop {
			let (mut px, py);
			if let Some(p) = prev {
				px = cx.gs.units[p].x;
				py = cx.gs.units[p].y;
			} else {
				// The middle of the tiles shown, moved onto a tile (x and y
				// of the same parity): the original moves x for both.
				let screen_data = screen(cx, id);
				px = (screen_data.screen_tile_right + screen_data.screen_tile_left) / 2;
				py = (screen_data.screen_tile_bottom + screen_data.screen_tile_top) / 2;
				if (px ^ py) & 1 != 0 {
					if px & 1 != 0 {
						px -= 1;
					}
					if py & 1 != 0 {
						px += 1;
					}
				}
			}
			let screen_player = screen(cx, id).screen_player;
			let map = &cx.gs.scenario.map;
			let mut best = None;
			let (mut bombarder, mut other) = (false, false);
			let mut best_distance = 9999;
			for unit_id in 0..=cx.gs.unit_list.last {
				let Some(unit_ref) = find_unit(cx.gs, unit_id) else {
					continue;
				};
				let unit = &cx.gs.units[unit_ref];
				if unit.owner != screen_player || unit.in_selection_cycle != 0 {
					continue;
				}
				let d;
				if scenario::unit_type(cx.gs, unit.r#type).bombard_strength > 0 {
					let dx = wrapping_abs(map.distance_x(px, unit.x));
					let dy = wrapping_abs(map.distance_y(py, unit.y));
					d = cycle_distance(dx, dy);
					if bombarder && d >= best_distance {
						continue;
					}
					bombarder = true;
				} else {
					if bombarder {
						continue;
					}
					let mut dx = wrapping_abs(px - unit.x);
					if map.wrap_flags & civ3_game::map::Civ3World::WRAPS_X != 0
						&& dx > map.width / 2
					{
						dx = map.width - dx;
					}
					dx = wrapping_abs(dx);
					let dy = wrapping_abs(map.distance_y(py, unit.y));
					d = cycle_distance(dx, dy);
					if other && d >= best_distance {
						continue;
					}
					other = true;
				}
				best_distance = d;
				best = Some(unit_ref);
			}
			let Some(best) = best else {
				break;
			};
			cx.gs.units[best].in_selection_cycle = 1;
			let best_id = cx.gs.units[best].id;
			screen_mut(cx, id).selectable.insert_at_end(best_id);
			prev = Some(best);
		}
		let screen_data = screen_mut(cx, id);
		screen_data.cycle_cursor = None;
		screen_data.completed_unit_cycle = 0;
	}

	/// `unit` selected (0x004dba70, C3X's
	/// Main_Screen_Form_set_selected_unit), or none; nothing for the
	/// selected one, or one that moves with others in a network game. The
	/// selection's fields reset, a mode's target redone, the units' control
	/// refreshed and the map centred on it where it is off the screen. The
	/// cycle's cursor then goes to the unit's node, or with `regroup` the
	/// unit's id moves ahead of the first unit on its tile.
	pub fn set_active_unit(cx: &mut UiCx<'_>, id: WindowId, unit: Option<UnitRef>, regroup: u32) {
		if screen(cx, id).current_unit_holder.current_unit == unit {
			return;
		}
		if let Some(unit_ref) = unit
			&& cx.gs.units[unit_ref].stack_move != 0
			&& is_multiplayer(cx.gs)
		{
			return;
		}
		if let Some(old) = screen(cx, id).current_unit_holder.current_unit {
			cx.gs.units[old].selected = 0;
		}
		if let Some(unit_ref) = unit {
			cx.gs.units[unit_ref].selected = 1;
		}
		let screen_data = screen_mut(cx, id);
		screen_data.current_unit_holder.current_unit = unit;
		screen_data.site_unit = -1;
		if screen_data.dragging != 0 {
			screen_data.dragging = 0;
			screen_data.render.keep_cursor = 1;
		}
		screen_data.drag = [-1; 4];
		// The debug unit's mode outlasts the selection, which the turn's
		// loop also changes, so one popup can place several units.
		if screen_data.invalid_target_cursor != 0
			|| (screen_data.mode != 0 && screen_data.mode != CREATE_UNIT)
		{
			Console::mode_reset(cx, id);
			if screen(cx, id).mode != 0 {
				let (hot_x, hot_y) = (cx.ui.cursor_hot_x[0], cx.ui.cursor_hot_y[0]);
				Console::mode_cursor(cx, id, 0, hot_x, hot_y);
			}
			screen_mut(cx, id).mode_range = -1;
			let (mouse_x, mouse_y) = (screen(cx, id).mouse_x, screen(cx, id).mouse_y);
			let (tile_x, tile_y, on_map) = Console::pixel_to_tile(cx, id, mouse_x, mouse_y);
			if !on_map {
				Console::mode_target(cx, id, tile_x, tile_y);
				let mode = screen(cx, id).mode;
				if mode != 0 && mode != Window::ARROW_CURSOR {
					Console::mode_path(cx, id);
				}
			}
			screen_mut(cx, id).render.map_redraw = 1;
		}
		if screen(cx, id).loading == 0 {
			let gui = screen(cx, id).game_interface.id;
			dispatch::redraw(cx, gui);
		}
		if screen(cx, id).battle_just_ended != 0 {
			screen_mut(cx, id).battle_just_ended = 0;
		}
		let Some(cur) = screen(cx, id).current_unit_holder.current_unit else {
			return;
		};
		let (x, y) = (cx.gs.units[cur].x, cx.gs.units[cur].y);
		if !screen(cx, id).tile_on_screen(cx.gs, x, y, 4, 6) {
			screen_mut(cx, id).blink = 0;
			Console::center_on(cx, id, x, y, 0, 0);
			crate::engine::window::message_pump::game_prepare_screens(cx);
		}
		let cur_id = cx.gs.units[cur].id;
		let screen_data = screen_mut(cx, id);
		screen_data.cycle_cursor = screen_data.selectable.first;
		if regroup & 0xff == 0 {
			while let Some(c) = screen_data.cycle_cursor
				&& screen_data.selectable.nodes[c].id != cur_id
			{
				screen_data.cycle_cursor = screen_data.selectable.nodes[c].next;
			}
			return;
		}
		// The unit's id put in at the first unit on its tile, the cursor on
		// the node before that one, and the unit's later node taken out.
		let (cur_x, cur_y) = (cx.gs.units[cur].x, cx.gs.units[cur].y);
		while let Some(n) = screen(cx, id).cycle_cursor {
			let node_id = screen(cx, id).selectable.nodes[n].id;
			let on_tile = find_unit(cx.gs, node_id)
				.is_some_and(|u| cx.gs.units[u].x == cur_x && cx.gs.units[u].y == cur_y);
			let screen_data = screen_mut(cx, id);
			if on_tile {
				let cursor = screen_data.cycle_cursor;
				screen_data.selectable.insert_before(cur_id, cursor);
				screen_data.cycle_cursor = screen_data
					.cycle_cursor
					.and_then(|c| screen_data.selectable.nodes[c].prev);
				break;
			}
			screen_data.cycle_cursor = screen_data.selectable.nodes[n].next;
		}
		let screen_data = screen_mut(cx, id);
		let Some(cursor) = screen_data.cycle_cursor else {
			return;
		};
		let mut node = screen_data.selectable.nodes[cursor].next;
		while let Some(n) = node
			&& screen_data.selectable.nodes[n].id != cur_id
		{
			node = screen_data.selectable.nodes[n].next;
		}
		let Some(n) = node else {
			return;
		};
		let (prev, next) = (
			screen_data.selectable.nodes[n].prev,
			screen_data.selectable.nodes[n].next,
		);
		let list = &mut screen_data.selectable;
		if let Some(prev) = prev {
			list.nodes[prev].next = next;
			if let Some(next) = next {
				list.nodes[next].prev = Some(prev);
			} else {
				list.last = Some(prev);
			}
		} else if let Some(next) = next {
			list.nodes[next].prev = None;
			list.first = Some(next);
		} else {
			list.first = None;
			list.last = None;
		}
		UnitIdNode::delete_with(&mut list.nodes, n, true);
		list.count -= 1;
	}

	/// The person's turn on the main screen, until it ends (0x004dfb90).
	/// The screen player's units skip their turn where its leader sits the
	/// turn out, as Console::player_sits_out and Console::skip_units
	/// do it, which the original inlines (0x004dfba9 to 0x004dfc31), and the
	/// units that cycle are listed anew. Then, while the turn waits and the
	/// game does not quit, a round: the next unit selected; where the cycle
	/// went round, the units' standing orders carried out with none
	/// selected, and the unit selected again; the next unit selected where
	/// none is; a tutorial's lessons outside a network game. Without a unit,
	/// the moves waited out while the debug bits show the turn's end, and
	/// the turn ends where the person does not always wait at its end and a
	/// unit was selected in an earlier round, or where turns are still to
	/// end so (turns_ended_unmoved, one fewer). With one, while it can move,
	/// the turn waits and the game does not quit: a frame of the message
	/// pump, the unit's turn (Unit::ai_take_turn) and the moves waited out,
	/// until none is selected. A frame of the pump ends the round. At the
	/// end no unit is selected and, unless the game quits or a load resumes
	/// the turn, the units' standing orders carried out, then the workers'
	/// jobs.
	pub fn end_human_turn(cx: &mut UiCx<'_>, id: WindowId) {
		fn quitting(cx: &UiCx<'_>) -> bool {
			cx.gs.quit_game != 0
		}
		fn select_next(cx: &mut UiCx<'_>, id: WindowId) {
			let next = Console::ready_search(cx, id);
			Console::set_active_unit(cx, id, next, 0);
		}
		fn run_orders(cx: &mut UiCx<'_>, id: WindowId, jobs: bool) {
			let player = screen(cx, id).screen_player;
			Leader::ai_move_units(&mut cx.rules(), player, jobs);
		}
		fn moving(cx: &UiCx<'_>) -> bool {
			cx.ui.animator().moving_count > 0
		}
		let screen_player = screen(cx, id).screen_player;
		screen_mut(cx, id).turn_waiting = 1;
		if Console::player_sits_out(cx, screen_player) != 0 {
			Console::skip_units(cx, screen_player);
		}
		Console::update_ready_units(cx, id);
		let mut moved = false;
		while screen(cx, id).turn_waiting != 0 && !quitting(cx) {
			select_next(cx, id);
			if screen(cx, id).completed_unit_cycle != 0 {
				let current = screen(cx, id).current_unit_holder.current_unit;
				Console::set_active_unit(cx, id, None, 0);
				run_orders(cx, id, false);
				Console::set_active_unit(cx, id, current, 0);
			}
			if screen(cx, id).current_unit_holder.current_unit.is_none() {
				select_next(cx, id);
			}
			if !is_multiplayer(cx.gs) && cx.gs.tutorial.active != 0 {
				civ3_game::tutorial::Civ3Tutorial::do_tutorial(&mut cx.rules());
			}
			if screen(cx, id).current_unit_holder.current_unit.is_none() {
				cx.gs.game.debug_bits |= DEBUG_TURN_END;
				while moving(cx) {
					crate::animator_state::ConsoleRender::update_states(cx);
				}
				let turns_ended = cx.ui.turns_ended_unmoved;
				if cx.gs.game.preferences & Game::WAIT_AT_TURN_END == 0
					&& (moved || turns_ended > 0)
				{
					screen_mut(cx, id).turn_waiting = 0;
					if turns_ended > 0 {
						cx.ui.turns_ended_unmoved -= 1;
					}
				}
			} else {
				moved = true;
				loop {
					let current = screen(cx, id).current_unit_holder.current_unit;
					let can_move = current.is_some_and(|u| Unit::can_move(cx.gs, u));
					if !can_move || screen(cx, id).turn_waiting == 0 || quitting(cx) {
						break;
					}
					// A new resolution taken before the wait for input.
					screen_fit_on_map(cx);
					pump_frame(cx);
					if let Some(u) = screen(cx, id).current_unit_holder.current_unit {
						Unit::ai_take_turn(&mut cx.rules(), u);
					}
					while moving(cx) {
						crate::animator_state::ConsoleRender::update_states(cx);
					}
					if screen(cx, id).current_unit_holder.current_unit.is_none() {
						break;
					}
				}
			}
			// A new resolution taken before the wait for input.
			screen_fit_on_map(cx);
			pump_frame(cx);
		}
		Console::set_active_unit(cx, id, None, 0);
		if !quitting(cx) && screen(cx, id).loading == 0 {
			run_orders(cx, id, false);
			run_orders(cx, id, true);
		}
		cx.gs.game.debug_bits &= !DEBUG_TURN_END;
		screen_mut(cx, id).turn_waiting = 0;
	}

	/// Whether the screen player abandons `city` for a unit of `type` that
	/// takes its last citizen (0x004da120): the script's ABANDONBASE popup
	/// with the city's and the type's names, shown on the stack; its
	/// choice.
	pub fn ask_abandon_city(cx: &mut UiCx<'_>, r#type: i32, city: CityRef) -> i32 {
		frame_popup(cx, |cx, popup| {
			let name = cx.gs.cities[city].name.view().to_vec();
			text_param_string(cx.es, 0, &name, NONE as i32, NONE as i32);
			let type_name = type_name(cx, r#type);
			text_param_string(cx.es, 1, &type_name, NONE as i32, NONE as i32);
			set_script_text(cx, popup, source_literals::STR_ABANDONBASE, NONE, 0);
			BasePopup::exec(cx, popup, 0, None)
		})
	}

	/// A key the main screen takes (0x004e05f0, C3X's
	/// Main_Screen_Form_handle_key_down): `ch` its character, `key` its
	/// virtual key with the modifiers' bits 0x10000 (Shift, whose letters
	/// are upper case) and 0x20000 (Ctrl: Ctrl+S saves, Ctrl+Q retires). 1.
	pub fn handle_key_click(cx: &mut UiCx<'_>, id: WindowId, ch: i32, key: i32) -> i32 {
		let mut ch = ch;
		let mut key = key;
		let city_form = cx.ui.city_management.id;
		if Window::shown(cx, city_form) != 0 {
			return 1;
		}
		crate::popup::tutorial_popup::tutorial_key_check(cx);
		crate::popup::popup::popup_form(cx);
		tooltip_hide(cx);
		let gui = screen(cx, id).game_interface.id;
		reset_gui_timer(cx, gui);
		if cx.gs.quit_game != 0 {
			return 1;
		}
		if cx.ui.main_menu_shown != 0 {
			match key {
				0x0d => {
					let line = screen(cx, id).main_menu_line;
					crate::screens::main_menu::main_menu_pick(cx, line);
				}
				0x26 => {
					let line = screen(cx, id).main_menu_line - 1;
					screen_mut(cx, id).main_menu_line = if line < 0 { 0 } else { line };
					crate::screens::main_menu::main_menu_draw(cx);
				}
				0x28 => {
					let line = screen(cx, id).main_menu_line + 1;
					screen_mut(cx, id).main_menu_line = if line > 10 { 10 } else { line };
					crate::screens::main_menu::main_menu_draw(cx);
				}
				0x1b => {
					screen_mut(cx, id).main_menu_line = 10;
					crate::screens::main_menu::main_menu_pick(cx, 10);
				}
				_ => {}
			}
			return 1;
		}
		if is_multiplayer(cx.gs) {
			crate::net::mp_keys::key_down(cx, ch, key);
			return 1;
		}
		let ctrl = key & 0x20000 != 0;
		let shift = key & 0x10000 != 0;
		key &= !0x30000;
		ch = if (i32::from(b'A')..=i32::from(b'Z')).contains(&key) {
			key
		} else {
			ch
		};
		if let Ok(b) = u8::try_from(ch) {
			ch = i32::from(if shift {
				b.to_ascii_uppercase()
			} else {
				b.to_ascii_lowercase()
			});
		}
		if !shift {
			let menu = cx.ui.right_click_menu.id;
			PullDown::close(cx, menu);
		}
		if cx.es.key_swallowed != 0 {
			cx.es.key_swallowed = 0;
			return 1;
		}
		if cx.ui.keys_off != 0 {
			return 1;
		}
		let menu = cx.ui.right_click_menu.id;
		if civ3_window::input::is_key_down(cx, 0x10)
			&& cx.ui.windows.part::<Civ3PullDown>(menu).scroll.split != 0
		{
			// Shift, with the right-click menu split into pages (its
			// scroll's 0x8), turns the scroll's direction round and shows it
			// on its More item (-2).
			let scroll = &mut cx.ui.windows.part_mut::<Civ3PullDown>(menu).scroll;
			let dir = if scroll.direction >= 0 { -1 } else { 1 };
			scroll.direction = dir;
			let state = cx.ui.menu_scroll_arrows[usize::from(dir > 0)];
			PullDown::add_item_sprite(cx, menu, -2, Some(state));
			let item = PullDown::id_to_index(cx, menu, -2) as u32;
			PullDown::draw_item(cx, menu, item as i32, 0);
		}
		if key == 0 || key == 0x12 {
			return 1;
		}
		if key == 0x1b {
			if debug(cx, 1) {
				cx.gs.game.debug_bits &= !1;
				dispatch::redraw(cx, id);
				return 1;
			}
			dispatch::redraw(cx, id);
			dispatch::redraw(cx, gui);
			Console::cancel(cx, id);
			return 1;
		}
		if key == 0x0d {
			let notice = cx.ui.advisor_message_popup.id;
			if Window::shown(cx, notice) != 0 {
				stop_notice_timer(cx, notice);
				window_hide(cx, notice);
				if let Some(companion) = cx.ui.windows.window(notice).companion {
					dispatch::hide(cx, companion);
				}
				cx.ui.windows.part_mut::<AdvisorMessagePopup>(notice).flags |= 1;
			}
			if debug(cx, 2) || shift {
				Console::set_active_unit(cx, id, None, 0);
				screen_mut(cx, id).turn_waiting = 0;
				return 1;
			}
			let zoom_city = cx.ui.zoom_city;
			if zoom_city != -1
				&& let Some(city) = find_city(cx.gs, zoom_city)
				&& u32::from(cx.gs.cities[city].owner) == cx.ui.screen_player() as u32
			{
				City::zoom_to(&mut cx.rules(), city, 0);
				return 1;
			}
			let Some(cur) = screen(cx, id).current_unit_holder.current_unit else {
				return 1;
			};
			let Some(city) = city_at(cx.gs, cx.gs.units[cur].x, cx.gs.units[cur].y) else {
				return 1;
			};
			if !debug(cx, 8) && i32::from(cx.gs.cities[city].owner) != screen(cx, id).screen_player
			{
				return 1;
			}
			City::zoom_to(&mut cx.rules(), city, 0);
			return 1;
		}
		if key == 0x08 {
			let control = cx.ui.windows.part::<GameInterface>(gui).units_control;
			GameInterface::toggle_units_control(cx, gui, control ^ 1);
			return 1;
		}
		if (0x70..=0x7a).contains(&key) {
			match key {
				0x70 => {
					if shift {
						if is_multiplayer(cx.gs) {
							return 1;
						}
						if debug(cx, 4) {
							Console::debug_key(cx, id);
						}
						return 1;
					}
					let advisors = cx.ui.advisors.id;
					AdvisorWindow::open_advisor(cx, advisors, 0);
				}
				0x71..=0x75 => {
					let advisors = cx.ui.advisors.id;
					AdvisorWindow::open_advisor(cx, advisors, key - 0x70);
				}
				0x76 => {
					let wonders = cx.ui.wonders_screen.id;
					WonderWindow::show(cx, wonders);
				}
				0x77 => {
					let status = cx.ui.histograph_view.id;
					HistographView::show(cx, status);
				}
				0x78 => {
					if cx.gs.scenario.game_setup.is_scenario != 0 {
						return 1;
					}
					let view = cx.ui.palace_view.id;
					let player = screen(cx, id).screen_player;
					PalaceView::show(cx, view, player);
				}
				0x79 => {
					let spaceship = cx.ui.spaceship_screen.id;
					SpaceShipView::update(cx, spaceship, 0);
				}
				_ => {
					let demographics = cx.ui.demographics.id;
					Demographics::show(cx, demographics);
				}
			}
			return 1;
		}
		if key == 0x2e {
			if cx.ui.windows.part::<GameInterface>(gui).open != 0 {
				GameInterface::hide_interface(cx, gui, 0);
			} else {
				let buttons = {
					let interface = cx.ui.windows.part::<GameInterface>(gui);
					[
						interface.civilopedia_button.id,
						interface.menu_button.id,
						interface.advisors_button.id,
					]
				};
				for b in buttons {
					dispatch::show(cx, b, 0);
				}
				if cx.ui.windows.part::<GameInterface>(gui).open == 0 {
					cx.ui.windows.part_mut::<GameInterface>(gui).open = 1;
					dispatch::redraw(cx, gui);
				} else {
					window_show(cx, gui, 0);
				}
			}
		}
		if civ3_window::input::is_key_toggled(0x90) {
			// Num Lock: the arrows move the map by a screen's tiles.
			let (x, y) = (screen(cx, id).scroll_x, screen(cx, id).scroll_y);
			let (w, h) = Console::tile_size(cx, id);
			let (mut to_x, mut to_y) = (x, y);
			let arrow = match key {
				0x25 => {
					to_x = x - w;
					true
				}
				0x26 => {
					to_y = y - h;
					true
				}
				0x27 => {
					to_x = x + w;
					true
				}
				0x28 => {
					to_y = y + h;
					true
				}
				_ => false,
			};
			if arrow {
				Console::set_scroll_position(cx, id, to_x, to_y, 0);
				return 1;
			}
		}
		// The keypad's and the arrows' directions.
		let direction = match key {
			0x21 | 0x69 => 1,
			0x27 | 0x66 => 2,
			0x22 | 0x63 => 3,
			0x28 | 0x62 => 4,
			0x23 | 0x61 => 5,
			0x25 | 0x64 => 6,
			0x24 | 0x67 => 7,
			0x26 | 0x68 => 8,
			_ => 0,
		};
		let selected = screen(cx, id).current_unit_holder.current_unit;
		if Console::move_unit(cx, id, selected, direction, false) {
			return 1;
		}
		on_character(cx, id, ch, ctrl)
	}

	/// A civilization destroyed, as the screen's player hears of it
	/// (0x004dce90). The texts' parameters: the dead one's noun, the
	/// killer's adjective (none for the barbarians), the screen player's
	/// title and the dead one's culture level. The killer's own screen shows
	/// CIV_DESTROYED_BY_PLAYER, whose first answer opens the foreign
	/// advisor; in a network game the game's popup shows
	/// CIV_DESTROYED_BY_PLAYER_NO_MODAL instead. Any other screen gets the
	/// screen's popup set to VERBOSE_ and a summary SUMMARY_ of
	/// CIV_DESTROYED_BY_CIV (by a killer it has met) or CIV_DESTROYED, whose
	/// click opens the advisor. A dead one that was in play gives the
	/// killer's palace its upgrade 0x8000000. The popup and the keys' texts
	/// are the original's locals, 0x26c0, 0x2700 and 0x2740 below the entry
	/// esp.
	pub fn report_player_elimination(cx: &mut UiCx<'_>, id: WindowId, dead: i32, killer: i32) {
		let mut key = FixedString::<64>::new();
		let mut text = FixedString::<64>::new();
		// The text's parameters' two -1s go first, the names' calls below
		// them.
		let noun = Leader::civ_noun(&mut cx.rules(), dead);
		text_param_string(cx.es, 0, &noun, -1, -1);
		if killer > 0 {
			let adjective = Leader::civ_adjective(cx.gs, killer);
			text_param_string(cx.es, 1, &adjective, -1, -1);
		}
		let screen_data = screen(cx, id).screen_player;
		let gov = cx.gs.players[screen_data as usize].government;
		let gender = Leader::leader_gender(cx.gs, screen_data);
		let title =
			civ3_game::player::player_names::leader_title(&mut cx.rules(), gov, gender).to_vec();
		text_param_string(cx.es, 2, &title, -1, -1);
		let level = cx.gs.players[dead as usize].culture.level;
		let level_name = cx
			.gs
			.scenario
			.rules
			.culture_level_names
			.as_ref()
			.expect("the rules' culture levels")[level as usize]
			.text
			.view()
			.to_vec();
		text_param_string(cx.es, 3, &level_name, -1, -1);
		if killer == screen(cx, id).screen_player {
			frame_popup(cx, |cx, popup| {
				if is_multiplayer(cx.gs) {
					let form = crate::popup::popup::popup_form(cx);
					form_set_text(
						cx,
						form,
						source_literals::STR_CIV_DESTROYED_BY_PLAYER_NO_MODAL,
						NONE as i32,
						None,
						0x4000,
					);
					BasePopup::exec(cx, form, 0, None);
				} else {
					set_script_text(
						cx,
						popup,
						source_literals::STR_CIV_DESTROYED_BY_PLAYER,
						NONE,
						0,
					);
					if BasePopup::exec(cx, popup, 0, None) as u32 == 0 {
						let advisors = cx.ui.advisors.id;
						AdvisorWindow::open_advisor(cx, advisors, 3);
					}
				}
			});
		} else {
			let met = killer > 0
				&& cx.gs.players[screen_data as usize].contact[killer as usize]
					& Leader::HAS_CONTACT
					!= 0;
			key.assign(if met {
				source_literals::STR_CIV_DESTROYED_BY_CIV
			} else {
				source_literals::STR_CIV_DESTROYED
			});
			text.assign(source_literals::STR_VERBOSE_PREFIX);
			text.append(key.view());
			let notice_window = cx
				.ui
				.windows
				.part::<GameInterface>(screen(cx, id).game_interface.id)
				.notice_window
				.id;
			let script = cx.ui.script_path.view().to_vec();
			dispatch::start_popup(cx, notice_window, &script, text.view(), -1, None, 0, None);
			text.assign(source_literals::STR_SUMMARY_PREFIX);
			text.append(key.view());
			let gui = screen(cx, id).game_interface.id;
			GameInterface::show_advisor_message(
				cx,
				gui,
				text.view(),
				Some(NoticeAction::CivDestroyed),
			);
		}
		if cx.gs.players[dead as usize].id != 0 {
			cx.gs.palaces[killer as usize].earn_upgrade(0x8000000);
		}
	}

	/// The clean map's preferences' popup (Ctrl-N, 0x004ec5a0): a popup on
	/// the stack where the original has it (CLEAN_MAP_PREFS), its boxes
	/// checked by the map's bits; what was chosen becomes the map's bits and
	/// the game's, which the setup's file keeps. With the clean map on, the
	/// map is drawn anew where they changed; else it is turned on and the
	/// screen redrawn.
	pub fn set_map_clean_prefs(cx: &mut UiCx<'_>, id: WindowId) {
		frame_popup(cx, |cx, popup| {
			let old = cx.gs.scenario.map.renderer.clean_map_layers;
			form_set_text(
				cx,
				popup,
				source_literals::STR_CLEAN_MAP_PREFS,
				-1,
				None,
				0x41,
			);
			for (k, &bits) in CLEAN_MAP_BOXES.iter().enumerate() {
				let checked = BasePopup::is_checked(cx, popup);
				let bit = 1u32 << k;
				BasePopup::set_checked(
					cx,
					popup,
					if old & bits != 0 {
						checked | bit
					} else {
						checked & !bit
					},
				);
			}
			if BasePopup::exec(cx, popup, 0, None) >= 0 {
				let mut bits = old;
				for (k, &box_bits) in CLEAN_MAP_BOXES.iter().enumerate() {
					let checked = BasePopup::is_checked(cx, popup);
					bits = if (checked >> k) & 1 != 0 {
						bits | box_bits
					} else {
						bits & !box_bits
					};
				}
				cx.gs.scenario.map.renderer.clean_map_layers = bits;
				cx.gs.new_game.clean_map = bits;
				civ3_game::prefs::write_setup(&mut cx.rules());
				let network = |cx: &mut UiCx<'_>| {
					if is_multiplayer(cx.gs) {
						cx.gs.game.debug_bits &= !0x0c;
					}
				};
				network(cx);
				if cx.gs.game.debug_bits & CLEAN_MAP_ON != 0 {
					if bits != old {
						screen_mut(cx, id).render.map_redraw = 1;
					}
				} else {
					cx.gs.scenario.map.renderer.clean_map_layers = cx.gs.new_game.clean_map;
					network(cx);
					toggle_debug_clean_map(cx);
					dispatch::redraw(cx, id);
				}
			}
		});
	}

	/// The clean map turned on or off (Ctrl-M's, the game menu's): the
	/// map's bits the game's, the network game's debug bits 2 and 3
	/// cleared, the debug bit of the clean map toggled, and the screen
	/// redrawn (its slot 0x124, a tail call), as the clean map's popup does
	/// where it was off.
	pub fn toggle_clean_map(cx: &mut UiCx<'_>, id: WindowId) {
		cx.gs.scenario.map.renderer.clean_map_layers = cx.gs.new_game.clean_map;
		if is_multiplayer(cx.gs) {
			cx.gs.game.debug_bits &= !0x0c;
		}
		toggle_debug_clean_map(cx);
		dispatch::redraw(cx, id);
	}

	/// The game menu's load: where the turn waits for its end, the Load
	/// dialog; where it loaded nothing, the start's preparation where one is
	/// pending, the map's zoom from the preferences, and the map to be drawn
	/// anew.
	pub fn load_game(cx: &mut UiCx<'_>, id: WindowId) {
		if screen(cx, id).turn_waiting == 0 {
			return;
		}
		load_and_zoom(cx, id);
	}

	/// The popup of the cities the screen's player knows of (L,
	/// 0x004ecbd0): the cities on tiles the screen's player has explored, by
	/// name (a name list on the stack sorts them), another player's within
	/// brackets and its owner after it, a capital's name within braces; or a
	/// text that there are none. The city picked is centred on. The list
	/// and the popup are where the original has them.
	pub fn locate_city(cx: &mut UiCx<'_>, id: WindowId) {
		const NO_CITIES: u32 = 0x7dc;
		const TITLE: u32 = 0x7d8;
		let mut list = NameList::default();
		name_list_construct(cx.es, &mut list);
		frame_popup(cx, |cx, popup| {
			BasePopup::clear_choices(cx, popup, 0x42, 0);
			let mut empty = true;
			let screen_player = screen(cx, id).screen_player;
			let seer = cx.gs.players[screen_player as usize].id;
			for city_id in 0..=cx.gs.city_list.last {
				let Some(city) = cx.gs.city_list.object(city_id) else {
					continue;
				};
				let (x, y) = (
					i32::from(cx.gs.cities[city].x),
					i32::from(cx.gs.cities[city].y),
				);
				let t = map::tile_at(cx.gs, x, y);
				if cx.gs.tiles[t].explored & (1u32 << (seer & 0x1f)) == 0 {
					continue;
				}
				list.name = Some(cx.gs.cities[city].name.view().to_vec());
				list.pending_metadata = civ3_engine::timer::Word::Integer(0);
				list.tag = 0;
				list.add(cx.es, city_id);
				empty = false;
			}
			if empty {
				let text = label_or_none(cx, NO_CITIES);
				BasePopup::add_text(cx, popup, text.as_deref(), false);
			} else {
				list.sort(cx.es, 0);
				list.list.rewind();
				let at_cursor = |cx: &UiCx<'_>, list: &NameList| list.cursor_id(cx.es);
				for _ in 0..list.list.count {
					let city = cx
						.gs
						.city_list
						.object(at_cursor(cx, &list))
						.expect("a listed city");
					let mut text = Vec::new();
					let owner = i32::from(cx.gs.cities[city].owner);
					let others = owner != screen_player;
					let capital = cx.gs.cities[city].id == cx.gs.players[owner as usize].capital;
					if others {
						text.extend_from_slice(source_literals::STR_OPEN_BRACKET);
					}
					if capital {
						text.extend_from_slice(source_literals::STR_OPEN_BRACE);
					}
					text.extend_from_slice(cx.gs.cities[city].name.view());
					if capital {
						text.extend_from_slice(source_literals::STR_CLOSE_BRACE);
					}
					if others {
						text.extend_from_slice(source_literals::STR_BRACKET_PAREN);
						text.extend_from_slice(&Leader::civ_formal_name(&mut cx.rules(), owner));
						text.extend_from_slice(source_literals::STR_PAREN_BRACKET);
					}
					cx.es.temp_str.assign(&text);
					let text = cx.es.temp_str.view().to_vec();
					let id_at = at_cursor(cx, &list);
					let choices = choices(cx, popup);
					Dialogs::add_choice(cx, choices, Some(&text), id_at);
					list.next(cx.es);
				}
			}
			let text = label_or_none(cx, TITLE);
			BasePopup::set_title(cx, popup, text.as_deref());
			let picked = BasePopup::exec(cx, popup, 0, None);
			if picked >= 0
				&& let Some(city) = cx.gs.city_list.object(picked)
			{
				let (x, y) = (
					i32::from(cx.gs.cities[city].x),
					i32::from(cx.gs.cities[city].y),
				);
				Console::center_on(cx, id, x, y, 0, 0);
			}
		});
		list.destruct(cx.es);
	}

	/// The popup of the cities `unit` can go to (Console::go_to_city's,
	/// 0x004eb9c0); the one picked is its go-to's end, or an air unit's
	/// base: a land unit's on its landmass; a sea unit's beside a water
	/// landmass of those beside it, or beside its own where it is on one but
	/// none beside it is; an air unit's it can rebase to (GOTO_CITY, by name,
	/// a name list on the stack sorting them).
	pub fn goto_city_dialog(cx: &mut UiCx<'_>, id: WindowId, unit: Option<UnitRef>) {
		const SEA_LABEL: u32 = 0x7e8;
		const AIR_LABEL: u32 = 0x7e0;
		const LAND_LABEL: u32 = 0x7e4;
		let mut landmasses = [0i32; 8];
		let mut list = NameList::default();
		name_list_construct(cx.es, &mut list);
		let Some(unit) = unit else {
			list.destruct(cx.es);
			return;
		};
		let tile = |cx: &UiCx<'_>, x: i32, y: i32| {
			let map = &cx.gs.scenario.map;
			let index = (((map.width >> 1) as u32).wrapping_mul(y as u32)
				+ (u32::from(x as u16) >> 1))
				& 0xffff;
			map.tile(cx.gs, index as i32)
		};
		let landmass =
			|cx: &UiCx<'_>, x: i32, y: i32| i32::from(cx.gs.tiles[tile(cx, x, y)].continent());
		let water = |cx: &UiCx<'_>, x: i32, y: i32| cx.gs.tiles[tile(cx, x, y)].is_water();
		let neighbor = |cx: &UiCx<'_>, k: i32, x: i32, y: i32| {
			let (offset_x, offset_y) = civ3_game::map::map::neighbor_offset(k);
			let map = &cx.gs.scenario.map;
			(map.wrap_x(x + offset_x), map.wrap_y(y + offset_y))
		};
		let (x, y) = (cx.gs.units[unit].x, cx.gs.units[unit].y);
		let kind = scenario::unit_type(cx.gs, cx.gs.units[unit].r#type).unit_class;
		let mut count = 0usize;
		// A sea unit off the land's waters: the water landmasses beside it.
		let largest_sea = cx.gs.scenario.map.largest_sea;
		if kind == UnitPrototype::SEA && (largest_sea == -1 || landmass(cx, x, y) < largest_sea) {
			for k in 1..9 {
				let (nx, ny) = neighbor(cx, k, x, y);
				if !cx.gs.scenario.map.in_bounds(nx, ny) || !water(cx, nx, ny) {
					continue;
				}
				let here = landmass(cx, nx, ny);
				if landmasses[..count].contains(&here) {
					continue;
				}
				// Past the eight dwords the original's frame keeps them in,
				// the landmasses run into its other locals; a tile has
				// eight neighbours, so they never do.
				landmasses[count] = here;
				count += 1;
			}
		}
		frame_popup(cx, |cx, popup| {
			form_set_text(cx, popup, source_literals::STR_GOTO_CITY, -1, None, 0x40);
			let screen_player = screen(cx, id).screen_player;
			let mut empty = true;
			for city_id in 0..=cx.gs.city_list.last {
				let Some(city) = cx.gs.city_list.object(city_id) else {
					continue;
				};
				if i32::from(cx.gs.cities[city].owner) != screen_player {
					continue;
				}
				let (city_x, city_y) = (
					i32::from(cx.gs.cities[city].x),
					i32::from(cx.gs.cities[city].y),
				);
				let mut add = |cx: &mut UiCx<'_>, list: &mut NameList| {
					list.name = Some(cx.gs.cities[city].name.view().to_vec());
					list.pending_metadata = civ3_engine::timer::Word::Integer(0);
					list.tag = 0;
					empty = false;
					list.add(cx.es, city_id);
				};
				if kind == UnitPrototype::LAND {
					if landmass(cx, city_x, city_y) as i16 == landmass(cx, x, y) as i16 {
						add(cx, &mut list);
					}
				} else if kind == UnitPrototype::SEA {
					let mut open = true;
					for k in 1..9 {
						let (nx, ny) = neighbor(cx, k, city_x, city_y);
						let map = &cx.gs.scenario.map;
						if nx < 0 || nx >= map.width || ny < 0 || ny >= map.height || !open {
							continue;
						}
						if !water(cx, nx, ny) {
							continue;
						}
						if count != 0 {
							for &land in &landmasses[..count] {
								if landmass(cx, nx, ny) == land {
									add(cx, &mut list);
									open = false;
								}
							}
						} else if landmass(cx, nx, ny) as i16 == landmass(cx, x, y) as i16 {
							add(cx, &mut list);
							open = false;
						}
					}
				} else if kind == UnitPrototype::AIR
					&& Unit::valid_rebase_target(cx.gs, unit, city_x, city_y)
				{
					add(cx, &mut list);
				}
			}
			if empty {
				let at = if kind == UnitPrototype::SEA {
					SEA_LABEL
				} else if kind == UnitPrototype::AIR {
					AIR_LABEL
				} else {
					LAND_LABEL
				};
				let text = label_or_none(cx, at);
				BasePopup::add_text(cx, popup, text.as_deref(), false);
			} else {
				list.sort(cx.es, 0);
				list.list.rewind();
				for _ in 0..list.list.count {
					let (city_id, text) = if list.list.first.is_some() {
						(
							list.cursor_id(cx.es),
							list.cursor_name(cx.es).map(<[u8]>::to_vec),
						)
					} else {
						(0, None)
					};
					let choices = choices(cx, popup);
					Dialogs::add_choice(cx, choices, text.as_deref(), city_id);
					list.next(cx.es);
				}
			}
			let picked = BasePopup::exec(cx, popup, 0, None);
			if let Some(city) = cx.gs.city_list.object(picked)
				&& !empty
			{
				let (city_x, city_y) = (
					i32::from(cx.gs.cities[city].x),
					i32::from(cx.gs.cities[city].y),
				);
				if kind == UnitPrototype::AIR {
					if is_multiplayer(cx.gs) {
						let unit_id = cx.gs.units[unit].id;
						crate::net::senders::send_cursor_action(cx, unit_id, city_x, city_y, 4);
					} else {
						Unit::rebase(&mut cx.rules(), unit, city_x, city_y);
					}
				} else if is_multiplayer(cx.gs) {
					crate::net::senders::send_goto(cx, unit, city_x, city_y);
				} else {
					Unit::set_orders(&mut cx.rules(), unit, Unit::GO_TO);
					cx.gs.units[unit].goto_x = city_x;
					cx.gs.units[unit].goto_y = city_y;
				}
			}
		});
		list.destruct(cx.es);
	}
}

/// The clean map popup's check boxes in order, each with the clean map's
/// bits it stands for (the first the three of 1 to 3 together).
const CLEAN_MAP_BOXES: [u32; 13] = [
	0xe, 0x10, 0x4000, 0x20, 0x80, 0x400, 0x800, 0x1000, 0x40, 0x8000, 0x200, 0x2000, 0x10000,
];
/// The debug bit of the clean map's being on.
const CLEAN_MAP_ON: u32 = 1;

fn toggle_debug_clean_map(cx: &mut UiCx<'_>) {
	let bits = cx.gs.game.debug_bits;
	cx.gs.game.debug_bits = if bits & CLEAN_MAP_ON != 0 {
		bits & !CLEAN_MAP_ON
	} else {
		bits | CLEAN_MAP_ON
	};
}

/// The Load dialog; where it loaded nothing, the start's preparation where
/// one is pending, the map's zoom from the preferences, and the map to be
/// drawn anew.
fn load_and_zoom(cx: &mut UiCx<'_>, id: WindowId) {
	if crate::game::save::save_dialogs::load_game_dialog(cx, None) as u32 != 0 {
		return;
	}
	if cx.gs.start_pending != 0 {
		civ3_game::turn_loop::game_prepare_start(&mut cx.rules());
	}
	let zoom = civ3_game::prefs::read_int(&mut cx.rules(), literals::STR_MAP_ZOOM, 0, 0) as u32;
	cx.gs.scenario.map_zoomed = u8::from(zoom != 0);
	screen_mut(cx, id).render.map_redraw = 1;
}

/// The interface's timer reset, as each of its pointer's slots and the
/// screen's keys do first.
pub(crate) fn reset_gui_timer(cx: &mut UiCx<'_>, gui: WindowId) {
	cx.engine(|calls, ui| {
		let graphics = civ3_engine::pcx::BufferOwner::es(calls).jgl;
		ui.windows
			.part_mut::<GameInterface>(gui)
			.timer
			.reset(graphics, calls);
	});
}

fn stop_notice_timer(cx: &mut UiCx<'_>, notice: WindowId) {
	cx.engine(|calls, ui| {
		let graphics = civ3_engine::pcx::BufferOwner::es(calls).jgl;
		ui.windows
			.part_mut::<AdvisorMessagePopup>(notice)
			.timer
			.stop(graphics, calls);
	});
}

/// The tile of a unit, by map_tile's index.
fn tile_of(cx: &UiCx<'_>, unit: UnitRef) -> civ3_game::map::TileRef {
	let map = &cx.gs.scenario.map;
	let unit_data = &cx.gs.units[unit];
	let index = (((map.width >> 1) as u32).wrapping_mul(unit_data.y as u32)
		+ (((unit_data.x as u32) & 0xffff) >> 1))
		& 0xffff;
	map.tile(cx.gs, index as i32)
}

/// The keys of characters (Console::handle_key_click's switch on `ch`): 1.
fn on_character(cx: &mut UiCx<'_>, id: WindowId, ch: i32, ctrl: bool) -> i32 {
	let cur = screen(cx, id).current_unit_holder.current_unit;
	let issue_for = |cx: &mut UiCx<'_>, command: u32, unit: Option<UnitRef>| {
		Console::issue_command(cx, id, command, unit)
	};
	let issue = |cx: &mut UiCx<'_>, command: u32| Console::issue_command(cx, id, command, None);
	let strategy = |cx: &UiCx<'_>, unit: UnitRef, bit: u32| {
		(scenario::unit_type(cx.gs, cx.gs.units[unit].r#type).ai_strategies >> bit) & 1 != 0
	};
	let unit_class = |cx: &UiCx<'_>, unit: UnitRef| {
		scenario::unit_type(cx.gs, cx.gs.units[unit].r#type).unit_class
	};
	let has_city = |cx: &UiCx<'_>, unit: UnitRef| cx.gs.tiles[tile_of(cx, unit)].has_city();
	let can = |cx: &mut UiCx<'_>, unit: UnitRef, command: u32| {
		Unit::can_perform_action(&mut cx.rules(), unit, command)
	};
	let centre = |cx: &mut UiCx<'_>, x: i32, y: i32, b: u32, c: u32| {
		Console::center_on(cx, id, x, y, b as i32, c as u8);
	};
	let civilopedia = |cx: &mut UiCx<'_>| {
		let civilopedia = cx.ui.civilopedia.id;
		let link = Civilopedia::entry_index(cx.ui, civilopedia, 0, 0xd) as u32;
		Civilopedia::view_entry(cx, civilopedia, link as i32, true);
		1
	};
	let capital = |cx: &UiCx<'_>| {
		let player = screen(cx, id).screen_player;
		find_city(cx.gs, cx.gs.players[player as usize].capital)
	};
	let gui = screen(cx, id).game_interface.id;
	let Ok(c) = u8::try_from(ch) else {
		return 1;
	};
	match c {
		b'a' => {
			let Some(cur) = cur else { return 1 };
			let command = if can(cx, cur, 0x20000800) {
				0x20000800
			} else {
				UnitPrototype::AIRDROP_ACTION
			};
			issue(cx, command);
		}
		b'A' => {
			let Some(cur) = cur else { return 1 };
			if !strategy(cx, cur, UnitPrototype::TERRAFORM) {
				return 1;
			}
			issue(cx, if ctrl { 0x20002000 } else { 0x40000800 });
		}
		b'B' | b'b' => {
			if ctrl {
				if cur.is_some() {
					issue(cx, 0x40000004);
				}
				return 1;
			}
			let Some(cur) = cur else { return 1 };
			if can(cx, cur, UnitPrototype::BUILD_CITY_ACTION)
				|| can(cx, cur, UnitPrototype::JOIN_CITY_ACTION)
			{
				issue(
					cx,
					if has_city(cx, cur) {
						UnitPrototype::JOIN_CITY_ACTION
					} else {
						UnitPrototype::BUILD_CITY_ACTION
					},
				);
			} else if strategy(cx, cur, UnitPrototype::TERRAFORM) {
				issue(
					cx,
					if has_city(cx, cur) {
						UnitPrototype::JOIN_CITY_ACTION
					} else {
						UnitPrototype::BUILD_COLONY_ACTION
					},
				);
			} else if strategy(cx, cur, UnitPrototype::LEADER_STRATEGY) {
				issue(cx, UnitPrototype::BUILD_ARMY_ACTION);
			} else if unit_class(cx, cur) == UnitPrototype::AIR {
				issue(
					cx,
					if c == b'b' {
						UnitPrototype::BOMBING_MISSION
					} else {
						0x40001000
					},
				);
			} else {
				issue(
					cx,
					if c == b'b' {
						UnitPrototype::BOMBARD_ACTION
					} else {
						0x40000002
					},
				);
			}
		}
		b'c' => {
			if ctrl {
				return civilopedia(cx);
			}
			if let Some(cur) = cur {
				let (x, y) = (cx.gs.units[cur].x, cx.gs.units[cur].y);
				centre(cx, x, y, 0, 0);
			}
		}
		b'C' => {
			if ctrl {
				return civilopedia(cx);
			}
			let Some(cur) = cur else { return 1 };
			let tile = &cx.gs.tiles[tile_of(cx, cur)];
			if tile.can_be_cleaned_up(0) {
				issue(cx, 0x20000400);
			} else if tile.terrain_type() as u32 == 7 {
				issue(cx, 0x20000080);
			} else if tile.terrain_type() as u32 == 8 || tile.terrain_type() as u32 == 9 {
				issue(cx, 0x20000100);
			}
		}
		b'd' => {
			if cur.is_some() {
				issue(cx, 8);
			}
		}
		b'D' => {
			if !ctrl
				&& let Some(cur) = cur
				&& strategy(cx, cur, UnitPrototype::TERRAFORM)
			{
				issue(cx, 0x40000200);
				return 1;
			}
			let form = cx.ui.diplomacy_window.id;
			DiplomacyWindow::start_diplomacy(
				cx,
				form,
				NONE as i32,
				0,
				NONE as i32,
				1,
				0,
				0,
				None,
				None,
			);
		}
		b'e' => {
			if cur.is_some() {
				issue(cx, 0x20);
			}
		}
		b'E' => {
			if capital(cx).is_some() {
				let espionage = cx.ui.espionage_window.id;
				EspionageWindow::open_on(cx, espionage, NONE as i32);
			}
		}
		b'f' => {
			if cur.is_none() {
				return 1;
			}
			if ctrl {
				if issue(cx, 0x20000010) == 0 {
					issue(cx, 0x20010000);
				}
			} else {
				issue(cx, 4);
			}
		}
		b'F' => {
			if let Some(cur) = cur
				&& strategy(cx, cur, UnitPrototype::TERRAFORM)
			{
				issue(cx, 0x40000080);
			}
		}
		b'g' => {
			if ctrl {
				crate::map::map_renderer::toggle_grid(cx);
				dispatch::redraw(cx, id);
			} else if cur.is_some() {
				issue(cx, 0x10);
			}
		}
		b'G' => {
			if ctrl {
				issue(cx, 0x40008000);
			} else {
				Console::confirm_revolution(cx, id);
			}
		}
		b'H' | b'h' => {
			if ctrl {
				if cur.is_some() {
					issue(cx, UnitPrototype::HURRY_PRODUCTION_ACTION);
				}
			} else if let Some(city) = capital(cx) {
				let (x, y) = (
					i32::from(cx.gs.cities[city].x),
					i32::from(cx.gs.cities[city].y),
				);
				centre(cx, x, y, 0, 0);
			}
		}
		b'i' => {
			if cur.is_some() {
				issue(cx, if ctrl { 0x40000040 } else { 0x20000040 });
			}
		}
		b'I' => {
			if cur.is_some() {
				issue(cx, if ctrl { 0x40004000 } else { 0x40000400 });
			}
		}
		b'j' | b'x' => {
			// J and X: the command with the unit, its 0x4e95 set
			// meanwhile.
			let Some(cur) = cur else { return 1 };
			let cls = unit_class(cx, cur);
			let screen_data = screen_mut(cx, id);
			screen_data.joining = 1;
			screen_data.joining_ctrl = u8::from(ctrl);
			issue_for(
				cx,
				if cls == UnitPrototype::AIR {
					UnitPrototype::REBASE_MISSION
				} else {
					0x10
				},
				Some(cur),
			);
			screen_mut(cx, id).joining = 0;
		}
		b'J' | b'X' => {
			GameInterface::goto_next_event(cx, gui);
		}
		b'l' => {
			if ctrl {
				if cx.gs.game.is_offline_mp != 0 || screen(cx, id).turn_waiting == 0 {
					return 1;
				}
				load_and_zoom(cx, id);
				return 1;
			}
			let Some(u) = cur else { return 1 };
			let r#type = cx.gs.units[u].r#type;
			let owner = cx.gs.units[u].owner;
			let mut capacity = scenario::unit_type(cx.gs, r#type).capacity;
			if Unit::has_ability(cx.gs, u, 0x12)
				&& Leader::count_wonders_with_small_flag(cx.gs, owner, 4, None) > 0
			{
				capacity = scenario::unit_type(cx.gs, r#type).capacity + 1;
			}
			let selected = screen(cx, id)
				.current_unit_holder
				.current_unit
				.expect("the selected unit");
			if capacity > 0 && !Unit::has_ability(cx.gs, selected, 0x12) {
				issue(cx, UnitPrototype::UNLOAD_ACTION);
			} else {
				issue(cx, UnitPrototype::LOAD_ACTION);
			}
		}
		b'L' => Console::locate_city(cx, id),
		b'm' => {
			if ctrl {
				let menu = cx.ui.main_menu.id;
				MainMenu::show(cx, menu);
			} else if cur.is_some() {
				issue(cx, 0x20000020);
			}
		}
		b'M' => {
			if !ctrl {
				Console::m_key(cx, id);
				return 1;
			}
			cx.gs.scenario.map.renderer.clean_map_layers = cx.gs.new_game.clean_map;
			if debug(cx, 1) {
				cx.gs.game.debug_bits &= !1;
			} else {
				cx.gs.game.debug_bits |= 1;
			}
			dispatch::redraw(cx, id);
		}
		b'n' => {
			let Some(cur) = cur else { return 1 };
			if ctrl {
				if strategy(cx, cur, UnitPrototype::TERRAFORM) {
					issue(cx, 0x40000020);
				}
			} else {
				issue(cx, 0x20000200);
			}
		}
		b'N' => {
			if ctrl {
				Console::set_map_clean_prefs(cx, id);
			} else {
				issue(cx, 0x40010000);
			}
		}
		b'o' => {
			if ctrl && cur.is_some() {
				issue(cx, 0x20008000);
			}
		}
		b'p' => {
			if ctrl {
				let preferences = cx.ui.preferences_screen.id;
				PreferencesWindow::run_prefs(cx, preferences);
				if cx.ui.windows.part::<GameInterface>(gui).open != 0 {
					dispatch::redraw(cx, gui);
				}
				return 1;
			}
			if let Some(cur) = cur {
				issue(
					cx,
					if unit_class(cx, cur) == UnitPrototype::AIR {
						UnitPrototype::PRECISION_STRIKE_MISSION
					} else {
						UnitPrototype::AIRDROP_ACTION
					},
				);
			}
		}
		b'P' => {
			if ctrl {
				let player = cx.ui.screen_player();
				player_change_password(cx, player);
				return 1;
			}
			if let Some(cur) = cur {
				issue(
					cx,
					if unit_class(cx, cur) == UnitPrototype::AIR {
						0x40002000
					} else {
						UnitPrototype::PILLAGE_ACTION
					},
				);
			}
		}
		b'q' => {
			if ctrl {
				Console::retire(cx);
			}
		}
		b'Q' => {
			if !ctrl {
				return 1;
			}
			Console::cancel(cx, id);
			if cx.gs.quit_game != 0 {
				cx.gs.back_to_menu = 1;
			}
		}
		b'r' => {
			let Some(cur) = cur else { return 1 };
			if ctrl {
				issue(cx, 0x40000008);
			} else if unit_class(cx, cur) == UnitPrototype::AIR {
				issue(cx, UnitPrototype::RECON_MISSION);
			} else {
				let road = cx.gs.tiles[tile_of(cx, cur)].has_road(cx.gs, 0);
				issue(cx, if road { 0x20000008 } else { 0x20000004 });
			}
		}
		b'R' => {
			let Some(cur) = cur else { return 1 };
			if ctrl {
				issue(cx, 0x40000010);
			} else {
				issue(
					cx,
					if unit_class(cx, cur) == UnitPrototype::AIR {
						UnitPrototype::REBASE_MISSION
					} else {
						0x20000008
					},
				);
			}
		}
		b's' => {
			if ctrl {
				if cx.gs.game.is_pbem == 0 {
					civ3_game::save::save::save_game_dialog(&mut cx.rules());
				}
				return 1;
			}
			if let Some(cur) = cur
				&& unit_class(cx, cur) == UnitPrototype::AIR
			{
				issue(cx, UnitPrototype::AIR_SUPERIORITY_MISSION);
			}
		}
		b'S' => {
			issue(cx, UnitPrototype::RESCUE_CAPTIVE_ACTION);
		}
		b't' => {
			if ctrl && cur.is_some() {
				issue(cx, 0x20004000);
			}
		}
		b'T' => {
			if cur.is_some() {
				issue(cx, UnitPrototype::AIRLIFT_ACTION);
			}
		}
		b'u' => {
			if cur.is_some() {
				issue(cx, UnitPrototype::UPGRADE_ACTION);
			}
		}
		b'U' => {
			if let Some(cur) = cur {
				let r#type = cx.gs.units[cur].r#type;
				Console::upgrade_all_units(cx, id, r#type);
			}
		}
		b'w' => {
			if cur.is_some() {
				issue(cx, 2);
			}
		}
		b'W' => {
			if let Some(cur) = cur
				&& strategy(cx, cur, UnitPrototype::TERRAFORM)
			{
				issue(cx, 0x40000100);
			}
		}
		b'y' => {
			if cur.is_some() {
				issue(cx, 0x40);
			}
		}
		b'Y' => {
			if cur.is_some() {
				issue(cx, UnitPrototype::SENTRY_ENEMY_ONLY_ACTION);
			}
		}
		b'Z' | b'z' => {
			// The map zoomed in or out about the middle of the tiles shown.
			let screen_data = screen(cx, id);
			let mut x = (screen_data.screen_tile_right + screen_data.screen_tile_left) / 2;
			let y = (screen_data.screen_tile_bottom + screen_data.screen_tile_top) / 2;
			if (x ^ y) & 1 != 0 {
				if x & 1 != 0 {
					x -= 1;
				}
				if y & 1 != 0 {
					x += 1;
				}
			}
			let zoomed = u8::from(cx.gs.scenario.map_zoomed == 0);
			cx.gs.scenario.map_zoomed = zoomed;
			civ3_game::prefs::write_int(
				&mut cx.rules(),
				literals::STR_MAP_ZOOM,
				u32::from(zoomed != 0),
				0,
			);
			centre(cx, x - 1, y - 1, 1, 0);
		}
		b'$' => {
			if is_multiplayer(cx.gs) || !debug(cx, 4) || is_multiplayer(cx.gs) {
				return 1;
			}
			// The debug treasury: 100 more, its key part a number of the
			// clock.
			let player = screen(cx, id).screen_player;
			let leader = &mut cx.gs.players[player as usize];
			let mut total = leader.gold_rest + leader.gold_key + 100;
			let part;
			if total > 0 {
				part = milliseconds() % (total as u32) - 0x3039;
			} else {
				total = 0;
				part = milliseconds() % 0xd431 - 0x8235;
			}
			leader.gold_key = part as i32;
			leader.gold_rest = total - part as i32;
			dispatch::redraw(cx, gui);
		}
		b'-' | b'_' => {
			let screen_data = screen_mut(cx, id);
			let v = screen_data.scroll_speed - 1;
			screen_data.scroll_speed = v.clamp(0, 2);
		}
		b'+' | b'=' => {
			let screen_data = screen_mut(cx, id);
			let v = screen_data.scroll_speed + 1;
			screen_data.scroll_speed = v.clamp(0, 2);
		}
		b' ' => {
			let screen_data = screen_mut(cx, id);
			if screen_data.dragging != 0 {
				screen_data.dragging = 0;
				screen_data.render.keep_cursor = 1;
			}
			screen_data.drag = [-1; 4];
			if screen_data.invalid_target_cursor != 0 || screen_data.mode != 0 {
				let redraw = cx.gs.scenario.map.renderer.range_shown != 0;
				if screen(cx, id).mode != 0 {
					end_mode(cx, id);
				}
				retarget(cx, id);
				cx.gs.scenario.map.renderer.range_shown = 0;
				if redraw {
					dispatch::redraw(cx, id);
				}
				if screen(cx, id).mode != 0 {
					end_mode(cx, id);
				}
				retarget(cx, id);
				screen_mut(cx, id).render.map_redraw = 1;
			}
			if screen(cx, id).current_unit_holder.current_unit.is_some() {
				issue(cx, 1);
				return 1;
			}
			if debug(cx, 2) {
				screen_mut(cx, id).turn_waiting = 0;
			}
		}
		b'<' => Console::zoom_key(cx, id, 1, 1),
		b',' => Console::zoom_key(cx, id, 1, 0),
		b'>' => Console::zoom_key(cx, id, 0, 1),
		b'.' => Console::zoom_key(cx, id, 0, 0),
		b'{' => Console::bracket_key(cx, id, 1, 1),
		b'[' => Console::bracket_key(cx, id, 1, 0),
		b'}' => Console::bracket_key(cx, id, 0, 1),
		b']' => Console::bracket_key(cx, id, 0, 0),
		_ => {}
	}
	1
}

/// A mode ended by a key: no mode, the arrow, and the cursor shown anew.
fn end_mode(cx: &mut UiCx<'_>, id: WindowId) {
	let screen = screen_mut(cx, id);
	screen.mode = 0;
	screen.invalid_target_cursor = 0;
	Window::set_cursor(cx, id, Window::ARROW_CURSOR);
	crate::engine::window::message_pump::cursor_update(cx);
}

/// A mode's target redone at the tile under the mouse, where it is in one.
/// The original writes the tile into the key handler's argument slots,
/// which it reads no more.
fn retarget(cx: &mut UiCx<'_>, id: WindowId) {
	screen_mut(cx, id).mode_range = -1;
	let (mouse_x, mouse_y) = (screen(cx, id).mouse_x, screen(cx, id).mouse_y);
	let (tile_x, tile_y, on_map) = Console::pixel_to_tile(cx, id, mouse_x, mouse_y);
	if !on_map {
		Console::mode_target(cx, id, tile_x, tile_y);
		let mode = screen(cx, id).mode;
		if mode != 0 && mode != Window::ARROW_CURSOR {
			Console::mode_path(cx, id);
		}
	}
}

/// (0x0056b040) The screen player's password changed (Ctrl+P), in a
/// hotseat or email game: where it has one, it is asked for first
/// (MP_RETRIEVE_PASSWORD), and a cancel ends it, an answer that is neither
/// its password nor the game's (MP_INVALID_PASSWORD) too; then the new one
/// is asked for (MP_ENTER_PASSWORD), which a cancel clears. The prompts
/// name the player by its custom formal name, else its civilization's
/// name.
pub fn player_change_password(cx: &mut UiCx<'_>, player: i32) {
	let popup = crate::popup::popup::popup_form(cx);
	if cx.gs.game.is_offline_mp == 0 && cx.gs.game.is_pbem == 0 {
		return;
	}
	let me = cx.ui.screen_player() as u32 as usize;
	let name = |cx: &mut UiCx<'_>| {
		let leader = &cx.gs.players[me];
		if leader.custom_formal_name.chars[0] != 0 {
			return leader.custom_formal_name.view().to_vec();
		}
		let race = leader.race;
		scenario::civilization(cx.gs, race).name(cx.es).to_vec()
	};
	if cx.gs.players[player as usize].password.view() != literals::STR_NONE {
		let n = name(cx);
		text_param_string(cx.es, 1, &n, -1, -1);
		let script = cx.ui.script_path.view().to_vec();
		BasePopup::form_set_text(
			cx,
			popup,
			&script,
			literals::STR_MP_RETRIEVE_PASSWORD,
			0xe4,
			Some(literals::STR_NONE),
			0x44,
			None,
		);
		if BasePopup::exec(cx, popup, 0, None) as u32 != 0 {
			return;
		}
		let entered = cx.es.entered_text[0].view().to_vec();
		if entered != cx.gs.players[me].password.view() && entered != cx.gs.game.password.view() {
			set_script_text(cx, popup, literals::STR_MP_INVALID_PASSWORD, !0, 0);
			BasePopup::exec(cx, popup, 0, None);
			return;
		}
	}
	let n = name(cx);
	text_param_string(cx.es, 1, &n, -1, -1);
	let script = cx.ui.script_path.view().to_vec();
	dispatch::start_popup(
		cx,
		popup,
		&script,
		literals::STR_MP_ENTER_PASSWORD,
		0xe4,
		Some(literals::STR_NONE),
		0x44,
		None,
	);
	let cancelled = BasePopup::exec(cx, popup, 0, None) as u32 != 0;
	if cancelled {
		cx.gs.players[me].password.assign(literals::STR_NONE);
	} else {
		let entered = cx.es.entered_text[0].view().to_vec();
		cx.gs.players[me].password.assign(&entered);
	}
}
