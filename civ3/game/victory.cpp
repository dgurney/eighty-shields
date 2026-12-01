// Victory condition evaluation and United Nations elections.

#include "civ3/crt/runtime.h"
#include "civ3/net/state.h"
#include "civ3/engine/state.h"
#include "civ3/engine/dataio.h"
#include "civ3/engine/snippets.h"
#include "civ3/engine/text.h"
#include "civ3/game/attitude.h"
#include "civ3/game/biq/building.h"
#include "civ3/game/biq/game_rules.h"
#include "civ3/game/city.h"
#include "civ3/game/dates.h"
#include "civ3/game/game.h"
#include "civ3/game/id_list.h"
#include "civ3/game/labels.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/scenario.h"
#include "civ3/game/score.h"
#include "civ3/game/tile.h"
#include "civ3/game/victory.h"
#include "civ3/globals.h"
#include "civ3/exe_names.h"
#include "civ3/net/layer.h"
#include "civ3/net/layer_globals.h"
#include "civ3/net/mp_object.h"
#include "civ3/net/multiplayer.h"
#include "civ3/net/senders.h"
#include "civ3/source_literals.h"
#include "civ3/game/interface.h"
#include "platform/timer.h"
#include "civ3/game/state.h"

#include <bit>

namespace {
namespace source_literals {

CIV3_STRING(str_retire_warning, "RETIREWARNING");

} // namespace source_literals
} // namespace

