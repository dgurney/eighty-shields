// Victory condition evaluation and United Nations elections.

#include "civ3/crt/runtime.h"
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
#include "civ3/guest/bytes.h"
#include "civ3/guest/frame.h"
#include "civ3/guest/override.h"
#include "civ3/net/layer.h"
#include "civ3/net/layer_globals.h"
#include "civ3/net/mp_object.h"
#include "civ3/net/multiplayer.h"
#include "civ3/net/screen_views.h"
#include "civ3/net/senders.h"
#include "civ3/source_literals.h"
#include "civ3/ui/advisor_spaceship.h"
#include "civ3/ui/front_end.h"
#include "civ3/ui/game_popup.h"
#include "civ3/ui/main_screen.h"
#include "civ3/ui/popup.h"
#include "platform/timer.h"

#include <bit>

namespace {
namespace source_literals {

CIV3_STRING(str_retire_warning, "RETIREWARNING");

} // namespace source_literals
} // namespace

namespace {

using civ3::Bytes;
using civ3::City;
using civ3::Field;
using civ3::Game;
using civ3::IdList;
using civ3::Player;
using civ3::Tile;
using civ3::gaddr;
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

CIV3_GLOBAL(un_last_turn, un_last_turn, int32_t);
CIV3_GLOBAL(turn_limit_warned, turn_limit_warned, uint8_t);
CIV3_GLOBAL(popup_player_list, popup_player_list, int32_t);

int32_t percent_of(int32_t percent, int32_t total) { return static_cast<int32_t>(static_cast<uint32_t>(percent) * static_cast<uint32_t>(total)) / 100; }

// Half of non-barbarian players in the game, truncated toward zero.
int32_t majority(uint32_t bits) { return (std::popcount(bits) - 1) / 2; }

int32_t alliance_of_race(int32_t race) {
	return civ3::biq::game_setup::civ_alliance(civ3::the_scenario().game_setup(), race);
}
int32_t alliance_of(const Player& p) { return alliance_of_race(p.race()); }
bool allied(bool alliances, const Player& p) {
	return alliances && civ3::game::player_in_game(p.id()) && alliance_of(p) != 0;
}

struct AllianceSums {
	int32_t sum[alliance_count] = {};
	int32_t winner[alliance_count] = {};
	void add(int32_t a, int32_t p) {
		if (p == civ3::ui::screen_player().get()) winner[a] = p;
		else if (winner[a] == 0) winner[a] = p;
	}
};

int32_t add_score(int32_t sum, const Player& p) {
	return civ3::ftol(static_cast<double>(sum) + static_cast<double>(p.score().get()));
}



void set_text(::civ3::Popup popup, gaddr<const char> key, uint32_t flags = 0) {
	popup.set_script_text(civ3::script_path().ptr(), key, static_cast<int32_t>(none), 0, flags, 0);
}
int32_t show(civ3::Popup popup) {
	return civ3::ui::popup_show(popup, 0, 0);
}
void destroy_popup(civ3::GamePopup popup) {
	civ3::ui::destroy_game_popup(popup);
}

bool ask_game_over(civ3::GamePopup popup) {
	civ3::ui::construct_game_popup(popup);
	set_text(popup.popup(), ::civ3::source_literals::str_game_over_man.ptr());
	const bool over = show(popup.popup()) == 0;
	if (over) {
		civ3::net::net_globals::back_to_menu() = 1;
		civ3::quit_game() = 1;
	}
	return over;
}

void show_results(civ3::Popup popup, gaddr<int32_t> votes) {
	set_text(popup, ::civ3::source_literals::str_diplo_victory_vote_results.ptr());
	for (int32_t p = 1; p < player_count; ++p) {
		const Player pl = civ3::player(p);
		if (!civ3::game::player_in_game(pl.id())) continue;
		civ3::temp_str().bytes()[0] = 0;
		civ3::temp_append(::civ3::source_literals::str_caret.ptr());
		civ3::temp_append(civ3::players::leader_name(pl));
		civ3::temp_append(::civ3::source_literals::str_space.ptr());
		const int32_t choice = civ3::Bytes(votes).at<int32_t>(4 * static_cast<uint32_t>(p));
		if (choice == 0) {
			civ3::temp_append(civ3::labels::get(civ3::labels::abstains));
		} else {
			civ3::temp_append(civ3::labels::get(civ3::labels::votes_for));
			civ3::temp_append(::civ3::source_literals::str_space.ptr());
			civ3::temp_append(civ3::players::leader_name(civ3::player(choice)));
		}
		civ3::temp_append(::civ3::source_literals::str_period_spaces.ptr());
		civ3::ui::popup_add_text(popup, civ3::temp_str().ptr(), false);
	}
	show(popup);
}

void count_votes(gaddr<uint8_t> candidates, gaddr<int32_t> votes) {
	const Game game = civ3::the_game();
	for (int32_t p = 1; p < player_count; ++p) {
		if (!civ3::game::player_in_game(civ3::player(p).id()) || !civ3::Bytes(candidates).at<uint8_t>(static_cast<uint32_t>(p)).get()) continue;
		int32_t n = 0;
		for (int32_t q = 1; q < player_count; ++q)
			if (civ3::game::player_in_game(civ3::player(q).id()) && civ3::Bytes(votes).at<int32_t>(4 * static_cast<uint32_t>(q)) == p) ++n;
		if (n > majority(game.player_bits())) {
			game.end_kind() = Game::end_diplomatic;
			game.winner() = p;
			return;
		}
	}
}

void tell_no_winner(civ3::Popup popup) {
	set_text(popup, ::civ3::source_literals::str_no_diplo_victory.ptr(), civ3::net::is_multiplayer() ? civ3::Popup::not_now : 0u);
	show(popup);
}

void add_ballot(civ3::Popup popup, gaddr<uint8_t> candidates) {
	civ3::ui::popup_add_choice(popup.choices(), civ3::labels::get(civ3::labels::abstain), 0);
	for (int32_t q = 1; q < player_count; ++q) {
		const Player pl = civ3::player(q);
		if (civ3::game::player_in_game(pl.id()) && civ3::Bytes(candidates).at<uint8_t>(static_cast<uint32_t>(q)).get())
			civ3::ui::popup_add_choice(popup.choices(), civ3::players::leader_name(pl), q);
	}
}

struct Check {
	Game game;
	bool alliances;
	const int32_t* land;
	const int32_t* people;
	int32_t total_land, total_people;
	civ3::Popup form;

