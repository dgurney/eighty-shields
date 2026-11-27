// A player's research (civ3/include/civ3/game/player.h): the science of its
// cities, a tech's cost and the turns to it, whether it may research a tech,
// the research of a turn and the Great Library's techs.
//
// The original reads other players' fields at addresses of their own (the
// players_ globals) where it indexes them by a player, and through the
// player's address where it has one; the hand-written code does the same,
// as the tester keeps the two apart.

#include "civ3/engine/flc.h"
#include "civ3/ui/civilopedia_records.h"
#include "civ3/engine/files.h"
#include "civ3/engine/native/snippets.h"
#include "civ3/engine/native/text_fields.h"
#include "civ3/engine/native/sprites.h"
#include "civ3/ui/native/picker.h"
#include "civ3/ui/scroll_bar.h"
#include "civ3/ui/main_screen.h"
#include "civ3/source_literals.h"
#include "civ3/net/multiplayer.h"
#include "civ3/game/biq/government.h"
#include "civ3/game/native/audio_policy.h"
#include "civ3/ui/advisors_form.h"
#include "civ3/ui/civilopedia.h"
#include "civ3/ui/context_menu.h"
#include "civ3/guest/bytes.h"
#include "civ3/guest/frame.h"
#include "civ3/guest/override.h"
#include "civ3/engine/snippets.h"
#include "civ3/game/unit_state.h"
#include "civ3/net/layer_globals.h"
#include "civ3/ui/native/choice_grid.h"
#include <bit>

#include "civ3/crt/runtime.h"
#include "civ3/crt/strings.h"
#include "civ3/game/biq/civilization.h"
#include "civ3/game/biq/difficulty.h"
#include "civ3/game/biq/game_rules.h"
#include "civ3/game/biq/tech.h"
#include "civ3/game/biq/world_size.h"
#include "civ3/game/city.h"
#include "civ3/game/constants.h"
#include "civ3/game/game.h"
#include "civ3/game/labels.h"
#include "civ3/game/player.h"
#include "civ3/game/scenario.h"
#include "civ3/net/senders.h"
#include "civ3/ui/popup.h"

namespace {
namespace source_literals {

CIV3_STRING(str_tech_acquired_one_source, "TECH_ACQUIRED_ONE_SOURCE");
CIV3_STRING(str_tech_acquired_two_sources, "TECH_ACQUIRED_TWO_SOURCES");
CIV3_STRING(str_tech_advanced, "TECH_ADVANCED");
CIV3_STRING(str_tech_first, "TECH_FIRST");

} // namespace source_literals
} // namespace


namespace {

using civ3::City;
using civ3::Field;
using civ3::Player;
using rc::Cpu;

// The commerce of a city's science (city.h's net_commerce).
constexpr uint32_t science_kind = 1;
// The difficulty's cost factor of a person's, and the most that counts.
constexpr int32_t person_factor = 10, most_factor = 10;
// Game::flags' accelerated production, which halves the cost factor.
constexpr uint32_t accelerated = 0x200;
// The turns to a tech without science.
constexpr int32_t never = 9999;
// The Great Library's wonder flag (BLDG wonder_flags), and the players
// that must know a tech for it to give it.
constexpr uint32_t great_library = 2;
constexpr int32_t library_knowers = 2;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t plus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) + u32(b)); }
int32_t minus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) - u32(b)); }
int32_t times(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) * u32(b)); }
int32_t quotient(Cpu& c, int32_t a, int32_t b, const char* fn) {
	if (b == 0 || (a == INT32_MIN && b == -1)) civ3::divide_error(c, fn);
	return a / b;
}
uint32_t bit(int32_t id) { return 1u << (u32(id) & 31); }

bool human(const Cpu& c, const Player& p) { return (civ3::the_game(c).human_players() & bit(p.id())) != 0; }
bool multiplayer(Cpu& c) { return static_cast<uint8_t>(civ3::direct<civ3::net::is_multiplayer>(c)) != 0; }