namespace {

using civ3::City;
using civ3::Game;
using civ3::IdList;
using civ3::Player;
using civ3::Tile;
constexpr uint32_t none = 0xFFFFFFFFu;
constexpr int32_t player_count = int32_t{Player::count};

constexpr uint32_t allows_domination = 0x1, allows_space_race = 0x2, allows_diplomatic = 0x4, allows_conquest = 0x8,
                   allows_culture = 0x10, allows_wonders = 0x10000, point_games = 0x26000;
constexpr int32_t alliance_count = 5;
constexpr int32_t lake = 0xb;
constexpr uint32_t city_culture_to_win = 1, domination_land = 3, domination_population = 4;
constexpr uint32_t united_nations_flag = 0x2000;
constexpr int32_t election_turns = 10;
constexpr int32_t warning_turns = 20;
constexpr uint32_t pending_un_vote = 0x200;

int32_t percent_of(int32_t percent, int32_t total) { return static_cast<int32_t>(static_cast<uint32_t>(percent) * static_cast<uint32_t>(total)) / 100; }

// Half of non-barbarian players in the game, truncated toward zero.
int32_t majority(uint32_t bits) { return (std::popcount(bits) - 1) / 2; }

int32_t alliance_of_race(civ3::GameState& rules_state, int32_t race) {
	return rules_state.scenario.game_setup.civ_alliance(race);
}
int32_t alliance_of(civ3::GameState& rules_state, Player* p) { return alliance_of_race(rules_state, p->race); }
bool allied(civ3::GameState& rules_state, bool alliances, Player* p) {
	return alliances && civ3::game::player_in_game(rules_state, p->id) && alliance_of(rules_state, p) != 0;
}

struct AllianceSums {
	int32_t sum[alliance_count] = {};
	int32_t winner[alliance_count] = {};
	void add(int32_t a, int32_t p) {
		if (p == civ3::game::the_interface().screen_player()) winner[a] = p;
		else if (winner[a] == 0) winner[a] = p;
	}
};

int32_t add_score(int32_t sum, Player* p) {
	return civ3::ftol(static_cast<double>(sum) + static_cast<double>(p->score));
}

using civ3::game::Popup;
using civ3::game::PopupEnd;
using civ3::game::PopupKind;

void set_text(Popup& popup, const char* key, uint32_t flags = 0) {
	popup.text(key, static_cast<int32_t>(none), nullptr, flags);
}

// GAMEOVERMAN on a popup of its own, ended by its destructor after the
// answer: whether the player leaves the game.
bool ask_game_over(civ3::GameState& rules_state) {
	Popup popup(PopupKind::own);
	set_text(popup, ::civ3::source_literals::str_game_over_man.ptr());
	const bool over = popup.show() == 0;
	if (over) {
		civ3::net::net_globals::back_to_menu() = 1;
		rules_state.quit_game = 1;
	}
	popup.end(PopupEnd::destruct);
	return over;
}

void show_results(civ3::GameState& rules_state, Popup& popup, int32_t* votes) {
	set_text(popup, ::civ3::source_literals::str_diplo_victory_vote_results.ptr());
	for (int32_t p = 1; p < player_count; ++p) {
		Player* pl = civ3::player(rules_state, p);
		if (!civ3::game::player_in_game(rules_state, pl->id)) continue;
		civ3::temp_str()[0] = 0;
		civ3::temp_append(::civ3::source_literals::str_caret.ptr());
		civ3::temp_append(pl->leader_name(rules_state));
		civ3::temp_append(::civ3::source_literals::str_space.ptr());
		const int32_t choice = votes[p];
		if (choice == 0) {
			civ3::temp_append(civ3::labels::get(rules_state, civ3::labels::abstains));
		} else {
			civ3::temp_append(civ3::labels::get(rules_state, civ3::labels::votes_for));
			civ3::temp_append(::civ3::source_literals::str_space.ptr());
			civ3::temp_append(civ3::player(rules_state, choice)->leader_name(rules_state));
		}
		civ3::temp_append(::civ3::source_literals::str_period_spaces.ptr());
		popup.add_text(civ3::temp_str().ptr(), false);
	}
	popup.show();
}

void count_votes(civ3::GameState& rules_state, uint8_t* candidates, int32_t* votes) {
	Game* game = &rules_state.game;
	for (int32_t p = 1; p < player_count; ++p) {
		if (!civ3::game::player_in_game(rules_state, civ3::player(rules_state, p)->id) || !candidates[p]) continue;
		int32_t n = 0;
		for (int32_t q = 1; q < player_count; ++q)
			if (civ3::game::player_in_game(rules_state, civ3::player(rules_state, q)->id) && votes[q] == p) ++n;
		if (n > majority(game->player_bits)) {
			game->end_kind = Game::end_diplomatic;
			game->winner = p;
			return;
		}
	}
}

void tell_no_winner(Popup& popup) {
	set_text(popup, ::civ3::source_literals::str_no_diplo_victory.ptr(), civ3::net::is_multiplayer() ? Popup::not_now : 0u);
	popup.show();
}

void add_ballot(civ3::GameState& rules_state, Popup& popup, uint8_t* candidates) {
	popup.add_choice(civ3::labels::get(rules_state, civ3::labels::abstain), 0);
	for (int32_t q = 1; q < player_count; ++q) {
		Player* pl = civ3::player(rules_state, q);
		if (civ3::game::player_in_game(rules_state, pl->id) && candidates[q])
			popup.add_choice(pl->leader_name(rules_state), q);
	}
}

struct Check {
	Game* game;
	bool alliances;
	const int32_t* land;
	const int32_t* people;
	int32_t total_land, total_people;
	Popup& form;

	bool open() { return game->end_kind == Game::end_none; }
	void end(int32_t kind, int32_t winner) {
		game->end_kind = kind;
		game->winner = winner;
	}
	int32_t alliance(civ3::GameState& rules_state, Player* p) { return alliance_of(rules_state, p); }

