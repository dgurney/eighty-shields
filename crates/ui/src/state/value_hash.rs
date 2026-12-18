//! The value hash's entry: the value hash that the scripted session's
//! `hash` step takes (`civ3_window::Game::value_hash`, which the
//! interface's context implements), which is the game's walk
//! (`civ3_game::state::value_hash::walk`) followed on the same hasher by
//! what the interface keeps of the game.

use std::io::Write;

use civ3_base::hash::Hasher;
use civ3_engine::state::EngineState;
use civ3_game::state::GameState;
use civ3_game::state::value_hash::walk;
use civ3_window::ValueHash;

use crate::engine::form::Window;
use crate::list_box::ListBoxBase;
use crate::main_screen::GameInterface;
use crate::mp_filters::FiltersWindow;
use crate::replay_screen::ReplayScreen;
use crate::state::InterfaceState;

/// The state's hash by value, writing each value's path and value to
/// `dump` where given: the game's walk, then the interface's tail.
pub fn value_hash(
	gs: &GameState,
	es: &EngineState,
	ui: &InterfaceState,
	dump: Option<&mut dyn Write>,
) -> ValueHash {
	let mut h = match dump {
		Some(dump) => Hasher::with_dump(dump),
		None => Hasher::new(),
	};
	walk(&mut h, gs, es);
	interface_tail(&mut h, ui);
	ValueHash {
		hash: h.value(),
		elsewhere: h.elsewhere(),
	}
}

/// What the walk adds after the game: with CIV3R_HASH_CHAT, the text the
/// chat log received (0x00554050) by sender, without its fonts or when it
/// was drawn (`GameInterface::messages` and `message_from` from `next_message`
/// round, each whose sender is a player, 1 to 31, in the group
/// `received_chat`); while Summary Replay is open, its event list's count
/// (`summary_replay_event_count`, the rows of `ReplayScreen::events`'s
/// list part), as Back removes the golden-age row from it (0x0058f950);
/// and while the lobby's Filters screen is open, the checked boxes and the
/// ping cap that Apply kept (`mp_filter_boxes`, `mp_filter_ping`;
/// 0x0047d580, 0x0047b850).
pub fn interface_tail(h: &mut Hasher<'_>, ui: &InterfaceState) {
	if std::env::var_os("CIV3R_HASH_CHAT").is_some_and(|chat| !chat.is_empty()) {
		// Multiplayer replays can check the text delivered to the chat log
		// (0x00554050) without hashing its fonts or when it was drawn.
		let gui = ui.windows.part::<GameInterface>(ui.game_interface());
		let count = gui.message_from.len() as u32;
		let first = gui.next_message as u32;
		h.group("received_chat", |h| {
			for i in 0..count {
				let slot = (first.wrapping_add(i) % count) as usize;
				let sender = gui.message_from[slot];
				if sender <= 0 || sender >= 32 {
					continue;
				}
				h.field("sender", &gui.message_from[slot]);
				h.field("text", &gui.messages[slot]);
			}
		});
	}
	// Back removes the golden-age row from the event list (0x0058f950).
	// Track the list contents' count while Summary Replay is open.
	let replay = ui.replay_screen.id;
	if ui.windows.window(replay).style & Window::OPEN_STYLE != 0 {
		let events = ui.windows.part::<ReplayScreen>(replay).events.id;
		let count = ui.windows.part::<ListBoxBase>(events).rows.list.count;
		h.field("summary_replay_event_count", &count);
	}
	// Reopening the lobby's Filters screen loads the checked boxes and
	// ping cap that Apply kept (0x0047d580, 0x0047b850).
	let filters = ui.filters_window.id;
	if ui.windows.window(filters).style & Window::OPEN_STYLE != 0 {
		let f = ui.windows.part::<FiltersWindow>(filters);
		h.field("mp_filter_boxes", &f.checked);
		h.field("mp_filter_ping", &f.ping);
	}
}

/// The game's state hashed for the repeated-rounds check
/// (`civ3_window::Game::state_hash`), its hashed bytes counted into
/// `hashed_bytes`: the value hash's walk of the game and the interface's
/// tail, every value of the game that the hash compares.
pub fn state_hash(
	gs: &GameState,
	es: &EngineState,
	ui: &InterfaceState,
	hashed_bytes: &mut u64,
) -> u64 {
	let mut h = Hasher::new();
	walk(&mut h, gs, es);
	interface_tail(&mut h, ui);
	*hashed_bytes += h.mixed();
	h.value()
}

