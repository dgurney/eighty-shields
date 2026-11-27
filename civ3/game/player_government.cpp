// A player's government (civ3/include/civ3/game/player.h): the turns of
// anarchy a revolution takes, the revolution and the choice of a government
// after it, the change of government with its cities' resettlement, the
// person's revolution on the main screen, war weariness, and the golden and
// scientific ages with the cities' and units' upkeep of a turn.
//
// Its calls keep the original depths below the locals whose addresses it passes.

#include "civ3/guest/frame.h"
#include "civ3/net/mp_object.h"
#include "civ3/net/popup_text.h"
#include "civ3/game/replay.h"
#include "civ3/engine/native/snippets.h"
#include "civ3/ui/main_screen.h"
#include "civ3/game/source_literals.h"
#include "civ3/net/multiplayer.h"
#include "civ3/game/map_queries.h"
#include "civ3/ui/popup.h"
#include "civ3/source_literals.h"
#include "civ3/guest/override.h"
#include "civ3/game/biq/civilization.h"
#include "civ3/game/biq/difficulty.h"
#include "civ3/game/biq/game_rules.h"
#include "civ3/game/biq/government.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/city.h"
#include "civ3/game/game.h"
#include "civ3/game/id_list.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/random.h"
#include "civ3/game/scenario.h"
#include "civ3/game/tile.h"
#include "civ3/game/unit.h"
#include "civ3/net/senders.h"
#include "civ3/ui/game_popup.h"

namespace {
namespace source_literals {

CIV3_STRING(str_already_revolting, "ALREADYREVOLTING");
CIV3_STRING(str_confirm_revolution, "CONFIRMREVOLUTION");
CIV3_STRING(str_revolution, "REVOLUTION");
CIV3_STRING(str_revolution_not_available, "REVOLUTIONNOTAVAILABLE");
CIV3_STRING(str_summary_end_science_age, "SUMMARY_END_SCIENCE_AGE");
CIV3_STRING(str_summary_science_age, "SUMMARY_SCIENCE_AGE");

} // namespace source_literals
} // namespace

namespace {

using civ3::City;
using civ3::Field;
using civ3::IdList;
using civ3::Map;
using civ3::Player;
using civ3::Tile;
using civ3::Unit;
constexpr uint32_t none = 0xFFFFFFFFu;
// The civilizations' trait whose revolutions are of the least anarchy
// [guess: religious], and its turns; the draws of the rest, and the most
// that its cities over the optimal number add.
constexpr uint32_t trait_short_anarchy = 4;
constexpr int32_t least_anarchy = 2, most_for_cities = 3;
constexpr uint32_t anarchy_draw = 3;
// A city's sizes of the resettlement's levels.
constexpr int32_t resettle_large = 3, resettle_medium = 2, resettle_small = 1;
// The popup's flags of the choice of a government.
constexpr uint32_t popup_flags_government = 0x40;
// The network's pending message (the mp object's 0x2064 on), of a person's
// choice of a government.
constexpr uint32_t pending_choose_government = 2;
// The player's vtable slot of the AI's best government, and the main
// screen's player.
// A player's relation that adds to the war weariness [guess: the war's
// losses of a turn], the weariness below which it does not fall in a war,
// and a mobilized player's [guess: mobilization's value].
constexpr uint32_t relation_weariness = 14;
constexpr int32_t weariness_floor = 30, mobilized = 1;
// Treaties of others with whom a war is shared [guess: a military alliance
// and a mutual protection pact].
constexpr uint32_t treaty_1 = 1, treaty_4 = 4;
// The war declared on the invader's behalf: the reason's offset of the
// player for whom.
constexpr int32_t war_reason_offset = 2;
// A scientific age's turns, the replay's event of a golden age.
constexpr int32_t science_age_turns = 20;
constexpr uint32_t replay_golden_age = 0xe;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t plus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) + u32(b)); }
int32_t times(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) * u32(b)); }
int32_t quotient(int32_t a, int32_t b, const char* fn) {
	if (b == 0 || (a == INT32_MIN && b == -1)) civ3::divide_error(fn);
	return a / b;
}
int32_t remainder(int32_t a, int32_t b, const char* fn) {
	if (b == 0 || (a == INT32_MIN && b == -1)) civ3::divide_error(fn);
	return a % b;
}
uint32_t bit(int32_t id) { return 1u << (u32(id) & 31); }

