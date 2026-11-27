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

#include "civ3/engine/files.h"
#include "civ3/engine/native/snippets.h"
#include "civ3/engine/native/text_fields.h"
#include "civ3/ui/main_screen.h"
#include "civ3/guest/frame.h"
#include "civ3/game/map_queries.h"
#include "civ3/ui/aerial_view_parts.h"
#include "civ3/net/multiplayer.h"
#include "civ3/source_literals.h"
#include "civ3/game/map_queries.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/popup.h"
#include "civ3/guest/override.h"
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
#include "civ3/ui/game_popup.h"

namespace {
namespace source_literals {

CIV3_LITERAL(espionage_government_chance, int32_t[4], {
	-30, 0, 10, 25
});
CIV3_LITERAL(espionage_level_chance, int32_t[3], {
	-20, 0, 10
});
CIV3_LITERAL(espionage_level_cost, int32_t[3], {
	100, 150, 200
});
CIV3_STRING(str_espionage_exposure_immune, "ESPIONAGE_MISSION_EXPOSE_MOLE_IMMUNE");
CIV3_STRING(str_espionage_investigation_immune, "ESPIONAGE_MISSION_INVESTIGATE_CITY_IMMUNE");
CIV3_STRING(str_espionage_no_civs_without_spies, "ESPIONAGE_NO_CIVS_WITHOUT_MOLES");
CIV3_STRING(str_espionage_no_embassies, "ESPIONAGE_NO_EMBASSIES_AT_THIS_TIME");
CIV3_STRING(str_espionage_propaganda_immune, "ESPIONAGE_MISSION_INITIATE_PROPAGANDA_IMMUNE");
CIV3_STRING(str_espionage_sabotage_immune, "ESPIONAGE_MISSION_SABOTAGE_PRODUCTION_IMMUNE");
CIV3_STRING(str_espionage_safety_level, "ESPIONAGE_SAFETY_LEVEL");
CIV3_STRING(str_espionage_start_embassy, "ESPIONAGE_START_MISSION_ESTABLISH_EMBASSY");
CIV3_STRING(str_espionage_start_exposure, "ESPIONAGE_START_MISSION_EXPOSE_MOLE");
CIV3_STRING(str_espionage_start_investigation, "ESPIONAGE_START_MISSION_INVESTIGATE_CITY");
CIV3_STRING(str_espionage_start_planting, "ESPIONAGE_START_MISSION_PLANT_MOLE");
CIV3_STRING(str_espionage_start_propaganda, "ESPIONAGE_START_MISSION_INITIATE_PROPAGANDA");
CIV3_STRING(str_espionage_start_sabotage, "ESPIONAGE_START_MISSION_SABOTAGE_PRODUCTION");
CIV3_STRING(str_espionage_steal_map_immune, "ESPIONAGE_MISSION_STEAL_WORLD_MAP_IMMUNE");
CIV3_STRING(str_espionage_steal_plans_immune, "ESPIONAGE_MISSION_STEAL_PLANS_IMMUNE");
CIV3_STRING(str_espionage_steal_tech_immune, "ESPIONAGE_MISSION_STEAL_TECH_IMMUNE");

} // namespace source_literals
} // namespace

