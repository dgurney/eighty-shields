// What the game does when a player has gone (civ3/include/civ3/net/layer.h,
// mp_departures_handle): the setup's slots that the layer's handler fills
// with each departed player's name and id (mp_slot_add), matched with the
// players' records, in the setup or in a game.

#include "civ3/net/layer_globals.h"
#include "civ3/net/state.h"
#include "civ3/engine/state.h"
#include "civ3/engine/text.h"
#include "civ3/text.h"
#include "civ3/net/mp_setup.h"
#include "civ3/engine/files.h"
#include "civ3/game/labels.h"
#include "civ3/source_literals.h"
#include "civ3/game/game.h"
#include "civ3/game/player.h"
#include "civ3/net/layer.h"
#include "civ3/net/mp_object.h"
#include "civ3/net/mp_player.h"
#include "civ3/net/mp_queries.h"
#include "civ3/net/senders.h"
#include "civ3/net/mp_session.h"
#include "civ3/net/poll.h"
#include "civ3/net/session.h"
#include "civ3/ui/front_end.h"
#include "civ3/ui/main_screen.h"
#include "civ3/game/state.h"
#include "civ3/ui/state.h"

#include <cstring>

namespace civ3::net {

namespace {

constexpr uint32_t slots = 8;
// The game's records that a game's departure is looked for in: from 1, as
// many as the 0x63c-byte steps from record 1's id that stay below
// 0x0091bd88 (0x00495b93), 31.
constexpr int32_t game_records = 31;
// The label after a departed player's name in the log, "has left the
// game." [guess: its text], the labels' 0x70.
constexpr uint32_t label_left_offset = 0x70;
// The steps whose replies the network object keeps (MpObject::go_replied).
constexpr uint32_t reply_steps = 100;
constexpr uint32_t reply_players = 9;

uint32_t slot_id(uint32_t k) { return mp_setup::slot_words()[0][static_cast<int32_t>(k)]; }

// The first slot whose id is `id` emptied: its name, its id and its word
// (0x00495e9c, 0x00495ec2).
void clear_first(uint32_t id) {
	for (uint32_t k = 0; k < slots; ++k) {
		if (slot_id(k) != id) continue;
		mp_setup::slot_names()[k][0] = 0;
		mp_setup::slot_words()[0][k] = 0;
		mp_setup::slot_words()[1][k] = 0;
		return;
	}
}

// A game's departure of the player of record `r` (0x00495c49); false where
// it was this machine's player, whose game ends, its slot left as it is.
bool left_game(int32_t r) {
	mp_setup::the_mp_setup().machine_count = mp_setup::the_mp_setup().machine_count - 1;
	if (layer_is_host() && static_cast<int32_t>(mp_setup::the_mp_setup().game_type) == 1 &&
	    static_cast<int32_t>(the_mp_object().turn_player) == r)
		turn_end_received(&the_mp_players(), nullptr);
	mp_player::Record* record = mp_player::record(static_cast<uint32_t>(r));
	if (the_game().player_bits & 1u << (civ3::player(static_cast<uint32_t>(record->player))->id & 0x1f))
		send_check_elimination(&the_mp_object(), record->player);
	if (record->player == civ3::the_main_screen().screen_player) {
		quit_game() = 1;
		net_globals::back_to_menu() = 1;
		return false;
	}
	civ3::temp_str()[0] = 0;
	civ3::temp_str().append(record->name.view());
	civ3::temp_str().append(civ3::chars(::civ3::source_literals::str_space.ptr()));
	const gaddr<const char> label = civ3::text_labels()[label_left_offset / sizeof(uint32_t)];
	civ3::temp_str().append(civ3::chars(civ3::engine::text_buffer_check_ptr(&civ3::the_text_buffer(), label)));
	ui::message_log_add(&civ3::the_main_gui(), civ3::temp_str().ptr().as<const char>(), 0, 0);
	record->reset();
	// The record was just reset, so no machine has the player and its slot
	// is the one past the last (9): the last step's replies are then one past
	// each array, as the original's, the first of draw_kept, the go time
	// and the first of the draws, and its dropped flag the padding after.
	const uint32_t p = static_cast<uint32_t>(slot_of_player(&the_mp_object(), r));
	MpObject* mp = &the_mp_object();
	for (uint32_t step = 0; step < reply_steps; ++step) {
		const int32_t at = static_cast<int32_t>(step * reply_players + p);
		*(std::data(mp->go_replied) + at) = 0;
		*(std::data(mp->draws) + at) = -1;
		*(std::data(mp->go_replied_at) + at) = 0;
	}
	*(std::data(mp->dropped) + static_cast<int32_t>(p)) = 0;
	return true;
}

} // namespace

uint8_t departures_handle() {
	for (uint32_t k = 0; k < slots; ++k) {
		const uint32_t id = slot_id(k);
		if (!id) continue;
		if (!the_mp_object().running) {
			// The setup's: the record with the id, or record 1 where it has
			// none (the host's, whose machine left first).
			for (int32_t r = 1; r <= static_cast<int32_t>(mp_player::machines); ++r) {
				if (mp_player::id_of(r) != id && !(r == 1 && mp_player::id_of(1) == 0)) continue;
				session_remove_player(&the_mp_session(), r);
				clear_first(slot_id(k));
				return 1;
			}
			continue;
		}
		const char* name = mp_setup::slot_names()[k].data();
		for (int32_t r = 1; r <= game_records; ++r) {
			mp_player::Record* record = mp_player::record(static_cast<uint32_t>(r));
			if (std::strcmp(record->name.data(), name) != 0 && record->id != id) continue;
			if (left_game(r)) clear_first(slot_id(k));
			return 1;
		}
	}
	// No slot's player was found: every slot emptied.
	for (uint32_t k = 0; k < slots; ++k)
		if (const uint32_t id = slot_id(k)) clear_first(id);
	return 0;
}

} // namespace civ3::net

