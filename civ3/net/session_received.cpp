// The handlers of the session's messages that the game poll acts on at once
// (civ3/net/poll.cpp, civ3/include/civ3/net/poll.h): an audience asked for and
// its reply, a pause, and a player's upgrade of all its units of a type.

#include "civ3/game/unit_state.h"
#include "civ3/net/screen_views.h"
#include "civ3/engine/native/snippets.h"
#include "civ3/engine/native/text_fields.h"
#include "civ3/net/layer_globals.h"
#include "civ3/guest/bytes.h"
#include "civ3/net/multiplayer.h"
#include "civ3/net/mp_object.h"
#include "civ3/engine/files.h"
#include "civ3/game/labels.h"
#include "civ3/guest/frame.h"
#include "civ3/net/source_literals.h"
#include "civ3/source_literals.h"
#include "civ3/guest/override.h"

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
#include "civ3/guest/hand_written.h"
#include "civ3/net/mp_screens.h"
#include "platform/timer.h"

#include <charconv>


namespace civ3::net {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
constexpr uint32_t none = 0xffffffffu;

int32_t screen_player(const rc::Cpu& c) { return civ3::the_main_screen(c).screen_player().get(); }
bool diplomacy_open(const rc::Cpu& c) { return net_globals::diplomacy_form_is_open(c) != 0; }

bool screens_free(rc::Cpu& c, uint32_t depth, MpObject self, uint32_t a, uint32_t b) {
	return direct_at<net::screens_free>(c, depth, self, a != 0, b != 0);
}

// The text's parameters of an audience's popups: the screen player's leader's
// title, and the other's civilization's formal name.
void audience_params(rc::Cpu& c, uint32_t depth, int32_t other) {
	const Player screen = player(c, u32(screen_player(c)));
	const int32_t government = screen.government();
	const int32_t gender = direct_at<players::leader_gender>(c, depth, screen);
	const gaddr<char> title = direct_at<biq::government::leader_title>(c, depth, civ3::leader_titles(c).ptr(), government, gender);
	civ3::direct_at<civ3::engine::text_param_string>(c, depth, 0, title, static_cast<int32_t>(none),
		static_cast<int32_t>(none));
	const gaddr<char> name = direct_at<players::civ_formal_name>(c, depth, player(c, u32(other)));
	civ3::direct_at<civ3::engine::text_param_string>(c, depth, 1, name, static_cast<int32_t>(none),
		static_cast<int32_t>(none));
}

// The diplomacy screen opened with `civ` for an audience.
void open_audience(rc::Cpu& c, uint32_t depth, MpObject self, int32_t civ) {
	self.in_audience() = 1;
	direct_at<ui::diplomacy_form_do_diplomacy>(c, depth, screens::diplomacy_form(c), -1, 0, civ,
	                                           uint8_t{0}, uint8_t{0}, uint8_t{0}, TripleList::none(c), TripleList::none(c));
}

// A label of the text (Text\labels.txt's, by its offset in the table).
gaddr<char> label(rc::Cpu& c, uint32_t offset) {
	return civ3::direct<civ3::engine::text_buffer_check_ptr>(c, civ3::the_text_buffer(c),
		civ3::text_labels(c)[offset / sizeof(uint32_t)].get());
}

// The pause's labels: the pause of a resynchronisation, a player's resume,
// the pauses left and a player's pause.
constexpr uint32_t label_resynch_pause = 0x60, label_resumed = 0x74, label_pauses_remain = 0x78, label_paused = 0x7c;

// The upgrade's command (unit_can_perform_command's).
constexpr uint32_t upgrade_command = 0x10000100;

} // namespace