int32_t screen_player() { return civ3::the_main_screen().screen_player(); }
bool player_in_game(int32_t id) { return (civ3::the_game().player_bits() & bit(id)) != 0; }
bool human(int32_t id) { return (civ3::the_game().human_players() & bit(id)) != 0; }
bool multiplayer() { return static_cast<uint8_t>(civ3::net::is_multiplayer()) != 0; }
uint32_t popup_flag() { return multiplayer() ? civ3::Popup::not_now : 0u; }

civ3::biq::Government government(int32_t g) {
	return civ3::the_scenario().governments()[u32(g)];
}
civ3::biq::Civilization civ_of(int32_t race) {
	return civ3::the_scenario().civilizations()[u32(race)];
}
City city_at(int32_t i) { return civ3::find_city(civ3::the_city_list(), i); }
bool owns(const Player& p, const City& city) { return city && int32_t{city.owner()} == p.id(); }
// Each city of the player's, by the list's last slot as each call leaves it.
template <class F> void each_city(const Player& p, F f) {
	for (int32_t i = 0; i <= civ3::the_city_list().last(); ++i)
		if (const City city = city_at(i); owns(p, city)) f(city);
}

void summary(civ3::gaddr<const char> key) {
	civ3::ui::main_gui_show_notice(civ3::the_main_gui(), key, nullptr);
}
// The tile at a place, as the original inlines tile_at's index, and its
// territory.
Tile tile_at(int32_t x, int32_t y) {
	const Map map = civ3::the_map();
	const int32_t index = static_cast<int32_t>((u32(map.width() >> 1) * u32(y) + ((u32(x) & 0xFFFF) >> 1)) & 0xFFFF);
	return civ3::map::tile(map, index);
}
int32_t territory(int32_t x, int32_t y) {
	return static_cast<int32_t>(static_cast<uint32_t>(tile_at(x, y).get_territory()) & 0xFF);
}

// The popup's destructor as the revolution's confirmation inlines it: its
// members' destructors called.
void destruct_popup(civ3::GamePopup popup) {
	civ3::ui::destruct_game_popup<civ3::ui::GamePopupInlines{}>(popup);
}

// Whether a unit counts in a war's weariness: one with an attack, a
// defence, a bombard without ability 3, or else unit_has_military_ability's
// (ability 0x10, or a bombard with ability 3), as the original tests them.
bool military(const Unit& u) {
	if (civ3::units::attack_strength(u) > 0) return true;
	if (civ3::units::defence_strength(u) > 0) return true;
	const auto type = civ3::the_scenario().unit_types()[u32(u.type())];
	if (type.bombard_strength() > 0 && !civ3::units::has_ability(u, civ3::biq::UnitType::cruise_missile)) return true;
	return static_cast<uint8_t>(civ3::units::has_military_ability(u)) != 0;
}

} // namespace

