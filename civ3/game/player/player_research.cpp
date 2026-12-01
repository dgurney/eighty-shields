// A player's research (civ3/include/civ3/game/player.h): the science of its
// cities, a tech's cost and the turns to it, whether it may research a tech,
// the research of a turn and the Great Library's techs.
//
// The original reads other players' fields at addresses of their own (the
// players_ globals) where it indexes them by a player, and through the
// player's address where it has one; the hand-written code does the same,
// as the tester keeps the two apart.

#include "civ3/engine/flc.h"
#include "civ3/net/state.h"
#include "civ3/engine/state.h"
#include "civ3/raw.h"
#include "civ3/text.h"
#include "civ3/engine/files.h"
#include "civ3/engine/snippets.h"
#include "civ3/engine/text.h"
#include "civ3/engine/sprites.h"
#include "civ3/game/interface.h"
#include "civ3/source_literals.h"
#include "civ3/net/multiplayer.h"
#include "civ3/game/biq/government.h"
#include "civ3/game/audio.h"
#include "civ3/globals.h"
#include "civ3/exe_names.h"
#include "civ3/game/unit_state.h"
#include "civ3/net/layer_globals.h"
#include <bit>
#include <optional>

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
#include "civ3/game/state.h"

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
using civ3::Player;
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

bool human(civ3::GameState& rules_state, Player* p) { return (rules_state.game.human_players & civ3::bit(p->id)) != 0; }

// Whether the players of `mask` know a tech, by the game's masks, which
// nothing checks the index of.
bool known_by(civ3::GameState& rules_state, int32_t t, uint32_t mask) {
	return (static_cast<uint32_t>(rules_state.game.per_tech_1[t]) & mask) != 0;
}
civ3::biq::Difficulty* game_difficulty(civ3::GameState& rules_state) {
	return &rules_state.scenario.difficulties[rules_state.game.difficulty];
}

bool owns(Player* p, City* city) { return city && int32_t{city->owner} == p->id; }

// The cost factor of the game's difficulty, a person's (or `full`'s) 10,
// halved under accelerated production, from 1 to 10.
int32_t cost_factor(civ3::GameState& rules_state, Player* p, bool full) {
	int32_t f = human(rules_state, p) || full ? person_factor : int32_t{game_difficulty(rules_state)->cost_factor};
	if (rules_state.game.flags & accelerated) f /= 2;
	return f < 1 ? 1 : f > most_factor ? most_factor : f;
}

// A player's science of a turn: its cities' specialists' (called as the
// original calls it) and their science, a quarter more in a scientific age,
// truncated.
int32_t science(civ3::GameState& rules_state, Player* p, bool ask_age) {
	int32_t sum = 0;
	for (int32_t i = 0; i <= rules_state.city_list.last; ++i) {
		City* city = civ3::find_city(rules_state, i);
		if (owns(p, city))
			sum = sum + city->specialist_commerce(rules_state, static_cast<int32_t>(science_kind), false);
	}
	sum = sum + p->cities_science(rules_state);
	const bool age = ask_age ? p->in_science_age(rules_state)
	                         : (p->age_flags & 1) && rules_state.game.turn <= p->science_age_end;
	if (age) sum = civ3::ftol(static_cast<double>(sum) * static_cast<double>(civ3::float_1_25.get()));
	return sum;
}

// A player's name in a city of the Great Library's: its own noun, else its
// civilization's.
const char* noun(civ3::GameState& rules_state, int32_t q) {
	Player* p = civ3::player(rules_state, q);
	if (p->custom_noun[0]) return p->custom_noun.ptr();
	return rules_state.scenario.civilizations[p->race].get_noun();
}