	void victory_points(civ3::GameState& rules_state) {
		const int32_t limit = game->victory_point_limit;
		if (alliances) {
			AllianceSums s;
			for (int32_t p = 1; p < player_count; ++p) {
				Player* pl = civ3::player(rules_state, p);
				if (!civ3::game::player_in_game(rules_state, pl->id)) continue;
				const int32_t a = alliance(rules_state, pl);
				if (!a) continue;
				s.sum[a] = s.sum[a] + pl->victory_points[0];
				s.add(a, p);
			}
			for (int32_t a = 1; a < alliance_count; ++a) {
				if (s.sum[a] >= limit) {
					end(Game::end_victory_points, s.winner[a]);
					break;
				}
			}
		}
		for (int32_t p = 0; p < player_count; ++p) {
			Player* pl = civ3::player(rules_state, p);
			if (allied(rules_state, alliances, pl)) continue;
			if (pl->victory_points[0] >= limit) {
				end(Game::end_victory_points, p);
				return;
			}
		}
	}

	void conquest(civ3::GameState& rules_state) {
		const uint32_t bits = game->player_bits;
		if (std::popcount(bits) == 2) {
			for (int32_t p = 1; p < player_count; ++p) {
				if (civ3::game::player_in_game(rules_state, civ3::player(rules_state, p)->id)) {
					end(Game::end_conquest, p);
					return;
				}
			}
			return;
		}
		if (!rules_state.scenario.game_setup.has_alliances()) return;
		int32_t only = -1, last = 0;
		for (int32_t p = 1; p < player_count; ++p) {
			Player* pl = civ3::player(rules_state, p);
			if (!civ3::game::player_in_game(rules_state, pl->id)) continue;
			const int32_t a = alliance(rules_state, pl);
			last = p;
			if (a == 0) return;
			if (only == -1) only = a;
			else if (a != only) return;
		}
		if (only <= 0) return;
		const int32_t screen = civ3::game::the_interface().screen_player();
		end(Game::end_conquest, civ3::game::player_in_game(rules_state, civ3::player(rules_state, screen)->id) ? screen : last);
	}

	void space_race(civ3::GameState& rules_state) {
		const int32_t parts = rules_state.scenario.rules.spaceship_part_count;
		if (parts <= 0) return;
		for (int32_t p = 1; p < player_count; ++p) {
			Player* pl = civ3::player(rules_state, p);
			if (!civ3::game::player_in_game(rules_state, pl->id)) continue;
			int32_t* const needed = rules_state.scenario.rules.spaceship_parts;
			int32_t j = 0;
			for (; j < parts; ++j) {
				const int32_t have = pl->spaceship_parts[j];
				if (have < needed[j]) break;
			}
			if (j == parts) {
				end(Game::end_space_race, p);
				return;
			}
		}
	}

	void wonders(civ3::GameState& rules_state) {
		uint8_t all = 1;
		for (int32_t b = 0; b < rules_state.scenario.building_count; ++b) {
			civ3::biq::Building* building = &rules_state.scenario.buildings[b];
			if (building->characteristics & civ3::biq::Building::wonder)
				all &= rules_state.game.wonder_built(b);
		}
		if (!all) return;
		int32_t winner = 0;
		float best = 0.0f;
		const auto points = [&] { return (game->flags & point_games) != 0; };
		if (alliances) {
			AllianceSums s;
			for (int32_t p = 1; p < player_count; ++p) {
				Player* pl = civ3::player(rules_state, p);
				if (!civ3::game::player_in_game(rules_state, pl->id)) continue;
				const int32_t a = alliance(rules_state, pl);
				if (!a) continue;
				s.sum[a] = points() ? s.sum[a] + pl->victory_points[0] : add_score(s.sum[a], pl);
				s.add(a, p);
			}
			for (int32_t a = 1; a < alliance_count; ++a) {
				if (static_cast<double>(s.sum[a]) > best) {
					best = static_cast<float>(static_cast<double>(s.sum[a]));
					winner = s.winner[a];
				}
			}
		}
		for (int32_t p = 1; p < player_count; ++p) {
			Player* pl = civ3::player(rules_state, p);
			if (allied(rules_state, alliances, pl) || !civ3::game::player_in_game(rules_state, pl->id)) continue;
			if (points()) {
				const int32_t vp = pl->victory_points[0];
				if (!(static_cast<double>(vp) > best)) continue;
				best = static_cast<float>(static_cast<double>(vp));
			} else {
				const float sc = pl->score;
				if (!(static_cast<double>(sc) > best)) continue;
				best = sc;
			}
			winner = p;
		}
		end(Game::end_wonders, winner);
	}

