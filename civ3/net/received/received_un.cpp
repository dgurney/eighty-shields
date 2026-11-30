// The handlers of the network game's election of the United Nations
// (civ3/include/civ3/net/received.h): the ballot and the votes.

#include "civ3/game/clamp.h"
#include "civ3/net/senders.h"
#include "civ3/engine/state.h"
#include "civ3/net/layer_globals.h"
#include "civ3/engine/text.h"
#include "civ3/text.h"
#include "civ3/net/multiplayer.h"
#include "civ3/engine/files.h"
#include "civ3/ui/main_screen.h"
#include "civ3/guest/global.h"
#include "civ3/source_literals.h"
#include "civ3/net/received.h"

#include "civ3/game/game.h"
#include "civ3/game/labels.h"
#include "civ3/game/player.h"
#include "civ3/game/victory.h"
#include "civ3/ui/front_end.h"
#include "civ3/ui/game_popup.h"
#include "civ3/ui/popup.h"
#include "civ3/game/state.h"
#include "civ3/ui/state.h"

namespace civ3::net {

namespace {

constexpr uint32_t none = 0xffffffffu;
// The players of the election: all but the barbarians.
constexpr uint32_t first_player = 1, players = 32;

bool in_game(Player* p) { return (the_game().player_bits >> (static_cast<uint32_t>(p->id) & 31) & 1) != 0; }
bool human(Player* p) { return (the_game().human_players >> (static_cast<uint32_t>(p->id) & 31) & 1) != 0; }

// The popup's text (its slot 0x170): the script's section `key`.
void set_text(Popup* popup, const char* key, uint32_t flags = 0) {
	popup->set_script_text(civ3::script_path().ptr(), key, static_cast<int32_t>(none), 0, flags, 0);
}
int32_t show(Popup* popup) {
	return popup->show(0, 0);
}

// The popups' destructors, as these handlers inline them: the choices' list,
// the lists' arena parts and the buttons a level each.
void destroy(GamePopup* popup) {
	popup->GamePopup::destruct();
}

// The election handler's frame: the vote's message 0x26f8 and the ballot's
// popup 0x26c0 below the entry esp (its _chkstk of 0x26f0, its exception
// frame and four pushes).
// The vote handler's: the results' popup 0x4d74 and the end's 0x26c0 below.

} // namespace

} // namespace civ3::net

void civ3::MpObject::receive_un_election(net::UnElectionMessage* message) {
	MpObject* self = this;
	GamePopup popup_storage{};
	GamePopup* popup = &popup_storage;
	ui::construct_game_popup(popup);
	// The ballot, which the original's text sets through the popup class's
	// vtable (0x00479062) rather than the popup's, which holds it.
	net::set_text(static_cast<Popup*>(popup), ::civ3::source_literals::str_diplo_victory_vote.ptr());
	const auto choices = static_cast<Popup*>(popup)->choices();
	choices->add_choice(civ3::labels::get(labels::abstain), 0);
	self->un_candidates[0] = 0;
	for (uint32_t p = net::first_player; p < net::players; ++p) {
		const uint8_t candidate = message->candidates[p];
		self->un_candidates[p] = candidate;
		Player* pl = player(p);
		if (net::in_game(pl) && message->candidates[p])
			choices->add_choice(pl->leader_name(), static_cast<int32_t>(p));
	}
	const int32_t choice = net::show(static_cast<Popup*>(popup));
	const int32_t voter = civ3::the_main_screen().screen_player;
	net::UnVoteMessage vote_storage{};
	net::UnVoteMessage* vote = &vote_storage;
	vote->head.MessageHead::make(net::MessageKind::un_vote, uint32_t{sizeof(net::UnVoteMessage)}, 0u, 0);
	vote->voter = voter;
	vote->choice = choice;
	if (self->started() || sent_before_start(vote->head.kind))
		message_send(int32_t{net::to_all}, &vote->head, static_cast<uint32_t>(net::guaranteed));
	net::destroy(popup);
}

