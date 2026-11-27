// The modal loop (a window's slot 0x110, at 0x00605400): the window pushed on
// the modal windows' stack of four with its companion window, both opened,
// the input that another window held let go and the arrow cursor shown;
// then, unless it only opens (flag 2), the frames pumped while it stays
// the top and its slot 0x118 says it runs, until the poll callback, where
// there is one, ends it (1).
#include "platform/host/autotest.h"
#include "civ3/engine/native/window_modal.h"
#include "civ3/engine/native/message_pump.h"
#include "civ3/engine/window_state.h"
#include "platform/input.h"

namespace civ3::engine {

uint32_t window_run_modal(Window window, uint32_t flags, Code<uint32_t()> poll, Window other) {
	const platform::host::autotest::WaitSite wait_site(0x00605400u /* window_run_modal */);
	const WindowSystemState state = window_system();
	const int32_t count = state.modal_count();
	if (count >= 4) return 0;
	modal_windows()[count] = window;
	modal_companions()[count] = other;
	state.modal_window() = window;
	state.modal_count() = count + 1;
	state.hovered_window() = nullptr;
	state.secondary_hovered_window() = nullptr;
	if (const Window previous = *state.input_holder(); previous && previous != window) {
		previous.released();
		state.input_holder() = nullptr;
	}
	state.keyboard_focus() = nullptr;
	if (other) {
		state.modal_other() = other;
		other.open(0);
	}
	if (!(flags & 2)) window.open(0);
	game_prepare_screens();
	platform::input::set_cursor(platform::input::load_cursor(0, 0x7f00));
	if (flags & 2) return 0;
	while (*state.modal_window() == window && window.is_running_modal()) {
		if (poll && !poll()) {
			if (const Window current = *state.modal_window()) current.end_modal();
			return 1;
		}
		pump_frame();
	}
	return 0;
}

} // namespace civ3::engine

