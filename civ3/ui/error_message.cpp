#include "civ3/net/mp_player.h"
#include "civ3/net/mp_setup.h"
#include "civ3/engine/native/feedback.h"
#include "civ3/guest/code.h"
#include "civ3/guest/bytes.h"
// The game's fatal error (0x005cdac0): a message in a game popup of its
// frame, then the game shut down and the process ended; and that shutdown
// (0x0056c540), which win_main's end does inline.

#include "civ3/engine/files.h"
#include "civ3/crt/host.h"
#include "civ3/engine/native/audio.h"
#include "civ3/engine/native/engine_start.h"
#include "civ3/engine/native/text_fields.h"
#include "civ3/net/multiplayer.h"
#include "civ3/game/labels.h"
#include "civ3/guest/frame.h"
#include "civ3/ui/native/error_message.h"
#include "platform/process.h"
#include "civ3/net/layer.h"
#include "civ3/guest/override.h"
#include "civ3/ui/game_popup.h"
#include "civ3/ui/popup.h"


namespace {
CIV3_GLOBAL(instance_mutex, instance_mutex, uint32_t);


// The label of the fatal error's last line ("^[The game will now exit.]"),
// by its offset in the labels' table, and the network game's slots of the
// players' names.
constexpr uint32_t label_fatal = 0xb9c;

} // namespace

// The force feedback's, the sound's and the engine's shutdowns, and the
// instance's mutex released where it is held.
uint32_t civ3::ui::game_shutdown(rc::Cpu& c) {
	civ3::direct<civ3::engine::feedback_shutdown>(c);
	civ3::direct<civ3::engine::sound_shutdown>(c);
	civ3::direct<civ3::engine::engine_shutdown>(c);
	if (const uint32_t held = instance_mutex(c).get())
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
	civ3::storage_t<civ3::GamePopup> popup_storage{};
	const civ3::GamePopup popup = civ3::local_view<civ3::GamePopup>(popup_storage);
	civ3::ui::construct_game_popup(c, depth, popup);
	if (civ3::direct_at<civ3::net::is_multiplayer>(c, depth)) {
		const int32_t word_slot = direct_at<net::local_player_slot>(c, depth);
		const uint32_t word = mp_player::player_records(c)[word_slot].id();
		const int32_t name_slot = direct_at<net::local_player_slot>(c, depth);
		const auto name = mp_player::player_records(c)[name_slot].name();
		for (uint32_t k = 0; k < mp_setup::slots; ++k) {
			if (mp_setup::slot_words(c)[0][k]) continue;
			civ3::bytes_of(mp_setup::slot_names(c)[k]).strcpy(civ3::bytes_of(name));
			mp_setup::slot_words(c)[0][k] = word;
			mp_setup::slot_words(c)[1][k] = 0;
			break;
		}
	}
	popup.popup().set_script_text_at(c, depth, script_path(c).ptr(), key, -1, 0, 0u, 0u);
	civ3::temp_str(c).bytes()[0] = 0;
	const gaddr<const char> label = civ3::text_labels(c)[label_fatal / ::civ3::labels::original_pointer_size].get();
	const gaddr<char> text = civ3::direct_at<civ3::engine::text_buffer_check_ptr>(c, depth,
		civ3::the_text_buffer(c), label);
	civ3::bytes_of(civ3::temp_str(c)).strcpy(Bytes(c, text));
	civ3::direct_at<civ3::ui::popup_add_text>(c, depth, popup.as<civ3::Popup>(), civ3::temp_str(c).ptr(), false);
	civ3::direct_at<civ3::ui::popup_show>(c, depth, popup.as<civ3::Popup>(), 0, 0);
	civ3::direct_at<civ3::ui::game_shutdown>(c, depth);
	civ3::direct_at<civ3::crt::exit>(c, depth, static_cast<uint32_t>(code));
	return 0;
}
CIV3_ADAPTER(error_message, civ3::ui::error_message);