void civ3::MpObject::receive_un_vote(net::UnVoteMessage* message) {
	MpObject* self = this;
	GamePopup popup_storage{};
	GamePopup* popup = &popup_storage;
	ui::construct_game_popup(popup);
	self->un_votes[message->voter] = message->choice;
	self->un_voted[message->voter] = 1;
	int32_t voted = 0, people = 0;
	for (uint32_t p = 0; p < net::players; ++p)
		if (self->un_voted[p]) ++voted;
	for (uint32_t p = net::first_player; p < net::players; ++p)
		if (net::in_game(player(p)) && net::human(player(p))) ++people;
	if (voted >= people) {
		uint8_t* const candidates = self->un_candidates;
		int32_t* const votes(self->un_votes);
		for (uint32_t p = net::first_player; p < net::players; ++p) {
			Player* pl = player(p);
			if (net::in_game(pl) && !net::human(pl)) pl->vote(candidates, votes);
		}
		net::set_text(static_cast<Popup*>(popup), ::civ3::source_literals::str_diplo_victory_vote_results.ptr());
		for (uint32_t p = net::first_player; p < net::players; ++p) {
			Player* pl = player(p);
			if (!net::in_game(pl)) continue;
			civ3::temp_str()[0] = 0;
			civ3::temp_append(::civ3::source_literals::str_caret.ptr());
			civ3::temp_append(pl->leader_name());
			civ3::temp_append(::civ3::source_literals::str_space.ptr());
			if (self->un_votes[p] > 0) {
				civ3::temp_append(civ3::labels::get(labels::votes_for));
				civ3::temp_append(::civ3::source_literals::str_space.ptr());
				civ3::temp_append(player(self->un_votes[p])->leader_name());
			} else {
				civ3::temp_append(civ3::labels::get(labels::abstains));
			}
			civ3::temp_append(::civ3::source_literals::str_period_spaces.ptr());
			static_cast<civ3::Popup*>(popup)->add_text(civ3::temp_str().ptr(), false);
		}
		net::show(static_cast<Popup*>(popup));
		Game* game = &the_game();
		for (uint32_t p = net::first_player; p < net::players; ++p) {
			if (!net::in_game(player(p)) || !self->un_candidates[p]) continue;
			int32_t n = 0;
			for (uint32_t q = net::first_player; q < net::players; ++q)
				if (net::in_game(player(q)) && self->un_votes[q] == static_cast<int32_t>(p)) ++n;
			const int32_t bits = static_cast<int32_t>(game::count_bits(game->player_bits));
			if (n > (bits - 1) / 2) {
				game->end_kind = Game::end_diplomatic;
				game->winner = static_cast<int32_t>(p);
				break;
			}
		}
		if (game->end_kind == -1) {
			Popup* form = ui::get_popup_form();
			const uint32_t flags = static_cast<uint8_t>(civ3::net::is_multiplayer()) ? uint32_t{Popup::not_now} : 0u;
			net::set_text(static_cast<Popup*>(form), ::civ3::source_literals::str_no_diplo_victory.ptr(), flags);
			net::show(static_cast<Popup*>(form));
		} else {
			victory::end(game->end_kind, game->winner);
			if (civ3::net::is_multiplayer()) {
				net::net_globals::back_to_menu() = 1;
				quit_game() = 1;
			} else {
				GamePopup over_storage{};
				GamePopup* over = &over_storage;
				ui::construct_game_popup(over);
				net::set_text(static_cast<Popup*>(over), ::civ3::source_literals::str_game_over_man.ptr());
				if (net::show(static_cast<Popup*>(over)) == 0) {
					net::net_globals::back_to_menu() = 1;
					quit_game() = 1;
				}
				net::destroy(over);
			}
		}
	}
	net::destroy(popup);
}

