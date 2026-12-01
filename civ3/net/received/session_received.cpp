// The handlers of the session's messages that the game poll acts on at once
// (civ3/net/poll.cpp, civ3/include/civ3/net/poll.h): an audience asked for and
// its reply, a pause, and a player's upgrade of all its units of a type.

#include "civ3/game/unit_state.h"
#include "civ3/net/state.h"
#include "civ3/engine/state.h"
#include "civ3/net/screens.h"
#include "civ3/engine/snippets.h"
#include "civ3/engine/text.h"
#include "civ3/net/layer_globals.h"
#include "civ3/text.h"
#include "civ3/net/multiplayer.h"
#include "civ3/net/mp_object.h"
#include "civ3/engine/files.h"
#include "civ3/game/labels.h"
#include "civ3/globals.h"
#include "civ3/net/source_literals.h"
#include "civ3/source_literals.h"
#include "civ3/exe_names.h"

namespace {
namespace source_literals {

CIV3_STRING(str_mp_diplo_busy, "MP_DIPLO_BUSY");
CIV3_STRING(str_mp_diplocontact, "MP_DIPLOCONTACT");
CIV3_STRING(str_mp_diploreject_busy, "MP_DIPLOREJECT_BUSY");
CIV3_STRING(str_mp_diploreject_twenty_turns, "MP_DIPLOREJECT_TWENTY_TURNS");

} // namespace source_literals
} // namespace

#include "civ3/net/poll.h"
#include "civ3/net/layer.h"

#include "civ3/game/biq/government.h"
#include "civ3/game/game.h"
#include "civ3/game/id_list.h"
#include "civ3/game/player.h"
#include "civ3/game/unit.h"
#include "civ3/net/mp_player.h"
#include "civ3/net/mp_queries.h"
#include "civ3/net/session_messages.h"
#include "civ3/ui/diplomacy_form.h"
#include "civ3/ui/game_popup.h"
#include "civ3/ui/main_screen.h"
#include "civ3/ui/popup.h"
#include "civ3/x86.h"
#include "civ3/net/mp_screens.h"
#include "platform/timer.h"
#include "civ3/game/state.h"
#include "civ3/ui/state.h"

#include <charconv>

namespace civ3::net {

namespace {

constexpr uint32_t none = 0xffffffffu;

bool diplomacy_open() { return diplomacy_form_is_open() != 0; }

// The text's parameters of an audience's popups: the screen player's leader's
// title, and the other's civilization's formal name.
void audience_params(int32_t other) {
	Player* screen = player(civ3::game_state, civ3::screen_player());
	const int32_t government = screen->government;
	const int32_t gender = screen->leader_gender(civ3::game_state);
	char* const title = biq::government::leader_title(civ3::game_state, &civ3::leader_titles(), government, gender);
	civ3::engine::text_param_string(0, title, static_cast<int32_t>(none), static_cast<int32_t>(none));
	char* const name = player(civ3::game_state, other)->civ_formal_name(civ3::game_state);
	civ3::engine::text_param_string(1, name, static_cast<int32_t>(none), static_cast<int32_t>(none));
}

// The diplomacy screen opened with `civ` for an audience.
void open_audience(MpObject* self, int32_t civ) {
	self->in_audience = 1;
	the_diplomacy_form().do_diplomacy(-1, 0, civ, uint8_t{0}, uint8_t{0}, uint8_t{0}, nullptr, nullptr);
}

// A label of the text (Text\labels.txt's, by its offset in the table).

// The pause's labels: the pause of a resynchronisation, a player's resume,
// the pauses left and a player's pause.
constexpr uint32_t label_resynch_pause = 0x60, label_resumed = 0x74, label_pauses_remain = 0x78, label_paused = 0x7c;

// The upgrade's command (unit_can_perform_command's).
constexpr uint32_t upgrade_command = 0x10000100;

} // namespace

} // namespace civ3::net

