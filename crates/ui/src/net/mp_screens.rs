//! The network game's waits for the screens and units, and its run of the
//! game's loop.

use civ3_base::FixedString;
use civ3_base::literals::source as literals;
use civ3_engine::regions::WindowId;
use civ3_game::game::clamp_int;
use civ3_game::net::message::MessageKind;
use civ3_game::net::multiplayer::is_multiplayer;
use civ3_game::player::Leader;
use civ3_game::state::find_unit;
use civ3_game::unit::{DestinationInfo, Unit, UnitRef};

use crate::controls::context_menu_items::window_dismiss;
use crate::controls::window::{window_hide, window_redraw};
use crate::engine::form::Window;
use crate::main_screen::Console;
use crate::net::messages::MoveAutomatedUnitsMessage;
use crate::net::mp_setup;
use crate::net::poll::{game_type, made, send_message_to_all};
use crate::popup::BasePopup;
use crate::state::UiCx;

/// The screens that a network game's step closes, in mp_pump's order
/// (0x004698d9..0x004699ac), between the advisors' and the tile's menu.
fn closed_screens(cx: &UiCx<'_>) -> [WindowId; 9] {
	let ui = &*cx.ui;
	[
		ui.city_management.id,
		ui.civilopedia.id,
		ui.demographics.id,
		ui.era_splash.id,
		ui.governor.id,
		ui.city_view.id,
		ui.spaceship_screen.id,
		ui.wonder_movie.id,
		ui.wonders_screen.id,
	]
}

fn shown(cx: &mut UiCx<'_>, window: WindowId) -> bool {
	Window::shown(cx, window) != 0
}

/// Whether clamp_int(v, 0, 9999) answers for a unit's points left as the
/// callers inline it: whether there are any, the difference's sign first
/// (mp_get_next_unit's at 0x004689fc..0x00468a0c).
fn any_left(full: u32, used: u32) -> bool {
	full.wrapping_sub(used) as i32 > 0
}

fn alive(cx: &UiCx<'_>, unit: UnitRef) -> bool {
	any_left(
		Unit::max_hit_points(cx.gs, unit) as u32,
		cx.gs.units[unit].damage as u32,
	)
}

fn can_move(cx: &UiCx<'_>, unit: UnitRef) -> bool {
	any_left(
		Unit::max_move_points(cx.gs, unit) as u32,
		cx.gs.units[unit].moves_used as u32,
	)
}

/// The unit's hit points left, by clamp_int as the original calls it
/// (0x0046893d..0x0046894f).
fn hit_points_left(cx: &UiCx<'_>, unit: UnitRef) -> i32 {
	let full = Unit::max_hit_points(cx.gs, unit);
	clamp_int(
		(full as u32).wrapping_sub(cx.gs.units[unit].damage as u32) as i32,
		0,
		9999,
	)
}

fn current_unit(cx: &UiCx<'_>) -> Option<UnitRef> {
	cx.ui
		.windows
		.part::<Console>(cx.ui.console.id)
		.current_unit_holder
		.current_unit
}

fn select(cx: &mut UiCx<'_>, unit: Option<UnitRef>) {
	let screen = cx.ui.console.id;
	Console::set_active_unit(cx, screen, unit, 0);
}

fn refresh_game_interface(cx: &mut UiCx<'_>) {
	let gui = cx.ui.game_interface();
	window_redraw(cx, gui);
}

/// Whether this machine's player acts now: always, but in a game of type
/// 1 only in its turn (`crate::net::senders`'s `may_act`).
pub(crate) fn may_act(cx: &UiCx<'_>) -> bool {
	game_type(cx) != mp_setup::TURN_BASED || cx.gs.mp_peer.turn_begun != 0
}

/// (0x004698a0, mp_pump) The screens that the network game's step closes
/// closed: the diplomacy screen left, the advisors ended where they may
/// close, the City View and the others closed, the tile's menu dismissed.
pub fn pump(cx: &mut UiCx<'_>) {
	let diplomacy = cx.ui.diplomacy_window.id;
	if cx
		.ui
		.windows
		.part::<crate::diplomacy_form::DiplomacyWindow>(diplomacy)
		.is_open
		!= 0
	{
		crate::dispatch::leave(cx, diplomacy, 0);
	}
	let advisors = cx.ui.advisors.id;
	if shown(cx, advisors)
		&& shown(cx, advisors)
		&& crate::advisors_form::AdvisorWindow::can_close_shown(cx, advisors)
	{
		crate::dispatch::release_modal(cx, advisors);
		window_hide(cx, advisors);
	}
	for screen in closed_screens(cx) {
		if shown(cx, screen) {
			window_hide(cx, screen);
		}
	}
	let menu = cx.ui.right_click_menu.id;
	if shown(cx, menu) {
		window_dismiss(cx, menu);
	}
}