// The research goals (player.h's Ring): the index of an item, C's
// remainder of 256, so before the items for a negative start.
int32_t& ring_item(Player* p, int32_t i) { return p->research_goals.items[i % 256]; }
int32_t front(Player* p) { return ring_item(p, p->research_goals.start); }
void pop_front(Player* p) {
	civ3::Ring* r = &p->research_goals;
	r->count = r->count - 1;
	r->start = (r->start + 1) % 256;
	r->changed = 1;
}
void push_back(Player* p, int32_t t) {
	civ3::Ring* r = &p->research_goals;
	ring_item(p, r->start + r->count) = t;
	r->changed = 1;
	r->count = r->count + 1;
}
// The goal alone where it is another than the first, else as it is; the
// first set where there is none.
void set_goal(Player* p, int32_t t) {
	civ3::Ring* r = &p->research_goals;
	if (r->count != 0) {
		if (t == front(p)) return;
		r->start = 0;
		r->count = 0;
		r->items[0] = t;
	} else {
		ring_item(p, r->start) = t;
	}
	r->changed = 1;
	r->count = r->count + 1;
}

// Whether it could research a tech now: one it lacks, below the count, of
// its era or before, whose prerequisites it knows (has_tech's, which knows
// -1). Asked from `depth` below the entry esp, below choose_research's
// frame objects.
bool researchable(civ3::GameState& rules_state, Player* p, int32_t t) {
	if (p->has_tech(rules_state, t) || t >= rules_state.scenario.tech_count) return false;
	const int32_t era = civ3::scenario::tech(rules_state, t)->era;
	if (era > p->era || era == -1) return false;
	for (uint32_t k = 0; k < 4; ++k)
		if (!p->has_tech(rules_state, civ3::scenario::tech(rules_state, t)->prerequisites[k])) return false;
	return true;
}
// The goals that it can no longer research, dropped from the front.
void drop_spent_goals(civ3::GameState& rules_state, Player* p) {
	while (p->research_goals.count != 0 && !researchable(rules_state, p, front(p))) pop_front(p);
}

// The C runtime's strcat onto the game's temporary string, which the
// original inlines.

} // namespace

// The writers (0x00562380, 0x00502d90, 0x005a9390) strcpy a civilization
// noun, of up to 39 characters from custom_noun or Civilization::noun (both
// char[40]), into a field of 32. A longer noun runs on, its NUL included,
// into the second source, past pad0, into acquired_tech and the low byte of era: from
// the second source, a noun of 39 characters ends on era's low byte and
// clears it. Both sources and those fields are saved, so the spill is
// written here into each in turn.
void civ3::Player::copy_tech_source(bool second, const char* noun) {
	Player* p = this;
	const std::string_view text = civ3::cstr::view(noun);
	size_t at = 0;
	const auto next = [&]() -> std::optional<uint8_t> {
		if (at > text.size()) return std::nullopt;
		return at < text.size() ? static_cast<uint8_t>(text[at++]) : (++at, uint8_t{0});
	};
	const auto fill = [&](char* field, size_t n) {
		for (size_t k = 0; k < n; ++k)
			if (const auto b = next()) field[k] = static_cast<char>(*b);
			else return;
	};
	const auto fill_word = [&](int32_t& word) {
		for (uint32_t k = 0; k < 4; ++k)
			if (const auto b = next()) {
				const uint32_t shift = 8 * k, value = static_cast<uint32_t>(word);
				word = static_cast<int32_t>((value & ~(0xffu << shift)) | uint32_t{*b} << shift);
			} else return;
	};
	if (!second) fill(p->tech_acquired_first_source.data(), p->tech_acquired_first_source.capacity);
	fill(p->tech_acquired_second_source.data(), p->tech_acquired_second_source.capacity);
	// pad0 (0xed, 3 bytes) comes next; nothing reads it, so its bytes are
	// passed over.
	for (uint32_t k = 0; k < sizeof(Player::pad0); ++k) next();
	fill_word(p->acquired_tech);
	fill_word(p->era);
	if (next()) platform::fatal("a civilization noun past Player::era");
}