	void domination(civ3::GameState& rules_state) {
		const auto land_limit = [&] { return percent_of(game->unknown_340[static_cast<int32_t>(domination_land)], total_land); };
		const auto people_limit = [&] { return percent_of(game->unknown_340[static_cast<int32_t>(domination_population)], total_people); };
		if (alliances) {
			AllianceSums lands, peoples;
			for (int32_t p = 1; p < player_count; ++p) {
				Player* pl = civ3::player(rules_state, p);
				if (!civ3::game::player_in_game(rules_state, pl->id)) continue;
				const int32_t a = alliance(rules_state, pl);
				if (!a) continue;
				lands.sum[a] = lands.sum[a] + land[p];
				peoples.sum[a] = peoples.sum[a] + people[p];
				lands.add(a, p);
			}
			for (int32_t a = 1; a < alliance_count; ++a) {
				if (lands.sum[a] <= land_limit() || peoples.sum[a] <= people_limit()) continue;
				const int32_t screen = civ3::game::the_interface().screen_player();
				const int32_t race = civ3::player(rules_state, screen)->race;
				if (alliance_of_race(rules_state, race) == a) lands.winner[a] = civ3::game::the_interface().screen_player();
				end(Game::end_domination, lands.winner[a]);
				break;
			}
		}
		if (!open()) return;
		for (int32_t p = 1; p < player_count; ++p) {
			Player* pl = civ3::player(rules_state, p);
			if (allied(rules_state, alliances, pl) || !civ3::game::player_in_game(rules_state, pl->id)) continue;
			if (land[p] > land_limit() && people[p] > people_limit()) {
				end(Game::end_domination, p);
				return;
			}
		}
	}

	void culture(civ3::GameState& rules_state) {
		const int32_t needed = game->unknown_340[static_cast<int32_t>(city_culture_to_win)];
		IdList* cities = &rules_state.city_list;
		for (int32_t id = 0; id <= cities->last; ++id) {
			City* city(static_cast<City*>(cities->object(id)));
			if (city && city->culture[city->owner] >= needed) {
				end(Game::end_culture, city->owner);
				break;
			}
		}
		if (!open()) return;
		const auto to_win = [&] { return rules_state.game.culture_to_win(rules_state); };
		if (alliances) {
			AllianceSums s;
			for (int32_t p = 1; p < player_count; ++p) {
				Player* pl = civ3::player(rules_state, p);
				if (!civ3::game::player_in_game(rules_state, pl->id)) continue;
				const int32_t a = alliance(rules_state, pl);
				if (!a) continue;
				s.sum[a] = s.sum[a] + pl->culture.total;
				s.add(a, p);
			}
			for (int32_t a = 1; a < alliance_count; ++a) {
				const int32_t mine = s.sum[a];
				if (mine < to_win()) continue;
				bool twice = true;
				for (int32_t b = 1; b < alliance_count; ++b)
					if (b != a && s.sum[b] > mine / 2) twice = false;
				if (twice) {
					end(Game::end_culture, s.winner[a]);
					break;
				}
			}
		}
		for (int32_t p = 1; p < player_count; ++p) {
			Player* pl = civ3::player(rules_state, p);
			if (!civ3::game::player_in_game(rules_state, pl->id) || allied(rules_state, alliances, pl)) continue;
			const int32_t mine = pl->culture.total;
			if (mine < to_win()) continue;
			bool twice = true;
			for (int32_t q = 1; q < player_count; ++q) {
				Player* other = civ3::player(rules_state, q);
				if (civ3::game::player_in_game(rules_state, other->id) && q != p && other->culture.total > mine / 2) twice = false;
			}
			if (twice) {
				end(Game::end_culture, p);
				return;
			}
		}
	}

