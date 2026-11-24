// Espionage's missions and their starts (civ3/include/civ3/game/espionage.h):
// the AI's choice of a mission, the nine starts that
// a person on the screen answers with popups and that an AI and the
// espionage screen go through too, a mission's cost, its level of cost and
// safety, its record and its payment. The original folds its string copies
// and the percentages of the cost into its code.
//
// The original reads another player's fields at addresses of their own (the
// players_ globals) where it indexes them by a player, and through the
// player's address where it has one; the hand-written code does the same,
// as the tester keeps the two apart. A popup the starts build on their
// stack stays where the original's frame has it (popup_at below the entry
// esp), as do the cost and chance whose addresses they pass to
// choose_level, and the calls go below them.

#include "platform/timer.h"
#include "civ3/crt/strings.h"
#include "civ3/game/biq/culture.h"
#include "civ3/game/biq/espionage.h"
#include "civ3/game/biq/government.h"
#include "civ3/game/city.h"
#include "civ3/game/espionage.h"
#include "civ3/game/game.h"
#include "civ3/game/labels.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/random.h"
#include "civ3/game/scenario.h"
#include "civ3/net/senders.h"
#include "civ3/guest/override.h"
#include "civ3/ui/game_popup.h"

CIV3_HAND_WRITTEN(is_multiplayer);
CIV3_HAND_WRITTEN(get_popup_form);
CIV3_HAND_WRITTEN(popup_show);
CIV3_HAND_WRITTEN(popup_form_set_text);
CIV3_HAND_WRITTEN(popup_set_text_key);
CIV3_HAND_WRITTEN(popup_add_choice);
CIV3_HAND_WRITTEN(text_param_int);
CIV3_HAND_WRITTEN(text_param_string);
CIV3_HAND_WRITTEN(text_buffer_check_ptr);
CIV3_HAND_WRITTEN(player_civ_formal_name);
CIV3_HAND_WRITTEN(player_civ_adjective);
CIV3_HAND_WRITTEN(find_nearest_city);
CIV3_HAND_WRITTEN(city_count_citizens_of_race);
CIV3_HAND_WRITTEN(culture_opinion);
CIV3_HAND_WRITTEN(player_ai_propaganda_target);
CIV3_HAND_WRITTEN(player_ai_sabotage_target);
CIV3_HAND_WRITTEN(window_refresh);

namespace {

using civ3::City;
using civ3::Espionage;
using civ3::EspionageChoice;
using civ3::Field;
using civ3::GamePopup;
using civ3::Player;
using civ3::Popup;
using civ3::gaddr;
using rc::Cpu;
namespace globals = civ3::globals;
namespace ui = civ3::ui;

constexpr uint32_t none = 0xFFFFFFFFu;
constexpr uint32_t player_size = sizeof(Player::Layout);
// The game popup a start builds on its stack, below the entry esp.
constexpr uint32_t popup_at = 0x26c0;
// The buffer of a choice's cost, below the entry esp.
constexpr uint32_t digits_at = 0x2710;
// The chance a diplomat and a spy start from, and its most. The levels'
// percentages of the cost and chances are the executable's tables
// (globals::espionage_level_cost and the rest).
constexpr int32_t diplomat_chance = 60, spy_chance = 75, most_chance = 95;
constexpr int32_t level_percent[3] = {100, 150, 200};
// The level an AI takes.
constexpr int32_t ai_level = 1;
// The chances the starts set up without a level: an embassy's and an
// investigation's, a spy's planting.
constexpr int32_t sure = 100, planting_chance = 50;
// The draw by which the AI chooses a mission, by its mood toward the
// target; draws 0 to 9 name one.
constexpr uint32_t mood_draws[5] = {200000, 20000, 2000, 200, 20};
// The treasury's split when a mission is paid.
constexpr uint32_t split_none = 0xd431, split_none_offset = 0x8235, split_offset = 0x3039;
// The relation of spies caught, which halves the AI's draw.
constexpr uint32_t relation_spies_caught = 4;
// The kinds of espionage object.
constexpr int32_t kind_diplomat = 1, kind_spy = 2;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
uint32_t bit(int32_t id) { return 1u << (u32(id) & 31); }
int32_t plus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) + u32(b)); }
int32_t minus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) - u32(b)); }
int32_t times(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) * u32(b)); }
int32_t quotient(Cpu& c, int32_t a, int32_t b, const char* fn) {
	if (b == 0 || (a == INT32_MIN && b == -1)) civ3::divide_error(c, fn);
	return a / b;
}