// The original leaves the player in ecx, which a caller reads.
int32_t civ3::Player::cities_science(civ3::GameState& rules_state) {
	Player* p = this;
	int32_t sum = 0;
	for (int32_t i = 0; i <= rules_state.city_list.last; ++i)
		if (City* city = civ3::find_city(rules_state, i); owns(p, city)) sum = sum + int32_t{city->yields[City::science]};
	return sum;
}

bool civ3::Player::in_science_age(civ3::GameState& rules_state) {
	Player* p = this;
	return (p->age_flags & 1) && rules_state.game.turn <= p->science_age_end;
}

// The future tech's cost is the RULE's; a tech's is its own, times the
// share of the players in the game it has contact with that do not know it
// ((7n - 7) / 4 of n players). Then the world size's tech rate over ten
// times the difficulty's factor (at most 10), at least 1.
int32_t civ3::Player::tech_cost(civ3::GameState& rules_state, int32_t t, bool full) {
	Player* p = this;
	const int32_t count = rules_state.scenario.tech_count;
	int32_t base;
	if (t == count) {
		base = rules_state.scenario.rules.future_tech_cost * cost_factor(rules_state, p, full);
	} else {
		const int32_t raw = civ3::scenario::tech(rules_state, t)->cost * cost_factor(rules_state, p, full);
		int32_t knowers = 0;
		for (int32_t q = 1; q < int32_t{Player::count}; ++q) {
			const uint32_t b = civ3::bit(player(rules_state, q)->id);
			if ((rules_state.game.player_bits & b) && (p->contact[q] & Player::has_contact) &&
			    (t == -1 || (t != count && known_by(rules_state, t, b))))
				++knowers;
		}
		const int32_t share = (std::popcount(uint32_t{rules_state.game.player_bits}) * 7 - 7) / 4;
		base = civ3::checked_div((share - knowers) * raw, share, "Player::tech_cost");
	}
	const int32_t size = rules_state.scenario.map.world.world_size;
	const int32_t rate = rules_state.scenario.world_sizes[size].tech_rate;
	int32_t factor = game_difficulty(rules_state)->cost_factor;
	if (factor > most_factor) factor = most_factor;
	const int32_t cost = civ3::checked_div(rate * base, factor * 10, "Player::tech_cost");
	return cost <= 1 ? 1 : cost;
}

// The cost held between the RULE's least and most turns of research times
// the science of a turn; for the tech it researches, the bulbs it has plus
// what is left, between the turns left to the least and to the most.
int32_t civ3::Player::research_cost(civ3::GameState& rules_state, int32_t t, bool full) {
	Player* p = this;
	if (t == -1) return 0;
	const int32_t base = p->tech_cost(rules_state, t, full);
	const int32_t sci = science(rules_state, p, true);
	const int32_t most = rules_state.scenario.rules.max_research_turns, least = rules_state.scenario.rules.min_research_turns;
	if (t == p->research) {
		const int32_t to_most = std::max(most - p->research_turns, 0);
		if (sci == 0) return p->research_bulbs + to_most;
		const int32_t to_least = std::max(least - p->research_turns, 0);
		const int32_t hi = to_most * sci, lo = to_least * sci;
		const int32_t left = std::max(base - p->research_bulbs, 0);
		const int32_t r = hi < lo || left < lo ? lo : left > hi ? hi : left;
		return r + p->research_bulbs;
	}
	const int32_t lo = sci == 0 ? least : least * sci, hi = sci == 0 ? most : most * sci;
	if (hi < lo || base < lo) return lo;
	return base > hi ? hi : base;
}

int32_t civ3::Player::research_income(civ3::GameState& rules_state) {
	Player* p = this;
	int32_t sci = 0;
	for (int32_t i = 0; i <= rules_state.city_list.last; ++i) {
		City* city = civ3::find_city(rules_state, i);
		if (owns(p, city))
			sci = sci + city->specialist_commerce(rules_state, static_cast<int32_t>(science_kind), false);
	}
	sci = sci + p->cities_science(rules_state);
	if ((p->age_flags & 1) && rules_state.game.turn <= p->science_age_end)
		sci = civ3::ftol(static_cast<double>(sci) * static_cast<double>(civ3::float_1_25.get()));
	return sci;
}

