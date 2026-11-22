// The handlers of the network game's election of the United Nations
// (civ3/include/civ3/net/received.h): the ballot and the votes.

#include "civ3/net/received.h"

#include "civ3/game/game.h"
#include "civ3/game/labels.h"
#include "civ3/game/player.h"
#include "civ3/game/victory.h"
#include "civ3/ui/game_popup.h"
#include "civ3/ui/popup.h"

CIV3_RECOMPILED(mp_message_send);
CIV3_HAND_WRITTEN(is_multiplayer);
CIV3_HAND_WRITTEN(count_bits);
CIV3_HAND_WRITTEN(player_leader_name);
CIV3_HAND_WRITTEN(text_buffer_check_ptr);
CIV3_HAND_WRITTEN(popup_show);
CIV3_HAND_WRITTEN(popup_add_choice);
CIV3_HAND_WRITTEN(popup_add_text);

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
	return method_at(c, depth, civ3_text_buffer_check_ptr, globals::text_buffer,
	                 {rc::rd32(c.mem, rc::rd32(c.mem, globals::text_labels) + offset)});
}
uint32_t leader_name(rc::Cpu& c, uint32_t depth, const Player& p) { return method_at(c, depth, civ3_player_leader_name, p.addr); }
void append(rc::Cpu& c, uint32_t text) { guest_strcat(c, globals::temp_str, text); }

// The popup's text (its slot 0x170): the script's section `key`.
void set_text(rc::Cpu& c, uint32_t depth, uint32_t popup, uint32_t key, uint32_t flags = 0) {
	virtual_at(c, depth, popup, Popup::text_slot, {globals::script_path, key, none, 0, flags, 0});
}
int32_t show(rc::Cpu& c, uint32_t depth, uint32_t popup) {
	return static_cast<int32_t>(method_at(c, depth, civ3_popup_show, popup, {0, 0}));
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
	const uint32_t d = election_depth, popup = c.esp - ballot_at;
	ui::construct_game_popup(c, d, GamePopup(c, popup));
	// The ballot, which the original's text sets through the popup class's
	// vtable (0x00479062) rather than the popup's, which holds it.
	set_text(c, d, popup, globals::str_diplo_victory_vote);
	const uint32_t choices = Popup(c, popup).choices().addr;
	method_at(c, d, civ3_popup_add_choice, choices, {label(c, d, labels::abstain), 0});
	self.un_candidates()[0] = 0;
	for (uint32_t p = first_player; p < players; ++p) {
		const uint8_t candidate = message.candidates()[p];
		self.un_candidates()[p] = candidate;
		const Player pl = player(c, p);
		if (in_game(c, pl) && message.candidates()[p])
			method_at(c, d, civ3_popup_add_choice, choices, {leader_name(c, d, pl), p});
	}
	const int32_t choice = show(c, d, popup);
	const int32_t voter = Field<int32_t>(c.mem, globals::screen_player);
	const UnVoteMessage vote(c, c.esp - vote_message_at);
	direct_at<message_make>(c, d, vote.head(), MessageKind::un_vote, uint32_t{sizeof(UnVoteMessageLayout)}, 0u, 0);
	vote.voter() = voter;
	vote.choice() = choice;
	if (self.started() || sent_before_start(vote.head().kind()))
		call_at(c, d, civ3_mp_message_send, {u32(to_all), vote.addr, guaranteed});
	destroy(c, d, popup);
}

void receive_un_vote(rc::Cpu& c, MpObject self, UnVoteMessage message) {
	const uint32_t d = vote_depth, popup = c.esp - results_at;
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
		set_text(c, d, popup, globals::str_diplo_victory_vote_results);
		for (uint32_t p = first_player; p < players; ++p) {
			const Player pl = player(c, p);
			if (!in_game(c, pl)) continue;
			rc::wr8(c.mem, globals::temp_str, 0);
			append(c, globals::str_caret);
			append(c, leader_name(c, d, pl));
			append(c, globals::str_space);
			if (self.un_votes()[p] > 0) {
				append(c, label(c, d, labels::votes_for));
				append(c, globals::str_space);
				append(c, leader_name(c, d, player(c, u32(self.un_votes()[p].get()))));
			} else {
				append(c, label(c, d, labels::abstains));
			}
			append(c, globals::str_period_spaces);
			method_at(c, d, civ3_popup_add_text, popup, {globals::temp_str, 0});
		}
		show(c, d, popup);
		const Game game = the_game(c);
		for (uint32_t p = first_player; p < players; ++p) {
			if (!in_game(c, player(c, p)) || !self.un_candidates()[p]) continue;
			int32_t n = 0;
			for (uint32_t q = first_player; q < players; ++q)
				if (in_game(c, player(c, q)) && self.un_votes()[q] == static_cast<int32_t>(p)) ++n;
			const int32_t bits = static_cast<int32_t>(call_at(c, d, civ3_count_bits, {game.player_bits()}));
			if (n > (bits - 1) / 2) {
				game.end_kind() = Game::end_diplomatic;
				game.winner() = static_cast<int32_t>(p);
				break;
			}
		}
		if (game.end_kind() == -1) {
			const uint32_t form = direct_at<ui::get_popup_form>(c, d).addr;
			const uint32_t flags = static_cast<uint8_t>(call_at(c, d, civ3_is_multiplayer)) ? uint32_t{Popup::not_now} : 0u;
			set_text(c, d, form, globals::str_no_diplo_victory, flags);
			show(c, d, form);
		} else {
			direct_at<victory::end>(c, d, game.end_kind().get(), game.winner().get());
			if (static_cast<uint8_t>(call_at(c, d, civ3_is_multiplayer))) {
				Field<uint8_t>(c.mem, globals::back_to_menu) = 1;
				Field<int32_t>(c.mem, globals::quit_game) = 1;
			} else {
				const uint32_t over = c.esp - end_at;
				ui::construct_game_popup(c, d, GamePopup(c, over));
				set_text(c, d, over, globals::str_game_over_man);
				if (show(c, d, over) == 0) {
					Field<uint8_t>(c.mem, globals::back_to_menu) = 1;
					Field<int32_t>(c.mem, globals::quit_game) = 1;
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