int32_t screen_player(const Cpu& c) { return Field<int32_t>(c.mem, globals::screen_player); }
Player player_at(const Cpu& c, int32_t q) { return {c.mem, globals::players + u32(q) * player_size}; }
// Another player's field, at the players_ global of its field.
template <class T> Field<T> of(const Cpu& c, uint32_t global, int32_t q, uint32_t offset = 0) {
	return {c.mem, global + u32(q) * player_size + offset};
}
bool human(const Cpu& c, int32_t q) {
	return (civ3::the_game(c).human_players() & bit(of<int32_t>(c, globals::players_id, q))) != 0;
}
City city_at(const Cpu& c, int32_t id) { return {c.mem, civ3::the_city_list(c).object(id)}; }
int32_t capital(const Cpu& c, int32_t q) { return of<int32_t>(c, globals::players_capital, q); }
civ3::biq::Government government(const Cpu& c, int32_t g) {
	return civ3::Ptr<civ3::biq::Government>(c.mem, globals::scenario_governments)[u32(g)];
}
// Whether player q's government is immune to a mission.
bool immune(const Cpu& c, int32_t q, int32_t m) {
	return government(c, of<int32_t>(c, globals::players_government, q)).immune_to() == m;
}
civ3::biq::Espionage record(const Cpu& c, int32_t m) { return civ3::the_scenario(c).espionage()[u32(m)]; }
int32_t treasury(const Cpu& c, int32_t q) {
	return plus(of<int32_t>(c, globals::players_gold_rest, q), of<int32_t>(c, globals::players_gold_key, q));
}
// An entry of one of the levels' tables, read past its end for an index out
// of range, as the original does.
int32_t table(const Cpu& c, uint32_t at, int32_t i) { return Field<int32_t>(c.mem, at + 4 * u32(i)); }
bool multiplayer(Cpu& c, uint32_t depth) { return static_cast<uint8_t>(civ3::call_at(c, depth, civ3_is_multiplayer)) != 0; }
void text_param(Cpu& c, uint32_t depth, uint32_t index, uint32_t text) {
	civ3::call_at(c, depth, civ3_text_param_string, {index, text, none, none});
}

// A popup on the stack, as the original constructs it.
void construct_popup(Cpu& c, uint32_t depth, uint32_t popup) { ui::construct_game_popup(c, depth, GamePopup(c, popup)); }
// Its destructor as each start inlines it (ui::GamePopupInlines): its
// choices' list's and lists' called, its choices' members' and its lists'
// arena parts' inlined, or its choices' members' only; or the destructor
// called (`called`).
enum class Members { lists_1468, arena_lists_1674, lists_1674, called };
void destruct_popup(Cpu& c, uint32_t depth, uint32_t popup, Members members) {
	using ui::Inline;
	const GamePopup p(c, popup);
	switch (members) {
	case Members::lists_1468:
		ui::destruct_game_popup<ui::GamePopupInlines{}>(c, depth, p);
		break;
	case Members::arena_lists_1674:
		ui::destruct_game_popup<ui::GamePopupInlines{Inline::once, Inline::once, Inline::once}>(c, depth, p);
		break;
	case Members::lists_1674:
		ui::destruct_game_popup<ui::GamePopupInlines{Inline::once}>(c, depth, p);
		break;
	case Members::called:
		ui::destroy_game_popup(c, depth, p);
		break;
	}
}

// The game's popup with a text, shown.
void tell(Cpu& c, uint32_t depth, uint32_t popup, uint32_t text) {
	civ3::virtual_at(c, depth, popup, Popup::text_slot, {globals::script_path, text, none, 0, 0, 0});
	civ3::method_at(c, depth, civ3_popup_show, popup, {0, 0});
}
// A start's message that the target offers nothing, on the game's popup:
// its capital's name and its adjective.
void tell_immune(Cpu& c, uint32_t depth, uint32_t popup, int32_t target, uint32_t text) {
	text_param(c, depth, 0, city_at(c, capital(c, target)).name().addr);
	text_param(c, depth, 1, civ3::method_at(c, depth, civ3_player_civ_adjective, player_at(c, target).addr, {none, none}));
	tell(c, depth, popup, text);
}
// The game's temporary string, appended to as the original inlines strcat.
void append(Cpu& c, uint32_t s) {
	uint32_t end = globals::temp_str;
	while (rc::rd8(c.mem, end)) ++end;
	uint8_t b;
	do {
		b = rc::rd8(c.mem, s++);
		rc::wr8(c.mem, end++, b);
	} while (b);
}
// A choice's text, of a name and the mission's cost: "name (cost Gold)",
// the cost written by _itoa into the original's buffer, `at` below the
// entry esp.
void choice_text(Cpu& c, uint32_t depth, const Espionage& e, uint32_t name, int32_t m, int32_t city, uint32_t at) {
	append(c, name);
	append(c, globals::str_space);
	append(c, globals::str_open_paren);
	const uint32_t digits = c.esp - at;
	civ3::crt::write_decimal(c, digits, civ3::direct_at<civ3::espionage::cost>(c, depth, e, m, city));
	append(c, digits);
	append(c, globals::str_space);
	append(c, civ3::method_at(c, depth, civ3_text_buffer_check_ptr, globals::text_buffer,
	                          {Field<uint32_t>(c.mem, Field<uint32_t>(c.mem, globals::text_labels) + civ3::labels::gold)}));
	append(c, globals::str_close_paren);
}

