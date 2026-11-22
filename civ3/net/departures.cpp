// What the game does when a player has gone (civ3/include/civ3/net/layer.h,
// mp_departures_handle): the setup's slots that the layer's handler fills
// with each departed player's name and id (mp_slot_add), matched with the
// players' records, in the setup or in a game.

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
#include "civ3/ui/main_screen.h"

#include <cstring>

CIV3_HAND_WRITTEN(text_buffer_check_ptr);

namespace civ3::net {

namespace {

constexpr uint32_t slots = 8;
constexpr uint32_t slot_name_size = 0x104;
constexpr uint32_t slot_second_words = 4 * slots;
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

uint32_t slot_id(const rc::Cpu& c, uint32_t k) { return rc::rd32(c.mem, globals::mp_slot_words + 4 * k); }

// The first slot whose id is `id` emptied: its name, its id and its word
// (0x00495e9c, 0x00495ec2).
void clear_first(rc::Cpu& c, uint32_t id) {
	for (uint32_t k = 0; k < slots; ++k) {
		if (slot_id(c, k) != id) continue;
		rc::wr8(c.mem, globals::mp_slot_names + slot_name_size * k, 0);
		rc::wr32(c.mem, globals::mp_slot_words + 4 * k, 0);
		rc::wr32(c.mem, globals::mp_slot_words + slot_second_words + 4 * k, 0);
		return;
	}
}

// A game's departure of the player of record `r` (0x00495c49); false where
// it was this machine's player, whose game ends, its slot left as it is.
bool left_game(rc::Cpu& c, int32_t r) {
	rc::wr32(c.mem, globals::mp_machine_count, rc::rd32(c.mem, globals::mp_machine_count) - 1);
	if (direct<layer_is_host>(c) && static_cast<int32_t>(rc::rd32(c.mem, globals::mp_game_type)) == 1 &&
	    static_cast<int32_t>(rc::rd32(c.mem, globals::mp_turn_player)) == r)
		direct<turn_end_received>(c, MpPlayers(c.mem, globals::mp_players_state), MessageHead(c.mem, 0));
	const mp_player::Record record = mp_player::record(c, static_cast<uint32_t>(r));
	if (the_game(c).player_bits() & 1u << (civ3::player(c, static_cast<uint32_t>(record.player().get())).id() & 0x1f))
		direct<send_check_elimination>(c, the_mp_object(c), record.player().get());
	if (record.player() == static_cast<int32_t>(rc::rd32(c.mem, globals::screen_player))) {
		rc::wr32(c.mem, globals::quit_game, 1);
		rc::wr8(c.mem, globals::back_to_menu, 1);
		return false;
	}
	rc::wr8(c.mem, globals::temp_str, 0);
	guest_strcat(c, globals::temp_str, record.name().addr);
	guest_strcat(c, globals::temp_str, globals::str_space);
	const uint32_t label = rc::rd32(c.mem, rc::rd32(c.mem, globals::text_labels) + label_left_offset);
	guest_strcat(c, globals::temp_str, call_method(c, civ3_text_buffer_check_ptr, globals::text_buffer, {label}));
	direct<ui::message_log_add>(c, MainGui(c.mem, globals::main_gui), gaddr<const char>(globals::temp_str), 0, 0);
	record.reset();
	const uint32_t p = static_cast<uint32_t>(direct<slot_of_player>(c, the_mp_object(c), r));
	const MpObject mp = the_mp_object(c);
	for (uint32_t step = 0; step < reply_steps; ++step) {
		mp.go_replied()[step * reply_players + p] = 0;
		mp.draws()[step * reply_players + p] = -1;
		mp.go_replied_at()[step * reply_players + p] = 0;
	}
	mp.dropped()[p] = 0;
	return true;
}

} // namespace

uint8_t departures_handle(rc::Cpu& c) {
	for (uint32_t k = 0; k < slots; ++k) {
		const uint32_t id = slot_id(c, k);
		if (!id) continue;
		if (!the_mp_object(c).running()) {
			// The setup's: the record with the id, or record 1 where it has
			// none (the host's, whose machine left first).
			for (int32_t r = 1; r <= static_cast<int32_t>(mp_player::machines); ++r) {
				if (mp_player::id_of(c, r) != id && !(r == 1 && mp_player::id_of(c, 1) == 0)) continue;
				direct<session_remove_player>(c, MpSession(c.mem, globals::mp_session), r);
				clear_first(c, slot_id(c, k));
				return 1;
			}
			continue;
		}
		const char* name = ptr(c, globals::mp_slot_names + slot_name_size * k);
		for (int32_t r = 1; r <= game_records; ++r) {
			const mp_player::Record record = mp_player::record(c, static_cast<uint32_t>(r));
			if (std::strcmp(ptr(c, record.name().addr), name) != 0 && record.id() != id) continue;
			if (left_game(c, r)) clear_first(c, slot_id(c, k));
			return 1;
		}
	}
	// No slot's player was found: every slot emptied.
	for (uint32_t k = 0; k < slots; ++k)
		if (const uint32_t id = slot_id(c, k)) clear_first(c, id);
	return 0;
}

} // namespace civ3::net

CIV3_ADAPTER(mp_departures_handle, civ3::net::departures_handle);
