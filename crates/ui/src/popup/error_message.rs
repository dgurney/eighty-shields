//! The game's fatal error (0x005cdac0), a message in a game popup of its
//! frame, then the game shut down and the process ended; and that shutdown
//! (0x0056c540), which WinMain's end does inline.

use civ3_engine::audio::sound_shutdown;
use civ3_engine::feedback::feedback_shutdown;
use civ3_game::net::multiplayer::is_multiplayer;

use crate::engine::engine_start::engine_shutdown;
use crate::net::mp_setup;
use crate::popup::{GamePopup, Popup};
use crate::state::UiCx;

/// The label of the fatal error's last line ("^[The game will now
/// exit.]"), by its offset in the labels' table.
const label_fatal: u32 = 0xb9c;

/// The force feedback's, the sound's and the engine's shutdowns, and the
/// instance's mutex released where it is held: 1 where it was.
pub fn game_shutdown(cx: &mut UiCx<'_>) -> u32 {
	feedback_shutdown();
	sound_shutdown(cx.es);
	engine_shutdown(cx);
	if cx.es.instance_mutex != 0 {
		civ3_core::instance_lock::release();
		return 1;
	}
	0
}

/// error_message(key, code): in a network game the local player's name put
/// in the first free of the eight slots of names (with the word before its
/// record); the script's text `key` in a game popup of the frame, with the
/// fatal error's label as a line after it; the popup shown, the game shut
/// down, and the process ended with `code`.
pub fn error_message(cx: &mut UiCx<'_>, key: &[u8], code: i32) -> u32 {
	// Never destroyed: the process ends without unwinding its frame.
	let popup = cx.ui.windows.make::<GamePopup>(cx.es).id;
	GamePopup::construct(cx, popup);
	if is_multiplayer(cx.gs) {
		let slot = crate::net::layer_state::local_player_slot(cx);
		let record = &cx.ui.net.mp_player_record_base[slot as u32 as usize];
		let (word, name) = (record.id, record.name);
		let net = &mut cx.ui.net;
		for k in 0..mp_setup::slots as usize {
			if net.mp_slot_words[0][k] != 0 {
				continue;
			}
			net.mp_slot_names[k].assign(name.view());
			net.mp_slot_words[0][k] = word;
			net.mp_slot_words[1][k] = 0;
			break;
		}
	}
	let script = cx.ui.script_path.view().to_vec();
	crate::dispatch::set_script_text(cx, popup, &script, key, -1, None, 0, None);
	cx.es.temp_str.assign(b"");
	let label = civ3_game::state::labels::get(cx.gs, cx.es, label_fatal)
		.map(<[u8]>::to_vec)
		.unwrap_or_default();
	cx.es.temp_str.assign(&label);
	let text = cx.es.temp_str.view().to_vec();
	Popup::add_text(cx, popup, Some(&text), false);
	Popup::show(cx, popup, 0, None);
	game_shutdown(cx);
	civ3_base::crt::host::exit(code as u32)
}
