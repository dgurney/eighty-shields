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

uint32_t label(rc::Cpu& c, uint32_t depth, uint32_t offset) {
	return civ3::direct_at<civ3::engine::text_buffer_check_ptr>(c, depth,
		civ3::StringPool(c, civ3::the_text_buffer(c).addr),
		Bytes(civ3::text_labels(c)).at<gaddr<const char>>(offset).get()).addr;
}
uint32_t leader_name(rc::Cpu& c, uint32_t depth, const Player& p) { return civ3::direct_at<civ3::players::leader_name>(c,
	depth, civ3::Player(c, p.addr)).addr; }
void append(rc::Cpu& c, uint32_t text) { Bytes(c, civ3::temp_str(c).addr).strcat(Bytes(c, text)); }

// The popup's text (its slot 0x170): the script's section `key`.
void set_text(rc::Cpu& c, uint32_t depth, uint32_t popup, uint32_t key, uint32_t flags = 0) {
	::civ3::Popup(c, popup).set_script_text_at(c, depth, civ3::script_path(c).addr, key, static_cast<int32_t>(none), 0, flags, 0);
}
int32_t show(rc::Cpu& c, uint32_t depth, uint32_t popup) {
	return civ3::direct_at<civ3::ui::popup_show>(c, depth, civ3::Popup(c, popup), 0, 0);
}

// The popups' destructors, as these handlers inline them: the choices' list,
// the lists' arena parts and the buttons a level each.
constexpr ui::GamePopupInlines inlines{Inline::once, Inline::once, Inline::once, Inline::once, Inline::once};
void destroy(rc::Cpu& c, uint32_t depth, uint32_t popup) {
	ui::destruct_game_popup<inlines>(c, depth, GamePopup(c, popup));
}

// The election handler's frame: the vote's message 0x26f8 and the ballot's
// popup 0x26c0 below the entry esp (its _chkstk of 0x26f0, its exception
// frame and four pushes).
constexpr uint32_t election_depth = 0x26fc, vote_message_at = 0x26f8, ballot_at = 0x26c0;
// The vote handler's: the results' popup 0x4d74 and the end's 0x26c0 below.
constexpr uint32_t vote_depth = 0x4d7c, results_at = 0x4d74, end_at = 0x26c0;

} // namespace

void receive_un_election(rc::Cpu& c, MpObject self, UnElectionMessage message) {
	const uint32_t d = election_depth, popup = Frame(c).local<uint8_t>(ballot_at).addr;
	ui::construct_game_popup(c, d, GamePopup(c, popup));
	// The ballot, which the original's text sets through the popup class's
	// vtable (0x00479062) rather than the popup's, which holds it.
	set_text(c, d, popup, ::civ3::source_literals::str_diplo_victory_vote.ptr().addr);
	const uint32_t choices = Popup(c, popup).choices().addr;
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
	const int32_t choice = show(c, d, popup);
	const int32_t voter = civ3::the_main_screen(c).screen_player();
	const UnVoteMessage vote = Frame(c).local<UnVoteMessage>(vote_message_at);
	direct_at<message_make>(c, d, vote.head(), MessageKind::un_vote, uint32_t{sizeof(UnVoteMessageLayout)}, 0u, 0);
	vote.voter() = voter;
	vote.choice() = choice;
	if (self.started() || sent_before_start(vote.head().kind()))
		direct_at<message_send>(c, d, int32_t{to_all}, vote.head(), static_cast<uint32_t>(guaranteed));
	destroy(c, d, popup);
}

void receive_un_vote(rc::Cpu& c, MpObject self, UnVoteMessage message) {
	const uint32_t d = vote_depth, popup = Frame(c).local<uint8_t>(results_at).addr;
	ui::construct_game_popup(c, d, GamePopup(c, popup));
	self.un_votes()[u32(message.voter())] = message.choice().get();
	self.un_voted()[u32(message.voter())] = 1;
	int32_t voted = 0, people = 0;
	for (uint32_t p = 0; p < players; ++p)
		if (self.un_voted()[p]) ++voted;
	for (uint32_t p = first_player; p < players; ++p)
		if (in_game(c, player(c, p)) && human(c, player(c, p))) ++people;
	if (voted >= people) {
		const gaddr<uint8_t> candidates(self.un_candidates().addr);
		const gaddr<int32_t> votes(self.un_votes().addr);
		for (uint32_t p = first_player; p < players; ++p) {
			const Player pl = player(c, p);
			if (in_game(c, pl) && !human(c, pl)) direct_at<victory::vote>(c, d, pl, candidates, votes);
		}
		set_text(c, d, popup, ::civ3::source_literals::str_diplo_victory_vote_results.ptr().addr);
		for (uint32_t p = first_player; p < players; ++p) {
			const Player pl = player(c, p);
			if (!in_game(c, pl)) continue;
			civ3::temp_str(c).bytes()[0] = 0;
			append(c, ::civ3::source_literals::str_caret.ptr().addr);
			append(c, leader_name(c, d, pl));
			append(c, ::civ3::source_literals::str_space.ptr().addr);
			if (self.un_votes()[p] > 0) {
				append(c, label(c, d, labels::votes_for));
				append(c, ::civ3::source_literals::str_space.ptr().addr);
				append(c, leader_name(c, d, player(c, u32(self.un_votes()[p].get()))));
			} else {
				append(c, label(c, d, labels::abstains));
			}
			append(c, ::civ3::source_literals::str_period_spaces.ptr().addr);
			civ3::direct_at<civ3::ui::popup_add_text>(c, d, civ3::Popup(c, popup), civ3::temp_str(c).addr, false);
		}
		show(c, d, popup);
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
			const uint32_t form = direct_at<ui::get_popup_form>(c, d).addr;
			const uint32_t flags = static_cast<uint8_t>(civ3::direct_at<civ3::net::is_multiplayer>(c, d)) ? uint32_t{Popup::not_now} : 0u;
			set_text(c, d, form, ::civ3::source_literals::str_no_diplo_victory.ptr().addr, flags);
			show(c, d, form);
		} else {
			direct_at<victory::end>(c, d, game.end_kind().get(), game.winner().get());
			if (civ3::direct_at<civ3::net::is_multiplayer>(c, d)) {
				net_globals::back_to_menu(c) = 1;
				net_globals::quit_game(c) = 1;
			} else {
				const uint32_t over = Frame(c).local<uint8_t>(end_at).addr;
				ui::construct_game_popup(c, d, GamePopup(c, over));
				set_text(c, d, over, ::civ3::source_literals::str_game_over_man.ptr().addr);
				if (show(c, d, over) == 0) {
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