namespace civ3::players {

// The original calls the optimal number twice where the quotient is at
// most 3 and reads the city count again for the second.
int32_t anarchy_length(int32_t id) {
	if (static_cast<uint8_t>(civ_of(player(u32(id)).race()).has_trait(trait_short_anarchy)))
		return least_anarchy;
	const Game game = the_game();
	int32_t turns = plus(random::draw(game.random(), anarchy_draw) & 0xFFFF, least_anarchy);
	turns = plus(turns, random::draw(game.random(), anarchy_draw) & 0xFFFF);
	const Player p = player(u32(id));
	const auto for_cities = [&] {
		const int32_t count = player(u32(id)).city_count();
		return quotient(times(count, 3), optimal_city_count(p), "player_anarchy_length");
	};
	int32_t extra = for_cities();
	if (extra > most_for_cities) extra = most_for_cities;
	else extra = for_cities();
	turns = plus(turns, extra);
	if (human(player(u32(id)).id())) return turns;
	const int32_t most =
		civ3::the_scenario().difficulties()[u32(game.difficulty())].max_government_transition();
	return most != 0 && most < turns ? most : turns;
}

// The old government is read before the new one is set, as the
// resettlement asks whether they differ.
void set_government(Player p, int32_t g) {
	const int32_t old = p.government();
	p.government() = g;
	if (old != g && government(g).force_resettlement())
		each_city(p, [&](const City& city) { cities::force_resettlement(city); });
	civ3::players::recompute_auto_improvements(p);
	recompute_maintenance(p);
	each_city(p, [&](const City& city) { cities::recompute_yields_and_happiness(city); });
}

// The AI's choice is its vtable's; the person's, on the game's popup, of
// the governments but anarchy whose tech it knows or that need none (a tech
// of the count's index, which no one knows, rules one out). In a network
// game the network asks instead.
void choose_government(Player p) {
	const Popup popup{civ3::ui::get_popup_form()};
	if (!human(p.id())) {
		const int32_t g = p.best_government();
		if (g != -1) set_government(p, g);
		return;
	}
	if (p.id() != screen_player()) return;
	if (multiplayer()) {
		const civ3::MpObject deferred_owner = civ3::the_mp_object();
		deferred_owner.deferred_popup() = pending_choose_government;
		for (uint32_t k = 1; k < 5; ++k) deferred_owner.deferred_args()[k - 1] = static_cast<int32_t>(none);
		return;
	}
	popup.set_script_text(civ3::script_path().ptr(), ::civ3::source_literals::str_change_government.ptr(), -1, 0, popup_flags_government, 0);
	const Scenario scenario = the_scenario();
	int32_t choices = 0;
	for (int32_t g = 0; g < scenario.government_count(); ++g) {
		if (g == scenario.transition_government()) continue;
		const int32_t tech = government(g).required_tech();
		if (tech != -1) {
			if (tech == civ3::the_scenario().tech_count()) continue;
			if (!(static_cast<uint32_t>(the_game().per_tech_1()[u32(tech)].get()) & bit(p.id()))) continue;
		}
		civ3::ui::popup_add_choice(popup.choices(), government(g).name().ptr(), g);
		++choices;
	}
	if (choices == 0) return;
	const int32_t answer = civ3::ui::popup_show(popup, 0, 0);
	if (answer >= 0) set_government(p, answer);
}

// The choice is called from the entry esp, as the original's tail jump to
// it is.
void start_revolution(Player p) {
	const Popup popup{civ3::ui::get_popup_form()};
	const int32_t old = p.government();
	const int32_t anarchy = the_scenario().transition_government();
	if (anarchy == -1 || old == anarchy) return;
	set_government(p, anarchy);
	const int32_t turns = anarchy_length(p.id());
	if (turns <= 1) {
		choose_government(p);
		return;
	}
	p.anarchy_turns() = turns;
	if (p.id() != screen_player()) return;
	civ3::engine::text_param_string(0, government(old).name().ptr(), static_cast<int32_t>(none), static_cast<int32_t>(none));
	const uint32_t flag = popup_flag();
	popup.set_script_text(civ3::script_path().ptr(), ::source_literals::str_revolution.ptr(), -1, 0, flag, 0);
	civ3::ui::popup_show(popup, 0, 0);
}

// The weariness of its wars: the mean over the players in the game it has
// contact with (0 for none) of its weariness toward those it is at war
// with.
int32_t war_weariness(Player p) {
	int32_t sum = 0, count = 0;
	for (int32_t q = 1; q < int32_t{Player::count}; ++q) {
		if (!player_in_game(player(u32(q)).id()) || !(p.contact()[u32(q)] & 1)) continue;
		++count;
		if (p.at_war()[u32(q)]) sum = plus(sum, p.unknown_cb0()[u32(q)]);
	}
	return count > 0 ? sum / count : 0;
}

// Toward each player in the game: at war, the weariness grows by both
// sides' losses [guess], by one for a military unit of its in the other's
// territory, else falls by one above 30 unless a military unit of the
// other's that it sees is in its territory, and grows by one mobilized; at
// peace, unless mobilized, it falls by a twentieth. Then each military
// unit it sees of a player at war with it in its territory has the players
// of its alliances [guess] at peace with that player declare war.
void update_war_weariness(Player p) {
	for (int32_t q = 1; q < int32_t{Player::count}; ++q) {
		if (!player_in_game(player(u32(q)).id())) continue;
		Field<int32_t> weariness = p.unknown_cb0()[u32(q)];
		if (!p.at_war()[u32(q)]) {
			if (p.mobilized() != mobilized && weariness > 0) weariness = times(weariness, 19) / 20;
			continue;
		}
		bool theirs_entered = false, ours_seen = false;
		weariness = plus(weariness, p.relations()[u32(q)][relation_weariness]);
		const int32_t other = player(u32(q)).relations()[u32(p.id())][relation_weariness];
		weariness = plus(weariness, other);
		const IdList units = the_unit_list();
		for (int32_t i = 0; i <= units.last(); ++i) {
			const Unit u = find_unit(units, i);
			if (!u || !military(u)) continue;
			if (u.owner() == p.id() && territory(u.x(), u.y()) == q) theirs_entered = true;
			const int32_t id = p.id();
			const int32_t seen =
				units::has_ability(u, civ3::biq::UnitType::hidden_nationality) && id != -1 && id != 0 && id != u.owner()
					? 0
					: u.owner();
			if (seen == q && units::is_visible_to(u, p.id(), 1) &&
			    territory(u.x(), u.y()) == p.id())
				ours_seen = true;
		}
		if (theirs_entered) weariness = plus(weariness, 1);
		else if (!ours_seen && weariness > weariness_floor) weariness = weariness - 1;
		if (p.mobilized() == mobilized) weariness = plus(weariness, 1);
	}
	const Map map = the_map();
	for (int32_t t = 0; t < int32_t{map.tile_count()}; ++t) {
		const int32_t half = map.width() >> 1;
		const int32_t y = quotient(t, half, "player_update_war_weariness");
		const int32_t x = (y & 1) + remainder(t, half, "player_update_war_weariness") * 2;
		if (territory(x, y) != p.id()) continue;
		const int32_t invader =
			civ3::map::military_owner_at(static_cast<int32_t>(u32(x) & 0xFFFF), static_cast<int32_t>(u32(y) & 0xFFFF), p.id(), true);
		if (invader <= 0 || !p.at_war()[u32(invader)]) continue;
		for (int32_t r = 1; r < int32_t{Player::count}; ++r) {
			const Player ally = player(u32(r));
			if (r == p.id() || r == invader || !player_in_game(ally.id())) continue;
			const uint32_t treaty = p.treaties()[u32(r)];
			if (!(treaty & treaty_4) && !(treaty & treaty_1)) continue;
			if (ally.at_war()[u32(invader)]) continue;
			declare_war(ally, invader, plus(p.id(), war_reason_offset));
		}
	}
}

// A golden age of the RULE's turns, none for 0, from this turn: its cities
// anew, the person's summary, and the replay's event at its capital.
void start_golden_age(Player p) {
	const int32_t turns = the_scenario().rules().golden_age_turns();
	if (turns == 0) return;
	p.golden_age_end() = plus(turns, the_game().turn());
	each_city(p, [&](const City& city) { cities::recompute_yields_and_happiness(city); });
	if (p.id() == screen_player()) summary(::civ3::source_literals::str_summary_golden_age.ptr());
	const City capital = city_at(p.capital());
	if (capital)
		replay::add(the_replay(), replay_golden_age, static_cast<uint8_t>(p.id()), capital.x(), capital.y(), gaddr<const char>(nullptr), 0);
}

// A scientific age of 20 turns from this one, with the person's summary,
// or its end.
void set_science_age(Player p, bool start) {
	if (!start) {
		p.age_flags() = p.age_flags() & ~1u;
		return;
	}
	p.age_flags() = p.age_flags() | 1;
	p.science_age_end() = plus(the_game().turn(), science_age_turns);
	if (p.id() == screen_player()) summary(::source_literals::str_summary_science_age.ptr());
}

// Each of its cities' upkeep, a turn off the loss of its capital, the end
// of a scientific age past its turn (the flag cleared whether or not it was
// set), and its airbases' airlifts of the turn cleared.
void update_cities_and_units(Player p) {
	each_city(p, [&](const City& city) { civ3::cities::do_upkeep(city); });
	if (p.capital_loss_turns() > 0) p.capital_loss_turns() = p.capital_loss_turns() - 1;
	const bool age = (p.age_flags() & 1) != 0;
	if (!age || the_game().turn() > p.science_age_end()) {
		if (age && p.id() == screen_player()) summary(::source_literals::str_summary_end_science_age.ptr());
		p.age_flags() = p.age_flags() & ~1u;
	}
	const IdList bases = airbases();
	for (int32_t i = 0; i <= bases.last(); ++i) {
		const MapBuilding b{bases.object(i).as<MapBuilding>()};
		if (b && int32_t{b.owner()} == p.id()) civ3::buildings::reset_airlift(b);
	}
}

} // namespace civ3::players

