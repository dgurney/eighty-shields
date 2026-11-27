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

uint32_t window_run_modal(rc::Cpu& c, Window window, uint32_t flags, Code<uint32_t()> poll, Window other) {
	const platform::host::autotest::WaitSite wait_site(civ3::entries::window_run_modal);
	const WindowSystemState state = window_system(c);
	const int32_t count = state.modal_count();
	if (count >= 4) return 0;
	modal_windows(c)[count] = window;
	modal_companions(c)[count] = other;
	state.modal_window() = window;
	state.modal_count() = count + 1;
	state.hovered_window() = nullptr;
	state.secondary_hovered_window() = nullptr;
	if (const Window previous = *state.input_holder(); previous && previous != window) {
		previous.released(c);
		state.input_holder() = nullptr;
	}
	state.keyboard_focus() = nullptr;
	if (other) {
		state.modal_other() = other;
		other.open(c, 0);
	}
	if (!(flags & 2)) window.open(c, 0);
	direct<game_prepare_screens>(c);
	platform::input::set_cursor(c, platform::input::load_cursor(c, 0, 0x7f00));
	if (flags & 2) return 0;
	while (*state.modal_window() == window && window.is_running_modal(c)) {
		if (poll && !poll(c)) {
			if (const Window current = *state.modal_window()) current.end_modal(c);
			return 1;
		}
		direct<pump_frame>(c);
	}
	return 0;
}

} // namespace civ3::engine

CIV3_ADAPTER(window_run_modal, civ3::engine::window_run_modal);