// The turns of research to a tech at its science (`left`: less the bulbs
// it has, for the tech it researches), at least 1; 9999 without science.
int32_t civ3::Player::turns_to_research(civ3::GameState& rules_state, int32_t t, bool left) {
	Player* p = this;
	if (t == -1) return 0;
	const int32_t sci = p->research_income(rules_state);
	if (sci == 0) return never;
	int32_t cost = p->research_cost(rules_state, t, false);
	if (left && p->research == t) cost = cost - p->research_bulbs;
	if (cost <= 0) return 1;
	int32_t turns = civ3::checked_div(cost, sci, "Player::turns_to_research");
	if (sci * turns < cost) ++turns;
	return turns < 1 ? 1 : turns;
}

// A tech it lacks, below the tech count, of its era or before, whose
// prerequisites it knows (or that have none).
bool civ3::Player::can_research(civ3::GameState& rules_state, int32_t t) {
	Player* p = this;
	const int32_t count = rules_state.scenario.tech_count;
	if (t == -1 || (t != count && known_by(rules_state, t, civ3::bit(p->id))) || t >= count) return false;
	biq::Tech* record = civ3::scenario::tech(rules_state, t);
	if (record->era > p->era || record->era == -1) return false;
	for (uint32_t k = 0; k < 4; ++k) {
		const int32_t pre = record->prerequisites[k];
		if (pre != -1 && (pre == count || !known_by(rules_state, pre, civ3::bit(p->id)))) return false;
	}
	return true;
}

// With science, a turn more of research, and the tech once its bulbs reach
// the cost (an AI without research chooses one first). Then the Great
// Library's techs, and a new research where it has bulbs and none.
void civ3::Player::advance_research(civ3::GameState& rules_state) {
	Player* p = this;
	if (p->city_count == 0) return;
	if (p->research != -1 && science(rules_state, p, false) > 0) {
		const int32_t bulbs = p->research_bulbs;
		p->research_turns = p->research_turns + 1;
		if (bulbs >= p->research_cost(rules_state, p->research, false)) {
			int32_t t = p->research;
			if (t == -1) t = static_cast<int32_t>(p->choose_research(rules_state, 1));
			if (t != -1) {
				if (civ3::net::is_multiplayer())
					the_mp_object().MpObject::unlock_technology(p->id, t, 1, 1, 1);
				else
					p->unlock_technology(rules_state, t, 1, 1, 1);
			}
		}
	}
	p->update_great_library(rules_state);
	if (p->research_bulbs < 0 || p->research != -1) return;
	const int32_t next = p->choose_next_research(rules_state, 0);
	if (next != p->research) {
		p->research = next;
		p->research_bulbs = 0;
		p->research_turns = 0;
	}
	if (civ3::net::is_multiplayer() && p->id == civ3::game::the_interface().screen_player())
		the_mp_object().MpObject::send_research(p->research);
}

