// The handlers of the network game's election of the United Nations
// (civ3/include/civ3/net/received.h): the ballot and the votes.

#include "civ3/game/native/count_bits.h"
#include "civ3/net/layer_globals.h"
#include "civ3/engine/native/text_fields.h"
#include "civ3/guest/bytes.h"
#include "civ3/net/multiplayer.h"
#include "civ3/engine/files.h"
#include "civ3/ui/main_screen.h"
#include "civ3/guest/frame.h"
#include "civ3/source_literals.h"
#include "civ3/net/received.h"

#include "civ3/game/game.h"
#include "civ3/game/labels.h"
#include "civ3/game/player.h"
#include "civ3/game/victory.h"
#include "civ3/ui/game_popup.h"
#include "civ3/ui/popup.h"


namespace civ3::net {

namespace {

using ui::Inline;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

constexpr uint32_t none = 0xffffffffu;
// The players of the election: all but the barbarians.
constexpr uint32_t first_player = 1, players = 32;

bool in_game(const rc::Cpu& c, const Player& p) { return (the_game(c).player_bits() >> (u32(p.id()) & 31) & 1) != 0; }
bool human(const rc::Cpu& c, const Player& p) { return (the_game(c).human_players() >> (u32(p.id()) & 31) & 1) != 0; }

gaddr<char> label(rc::Cpu& c, uint32_t depth, uint32_t offset) {
	return civ3::direct_at<civ3::engine::text_buffer_check_ptr>(c, depth,
		civ3::the_text_buffer(c),
		civ3::text_labels(c)[offset / sizeof(uint32_t)].get());
}
gaddr<char> leader_name(rc::Cpu& c, uint32_t depth, const Player& p) { return civ3::direct_at<civ3::players::leader_name>(c,
	depth, p); }
void append(rc::Cpu& c, gaddr<const char> text) { civ3::bytes_of(civ3::temp_str(c)).strcat(Bytes(c, text)); }

// The popup's text (its slot 0x170): the script's section `key`.
void set_text(rc::Cpu& c, uint32_t depth, Popup popup, gaddr<const char> key, uint32_t flags = 0) {
	popup.set_script_text_at(c, depth, civ3::script_path(c).ptr(), key, static_cast<int32_t>(none), 0, flags, 0);
}
int32_t show(rc::Cpu& c, uint32_t depth, Popup popup) {
	return civ3::direct_at<civ3::ui::popup_show>(c, depth, popup, 0, 0);
}

// The popups' destructors, as these handlers inline them: the choices' list,
// the lists' arena parts and the buttons a level each.
constexpr ui::GamePopupInlines inlines{Inline::once, Inline::once, Inline::once, Inline::once, Inline::once};
void destroy(rc::Cpu& c, uint32_t depth, GamePopup popup) {
	ui::destruct_game_popup<inlines>(c, depth, popup);
}

// The election handler's frame: the vote's message 0x26f8 and the ballot's
// popup 0x26c0 below the entry esp (its _chkstk of 0x26f0, its exception
// frame and four pushes).
constexpr uint32_t election_depth = 0x26fc;
// The vote handler's: the results' popup 0x4d74 and the end's 0x26c0 below.
constexpr uint32_t vote_depth = 0x4d7c;

} // namespace

void receive_un_election(rc::Cpu& c, MpObject self, UnElectionMessage message) {
	const uint32_t d = election_depth;
	civ3::storage_t<GamePopup> popup_storage{};
	const GamePopup popup = civ3::local_view<GamePopup>(popup_storage);
	ui::construct_game_popup(c, d, popup);
	// The ballot, which the original's text sets through the popup class's
	// vtable (0x00479062) rather than the popup's, which holds it.
	set_text(c, d, popup.as<Popup>(), ::civ3::source_literals::str_diplo_victory_vote.ptr());
	const gaddr<void> choices = popup.as<Popup>().choices();
	civ3::direct_at<civ3::ui::popup_add_choice>(c, d, choices, label(c, d, labels::abstain), 0);
	self.un_candidates()[0] = 0;
	for (uint32_t p = first_player; p < players; ++p) {
		const uint8_t candidate = message.candidates()[p];
		self.un_candidates()[p] = candidate;
		const Player pl = player(c, p);
		if (in_game(c, pl) && message.candidates()[p])
			civ3::direct_at<civ3::ui::popup_add_choice>(c, d, choices, leader_name(c, d, pl),
				static_cast<int32_t>(p));
	}
	const int32_t choice = show(c, d, popup.as<Popup>());
	const int32_t voter = civ3::the_main_screen(c).screen_player();
	civ3::storage_t<UnVoteMessage> vote_storage{};
	const UnVoteMessage vote = civ3::local_view<UnVoteMessage>(vote_storage);
	direct_at<message_make>(c, d, vote.head(), MessageKind::un_vote, uint32_t{sizeof(UnVoteMessageLayout)}, 0u, 0);
	vote.voter() = voter;
	vote.choice() = choice;
	if (self.started() || sent_before_start(vote.head().kind()))
		direct_at<message_send>(c, d, int32_t{to_all}, vote.head(), static_cast<uint32_t>(guaranteed));
	destroy(c, d, popup);
}

void receive_un_vote(rc::Cpu& c, MpObject self, UnVoteMessage message) {
	const uint32_t d = vote_depth;
	civ3::storage_t<GamePopup> popup_storage{};
	const GamePopup popup = civ3::local_view<GamePopup>(popup_storage);
	ui::construct_game_popup(c, d, popup);
	self.un_votes()[u32(message.voter())] = message.choice().get();
	self.un_voted()[u32(message.voter())] = 1;
	int32_t voted = 0, people = 0;
	for (uint32_t p = 0; p < players; ++p)
		if (self.un_voted()[p]) ++voted;
	for (uint32_t p = first_player; p < players; ++p)
		if (in_game(c, player(c, p)) && human(c, player(c, p))) ++people;
	if (voted >= people) {
		const gaddr<uint8_t> candidates(self.un_candidates().ptr());
		const gaddr<int32_t> votes(self.un_votes().ptr());
		for (uint32_t p = first_player; p < players; ++p) {
			const Player pl = player(c, p);
			if (in_game(c, pl) && !human(c, pl)) direct_at<victory::vote>(c, d, pl, candidates, votes);
		}
		set_text(c, d, popup.as<Popup>(), ::civ3::source_literals::str_diplo_victory_vote_results.ptr());
		for (uint32_t p = first_player; p < players; ++p) {
			const Player pl = player(c, p);
			if (!in_game(c, pl)) continue;
			civ3::temp_str(c).bytes()[0] = 0;
			append(c, ::civ3::source_literals::str_caret.ptr());
			append(c, leader_name(c, d, pl));
			append(c, ::civ3::source_literals::str_space.ptr());
			if (self.un_votes()[p] > 0) {
				append(c, label(c, d, labels::votes_for));
				append(c, ::civ3::source_literals::str_space.ptr());
				append(c, leader_name(c, d, player(c, u32(self.un_votes()[p].get()))));
			} else {
				append(c, label(c, d, labels::abstains));
			}
			append(c, ::civ3::source_literals::str_period_spaces.ptr());
			civ3::direct_at<civ3::ui::popup_add_text>(c, d, popup.as<civ3::Popup>(), civ3::temp_str(c).ptr(), false);
		}
		show(c, d, popup.as<Popup>());
		const Game game = the_game(c);
		for (uint32_t p = first_player; p < players; ++p) {
			if (!in_game(c, player(c, p)) || !self.un_candidates()[p]) continue;
			int32_t n = 0;
			for (uint32_t q = first_player; q < players; ++q)
				if (in_game(c, player(c, q)) && self.un_votes()[q] == static_cast<int32_t>(p)) ++n;
			const int32_t bits = static_cast<int32_t>(direct_at<game::count_bits>(c, d, game.player_bits()));
			if (n > (bits - 1) / 2) {
				game.end_kind() = Game::end_diplomatic;
				game.winner() = static_cast<int32_t>(p);
				break;
			}
		}
		if (game.end_kind() == -1) {
			const gaddr<Popup> form = direct_at<ui::get_popup_form>(c, d);
			const uint32_t flags = static_cast<uint8_t>(civ3::direct_at<civ3::net::is_multiplayer>(c, d)) ? uint32_t{Popup::not_now} : 0u;
			set_text(c, d, Popup(c, form), ::civ3::source_literals::str_no_diplo_victory.ptr(), flags);
			show(c, d, Popup(c, form));
		} else {
			direct_at<victory::end>(c, d, game.end_kind().get(), game.winner().get());
			if (civ3::direct_at<civ3::net::is_multiplayer>(c, d)) {
				net_globals::back_to_menu(c) = 1;
				net_globals::quit_game(c) = 1;
			} else {
				civ3::storage_t<GamePopup> over_storage{};
				const GamePopup over = civ3::local_view<GamePopup>(over_storage);
				ui::construct_game_popup(c, d, over);
				set_text(c, d, over.as<Popup>(), ::civ3::source_literals::str_game_over_man.ptr());
				if (show(c, d, over.as<Popup>()) == 0) {
					net_globals::back_to_menu(c) = 1;
					net_globals::quit_game(c) = 1;
				}
				destroy(c, d, over);
			}
		}
	}
	destroy(c, d, popup);
}

} // namespace civ3::net

CIV3_ADAPTER(mp_receive_un_election, civ3::net::receive_un_election);
CIV3_ADAPTER(mp_receive_un_vote, civ3::net::receive_un_vote);