int32_t tech_count(const Cpu& c) { return civ3::the_scenario(c).tech_count(); }
civ3::biq::Tech tech(const Cpu& c, int32_t t) { return civ3::the_scenario(c).techs()[u32(t)]; }
// Whether the players of `mask` know a tech, by the game's masks, which
// nothing checks the index of.
bool known_by(const Cpu& c, int32_t t, uint32_t mask) {
	return (static_cast<uint32_t>(civ3::the_game(c).per_tech_1()[u32(t)].get()) & mask) != 0;
}
civ3::biq::Difficulty game_difficulty(const Cpu& c) {
	return civ3::the_scenario(c).difficulties()[u32(civ3::the_game(c).difficulty())];
}
civ3::biq::Rules rules(const Cpu& c) { return civ3::the_scenario(c).rules(); }

City city_at(const Cpu& c, int32_t i) { return civ3::find_city(civ3::the_city_list(c), i); }
bool owns(const Player& p, const City& city) { return city && int32_t{city.owner()} == p.id(); }

// The cost factor of the game's difficulty, a person's (or `full`'s) 10,
// halved under accelerated production, from 1 to 10.
int32_t cost_factor(const Cpu& c, const Player& p, bool full) {
	int32_t f = human(c, p) || full ? person_factor : int32_t{game_difficulty(c).cost_factor()};
	if (civ3::the_game(c).flags() & accelerated) f /= 2;
	return f < 1 ? 1 : f > most_factor ? most_factor : f;
}

// A player's science of a turn: its cities' specialists' (called as the
// original calls it) and their science, a quarter more in a scientific age,
// truncated.
int32_t science(Cpu& c, const Player& p, bool ask_age) {
	int32_t sum = 0;
	for (int32_t i = 0; i <= civ3::the_city_list(c).last(); ++i) {
		const City city = city_at(c, i);
		if (owns(p, city))
			sum = plus(sum, civ3::direct<civ3::cities::specialist_commerce>(c,
				city, static_cast<int32_t>(science_kind), false));
	}
	sum = plus(sum, civ3::direct<civ3::players::cities_science>(c, p));
	const bool age = ask_age ? civ3::direct<civ3::players::in_science_age>(c, p)
	                         : (p.age_flags() & 1) && civ3::the_game(c).turn() <= p.science_age_end();
	if (age) sum = civ3::ftol(static_cast<double>(sum) * static_cast<double>(civ3::float_1_25.get()));
	return sum;
}

// A player's name in a city of the Great Library's: its own noun, else its
// civilization's.
civ3::gaddr<const char> noun(Cpu& c, int32_t q) {
	const Player p = civ3::player(c, u32(q));
	if (p.custom_noun().bytes()[0]) return p.custom_noun().ptr();
	return civ3::the_scenario(c).civilizations()[u32(p.race())].get_noun(c);
}
void copy_string(Cpu& c, civ3::gaddr<char> to, civ3::gaddr<const char> from) {
	civ3::Bytes(c, to).strcpy(civ3::Bytes(c, from));
}

// The research goals (player.h's Ring): the index of an item, C's
// remainder of 256, so before the items for a negative start.
Field<int32_t> ring_item(const Player& p, int32_t i) { return p.research_goals().items()[u32(i % 256)]; }
int32_t front(const Player& p) { return ring_item(p, p.research_goals().start()); }
void pop_front(const Player& p) {
	const civ3::Ring r = p.research_goals();
	r.count() = r.count() - 1;
	r.start() = (r.start() + 1) % 256;
	r.changed() = 1;
}
void push_back(const Player& p, int32_t t) {
	const civ3::Ring r = p.research_goals();
	ring_item(p, plus(r.start(), r.count())) = t;
	r.changed() = 1;
	r.count() = r.count() + 1;
}
// The goal alone where it is another than the first, else as it is; the
// first set where there is none.
void set_goal(const Player& p, int32_t t) {
	const civ3::Ring r = p.research_goals();
	if (r.count() != 0) {
		if (t == front(p)) return;
		r.start() = 0;
		r.count() = 0;
		r.items()[0] = t;
	} else {
		ring_item(p, r.start()) = t;
	}
	r.changed() = 1;
	r.count() = r.count() + 1;
}