#[cfg(test)]
mod tests {
	use super::*;
	use civ3_base::FixedString;
	use civ3_engine::state::EngineState;

	use crate::list_box::ListBoxBase;

	/// Expected dump lines emitted by the interface value-hash tail for the
	/// test windows below.
	const EXPECTED: [&str; 35] = [
		"received_chat.sender = 6",
		"received_chat.text = \"message 11\"",
		"received_chat.sender = 6",
		"received_chat.text = \"message 1\"",
		"received_chat.sender = 13",
		"received_chat.text = \"message 2\"",
		"received_chat.sender = 20",
		"received_chat.text = \"message 3\"",
		"received_chat.sender = 27",
		"received_chat.text = \"message 4\"",
		"received_chat.sender = 6",
		"received_chat.text = \"message 6\"",
		"received_chat.sender = 13",
		"received_chat.text = \"message 7\"",
		"received_chat.sender = 20",
		"received_chat.text = \"message 8\"",
		"received_chat.sender = 27",
		"received_chat.text = \"message 9\"",
		"summary_replay_event_count = 5",
		"mp_filter_boxes[0] = 0x1",
		"mp_filter_boxes[1] = 0",
		"mp_filter_boxes[2] = 0",
		"mp_filter_boxes[3] = 0x1",
		"mp_filter_boxes[4] = 0",
		"mp_filter_boxes[5] = 0",
		"mp_filter_boxes[6] = 0x1",
		"mp_filter_boxes[7] = 0",
		"mp_filter_boxes[8] = 0",
		"mp_filter_boxes[9] = 0x1",
		"mp_filter_boxes[10] = 0",
		"mp_filter_boxes[11] = 0",
		"mp_filter_boxes[12] = 0x1",
		"mp_filter_boxes[13] = 0",
		"mp_filter_boxes[14] = 0",
		"mp_filter_ping = 2",
	];

	/// The child's environment variable, which runs the tail.
	const CHILD: &str = "CIV3R_INTERFACE_TAIL_CHILD";

	/// Checks the interface value-hash tail for the main GUI chat log
	/// (senders -1, 6, 13, 20, 27, and 34; next slot 10), an open Summary
	/// Replay with five rows, and an open lobby Filters dialog with every third
	/// box checked and ping 2. Because the chat dump checks `CIV3R_HASH_CHAT`,
	/// the test re-executes itself in a child process with that variable set.
	#[test]
	fn interface_tail_hashes_expected() {
		if std::env::var_os(CHILD).is_none() {
			let output = std::process::Command::new(std::env::current_exe().unwrap())
				.args([
					"--exact",
					"state::value_hash::tests::interface_tail_hashes_expected",
					"--nocapture",
					"--test-threads=1",
				])
				.env(CHILD, "1")
				.env("CIV3R_HASH_CHAT", "1")
				.output()
				.unwrap();
			assert!(
				output.status.success(),
				"{}",
				String::from_utf8_lossy(&output.stderr)
			);
			return;
		}
		let mut es = Box::new(EngineState::new());
		let mut ui = Box::new(InterfaceState::new(&mut es));
		let gui = ui.game_interface();
		let interface = ui.windows.part_mut::<GameInterface>(gui);
		interface.next_message = 10;
		for k in 0..12 {
			interface.message_from[k] = (k as i32 * 7) % 35 - 1;
			interface.messages[k] = FixedString::new();
			interface.messages[k].assign(format!("message {k}").as_bytes());
		}
		let replay = ui.replay_screen.id;
		ui.windows.window_mut(replay).style |= Window::OPEN_STYLE;
		let events = ui.windows.part::<ReplayScreen>(replay).events.id;
		ui.windows.part_mut::<ListBoxBase>(events).rows.list.count = 5;
		let filters = ui.filters_window.id;
		ui.windows.window_mut(filters).style |= Window::OPEN_STYLE;
		let f = ui.windows.part_mut::<FiltersWindow>(filters);
		for (k, checked) in f.checked.iter_mut().enumerate() {
			*checked = u8::from(k % 3 == 0);
		}
		f.ping = 2;
		let mut dump = Vec::new();
		let mut h = Hasher::with_dump(&mut dump);
		interface_tail(&mut h, &ui);
		drop(h);
		let text = String::from_utf8(dump).unwrap();
		assert_eq!(text.lines().collect::<Vec<_>>(), EXPECTED);
	}
}