// The mission set up and carried out, or in a network game a person's sent
// to the host.
bool go(Cpu& c, uint32_t depth, const Espionage& e, int32_t chance, int32_t city, int32_t cost, int32_t m) {
	if (multiplayer(c, depth) && human(c, e.owner())) {
		civ3::direct_at<civ3::net::send_espionage>(c, depth, civ3::the_mp_object(c), chance, city, none, cost, m,
		                                           e.kind());
		return true;
	}
	civ3::direct_at<civ3::espionage::set_up>(c, depth, e, chance, city, -1, cost, m);
	civ3::direct_at<civ3::espionage::carry_out>(c, depth, e);
	return true;
}

// The starts on a player, the embassy's and the spy's planting: a person
// on the screen whose target is itself chooses among the players a filter
// passes ("no embassies", or "no civilizations without spies", where none
// does), at their capitals' cost; the mission runs against the capital at a
// set chance.
template <class Filter>
bool start_on_player(Cpu& c, Espionage e, int32_t target, int32_t m, int32_t chance, uint32_t prompt, uint32_t nothing,
                     Filter filter) {
	constexpr uint32_t depth = 0x2724, popup_depth = 0x2728;
	const uint32_t popup = c.esp - popup_at;
	if (e.owner() == screen_player(c) && target == e.owner()) {
		construct_popup(c, popup_depth, popup);
		civ3::method_at(c, popup_depth, civ3_popup_form_set_text, popup,
		                {globals::script_path, prompt, none, 0, Popup::cancel, 0});
		int32_t count = 0;
		for (int32_t j = 1; j < int32_t{Player::count}; ++j) {
			const Player q = player_at(c, j);
			if (j == e.owner() || !(civ3::the_game(c).player_bits() & bit(q.id())) || q.capital() == -1) continue;
			if (!(of<uint32_t>(c, globals::players_contact, e.owner(), u32(j) * 4) & 1) || !filter(j)) continue;
			if (government(c, q.government()).immune_to() == m) continue;
			++count;
			rc::wr8(c.mem, globals::temp_str, 0);
			choice_text(c, popup_depth, e, civ3::method_at(c, popup_depth, civ3_player_civ_formal_name, q.addr, {none, none}), m,
			            q.capital(), digits_at);
			civ3::method_at(c, popup_depth, civ3_popup_add_choice, Popup(c, popup).choices().addr, {globals::temp_str, u32(j)});
		}
		if (count == 0) {
			tell(c, popup_depth, civ3::call_at(c, popup_depth, civ3_get_popup_form), nothing);
			target = -1;
		} else {
			target = static_cast<int32_t>(civ3::method_at(c, popup_depth, civ3_popup_show, popup, {0, 0}));
		}
		destruct_popup(c, popup_depth, popup, Members::lists_1468);
	}
	if (target < 0) return false;
	const int32_t city = capital(c, target);
	const int32_t cost = civ3::direct_at<civ3::espionage::cost>(c, depth, e, m, city);
	return go(c, depth, e, chance, city, cost, m);
}

// The thefts of a tech, the world map and plans: against the target's
// capital, at the level the person, the screen or the AI chooses; a person
// on the screen is told of a government immune to them. The cost and chance
// are in the frame (the original keeps them in its argument slots of the
// target and the choice, which it has read by then). The calls are
// at each original's depth: the popups they build leave bytes of their
// frames, which may be unset, in object_arena.
bool start_theft(Cpu& c, Espionage e, int32_t target, gaddr<EspionageChoice> choice, int32_t m, uint32_t immune_text) {
	constexpr uint32_t depth = 0xc;
	const uint32_t popup = civ3::call_at(c, depth, civ3_get_popup_form);
	if (e.owner() == screen_player(c) && immune(c, target, m)) {
		tell_immune(c, depth, popup, target, immune_text);
		return false;
	}
	const gaddr<int32_t> cost{c.esp - 8}, chance{c.esp - 4};
	if (civ3::direct_at<civ3::espionage::choose_level>(c, depth, e, m, capital(c, target), cost, chance, choice) < 0)
		return false;
	return go(c, depth, e, Field<int32_t>(c.mem, chance.addr), capital(c, target), Field<int32_t>(c.mem, cost.addr), m);
}