// With the Great Library, each tech of its era or before that it lacks and
// could research, which two players in the game that have contact with it
// know, is given to it; for the tech it researches, it notes the first and
// last of them.
void civ3::Player::update_great_library(civ3::GameState& rules_state) {
	Player* p = this;
	if (p->count_wonders_with_flag(rules_state, great_library, nullptr) <= 0) return;
	for (int32_t t = 0; t < rules_state.scenario.tech_count; ++t) {
		if (p->has_tech(rules_state, t) || t >= rules_state.scenario.tech_count) continue;
		biq::Tech* record = civ3::scenario::tech(rules_state, t);
		if (record->era > p->era || record->era == -1) continue;
		bool ready = true;
		for (uint32_t k = 0; k < 4 && ready; ++k)
			ready = p->has_tech(rules_state, civ3::scenario::tech(rules_state, t)->prerequisites[k]);
		if (!ready) continue;
		int32_t first = -1, last = -1, knowers = 0;
		for (int32_t q = 1; q < int32_t{Player::count}; ++q) {
			const uint32_t b = civ3::bit(player(rules_state, q)->id);
			if (!(rules_state.game.player_bits & b) ||
			    !(player(rules_state, q)->contact[p->id] & Player::has_contact))
				continue;
			if (t != -1 && (t == rules_state.scenario.tech_count || !known_by(rules_state, t, b))) continue;
			if (first == -1) first = q;
			else last = q;
			++knowers;
		}
		if (knowers < library_knowers) continue;
		if (p->research == t) {
			p->tech_acquired_pending = 1;
			p->copy_tech_source(false, noun(rules_state, first));
			p->copy_tech_source(true, noun(rules_state, last));
			p->acquired_tech = t;
		}
		if (civ3::net::is_multiplayer())
			the_mp_object().MpObject::unlock_technology(p->id, t, 0, p->research == t ? 1u : 0u, 1);
		else
			p->unlock_technology(rules_state, t, 0, p->research == t ? 1u : 0u, 1);
	}
}

namespace civ3::players {

// The objects of its frame whose addresses it passes, below the entry esp:
// a popup's (constructed by context_menu_construct), a picture popup's
// (popup_13a8's) and the list of techs, at the original's places. The calls
// are below them, below a frame 4 bytes smaller than the original's, and a
// person's popup is built with a register saved 4 bytes further down.

// The list's selected item, and the turns' number as _itoa writes it.

// Its civilopedia link's kind of a tech, and the Science Advisor.
constexpr uint32_t link_tech = 6, science_advisor = 5;

} // namespace civ3::players

