// The original's explicit calls through the base Popup vtable in
// mp_check_draws and the deferred United Nations prompt.
#pragma once

#include "civ3/guest/bytes.h"
#include "civ3/guest/code.h"
#include "civ3/ui/popup.h"
#include "civ3/ui/state.h"

namespace civ3::net {

inline void set_base_script_text(Popup popup, gaddr<const char> key, uint32_t flags = 0) {
	using SetText = int32_t(Popup, gaddr<const char>, gaddr<const char>, int32_t, Word, uint32_t, uint32_t);
	const auto set_text = class_method<SetText>(CIV3_VTABLE(popup_vtable), Popup::text_slot);
	set_text(popup, script_path().ptr(), key, -1, 0, flags, 0);
}

} // namespace civ3::net