// A person on the screen's choice of one of the target's cities that it
// has explored and that are not its own, whose government is not immune:
// "name (cost Gold)" with `costs` (the cost of the city by its id, or by
// its slot with `by_slot`, as the propaganda's list asks), else the name
// alone. -1 where there is
// none (the "immune" message) or the choice is cancelled; `found` says
// which.
int32_t choose_city(Cpu& c, uint32_t depth, const Espionage& e, int32_t target, int32_t m, bool costs, bool by_slot, uint32_t prompt,
                    uint32_t immune_text, Members members, bool set_text, bool& found) {
	const uint32_t popup = c.esp - popup_at;
	construct_popup(c, depth, popup);
	text_param(c, depth, 0, city_at(c, capital(c, target)).name().addr);
	if (set_text)
		civ3::method_at(c, depth, civ3_popup_form_set_text, popup, {globals::script_path, prompt, none, 0, Popup::cancel, 0});
	else
		civ3::method_at(c, depth, civ3_popup_set_text_key, popup, {globals::script_path, prompt, none, 0, Popup::cancel});
	int32_t count = 0;
	const civ3::IdList cities = civ3::the_city_list(c);
	for (int32_t id = 0; id <= cities.last(); ++id) {
		const City city = city_at(c, id);
		if (!city || city.owner() == e.owner() || city.owner() != target) continue;
		const civ3::Map map = civ3::the_map(c);
		const int32_t index = static_cast<int32_t>(
			(u32(map.width() >> 1) * u32(int32_t{city.y()}) + ((u32(city.x()) & 0xFFFF) >> 1)) & 0xFFFF);
		const civ3::Tile tile = civ3::direct_at<civ3::map::tile>(c, depth, map, index);
		if (!(tile.explored() & bit(player_at(c, e.owner()).id()))) continue;
		if (immune(c, city.owner(), m)) continue;
		++count;
		if (costs) {
			rc::wr8(c.mem, globals::temp_str, 0);
			choice_text(c, depth, e, city.name().addr, m, by_slot ? id : city.id(), digits_at);
			civ3::method_at(c, depth, civ3_popup_add_choice, Popup(c, popup).choices().addr, {globals::temp_str, u32(id)});
		} else {
			civ3::method_at(c, depth, civ3_popup_add_choice, Popup(c, popup).choices().addr, {city.name().addr, u32(id)});
		}
	}
	int32_t chosen = -1;
	found = count != 0;
	if (!found)
		tell_immune(c, depth, civ3::call_at(c, depth, civ3_get_popup_form), target, immune_text);
	else
		chosen = static_cast<int32_t>(civ3::method_at(c, depth, civ3_popup_show, popup, {0, 0}));
	destruct_popup(c, depth, popup, members);
	return chosen;
}

} // namespace