/// (0x00469810, mp_screens_free) Whether no screen of the network game's
/// blocks a popup: the diplomacy screen, the advisors (where
/// `advisors_too`), the screens that its step closes, the tile's menu, the
/// espionage screen and a spy's mission pending (where `espionage_too`),
/// the palace, the victory status and the preferences, and a running popup
/// that cannot wait.
pub fn screens_free(cx: &mut UiCx<'_>, espionage_too: bool, advisors_too: bool) -> bool {
	let diplomacy = cx.ui.diplomacy_window.id;
	if cx
		.ui
		.windows
		.part::<crate::diplomacy_form::DiplomacyWindow>(diplomacy)
		.is_open
		!= 0
	{
		return false;
	}
	let advisors = cx.ui.advisors.id;
	if advisors_too && shown(cx, advisors) {
		return false;
	}
	for screen in closed_screens(cx) {
		if shown(cx, screen) {
			return false;
		}
	}
	let (menu, espionage) = (cx.ui.right_click_menu.id, cx.ui.espionage_window.id);
	if shown(cx, menu) || shown(cx, espionage) {
		return false;
	}
	let pending = cx
		.ui
		.windows
		.part::<crate::advisor_espionage::EspionageWindow>(espionage)
		.open;
	if espionage_too && pending != 0 {
		return false;
	}
	for screen in [
		cx.ui.palace_view.id,
		cx.ui.histograph_view.id,
		cx.ui.preferences_screen.id,
	] {
		if shown(cx, screen) {
			return false;
		}
	}
	if let Some(popup) = cx.ui.popup_running
		&& shown(cx, popup)
		&& cx.ui.windows.part::<BasePopup>(popup).flags & BasePopup::NONBLOCKING == 0
	{
		return false;
	}
	true
}

/// (0x004688f0, mp_get_next_unit) The main screen's selection moved on in a
/// network game: none where this machine's player sits out or may not
/// act; else, once the step is past the turn's first two, the next unit
/// with hit points, and where none or the same, the units assembled again
/// and the next that can move, unescorted, without orders and in no
/// battle at the selected unit's place.
pub fn get_next_unit(cx: &mut UiCx<'_>) {
	let before = current_unit(cx);
	let screen = cx.ui.console.id;
	let me = cx.ui.screen_player();
	if Console::player_sits_out(cx, me) != 0 || !may_act(cx) {
		select(cx, None);
		return;
	}
	let mp = &cx.gs.mp_peer;
	if mp.turn_slice - mp.progress_from <= 2 {
		return;
	}
	if let Some(before) = before
		&& hit_points_left(cx, before) == 0
	{
		select(cx, None);
	}
	let mut next = Console::ready_search(cx, screen);
	if let Some(u) = next
		&& hit_points_left(cx, u) == 0
	{
		next = None;
	}
	select(cx, next);
	if current_unit(cx) == before {
		if current_unit(cx).is_some() {
			select(cx, None);
			refresh_game_interface(cx);
			return;
		}
	} else if current_unit(cx).is_some() {
		refresh_game_interface(cx);
		return;
	}
	Console::update_ready_units(cx, screen);
	let u = Console::ready_search(cx, screen);
	if let Some(unit) = u
		&& alive(cx, unit)
		&& can_move(cx, unit)
		&& !cx.gs.units[unit].has_protectors()
		&& cx.gs.units[unit].protected_unit() <= 0
		&& cx.gs.units[unit].orders == 0
	{
		let cur = current_unit(cx);
		let busy = match cur {
			Some(cur) => {
				let (x, y) = (cx.gs.units[cur].x, cx.gs.units[cur].y);
				can_move(cx, cur) && !check_for_battles_in_tile(cx, x, y)
			}
			None => false,
		};
		if !busy {
			select(cx, Some(unit));
			let (x, y) = (cx.gs.units[unit].x, cx.gs.units[unit].y);
			Console::show_tile(cx, screen, x, y);
		}
	}
	if current_unit(cx) != before {
		refresh_game_interface(cx);
	}
}