// The next research. An AI, a player of a network game, or any while
// 0x00a588a7 is set takes the first goal it can still research, or the
// one its slot 0x58 chooses, made the goal. A person chooses on the
// popup of the techs it can research, which opens on its goal or the
// suggestion (player_suggest_research), with its turns to each, after the
// goal it reached (`goal_reached`: popped from the goals) or the Great
// Library's gift; none to choose among makes the future tech the goal.
// The objects of the frame are constructed and destroyed whatever the
// branch.
int32_t civ3::Player::choose_next_research(civ3::GameState& rules_state, uint32_t goal_reached_arg) {
	Player* p = this;
	const bool goal_reached = static_cast<uint8_t>(goal_reached_arg) != 0;

	civ3::FixedString<16> turns_text{};
	civ3::game::Interface& ui = civ3::game::the_interface();
	ui.research_menu_open();
	// The popup's picture, a sprite of the frame's made here.
	ZeroFilled<Sprite> picture_storage;
	Sprite* picture = picture_storage.get();
	ui.research_list_open();
	// The game's popup, where the person chose on it.
	std::optional<civ3::game::Popup> shown_on;
	const auto multiplayer_at = [&] { return static_cast<uint8_t>(civ3::net::is_multiplayer()) != 0; };
	const auto text_param = [&](uint32_t i, char* text) { civ3::engine::text_param_string(i, text, -1, -1); };
	if (human(rules_state, p) && !ui.in_diplomacy() && !multiplayer_at()) {
		civ3::game::Popup& popup = shown_on.emplace(civ3::game::PopupKind::shared);
		int32_t reached = 0;
		if (goal_reached) {
			reached = p->research_goals.items[p->research_goals.start];
			p->research_goals.count = p->research_goals.count - 1;
			p->research_goals.start = (p->research_goals.start + 1) % 256;
			p->research_goals.changed = 1;
			civ3::game::map_music_next_track(rules_state);
		}
		const int32_t gender = p->custom_leader_name[0]
		                           ? p->custom_gender
		                           : int32_t{rules_state.scenario.civilizations[p->race].leader_gender};
		text_param(0, civ3::biq::government::leader_title(rules_state, &rules_state.leader_titles, p->government, gender));
		text_param(1, rules_state.scenario.researcher_name(static_cast<uint32_t>(p->era)));
		ui.research_menu_create();
		drop_spent_goals(rules_state, p);
		const auto link = [&](int32_t t) { return static_cast<uint32_t>(ui.civilopedia_link(t, static_cast<int32_t>(players::link_tech))); };
		const auto text_param = [&](uint32_t i, char* text) { civ3::engine::text_param_string(i, text, -1, -1); };
		const auto multiplayer_at = [&] { return static_cast<uint8_t>(civ3::net::is_multiplayer()) != 0; };
		const int32_t chosen = p->research_goals.count != 0
		                           ? front(p)
		                           : player(rules_state, p->id)->choose_research(rules_state, 0);
		if (chosen == rules_state.scenario.tech_count || chosen == -1) {
			push_back(p, rules_state.scenario.tech_count);
			// The first text parameter's list, which the choice's popup may name, dropped.
			text_param_lists()[0].picker = nullptr;
		} else {
			// A line of the list: the tech's name and its turns.
			const auto line = [&](int32_t t) {
				civ3::temp_str()[0] = 0;
				civ3::temp_append(civ3::scenario::tech(rules_state, t)->name.ptr());
				civ3::temp_append(::civ3::source_literals::str_space.ptr());
				civ3::temp_append(::civ3::source_literals::str_open_paren.ptr());
				const int32_t turns = p->turns_to_research(rules_state, t, true);
				if (turns == never) {
					civ3::temp_append(::civ3::source_literals::str_dash_dash.ptr());
				} else {
					civ3::crt::write_decimal(turns_text.ptr(), turns);
					civ3::temp_append(turns_text.ptr());
				}
				civ3::temp_append(::civ3::source_literals::str_space.ptr());
				civ3::temp_append(the_text_buffer().check_ptr(rules_state.text_labels[static_cast<int32_t>((turns == 1 ? labels::turn : labels::turns) / ::civ3::labels::original_pointer_size)]));
				civ3::temp_append(::civ3::source_literals::str_close_paren.ptr());
			};
			line(chosen);
			ui.research_list_first(temp_str().ptr(), static_cast<int32_t>(link(chosen)));
			for (int32_t t = 0; t < rules_state.scenario.tech_count; ++t) {
				if (t == chosen || !researchable(rules_state, p, t)) continue;
				line(t);
				ui.research_list_add(temp_str().ptr(), static_cast<int32_t>(link(t)));
			}
			// The popup's text, and its picture of a tech.
			const auto show_picture = [&](int32_t t) {
				ui.tech_picture(t, picture);
				popup.sprite_picture(picture, t);
			};
			const auto popup_text = [&](const char* key) {
				ui.large_scroll_bars();
				popup.text(key, static_cast<int32_t>(~0u), nullptr, 0);
			};
			if (goal_reached) {
				civ3::engine::text_param_link(0, civ3::scenario::tech(rules_state, reached)->name.ptr(), static_cast<int32_t>(link(reached)));
				popup_text(::source_literals::str_tech_advanced.ptr());
				show_picture(reached);
			} else if (p->tech_acquired_pending) {
				char* const first = p->tech_acquired_first_source.ptr();
				char* const second = p->tech_acquired_second_source.ptr();
				const int32_t gift = p->acquired_tech;
				ui.large_scroll_bars();
				text_param(2, first);
				if (p->tech_acquired_second_source[0]) {
					text_param(3, second);
					text_param(4, civ3::scenario::tech(rules_state, gift)->name.ptr());
					popup.text(::source_literals::str_tech_acquired_two_sources.ptr(), -1, nullptr, 0);
				} else {
					text_param(3, civ3::scenario::tech(rules_state, gift)->name.ptr());
					popup.text(::source_literals::str_tech_acquired_one_source.ptr(), -1, nullptr, 0);
				}
				show_picture(p->acquired_tech);
				p->tech_acquired_pending = 0;
				p->tech_acquired_first_source[0] = 0;
				p->tech_acquired_second_source[0] = 0;
				p->acquired_tech = -1;
			} else {
				popup_text(::source_literals::str_tech_first.ptr());
			}
			// The choice, until it is one: a network game's at once; the
			// first choice, else the Science Advisor, where the goal set
			// from the list's choice is the one to research.
			int32_t t;
			do {
				const auto selected = [&] {
					return ui.research_list_chosen();
				};
				if (multiplayer_at()) {
					t = selected();
				} else if (popup.show() == 0) {
					t = selected();
				} else {
					set_goal(p, selected());
					ui.open_advisor(static_cast<int32_t>(players::science_advisor));
					t = front(p);
				}
			} while (t == -1);
			set_goal(p, t);
			// The first text parameter's list, which the choice's popup may name, dropped.
			text_param_lists()[0].picker = nullptr;
		}
	} else {
		drop_spent_goals(rules_state, p);
		if (p->research_goals.count == 0)
			push_back(p, static_cast<int32_t>(p->choose_research(rules_state, 1)));
	}
	const int32_t next = front(p);
	ui.research_list_close();
	if (shown_on) shown_on->drop_picture(picture);
	picture->release();
	ui.research_menu_close();
	return next;
}