void civ3::MpObject::audience_received(net::AudienceMessage* message) {
	MpObject* self = this;
	// The reply sits 0x26fc below the entry esp and the popup 0x26c0 below
	// it (0x00477753's frame), the calls under both.
	if (!player(civ3::game_state, message->asker)->id || !player(civ3::game_state, message->asked)->id) return;
	const auto unavailable = [&] {
		if (net::diplomacy_open()) return net::AudienceAnswer::in_diplomacy;
		if (!self->MpObject::screens_free(1, 1)) return net::AudienceAnswer::busy;
		return net::AudienceAnswer::met;
	};
	net::AudienceAnswer answer = unavailable();
	if (answer == net::AudienceAnswer::met) {
		if (self->audience_wait[message->asker]) {
			answer = net::AudienceAnswer::refused;
		} else {
			// The question's popup, made in the frame, ends before the answer
			// is checked again.
			const auto ask = [&] {
				ZeroFilled<GamePopup> popup_storage;
				GamePopup* popup = popup_storage.get();
				net::audience_params(message->asker);
				static_cast<Popup*>(popup)->set_script_text(civ3::script_path().ptr(), ::source_literals::str_mp_diplocontact.ptr(), -1, 0, 0, 0);
				int32_t chosen = static_cast<Popup*>(popup)->show(0, 0);
				if (chosen < 0) {
					chosen = static_cast<int32_t>(net::AudienceAnswer::refused);
				} else if (chosen == static_cast<int32_t>(net::AudienceAnswer::twenty_turns)) {
					self->audience_wait[message->asker] = 0x14;
				}
				return chosen;
			};
			answer = static_cast<net::AudienceAnswer>(ask());
			if (answer == net::AudienceAnswer::met) answer = unavailable();
		}
	}
	const int32_t asker = message->asker;
	const int32_t record = mp_player::machine_of(asker);
	net::AudienceReplyMessage reply_storage{};
	net::AudienceReplyMessage* reply = &reply_storage;
	reply->head.MessageHead::make(reply->kind, static_cast<uint32_t>(sizeof(net::AudienceReplyMessage)), 0u, int32_t{net::to_all});
	reply->asker = asker;
	reply->asked = message->asked;
	reply->answer = static_cast<int32_t>(answer);
	civ3::net::message_send(static_cast<int32_t>(static_cast<uint32_t>(record)), reinterpret_cast<civ3::net::MessageHead*>(reply), static_cast<uint32_t>(net::guaranteed));
	if (answer != net::AudienceAnswer::met) return;
	const int32_t id = player(civ3::game_state, message->asker)->id;
	if (!(the_game().player_bits >> (static_cast<uint32_t>(id) & 31) & 1) || !id) return;
	net::open_audience(self, message->asker);
}

void civ3::MpObject::audience_reply_received(net::AudienceReplyMessage* message) {
	MpObject* self = this;
	// The audience's end sits 0x34 below the entry esp (0x00477a30's frame).
	if (!player(civ3::game_state, message->asked)->id || !player(civ3::game_state, message->asker)->id) return;
	if (message->answer == static_cast<int32_t>(net::AudienceAnswer::met)) {
		if (!net::diplomacy_open() && self->MpObject::screens_free(1, 0)) {
			net::open_audience(self, message->asked);
			return;
		}
		if (!self->MpObject::screens_free(1, 0)) self->in_audience = 0;
		// The record whose slot is the asked player (0x00477aef), or 9 past them.
		const int32_t asked = message->asked;
		int32_t record = 1;
		for (; record <= static_cast<int32_t>(mp_player::machines); ++record)
			if (mp_player::slot_of(record) == asked && mp_player::id_of(record)) break;
		net::EndAudienceMessage end_storage{};
		net::EndAudienceMessage* end = &end_storage;
		end->head.MessageHead::make(end->kind, static_cast<uint32_t>(sizeof(net::EndAudienceMessage)), 0u, int32_t{net::to_all});
		end->player = record;
		const uint32_t slot = static_cast<uint32_t>(self->MpObject::slot_of_player(static_cast<int32_t>(record)));
		civ3::net::message_send(static_cast<int32_t>(slot), reinterpret_cast<civ3::net::MessageHead*>(end), static_cast<uint32_t>(net::guaranteed));
		return;
	}
	net::audience_params(message->asked);
	Popup* form = static_cast<Popup*>(ui::get_popup_form());
	const auto show = [&](const char* key) {
		form->set_script_text(civ3::script_path().ptr(), key, static_cast<int32_t>(net::none), 0, 0x4000, 0);
	};
	switch (static_cast<net::AudienceAnswer>(message->answer)) {
	case net::AudienceAnswer::refused: show(::civ3::source_literals::str_mp_diploreject.ptr()); break;
	case net::AudienceAnswer::twenty_turns: show(::source_literals::str_mp_diploreject_twenty_turns.ptr()); break;
	case net::AudienceAnswer::in_diplomacy: show(::source_literals::str_mp_diploreject_busy.ptr()); break;
	case net::AudienceAnswer::busy: show(::source_literals::str_mp_diplo_busy.ptr()); break;
	default: break;
	}
	form->show(0, 0);
	self->in_audience = 0;
}

