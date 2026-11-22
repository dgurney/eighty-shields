// A player's research (civ3/include/civ3/game/player.h): the science of its
// cities, a tech's cost and the turns to it, whether it may research a tech,
// the research of a turn and the Great Library's techs.
//
// The original reads other players' fields at addresses of their own (the
// players_ globals) where it indexes them by a player, and through the
// player's address where it has one; the hand-written code does the same,
// as the tester keeps the two apart.

#include <bit>

#include "civ3/crt/runtime.h"
#include "civ3/crt/strings.h"
#include "civ3/game/biq/civilization.h"
#include "civ3/game/biq/difficulty.h"
#include "civ3/game/biq/game_rules.h"
#include "civ3/game/biq/tech.h"
#include "civ3/game/biq/world_size.h"
#include "civ3/game/city.h"
#include "civ3/game/game.h"
#include "civ3/game/labels.h"
#include "civ3/game/player.h"
#include "civ3/game/scenario.h"
#include "civ3/net/senders.h"
#include "civ3/override.h"
#include "civ3/ui/popup.h"

CIV3_HAND_WRITTEN(city_specialist_commerce);
CIV3_HAND_WRITTEN(get_popup_form);
CIV3_HAND_WRITTEN(advisor_close);
CIV3_HAND_WRITTEN(government_leader_title);
CIV3_HAND_WRITTEN(text_param_string);
CIV3_HAND_WRITTEN(text_param_link);
CIV3_HAND_WRITTEN(text_buffer_check_ptr);
CIV3_HAND_WRITTEN(civilopedia_link);
CIV3_HAND_WRITTEN(civilopedia_link_record);
CIV3_HAND_WRITTEN(scenario_researcher_name);
CIV3_HAND_WRITTEN(player_suggest_research);
CIV3_HAND_WRITTEN(context_menu_construct);
CIV3_HAND_WRITTEN(context_menu_make_window);
CIV3_HAND_WRITTEN(context_menu_destruct);
CIV3_HAND_WRITTEN(sprite_construct);
CIV3_HAND_WRITTEN(sprite_release);
CIV3_HAND_WRITTEN(picker_construct);
CIV3_HAND_WRITTEN(picker_set_parent);
CIV3_HAND_WRITTEN(picker_add);
CIV3_HAND_WRITTEN(picker_select);
CIV3_HAND_WRITTEN(picker_destruct);
CIV3_HAND_WRITTEN(text_param_list);
CIV3_HAND_WRITTEN(scroll_bar_defaults_small);
CIV3_HAND_WRITTEN(scroll_bar_defaults_large);
CIV3_HAND_WRITTEN(tech_picture);
CIV3_HAND_WRITTEN(popup_picture_set);
CIV3_HAND_WRITTEN(popup_show);
CIV3_HAND_WRITTEN(advisors_open);
CIV3_HAND_WRITTEN(is_multiplayer);

