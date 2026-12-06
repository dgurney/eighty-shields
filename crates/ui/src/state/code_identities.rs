//! The original entry addresses of the functions that callback fields hold,
//! for the value hash. Every callback a field holds is an enum of its
//! original functions, whose `address()` gives the identity from
//! `civ3_base::symbols::functions`, so the table is those enums' (each in
//! the crate that holds its slot). This module checks the interface's
//! against the table.

#[cfg(test)]
mod tests {
	use civ3_base::symbols::functions;

	use crate::engine::form::{BackgroundHook, ModalPoll};

	#[test]
	fn the_interface_callbacks_have_their_addresses() {
		assert_eq!(BackgroundHook::game_popup_draw_title.address(), 0x0049f360);
		assert_eq!(BackgroundHook::popup_paint_background.address(), 0x0054b090);
		assert_eq!(ModalPoll::diplomacy_form_idle.address(), 0x0051b4e0);
		assert_eq!(ModalPoll::player_setup_animate.address(), 0x00585280);
		assert_eq!(functions::popup_answer_running, 0x006138a0);
	}
}
