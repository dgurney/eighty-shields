//! The setup screen's life and its static objects (the screen, its
//! pickers and the players' records), the most players it takes, and the
//! records put in order before the game starts.

use civ3_engine::pcx::Buffer;
use civ3_engine::regions::WindowId;
use civ3_game::net::mp_player::{self, PlayerData};

use crate::controls::FlatButton;
use crate::engine::form::GraphicWindow;
use crate::engine::window::window_statics::{ExitDestroyer, at_exit};
use crate::mp::{construct_sprite, destruct_sprite, human_leader, leader, set_vtables};
use crate::mp_setup_screen::{NetSetupComboBox, NetSetupWindow};
use crate::net::state::NetworkState;
use crate::picker::{ComboBox, ComboBoxRef};
use crate::scroll_bar::ScrollBar;
use crate::state::UiCx;
use crate::text_field::EditBox;

impl NetSetupComboBox {
	/// Its constructor (0x004961e0): the picker's, its vtable, and its id
	/// 0.
	pub fn construct(cx: &mut UiCx<'_>, picker: ComboBoxRef) {
		ComboBox::construct(cx, picker);
		cx.ui.windows.pickers[picker].picker.vtable =
			civ3_base::vtable!(NET_SETUP_COMBO_BOX_VTABLE);
		NetSetupComboBox::set_id(&mut cx.ui.windows, picker, 0);
	}

	/// Its destructor (0x00496200): its vtable and its id 0, then the
	/// picker's.
	pub fn destruct(cx: &mut UiCx<'_>, picker: ComboBoxRef) {
		cx.ui.windows.pickers[picker].picker.vtable =
			civ3_base::vtable!(NET_SETUP_COMBO_BOX_VTABLE);
		NetSetupComboBox::set_id(&mut cx.ui.windows, picker, 0);
		ComboBox::destruct(cx, picker);
	}
}

fn vtables(cx: &mut UiCx<'_>, id: WindowId) {
	set_vtables(
		cx,
		id,
		civ3_base::vtable!(NET_SETUP_WINDOW_VTABLE),
		civ3_base::vtable!(NET_SETUP_WINDOW_SURFACE_VTABLE),
	);
}

fn session<'a>(cx: &'a mut UiCx<'_>, id: WindowId) -> &'a mut NetSetupWindow {
	cx.ui.windows.part_mut::<NetSetupWindow>(id)
}

impl NetSetupWindow {
	/// Its constructor (0x00496010): its form, sprites, buttons, pickers,
	/// surface, chat field and scroll bars, in the order of their places,
	/// then its vtables.
	pub fn construct(cx: &mut UiCx<'_>, id: WindowId) {
		GraphicWindow::construct(cx, id);
		let session_data = session(cx, id).clone_members();
		for sprite in session_data.limits_sprites {
			construct_sprite(cx, sprite);
		}
		FlatButton::construct(cx, session_data.limits_button);
		for picker in session_data.settings {
			NetSetupComboBox::construct(cx, picker);
		}
		FlatButton::construct(cx, session_data.close_button);
		for sprite in session_data.sprites {
			construct_sprite(cx, sprite);
		}
		cx.engine(|calls, ui| {
			ui.windows.part_mut::<NetSetupWindow>(id).unused_buffer = Buffer::new(calls);
		});
		for button in session_data.ready_buttons {
			FlatButton::construct(cx, button);
		}
		for picker in session_data.civs.into_iter().chain(session_data.players) {
			NetSetupComboBox::construct(cx, picker);
		}
		EditBox::construct(cx, session_data.chat_field);
		ScrollBar::construct(cx, session_data.messages_bar);
		ScrollBar::construct(cx, session_data.rules_bar);
		vtables(cx, id);
	}

	/// Its destructor (0x00496220): its vtables, then its members ended,
	/// back.
	pub fn destruct(cx: &mut UiCx<'_>, id: WindowId) {
		vtables(cx, id);
		let session_data = session(cx, id).clone_members();
		ScrollBar::destruct(cx, session_data.rules_bar);
		ScrollBar::destruct(cx, session_data.messages_bar);
		EditBox::destruct(cx, session_data.chat_field);
		for picker in session_data
			.civs
			.into_iter()
			.chain(session_data.players)
			.rev()
		{
			NetSetupComboBox::destruct(cx, picker);
		}
		for button in session_data.ready_buttons.into_iter().rev() {
			FlatButton::destruct(cx, button);
		}
		let mut surface = std::mem::take(&mut session(cx, id).unused_buffer);
		surface.destruct(cx);
		session(cx, id).unused_buffer = surface;
		for sprite in session_data.sprites.into_iter().rev() {
			destruct_sprite(cx, sprite);
		}
		FlatButton::destruct(cx, session_data.close_button);
		for picker in session_data.settings.into_iter().rev() {
			NetSetupComboBox::destruct(cx, picker);
		}
		FlatButton::destruct(cx, session_data.limits_button);
		for sprite in session_data.limits_sprites.into_iter().rev() {
			destruct_sprite(cx, sprite);
		}
		GraphicWindow::destruct(cx, id);
	}