	void united_nations(civ3::GameState& rules_state) {
		uint8_t candidates_storage[Player::count]{};
		auto&& candidates = candidates_storage;
		int32_t votes_storage[Player::count]{};
		auto&& votes = votes_storage;
		for (uint32_t k = 0; k < Player::count; ++k) {
			votes[k] = 0;
			candidates[k] = 0;
		}
		int32_t owner = -1, count = 0;
		for (int32_t p = 1; p < player_count; ++p) {
			Player* pl = civ3::player(rules_state, p);
			if (!civ3::game::player_in_game(rules_state, pl->id)) continue;
			if (pl->count_wonders_with_flag(rules_state, united_nations_flag, nullptr)) {
				owner = p;
			} else if (land[p] <= total_land / 4 && people[p] <= total_people / 4) {
				continue;
			}
			candidates[p] = 1;
			++count;
			game->un_candidates[p] = 1;
		}
		if (owner == -1) return;
		if (game->un_countdown > 0) {
			if (civ3::net::is_multiplayer()) {
				auto&& last = rules_state.un_last_turn;
				if (last == game->turn) return;
				last = game->turn;
			}
			game->un_countdown -= 1;
			return;
		}
		game->un_countdown = election_turns;
		// The owner's question and the vote are built in one frame slot of
		// the original's, the vote over what the question left.
		Popup popup(PopupKind::own_slot);
		bool accepted;
		if (civ3::game::player_is_human(rules_state, civ3::player(rules_state, owner)->id)) {
			if (owner == civ3::game::the_interface().screen_player()) {
				if (civ3::net::is_multiplayer()) {
					civ3::MpObject* deferred_owner = &civ3::the_mp_object();
					deferred_owner->deferred_popup = pending_un_vote;
					for (uint32_t k = 1; k < 5; ++k) deferred_owner->deferred_args[static_cast<int32_t>(k - 1)] = static_cast<int32_t>(none);
					civ3::the_mp_object().unknown_213f = 1;
					accepted = false;
				} else {
					popup.open();
					set_text(popup, ::civ3::source_literals::str_diplo_victory_vote_option.ptr());
					accepted = popup.show() == 0;
					popup.end(PopupEnd::destroy);
				}
			} else {
				accepted = !civ3::net::is_multiplayer() && !game->is_offline_mp;
			}
		} else {
			accepted = civ3::player(rules_state, owner)->accepts_election(rules_state);
		}
		game->un_accepted = accepted;
		game->un_owner = owner;
		if (game->is_offline_mp) {
			civ3::victory::hotseat_vote(rules_state, civ3::game::the_interface().screen_player());
			accepted = false;
		}
		if (civ3::net::is_multiplayer()) {
			if (accepted && !civ3::game::player_is_human(rules_state, civ3::player(rules_state, owner)->id) &&
			    civ3::net::is_multiplayer_host())
				civ3::the_mp_object().MpObject::un_election();
			return;
		}
		if (!accepted) return;
		popup.open();
		if (count == 1) {
			int32_t most = 0, other = -1;
			for (int32_t p = 1; p < player_count; ++p) {
				if (civ3::game::player_in_game(rules_state, civ3::player(rules_state, p)->id) && !candidates[p] && people[p] > most) {
					most = people[p];
					other = p;
				}
			}
			if (other != -1) {
				candidates[other] = 1;
				game->un_candidates[other] = 1;
			}
		}
		for (int32_t p = 1; p < player_count; ++p) {
			Player* pl = civ3::player(rules_state, p);
			if (!civ3::game::player_in_game(rules_state, pl->id)) continue;
			if (p != civ3::game::the_interface().screen_player()) {
				pl->vote(rules_state, candidates, votes);
				continue;
			}
			civ3::game::the_interface().popup_player_list(6);
			set_text(popup, ::civ3::source_literals::str_diplo_victory_vote.ptr());
			add_ballot(rules_state, popup, candidates);
			const int32_t choice = popup.show();
			votes[p] = choice;
			game->un_votes[p] = choice;
			civ3::game::the_interface().popup_player_list(0);
			game->un_voted[civ3::game::the_interface().screen_player()] = 1;
		}
		show_results(rules_state, popup, votes);
		count_votes(rules_state, candidates, votes);
		if (open()) tell_no_winner(popup);
		popup.end(PopupEnd::destruct);
	}