namespace civ3::cities {

// A city of a government that forces resettlement loses citizens by its
// size: 3 above the second level's largest size, 2 above the first's, else
// 1, and none that would leave it with none.
void force_resettlement(City city) {
	const int32_t size = city.population().size();
	const auto level_max = [&](uint32_t k) {
		return int32_t{the_scenario().rules().city_level_max_size()[k]};
	};
	const int32_t most = size > level_max(1) ? resettle_large : size > level_max(0) ? resettle_medium : resettle_small;
	for (int32_t lose = most; lose >= resettle_small; --lose)
		if (size > lose) {
			remove_population(city, lose, -1, false);
			return;
		}
}

} // namespace civ3::cities

namespace civ3::main_screen {

// The screen player's request of a revolution: none in anarchy
// (ALREADYREVOLTING), none with no government but its own to go to
// (REVOLUTIONNOTAVAILABLE, counting the governments but anarchy whose tech
// it knows, its own among them), else confirmed on a popup on the stack,
// through the network in a network game. The popup's text is set through
// its vtable's slot, read from the vtable the original stores.
void confirm_revolution(gaddr<void> screen) {
	civ3::storage_t<GamePopup> popup_local_storage{};
	const GamePopup popup_local = civ3::local_view<GamePopup>(popup_local_storage);
	const auto who = [&] { return MainScreen(screen.as<MainScreen>()).screen_player().get(); };
	const Popup popup{civ3::ui::get_popup_form()};
	const Scenario scenario = the_scenario();
	if (scenario.transition_government() == player(u32(who())).government()) {
		engine::text_param_string(0, players::civ_noun(player(u32(who()))).as<const char>(), -1, -1);
		const uint32_t flag = popup_flag();
		civ3::ui::popup_form_set_text(popup, civ3::script_path().ptr(), ::source_literals::str_already_revolting.ptr(), static_cast<int32_t>(none), nullptr, flag, nullptr);
		civ3::ui::popup_show(popup, 0, 0);
		return;
	}
	int32_t open = 0;
	for (int32_t g = 0; g < scenario.government_count(); ++g)
		if (g != scenario.transition_government() &&
		    players::has_tech(player(u32(who())), government(g).required_tech()))
			++open;
	if (open <= 1) {
		const uint32_t flag = popup_flag();
		popup.set_script_text(civ3::script_path().ptr(), ::source_literals::str_revolution_not_available.ptr(), -1, 0, flag, 0);
		civ3::ui::popup_show(popup, 0, 0);
		return;
	}
	civ3::ui::construct_game_popup(popup_local);
	net::set_base_script_text(popup_local.popup(), ::source_literals::str_confirm_revolution.ptr());
	if (static_cast<uint32_t>(civ3::ui::popup_show(popup_local.popup(), 0, 0)) == 0) {
		if (multiplayer())
			net::start_revolution(the_mp_object(), who());
		else
			players::start_revolution(player(u32(who())));
	}
	destruct_popup(popup_local);
}

} // namespace civ3::main_screen