namespace {

using civ3::City;
using civ3::Espionage;
using civ3::EspionageChoice;
using namespace civ3;
using civ3::GamePopup;
using civ3::Player;
using civ3::Popup;
using civ3::gaddr;
namespace ui = civ3::ui;

constexpr uint32_t none = 0xFFFFFFFFu;
// The game popup a start builds on its stack, below the entry esp.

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
int32_t quotient(int32_t a, int32_t b, const char* fn) {
	if (b == 0 || (a == INT32_MIN && b == -1)) civ3::divide_error(fn);
	return a / b;
}

int32_t screen_player() { return civ3::the_main_screen().screen_player(); }
Player player_at(int32_t q) { return player(u32(q)); }
bool human(int32_t q) {
	return (civ3::the_game().human_players() & bit(civ3::player(q).id())) != 0;
}
City city_at(int32_t id) { return {civ3::the_city_list().object(id).as<City>()}; }
int32_t capital(int32_t q) { return civ3::player(q).capital(); }
civ3::biq::Government government(int32_t g) {
	return civ3::the_scenario().governments()[u32(g)];
}
// Whether player q's government is immune to a mission.
bool immune(int32_t q, int32_t m) {
	return government(civ3::player(q).government()).immune_to() == m;
}
civ3::biq::Espionage record(int32_t m) { return civ3::the_scenario().espionage()[u32(m)]; }
int32_t treasury(int32_t q) {
	return plus(civ3::player(q).gold_rest(), civ3::player(q).gold_key());
}
// An entry of one of the levels' tables, read past its end for an index out
// of range, as the original does.
int32_t table(gaddr<const int32_t> at, int32_t i) { return elements(at)[u32(i)]; }
bool multiplayer() { return static_cast<uint8_t>(civ3::net::is_multiplayer()) != 0; }
void text_param(uint32_t index, gaddr<char> text) {
	civ3::engine::text_param_string(index, text, static_cast<int32_t>(none), static_cast<int32_t>(none));
}

// A popup on the stack, as the original constructs it.
void construct_popup(GamePopup popup) { ui::construct_game_popup(popup); }
// Its destructor as each start inlines it (ui::GamePopupInlines): its
// choices' list's and lists' called, its choices' members' and its lists'
// arena parts' inlined, or its choices' members' only; or the destructor
// called (`called`).
enum class Members { lists_1468, arena_lists_1674, lists_1674, called };
void destruct_popup(GamePopup popup, Members members) {
	using ui::Inline;
	const GamePopup p = popup;
	switch (members) {
	case Members::lists_1468:
		ui::destruct_game_popup<ui::GamePopupInlines{}>(p);
		break;
	case Members::arena_lists_1674:
		ui::destruct_game_popup<ui::GamePopupInlines{Inline::once, Inline::once, Inline::once}>(p);
		break;
	case Members::lists_1674:
		ui::destruct_game_popup<ui::GamePopupInlines{Inline::once}>(p);
		break;
	case Members::called:
		ui::destroy_game_popup(p);
		break;
	}
}

// The game's popup with a text, shown.
void tell(Popup popup, gaddr<const char> text) {
	popup.set_script_text(civ3::script_path().ptr(), text, static_cast<int32_t>(none), 0, 0, 0);
	civ3::ui::popup_show(popup, 0, 0);
}
// A start's message that the target offers nothing, on the game's popup:
// its capital's name and its adjective.
void tell_immune(Popup popup, int32_t target, gaddr<const char> text) {
	text_param(0, city_at(capital(target)).name().ptr());
	text_param(1, players::civ_adjective(player_at(target)));
	tell(popup, text);
}
// The game's temporary string, appended to as the original inlines strcat.
void append(gaddr<const char> s) { civ3::bytes_of(temp_str()).strcat(Bytes(s)); }
// A choice's text, of a name and the mission's cost: "name (cost Gold)",
// the cost written by _itoa into the original's buffer, `at` below the
// entry esp.
void choice_text(const Espionage& e, civ3::gaddr<char> name, int32_t m, int32_t city, uint32_t) {
	append(name);
	append(::civ3::source_literals::str_space.ptr());
	append(::civ3::source_literals::str_open_paren.ptr());
	civ3::storage_t<char[16]> digits_storage{};
	const Text<16> digits = civ3::local_view<char[16]>(digits_storage);
	civ3::crt::write_decimal(digits.ptr().as<char>(), civ3::espionage::cost(e, m, city));
	append(digits.ptr());
	append(::civ3::source_literals::str_space.ptr());
	append(civ3::engine::text_buffer_check_ptr(civ3::the_text_buffer(), civ3::text_labels()[civ3::labels::gold / sizeof(uint32_t)].get()));
	append(::civ3::source_literals::str_close_paren.ptr());
}

// The mission set up and carried out, or in a network game a person's sent
// to the host.
bool go(const Espionage& e, int32_t chance, int32_t city, int32_t cost, int32_t m) {
	if (multiplayer() && human(e.owner())) {
		civ3::net::send_espionage(civ3::the_mp_object(), chance, city, none, cost, m, e.kind());
		return true;
	}
	civ3::espionage::set_up(e, chance, city, -1, cost, m);
	civ3::espionage::carry_out(e);
	return true;
}

// The starts on a player, the embassy's and the spy's planting: a person
// on the screen whose target is itself chooses among the players a filter
// passes ("no embassies", or "no civilizations without spies", where none
// does), at their capitals' cost; the mission runs against the capital at a
// set chance.
template <class Filter>
bool start_on_player(Espionage e, int32_t target, int32_t m, int32_t chance, gaddr<const char> prompt, gaddr<const char> nothing, Filter filter) {
	civ3::storage_t<GamePopup> game_popup_storage{};
	const GamePopup game_popup = civ3::local_view<GamePopup>(game_popup_storage);
	const Popup popup = game_popup.popup();
	if (e.owner() == screen_player() && target == e.owner()) {
		construct_popup(game_popup);
		civ3::ui::popup_form_set_text(popup, civ3::script_path().ptr(), prompt, static_cast<int32_t>(none), nullptr, Popup::cancel, nullptr);
		int32_t count = 0;
		for (int32_t j = 1; j < int32_t{Player::count}; ++j) {
			const Player q = player_at(j);
			if (j == e.owner() || !(civ3::the_game().player_bits() & bit(q.id())) || q.capital() == -1) continue;
			if (!(civ3::player(e.owner()).contact()[j] & 1) || !filter(j)) continue;
			if (government(q.government()).immune_to() == m) continue;
			++count;
			civ3::temp_str().bytes()[0] = 0;
			choice_text(e, players::civ_formal_name(q), m, q.capital(), digits_at);
			civ3::ui::popup_add_choice(popup.choices(), civ3::temp_str().ptr(), j);
		}
		if (count == 0) {
			tell(Popup(ui::get_popup_form()), nothing);
			target = -1;
		} else {
			target = civ3::ui::popup_show(popup, 0, 0);
		}
		destruct_popup(game_popup, Members::lists_1468);
	}
	if (target < 0) return false;
	const int32_t city = capital(target);
	const int32_t cost = civ3::espionage::cost(e, m, city);
	return go(e, chance, city, cost, m);
}

// The thefts of a tech, the world map and plans: against the target's
// capital, at the level the person, the screen or the AI chooses; a person
// on the screen is told of a government immune to them. The cost and chance
// are in the frame (the original keeps them in its argument slots of the
// target and the choice, which it has read by then). The calls are
// at each original's depth: the popups they build leave bytes of their
// frames, which may be unset, in object_arena.
bool start_theft(Espionage e, int32_t target, gaddr<EspionageChoice> choice, int32_t m, gaddr<const char> immune_text) {
	const Popup popup = Popup(ui::get_popup_form());
	if (e.owner() == screen_player() && immune(target, m)) {
		tell_immune(popup, target, immune_text);
		return false;
	}
	civ3::storage_t<int32_t> chance_storage{};
	civ3::storage_t<int32_t> cost_storage{};
	const Local<int32_t> cost = civ3::local_view<int32_t>(cost_storage), chance = civ3::local_view<int32_t>(chance_storage);
	if (civ3::espionage::choose_level(e, m, capital(target), cost.ptr(), chance.ptr(), choice) < 0)
		return false;
	return go(e, chance, capital(target), cost, m);
}

// A person on the screen's choice of one of the target's cities that it
// has explored and that are not its own, whose government is not immune:
// "name (cost Gold)" with `costs` (the cost of the city by its id, or by
// its slot with `by_slot`, as the propaganda's list asks), else the name
// alone. -1 where there is
// none (the "immune" message) or the choice is cancelled; `found` says
// which.
int32_t choose_city(const Espionage& e, int32_t target, int32_t m, bool costs, bool by_slot, gaddr<const char> prompt, gaddr<const char> immune_text, Members members, bool set_text, bool& found) {
	civ3::storage_t<GamePopup> game_popup_storage{};
	const GamePopup game_popup = civ3::local_view<GamePopup>(game_popup_storage);
	const Popup popup = game_popup.popup();
	construct_popup(game_popup);
	text_param(0, city_at(capital(target)).name().ptr());
	if (set_text)
		civ3::ui::popup_form_set_text(popup, civ3::script_path().ptr(), prompt, static_cast<int32_t>(none), nullptr, Popup::cancel, nullptr);
	else
		civ3::ui::popup_set_text_key(popup, civ3::script_path().ptr(), prompt, static_cast<int32_t>(none), nullptr, Popup::cancel);
	int32_t count = 0;
	const civ3::IdList cities = civ3::the_city_list();
	for (int32_t id = 0; id <= cities.last(); ++id) {
		const City city = city_at(id);
		if (!city || city.owner() == e.owner() || city.owner() != target) continue;
		const civ3::Map map = civ3::the_map();
		const int32_t index = static_cast<int32_t>(
			(u32(map.width() >> 1) * u32(int32_t{city.y()}) + ((u32(city.x()) & 0xFFFF) >> 1)) & 0xFFFF);
		const civ3::Tile tile = civ3::map::tile(map, index);
		if (!(tile.explored() & bit(player_at(e.owner()).id()))) continue;
		if (immune(city.owner(), m)) continue;
		++count;
		if (costs) {
			civ3::temp_str().bytes()[0] = 0;
			choice_text(e, city.name().ptr(), m, by_slot ? id : city.id(), digits_at);
			civ3::ui::popup_add_choice(popup.choices(), civ3::temp_str().ptr(), id);
		} else {
			civ3::ui::popup_add_choice(popup.choices(), city.name().ptr(), id);
		}
	}
	int32_t chosen = -1;
	found = count != 0;
	if (!found)
		tell_immune(Popup(ui::get_popup_form()), target, immune_text);
	else
		chosen = civ3::ui::popup_show(popup, 0, 0);
	destruct_popup(game_popup, members);
	return chosen;
}

} // namespace

