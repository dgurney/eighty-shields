// The original's explicit calls through the base Popup vtable in
// mp_check_draws and the deferred United Nations prompt.
#pragma once

#include "civ3/guest/bytes.h"
#include "civ3/guest/code.h"
#include "civ3/ui/popup.h"

namespace civ3::net {

inline void set_base_script_text(rc::Cpu& c, uint32_t depth, Popup popup, gaddr<const char> key, uint32_t flags = 0) {
	using SetText = Code<int32_t(Popup, gaddr<const char>, gaddr<const char>, int32_t, uint32_t, uint32_t, uint32_t),
	                     Convention::thiscall>;
	const Bytes table(c, CIV3_VTABLE(popup_vtable).addr);
	const SetText set_text = table.at<SetText>(Popup::text_slot);
	set_text.at(c, depth, popup, script_path(c).addr, key, -1, 0, flags, 0);
}

} // namespace civ3::net