// Whether it could research a tech now: one it lacks, below the count, of
// its era or before, whose prerequisites it knows (has_tech's, which knows
// -1). Asked from `depth` below the entry esp, below choose_research's
// frame objects.
bool researchable(Cpu& c, uint32_t depth, const Player& p, int32_t t) {
	if (civ3::direct_at<civ3::players::has_tech>(c, depth, p, t) || t >= tech_count(c)) return false;
	const int32_t era = tech(c, t).era();
	if (era > p.era() || era == -1) return false;
	for (uint32_t k = 0; k < 4; ++k)
		if (!civ3::direct_at<civ3::players::has_tech>(c, depth, p, tech(c, t).prerequisites()[k])) return false;
	return true;
}
// The goals that it can no longer research, dropped from the front.
void drop_spent_goals(Cpu& c, uint32_t depth, const Player& p) {
	while (p.research_goals().count() != 0 && !researchable(c, depth, p, front(p))) pop_front(p);
}

// The C runtime's strcat onto the game's temporary string, which the
// original inlines.
void append(Cpu& c, civ3::gaddr<const char> from) {
	civ3::bytes_of(civ3::temp_str(c)).strcat(civ3::Bytes(c, from));
}

} // namespace

namespace civ3::players {

// The original leaves the player in ecx, which a caller reads.
int32_t cities_science(rc::Cpu& c, Player p) {
	int32_t sum = 0;
	for (int32_t i = 0; i <= the_city_list(c).last(); ++i)
		if (const City city = city_at(c, i); owns(p, city)) sum = plus(sum, int32_t{city.yields()[City::science]});
	return sum;
}

bool in_science_age(rc::Cpu& c, Player p) {
	return (p.age_flags() & 1) && the_game(c).turn() <= p.science_age_end();
}

// The future tech's cost is the RULE's; a tech's is its own, times the
// share of the players in the game it has contact with that do not know it
// ((7n - 7) / 4 of n players). Then the world size's tech rate over ten
// times the difficulty's factor (at most 10), at least 1.
int32_t tech_cost(rc::Cpu& c, Player p, int32_t t, bool full) {
	const int32_t count = tech_count(c);
	int32_t base;
	if (t == count) {
		base = times(rules(c).future_tech_cost(), cost_factor(c, p, full));
	} else {
		const int32_t raw = times(tech(c, t).cost(), cost_factor(c, p, full));
		int32_t knowers = 0;
		for (int32_t q = 1; q < int32_t{Player::count}; ++q) {
			const uint32_t b = bit(player(c, u32(q)).id());
			if ((the_game(c).player_bits() & b) && (p.contact()[u32(q)] & Player::has_contact) &&
			    (t == -1 || (t != count && known_by(c, t, b))))
				++knowers;
		}
		const int32_t share = (std::popcount(uint32_t{the_game(c).player_bits()}) * 7 - 7) / 4;
		base = quotient(c, times(minus(share, knowers), raw), share, "player_tech_cost");
	}
	const int32_t size = the_map(c).world().world_size();
	const int32_t rate = civ3::the_scenario(c).world_sizes()[u32(size)].tech_rate();
	int32_t factor = game_difficulty(c).cost_factor();
	if (factor > most_factor) factor = most_factor;
	const int32_t cost = quotient(c, times(rate, base), times(factor, 10), "player_tech_cost");
	return cost <= 1 ? 1 : cost;
}

// The cost held between the RULE's least and most turns of research times
// the science of a turn; for the tech it researches, the bulbs it has plus
// what is left, between the turns left to the least and to the most.
int32_t research_cost(rc::Cpu& c, Player p, int32_t t, bool full) {
	if (t == -1) return 0;
	const int32_t base = direct<tech_cost>(c, p, t, full);
	const int32_t sci = science(c, p, true);
	const int32_t most = rules(c).max_research_turns(), least = rules(c).min_research_turns();
	if (t == p.research()) {
		const int32_t to_most = std::max(minus(most, p.research_turns()), 0);
		if (sci == 0) return plus(p.research_bulbs(), to_most);
		const int32_t to_least = std::max(minus(least, p.research_turns()), 0);
		const int32_t hi = times(to_most, sci), lo = times(to_least, sci);
		const int32_t left = std::max(minus(base, p.research_bulbs()), 0);
		const int32_t r = hi < lo || left < lo ? lo : left > hi ? hi : left;
		return plus(r, p.research_bulbs());
	}
	const int32_t lo = sci == 0 ? least : times(least, sci), hi = sci == 0 ? most : times(most, sci);
	if (hi < lo || base < lo) return lo;
	return base > hi ? hi : base;
}

int32_t research_income(rc::Cpu& c, Player p) {
	int32_t sci = 0;
	for (int32_t i = 0; i <= the_city_list(c).last(); ++i) {
		const City city = city_at(c, i);
		if (owns(p, city))
			sci = plus(sci, civ3::direct<civ3::cities::specialist_commerce>(c,
				city, static_cast<int32_t>(science_kind), false));
	}
	sci = plus(sci, direct<cities_science>(c, p));
	if ((p.age_flags() & 1) && the_game(c).turn() <= p.science_age_end())
		sci = civ3::ftol(static_cast<double>(sci) * static_cast<double>(civ3::float_1_25.get()));
	return sci;
}

// The turns of research to a tech at its science (`left`: less the bulbs
// it has, for the tech it researches), at least 1; 9999 without science.
int32_t research_turns(rc::Cpu& c, Player p, int32_t t, bool left) {
	if (t == -1) return 0;
	const int32_t sci = direct<research_income>(c, p);
	if (sci == 0) return never;
	int32_t cost = direct<research_cost>(c, p, t, false);
	if (left && p.research() == t) cost = minus(cost, p.research_bulbs());
	if (cost <= 0) return 1;
	int32_t turns = quotient(c, cost, sci, "player_research_turns");
	if (times(sci, turns) < cost) ++turns;
	return turns < 1 ? 1 : turns;
}

// A tech it lacks, below the tech count, of its era or before, whose
// prerequisites it knows (or that have none).
bool can_research(rc::Cpu& c, Player p, int32_t t) {
	const int32_t count = tech_count(c);
	if (t == -1 || (t != count && known_by(c, t, bit(p.id()))) || t >= count) return false;
	const biq::Tech record = tech(c, t);
	if (record.era() > p.era() || record.era() == -1) return false;
	for (uint32_t k = 0; k < 4; ++k) {
		const int32_t pre = record.prerequisites()[k];
		if (pre != -1 && (pre == count || !known_by(c, pre, bit(p.id())))) return false;
	}
	return true;
}

// With science, a turn more of research, and the tech once its bulbs reach
// the cost (an AI without research chooses one first). Then the Great
// Library's techs, and a new research where it has bulbs and none.
void advance_research(rc::Cpu& c, Player p) {
	if (p.city_count() == 0) return;
	if (p.research() != -1 && science(c, p, false) > 0) {
		const int32_t bulbs = p.research_bulbs();
		p.research_turns() = p.research_turns() + 1;
		if (bulbs >= direct<research_cost>(c, p, p.research(), false)) {
			int32_t t = p.research();
			if (t == -1) t = static_cast<int32_t>(p.choose_research(c, 1));
			if (t != -1) {
				if (multiplayer(c))
					direct<net::unlock_technology>(c, the_mp_object(c), p.id(), t, 1, 1, 1);
				else
					direct<unlock_technology>(c, p, t, 1, 1, 1);
			}
		}
	}
	direct<update_great_library>(c, p);
	if (p.research_bulbs() < 0 || p.research() != -1) return;
	const int32_t next = direct<choose_research>(c, p, 0);
	if (next != p.research()) {
		p.research() = next;
		p.research_bulbs() = 0;
		p.research_turns() = 0;
	}
	if (multiplayer(c) && p.id() == civ3::the_main_screen(c).screen_player())
		direct<net::send_research>(c, the_mp_object(c), p.research());
}

// With the Great Library, each tech of its era or before that it lacks and
// could research, which two players in the game that have contact with it
// know, is given to it; for the tech it researches, it notes the first and
// last of them.
void update_great_library(rc::Cpu& c, Player p) {
	if (direct<count_wonders_with_flag>(c, p, great_library, City{c, 0}) <= 0) return;
	for (int32_t t = 0; t < tech_count(c); ++t) {
		if (direct<has_tech>(c, p, t) || t >= tech_count(c)) continue;
		const biq::Tech record = tech(c, t);
		if (record.era() > p.era() || record.era() == -1) continue;
		bool ready = true;
		for (uint32_t k = 0; k < 4 && ready; ++k)
			ready = direct<has_tech>(c, p, tech(c, t).prerequisites()[k]);
		if (!ready) continue;
		int32_t first = -1, last = -1, knowers = 0;
		for (int32_t q = 1; q < int32_t{Player::count}; ++q) {
			const uint32_t b = bit(player(c, u32(q)).id());
			if (!(the_game(c).player_bits() & b) ||
			    !(player(c, u32(q)).contact()[u32(p.id())] & Player::has_contact))
				continue;
			if (t != -1 && (t == tech_count(c) || !known_by(c, t, b))) continue;
			if (first == -1) first = q;
			else last = q;
			++knowers;
		}
		if (knowers < library_knowers) continue;
		if (p.research() == t) {
			p.tech_acquired_pending() = 1;
			copy_string(c, p.tech_acquired_first_source().ptr(), noun(c, first));
			copy_string(c, p.tech_acquired_second_source().ptr(), noun(c, last));
			p.acquired_tech() = t;
		}
		if (multiplayer(c))
			direct<net::unlock_technology>(c, the_mp_object(c), p.id(), t, 0, p.research() == t ? 1u : 0u, 1);
		else
			direct<unlock_technology>(c, p, t, 0, p.research() == t ? 1u : 0u, 1);
	}
}

// The objects of its frame whose addresses it passes, below the entry esp:
// a popup's (constructed by context_menu_construct), a picture popup's
// (popup_13a8's) and the list of techs, at the original's places. The calls
// are below them, below a frame 4 bytes smaller than the original's, and a
// person's popup is built with a register saved 4 bytes further down.
constexpr uint32_t frame_depth = 0x5718, popup_depth = frame_depth + 4;

// The list's selected item, and the turns' number as _itoa writes it.

// Its civilopedia link's kind of a tech, and the Science Advisor.
constexpr uint32_t link_tech = 6, science_advisor = 5;

// The next research. An AI, a player of a network game, or any while
// 0x00a588a7 is set takes the first goal it can still research, or the
// one its slot 0x58 chooses, made the goal. A person chooses on the
// popup of the techs it can research, which opens on its goal or the
// suggestion (player_suggest_research), with its turns to each, after the
// goal it reached (`goal_reached`: popped from the goals) or the Great
// Library's gift; none to choose among makes the future tech the goal.
// The objects of the frame are constructed and destroyed whatever the
// branch.
int32_t choose_research(rc::Cpu& c, Player p, uint32_t goal_reached_arg) {
	const bool goal_reached = static_cast<uint8_t>(goal_reached_arg) != 0;

	const uint32_t depth = frame_depth;
	civ3::storage_t<ContextMenu> research_popup_storage{};
	const ContextMenu research_popup = civ3::local_view<ContextMenu>(research_popup_storage);
	civ3::storage_t<Sprite> picture_storage{};
	const Sprite picture = civ3::local_view<Sprite>(picture_storage);
	civ3::storage_t<Picker> list_storage{};
	const Picker list = civ3::local_view<Picker>(list_storage);
	civ3::storage_t<char[16]> turns_text_storage{};
	const Bytes turns_text = civ3::bytes_of(civ3::local_view<char[16]>(turns_text_storage));
	civ3::direct_at<civ3::ui::context_menu_construct>(c, depth, research_popup);
	civ3::direct_at<civ3::engine::sprite_construct>(c, depth, picture);
	civ3::direct_at<civ3::ui::picker_construct>(c, depth, list);
	// The game's popup, where the person chose on it.
	Popup shown_on = Popup::none(c);
	list.vtable() = CIV3_VTABLE(picker_vtable);
	const auto multiplayer_at = [&] { return static_cast<uint8_t>(civ3::direct_at<civ3::net::is_multiplayer>(c,
		depth)) != 0; };
	const auto text_param = [&](uint32_t i, gaddr<char> text) { civ3::direct_at<civ3::engine::text_param_string>(c,
		depth, i, text, -1, -1); };
	if (human(c, p) && net::net_globals::diplomacy_form_is_open(c) == 0 && !multiplayer_at()) {
		const Popup popup{c, civ3::direct_at<civ3::ui::get_popup_form>(c, depth)};
		shown_on = popup;
		int32_t reached = 0;
		if (goal_reached) {
			reached = p.research_goals().items()[u32(p.research_goals().start())];
			p.research_goals().count() = p.research_goals().count() - 1;
			p.research_goals().start() = (p.research_goals().start() + 1) % 256;
			p.research_goals().changed() = 1;
			civ3::direct_at<civ3::game::advisor_close>(c, depth);
		}
		const int32_t gender = p.custom_leader_name().bytes()[0].get()
		                           ? p.custom_gender().get()
		                           : int32_t{civ3::the_scenario(c).civilizations()[u32(p.race())].leader_gender()};
		text_param(0, civ3::direct_at<civ3::biq::government::leader_title>(c, depth, leader_titles(c).ptr(),
			p.government(), gender));
		text_param(1, civ3::direct_at<civ3::biq::researcher_name>(c, depth, the_scenario(c),
			u32(p.era())));
		civ3::direct_at<civ3::ui::context_menu_create>(c, depth, research_popup, nullptr);
		drop_spent_goals(c, depth, p);
		const uint32_t depth = popup_depth;
		const auto link = [&](int32_t t) { return static_cast<uint32_t>(civ3::direct_at<civ3::ui::civilopedia_link>(c, depth,
			civ3::the_civilopedia(c), t, static_cast<int32_t>(link_tech))); };
		const auto text_param = [&](uint32_t i, gaddr<char> text) { civ3::direct_at<civ3::engine::text_param_string>(c,
			depth, i, text, -1, -1); };
		const auto multiplayer_at = [&] { return static_cast<uint8_t>(civ3::direct_at<civ3::net::is_multiplayer>(c,
			depth)) != 0; };
		const int32_t chosen = p.research_goals().count() != 0
		                           ? front(p)
		                           : civ3::direct_at<civ3::players::suggest_research>(c, depth,
									player(c, u32(p.id())), 0);
		if (chosen == tech_count(c) || chosen == -1) {
			push_back(p, tech_count(c));
			// The first text parameter's list, which the choice's popup may name, dropped.
			snippet_state::lists(c)[0].picker() = nullptr;
		} else {
			// A line of the list: the tech's name and its turns.
			const auto line = [&](int32_t t) {
				civ3::temp_str(c).bytes()[0] = 0;
				append(c, tech(c, t).name().ptr());
				append(c, ::civ3::source_literals::str_space.ptr());
				append(c, ::civ3::source_literals::str_open_paren.ptr());
				const int32_t turns = direct_at<research_turns>(c, depth, p, t, true);
				if (turns == never) {
					append(c, ::civ3::source_literals::str_dash_dash.ptr());
				} else {
					civ3::crt::write_decimal(c, turns_text.ptr().as<char>(), turns);
					append(c, turns_text.ptr<const char>());
				}
				append(c, ::civ3::source_literals::str_space.ptr());
				append(c, civ3::direct_at<civ3::engine::text_buffer_check_ptr>(c, depth,
					the_text_buffer(c),
					text_labels(c)[(turns == 1 ? labels::turn : labels::turns) / ::civ3::labels::original_pointer_size].get()));
				append(c, ::civ3::source_literals::str_close_paren.ptr());
			};
			line(chosen);
			direct_at<ui::picker_set_parent>(c, depth, list, the_main_screen(c).as<civ3::Window>().ptr());
			direct_at<ui::picker_add>(c, depth, list, temp_str(c).ptr(), static_cast<int32_t>(link(chosen)));
			civ3::direct_at<civ3::ui::picker_select>(c, depth, list,
				static_cast<int32_t>(link(chosen)));
			civ3::direct_at<civ3::ui::scroll_bar_defaults_small>(c, depth);
			civ3::direct_at<civ3::engine::text_param_list>(c, depth, 0, list.ptr(), static_cast<int32_t>(link(chosen)));
			for (int32_t t = 0; t < tech_count(c); ++t) {
				if (t == chosen || !researchable(c, depth, p, t)) continue;
				line(t);
				direct_at<ui::picker_add>(c, depth, list, temp_str(c).ptr(), static_cast<int32_t>(link(t)));
			}
			// The popup's text, and its picture of a tech.
			const auto show_picture = [&](int32_t t) {
				civ3::direct_at<civ3::ui::tech_picture>(c, depth, the_tech_tree(c), t, picture);
				if (popup.picture_grid().pictures().count() == 0) popup.unknown_13d8() = picture;
				else popup.unknown_13d8() = nullptr;
				direct_at<ui::popup_picture_set>(c, depth, popup.picture_grid(), picture.ptr(), nullptr, t);
			};
			const auto popup_text = [&](gaddr<const char> key) {
				civ3::direct_at<civ3::ui::scroll_bar_defaults_large>(c, depth);
				popup.set_script_text_at(c, depth, civ3::script_path(c).ptr(), key, static_cast<int32_t>(~0u), 0, 0, 0);
			};
			if (goal_reached) {
				civ3::direct_at<civ3::engine::text_param_link>(c, depth, 0, tech(c, reached).name().ptr(),
					static_cast<int32_t>(link(reached)));
				popup_text(::source_literals::str_tech_advanced.ptr());
				show_picture(reached);
			} else if (p.tech_acquired_pending()) {
				const gaddr<char> first = p.tech_acquired_first_source().ptr();
				const gaddr<char> second = p.tech_acquired_second_source().ptr();
				const int32_t gift = p.acquired_tech();
				civ3::direct_at<civ3::ui::scroll_bar_defaults_large>(c, depth);
				text_param(2, first);
				if (p.tech_acquired_second_source().bytes()[0]) {
					text_param(3, second);
					text_param(4, tech(c, gift).name().ptr());
					popup.set_script_text_at(c, depth, script_path(c).ptr(), ::source_literals::str_tech_acquired_two_sources.ptr(), -1, 0, 0, 0);
				} else {
					text_param(3, tech(c, gift).name().ptr());
					popup.set_script_text_at(c, depth, script_path(c).ptr(), ::source_literals::str_tech_acquired_one_source.ptr(), -1, 0, 0, 0);
				}
				show_picture(p.acquired_tech());
				p.tech_acquired_pending() = 0;
				p.tech_acquired_first_source().bytes()[0] = 0;
				p.tech_acquired_second_source().bytes()[0] = 0;
				p.acquired_tech() = -1;
			} else {
				popup_text(::source_literals::str_tech_first.ptr());
			}
			// The choice, until it is one: a network game's at once; the
			// first choice, else the Science Advisor, where the goal set
			// from the list's choice is the one to research.
			int32_t t;
			do {
				const auto selected = [&] {
					return civ3::direct_at<civ3::ui::civilopedia_link_record>(c, depth,
						civ3::the_civilopedia(c),
						list.chosen());
				};
				if (multiplayer_at()) {
					t = selected();
				} else if (civ3::direct_at<civ3::ui::popup_show>(c, depth,
					popup, 0, 0) == 0) {
					t = selected();
				} else {
					set_goal(p, selected());
					civ3::direct_at<civ3::ui::advisors_open>(c, depth, civ3::the_advisors(c),
						static_cast<int32_t>(science_advisor));
					t = front(p);
				}
			} while (t == -1);
			set_goal(p, t);
			// The first text parameter's list, which the choice's popup may name, dropped.
			snippet_state::lists(c)[0].picker() = nullptr;
		}
	} else {
		drop_spent_goals(c, depth, p);
		if (p.research_goals().count() == 0)
			push_back(p, static_cast<int32_t>(p.choose_research_at(c, depth, 1)));
	}
	const int32_t next = front(p);
	civ3::direct_at<civ3::ui::picker_destruct>(c, depth, list);
	if (shown_on) ui::popup_drop_picture(c, shown_on, picture);
	picture.vtable() = CIV3_VTABLE(sprite_vtable);
	civ3::direct_at<civ3::engine::sprite_release>(c, depth, picture);
	civ3::direct_at<civ3::ui::context_menu_destruct>(c, depth, research_popup);
	return next;
}

// The C runtime's strcat onto `to`, which the original inlines.
void append_to(Cpu& c, gaddr<char> to, gaddr<const char> from) {
	Bytes(c, to).strcat(Bytes(c, from));
}

void research_turns_text(rc::Cpu& c, Player p, gaddr<char> text, int32_t t, bool left) {
	// The turns, as research_turns gives them, which the original inlines
	// with plain arithmetic: the bulbs past the cost and the quotient's
	// product wrap.
	const auto turns_to = [&] {
		if (t == -1) return 0;
		const int32_t sci = direct<research_income>(c, p);
		if (sci == 0) return never;
		int32_t cost = direct<research_cost>(c, p, t, false);
		if (left && p.research() == t) cost = static_cast<int32_t>(u32(cost) - u32(p.research_bulbs()));
		if (cost <= 0) return 1;
		int32_t turns = cost / sci;
		if (static_cast<int32_t>(u32(turns) * u32(sci)) < cost) ++turns;
		return turns < 1 ? 1 : turns;
	};
	const int32_t turns = turns_to();
	if (turns == never) {
		append_to(c, text, ::civ3::source_literals::str_dash_dash.ptr());
	} else {
		const gaddr<char> end = text + static_cast<int32_t>(Bytes(c, text).str().size());
		civ3::crt::write_decimal(c, end.as<char>(), turns);
	}
	append_to(c, text, ::civ3::source_literals::str_space.ptr());
	append_to(c, text, civ3::direct<civ3::engine::text_buffer_check_ptr>(c,
		the_text_buffer(c),
		text_labels(c)[(turns == 1 ? labels::turn : labels::turns) / ::civ3::labels::original_pointer_size].get()));
}

void research_name(rc::Cpu& c, Player p, gaddr<char> text) {
	if (p.research() != tech_count(c)) {
		append_to(c, text, tech(c, p.research()).name().ptr());
		return;
	}
	append_to(c, text, civ3::direct<civ3::engine::text_buffer_check_ptr>(c,
		the_text_buffer(c), text_labels(c)[labels::future_tech / ::civ3::labels::original_pointer_size].get()));
	append_to(c, text, ::civ3::source_literals::str_space.ptr());
	const gaddr<char> end = text + static_cast<int32_t>(Bytes(c, text).str().size());
	civ3::crt::write_decimal(c, end.as<char>(), p.future_techs() + 1);
}

} // namespace civ3::players

CIV3_ADAPTER(player_choose_research, civ3::players::choose_research);
CIV3_ADAPTER(player_cities_science, civ3::players::cities_science);
CIV3_ADAPTER(player_in_science_age, civ3::players::in_science_age);
CIV3_ADAPTER(player_tech_cost, civ3::players::tech_cost);
CIV3_ADAPTER(player_research_cost, civ3::players::research_cost);
CIV3_ADAPTER(player_research_turns, civ3::players::research_turns);
CIV3_ADAPTER(player_research_income, civ3::players::research_income);
CIV3_ADAPTER(player_research_turns_text, civ3::players::research_turns_text);
CIV3_ADAPTER(player_research_name, civ3::players::research_name);
CIV3_ADAPTER(player_can_research, civ3::players::can_research);
CIV3_ADAPTER(player_advance_research, civ3::players::advance_research);
CIV3_ADAPTER(player_update_great_library, civ3::players::update_great_library);