	void warn_of_turn_limit(civ3::GameState& rules_state) const {
		const int32_t limit = game->turn_limit;
		if (rules_state.turn_limit_warned || game->turn != limit - warning_turns) return;
		civ3::temp_str()[0] = 0;
		civ3::Date date_storage(rules_state);
		civ3::Date* date = &date_storage;
		date->set_turn(rules_state, limit);
		civ3::game::date_format(rules_state, civ3::temp_str().ptr(), date);
		civ3::engine::text_param_string(0, civ3::temp_str().ptr(), static_cast<int32_t>(none), static_cast<int32_t>(none));
		const uint32_t flags = civ3::net::is_multiplayer() ? Popup::not_now : 0u;
		set_text(form, ::source_literals::str_retire_warning.ptr(), flags);
		form.show();
		rules_state.turn_limit_warned = 1;
	}

	bool score(civ3::GameState& rules_state) {
		if (game->turn != game->turn_limit) {
			if (!civ3::net::is_multiplayer() || game->time_limit == 0) return false;
			civ3::MpObject* mp = &civ3::the_mp_object();
			int32_t& clock = mp->clock;
			uint32_t& last = mp->clock_started;
			if (last != 0) {
				if (!mp->paused) {
					const uint32_t now = platform::timer::milliseconds();
					clock += static_cast<int32_t>(now - last);
				}
				last = platform::timer::milliseconds();
			}
			if (static_cast<uint32_t>(clock) < game->time_limit) return false;
		}
		if (civ3::net::is_multiplayer() && !civ3::the_mp_object().end_requested) {
			if (civ3::net::is_multiplayer()) civ3::the_mp_object().MpObject::request_end();
			return false;
		}
		float best = 0.0f;
		int32_t by_score = 0, by_points = 0, most = 0;
		uint32_t tied = 0;
		if (alliances) {
			AllianceSums s;
			const bool points = (game->flags & point_games) != 0;
			for (int32_t p = 1; p < player_count; ++p) {
				Player* pl = civ3::player(rules_state, p);
				if (!civ3::game::player_in_game(rules_state, pl->id)) continue;
				const int32_t a = alliance(rules_state, pl);
				if (!a) continue;
				s.sum[a] = points ? s.sum[a] + pl->victory_points[0] : add_score(s.sum[a], pl);
				s.add(a, p);
			}
			for (int32_t a = 1; a < alliance_count; ++a) {
				if (points) {
					if (s.sum[a] > most) {
						most = s.sum[a];
						by_points = s.winner[a];
					}
					continue;
				}
				if (static_cast<double>(s.sum[a]) > best) {
					best = static_cast<float>(static_cast<double>(s.sum[a]));
					by_score = s.winner[a];
				}
			}
		}
		for (int32_t p = 1; p < player_count; ++p) {
			Player* pl = civ3::player(rules_state, p);
			if (allied(rules_state, alliances, pl) || !civ3::game::player_in_game(rules_state, pl->id)) continue;
			if (const float sc = pl->score; static_cast<double>(sc) > best) {
				by_score = p;
				best = sc;
			}
			const int32_t vp = pl->victory_points[0];
			if (most > 0 && vp == most) {
				tied |= 1u << static_cast<uint32_t>(p);
			} else if (vp > most) {
				most = vp;
				by_points = p;
				tied = 1u << static_cast<uint32_t>(p);
			}
		}
		game->end_kind = Game::end_score;
		if (most <= 0) {
			game->winner = by_score;
		} else if (!(tied & (tied - 1))) {
			game->winner = by_points;
		} else {
			int32_t winner = 0;
			double best_tied = 0.0;
			for (int32_t p = 1; p < player_count; ++p) {
				Player* pl = civ3::player(rules_state, p);
				if (!civ3::game::player_in_game(rules_state, pl->id) || !(tied & (1u << static_cast<uint32_t>(p)))) continue;
				const double s = static_cast<double>(pl->score);
				if (!(best_tied < s)) continue;
				best_tied = s;
				winner = p;
			}
			game->winner = winner;
		}
		return true;
	}
};

} // namespace