namespace {

using civ3::City;
using civ3::Field;
using civ3::Player;
using rc::Cpu;

constexpr uint32_t player_size = sizeof(civ3::Player::Layout);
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
bool multiplayer(Cpu& c) { return static_cast<uint8_t>(civ3::call(c, civ3_is_multiplayer)) != 0; }
template <class T> Field<T> nth(const Cpu& c, uint32_t first, int32_t q) { return {c.mem, first + u32(q) * player_size}; }

int32_t tech_count(const Cpu& c) { return Field<int32_t>(c.mem, civ3::globals::scenario_tech_count); }
civ3::biq::Tech tech(const Cpu& c, int32_t t) { return civ3::Ptr<civ3::biq::Tech>(c.mem, civ3::globals::scenario_techs)[u32(t)]; }
// Whether the players of `mask` know a tech, by the game's masks, which
// nothing checks the index of.
bool known_by(const Cpu& c, int32_t t, uint32_t mask) {
	return (static_cast<uint32_t>(civ3::the_game(c).per_tech_1()[u32(t)].get()) & mask) != 0;
}
civ3::biq::Difficulty game_difficulty(const Cpu& c) {
	return civ3::Ptr<civ3::biq::Difficulty>(c.mem, civ3::globals::scenario_difficulties)[u32(civ3::the_game(c).difficulty())];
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

// A player's science of a turn: its cities' specialists' (recompiled, as
// the original calls it) and their science, a quarter more in a scientific
// age, as the x87 multiplies it at the guest's precision and _ftol cuts it.
int32_t science(Cpu& c, const Player& p, bool ask_age) {
	int32_t sum = 0;
	for (int32_t i = 0; i <= civ3::the_city_list(c).last(); ++i) {
		const City city = city_at(c, i);
		if (owns(p, city))
			sum = plus(sum, static_cast<int32_t>(civ3::call_method(c, civ3_city_specialist_commerce, city.addr,
			                                                       {science_kind, 0})));
	}
	sum = plus(sum, civ3::direct<civ3::players::cities_science>(c, p));
	const bool age = ask_age ? civ3::direct<civ3::players::in_science_age>(c, p)
	                         : (p.age_flags() & 1) && civ3::the_game(c).turn() <= p.science_age_end();
	if (age) {
		rc::fpush(c, static_cast<double>(sum));
		rc::farith(c, 0, rc::ldf32(c.mem, civ3::globals::float_1_25), '*', false);
		sum = static_cast<int32_t>(civ3::direct<civ3::crt::_ftol>(c));
	}
	return sum;
}

// A player's name in a city of the Great Library's: its own noun, else its
// civilization's.
uint32_t noun(Cpu& c, int32_t q) {
	const uint32_t own = civ3::globals::players + u32(q) * player_size + uint32_t{offsetof(Player::Layout, custom_noun)};
	if (rc::rd8(c.mem, own)) return own;
	const int32_t race = nth<int32_t>(c, civ3::globals::players + uint32_t{offsetof(Player::Layout, race)}, q);
	const uint32_t civ = civ3::Field<uint32_t>(c.mem, civ3::globals::scenario_civilizations) + u32(race) * 0x974;
	return civ3::call_virtual(c, civ, civ3::biq::Civilization::get_noun);
}
void copy_string(Cpu& c, uint32_t to, uint32_t from) {
	uint32_t n = 0;
	while (rc::rd8(c.mem, from + n)) ++n;
	for (uint32_t i = 0; i <= n; ++i) rc::wr8(c.mem, to + i, rc::rd8(c.mem, from + i));
}

// The research goals (player.h's Ring): the index of an item, C's
// remainder of 256, so before the items for a negative start.
uint32_t ring_item(const Player& p, int32_t i) { return p.research_goals().items().addr + 4 * u32(i % 256); }
int32_t front(const Cpu& c, const Player& p) { return Field<int32_t>(c.mem, ring_item(p, p.research_goals().start())); }
void pop_front(const Player& p) {
	const civ3::Ring r = p.research_goals();
	r.count() = r.count() - 1;
	r.start() = (r.start() + 1) % 256;
	r.changed() = 1;
}
void push_back(const Cpu& c, const Player& p, int32_t t) {
	const civ3::Ring r = p.research_goals();
	Field<int32_t>(c.mem, ring_item(p, plus(r.start(), r.count()))) = t;
	r.changed() = 1;
	r.count() = r.count() + 1;
}
// The goal alone where it is another than the first, else as it is; the
// first set where there is none.
void set_goal(const Cpu& c, const Player& p, int32_t t) {
	const civ3::Ring r = p.research_goals();
	if (r.count() != 0) {
		if (t == front(c, p)) return;
		r.start() = 0;
		r.count() = 0;
		r.items()[0] = t;
	} else {
		Field<int32_t>(c.mem, ring_item(p, r.start())) = t;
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
	while (p.research_goals().count() != 0 && !researchable(c, depth, p, front(c, p))) pop_front(p);
}

// The C runtime's strcat onto the game's temporary string, which the
// original inlines.
void append(Cpu& c, uint32_t from) {
	uint32_t end = civ3::globals::temp_str;
	while (rc::rd8(c.mem, end)) ++end;
	copy_string(c, end, from);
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
			const uint32_t b = bit(nth<int32_t>(c, globals::players_id, q));
			if ((the_game(c).player_bits() & b) && (p.contact()[u32(q)] & Player::has_contact) &&
			    (t == -1 || (t != count && known_by(c, t, b))))
				++knowers;
		}
		const int32_t share = (std::popcount(uint32_t{the_game(c).player_bits()}) * 7 - 7) / 4;
		base = quotient(c, times(minus(share, knowers), raw), share, "player_tech_cost");
	}
	const int32_t size = the_map(c).world().world_size();
	const int32_t rate = Ptr<biq::WorldSize>(c.mem, globals::scenario_world_sizes)[u32(size)].tech_rate();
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
			sci = plus(sci, static_cast<int32_t>(call_method(c, civ3_city_specialist_commerce, city.addr, {science_kind, 0})));
	}
	sci = plus(sci, direct<cities_science>(c, p));
	if ((p.age_flags() & 1) && the_game(c).turn() <= p.science_age_end()) {
		rc::fpush(c, static_cast<double>(sci));
		rc::farith(c, 0, rc::ldf32(c.mem, globals::float_1_25), '*', false);
		sci = static_cast<int32_t>(direct<crt::_ftol>(c));
	}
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
			if (t == -1) t = static_cast<int32_t>(call_virtual(c, p.addr, Player::choose_research, {1}));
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
	if (multiplayer(c) && p.id() == Field<int32_t>(c.mem, globals::screen_player))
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
			const uint32_t b = bit(nth<int32_t>(c, globals::players_id, q));
			if (!(the_game(c).player_bits() & b) ||
			    !(nth<uint32_t>(c, globals::players_contact + u32(p.id()) * 4, q) & Player::has_contact))
				continue;
			if (t != -1 && (t == tech_count(c) || !known_by(c, t, b))) continue;
			if (first == -1) first = q;
			else last = q;
			++knowers;
		}
		if (knowers < library_knowers) continue;
		if (p.research() == t) {
			p.unknown_ac() = 1;
			copy_string(c, p.unknown_ad().addr, noun(c, first));
			copy_string(c, p.unknown_ad().addr + 0x20, noun(c, last));
			p.unknown_f0() = t;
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
constexpr uint32_t research_popup_at = 0x567c, picture_at = 0x56f8, list_at = 0x34c8;
// The list's selected item, and the turns' number as _itoa writes it.
constexpr uint32_t list_selected = 0x1c, turns_text_at = 0x56cc;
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
	const uint32_t frame = c.esp, depth = frame_depth;
	const uint32_t research_popup = frame - research_popup_at, picture = frame - picture_at, list = frame - list_at;
	method_at(c, depth, civ3_context_menu_construct, research_popup);
	method_at(c, depth, civ3_sprite_construct, picture);
	method_at(c, depth, civ3_picker_construct, list);
	// The game's popup, where the person chose on it.
	uint32_t shown_on = 0;
	Field<uint32_t>(c.mem, list) = globals::picker_vtable;
	const auto multiplayer_at = [&] { return static_cast<uint8_t>(call_at(c, depth, civ3_is_multiplayer)) != 0; };
	const auto text_param = [&](uint32_t i, uint32_t text) { call_at(c, depth, civ3_text_param_string, {i, text, ~0u, ~0u}); };
	if (human(c, p) && Field<uint8_t>(c.mem, globals::diplomacy_form_is_open) == 0 && !multiplayer_at()) {
		const uint32_t popup = shown_on = call_at(c, depth, civ3_get_popup_form);
		int32_t reached = 0;
		if (goal_reached) {
			reached = Field<int32_t>(c.mem, p.research_goals().items().addr + 4 * u32(p.research_goals().start()));
			p.research_goals().count() = p.research_goals().count() - 1;
			p.research_goals().start() = (p.research_goals().start() + 1) % 256;
			p.research_goals().changed() = 1;
			call_at(c, depth, civ3_advisor_close);
		}
		const int32_t gender = rc::rd8(c.mem, p.custom_leader_name().addr)
		                           ? p.custom_gender().get()
		                           : int32_t{Ptr<biq::Civilization>(c.mem, globals::scenario_civilizations)[u32(p.race())].leader_gender()};
		text_param(0, method_at(c, depth, civ3_government_leader_title, globals::leader_titles, {u32(p.government()), u32(gender)}));
		text_param(1, method_at(c, depth, civ3_scenario_researcher_name, globals::scenario, {u32(p.era())}));
		method_at(c, depth, civ3_context_menu_make_window, research_popup, {0});
		drop_spent_goals(c, depth, p);
		const uint32_t depth = popup_depth;
		const auto link = [&](int32_t t) { return method_at(c, depth, civ3_civilopedia_link, globals::civilopedia, {u32(t), link_tech}); };
		const auto text_param = [&](uint32_t i, uint32_t text) { call_at(c, depth, civ3_text_param_string, {i, text, ~0u, ~0u}); };
		const auto multiplayer_at = [&] { return static_cast<uint8_t>(call_at(c, depth, civ3_is_multiplayer)) != 0; };
		const int32_t chosen = p.research_goals().count() != 0
		                           ? front(c, p)
		                           : static_cast<int32_t>(method_at(c, depth, civ3_player_suggest_research,
		                                                            globals::players + u32(p.id()) * player_size, {0}));
		if (chosen == tech_count(c) || chosen == -1) {
			push_back(c, p, tech_count(c));
			// The first text parameter's list, which the choice's popup may name, dropped.
			Field<int32_t>(c.mem, globals::text_param_lists) = 0;
		} else {
			// A line of the list: the tech's name and its turns.
			const auto line = [&](int32_t t) {
				rc::wr8(c.mem, globals::temp_str, 0);
				append(c, tech(c, t).name().addr);
				append(c, globals::str_space);
				append(c, globals::str_open_paren);
				const int32_t turns = direct_at<research_turns>(c, depth, p, t, true);
				if (turns == never) {
					append(c, globals::str_dash_dash);
				} else {
					civ3::crt::write_decimal(c, frame - turns_text_at, turns);
					append(c, frame - turns_text_at);
				}
				append(c, globals::str_space);
				const uint32_t labels = Field<uint32_t>(c.mem, globals::text_labels);
				append(c, method_at(c, depth, civ3_text_buffer_check_ptr, globals::text_buffer,
				                    {rc::rd32(c.mem, labels + (turns == 1 ? civ3::labels::turn : civ3::labels::turns))}));
				append(c, globals::str_close_paren);
			};
			line(chosen);
			method_at(c, depth, civ3_picker_set_parent, list, {globals::main_screen});
			method_at(c, depth, civ3_picker_add, list, {globals::temp_str, link(chosen)});
			method_at(c, depth, civ3_picker_select, list, {link(chosen)});
			call_at(c, depth, civ3_scroll_bar_defaults_small);
			call_at(c, depth, civ3_text_param_list, {0, list, link(chosen)});
			for (int32_t t = 0; t < tech_count(c); ++t) {
				if (t == chosen || !researchable(c, depth, p, t)) continue;
				line(t);
				method_at(c, depth, civ3_picker_add, list, {globals::temp_str, link(t)});
			}
			// The popup's text, and its picture of a tech.
			const auto show_picture = [&](int32_t t) {
				method_at(c, depth, civ3_tech_picture, globals::tech_tree, {u32(t), picture});
				Popup(c, popup).unknown_13d8() =
				    static_cast<int32_t>(Field<uint32_t>(c.mem, popup + Popup::no_image_at) == 0 ? picture : 0);
				method_at(c, depth, civ3_popup_picture_set, popup + Popup::image_at, {picture, 0, u32(t)});
			};
			const auto popup_text = [&](uint32_t key) {
				call_at(c, depth, civ3_scroll_bar_defaults_large);
				virtual_at(c, depth, popup, Popup::text_slot, {globals::script_path, key, ~0u, 0, 0, 0});
			};
			if (goal_reached) {
				call_at(c, depth, civ3_text_param_link, {0, tech(c, reached).name().addr, link(reached)});
				popup_text(globals::str_tech_advanced);
				show_picture(reached);
			} else if (p.unknown_ac()) {
				const uint32_t first = p.unknown_ad().addr, second = first + 0x20;
				const int32_t gift = p.unknown_f0();
				call_at(c, depth, civ3_scroll_bar_defaults_large);
				text_param(2, first);
				if (rc::rd8(c.mem, second)) {
					text_param(3, second);
					text_param(4, tech(c, gift).name().addr);
					virtual_at(c, depth, popup, Popup::text_slot, {globals::script_path, globals::str_tech_acquired_two_sources, ~0u, 0, 0, 0});
				} else {
					text_param(3, tech(c, gift).name().addr);
					virtual_at(c, depth, popup, Popup::text_slot, {globals::script_path, globals::str_tech_acquired_one_source, ~0u, 0, 0, 0});
				}
				show_picture(p.unknown_f0());
				p.unknown_ac() = 0;
				rc::wr8(c.mem, first, 0);
				rc::wr8(c.mem, second, 0);
				p.unknown_f0() = -1;
			} else {
				popup_text(globals::str_tech_first);
			}
			// The choice, until it is one: a network game's at once; the
			// first choice, else the Science Advisor, where the goal set
			// from the list's choice is the one to research.
			int32_t t;
			do {
				const auto selected = [&] {
					return static_cast<int32_t>(method_at(c, depth, civ3_civilopedia_link_record, globals::civilopedia,
					                                      {Field<uint32_t>(c.mem, list + list_selected)}));
				};
				if (multiplayer_at()) {
					t = selected();
				} else if (static_cast<int32_t>(method_at(c, depth, civ3_popup_show, popup, {0, 0})) == 0) {
					t = selected();
				} else {
					set_goal(c, p, selected());
					method_at(c, depth, civ3_advisors_open, globals::advisors, {science_advisor});
					t = front(c, p);
				}
			} while (t == -1);
			set_goal(c, p, t);
			// The first text parameter's list, which the choice's popup may name, dropped.
			Field<int32_t>(c.mem, globals::text_param_lists) = 0;
		}
	} else {
		drop_spent_goals(c, depth, p);
		if (p.research_goals().count() == 0)
			push_back(c, p, static_cast<int32_t>(virtual_at(c, depth, p.addr, Player::choose_research, {1})));
	}
	const int32_t next = front(c, p);
	method_at(c, depth, civ3_picker_destruct, list);
	if (shown_on) ui::popup_drop_picture(c, Popup(c, shown_on), picture);
	Field<uint32_t>(c.mem, picture) = globals::sprite_vtable;
	method_at(c, depth, civ3_sprite_release, picture);
	method_at(c, depth, civ3_context_menu_destruct, research_popup);
	return next;
}

