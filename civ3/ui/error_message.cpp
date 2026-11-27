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
uint32_t civ3::ui::game_shutdown() {
	civ3::engine::feedback_shutdown();
	civ3::engine::sound_shutdown();
	civ3::engine::engine_shutdown();
	if (const uint32_t held = instance_mutex().get())
		return platform::process::unlock_instance(held);
	return 0;
}
// error_message(key, code): in a network game the local player's name put
// in the first free of the eight slots of names (with the word before its
// record); the script's text `key` in a game popup of the frame, with the
// fatal error's label as a line after it; the popup shown, the game shut
// down, and the process ended with `code`.
uint32_t civ3::ui::error_message(gaddr<const char> key, int32_t code) {
	civ3::storage_t<civ3::GamePopup> popup_storage{};
	const civ3::GamePopup popup = civ3::local_view<civ3::GamePopup>(popup_storage);
	civ3::ui::construct_game_popup(popup);
	if (civ3::net::is_multiplayer()) {
		const int32_t word_slot = net::local_player_slot();
		const uint32_t word = mp_player::player_records()[word_slot].id();
		const int32_t name_slot = net::local_player_slot();
		const auto name = mp_player::player_records()[name_slot].name();
		for (uint32_t k = 0; k < mp_setup::slots; ++k) {
			if (mp_setup::slot_words()[0][k]) continue;
			civ3::bytes_of(mp_setup::slot_names()[k]).strcpy(civ3::bytes_of(name));
			mp_setup::slot_words()[0][k] = word;
			mp_setup::slot_words()[1][k] = 0;
			break;
		}
	}
	popup.popup().set_script_text(script_path().ptr(), key, -1, 0, 0u, 0u);
	civ3::temp_str().bytes()[0] = 0;
	const gaddr<const char> label = civ3::text_labels()[label_fatal / ::civ3::labels::original_pointer_size].get();
	const gaddr<char> text = civ3::engine::text_buffer_check_ptr(civ3::the_text_buffer(), label);
	civ3::bytes_of(civ3::temp_str()).strcpy(Bytes(text));
	civ3::ui::popup_add_text(popup.as<civ3::Popup>(), civ3::temp_str().ptr(), false);
	civ3::ui::popup_show(popup.as<civ3::Popup>(), 0, 0);
	civ3::ui::game_shutdown();
	civ3::crt::exit(static_cast<uint32_t>(code));
	return 0;
}