void audience_received(rc::Cpu& c, MpObject self, AudienceMessage message) {
	// The reply sits 0x26fc below the entry esp and the popup 0x26c0 below
	// it (0x00477753's frame), the calls under both.
	constexpr uint32_t depth = 0x2714;
	if (!player(c, u32(message.asker())).id() || !player(c, u32(message.asked())).id()) return;
	const auto unavailable = [&] {
		if (diplomacy_open(c)) return AudienceAnswer::in_diplomacy;
		if (!screens_free(c, depth, self, 1, 1)) return AudienceAnswer::busy;
		return AudienceAnswer::met;
	};
	AudienceAnswer answer = unavailable();
	if (answer == AudienceAnswer::met) {
		if (self.audience_wait()[u32(message.asker())]) {
			answer = AudienceAnswer::refused;
		} else {
			civ3::storage_t<GamePopup> popup_storage{};
			const GamePopup popup = civ3::local_view<GamePopup>(popup_storage);
			ui::construct_game_popup(c, depth, popup);
			audience_params(c, depth, message.asker());
			popup.as<Popup>().set_script_text_at(c, depth, civ3::script_path(c).ptr(), ::source_literals::str_mp_diplocontact.ptr(), -1, 0, 0, 0);
			int32_t chosen = direct_at<ui::popup_show>(c, depth, popup.as<Popup>(), 0, 0);
			if (chosen < 0) {
				chosen = static_cast<int32_t>(AudienceAnswer::refused);
			} else if (chosen == static_cast<int32_t>(AudienceAnswer::twenty_turns)) {
				self.audience_wait()[u32(message.asker())] = 0x14;
			}
			ui::destroy_game_popup(c, depth, popup);
			answer = static_cast<AudienceAnswer>(chosen);
			if (answer == AudienceAnswer::met) answer = unavailable();
		}
	}
	const int32_t asker = message.asker();
	const int32_t record = mp_player::machine_of(c, asker);
	civ3::storage_t<AudienceReplyMessage> reply_storage{};
	const AudienceReplyMessage reply = civ3::local_view<AudienceReplyMessage>(reply_storage);
	direct_at<message_make>(c, depth, reply.head(), reply.kind, u32(sizeof(AudienceReplyMessage::Layout)), 0u,
	                        int32_t{to_all});
	reply.asker() = asker;
	reply.asked() = message.asked();
	reply.answer() = static_cast<int32_t>(answer);
	direct_at<civ3::net::message_send>(c, depth, static_cast<int32_t>(u32(record)), reply.as<civ3::net::MessageHead>(), static_cast<uint32_t>(guaranteed));
	if (answer != AudienceAnswer::met) return;
	const int32_t id = player(c, u32(message.asker())).id();
	if (!(the_game(c).player_bits() >> (u32(id) & 31) & 1) || !id) return;
	open_audience(c, depth, self, message.asker());
}

void audience_reply_received(rc::Cpu& c, MpObject self, AudienceReplyMessage message) {
	// The audience's end sits 0x34 below the entry esp (0x00477a30's frame).
	constexpr uint32_t depth = 0x40;
	if (!player(c, u32(message.asked())).id() || !player(c, u32(message.asker())).id()) return;
	if (message.answer() == static_cast<int32_t>(AudienceAnswer::met)) {
		if (!diplomacy_open(c) && screens_free(c, depth, self, 1, 0)) {
			open_audience(c, depth, self, message.asked());
			return;
		}
		if (!screens_free(c, depth, self, 1, 0)) self.in_audience() = 0;
		// The record whose slot is the asked player (0x00477aef), or 9 past them.
		const int32_t asked = message.asked();
		int32_t record = 1;
		for (; record <= static_cast<int32_t>(mp_player::machines); ++record)
			if (mp_player::slot_of(c, record) == asked && mp_player::id_of(c, record)) break;
		civ3::storage_t<EndAudienceMessage> end_storage{};
		const EndAudienceMessage end = civ3::local_view<EndAudienceMessage>(end_storage);
		direct_at<message_make>(c, depth, end.head(), end.kind, u32(sizeof(EndAudienceMessage::Layout)), 0u,
		                        int32_t{to_all});
		end.player() = record;
		const uint32_t slot = u32(direct_at<slot_of_player>(c, depth, self, static_cast<int32_t>(record)));
		direct_at<civ3::net::message_send>(c, depth, static_cast<int32_t>(slot), end.as<civ3::net::MessageHead>(), static_cast<uint32_t>(guaranteed));
		return;
	}
	audience_params(c, depth, message.asked());
	const Popup form = Popup(c, direct_at<ui::get_popup_form>(c, depth));
	const auto show = [&](gaddr<const char> key) {
		form.set_script_text_at(c, depth, civ3::script_path(c).ptr(), key, static_cast<int32_t>(none), 0, 0x4000, 0);
	};
	switch (static_cast<AudienceAnswer>(message.answer().get())) {
	case AudienceAnswer::refused: show(::civ3::source_literals::str_mp_diploreject.ptr()); break;
	case AudienceAnswer::twenty_turns: show(::source_literals::str_mp_diploreject_twenty_turns.ptr()); break;
	case AudienceAnswer::in_diplomacy: show(::source_literals::str_mp_diploreject_busy.ptr()); break;
	case AudienceAnswer::busy: show(::source_literals::str_mp_diplo_busy.ptr()); break;
	default: break;
	}
	direct_at<ui::popup_show>(c, depth, form, 0, 0);
	self.in_audience() = 0;
}