	/// Its deleting destructor, slot 0 of net_setup_window_vtable (0x004966d0):
	/// the destructor, and the storage freed where `flags` has 1.
	pub fn delete_instance(cx: &mut UiCx<'_>, id: WindowId, free: bool) {
		NetSetupWindow::destruct(cx, id);
		if free {
			cx.ui.windows.free(cx.es, id);
		}
	}

	/// The same from its surface's slot 3 (0x004961d0).
	pub fn delete_owned(cx: &mut UiCx<'_>, id: WindowId, free: bool) {
		NetSetupWindow::delete_instance(cx, id, free);
	}

	/// Its members' handles, in the order of their places.
	fn clone_members(&self) -> Members {
		Members {
			limits_sprites: self.limits_sprites,
			limits_button: self.limits_button.id,
			settings: self.settings.map(|p| p.picker),
			close_button: self.close_button.id,
			sprites: std::iter::once(self.background)
				.chain(self.ready_sprites)
				.chain(self.ready_mark_sprites)
				.chain(self.player_number_sprites)
				.collect(),
			ready_buttons: self.ready_buttons.map(|b| b.id),
			civs: self.civs.map(|p| p.picker),
			players: self.players.map(|p| p.picker),
			chat_field: self.chat_field.id,
			messages_bar: self.messages_bar.id,
			rules_bar: self.rules_bar.id,
		}
	}
}

/// The screen's members' handles.
struct Members {
	limits_sprites: [crate::windows::Held<civ3_engine::flc::Sprite>; 3],
	limits_button: WindowId,
	settings: [ComboBoxRef; 11],
	close_button: WindowId,
	sprites: Vec<crate::windows::Held<civ3_engine::flc::Sprite>>,
	ready_buttons: [WindowId; 8],
	civs: [ComboBoxRef; 8],
	players: [ComboBoxRef; 8],
	chat_field: WindowId,
	messages_bar: WindowId,
	rules_bar: WindowId,
}

/// The most players the screen takes (0x004966b0, which its callers call
/// with the screen in ecx, unread): the map's, at most the scenario's
/// civilizations less random.
pub fn mp_session_player_limit(cx: &UiCx<'_>) -> i32 {
	let civs = cx.gs.scenario.civilization_count - 1;
	cx.gs.scenario.map.civ_count.min(civs)
}

/// A record's place traded with another's (0x004847f0): records `a` and
/// `b` of the players' records swapped whole.
pub fn mp_player_record_swap(net: &mut NetworkState, a: u32, b: u32) {
	net.mp_player_record_base
		.swap(a as i32 as usize, b as i32 as usize);
}

/// Whether a record's player is played: by a machine, a person at the host
/// or the AI.
fn played(kind: i32) -> bool {
	kind == mp_player::REMOTE || kind == mp_player::PERSON || kind == mp_player::AI
}

fn unplayed(kind: i32) -> bool {
	kind == mp_player::OPEN || kind == mp_player::CLOSED
}