namespace civ3::victory {

bool check(civ3::GameState& rules_state, bool from_network) {
	Game* game = &rules_state.game;
	const bool network_game = civ3::net::is_multiplayer();
	if (civ3::net::is_multiplayer() && civ3::the_mp_object().unknown_213f && !from_network) return false;
	civ3::game::Popup form(PopupKind::shared);
	if (rules_state.quit_game != 0) return true;
	if (game->end_kind != Game::end_none) return false;

	// Oversized buffer matches original layout where territory byte indexes land[0..255].
	int32_t counts[0x40 + 0x100] = {};
	int32_t* const people = counts;
	int32_t* const land = counts + 0x40;
	int32_t total_land = 0, total_people = 0;
	Map* map = &rules_state.scenario.map;
	for (int32_t i = 0; i < int32_t{map->tile_count}; ++i) {
		Tile* t = map->tile(rules_state, i);
		if (static_cast<uint8_t>(t->is_water()) && static_cast<int32_t>(t->terrain_type()) != lake)
			continue;
		++land[static_cast<uint32_t>(t->get_territory()) & 0xFF];
		++total_land;
	}
	IdList* cities = &rules_state.city_list;
	for (int32_t id = 0; id <= cities->last; ++id) {
		City* city(static_cast<City*>(cities->object(id)));
		if (!city) continue;
		const int32_t citizens = city->population.size;
		people[city->owner] = people[city->owner] + citizens;
		total_people = total_people + citizens;
	}
	const bool alliances = rules_state.scenario.game_setup.has_alliances() &&
	                       rules_state.scenario.game_setup.alliance_victory_type != 0;
	Check k{game, alliances, land, people, total_land, total_people, form};

	if ((game->flags & point_games) && k.open()) k.victory_points(rules_state);
	if ((game->flags & allows_conquest) && k.open()) k.conquest(rules_state);
	if ((game->flags & allows_space_race) && k.open()) k.space_race(rules_state);
	if ((game->flags & allows_wonders) && k.open()) k.wonders(rules_state);
	if ((game->flags & allows_domination) && k.open()) k.domination(rules_state);
	if ((game->flags & allows_culture) && k.open()) k.culture(rules_state);
	if ((game->flags & allows_diplomatic) && !(civ3::net::is_multiplayer() && civ3::the_mp_object().unknown_213f) && k.open())
		k.united_nations(rules_state);
	if (k.open()) {
		k.warn_of_turn_limit(rules_state);
		if (k.open() && !k.score(rules_state)) return false;
	}
	if (k.open()) return false;

	const int32_t kind = game->end_kind;
	if (kind == Game::end_space_race && game->winner == civ3::game::the_interface().screen_player() && !civ3::net::is_multiplayer()) {
		civ3::game::the_interface().spaceship_changed(true);
		civ3::game::the_interface().victory_movie(true);
	}
	if (civ3::net::is_multiplayer()) civ3::net::close();
	end(rules_state, int32_t{game->end_kind}, int32_t{game->winner});
	rules_state.turn_limit_warned = 0;
	if (civ3::net::is_multiplayer() || network_game) {
		civ3::net::net_globals::back_to_menu() = 1;
		rules_state.quit_game = 1;
		return true;
	}
	return ask_game_over(rules_state);
}

void hotseat_vote(civ3::GameState& rules_state, int32_t player) {
	Game* game = &rules_state.game;
	civ3::game::Popup popup(PopupKind::own);
	if (!civ3::game::player_is_human(rules_state, civ3::player(rules_state, player)->id) || !game->un_accepted || !game->is_offline_mp || game->un_voted[player]) {
		popup.end(PopupEnd::destroy);
		return;
	}
	const int32_t screen = civ3::game::the_interface().screen_player();
	for (int32_t q = 1; q < player_count; ++q) {
		if (!civ3::game::player_in_game(rules_state, civ3::player(rules_state, q)->id) || q != screen) continue;
		civ3::game::the_interface().popup_player_list(6);
		set_text(popup, ::civ3::source_literals::str_diplo_victory_vote.ptr());
		add_ballot(rules_state, popup, game->un_candidates);
		const int32_t before = game->un_votes[q];
		const int32_t choice = popup.show();
		civ3::game::the_interface().popup_player_list(0);
		game->un_votes[q] = choice + before;
		game->un_voted[civ3::game::the_interface().screen_player()] = 1;
	}

	uint8_t candidates_storage[Player::count]{};
	auto&& candidates = candidates_storage;
	int32_t votes_storage[Player::count]{};
	auto&& votes = votes_storage;
	for (uint32_t k = 0; k < Player::count; ++k) {
		candidates[k] = game->un_candidates[k];
		votes[k] = game->un_votes[k];
	}
	int32_t voted = 0, people = 0;
	for (uint32_t k = 0; k < Player::count; ++k) {
		if (game->un_voted[k]) ++voted;
		const int32_t id = civ3::player(rules_state, k)->id;
		if (civ3::game::player_in_game(rules_state, id) && civ3::game::player_is_human(rules_state, id)) ++people;
	}
	if (voted >= people) {
		for (int32_t q = 1; q < player_count; ++q) {
			Player* pl = civ3::player(rules_state, q);
			if (civ3::game::player_in_game(rules_state, pl->id) && !civ3::game::player_is_human(rules_state, pl->id)) pl->vote(rules_state, candidates, votes);
		}
		show_results(rules_state, popup, votes);
		count_votes(rules_state, candidates, votes);
		if (game->end_kind == Game::end_none) tell_no_winner(popup);
		if (game->end_kind != Game::end_none) {
			end(rules_state, int32_t{game->end_kind}, int32_t{game->winner});
			ask_game_over(rules_state);
		}
	}
	popup.end(PopupEnd::destruct);
}

} // namespace civ3::victory

bool civ3::Player::accepts_election(civ3::GameState& rules_state) {
	Player* p = this;
	int32_t friends = 1;
	for (int32_t q = 1; q < player_count; ++q) {
		Player* other = civ3::player(rules_state, q);
		if (!civ3::game::player_in_game(rules_state, other->id) || q == p->id) continue;
		if (other->mood_toward(rules_state, p->id, 1) == 0) ++friends;
	}
	return friends > majority(rules_state.game.player_bits);
}

void civ3::Player::vote(civ3::GameState& rules_state, uint8_t* candidates, int32_t* votes) {
	Player* p = this;
	int32_t lowest = 0, choice = 0;
	for (int32_t q = 1; q < player_count; ++q) {
		if (!civ3::game::player_in_game(rules_state, civ3::player(rules_state, q)->id) || !candidates[q]) continue;
		if (q == p->id) {
			votes[p->id] = q;
			return;
		}
		const int32_t attitude = static_cast<int32_t>(p->attitude_toward(rules_state, q, true));
		if (attitude < lowest) {
			lowest = attitude;
			choice = q;
		}
	}
	votes[p->id] = choice;
}