void pause_received(rc::Cpu& c, MpObject self, PauseMessage message) {
	if (self.clock_started()) {
		if (!the_mp_object(c).paused())
			self.clock() += static_cast<int32_t>(platform::timer::milliseconds(c) - self.clock_started());
		self.clock_started() = platform::timer::milliseconds(c);
	}
	const gaddr<char> text = civ3::temp_str(c).ptr();
	Bytes(c, text).at<uint8_t>(0) = 0;
	const bool paused = the_mp_object(c).paused() != 0;
	const auto log = [&] {
		direct<ui::message_log_add>(c, civ3::the_main_gui(c), gaddr<const char>(text), -1, -1);
		the_mp_object(c).paused() = !the_mp_object(c).paused();
	};
	if (message.player() == -1) {
		Bytes(c, text).strcat(Bytes(c, label(c, label_resynch_pause)));
		log();
		return;
	}
	Bytes(c, text).strcat(Bytes(c, direct<players::leader_name>(c, player(c, u32(message.player())))));
	Bytes(c, text).strcat(Bytes(c, ::civ3::source_literals::str_space.ptr()));
	if (paused) {
		Bytes(c, text).strcat(Bytes(c, label(c, label_resumed)));
		log();
		return;
	}
	Bytes(c, text).strcat(Bytes(c, label(c, label_paused)));
	// The players in the game whom persons play: their pauses are counted
	// only where there are two or more (0x00474f20's count too).
	const Game game = the_game(c);
	int32_t persons = 0;
	for (uint32_t p = 0; p < 32; ++p) {
		const uint32_t bit = 1u << (u32(player(c, p).id()) & 31);
		if (game.player_bits() & bit && game.human_players() & bit) ++persons;
	}
	if (persons > 1) {
		Bytes(c, text).strcat(Bytes(c, ::civ3::source_literals::str_space.ptr()));
		char digits[12];
		*std::to_chars(digits, digits + 11, message.pauses_left().get()).ptr = 0;
		Bytes(c, text).strcat(digits);
		Bytes(c, text).strcat(Bytes(c, ::civ3::source_literals::str_space.ptr()));
		Bytes(c, text).strcat(Bytes(c, label(c, label_pauses_remain)));
	}
	log();
}

void player_upgrade_all(rc::Cpu& c, Player self, int32_t type) {
	const IdList units = the_unit_list(c);
	for (int32_t i = 0; i <= units.last(); ++i) {
		const Unit u = find_unit(units, i);
		if (!u || u.owner() != self.id() || u.type() != type) continue;
		if (!direct<units::can_perform_command>(c, u, upgrade_command)) continue;
		if (u == civ3::the_main_screen(c).current_unit().get() && self.id() == screen_player(c) &&
		    !static_cast<uint8_t>(civ3::direct<civ3::net::is_multiplayer>(c))) {
			const Unit upgraded = direct<units::upgrade>(c, u, false);
			direct<ui::main_screen_select_unit>(c, the_main_screen(c), upgraded, 0u);
		} else {
			direct<units::upgrade>(c, u, false);
		}
	}
}

} // namespace civ3::net

CIV3_ADAPTER(mp_audience_received, civ3::net::audience_received);
CIV3_ADAPTER(mp_audience_reply_received, civ3::net::audience_reply_received);
CIV3_ADAPTER(mp_pause_received, civ3::net::pause_received);
CIV3_ADAPTER(player_upgrade_all, civ3::net::player_upgrade_all);