/// (0x004695f0, mp_move_automated_units) The network game's loop: a new resolution
/// taken, the network polled, a new game's starting rates sent once the
/// game's first steps have run, the next unit waited for, and the run of
/// the player's orders asked of the others once a turn where it has no unit
/// to move, until the game is won; then the deferred deletions flushed.
pub fn control_turn(cx: &mut UiCx<'_>) {
	loop {
		if cx.gs.quit_game != 0 {
			break;
		}
		// A new resolution taken while the game runs.
		crate::screens::screen_fit::screen_fit_on_map(cx);
		crate::net::poll::poll(cx);
		// Rate changes sent before then are dropped.
		if cx.gs.mp_peer.started() {
			crate::advisors::advisor_domestic::take_start_rates(cx);
		}
		let cur = current_unit(cx);
		if cur.is_none_or(|cur| !can_move(cx, cur)) {
			if cx.gs.game.preferences & civ3_game::game::Game::NO_UNIT_CYCLE != 0 {
				select(cx, None);
			} else {
				get_next_unit(cx);
			}
		}
		let player = cx.ui.screen_player();
		let sent = cx
			.gs
			.mp_peer
			.run_sent
			.get(player as u32 as usize)
			.is_some_and(|&sent| sent != 0);
		if current_unit(cx).is_none()
			&& !sent
			&& cx.gs.quit_game == 0
			&& (game_type(cx) == mp_setup::SIMULTANEOUS_MOVES
				|| game_type(cx) == mp_setup::TURN_BASED)
		{
			let mut message =
				made::<MoveAutomatedUnitsMessage>(cx, MessageKind::MoveAutomatedUnits);
			message.player = player;
			// The head's time overwritten with the player's mark
			// (0x004696b1).
			message.head.turn_slice_elapsed_ms = ((cx.ui.screen_player() * 5 + 0x20d) * 2) as u32;
			send_message_to_all(cx, &mut message);
			let me = cx.ui.screen_player() as u32 as usize;
			if let Some(sent) = cx.gs.mp_peer.run_sent.get_mut(me) {
				*sent = 1;
			}
		}
		if civ3_game::victory::check(&mut cx.rules(), false) {
			break;
		}
	}
	civ3_game::trash_array::deferred_deletions_flush(&mut cx.rules());
}

/// (0x004697b0, mp_check_for_battles_in_tile) Whether a waiting battle is at (x,
/// y): its attacker's place, its opponent's, or the tile it attacks.
pub fn check_for_battles_in_tile(cx: &mut UiCx<'_>, x: i32, y: i32) -> bool {
	// The holders of the tile a battle's unit faces, a local of the
	// original's frame (0x00469801).
	let mut shown_here = false;
	let mut node = cx.gs.mp_peer.attacks.first;
	while let Some(at) = node {
		let item = &cx.gs.mp_peer.attacks.nodes[at];
		let (id, next) = (item.id, item.next);
		node = next;
		let Some(unit) = find_unit(cx.gs, id) else {
			continue;
		};
		let mut holders = DestinationInfo::default();
		let direction = cx.gs.units[unit].battle.attack_direction;
		Unit::destination_info_toward(cx.gs, unit, direction, &mut holders);
		if cx.gs.units[unit].x == x && cx.gs.units[unit].y == y {
			shown_here = true;
			continue;
		}
		if let Some(opponent) = Unit::enemy(cx.gs, unit)
			&& cx.gs.units[opponent].x == x
			&& cx.gs.units[opponent].y == y
		{
			shown_here = true;
			continue;
		}
		if holders.x == x && holders.y == y {
			shown_here = true;
		}
	}
	shown_here
}

impl Console {
	/// (0x004da070, main_screen_ask_city_name) The name of the screen
	/// player's next city asked of the player, or in a network game taken
	/// as made: whether it was given (in the snippets' first entered text).
	pub fn settlement_name(cx: &mut UiCx<'_>, id: WindowId) -> bool {
		// The proposed name, a local of the original's frame (0x004da07e)
		// that the name's maker and the popup's field are given.
		let mut name = FixedString::<0x104>::new();
		let popup = crate::popup::popup::popup_form(cx);
		let me = cx.ui.windows.part::<Console>(id).screen_player;
		Leader::name_next_city(&mut cx.rules(), me, name.data_mut(), None);
		if is_multiplayer(cx.gs) {
			// strcat onto the emptied text: the name, as the network game
			// takes it without asking.
			let entered = &mut cx.es.entered_text[0];
			entered.data_mut()[0] = 0;
			entered.append(name.view());
			return true;
		}
		let script = cx.ui.script_path.view().to_vec();
		crate::dispatch::start_popup(
			cx,
			popup,
			&script,
			literals::STR_NEWCITY,
			0x17,
			Some(name.view()),
			0x44,
			None,
		);
		BasePopup::exec(cx, popup, 0, None) == 0
	}
}