void civ3::MpObject::pause_received(net::PauseMessage* message) {
	MpObject* self = this;
	if (self->clock_started) {
		if (!the_mp_object().paused)
			self->clock += static_cast<int32_t>(platform::timer::milliseconds() - self->clock_started);
		self->clock_started = platform::timer::milliseconds();
	}
	civ3::FixedString<0x1000>& text = civ3::temp_str();
	text[0] = 0;
	const bool paused = the_mp_object().paused != 0;
	const auto log = [&] {
		civ3::the_main_gui().log_add(static_cast<const char*>(text.ptr()), -1, -1);
		the_mp_object().paused = !the_mp_object().paused;
	};
	if (message->player == -1) {
		text.append((civ3::labels::get(civ3::game_state, net::label_resynch_pause)));
		log();
		return;
	}
	text.append((player(civ3::game_state, message->player)->leader_name(civ3::game_state)));
	text.append((::civ3::source_literals::str_space.ptr()));
	if (paused) {
		text.append((civ3::labels::get(civ3::game_state, net::label_resumed)));
		log();
		return;
	}
	text.append((civ3::labels::get(civ3::game_state, net::label_paused)));
	// The players in the game whom persons play: their pauses are counted
	// only where there are two or more (0x00474f20's count too).
	Game* game = &the_game();
	int32_t persons = 0;
	for (uint32_t p = 0; p < 32; ++p) {
		const uint32_t bit = 1u << (static_cast<uint32_t>(player(civ3::game_state, p)->id) & 31);
		if (game->player_bits & bit && game->human_players & bit) ++persons;
	}
	if (persons > 1) {
		text.append((::civ3::source_literals::str_space.ptr()));
		char digits[12];
		*std::to_chars(digits, digits + 11, message->pauses_left).ptr = 0;
		text.append(digits);
		text.append((::civ3::source_literals::str_space.ptr()));
		text.append((civ3::labels::get(civ3::game_state, net::label_pauses_remain)));
	}
	log();
}

namespace civ3::net {

void player_upgrade_all(Player* self, int32_t type) {
	IdList* units = &the_unit_list();
	for (int32_t i = 0; i <= units->last; ++i) {
		Unit* u = find_unit(units, i);
		if (!u || u->owner != self->id || u->type != type) continue;
		if (!u->can_perform_command(civ3::game_state, upgrade_command)) continue;
		if (u == civ3::the_main_screen().current_unit_holder.current_unit && self->id == civ3::screen_player() &&
		    !static_cast<uint8_t>(civ3::net::is_multiplayer())) {
			Unit* upgraded = u->upgrade(civ3::game_state, false);
			the_main_screen().select_unit(upgraded, 0u);
		} else {
			u->upgrade(civ3::game_state, false);
		}
	}
}

} // namespace civ3::net