	bool open() const { return game.end_kind() == Game::end_none; }
	void end(int32_t kind, int32_t winner) const {
		game.end_kind() = kind;
		game.winner() = winner;
	}
	int32_t alliance(const Player& p) const { return alliance_of(p); }

	void victory_points() const {
		const int32_t limit = game.victory_point_limit();
		if (alliances) {
			AllianceSums s;
			for (int32_t p = 1; p < player_count; ++p) {
				const Player pl = civ3::player(p);
				if (!civ3::game::player_in_game(pl.id())) continue;
				const int32_t a = alliance(pl);
				if (!a) continue;
				s.sum[a] = s.sum[a] + pl.victory_points()[0];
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
			const Player pl = civ3::player(p);
			if (allied(alliances, pl)) continue;
			if (pl.victory_points()[0] >= limit) {
				end(Game::end_victory_points, p);
				return;
			}
		}
	}

	void conquest() const {
		const uint32_t bits = game.player_bits();
		if (std::popcount(bits) == 2) {
			for (int32_t p = 1; p < player_count; ++p) {
				if (civ3::game::player_in_game(civ3::player(p).id())) {
					end(Game::end_conquest, p);
					return;
				}
			}
			return;
		}
		if (!civ3::biq::game_setup::has_alliances(civ3::the_scenario().game_setup())) return;
		int32_t only = -1, last = 0;
		for (int32_t p = 1; p < player_count; ++p) {
			const Player pl = civ3::player(p);
			if (!civ3::game::player_in_game(pl.id())) continue;
			const int32_t a = alliance(pl);
			last = p;
			if (a == 0) return;
			if (only == -1) only = a;
			else if (a != only) return;
		}
		if (only <= 0) return;
		const int32_t screen = civ3::ui::screen_player().get();
		end(Game::end_conquest, civ3::game::player_in_game(civ3::player(screen).id()) ? screen : last);
	}

	void space_race() const {
		const int32_t parts = civ3::the_scenario().rules().spaceship_part_count();
		if (parts <= 0) return;
		for (int32_t p = 1; p < player_count; ++p) {
			const Player pl = civ3::player(p);
			if (!civ3::game::player_in_game(pl.id())) continue;
			const civ3::Ptr<civ3::Field<int32_t>> needed = civ3::the_scenario().rules().spaceship_parts();
			int32_t j = 0;
			for (; j < parts; ++j) {
				const int32_t have = pl.spaceship_parts()[j];
				if (have < needed[j]) break;
			}
			if (j == parts) {
				end(Game::end_space_race, p);
				return;
			}
		}
	}

	void wonders() const {
		uint8_t all = 1;
		for (int32_t b = 0; b < civ3::the_scenario().building_count(); ++b) {
			const civ3::biq::Building building = civ3::the_scenario().buildings()[b];
			if (building.characteristics() & civ3::biq::Building::wonder)
				all &= civ3::game::wonder_built(civ3::the_game(), b);
		}
		if (!all) return;
		int32_t winner = 0;
		float best = 0.0f;
		const auto points = [&] { return (game.flags() & point_games) != 0; };
		if (alliances) {
			AllianceSums s;
			for (int32_t p = 1; p < player_count; ++p) {
				const Player pl = civ3::player(p);
				if (!civ3::game::player_in_game(pl.id())) continue;
				const int32_t a = alliance(pl);
				if (!a) continue;
				s.sum[a] = points() ? s.sum[a] + pl.victory_points()[0] : add_score(s.sum[a], pl);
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
			const Player pl = civ3::player(p);
			if (allied(alliances, pl) || !civ3::game::player_in_game(pl.id())) continue;
			if (points()) {
				const int32_t vp = pl.victory_points()[0];
				if (!(static_cast<double>(vp) > best)) continue;
				best = static_cast<float>(static_cast<double>(vp));
			} else {
				const float sc = pl.score();
				if (!(static_cast<double>(sc) > best)) continue;
				best = sc;
			}
			winner = p;
		}
		end(Game::end_wonders, winner);
	}

	void domination() const {
		const auto land_limit = [&] { return percent_of(game.unknown_340()[domination_land], total_land); };
		const auto people_limit = [&] { return percent_of(game.unknown_340()[domination_population], total_people); };
		if (alliances) {
			AllianceSums lands, peoples;
			for (int32_t p = 1; p < player_count; ++p) {
				const Player pl = civ3::player(p);
				if (!civ3::game::player_in_game(pl.id())) continue;
				const int32_t a = alliance(pl);
				if (!a) continue;
				lands.sum[a] = lands.sum[a] + land[p];
				peoples.sum[a] = peoples.sum[a] + people[p];
				lands.add(a, p);
			}
			for (int32_t a = 1; a < alliance_count; ++a) {
				if (lands.sum[a] <= land_limit() || peoples.sum[a] <= people_limit()) continue;
				const int32_t screen = civ3::ui::screen_player().get();
				const int32_t race = civ3::player(screen).race();
				if (alliance_of_race(race) == a) lands.winner[a] = civ3::ui::screen_player().get();
				end(Game::end_domination, lands.winner[a]);
				break;
			}
		}
		if (!open()) return;
		for (int32_t p = 1; p < player_count; ++p) {
			const Player pl = civ3::player(p);
			if (allied(alliances, pl) || !civ3::game::player_in_game(pl.id())) continue;
			if (land[p] > land_limit() && people[p] > people_limit()) {
				end(Game::end_domination, p);
				return;
			}
		}
	}

	void culture() const {
		const int32_t needed = game.unknown_340()[city_culture_to_win];
		const IdList cities = civ3::the_city_list();
		for (int32_t id = 0; id <= cities.last(); ++id) {
			const City city(cities.object(id).as<City>());
			if (city && city.culture()[city.owner()] >= needed) {
				end(Game::end_culture, city.owner());
				break;
			}
		}
		if (!open()) return;
		const auto to_win = [&] { return civ3::score::culture_to_win(civ3::the_game()); };
		if (alliances) {
			AllianceSums s;
			for (int32_t p = 1; p < player_count; ++p) {
				const Player pl = civ3::player(p);
				if (!civ3::game::player_in_game(pl.id())) continue;
				const int32_t a = alliance(pl);
				if (!a) continue;
				s.sum[a] = s.sum[a] + pl.culture().total();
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
			const Player pl = civ3::player(p);
			if (!civ3::game::player_in_game(pl.id()) || allied(alliances, pl)) continue;
			const int32_t mine = pl.culture().total();
			if (mine < to_win()) continue;
			bool twice = true;
			for (int32_t q = 1; q < player_count; ++q) {
				const Player other = civ3::player(q);
				if (civ3::game::player_in_game(other.id()) && q != p && other.culture().total() > mine / 2) twice = false;
			}
			if (twice) {
				end(Game::end_culture, p);
				return;
			}
		}
	}

	void united_nations() const {
		civ3::storage_t<uint8_t[Player::count]> candidates_storage{};
		const civ3::Array<Field<uint8_t>, Player::count> candidates = civ3::local_view<uint8_t[Player::count]>(candidates_storage);
		civ3::storage_t<int32_t[Player::count]> votes_storage{};
		const civ3::Array<Field<int32_t>, Player::count> votes = civ3::local_view<int32_t[Player::count]>(votes_storage);
		civ3::storage_t<civ3::GamePopup> popup_storage{};
		const civ3::GamePopup popup = civ3::local_view<civ3::GamePopup>(popup_storage);
		for (uint32_t k = 0; k < Player::count; ++k) {
			votes[k] = 0;
			candidates[k] = 0;
		}
		int32_t owner = -1, count = 0;
		for (int32_t p = 1; p < player_count; ++p) {
			const Player pl = civ3::player(p);
			if (!civ3::game::player_in_game(pl.id())) continue;
			if (civ3::players::count_wonders_with_flag(pl, united_nations_flag, City(0))) {
				owner = p;
			} else if (land[p] <= total_land / 4 && people[p] <= total_people / 4) {
				continue;
			}
			candidates[p] = 1;
			++count;
			game.un_candidates()[p] = 1;
		}
		if (owner == -1) return;
		if (game.un_countdown() > 0) {
			if (civ3::net::is_multiplayer()) {
				Field<int32_t> last = un_last_turn();
				if (last.get() == game.turn()) return;
				last = game.turn();
			}
			game.un_countdown() -= 1;
			return;
		}
		game.un_countdown() = election_turns;
		bool accepted;
		if (civ3::game::player_is_human(civ3::player(owner).id())) {
			if (owner == civ3::ui::screen_player().get()) {
				if (civ3::net::is_multiplayer()) {
					const civ3::MpObject deferred_owner = civ3::the_mp_object();
					deferred_owner.deferred_popup() = pending_un_vote;
					for (uint32_t k = 1; k < 5; ++k) deferred_owner.deferred_args()[k - 1] = static_cast<int32_t>(none);
					civ3::the_mp_object().unknown_213f() = 1;
					accepted = false;
				} else {
					civ3::ui::construct_game_popup(popup);
					set_text(popup.popup(), ::civ3::source_literals::str_diplo_victory_vote_option.ptr());
					accepted = show(popup.popup()) == 0;
					destroy_popup(popup);
				}
			} else {
				accepted = !civ3::net::is_multiplayer() && !game.is_offline_mp();
			}
		} else {
			accepted = civ3::victory::accepts_election(civ3::player(owner));
		}
		game.un_accepted() = accepted;
		game.un_owner() = owner;
		if (game.is_offline_mp()) {
			civ3::victory::hotseat_vote(civ3::ui::screen_player().get());
			accepted = false;
		}
		if (civ3::net::is_multiplayer()) {
			if (accepted && !civ3::game::player_is_human(civ3::player(owner).id()) &&
			    civ3::net::is_multiplayer_host())
				civ3::net::un_election(civ3::the_mp_object());
			return;
		}
		if (!accepted) return;
		civ3::ui::construct_game_popup(popup);
		if (count == 1) {
			int32_t most = 0, other = -1;
			for (int32_t p = 1; p < player_count; ++p) {
				if (civ3::game::player_in_game(civ3::player(p).id()) && !candidates[p] && people[p] > most) {
					most = people[p];
					other = p;
				}
			}
			if (other != -1) {
				candidates[other] = 1;
				game.un_candidates()[other] = 1;
			}
		}
		for (int32_t p = 1; p < player_count; ++p) {
			const Player pl = civ3::player(p);
			if (!civ3::game::player_in_game(pl.id())) continue;
			if (p != civ3::ui::screen_player().get()) {
				civ3::victory::vote(pl, candidates.ptr(), votes.ptr());
				continue;
			}
			popup_player_list() = 6;
			set_text(popup.popup(), ::civ3::source_literals::str_diplo_victory_vote.ptr());
			add_ballot(popup.popup(), candidates.ptr());
			const int32_t choice = show(popup.popup());
			votes[p] = choice;
			game.un_votes()[p] = choice;
			popup_player_list() = 0;
			game.un_voted()[civ3::ui::screen_player().get()] = 1;
		}
		show_results(popup.popup(), votes.ptr());
		count_votes(candidates.ptr(), votes.ptr());
		if (open()) tell_no_winner(popup.popup());
		civ3::ui::game_popup_destruct(popup);
	}

	void warn_of_turn_limit() const {
		const int32_t limit = game.turn_limit();
		if (turn_limit_warned().get() || game.turn() != limit - warning_turns) return;
		civ3::temp_str().bytes()[0] = 0;
		civ3::storage_t<civ3::Date> date_storage{};
		const civ3::Date date = civ3::local_view<civ3::Date>(date_storage);
		civ3::engine::dataio_construct(date.as<civ3::DataIO>());
		date.io().vtable() = CIV3_VTABLE(date_vtable);
		civ3::date::construct(date);
		civ3::date::set_turn(date, limit);
		civ3::game::date_format(civ3::temp_str().ptr(), date);
		civ3::engine::text_param_string(0, civ3::temp_str().ptr(), static_cast<int32_t>(none), static_cast<int32_t>(none));
		const uint32_t flags = civ3::net::is_multiplayer() ? civ3::Popup::not_now : 0u;
		set_text(form, ::source_literals::str_retire_warning.ptr(), flags);
		show(form);
		turn_limit_warned() = 1;
		civ3::engine::dataio_destruct(date.as<civ3::DataIO>());
	}

	bool score() const {
		if (game.turn() != game.turn_limit()) {
			if (!civ3::net::is_multiplayer() || game.time_limit() == 0) return false;
			const civ3::MpObject mp = civ3::the_mp_object();
			Field<int32_t> clock = mp.clock();
			Field<uint32_t> last = mp.clock_started();
			if (last.get() != 0) {
				if (!mp.paused()) {
					const uint32_t now = platform::timer::milliseconds();
					clock += static_cast<int32_t>(now - last.get());
				}
				last = platform::timer::milliseconds();
			}
			if (static_cast<uint32_t>(clock) < game.time_limit()) return false;
		}
		if (civ3::net::is_multiplayer() && !civ3::the_mp_object().end_requested()) {
			if (civ3::net::is_multiplayer()) civ3::net::request_end(civ3::the_mp_object());
			return false;
		}
		float best = 0.0f;
		int32_t by_score = 0, by_points = 0, most = 0;
		uint32_t tied = 0;
		if (alliances) {
			AllianceSums s;
			const bool points = (game.flags() & point_games) != 0;
			for (int32_t p = 1; p < player_count; ++p) {
				const Player pl = civ3::player(p);
				if (!civ3::game::player_in_game(pl.id())) continue;
				const int32_t a = alliance(pl);
				if (!a) continue;
				s.sum[a] = points ? s.sum[a] + pl.victory_points()[0] : add_score(s.sum[a], pl);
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
			const Player pl = civ3::player(p);
			if (allied(alliances, pl) || !civ3::game::player_in_game(pl.id())) continue;
			if (const float sc = pl.score(); static_cast<double>(sc) > best) {
				by_score = p;
				best = sc;
			}
			const int32_t vp = pl.victory_points()[0];
			if (most > 0 && vp == most) {
				tied |= 1u << static_cast<uint32_t>(p);
			} else if (vp > most) {
				most = vp;
				by_points = p;
				tied = 1u << static_cast<uint32_t>(p);
			}
		}
		game.end_kind() = Game::end_score;
		if (most <= 0) {
			game.winner() = by_score;
		} else if (!(tied & (tied - 1))) {
			game.winner() = by_points;
		} else {
			int32_t winner = 0;
			double best_tied = 0.0;
			for (int32_t p = 1; p < player_count; ++p) {
				const Player pl = civ3::player(p);
				if (!civ3::game::player_in_game(pl.id()) || !(tied & (1u << static_cast<uint32_t>(p)))) continue;
				const double s = static_cast<double>(pl.score().get());
				if (!(best_tied < s)) continue;
				best_tied = s;
				winner = p;
			}
			game.winner() = winner;
		}
		return true;
	}
};

} // namespace

namespace civ3::victory {

bool check(bool from_network) {
	const Game game = the_game();
	const bool network_game = civ3::net::is_multiplayer();
	if (civ3::net::is_multiplayer() && civ3::the_mp_object().unknown_213f() && !from_network) return false;
	const civ3::Popup form(civ3::ui::get_popup_form());
	if (civ3::quit_game() != 0) return true;
	if (game.end_kind() != Game::end_none) return false;

	// Oversized buffer matches original layout where territory byte indexes land[0..255].
	int32_t counts[0x40 + 0x100] = {};
	int32_t* const people = counts;
	int32_t* const land = counts + 0x40;
	int32_t total_land = 0, total_people = 0;
	const Map map = the_map();
	for (int32_t i = 0; i < int32_t{map.tile_count()}; ++i) {
		const Tile t = map::tile(map, i);
		if (static_cast<uint8_t>(t.is_water()) && static_cast<int32_t>(t.terrain_type()) != lake)
			continue;
		++land[static_cast<uint32_t>(t.get_territory()) & 0xFF];
		++total_land;
	}
	const IdList cities = the_city_list();
	for (int32_t id = 0; id <= cities.last(); ++id) {
		const City city(cities.object(id).as<City>());
		if (!city) continue;
		const int32_t citizens = city.population().size();
		people[city.owner()] = people[city.owner()] + citizens;
		total_people = total_people + citizens;
	}
	const bool alliances = biq::game_setup::has_alliances(civ3::the_scenario().game_setup()) &&
	                       civ3::the_scenario().game_setup().alliance_victory_type() != 0;
	const Check k{game, alliances, land, people, total_land, total_people, form};

	if ((game.flags() & point_games) && k.open()) k.victory_points();
	if ((game.flags() & allows_conquest) && k.open()) k.conquest();
	if ((game.flags() & allows_space_race) && k.open()) k.space_race();
	if ((game.flags() & allows_wonders) && k.open()) k.wonders();
	if ((game.flags() & allows_domination) && k.open()) k.domination();
	if ((game.flags() & allows_culture) && k.open()) k.culture();
	if ((game.flags() & allows_diplomatic) && !(civ3::net::is_multiplayer() && civ3::the_mp_object().unknown_213f()) && k.open())
		k.united_nations();
	if (k.open()) {
		k.warn_of_turn_limit();
		if (k.open() && !k.score()) return false;
	}
	if (k.open()) return false;

	const int32_t kind = game.end_kind();
	if (kind == Game::end_space_race && game.winner() == civ3::ui::screen_player().get() && !civ3::net::is_multiplayer()) {
		civ3::ui::spaceship_screen_update(civ3::net::screens::spaceship_screen(), true);
		civ3::main_screen::victory_movie(civ3::the_main_screen(), 1);
	}
	if (civ3::net::is_multiplayer()) civ3::net::close();
	end(int32_t{game.end_kind()}, int32_t{game.winner()});
	turn_limit_warned() = 0;
	if (civ3::net::is_multiplayer() || network_game) {
		civ3::net::net_globals::back_to_menu() = 1;
		civ3::quit_game() = 1;
		return true;
	}
	civ3::storage_t<civ3::GamePopup> popup_storage{};
	const GamePopup popup = civ3::local_view<civ3::GamePopup>(popup_storage);
	const bool over = ask_game_over(popup);
	civ3::ui::game_popup_destruct(popup);
	return over;
}

void hotseat_vote(int32_t player) {
	const Game game = the_game();
	civ3::storage_t<civ3::GamePopup> popup_storage{};
	const civ3::GamePopup popup = civ3::local_view<civ3::GamePopup>(popup_storage);
	civ3::ui::construct_game_popup(popup);
	if (!civ3::game::player_is_human(civ3::player(player).id()) || !game.un_accepted() || !game.is_offline_mp() || game.un_voted()[player]) {
		destroy_popup(popup);
		return;
	}
	const int32_t screen = civ3::ui::screen_player().get();
	for (int32_t q = 1; q < player_count; ++q) {
		if (!civ3::game::player_in_game(civ3::player(q).id()) || q != screen) continue;
		popup_player_list() = 6;
		civ3::ui::popup_form_set_text(popup.popup(), civ3::script_path().ptr(), ::civ3::source_literals::str_diplo_victory_vote.ptr(), static_cast<int32_t>(none), nullptr, 0, nullptr);
		add_ballot(popup.popup(), game.un_candidates().ptr());
		const int32_t before = game.un_votes()[q];
		const int32_t choice = show(popup.popup());
		popup_player_list() = 0;
		game.un_votes()[q] = choice + before;
		game.un_voted()[civ3::ui::screen_player().get()] = 1;
	}

	civ3::storage_t<uint8_t[Player::count]> candidates_storage{};
	const Array<Field<uint8_t>, Player::count> candidates = civ3::local_view<uint8_t[Player::count]>(candidates_storage);
	civ3::storage_t<int32_t[Player::count]> votes_storage{};
	const Array<Field<int32_t>, Player::count> votes = civ3::local_view<int32_t[Player::count]>(votes_storage);
	for (uint32_t k = 0; k < Player::count; ++k) {
		candidates[k] = game.un_candidates()[k];
		votes[k] = game.un_votes()[k].get();
	}
	int32_t voted = 0, people = 0;
	for (uint32_t k = 0; k < Player::count; ++k) {
		if (game.un_voted()[k]) ++voted;
		const int32_t id = civ3::player(k).id();
		if (civ3::game::player_in_game(id) && civ3::game::player_is_human(id)) ++people;
	}
	if (voted >= people) {
		for (int32_t q = 1; q < player_count; ++q) {
			const Player pl = civ3::player(q);
			if (civ3::game::player_in_game(pl.id()) && !civ3::game::player_is_human(pl.id())) vote(pl, candidates.ptr(), votes.ptr());
		}
		show_results(popup.popup(), votes.ptr());
		count_votes(candidates.ptr(), votes.ptr());
		if (game.end_kind() == Game::end_none) tell_no_winner(popup.popup());
		if (game.end_kind() != Game::end_none) {
			end(int32_t{game.end_kind()}, int32_t{game.winner()});
			civ3::storage_t<civ3::GamePopup> end_popup_storage{};
			const GamePopup end_popup = civ3::local_view<civ3::GamePopup>(end_popup_storage);
			ask_game_over(end_popup);
			civ3::ui::game_popup_destruct(end_popup);
		}
	}
	civ3::ui::game_popup_destruct(popup);
}

bool accepts_election(Player p) {
	int32_t friends = 1;
	for (int32_t q = 1; q < player_count; ++q) {
		const Player other = civ3::player(q);
		if (!civ3::game::player_in_game(other.id()) || q == p.id()) continue;
		if (players::mood_toward(other, p.id(), 1) == 0) ++friends;
	}
	return friends > majority(the_game().player_bits());
}

void vote(Player p, gaddr<uint8_t> candidates, gaddr<int32_t> votes) {
	int32_t lowest = 0, choice = 0;
	for (int32_t q = 1; q < player_count; ++q) {
		if (!civ3::game::player_in_game(civ3::player(q).id()) || !Bytes(candidates).at<uint8_t>(static_cast<uint32_t>(q)).get()) continue;
		if (q == p.id()) {
			Bytes(votes).at<int32_t>(4 * static_cast<uint32_t>(p.id())) = q;
			return;
		}
		const int32_t attitude = static_cast<int32_t>(p.attitude_toward(q, true));
		if (attitude < lowest) {
			lowest = attitude;
			choice = q;
		}
	}
	Bytes(votes).at<int32_t>(4 * static_cast<uint32_t>(p.id())) = choice;
}

} // namespace civ3::victory