namespace civ3::espionage {

int32_t cost(Espionage e, int32_t m, int32_t id) {
	const City city = city_at(id);
	if (!city) return 0;
	const int32_t size = city.population().size();
	int32_t base = 0;
	switch (m) {
	case mission::establish_embassy: base = plus(record(m).base_cost(), size); break;
	case mission::investigate_city: base = times(record(m).base_cost(), size); break;
	case mission::steal_tech: {
		const auto sizes = civ3::the_scenario().world_sizes();
		const int32_t rate = sizes[u32(the_map().world().world_size())].tech_rate();
		base = times(times(civ3::player(city.owner()).tech_count(), rate), record(m).base_cost()) / 100;
		break;
	}
	case mission::steal_world_map: {
		const Map map = the_map();
		base = times(plus(map.width(), map.height()) / 2, record(m).base_cost());
		break;
	}
	case mission::plant_spy: base = record(m).base_cost(); break;
	case mission::steal_plans: base = times(civ3::player(city.owner()).unit_count(), record(m).base_cost()); break;
	case mission::propaganda: {
		const int32_t v = times(record(m).base_cost(), size);
		const auto culture = [&](int32_t q) { return int32_t{civ3::player(q).culture().total()}; };
		const int32_t treasuries =
			quotient(times(v / 2, treasury(city.owner())), treasury(e.owner()), "espionage_cost");
		const int32_t cultures = quotient(times(culture(city.owner()), v), culture(e.owner()), "espionage_cost");
		base = plus(cultures, plus(v, treasuries));
		break;
	}
	case mission::sabotage_production: base = times(record(m).base_cost(), city.shields()); break;
	case mission::expose_spy: base = record(m).base_cost(); break;
	default: break;
	}
	civ3::map::nearest_city(int32_t{city.x()}, int32_t{city.y()}, e.owner(), static_cast<int32_t>(none), static_cast<int32_t>(none), static_cast<int32_t>(none), civ3::City(0));
	const Array<Field<int32_t>, 3> most = ui::aerial::city_level_max_sizes();
	const int32_t level = size > most[1] ? 2 : size > most[0] ? 1 : 0;
	base = plus(base, times(level + 1, map::nearest_city_distance()));
	const int32_t natives = static_cast<int32_t>(
		static_cast<uint32_t>(civ3::cities::count_citizens_of_race(city, civ3::player(e.owner()).race())));
	return quotient(times(plus(minus(times(size, 2), natives), 1), base), plus(times(city.population().size(), 2), 1), "espionage_cost");
}

int32_t choose_level(Espionage e, int32_t m, int32_t city, gaddr<int32_t> cost, gaddr<int32_t> chance, gaddr<EspionageChoice> choice) {
	const int32_t full = espionage::cost(e, m, city);
	const int32_t base = e.kind() == kind_diplomat ? diplomat_chance : spy_chance;
	int32_t level = ai_level;
	if (human(e.owner())) {
		if (choice) {
			level = EspionageChoice{choice}.level();
			if (level < 0) return level;
		} else {
			if (e.owner() != screen_player()) return -1;
			// The original's code holds the percentages rather than the table.
			for (uint32_t k = 0; k < 3; ++k)
				civ3::engine::text_param_int(k, times(level_percent[k], full) / 100);
			civ3::storage_t<GamePopup> game_popup_storage{};
			const GamePopup game_popup = civ3::local_view<GamePopup>(game_popup_storage);
			const Popup popup = game_popup.popup();
			construct_popup(game_popup);
			// This call loads the base Popup's slot directly.
			class_method<int32_t(Popup, gaddr<const char>, gaddr<const char>, int32_t, uint32_t, uint32_t, uint32_t)>(CIV3_VTABLE(popup_vtable), Popup::text_slot)(popup, script_path().ptr(), ::source_literals::str_espionage_safety_level.ptr(), -1, 0, 0, 0);
			level = civ3::ui::popup_show(popup, 0, 0);
			destruct_popup(game_popup, Members::arena_lists_1674);
			if (level < 0) return level;
		}
	}
	deref(cost) = times(table(::source_literals::espionage_level_cost.ptr(), level), full) / 100;
	const int32_t sum = plus(table(::source_literals::espionage_level_chance.ptr(), level), base);
	deref(chance) = sum < 0 ? 0 : sum > most_chance ? most_chance : sum;
	return level;
}

// A kind other than the two doubles the chance, as the original adds it to
// itself. The original's starts call carry_out with the ecx it leaves, `e`, which
// nothing here changes.
void set_up(Espionage e, int32_t chance, int32_t id, int32_t unknown_34, int32_t cost, int32_t m) {
	int32_t extra = chance;
	if (e.kind() == kind_diplomat || e.kind() == kind_spy) {
		const biq::Government g = government(civ3::player(e.owner()).government());
		extra = table(::source_literals::espionage_government_chance.ptr(), e.kind() == kind_diplomat ? g.diplomat_level() : g.spy_level());
	}
	const int32_t sum = plus(extra, chance);
	e.chance() = static_cast<uint8_t>(sum < 0 ? 0 : sum > sure ? sure : sum);
	e.city() = id;
	e.city_owner() = city_at(id).owner().get();
	e.unknown_34() = unknown_34;
	e.cost() = cost;
	e.mission() = m;
}

void carry_out(Espionage e) {
	const Popup popup = Popup(ui::get_popup_form());
	if (!city_at(e.city())) return;
	const int32_t owner = e.owner();
	if (treasury(owner) < e.cost()) {
		if (owner != screen_player()) return;
		tell(popup, ::civ3::source_literals::str_notenoughgold.ptr());
		return;
	}
	int32_t total = minus(treasury(owner), e.cost());
	if (total < 0) total = 0;
	const uint32_t time = platform::timer::milliseconds();
	const int32_t key = total > 0 ? minus(static_cast<int32_t>(time % u32(total)), split_offset)
	                              : minus(static_cast<int32_t>(time % split_none), split_none_offset);
	civ3::player(owner).gold_key() = key;
	civ3::player(owner).gold_rest() = minus(total, key);
	switch (e.mission()) {
	case mission::establish_embassy: espionage::establish_embassy(e); break;
	case mission::investigate_city: espionage::investigate_city(e); break;
	case mission::steal_tech: espionage::steal_tech(e); break;
	case mission::steal_world_map: espionage::steal_world_map(e); break;
	case mission::plant_spy: espionage::plant_spy(e); break;
	case mission::steal_plans: espionage::steal_plans(e); break;
	case mission::propaganda: espionage::spread_propaganda(e); break;
	case mission::sabotage_production: espionage::sabotage_production(e); break;
	case mission::expose_spy: espionage::expose_spy(e); break;
	default: break;
	}
	// From the entry esp, as the original's tail jump to it.
	civ3::ui::window_refresh(civ3::the_main_gui().as<civ3::Form>());
}

bool start(Espionage e, int32_t m, int32_t target, gaddr<EspionageChoice> choice) {
	switch (m) {
	case mission::establish_embassy: return start_embassy(e, target, choice);
	case mission::investigate_city: return start_investigation(e, target, choice);
	case mission::steal_tech: return start_tech_theft(e, target, choice);
	case mission::steal_world_map: return start_map_theft(e, target, choice);
	case mission::plant_spy: return start_planting(e, target, choice);
	case mission::steal_plans: return start_plans_theft(e, target, choice);
	case mission::propaganda: return start_propaganda(e, target, choice);
	case mission::sabotage_production: return start_sabotage(e, target, choice);
	case mission::expose_spy: return start_exposure(e, target, choice);
	default: return false;
	}
}

// Against a player at peace without an embassy.
bool start_embassy(Espionage e, int32_t target, gaddr<EspionageChoice>) {
	return start_on_player(e, target, mission::establish_embassy, sure, ::source_literals::str_espionage_start_embassy.ptr(), ::source_literals::str_espionage_no_embassies.ptr(), [&](int32_t j) {
		                       return !civ3::player(e.owner()).at_war()[u32(j)] &&
		                              !civ3::player(e.owner()).embassy()[u32(j)];
	                       });
}

// Only a person on the screen investigates; with the screen's choice, its
// city.
bool start_investigation(Espionage e, int32_t target, gaddr<EspionageChoice> choice) {
	int32_t id = -1;
	bool chose = true;
	if (e.owner() == screen_player()) {
		if (choice) {
			id = EspionageChoice{choice}.city();
		} else {
			id = choose_city(e, target, mission::investigate_city, true, false, ::source_literals::str_espionage_start_investigation.ptr(), ::source_literals::str_espionage_investigation_immune.ptr(), Members::lists_1674, false, chose);
		}
	}
	if (!chose || !human(e.owner()) || e.owner() != screen_player() || id < 0) return false;
	const int32_t cost = espionage::cost(e, mission::investigate_city, id);
	return go(e, sure, id, cost, mission::investigate_city);
}

bool start_tech_theft(Espionage e, int32_t target, gaddr<EspionageChoice> choice) {
	return start_theft(e, target, choice, mission::steal_tech, ::source_literals::str_espionage_steal_tech_immune.ptr());
}

bool start_map_theft(Espionage e, int32_t target, gaddr<EspionageChoice> choice) {
	return start_theft(e, target, choice, mission::steal_world_map, ::source_literals::str_espionage_steal_map_immune.ptr());
}

// Against a player it has no spy in.
bool start_planting(Espionage e, int32_t target, gaddr<EspionageChoice>) {
	return start_on_player(e, target, mission::plant_spy, planting_chance, ::source_literals::str_espionage_start_planting.ptr(), ::source_literals::str_espionage_no_civs_without_spies.ptr(), [&](int32_t j) { return !civ3::player(e.owner()).spy()[u32(j)]; });
}

bool start_plans_theft(Espionage e, int32_t target, gaddr<EspionageChoice> choice) {
	return start_theft(e, target, choice, mission::steal_plans, ::source_literals::str_espionage_steal_plans_immune.ptr());
}

// An AI's city is its own choice (player_ai_propaganda_target); a person on
// the screen's, the screen's or the popup's. The chance is the scenario's
// culture opinion of the target's culture against its own, at no level.
bool start_propaganda(Espionage e, int32_t target, gaddr<EspionageChoice> choice) {
	int32_t id;
	if (!human(e.owner())) {
		id = civ3::players::ai_propaganda_target(player_at(e.owner()), target);
	} else {
		if (e.owner() != screen_player()) return false;
		if (choice) {
			id = EspionageChoice{choice}.city();
		} else {
			bool found;
			id = choose_city(e, target, mission::propaganda, true, true, ::source_literals::str_espionage_start_propaganda.ptr(), ::source_literals::str_espionage_propaganda_immune.ptr(), Members::called, false, found);
		}
	}
	if (id < 0) return false;
	const int32_t owner = city_at(id).owner().get();
	const int32_t cost = espionage::cost(e, mission::propaganda, id);
	const auto culture_total = [&](int32_t q) { return player_at(q).culture().total().get(); };
	const int32_t opinion = culture::opinion(culture::opinion_receiver().ptr(), culture_total(e.owner()), culture_total(owner));
	const int32_t chance = the_scenario().cultures()[u32(opinion)].propaganda_chance();
	return go(e, chance, id, cost, mission::propaganda);
}

// An AI's city is its own choice (player_ai_sabotage_target); a person on
// the screen's, the screen's or the popup's (by name). At a level. The
// frame is each original's, as the theft's is.
bool start_sabotage(Espionage e, int32_t target, gaddr<EspionageChoice> choice) {
	int32_t id = -1;
	bool chose = true;
	if (e.owner() == screen_player()) {
		if (choice)
			id = EspionageChoice{choice}.city();
		else
			id = choose_city(e, target, mission::sabotage_production, false, false, ::source_literals::str_espionage_start_sabotage.ptr(), ::source_literals::str_espionage_sabotage_immune.ptr(), Members::lists_1468, true, chose);
		if (!chose) return false;
	}
	if (!human(e.owner()))
		id = civ3::players::ai_sabotage_target(player_at(e.owner()), target);
	else if (e.owner() != screen_player())
		return false;
	if (id < 0) return false;
	civ3::storage_t<int32_t> chance_storage{};
	civ3::storage_t<int32_t> cost_storage{};
	const Local<int32_t> cost = civ3::local_view<int32_t>(cost_storage), chance = civ3::local_view<int32_t>(chance_storage);
	if (choose_level(e, mission::sabotage_production, id, cost.ptr(), chance.ptr(), choice) < 0) return false;
	return go(e, chance, id, cost, mission::sabotage_production);
}

// A person on the screen whose target is itself chooses among the players
// in the game it has contact with whose government is not immune, by name.
// Against the capital, at a level.
bool start_exposure(Espionage e, int32_t target, gaddr<EspionageChoice> choice) {
	if (e.owner() == screen_player() && target == e.owner()) {
		civ3::storage_t<GamePopup> game_popup_storage{};
		const GamePopup game_popup = civ3::local_view<GamePopup>(game_popup_storage);
		const Popup popup = game_popup.popup();
		construct_popup(game_popup);
		civ3::ui::popup_form_set_text(popup, civ3::script_path().ptr(), ::source_literals::str_espionage_start_exposure.ptr(), static_cast<int32_t>(none), nullptr, Popup::cancel, nullptr);
		int32_t count = 0;
		for (int32_t j = 1; j < int32_t{Player::count}; ++j) {
			const Player q = player_at(j);
			if (j == e.owner() || !(the_game().player_bits() & bit(q.id()))) continue;
			if (!(civ3::player(e.owner()).contact()[j] & 1)) continue;
			if (government(q.government()).immune_to() == mission::expose_spy) continue;
			++count;
			ui::popup_add_choice(popup.choices(), players::civ_formal_name(q).as<const char>(), j);
		}
		if (count == 0) {
			tell_immune(Popup(ui::get_popup_form()), target, ::source_literals::str_espionage_exposure_immune.ptr());
			target = -1;
		} else {
			target = civ3::ui::popup_show(popup, 0, 0);
		}
		destruct_popup(game_popup, Members::called);
	}
	if (target < 0) return false;
	civ3::storage_t<int32_t> chance_storage{};
	civ3::storage_t<int32_t> cost_storage{};
	const Local<int32_t> cost = civ3::local_view<int32_t>(cost_storage), chance = civ3::local_view<int32_t>(chance_storage);
	if (choose_level(e, mission::expose_spy, capital(target), cost.ptr(), chance.ptr(), choice) < 0) return false;
	return go(e, chance, capital(target), cost, mission::expose_spy);
}

// The diplomat's and the spy's slot 0x14 (Espionage::can_act): the diplomat
// acts for an owner with a capital and a tech of flag 1 [guess: Writing],
// the spy for one with a small wonder of flag 0x80 (the intelligence
// agency); neither under the scenario's transition government (anarchy).
int32_t diplomat_can_act(Espionage e) {
	const int32_t owner = e.owner();
	if (civ3::player(owner).capital() == -1) return 0;
	if (!players::knows_tech_with_flags(player_at(owner), 1u)) return 0;
	return civ3::player(e.owner()).government() != the_scenario().transition_government() ? 1 : 0;
}
int32_t spy_can_act(Espionage e) {
	if (players::count_wonders_with_small_flag(player_at(e.owner()), 0x80u, City{0}) <= 0) return 0;
	return civ3::player(e.owner()).government() != the_scenario().transition_government() ? 1 : 0;
}

// Whether e's kind of agent may run mission m against player q: one the
// ESPN record lets it run, and for the embassy and the planting the screen's
// own player (which the screen gives where there is none yet); else another,
// for a diplomat one it has an embassy with and isn't at war with, for a spy
// one it has a spy planted with.
bool can_run(Espionage e, int32_t m, int32_t q) {
	const uint32_t kind = record(m).performed_by() & e.kind();
	if (!kind) return false;
	const int32_t owner = e.owner();
	if (m == mission::establish_embassy || m == mission::plant_spy) return q == owner;
	if (q == owner) return false;
	const Player actor = player_at(owner);
	const uint32_t other = u32(q);
	if (kind == 1 && actor.embassy()[other] && !actor.is_at_war_with(other)) return true;
	return kind == 2 && actor.spy()[other];
}

} // namespace civ3::espionage

