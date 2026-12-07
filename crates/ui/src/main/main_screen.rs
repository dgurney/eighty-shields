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
use civ3_game::biq::unit_type::UnitType;
use civ3_game::city::{City, CityRef};
use civ3_game::game::Game;
use civ3_game::map::map::city_at;
use civ3_game::net::multiplayer::is_multiplayer;
use civ3_game::player::Player;
use civ3_game::state::{find_city, find_unit, map, scenario};
use civ3_game::unit::{Unit, UnitRef};
use civ3_game::unit_id_list::UnitIdNode;

use crate::advisor_demographics::Demographics;
use crate::advisor_espionage::EspionageState;
use crate::advisor_spaceship::Spaceship;
use crate::advisor_wonders::WondersScreen;
use crate::advisors_form::AdvisorsForm;
use crate::civilopedia::Civilopedia;
use crate::context_menu::ContextMenu;
use crate::controls::list_part::name_list_construct;
use crate::controls::window::{window_close, window_open};
use crate::diplomacy_form::DiplomacyForm;
use crate::dispatch;
use crate::engine::form::Window;
use crate::engine::window::message_pump::pump_frame;
use crate::engine::window::window_tooltip::tooltip_hide;
use crate::game_menu::GameMenu;
use crate::game_popup::NoticePopup;
use crate::main_screen::{MainGui, MainScreen, MapMessage, NoticeAction};
use crate::palace_view::PalaceView;
use crate::popup::{GamePopup, Popup, PopupChoices};
use crate::preferences_screen::AudioPreferences;
use crate::screen_statics::RightClickMenu;
use crate::screens::screen_fit::screen_fit_on_map;
use crate::state::UiCx;
use crate::victory_status::VictoryStatus;

mod source_literals {
	civ3_base::string!(pub str_abandonbase = b"ABANDONBASE");
	civ3_base::string!(pub str_bracket_paren = b"] [(");
	civ3_base::string!(pub str_civ_destroyed = b"CIV_DESTROYED");
	civ3_base::string!(pub str_civ_destroyed_by_civ = b"CIV_DESTROYED_BY_CIV");
	civ3_base::string!(pub str_civ_destroyed_by_player = b"CIV_DESTROYED_BY_PLAYER");
	civ3_base::string!(pub str_civ_destroyed_by_player_no_modal = b"CIV_DESTROYED_BY_PLAYER_NO_MODAL");
	civ3_base::string!(pub str_clean_map_prefs = b"CLEAN_MAP_PREFS");
	civ3_base::string!(pub str_close_brace = b"}");
	civ3_base::string!(pub str_goto_city = b"GOTO_CITY");
	civ3_base::string!(pub str_open_brace = b"{");
	civ3_base::string!(pub str_open_bracket = b"[");
	civ3_base::string!(pub str_paren_bracket = b")]");
	civ3_base::string!(pub str_summary_prefix = b"SUMMARY_");
	civ3_base::string!(pub str_verbose_prefix = b"VERBOSE_");
}

/// The debug bit that MainScreen::end_human_turn holds while the person's
/// turn waits without a unit to move (0x004dfcf3, 0x004dfe11): the screen's
/// next unit leaves out its pause for a unit off the screen (0x004dbd70),
/// and the interface shows the turn's end (0x00554860, 0x00555f80).
pub const debug_turn_end: u32 = 0x02;

/// The debug unit popup's mode, whose click on a tile creates the unit.
const create_unit: i32 = 12;

const none: u32 = 0xffff_ffff;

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

fn screen<'a>(cx: &'a UiCx<'_>, id: WindowId) -> &'a MainScreen {
	cx.ui.windows.part::<MainScreen>(id)
}

fn screen_mut<'a>(cx: &'a mut UiCx<'_>, id: WindowId) -> &'a mut MainScreen {
	cx.ui.windows.part_mut::<MainScreen>(id)
}