namespace civ3::espionage {

int32_t cost(rc::Cpu& c, Espionage e, int32_t m, int32_t id) {
	constexpr uint32_t cost_depth = 0x14;
	const City city = city_at(c, id);
	if (!city) return 0;
	const int32_t size = city.population().size();
	int32_t base = 0;
	switch (m) {
	case mission::establish_embassy: base = plus(record(c, m).base_cost(), size); break;
	case mission::investigate_city: base = times(record(c, m).base_cost(), size); break;
	case mission::steal_tech: {
		const auto sizes = Ptr<biq::WorldSize>(c.mem, globals::scenario_world_sizes);
		const int32_t rate = sizes[u32(the_map(c).world().world_size())].tech_rate();
		base = times(times(of<int32_t>(c, globals::players_tech_count, city.owner()), rate), record(c, m).base_cost()) / 100;
		break;
	}
	case mission::steal_world_map: {
		const Map map = the_map(c);
		base = times(plus(map.width(), map.height()) / 2, record(c, m).base_cost());
		break;
	}
	case mission::plant_spy: base = record(c, m).base_cost(); break;
	case mission::steal_plans: base = times(of<int32_t>(c, globals::players_unit_count, city.owner()), record(c, m).base_cost()); break;
	case mission::propaganda: {
		const int32_t v = times(record(c, m).base_cost(), size);
		const auto culture = [&](int32_t q) { return int32_t{of<int32_t>(c, globals::players_culture + 0x20, q)}; };
		const int32_t treasuries =
			quotient(c, times(v / 2, treasury(c, city.owner())), treasury(c, e.owner()), "espionage_cost");
		const int32_t cultures = quotient(c, times(culture(city.owner()), v), culture(e.owner()), "espionage_cost");
		base = plus(cultures, plus(v, treasuries));
		break;
	}
	case mission::sabotage_production: base = times(record(c, m).base_cost(), city.shields()); break;
	case mission::expose_spy: base = record(c, m).base_cost(); break;
	default: break;
	}
	call_at(c, cost_depth, civ3_find_nearest_city, {u32(int32_t{city.x()}), u32(int32_t{city.y()}), u32(e.owner()), none, none, none, 0});
	const auto most = [&](uint32_t k) { return int32_t{Field<int32_t>(c.mem, globals::scenario_city_level_max_size + 4 * k)}; };
	const int32_t level = size > most(1) ? 2 : size > most(0) ? 1 : 0;
	base = plus(base, times(level + 1, Field<int32_t>(c.mem, globals::nearest_city_distance)));
	const int32_t natives = static_cast<int32_t>(
		method_at(c, cost_depth, civ3_city_count_citizens_of_race, city.addr, {u32(of<int32_t>(c, globals::players_race, e.owner()))}));
	return quotient(c, times(plus(minus(times(size, 2), natives), 1), base),
	                plus(times(city.population().size(), 2), 1), "espionage_cost");
}

int32_t choose_level(rc::Cpu& c, Espionage e, int32_t m, int32_t city, gaddr<int32_t> cost, gaddr<int32_t> chance,
                     gaddr<EspionageChoice> choice) {
	constexpr uint32_t depth = 0x26d0;
	const int32_t full = direct_at<espionage::cost>(c, depth, e, m, city);
	const int32_t base = e.kind() == kind_diplomat ? diplomat_chance : spy_chance;
	int32_t level = ai_level;
	if (human(c, e.owner())) {
		if (choice.addr) {
			level = EspionageChoice{c.mem, choice.addr}.level();
			if (level < 0) return level;
		} else {
			if (e.owner() != screen_player(c)) return -1;
			// The original's code holds the percentages rather than the table.
			for (uint32_t k = 0; k < 3; ++k)
				call_at(c, depth, civ3_text_param_int, {k, u32(times(level_percent[k], full) / 100)});
			const uint32_t popup = c.esp - popup_at;
			construct_popup(c, depth, popup);
			c.ecx = popup;
			call_indirect_at(c, depth, Field<uint32_t>(c.mem, globals::popup_vtable + Popup::text_slot),
			                 {globals::script_path, globals::str_espionage_safety_level, none, 0, 0, 0});
			level = static_cast<int32_t>(method_at(c, depth, civ3_popup_show, popup, {0, 0}));
			destruct_popup(c, depth, popup, Members::arena_lists_1674);
			if (level < 0) return level;
		}
	}
	Field<int32_t>(c.mem, cost.addr) = times(table(c, globals::espionage_level_cost, level), full) / 100;
	const int32_t sum = plus(table(c, globals::espionage_level_chance, level), base);
	Field<int32_t>(c.mem, chance.addr) = sum < 0 ? 0 : sum > most_chance ? most_chance : sum;
	return level;
}

// A kind other than the two doubles the chance, as the original adds it to
// itself. The original's starts call carry_out with the ecx it leaves, `e`, which
// nothing here changes.
void set_up(rc::Cpu& c, Espionage e, int32_t chance, int32_t id, int32_t unknown_34, int32_t cost, int32_t m) {
	int32_t extra = chance;
	if (e.kind() == kind_diplomat || e.kind() == kind_spy) {
		const biq::Government g = government(c, of<int32_t>(c, globals::players_government, e.owner()));
		extra = table(c, globals::espionage_government_chance, e.kind() == kind_diplomat ? g.diplomat_level() : g.spy_level());
	}
	const int32_t sum = plus(extra, chance);
	e.chance() = static_cast<uint8_t>(sum < 0 ? 0 : sum > sure ? sure : sum);
	e.city() = id;
	e.city_owner() = Field<uint8_t>(c.mem, the_city_list(c).object(id) + offsetof(City::Layout, owner));
	e.unknown_34() = unknown_34;
	e.cost() = cost;
	e.mission() = m;
}

void carry_out(rc::Cpu& c, Espionage e) {
	constexpr uint32_t depth = 0xc;
	const uint32_t popup = call_at(c, depth, civ3_get_popup_form);
	if (!city_at(c, e.city())) return;
	const int32_t owner = e.owner();
	if (treasury(c, owner) < e.cost()) {
		if (owner != screen_player(c)) return;
		tell(c, depth, popup, globals::str_notenoughgold);
		return;
	}
	int32_t total = minus(treasury(c, owner), e.cost());
	if (total < 0) total = 0;
	const uint32_t time = civ3::platform_at<platform::timer::milliseconds>(c, depth);
	const int32_t key = total > 0 ? minus(static_cast<int32_t>(time % u32(total)), split_offset)
	                              : minus(static_cast<int32_t>(time % split_none), split_none_offset);
	of<int32_t>(c, globals::players_gold_key, owner) = key;
	of<int32_t>(c, globals::players_gold_rest, owner) = minus(total, key);
	switch (e.mission()) {
	case mission::establish_embassy: direct_at<espionage::establish_embassy>(c, depth, e); break;
	case mission::investigate_city: direct_at<espionage::investigate_city>(c, depth, e); break;
	case mission::steal_tech: direct_at<espionage::steal_tech>(c, depth, e); break;
	case mission::steal_world_map: direct_at<espionage::steal_world_map>(c, depth, e); break;
	case mission::plant_spy: direct_at<espionage::plant_spy>(c, depth, e); break;
	case mission::steal_plans: direct_at<espionage::steal_plans>(c, depth, e); break;
	case mission::propaganda: direct_at<espionage::spread_propaganda>(c, depth, e); break;
	case mission::sabotage_production: direct_at<espionage::sabotage_production>(c, depth, e); break;
	case mission::expose_spy: direct_at<espionage::expose_spy>(c, depth, e); break;
	default: break;
	}
	// From the entry esp, as the original's tail jump to it.
	method_at(c, 0, civ3_window_refresh, globals::main_gui);
}

bool start(rc::Cpu& c, Espionage e, int32_t m, int32_t target, gaddr<EspionageChoice> choice) {
	switch (m) {
	case mission::establish_embassy: return direct<start_embassy>(c, e, target, choice);
	case mission::investigate_city: return direct<start_investigation>(c, e, target, choice);
	case mission::steal_tech: return direct<start_tech_theft>(c, e, target, choice);
	case mission::steal_world_map: return direct<start_map_theft>(c, e, target, choice);
	case mission::plant_spy: return direct<start_planting>(c, e, target, choice);
	case mission::steal_plans: return direct<start_plans_theft>(c, e, target, choice);
	case mission::propaganda: return direct<start_propaganda>(c, e, target, choice);
	case mission::sabotage_production: return direct<start_sabotage>(c, e, target, choice);
	case mission::expose_spy: return direct<start_exposure>(c, e, target, choice);
	default: return false;
	}
}

// Against a player at peace without an embassy.
bool start_embassy(rc::Cpu& c, Espionage e, int32_t target, gaddr<EspionageChoice>) {
	return start_on_player(c, e, target, mission::establish_embassy, sure, globals::str_espionage_start_embassy,
	                       globals::str_espionage_no_embassies, [&](int32_t j) {
		                       return !of<uint8_t>(c, globals::players_at_war, e.owner(), u32(j)) &&
		                              !of<uint8_t>(c, globals::players_embassy, e.owner(), u32(j));
	                       });
}

// Only a person on the screen investigates; with the screen's choice, its
// city.
bool start_investigation(rc::Cpu& c, Espionage e, int32_t target, gaddr<EspionageChoice> choice) {
	constexpr uint32_t depth = 0x2738, popup_depth = 0x273c;
	int32_t id = -1;
	bool chose = true;
	if (e.owner() == screen_player(c)) {
		if (choice.addr) {
			id = EspionageChoice{c.mem, choice.addr}.city();
		} else {
			id = choose_city(c, popup_depth, e, target, mission::investigate_city, true, false, globals::str_espionage_start_investigation,
			                 globals::str_espionage_investigation_immune, Members::lists_1674, false, chose);
		}
	}
	if (!chose || !human(c, e.owner()) || e.owner() != screen_player(c) || id < 0) return false;
	const int32_t cost = direct_at<espionage::cost>(c, depth, e, mission::investigate_city, id);
	return go(c, depth, e, sure, id, cost, mission::investigate_city);
}

bool start_tech_theft(rc::Cpu& c, Espionage e, int32_t target, gaddr<EspionageChoice> choice) {
	return start_theft(c, e, target, choice, mission::steal_tech, globals::str_espionage_steal_tech_immune);
}

bool start_map_theft(rc::Cpu& c, Espionage e, int32_t target, gaddr<EspionageChoice> choice) {
	return start_theft(c, e, target, choice, mission::steal_world_map, globals::str_espionage_steal_map_immune);
}

// Against a player it has no spy in.
bool start_planting(rc::Cpu& c, Espionage e, int32_t target, gaddr<EspionageChoice>) {
	return start_on_player(c, e, target, mission::plant_spy, planting_chance, globals::str_espionage_start_planting,
	                       globals::str_espionage_no_civs_without_spies,
	                       [&](int32_t j) { return !of<uint8_t>(c, globals::players_spy, e.owner(), u32(j)); });
}

bool start_plans_theft(rc::Cpu& c, Espionage e, int32_t target, gaddr<EspionageChoice> choice) {
	return start_theft(c, e, target, choice, mission::steal_plans, globals::str_espionage_steal_plans_immune);
}

// An AI's city is its own choice (player_ai_propaganda_target); a person on
// the screen's, the screen's or the popup's. The chance is the scenario's
// culture opinion of the target's culture against its own, at no level.
bool start_propaganda(rc::Cpu& c, Espionage e, int32_t target, gaddr<EspionageChoice> choice) {
	constexpr uint32_t depth = 0x2734;
	int32_t id;
	if (!human(c, e.owner())) {
		id = static_cast<int32_t>(method_at(c, depth, civ3_player_ai_propaganda_target, player_at(c, e.owner()).addr, {u32(target)}));
	} else {
		if (e.owner() != screen_player(c)) return false;
		if (choice.addr) {
			id = EspionageChoice{c.mem, choice.addr}.city();
		} else {
			bool found;
			id = choose_city(c, depth, e, target, mission::propaganda, true, true, globals::str_espionage_start_propaganda,
			                 globals::str_espionage_propaganda_immune, Members::called, false, found);
		}
	}
	if (id < 0) return false;
	const int32_t owner = Field<uint8_t>(c.mem, the_city_list(c).object(id) + offsetof(City::Layout, owner));
	const int32_t cost = direct_at<espionage::cost>(c, depth, e, mission::propaganda, id);
	const auto culture = [&](int32_t q) { return u32(of<int32_t>(c, globals::players_culture + 0x20, q)); };
	const int32_t opinion = static_cast<int32_t>(
		method_at(c, depth, civ3_culture_opinion, globals::unknown_00a2a7e8, {culture(e.owner()), culture(owner)}));
	const int32_t chance = the_scenario(c).cultures()[u32(opinion)].propaganda_chance();
	return go(c, depth, e, chance, id, cost, mission::propaganda);
}

// An AI's city is its own choice (player_ai_sabotage_target); a person on
// the screen's, the screen's or the popup's (by name). At a level. The
// frame is each original's, as the theft's is.
bool start_sabotage(rc::Cpu& c, Espionage e, int32_t target, gaddr<EspionageChoice> choice) {
	constexpr uint32_t depth = 0x26e8;
	int32_t id = -1;
	bool chose = true;
	if (e.owner() == screen_player(c)) {
		if (choice.addr)
			id = EspionageChoice{c.mem, choice.addr}.city();
		else
			id = choose_city(c, depth, e, target, mission::sabotage_production, false, false, globals::str_espionage_start_sabotage,
			                 globals::str_espionage_sabotage_immune, Members::lists_1468, true, chose);
		if (!chose) return false;
	}
	if (!human(c, e.owner()))
		id = static_cast<int32_t>(method_at(c, depth, civ3_player_ai_sabotage_target, player_at(c, e.owner()).addr, {u32(target)}));
	else if (e.owner() != screen_player(c))
		return false;
	if (id < 0) return false;
	const gaddr<int32_t> cost{c.esp - 0x26d0}, chance{c.esp - 0x26d4};
	if (direct_at<choose_level>(c, depth, e, mission::sabotage_production, id, cost, chance, choice) < 0) return false;
	return go(c, depth, e, Field<int32_t>(c.mem, chance.addr), id, Field<int32_t>(c.mem, cost.addr), mission::sabotage_production);
}

// A person on the screen whose target is itself chooses among the players
// in the game it has contact with whose government is not immune, by name.
// Against the capital, at a level.
bool start_exposure(rc::Cpu& c, Espionage e, int32_t target, gaddr<EspionageChoice> choice) {
	constexpr uint32_t depth = 0x26d4, popup_depth = 0x26d8;
	if (e.owner() == screen_player(c) && target == e.owner()) {
		const uint32_t popup = c.esp - popup_at;
		construct_popup(c, popup_depth, popup);
		method_at(c, popup_depth, civ3_popup_form_set_text, popup,
		          {globals::script_path, globals::str_espionage_start_exposure, none, 0, Popup::cancel, 0});
		int32_t count = 0;
		for (int32_t j = 1; j < int32_t{Player::count}; ++j) {
			const Player q = player_at(c, j);
			if (j == e.owner() || !(the_game(c).player_bits() & bit(q.id()))) continue;
			if (!(of<uint32_t>(c, globals::players_contact, e.owner(), u32(j) * 4) & 1)) continue;
			if (government(c, q.government()).immune_to() == mission::expose_spy) continue;
			++count;
			method_at(c, popup_depth, civ3_popup_add_choice, Popup(c, popup).choices().addr,
			          {method_at(c, popup_depth, civ3_player_civ_formal_name, q.addr, {none, none}), u32(j)});
		}
		if (count == 0) {
			tell_immune(c, popup_depth, call_at(c, popup_depth, civ3_get_popup_form), target, globals::str_espionage_exposure_immune);
			target = -1;
		} else {
			target = static_cast<int32_t>(method_at(c, popup_depth, civ3_popup_show, popup, {0, 0}));
		}
		destruct_popup(c, popup_depth, popup, Members::called);
	}
	if (target < 0) return false;
	const gaddr<int32_t> cost{c.esp - 0x26c4}, chance{c.esp - 0x26c8};
	if (direct_at<choose_level>(c, depth, e, mission::expose_spy, capital(c, target), cost, chance, choice) < 0) return false;
	return go(c, depth, e, Field<int32_t>(c.mem, chance.addr), capital(c, target), Field<int32_t>(c.mem, cost.addr),
	          mission::expose_spy);
}

// The diplomat's and the spy's slot 0x14 (Espionage::can_act): the diplomat
// acts for an owner with a capital and a tech of flag 1 [guess: Writing],
// the spy for one with a small wonder of flag 0x80 (the intelligence
// agency); neither under the scenario's transition government (anarchy).
int32_t diplomat_can_act(Cpu& c, Espionage e) {
	constexpr uint32_t depth = 4;
	const int32_t owner = e.owner();
	if (of<int32_t>(c, globals::players_capital, owner) == -1) return 0;
	if (!direct_at<players::knows_tech_with_flags>(c, depth, player_at(c, owner), 1u)) return 0;
	return of<int32_t>(c, globals::players_government, e.owner()) != the_scenario(c).transition_government() ? 1 : 0;
}
int32_t spy_can_act(Cpu& c, Espionage e) {
	constexpr uint32_t depth = 4;
	if (direct_at<players::count_wonders_with_small_flag>(c, depth, player_at(c, e.owner()), 0x80u, City{c.mem, 0}) <= 0) return 0;
	return of<int32_t>(c, globals::players_government, e.owner()) != the_scenario(c).transition_government() ? 1 : 0;
}

// Whether e's kind of agent may run mission m against player q: one the
// ESPN record lets it run, and for the embassy and the planting the screen's
// own player (which the screen gives where there is none yet); else another,
// for a diplomat one it has an embassy with and isn't at war with, for a spy
// one it has a spy planted with.
bool can_run(Cpu& c, Espionage e, int32_t m, int32_t q) {
	const uint32_t kind = record(c, m).performed_by() & e.kind();
	if (!kind) return false;
	const int32_t owner = e.owner();
	if (m == mission::establish_embassy || m == mission::plant_spy) return q == owner;
	if (q == owner) return false;
	const auto with = [&](uint32_t global) { return of<uint8_t>(c, global, owner, u32(q)) != 0; };
	if (kind == 1 && with(globals::players_embassy) && !with(globals::players_at_war)) return true;
	return kind == 2 && with(globals::players_spy);
}

} // namespace civ3::espionage