namespace civ3::players {

void choose_espionage(Player p, Espionage e, int32_t q) {
	const int32_t mood = static_cast<int32_t>(p.mood_toward(q, 0));
	uint32_t n = u32(mood) < 5 ? mood_draws[mood] : 0;
	if (p.at_war()[u32(q)] || p.relations()[u32(q)][relation_spies_caught] > 0) n = u32(static_cast<int32_t>(n) / 2);
	const int32_t draw = random::draw(the_game().random(), n) & 0xFFFF;
	const auto may = [&](int32_t m) { return (e.kind() & record(m).performed_by()) != 0 && !immune(q, m); };
	using namespace espionage;
	switch (draw) {
	case 0:
	case 1:
		if (may(mission::steal_tech) && p.tech_count() < civ3::player(q).tech_count())
			start(e, mission::steal_tech, q, gaddr<EspionageChoice>{nullptr});
		break;
	case 2:
		if (may(mission::steal_world_map) && static_cast<int32_t>(p.map_value(q, false)) > 0)
			start(e, mission::steal_world_map, q, gaddr<EspionageChoice>{nullptr});
		break;
	case 3:
		if (may(mission::steal_plans)) start(e, mission::steal_plans, q, gaddr<EspionageChoice>{nullptr});
		break;
	case 4:
	case 5:
		if (may(mission::propaganda)) start(e, mission::propaganda, q, gaddr<EspionageChoice>{nullptr});
		break;
	case 6:
	case 7:
		if (may(mission::sabotage_production)) start(e, mission::sabotage_production, q, gaddr<EspionageChoice>{nullptr});
		break;
	case 8:
	case 9:
		if (may(mission::expose_spy) && civ3::player(q).spy()[u32(p.id())])
			start(e, mission::expose_spy, q, gaddr<EspionageChoice>{nullptr});
		break;
	default: break;
	}
}

} // namespace civ3::players