/// The debug bits asked for `bit`, the network game's bits cleared first
/// in a network game.
fn debug(cx: &mut UiCx<'_>, bit: u32) -> bool {
	if is_multiplayer(cx.gs) {
		cx.gs.game.debug_bits &= !Game::debug_bits_cleared_in_multiplayer;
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
	dispatch::set_script_text(cx, popup, &script, key, choice as i32, None, flags, None)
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
	Popup::form_set_text(cx, popup, &script, key, choice, field, flags, None)
}

/// The choices of a popup.
fn choices(cx: &UiCx<'_>, popup: WindowId) -> WindowId {
	cx.ui.windows.part::<Popup>(popup).choices_storage.id
}

impl MainScreen {
	/// A message of the script's `key` shown on the map at (`x`, `y`)
	/// (0x004ed220), with the sound 0x17: in the first slot that shows none
	/// or whose message has been shown its time (that one hidden first);
	/// none where all 50 show one still. `flag` is the show's
	/// (MapMessage::show) [guess: whether it centres the map on it].
	pub fn map_message(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32, key: &[u8], flag: i32) {
		civ3_game::audio_policy::play_sound_effect(&mut cx.rules(), 0x17);
		for k in 0..50 {
			let m = &mut screen_mut(cx, id).map_messages[k];
			if m.shown != 0 {
				// Shown its time: unsigned, as the clock wraps.
				if milliseconds().wrapping_sub(m.shown_at) <= m.duration {
					continue;
				}
				m.shown = 0;
			}
			MapMessage::show(cx, id, k, x, y, key, flag as u8);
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
	pub fn next_unit(cx: &mut UiCx<'_>, id: WindowId) -> Option<UnitRef> {
		screen_mut(cx, id).completed_unit_cycle = 0;
		let mut start = screen(cx, id).cycle_cursor;
		let mut found = None;
		loop {
			let s = screen_mut(cx, id);
			match s.cycle_cursor {
				None => {
					s.cycle_cursor = s.selectable.first;
					start = s.selectable.last;
				}
				Some(cursor) if Some(cursor) == s.selectable.last => {
					s.completed_unit_cycle = 1;
					s.cycle_cursor = s.selectable.first;
				}
				Some(cursor) => s.cycle_cursor = s.selectable.nodes[cursor].next,
			}
			let Some(cursor) = s.cycle_cursor else {
				break;
			};
			let node_id = s.selectable.nodes[cursor].id;
			let screen_player = s.screen_player;
			if let Some(u) = find_unit(cx.gs, node_id)
				&& cx.gs.units[u].owner == screen_player
				&& Unit::can_move(cx.gs, u)
			{
				found = Some(u);
				break;
			}
			let s = screen_mut(cx, id);
			if s.cycle_cursor == start {
				s.completed_unit_cycle = 1;
				break;
			}
		}
		if !is_multiplayer(cx.gs) {
			let shown = found.is_some_and(|u| {
				let (x, y) = (cx.gs.units[u].x, cx.gs.units[u].y);
				screen(cx, id).tile_on_screen(cx.gs, x, y, 5, 7) != 0
			});
			if !shown {
				// The map's messages that are being drawn [guess] waited out.
				for k in 0..50 {
					while screen(cx, id).map_messages[k].waiting != 0 {
						pump_frame(cx);
					}
				}
				if is_multiplayer(cx.gs) {
					cx.gs.game.debug_bits &= !Game::debug_bits_cleared_in_multiplayer;
				}
				if cx.gs.game.debug_bits & debug_turn_end == 0 {
					screen_mut(cx, id).animator.battle_shown |= 1;
					if !is_multiplayer(cx.gs) {
						crate::animator_state::Animator::wait(cx, 300, 0);
					}
					screen_mut(cx, id).animator.battle_shown &= !1;
				}
			}
		}
		if let Some(f) = found
			&& cx.gs.units[f].group_move != 0
		{
			let mut u = f;
			if cx.gs.units[u].escorted_unit() != -1 {
				loop {
					let next = cx.gs.units[u].escorted_unit();
					u = find_unit(cx.gs, next).expect("an escort chain's unit");
					if cx.gs.units[u].escorted_unit() == -1 {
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
	pub fn assemble_units(cx: &mut UiCx<'_>, id: WindowId) {
		for unit_id in 0..=cx.gs.unit_list.last {
			if let Some(u) = find_unit(cx.gs, unit_id) {
				cx.gs.units[u].unknown_24c = 0;
			}
		}
		let s = screen_mut(cx, id);
		let mut node = s.selectable.first;
		while let Some(n) = node {
			let next = s.selectable.nodes[n].next;
			// A node's slot 0, its deleting destructor.
			UnitIdNode::delete_with(&mut s.selectable.nodes, n, 1);
			node = next;
		}
		s.selectable.first = None;
		s.selectable.last = None;
		s.selectable.count = 0;
		let mut prev: Option<UnitRef> = None;
		loop {
			let (mut px, py);
			if let Some(p) = prev {
				px = cx.gs.units[p].x;
				py = cx.gs.units[p].y;
			} else {
				// The middle of the tiles shown, moved onto a tile (x and y
				// of the same parity): the original moves x for both.
				let s = screen(cx, id);
				px = (s.screen_tile_right + s.screen_tile_left) / 2;
				py = (s.screen_tile_bottom + s.screen_tile_top) / 2;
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
				let Some(u) = find_unit(cx.gs, unit_id) else {
					continue;
				};
				let unit = &cx.gs.units[u];
				if unit.owner != screen_player || unit.unknown_24c != 0 {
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
					if map.wrap_flags & civ3_game::map::Map::wraps_x != 0 && dx > map.width / 2 {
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
				best = Some(u);
			}
			let Some(best) = best else {
				break;
			};
			cx.gs.units[best].unknown_24c = 1;
			let best_id = cx.gs.units[best].id;
			screen_mut(cx, id).selectable.append(best_id);
			prev = Some(best);
		}
		let s = screen_mut(cx, id);
		s.cycle_cursor = None;
		s.completed_unit_cycle = 0;
	}

	/// `unit` selected (0x004dba70, C3X's
	/// Main_Screen_Form_set_selected_unit), or none; nothing for the
	/// selected one, or one that moves with others in a network game. The
	/// selection's fields reset, a mode's target redone, the units' control
	/// refreshed and the map centred on it where it is off the screen. The
	/// cycle's cursor then goes to the unit's node, or with `regroup` the
	/// unit's id moves ahead of the first unit on its tile.
	pub fn select_unit(cx: &mut UiCx<'_>, id: WindowId, unit: Option<UnitRef>, regroup: u32) {
		if screen(cx, id).current_unit_holder.current_unit == unit {
			return;
		}
		if let Some(u) = unit
			&& cx.gs.units[u].group_move != 0
			&& is_multiplayer(cx.gs)
		{
			return;
		}
		if let Some(old) = screen(cx, id).current_unit_holder.current_unit {
			cx.gs.units[old].selected = 0;
		}
		if let Some(u) = unit {
			cx.gs.units[u].selected = 1;
		}
		let s = screen_mut(cx, id);
		s.current_unit_holder.current_unit = unit;
		s.site_unit = -1;
		if s.dragging != 0 {
			s.dragging = 0;
			s.animator.keep_cursor = 1;
		}
		s.drag = [-1; 4];
		// The debug unit's mode outlasts the selection, which the turn's
		// loop also changes, so one popup can place several units.
		if s.mode_5 != 0 || (s.mode != 0 && s.mode != create_unit) {
			// The tile under the mouse, which the callee writes into the
			// argument slot of `unit` and the local below the return
			// address, where the originals have them.
			let (mut tile_x, mut tile_y) = (0, 0);
			MainScreen::mode_reset(cx, id);
			if screen(cx, id).mode != 0 {
				let (hot_x, hot_y) = (cx.ui.cursor_hot_x[0], cx.ui.cursor_hot_y[0]);
				MainScreen::mode_cursor(cx, id, 0, hot_x, hot_y);
			}
			screen_mut(cx, id).unknown_4ed4 = -1;
			let (mouse_x, mouse_y) = (screen(cx, id).mouse_x, screen(cx, id).mouse_y);
			if MainScreen::tile_from_point(cx, id, mouse_x, mouse_y, &mut tile_x, &mut tile_y) != 0
			{
				MainScreen::mode_target(cx, id, tile_x, tile_y);
				let mode = screen(cx, id).mode;
				if mode != 0 && mode != MainScreen::mode_7f00 {
					MainScreen::mode_path(cx, id);
				}
			}
			screen_mut(cx, id).animator.map_redraw = 1;
		}
		if screen(cx, id).loading == 0 {
			let gui = screen(cx, id).main_gui.id;
			dispatch::refresh(cx, gui);
		}
		if screen(cx, id).unknown_4e94 != 0 {
			screen_mut(cx, id).unknown_4e94 = 0;
		}
		let Some(cur) = screen(cx, id).current_unit_holder.current_unit else {
			return;
		};
		let (x, y) = (cx.gs.units[cur].x, cx.gs.units[cur].y);
		if screen(cx, id).tile_on_screen(cx.gs, x, y, 4, 6) == 0 {
			screen_mut(cx, id).blink = 0;
			MainScreen::center_on(cx, id, x, y, 0, 0, 0);
			crate::engine::window::message_pump::game_prepare_screens(cx);
		}
		let cur_id = cx.gs.units[cur].id;
		let s = screen_mut(cx, id);
		s.cycle_cursor = s.selectable.first;
		if regroup & 0xff == 0 {
			while let Some(c) = s.cycle_cursor
				&& s.selectable.nodes[c].id != cur_id
			{
				s.cycle_cursor = s.selectable.nodes[c].next;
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
			let s = screen_mut(cx, id);
			if on_tile {
				let cursor = s.cycle_cursor;
				s.selectable.insert(cur_id, cursor);
				s.cycle_cursor = s.cycle_cursor.and_then(|c| s.selectable.nodes[c].prev);
				break;
			}
			s.cycle_cursor = s.selectable.nodes[n].next;
		}
		let s = screen_mut(cx, id);
		let Some(cursor) = s.cycle_cursor else {
			return;
		};
		let mut node = s.selectable.nodes[cursor].next;
		while let Some(n) = node
			&& s.selectable.nodes[n].id != cur_id
		{
			node = s.selectable.nodes[n].next;
		}
		let Some(n) = node else {
			return;
		};
		let (prev, next) = (s.selectable.nodes[n].prev, s.selectable.nodes[n].next);
		let list = &mut s.selectable;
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
		UnitIdNode::delete_with(&mut list.nodes, n, 1);
		list.count -= 1;
	}

	/// The person's turn on the main screen, until it ends (0x004dfb90).
	/// The screen player's units skip their turn where its leader sits the
	/// turn out, as MainScreen::player_sits_out and MainScreen::skip_units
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
	/// pump, the unit's turn (Unit::take_turn) and the moves waited out,
	/// until none is selected. A frame of the pump ends the round. At the
	/// end no unit is selected and, unless the game quits or a load resumes
	/// the turn, the units' standing orders carried out, then the workers'
	/// jobs.
	pub fn end_human_turn(cx: &mut UiCx<'_>, id: WindowId) {
		fn quitting(cx: &UiCx<'_>) -> bool {
			cx.gs.quit_game != 0
		}
		fn select_next(cx: &mut UiCx<'_>, id: WindowId) {
			let next = MainScreen::next_unit(cx, id);
			MainScreen::select_unit(cx, id, next, 0);
		}
		fn run_orders(cx: &mut UiCx<'_>, id: WindowId, first: bool) {
			let player = screen(cx, id).screen_player;
			Player::run_unit_orders(&mut cx.rules(), player, first);
		}
		fn moving(cx: &UiCx<'_>) -> bool {
			cx.ui.animator().moving_count > 0
		}
		let screen_player = screen(cx, id).screen_player;
		screen_mut(cx, id).turn_waiting = 1;
		if MainScreen::player_sits_out(cx, id, screen_player) != 0 {
			MainScreen::skip_units(cx, id, screen_player);
		}
		MainScreen::assemble_units(cx, id);
		let mut moved = false;
		while screen(cx, id).turn_waiting != 0 && !quitting(cx) {
			select_next(cx, id);
			if screen(cx, id).completed_unit_cycle != 0 {
				let current = screen(cx, id).current_unit_holder.current_unit;
				MainScreen::select_unit(cx, id, None, 0);
				run_orders(cx, id, false);
				MainScreen::select_unit(cx, id, current, 0);
			}
			if screen(cx, id).current_unit_holder.current_unit.is_none() {
				select_next(cx, id);
			}
			if !is_multiplayer(cx.gs) && cx.gs.tutorial.on != 0 {
				civ3_game::tutorial::Tutorial::unit_lessons(&mut cx.rules());
			}
			if screen(cx, id).current_unit_holder.current_unit.is_none() {
				cx.gs.game.debug_bits |= debug_turn_end;
				while moving(cx) {
					crate::animator_state::Animator::run(cx);
				}
				let turns_ended = cx.ui.turns_ended_unmoved;
				if cx.gs.game.preferences & Game::wait_at_turn_end == 0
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
						Unit::take_turn(&mut cx.rules(), u);
					}
					while moving(cx) {
						crate::animator_state::Animator::run(cx);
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
		MainScreen::select_unit(cx, id, None, 0);
		if !quitting(cx) && screen(cx, id).loading == 0 {
			run_orders(cx, id, false);
			run_orders(cx, id, true);
		}
		cx.gs.game.debug_bits &= !debug_turn_end;
		screen_mut(cx, id).turn_waiting = 0;
	}

	/// Whether the screen player abandons `city` for a unit of `type` that
	/// takes its last citizen (0x004da120): the script's ABANDONBASE popup
	/// with the city's and the type's names, shown on the stack; its
	/// choice.
	pub fn confirm_population_unit(
		cx: &mut UiCx<'_>,
		id: WindowId,
		r#type: i32,
		city: CityRef,
	) -> i32 {
		frame_popup(cx, |cx, popup| {
			let name = cx.gs.cities[city].name.view().to_vec();
			text_param_string(cx.es, 0, &name, none as i32, none as i32);
			let type_name = type_name(cx, r#type);
			text_param_string(cx.es, 1, &type_name, none as i32, none as i32);
			set_script_text(cx, popup, source_literals::str_abandonbase.get(), none, 0);
			Popup::show(cx, popup, 0, None)
		})
	}

	/// A key the main screen takes (0x004e05f0, C3X's
	/// Main_Screen_Form_handle_key_down): `ch` its character, `key` its
	/// virtual key with the modifiers' bits 0x10000 (Shift, whose letters
	/// are upper case) and 0x20000 (Ctrl: Ctrl+S saves, Ctrl+Q retires). 1.
	pub fn on_key(cx: &mut UiCx<'_>, id: WindowId, ch: i32, key: i32) -> i32 {
		let mut ch = ch;
		let mut key = key;
		let city_form = cx.ui.city_form.id;
		if Window::shown(cx, city_form) != 0 {
			return 1;
		}
		crate::popup::tutorial_popup::tutorial_key_check(cx);
		crate::popup::popup::get_popup_form(cx);
		tooltip_hide(cx);
		let gui = screen(cx, id).main_gui.id;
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
		ch = if (b'A' as i32..=b'Z' as i32).contains(&key) {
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
			ContextMenu::reset_menu(cx, menu);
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
			&& cx.ui.windows.part::<RightClickMenu>(menu).scroll.split != 0
		{
			// Shift, with the right-click menu split into pages (its
			// scroll's 0x8), turns the scroll's direction round and shows it
			// on its More item (-2).
			let scroll = &mut cx.ui.windows.part_mut::<RightClickMenu>(menu).scroll;
			let dir = if scroll.direction >= 0 { -1 } else { 1 };
			scroll.direction = dir;
			let state = cx.ui.menu_scroll_arrows[if dir > 0 { 1 } else { 0 }];
			ContextMenu::set_state(cx, menu, -2, Some(state));
			let item = ContextMenu::find(cx, menu, -2) as u32;
			ContextMenu::draw_item(cx, menu, item as i32, 0);
		}
		if key == 0 || key == 0x12 {
			return 1;
		}
		if key == 0x1b {
			if debug(cx, 1) {
				cx.gs.game.debug_bits &= !1;
				dispatch::refresh(cx, id);
				return 1;
			}
			dispatch::refresh(cx, id);
			dispatch::refresh(cx, gui);
			MainScreen::cancel(cx, id);
			return 1;
		}
		if key == 0x0d {
			let notice = cx.ui.notice_popup.id;
			if Window::shown(cx, notice) != 0 {
				stop_notice_timer(cx, notice);
				window_close(cx, notice);
				if let Some(companion) = cx.ui.windows.window(notice).companion {
					dispatch::close(cx, companion);
				}
				cx.ui.windows.part_mut::<NoticePopup>(notice).flags |= 1;
			}
			if debug(cx, 2) || shift {
				MainScreen::select_unit(cx, id, None, 0);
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
			let control = cx.ui.windows.part::<MainGui>(gui).units_control;
			MainGui::toggle_units_control(cx, gui, control ^ 1);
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
							MainScreen::debug_key(cx, id);
						}
						return 1;
					}
					let advisors = cx.ui.advisors.id;
					AdvisorsForm::open_advisor(cx, advisors, 0);
				}
				0x71..=0x75 => {
					let advisors = cx.ui.advisors.id;
					AdvisorsForm::open_advisor(cx, advisors, key - 0x70);
				}
				0x76 => {
					let wonders = cx.ui.wonders_screen.id;
					WondersScreen::show(cx, wonders);
				}
				0x77 => {
					let status = cx.ui.victory_status.id;
					VictoryStatus::show(cx, status);
				}
				0x78 => {
					if cx.gs.scenario.game_setup.unknown_1a72 != 0 {
						return 1;
					}
					let view = cx.ui.palace_view.id;
					let player = screen(cx, id).screen_player;
					PalaceView::show(cx, view, player);
				}
				0x79 => {
					let spaceship = cx.ui.spaceship_screen.id;
					Spaceship::update(cx, spaceship, 0);
				}
				_ => {
					let demographics = cx.ui.demographics.id;
					Demographics::show(cx, demographics);
				}
			}
			return 1;
		}
		if key == 0x2e {
			if cx.ui.windows.part::<MainGui>(gui).open != 0 {
				MainGui::close_gui(cx, gui, 0);
			} else {
				let buttons = {
					let g = cx.ui.windows.part::<MainGui>(gui);
					[
						g.civilopedia_button.id,
						g.menu_button.id,
						g.advisors_button.id,
					]
				};
				for b in buttons {
					dispatch::open(cx, b, 0);
				}
				if cx.ui.windows.part::<MainGui>(gui).open == 0 {
					cx.ui.windows.part_mut::<MainGui>(gui).open = 1;
					dispatch::refresh(cx, gui);
				} else {
					window_open(cx, gui, 0);
				}
			}
		}
		if civ3_window::input::is_key_toggled(0x90) {
			// Num Lock: the arrows move the map by a screen's tiles.
			let (x, y) = (screen(cx, id).scroll_x, screen(cx, id).scroll_y);
			let (mut tile_w, mut tile_h) = (0, 0);
			MainScreen::tile_size(cx, id, &mut tile_w, &mut tile_h);
			let (w, h) = (tile_w, tile_h);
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
				MainScreen::scroll_to(cx, id, to_x, to_y, 1, 0);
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
		if MainScreen::move_unit(cx, id, selected, direction, 0) != 0 {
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
	pub fn civ_destroyed(cx: &mut UiCx<'_>, id: WindowId, dead: i32, killer: i32) {
		let mut key = FixedString::<64>::new();
		let mut text = FixedString::<64>::new();
		// The text's parameters' two -1s go first, the names' calls below
		// them.
		let noun = Player::civ_noun(&mut cx.rules(), dead);
		text_param_string(cx.es, 0, &noun, -1, -1);
		if killer > 0 {
			let adjective = Player::civ_adjective(cx.gs, killer);
			text_param_string(cx.es, 1, &adjective, -1, -1);
		}
		let s = screen(cx, id).screen_player;
		let gov = cx.gs.players[s as usize].government;
		let gender = Player::leader_gender(cx.gs, s);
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
					let form = crate::popup::popup::get_popup_form(cx);
					form_set_text(
						cx,
						form,
						source_literals::str_civ_destroyed_by_player_no_modal.get(),
						none as i32,
						None,
						0x4000,
					);
					Popup::show(cx, form, 0, None);
				} else {
					set_script_text(
						cx,
						popup,
						source_literals::str_civ_destroyed_by_player.get(),
						none,
						0,
					);
					if Popup::show(cx, popup, 0, None) as u32 == 0 {
						let advisors = cx.ui.advisors.id;
						AdvisorsForm::open_advisor(cx, advisors, 3);
					}
				}
			});
		} else {
			let met = killer > 0
				&& cx.gs.players[s as usize].contact[killer as usize] & Player::has_contact != 0;
			key.assign(if met {
				source_literals::str_civ_destroyed_by_civ.get()
			} else {
				source_literals::str_civ_destroyed.get()
			});
			text.assign(source_literals::str_verbose_prefix.get());
			text.append(key.view());
			let notice_window = cx
				.ui
				.windows
				.part::<MainGui>(screen(cx, id).main_gui.id)
				.notice_window
				.id;
			let script = cx.ui.script_path.view().to_vec();
			dispatch::set_script_text(cx, notice_window, &script, text.view(), -1, None, 0, None);
			text.assign(source_literals::str_summary_prefix.get());
			text.append(key.view());
			let gui = screen(cx, id).main_gui.id;
			MainGui::show_notice(
				cx,
				gui,
				text.view(),
				Some(NoticeAction::summary_open_foreign_advisor),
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
	pub fn clean_map_popup(cx: &mut UiCx<'_>, id: WindowId) {
		frame_popup(cx, |cx, popup| {
			let old = cx.gs.scenario.map.renderer.flags;
			form_set_text(
				cx,
				popup,
				source_literals::str_clean_map_prefs.get(),
				-1,
				None,
				0x41,
			);
			for (k, &bits) in clean_map_boxes.iter().enumerate() {
				let checked = Popup::is_checked(cx, popup);
				let bit = 1u32 << k;
				Popup::set_checked(
					cx,
					popup,
					if old & bits != 0 {
						checked | bit
					} else {
						checked & !bit
					},
				);
			}
			if Popup::show(cx, popup, 0, None) >= 0 {
				let mut bits = old;
				for (k, &box_bits) in clean_map_boxes.iter().enumerate() {
					let checked = Popup::is_checked(cx, popup);
					bits = if (checked >> k) & 1 != 0 {
						bits | box_bits
					} else {
						bits & !box_bits
					};
				}
				cx.gs.scenario.map.renderer.flags = bits;
				cx.gs.new_game.clean_map = bits;
				civ3_game::prefs::write_setup(&mut cx.rules());
				let network = |cx: &mut UiCx<'_>| {
					if is_multiplayer(cx.gs) {
						cx.gs.game.debug_bits &= !0x0c;
					}
				};
				network(cx);
				if cx.gs.game.debug_bits & clean_map_on != 0 {
					if bits != old {
						screen_mut(cx, id).animator.map_redraw = 1;
					}
				} else {
					cx.gs.scenario.map.renderer.flags = cx.gs.new_game.clean_map;
					network(cx);
					toggle_debug_clean_map(cx);
					dispatch::refresh(cx, id);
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
		cx.gs.scenario.map.renderer.flags = cx.gs.new_game.clean_map;
		if is_multiplayer(cx.gs) {
			cx.gs.game.debug_bits &= !0x0c;
		}
		toggle_debug_clean_map(cx);
		dispatch::refresh(cx, id);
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
	pub fn cities_popup(cx: &mut UiCx<'_>, id: WindowId) {
		const no_cities: u32 = 0x7dc;
		const title: u32 = 0x7d8;
		let mut list = NameList::default();
		name_list_construct(cx.es, &mut list);
		frame_popup(cx, |cx, popup| {
			Popup::clear_choices(cx, popup, 0x42, 0);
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
				list.unknown_20 = civ3_engine::timer::Word::Integer(0);
				list.tag = 0;
				list.add(cx.es, city_id);
				empty = false;
			}
			if empty {
				let text = label_or_none(cx, no_cities);
				Popup::add_text(cx, popup, text.as_deref(), false);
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
						text.extend_from_slice(source_literals::str_open_bracket.get());
					}
					if capital {
						text.extend_from_slice(source_literals::str_open_brace.get());
					}
					text.extend_from_slice(cx.gs.cities[city].name.view());
					if capital {
						text.extend_from_slice(source_literals::str_close_brace.get());
					}
					if others {
						text.extend_from_slice(source_literals::str_bracket_paren.get());
						text.extend_from_slice(&Player::civ_formal_name(&mut cx.rules(), owner));
						text.extend_from_slice(source_literals::str_paren_bracket.get());
					}
					cx.es.temp_str.assign(&text);
					let text = cx.es.temp_str.view().to_vec();
					let id_at = at_cursor(cx, &list);
					let choices = choices(cx, popup);
					PopupChoices::add_choice(cx, choices, Some(&text), id_at);
					list.next(cx.es);
				}
			}
			let text = label_or_none(cx, title);
			Popup::set_title(cx, popup, text.as_deref());
			let picked = Popup::show(cx, popup, 0, None);
			if picked >= 0
				&& let Some(city) = cx.gs.city_list.object(picked)
			{
				let (x, y) = (
					i32::from(cx.gs.cities[city].x),
					i32::from(cx.gs.cities[city].y),
				);
				MainScreen::center_on(cx, id, x, y, 0, 0, 0);
			}
		});
		list.destruct(cx.es);
	}

	/// The popup of the cities `u` can go to (MainScreen::go_to_city's,
	/// 0x004eb9c0); the one picked is its go-to's end, or an air unit's
	/// base: a land unit's on its landmass; a sea unit's beside a water
	/// landmass of those beside it, or beside its own where it is on one but
	/// none beside it is; an air unit's it can rebase to (GOTO_CITY, by name,
	/// a name list on the stack sorting them).
	pub fn go_to_city_popup(cx: &mut UiCx<'_>, id: WindowId, u: Option<UnitRef>) {
		const sea_label: u32 = 0x7e8;
		const air_label: u32 = 0x7e0;
		const land_label: u32 = 0x7e4;
		let mut landmasses = [0i32; 8];
		let mut list = NameList::default();
		name_list_construct(cx.es, &mut list);
		let Some(u) = u else {
			list.destruct(cx.es);
			return;
		};
		let tile = |cx: &UiCx<'_>, x: i32, y: i32| {
			let map = &cx.gs.scenario.map;
			let index = (((map.width >> 1) as u32).wrapping_mul(y as u32)
				+ ((x as u16 as u32) >> 1))
				& 0xffff;
			map.tile(cx.gs, index as i32)
		};
		let landmass =
			|cx: &UiCx<'_>, x: i32, y: i32| i32::from(cx.gs.tiles[tile(cx, x, y)].get_landmass());
		let water = |cx: &UiCx<'_>, x: i32, y: i32| cx.gs.tiles[tile(cx, x, y)].is_water() != 0;
		let neighbor = |cx: &UiCx<'_>, k: i32, x: i32, y: i32| {
			let (mut offset_x, mut offset_y) = (0, 0);
			civ3_game::map::map::neighbor_offset(k, &mut offset_x, &mut offset_y);
			let map = &cx.gs.scenario.map;
			(map.wrap_x(x + offset_x), map.wrap_y(y + offset_y))
		};
		let (x, y) = (cx.gs.units[u].x, cx.gs.units[u].y);
		let kind = scenario::unit_type(cx.gs, cx.gs.units[u].r#type).unit_class;
		let mut count = 0usize;
		// A sea unit off the land's waters: the water landmasses beside it.
		let largest_sea = cx.gs.scenario.map.largest_sea;
		if kind == UnitType::sea && (largest_sea == -1 || landmass(cx, x, y) < largest_sea) {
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
			form_set_text(
				cx,
				popup,
				source_literals::str_goto_city.get(),
				-1,
				None,
				0x40,
			);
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
					list.unknown_20 = civ3_engine::timer::Word::Integer(0);
					list.tag = 0;
					empty = false;
					list.add(cx.es, city_id);
				};
				if kind == UnitType::land {
					if landmass(cx, city_x, city_y) as i16 == landmass(cx, x, y) as i16 {
						add(cx, &mut list);
					}
				} else if kind == UnitType::sea {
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
							for j in 0..count {
								if landmass(cx, nx, ny) == landmasses[j] {
									add(cx, &mut list);
									open = false;
								}
							}
						} else if landmass(cx, nx, ny) as i16 == landmass(cx, x, y) as i16 {
							add(cx, &mut list);
							open = false;
						}
					}
				} else if kind == UnitType::air
					&& Unit::check_rebase_target(cx.gs, u, city_x, city_y)
				{
					add(cx, &mut list);
				}
			}
			if empty {
				let at = if kind == UnitType::sea {
					sea_label
				} else if kind == UnitType::air {
					air_label
				} else {
					land_label
				};
				let text = label_or_none(cx, at);
				Popup::add_text(cx, popup, text.as_deref(), false);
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
					PopupChoices::add_choice(cx, choices, text.as_deref(), city_id);
					list.next(cx.es);
				}
			}
			let picked = Popup::show(cx, popup, 0, None);
			if let Some(city) = cx.gs.city_list.object(picked)
				&& !empty
			{
				let (city_x, city_y) = (
					i32::from(cx.gs.cities[city].x),
					i32::from(cx.gs.cities[city].y),
				);
				if kind == UnitType::air {
					if is_multiplayer(cx.gs) {
						let unit_id = cx.gs.units[u].id;
						crate::net::senders::send_air_action(cx, unit_id, city_x, city_y, 4);
					} else {
						Unit::rebase(&mut cx.rules(), u, city_x, city_y);
					}
				} else if is_multiplayer(cx.gs) {
					crate::net::senders::send_goto(cx, u, city_x, city_y);
				} else {
					Unit::set_state(&mut cx.rules(), u, Unit::go_to as i32);
					cx.gs.units[u].goto_x = city_x;
					cx.gs.units[u].goto_y = city_y;
				}
			}
		});
		list.destruct(cx.es);
	}
}

/// The clean map popup's check boxes in order, each with the clean map's
/// bits it stands for (the first the three of 1 to 3 together).
const clean_map_boxes: [u32; 13] = [
	0xe, 0x10, 0x4000, 0x20, 0x80, 0x400, 0x800, 0x1000, 0x40, 0x8000, 0x200, 0x2000, 0x10000,
];
/// The debug bit of the clean map's being on.
const clean_map_on: u32 = 1;

fn toggle_debug_clean_map(cx: &mut UiCx<'_>) {
	let bits = cx.gs.game.debug_bits;
	cx.gs.game.debug_bits = if bits & clean_map_on != 0 {
		bits & !clean_map_on
	} else {
		bits | clean_map_on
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
	let zoom =
		civ3_game::prefs::read_int(&mut cx.rules(), literals::str_map_zoom.get(), 0, 0) as u32;
	cx.gs.scenario.map_zoomed = u8::from(zoom != 0);
	screen_mut(cx, id).animator.map_redraw = 1;
}

/// The interface's timer reset, as each of its pointer's slots and the
/// screen's keys do first.
pub(crate) fn reset_gui_timer(cx: &mut UiCx<'_>, gui: WindowId) {
	cx.engine(|calls, ui| {
		let graphics = civ3_engine::pcx::SurfaceOwner::es(calls).jgl;
		ui.windows
			.part_mut::<MainGui>(gui)
			.timer
			.reset(graphics, calls);
	});
}

fn stop_notice_timer(cx: &mut UiCx<'_>, notice: WindowId) {
	cx.engine(|calls, ui| {
		let graphics = civ3_engine::pcx::SurfaceOwner::es(calls).jgl;
		ui.windows
			.part_mut::<NoticePopup>(notice)
			.timer
			.stop(graphics, calls);
	});
}

/// The tile of a unit, by map_tile's index.
fn tile_of(cx: &UiCx<'_>, unit: UnitRef) -> civ3_game::map::TileRef {
	let map = &cx.gs.scenario.map;
	let u = &cx.gs.units[unit];
	let index = (((map.width >> 1) as u32).wrapping_mul(u.y as u32)
		+ (((u.x as u32) & 0xffff) >> 1))
		& 0xffff;
	map.tile(cx.gs, index as i32)
}

/// The keys of characters (MainScreen::on_key's switch on `ch`): 1.
fn on_character(cx: &mut UiCx<'_>, id: WindowId, ch: i32, ctrl: bool) -> i32 {
	let cur = screen(cx, id).current_unit_holder.current_unit;
	let issue_for = |cx: &mut UiCx<'_>, command: u32, unit: Option<UnitRef>| {
		MainScreen::issue_command(cx, id, command, unit)
	};
	let issue = |cx: &mut UiCx<'_>, command: u32| MainScreen::issue_command(cx, id, command, None);
	let strategy = |cx: &UiCx<'_>, unit: UnitRef, bit: u32| {
		(scenario::unit_type(cx.gs, cx.gs.units[unit].r#type).ai_strategies >> bit) & 1 != 0
	};
	let unit_class = |cx: &UiCx<'_>, unit: UnitRef| {
		scenario::unit_type(cx.gs, cx.gs.units[unit].r#type).unit_class
	};
	let has_city = |cx: &UiCx<'_>, unit: UnitRef| cx.gs.tiles[tile_of(cx, unit)].has_city();
	let can = |cx: &mut UiCx<'_>, unit: UnitRef, command: u32| {
		Unit::can_perform_command(&mut cx.rules(), unit, command)
	};
	let centre = |cx: &mut UiCx<'_>, x: i32, y: i32, a: u32, b: u32, c: u32| {
		MainScreen::center_on(cx, id, x, y, a as i32, b as i32, c as u8);
	};
	let civilopedia = |cx: &mut UiCx<'_>| {
		let civilopedia = cx.ui.civilopedia.id;
		let link = Civilopedia::linked_entry(cx.ui, civilopedia, 0, 0xd) as u32;
		Civilopedia::show_entry(cx, civilopedia, link as i32, 1);
		1
	};
	let capital = |cx: &UiCx<'_>| {
		let player = screen(cx, id).screen_player;
		find_city(cx.gs, cx.gs.players[player as usize].capital)
	};
	let gui = screen(cx, id).main_gui.id;
	let Ok(c) = u8::try_from(ch) else {
		return 1;
	};
	match c {
		b'a' => {
			let Some(cur) = cur else { return 1 };
			let command = if can(cx, cur, 0x20000800) {
				0x20000800
			} else {
				0x10000020
			};
			issue(cx, command);
		}
		b'A' => {
			let Some(cur) = cur else { return 1 };
			if !strategy(cx, cur, 12) {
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
			if can(cx, cur, 0x20000002) || can(cx, cur, 0x20001000) {
				issue(
					cx,
					if has_city(cx, cur) {
						0x20001000
					} else {
						0x20000002
					},
				);
			} else if strategy(cx, cur, 12) {
				issue(
					cx,
					if has_city(cx, cur) {
						0x20001000
					} else {
						0x20000001
					},
				);
			} else if strategy(cx, cur, 14) {
				issue(cx, 0x10000040);
			} else if unit_class(cx, cur) == 2 {
				issue(cx, if c == b'b' { 0x30000001 } else { 0x40001000 });
			} else {
				issue(cx, if c == b'b' { 0x10000010 } else { 0x40000002 });
			}
		}
		b'c' => {
			if ctrl {
				return civilopedia(cx);
			}
			if let Some(cur) = cur {
				let (x, y) = (cx.gs.units[cur].x, cx.gs.units[cur].y);
				centre(cx, x, y, 0, 0, 0);
			}
		}
		b'C' => {
			if ctrl {
				return civilopedia(cx);
			}
			let Some(cur) = cur else { return 1 };
			let tile = &cx.gs.tiles[tile_of(cx, cur)];
			if tile.has_pollution_or_craters(0) != 0 {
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
				&& strategy(cx, cur, 12)
			{
				issue(cx, 0x40000200);
				return 1;
			}
			let form = cx.ui.diplomacy_form.id;
			DiplomacyForm::do_diplomacy(cx, form, none as i32, 0, none as i32, 1, 0, 0, None, None);
		}
		b'e' => {
			if cur.is_some() {
				issue(cx, 0x20);
			}
		}
		b'E' => {
			if capital(cx).is_some() {
				let espionage = cx.ui.espionage_screen.id;
				EspionageState::open_on(cx, espionage, none as i32);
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
				&& strategy(cx, cur, 12)
			{
				issue(cx, 0x40000080);
			}
		}
		b'g' => {
			if ctrl {
				crate::map::map_renderer::toggle_grid(cx);
				dispatch::refresh(cx, id);
			} else if cur.is_some() {
				issue(cx, 0x10);
			}
		}
		b'G' => {
			if ctrl {
				issue(cx, 0x40008000);
			} else {
				MainScreen::confirm_revolution(cx, id);
			}
		}
		b'H' | b'h' => {
			if ctrl {
				if cur.is_some() {
					issue(cx, 0x10000080);
				}
			} else if let Some(city) = capital(cx) {
				let (x, y) = (
					i32::from(cx.gs.cities[city].x),
					i32::from(cx.gs.cities[city].y),
				);
				centre(cx, x, y, 0, 0, 0);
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
			let s = screen_mut(cx, id);
			s.joining = 1;
			s.joining_ctrl = u8::from(ctrl);
			issue_for(cx, if cls == 2 { 0x30000008 } else { 0x10 }, Some(cur));
			screen_mut(cx, id).joining = 0;
		}
		b'J' | b'X' => {
			MainGui::log_jump(cx, gui);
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
				&& Player::count_wonders_with_small_flag(cx.gs, owner, 4, None) > 0
			{
				capacity = scenario::unit_type(cx.gs, r#type).capacity + 1;
			}
			let selected = screen(cx, id)
				.current_unit_holder
				.current_unit
				.expect("the selected unit");
			if capacity > 0 && !Unit::has_ability(cx.gs, selected, 0x12) {
				issue(cx, 0x10000002);
			} else {
				issue(cx, 0x10000001);
			}
		}
		b'L' => MainScreen::cities_popup(cx, id),
		b'm' => {
			if ctrl {
				let menu = cx.ui.game_menu.id;
				GameMenu::show(cx, menu);
			} else if cur.is_some() {
				issue(cx, 0x20000020);
			}
		}
		b'M' => {
			if !ctrl {
				MainScreen::m_key(cx, id);
				return 1;
			}
			cx.gs.scenario.map.renderer.flags = cx.gs.new_game.clean_map;
			if debug(cx, 1) {
				cx.gs.game.debug_bits &= !1;
			} else {
				cx.gs.game.debug_bits |= 1;
			}
			dispatch::refresh(cx, id);
		}
		b'n' => {
			let Some(cur) = cur else { return 1 };
			if ctrl {
				if strategy(cx, cur, 12) {
					issue(cx, 0x40000020);
				}
			} else {
				issue(cx, 0x20000200);
			}
		}
		b'N' => {
			if ctrl {
				MainScreen::clean_map_popup(cx, id);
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
				AudioPreferences::run_prefs(cx, preferences);
				if cx.ui.windows.part::<MainGui>(gui).open != 0 {
					dispatch::refresh(cx, gui);
				}
				return 1;
			}
			if let Some(cur) = cur {
				issue(
					cx,
					if unit_class(cx, cur) == 2 {
						0x30000010
					} else {
						0x10000020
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
					if unit_class(cx, cur) == 2 {
						0x40002000
					} else {
						0x10000008
					},
				);
			}
		}
		b'q' => {
			if ctrl {
				MainScreen::retire(cx, id);
			}
		}
		b'Q' => {
			if !ctrl {
				return 1;
			}
			MainScreen::cancel(cx, id);
			if cx.gs.quit_game != 0 {
				cx.gs.back_to_menu = 1;
			}
		}
		b'r' => {
			let Some(cur) = cur else { return 1 };
			if ctrl {
				issue(cx, 0x40000008);
			} else if unit_class(cx, cur) == 2 {
				issue(cx, 0x30000002);
			} else {
				let road = cx.gs.tiles[tile_of(cx, cur)].has_road(cx.gs, 0) != 0;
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
					if unit_class(cx, cur) == 2 {
						0x30000008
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
				&& unit_class(cx, cur) == 2
			{
				issue(cx, 0x30000004);
			}
		}
		b'S' => {
			issue(cx, 0x10000200);
		}
		b't' => {
			if ctrl && cur.is_some() {
				issue(cx, 0x20004000);
			}
		}
		b'T' => {
			if cur.is_some() {
				issue(cx, 0x10000004);
			}
		}
		b'u' => {
			if cur.is_some() {
				issue(cx, 0x10000100);
			}
		}
		b'U' => {
			if let Some(cur) = cur {
				let r#type = cx.gs.units[cur].r#type;
				MainScreen::upgrade_all_units(cx, id, r#type);
			}
		}
		b'w' => {
			if cur.is_some() {
				issue(cx, 2);
			}
		}
		b'W' => {
			if let Some(cur) = cur
				&& strategy(cx, cur, 12)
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
				issue(cx, 0x40000001);
			}
		}
		b'Z' | b'z' => {
			// The map zoomed in or out about the middle of the tiles shown.
			let s = screen(cx, id);
			let mut x = (s.screen_tile_right + s.screen_tile_left) / 2;
			let y = (s.screen_tile_bottom + s.screen_tile_top) / 2;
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
				literals::str_map_zoom.get(),
				u32::from(zoomed != 0),
				0,
			);
			centre(cx, x - 1, y - 1, 0, 1, 0);
		}
		b'$' => {
			if is_multiplayer(cx.gs) || !debug(cx, 4) || is_multiplayer(cx.gs) {
				return 1;
			}
			// The debug treasury: 100 more, its key part a number of the
			// clock.
			let player = screen(cx, id).screen_player;
			let p = &mut cx.gs.players[player as usize];
			let mut total = p.gold_rest + p.gold_key + 100;
			let part;
			if total > 0 {
				part = milliseconds() % (total as u32) - 0x3039;
			} else {
				total = 0;
				part = milliseconds() % 0xd431 - 0x8235;
			}
			p.gold_key = part as i32;
			p.gold_rest = total - part as i32;
			dispatch::refresh(cx, gui);
		}
		b'-' | b'_' => {
			let s = screen_mut(cx, id);
			let v = s.scroll_speed - 1;
			s.scroll_speed = v.clamp(0, 2);
		}
		b'+' | b'=' => {
			let s = screen_mut(cx, id);
			let v = s.scroll_speed + 1;
			s.scroll_speed = v.clamp(0, 2);
		}
		b' ' => {
			let s = screen_mut(cx, id);
			if s.dragging != 0 {
				s.dragging = 0;
				s.animator.keep_cursor = 1;
			}
			s.drag = [-1; 4];
			if s.mode_5 != 0 || s.mode != 0 {
				let redraw = cx.gs.scenario.map.renderer.range_shown != 0;
				if screen(cx, id).mode != 0 {
					end_mode(cx, id);
				}
				retarget(cx, id);
				cx.gs.scenario.map.renderer.range_shown = 0;
				if redraw {
					dispatch::refresh(cx, id);
				}
				if screen(cx, id).mode != 0 {
					end_mode(cx, id);
				}
				retarget(cx, id);
				screen_mut(cx, id).animator.map_redraw = 1;
			}
			if screen(cx, id).current_unit_holder.current_unit.is_some() {
				issue(cx, 1);
				return 1;
			}
			if debug(cx, 2) {
				screen_mut(cx, id).turn_waiting = 0;
			}
		}
		b'<' => MainScreen::zoom_key(cx, id, 1, 1),
		b',' => MainScreen::zoom_key(cx, id, 1, 0),
		b'>' => MainScreen::zoom_key(cx, id, 0, 1),
		b'.' => MainScreen::zoom_key(cx, id, 0, 0),
		b'{' => MainScreen::bracket_key(cx, id, 1, 1),
		b'[' => MainScreen::bracket_key(cx, id, 1, 0),
		b'}' => MainScreen::bracket_key(cx, id, 0, 1),
		b']' => MainScreen::bracket_key(cx, id, 0, 0),
		_ => {}
	}
	1
}

/// A mode ended by a key: no mode, the arrow, and the cursor shown anew.
fn end_mode(cx: &mut UiCx<'_>, id: WindowId) {
	let s = screen_mut(cx, id);
	s.mode = 0;
	s.mode_5 = 0;
	Window::set_cursor(cx, id, MainScreen::mode_7f00);
	crate::engine::window::message_pump::cursor_update(cx);
}

/// A mode's target redone at the tile under the mouse, where it is in one.
/// The original writes the tile into the key handler's argument slots,
/// which it reads no more.
fn retarget(cx: &mut UiCx<'_>, id: WindowId) {
	screen_mut(cx, id).unknown_4ed4 = -1;
	let (mut tile_x, mut tile_y) = (0, 0);
	let (mouse_x, mouse_y) = (screen(cx, id).mouse_x, screen(cx, id).mouse_y);
	if MainScreen::tile_from_point(cx, id, mouse_x, mouse_y, &mut tile_x, &mut tile_y) != 0 {
		MainScreen::mode_target(cx, id, tile_x, tile_y);
		let mode = screen(cx, id).mode;
		if mode != 0 && mode != MainScreen::mode_7f00 {
			MainScreen::mode_path(cx, id);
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
	let popup = crate::popup::popup::get_popup_form(cx);
	if cx.gs.game.is_offline_mp == 0 && cx.gs.game.is_pbem == 0 {
		return;
	}
	let me = cx.ui.screen_player() as u32 as usize;
	let name = |cx: &mut UiCx<'_>| {
		let p = &cx.gs.players[me];
		if p.custom_formal_name.chars[0] != 0 {
			return p.custom_formal_name.view().to_vec();
		}
		let race = p.race;
		scenario::civilization(cx.gs, race).get_name(cx.es).to_vec()
	};
	if cx.gs.players[player as usize].password.view() != literals::str_none.get() {
		let n = name(cx);
		text_param_string(cx.es, 1, &n, -1, -1);
		let script = cx.ui.script_path.view().to_vec();
		Popup::form_set_text(
			cx,
			popup,
			&script,
			literals::str_mp_retrieve_password.get(),
			0xe4,
			Some(literals::str_none.get()),
			0x44,
			None,
		);
		if Popup::show(cx, popup, 0, None) as u32 != 0 {
			return;
		}
		let entered = cx.es.entered_text[0].view().to_vec();
		if entered != cx.gs.players[me].password.view() && entered != cx.gs.game.password.view() {
			set_script_text(cx, popup, literals::str_mp_invalid_password.get(), !0, 0);
			Popup::show(cx, popup, 0, None);
			return;
		}
	}
	let n = name(cx);
	text_param_string(cx.es, 1, &n, -1, -1);
	let script = cx.ui.script_path.view().to_vec();
	dispatch::set_script_text(
		cx,
		popup,
		&script,
		literals::str_mp_enter_password.get(),
		0xe4,
		Some(literals::str_none.get()),
		0x44,
		None,
	);
	let cancelled = Popup::show(cx, popup, 0, None) as u32 != 0;
	if cancelled {
		cx.gs.players[me].password.assign(literals::str_none.get());
	} else {
		let entered = cx.es.entered_text[0].view().to_vec();
		cx.gs.players[me].password.assign(&entered);
	}
}
