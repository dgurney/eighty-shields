// The game's fatal error (0x005cdac0): a message in a game popup of its
// frame, then the game shut down and the process ended; and that shutdown
// (0x0056c540), which win_main's end does inline.

#include "civ3/engine/files.h"
#include "civ3/net/multiplayer.h"
#include "civ3/game/labels.h"
#include "civ3/guest/frame.h"
#include "civ3/ui/native/error_message.h"
#include "platform/process.h"
#include "civ3/net/layer.h"
#include "civ3/guest/override.h"
#include "civ3/ui/game_popup.h"
#include "civ3/ui/popup.h"

CIV3_HAND_WRITTEN(text_buffer_check_ptr);
CIV3_HAND_WRITTEN(feedback_shutdown);
CIV3_HAND_WRITTEN(sound_shutdown);
CIV3_HAND_WRITTEN(engine_shutdown);
CIV3_HAND_WRITTEN(exit);

namespace {

namespace globals = civ3::globals;

// The label of the fatal error's last line ("^[The game will now exit.]"),
// by its offset in the labels' table, and the network game's slots of the
// players' names.
constexpr uint32_t label_fatal = 0xb9c;
constexpr uint32_t record_size = 0x63c, slot_count = 8, slot_name_size = 0x104;

} // namespace

// The force feedback's, the sound's and the engine's shutdowns, and the
// instance's mutex released where it is held.
uint32_t civ3::ui::game_shutdown(rc::Cpu& c) {
	civ3::call(c, civ3_feedback_shutdown);
	civ3::call(c, civ3_sound_shutdown);
	civ3::call(c, civ3_engine_shutdown);
	if (const uint32_t held = rc::rd32(c.mem, globals::instance_mutex))
		return platform::process::unlock_instance(c, held);
	return 0;
}
CIV3_ADAPTER(game_shutdown, civ3::ui::game_shutdown);

// error_message(key, code): in a network game the local player's name put
// in the first free of the eight slots of names (with the word before its
// record); the script's text `key` in a game popup of the frame, with the
// fatal error's label as a line after it; the popup shown, the game shut
// down, and the process ended with `code`.
uint32_t civ3::ui::error_message(rc::Cpu& c, gaddr<const char> key, int32_t code) {
	constexpr uint32_t depth = 0x26cc;
	const civ3::GamePopup popup = civ3::Frame(c).local<civ3::GamePopup>(0x26c0);
	civ3::ui::construct_game_popup(c, depth, popup);
	if (civ3::direct_at<civ3::net::is_multiplayer>(c, depth)) {
		const uint32_t word = rc::rd32(c.mem, globals::mp_player_records - 4 +
		                                          civ3::direct_at<civ3::net::local_player_slot>(c, depth) * record_size);
		const uint32_t name = globals::mp_player_records + civ3::direct_at<civ3::net::local_player_slot>(c, depth) * record_size;
		for (uint32_t k = 0; k < slot_count; ++k) {
			if (rc::rd32(c.mem, globals::mp_slot_words + 4 * k)) continue;
			civ3::copy_str(c, globals::mp_slot_names + k * slot_name_size, name);
			rc::wr32(c.mem, globals::mp_slot_words + 4 * k, word);
			rc::wr32(c.mem, globals::mp_slot_words + 0x20 + 4 * k, 0);
			break;
		}
	}
	civ3::virtual_at(c, depth, popup.addr, civ3::Popup::text_slot, {civ3::script_path(c).addr, key.addr, 0xffffffff, 0, 0, 0});
	civ3::temp_str(c).bytes()[0] = 0;
	const uint32_t label = rc::rd32(c.mem, civ3::text_labels(c).get() + label_fatal);
	const uint32_t text = civ3::method_at(c, depth, civ3_text_buffer_check_ptr, civ3::the_text_buffer(c).addr, {label});
	civ3::copy_str(c, civ3::temp_str(c).addr, text);
	civ3::direct_at<civ3::ui::popup_add_text>(c, depth, civ3::Popup(c, popup.addr), civ3::temp_str(c).addr, false);
	civ3::direct_at<civ3::ui::popup_show>(c, depth, civ3::Popup(c, popup.addr), 0, 0);
	civ3::direct_at<civ3::ui::game_shutdown>(c, depth);
	return civ3::call_at(c, depth, civ3_exit, {static_cast<uint32_t>(code)});
}
CIV3_ADAPTER(error_message, civ3::ui::error_message);