/// The records put in order before the game starts (0x00494220): the
/// played slots before the open and closed, the scenario's players and
/// leaders with them, or a saved game's records at their players' places.
pub fn fix_player_numbers(cx: &mut UiCx<'_>) {
	let screen = cx.ui.net_setup_window.id;
	let from_save = |cx: &UiCx<'_>| cx.ui.windows.part::<NetSetupWindow>(screen).from_save != 0;
	let kind = |cx: &UiCx<'_>, k: i32| cx.ui.net.record(k as u32).kind;
	fn record<'a>(cx: &'a mut UiCx<'_>, k: i32) -> &'a mut PlayerData {
		cx.ui.net.record_mut(k as u32)
	}
	let leaders = |cx: &UiCx<'_>| human_leader(cx);
	let swap = |cx: &mut UiCx<'_>, a: i32, b: i32| {
		mp_player_record_swap(&mut cx.ui.net, a as u32, b as u32);
	};
	let limit = |cx: &UiCx<'_>| mp_session_player_limit(cx);
	// A new game's played slots moved before the open and closed ones, a
	// played one from the end each time with the first unplayed (whose
	// kinds the searches take without a bound: a kind of neither sort
	// stops the first one for good). Without a scenario's human leaders
	// their players swap in the scenario too, and the records take their
	// places' numbers; with them, the records' numbers [what: not known,
	// the record's slot] where they are set.
	let (mut a, mut b) = (1, 8);
	if !leaders(cx) {
		while !from_save(cx) && a < b {
			while played(kind(cx, a)) {
				a += 1;
			}
			while unplayed(kind(cx, b)) && b > 0 {
				b -= 1;
			}
			if !unplayed(kind(cx, a)) || !played(kind(cx, b)) || b <= a {
				continue;
			}
			if from_save(cx) {
				break;
			}
			let (pa, pb) = (record(cx, a).player, record(cx, b).player);
			cx.gs.scenario.swap_players(pa, pb);
			swap(cx, a, b);
			if !leaders(cx) {
				let player_record = record(cx, a);
				player_record.player = a;
				player_record.slot = a;
				let player_record = record(cx, b);
				player_record.player = b;
				player_record.slot = b;
			}
		}
	} else if !from_save(cx) {
		while a < b {
			while played(kind(cx, a)) {
				a += 1;
			}
			while unplayed(kind(cx, b)) && b > 0 {
				b -= 1;
			}
			if !unplayed(kind(cx, a)) || !played(kind(cx, b)) {
				continue;
			}
			if a >= b {
				break;
			}
			swap(cx, a, b);
			if record(cx, a).slot > 0 {
				record(cx, a).slot = a;
			}
			if record(cx, b).slot > 0 {
				record(cx, b).slot = b;
			}
		}
	}
	loop {
		if leaders(cx) {
			// The played records in their players' order, by adjacent
			// swaps until none is made.
			let mut sorted = true;
			let mut i = 1;
			while i < limit(cx) {
				let (r_player, r_kind) = (record(cx, i).player, kind(cx, i));
				let (next_player, next_kind) = (record(cx, i + 1).player, kind(cx, i + 1));
				if r_player <= next_player || !played(r_kind) || !played(next_kind) || from_save(cx)
				{
					i += 1;
					continue;
				}
				sorted = false;
				swap(cx, i, i + 1);
				record(cx, i).slot = i;
				record(cx, i + 1).slot = i + 1;
				i += 1;
			}
			if sorted {
				break;
			}
		} else {
			// A saved game's records with machines moved to their players'
			// places, until none moves.
			if !from_save(cx) {
				break;
			}
			let mut placed = true;
			for i in 1..=mp_player::MACHINES as i32 {
				let (player, id) = {
					let player_record = record(cx, i);
					(player_record.player, player_record.id)
				};
				if player == i || id == 0 {
					continue;
				}
				swap(cx, i, player);
				placed = false;
			}
			if placed {
				break;
			}
		}
	}
	// With a scenario's human leaders, the scenario's leaders swapped so
	// that each played record's civilization has its slot's leader: the
	// first later leader of it moved to the slot.
	if !leaders(cx) {
		return;
	}
	let mut i = 1;
	while i < limit(cx) {
		if !played(kind(cx, i)) {
			i += 1;
			continue;
		}
		let civ = record(cx, i).civ;
		if leader(cx, i - 1).civ == civ {
			i += 1;
			continue;
		}
		let mut j = i;
		while j < cx.gs.scenario.leader_count {
			if leader(cx, j).civ != civ {
				j += 1;
				continue;
			}
			cx.gs.scenario.swap_players(j, i - 1);
			break;
		}
		i += 1;
	}
}

/// The static constructor of the global mp_session (in the C runtime's
/// table of initialisers), and its destructor registered.
pub fn mp_session_static_initialize(cx: &mut UiCx<'_>) {
	let id = cx.ui.net_setup_window.id;
	NetSetupWindow::construct(cx, id);
	at_exit(cx, ExitDestroyer::NetSetupWindowStaticDestroy);
}

/// That destructor, which exit calls.
pub fn mp_session_static_destroy(cx: &mut UiCx<'_>) {
	let id = cx.ui.net_setup_window.id;
	NetSetupWindow::destruct(cx, id);
}

/// A static object of no constructor and an empty destructor after the
/// screen's [what: which global], whose destructor it registers.
pub fn mp_empty_static_initialize(cx: &mut UiCx<'_>) {
	at_exit(cx, ExitDestroyer::MpEmptyStaticDestroy);
}

pub fn mp_empty_static_destroy() {}

/// The players' records' static constructor: the 33 records constructed,
/// and their destructor registered.
pub fn mp_player_records_static_initialize(cx: &mut UiCx<'_>) {
	for record in cx.ui.net.mp_player_record_base.iter_mut() {
		*record = PlayerData::new();
	}
	at_exit(cx, ExitDestroyer::MpPlayerRecordsStaticDestroy);
}

/// The records' destructor, an empty one that the linker folded with the
/// scenario records' base's.
pub fn mp_player_records_static_destroy() {}

/// The setup's slots of names emptied, in the C runtime's table of
/// initialisers.
pub fn mp_slots_static_initialize(cx: &mut UiCx<'_>) {
	crate::net::state::clear_slots(&mut cx.ui.net);
}