namespace civ3::players {

void choose_espionage(rc::Cpu& c, Player p, Espionage e, int32_t q) {
	constexpr uint32_t depth = 0xc;
	const int32_t mood = static_cast<int32_t>(virtual_at(c, depth, p.addr, Player::mood_toward_slot, {u32(q), 0}));
	uint32_t n = u32(mood) < 5 ? mood_draws[mood] : 0;
	if (p.at_war()[u32(q)] || p.relations()[u32(q)][relation_spies_caught] > 0) n = u32(static_cast<int32_t>(n) / 2);
	const int32_t draw = direct_at<random::draw>(c, depth, the_game(c).random(), n) & 0xFFFF;
	const auto may = [&](int32_t m) { return (e.kind() & record(c, m).performed_by()) != 0 && !immune(c, q, m); };
	using namespace espionage;
	switch (draw) {
	case 0:
	case 1:
		if (may(mission::steal_tech) && p.tech_count() < of<int32_t>(c, globals::players_tech_count, q))
			direct_at<start>(c, depth, e, mission::steal_tech, q, gaddr<EspionageChoice>{0});
		break;
	case 2:
		if (may(mission::steal_world_map) && static_cast<int32_t>(virtual_at(c, depth, p.addr, Player::map_value_slot, {u32(q), 0})) > 0)
			direct_at<start>(c, depth, e, mission::steal_world_map, q, gaddr<EspionageChoice>{0});
		break;
	case 3:
		if (may(mission::steal_plans)) direct_at<start>(c, depth, e, mission::steal_plans, q, gaddr<EspionageChoice>{0});
		break;
	case 4:
	case 5:
		if (may(mission::propaganda)) direct_at<start>(c, depth, e, mission::propaganda, q, gaddr<EspionageChoice>{0});
		break;
	case 6:
	case 7:
		if (may(mission::sabotage_production)) direct_at<start>(c, depth, e, mission::sabotage_production, q, gaddr<EspionageChoice>{0});
		break;
	case 8:
	case 9:
		if (may(mission::expose_spy) && of<uint8_t>(c, globals::players_spy, q, u32(p.id())))
			direct_at<start>(c, depth, e, mission::expose_spy, q, gaddr<EspionageChoice>{0});
		break;
	default: break;
	}
}

} // namespace civ3::players