// The C runtime's strcat onto `to`, which the original inlines.
void append_to(Cpu& c, uint32_t to, uint32_t from) {
	uint32_t end = to;
	while (rc::rd8(c.mem, end)) ++end;
	copy_string(c, end, from);
}

void research_turns_text(rc::Cpu& c, Player p, uint32_t text, int32_t t, bool left) {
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
		append_to(c, text, globals::str_dash_dash);
	} else {
		uint32_t end = text;
		while (rc::rd8(c.mem, end)) ++end;
		civ3::crt::write_decimal(c, end, turns);
	}
	append_to(c, text, globals::str_space);
	const uint32_t labels = Field<uint32_t>(c.mem, globals::text_labels);
	append_to(c, text, call_method(c, civ3_text_buffer_check_ptr, globals::text_buffer,
	                               {rc::rd32(c.mem, labels + (turns == 1 ? civ3::labels::turn : civ3::labels::turns))}));
}

void research_name(rc::Cpu& c, Player p, uint32_t text) {
	if (p.research() != tech_count(c)) {
		append_to(c, text, Field<uint32_t>(c.mem, globals::scenario_techs) + u32(p.research()) * 0x74 + 4);
		return;
	}
	const uint32_t labels = Field<uint32_t>(c.mem, globals::text_labels);
	append_to(c, text, call_method(c, civ3_text_buffer_check_ptr, globals::text_buffer,
	                               {rc::rd32(c.mem, labels + civ3::labels::future_tech)}));
	append_to(c, text, globals::str_space);
	uint32_t end = text;
	while (rc::rd8(c.mem, end)) ++end;
	civ3::crt::write_decimal(c, end, p.future_techs() + 1);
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