namespace civ3::players {

// The C runtime's strcat onto `to`, which the original inlines.
void append_to(char* to, const char* from) {
	civ3::cstr::append(to, from);
}

} // namespace civ3::players

void civ3::Player::research_turns_text(civ3::GameState& rules_state, char* text, int32_t t, bool left) {
	Player* p = this;
	// The turns, as research_turns gives them, which the original inlines
	// with plain arithmetic: the bulbs past the cost and the quotient's
	// product wrap.
	const auto turns_to = [&] {
		if (t == -1) return 0;
		const int32_t sci = p->research_income(rules_state);
		if (sci == 0) return never;
		int32_t cost = p->research_cost(rules_state, t, false);
		if (left && p->research == t) cost = static_cast<int32_t>(static_cast<uint32_t>(cost) - static_cast<uint32_t>(p->research_bulbs));
		if (cost <= 0) return 1;
		int32_t turns = cost / sci;
		if (static_cast<int32_t>(static_cast<uint32_t>(turns) * static_cast<uint32_t>(sci)) < cost) ++turns;
		return turns < 1 ? 1 : turns;
	};
	const int32_t turns = turns_to();
	if (turns == never) {
		players::append_to(text, ::civ3::source_literals::str_dash_dash.ptr());
	} else {
		char* const end = text + static_cast<int32_t>(civ3::cstr::view(text).size());
		civ3::crt::write_decimal(static_cast<char*>(end), turns);
	}
	players::append_to(text, ::civ3::source_literals::str_space.ptr());
	players::append_to(text, the_text_buffer().check_ptr(rules_state.text_labels[static_cast<int32_t>((turns == 1 ? labels::turn : labels::turns) / ::civ3::labels::original_pointer_size)]));
}

void civ3::Player::research_name(civ3::GameState& rules_state, char* text) {
	Player* p = this;
	if (p->research != rules_state.scenario.tech_count) {
		players::append_to(text, civ3::scenario::tech(rules_state, p->research)->name.ptr());
		return;
	}
	players::append_to(text, the_text_buffer().check_ptr(rules_state.text_labels[static_cast<int32_t>(labels::future_tech / ::civ3::labels::original_pointer_size)]));
	players::append_to(text, ::civ3::source_literals::str_space.ptr());
	char* const end = text + static_cast<int32_t>(civ3::cstr::view(text).size());
	civ3::crt::write_decimal(static_cast<char*>(end), p->future_techs + 1);
}