CIV3_ADAPTER(espionage_cost, civ3::espionage::cost);
CIV3_ADAPTER(espionage_can_run, civ3::espionage::can_run);
CIV3_ADAPTER(diplomat_can_act, civ3::espionage::diplomat_can_act);
CIV3_ADAPTER(spy_can_act, civ3::espionage::spy_can_act);
CIV3_ADAPTER(espionage_choose_level, civ3::espionage::choose_level);
CIV3_ADAPTER(espionage_set_up, civ3::espionage::set_up);
CIV3_ADAPTER(espionage_carry_out, civ3::espionage::carry_out);
CIV3_ADAPTER(espionage_start, civ3::espionage::start);
CIV3_ADAPTER(espionage_start_embassy, civ3::espionage::start_embassy);
CIV3_ADAPTER(espionage_start_investigation, civ3::espionage::start_investigation);
CIV3_ADAPTER(espionage_start_tech_theft, civ3::espionage::start_tech_theft);
CIV3_ADAPTER(espionage_start_map_theft, civ3::espionage::start_map_theft);
CIV3_ADAPTER(espionage_start_planting, civ3::espionage::start_planting);
CIV3_ADAPTER(espionage_start_plans_theft, civ3::espionage::start_plans_theft);
CIV3_ADAPTER(espionage_start_propaganda, civ3::espionage::start_propaganda);
CIV3_ADAPTER(espionage_start_sabotage, civ3::espionage::start_sabotage);
CIV3_ADAPTER(espionage_start_exposure, civ3::espionage::start_exposure);
CIV3_ADAPTER(player_choose_espionage, civ3::players::choose_espionage);
