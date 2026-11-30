// The original's explicit calls through the base Popup vtable in
// mp_check_draws and the deferred United Nations prompt.
#pragma once

#include "civ3/ui/popup.h"
#include "civ3/ui/state.h"

namespace civ3::net {

inline void set_base_script_text(Popup* popup, const char* key, uint32_t flags = 0) {
	static_cast<GamePopup*>(popup)->GamePopup::set_script_text(script_path().ptr(), key, -1, 0, flags, 0);
}

} // namespace civ3::net
