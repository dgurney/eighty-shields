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
using rc::Cpu;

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
int32_t quotient(Cpu& c, int32_t a, int32_t b, const char* fn) {
	if (b == 0 || (a == INT32_MIN && b == -1)) civ3::divide_error(c, fn);
	return a / b;
}
int32_t remainder(Cpu& c, int32_t a, int32_t b, const char* fn) {
	if (b == 0 || (a == INT32_MIN && b == -1)) civ3::divide_error(c, fn);
	return a % b;
}
uint32_t bit(int32_t id) { return 1u << (u32(id) & 31); }

int32_t screen_player(const Cpu& c) { return civ3::the_main_screen(c).screen_player(); }
bool player_in_game(const Cpu& c, int32_t id) { return (civ3::the_game(c).player_bits() & bit(id)) != 0; }
bool human(const Cpu& c, int32_t id) { return (civ3::the_game(c).human_players() & bit(id)) != 0; }
bool multiplayer(Cpu& c, uint32_t depth) { return static_cast<uint8_t>(civ3::direct_at<civ3::net::is_multiplayer>(c,
	depth)) != 0; }
uint32_t popup_flag(Cpu& c, uint32_t depth) { return multiplayer(c, depth) ? civ3::Popup::not_now : 0u; }

civ3::biq::Government government(const Cpu& c, int32_t g) {
	return civ3::the_scenario(c).governments()[u32(g)];
}
civ3::biq::Civilization civ_of(const Cpu& c, int32_t race) {
	return civ3::the_scenario(c).civilizations()[u32(race)];
}
City city_at(const Cpu& c, int32_t i) { return civ3::find_city(civ3::the_city_list(c), i); }
bool owns(const Player& p, const City& city) { return city && int32_t{city.owner()} == p.id(); }
// Each city of the player's, by the list's last slot as each call leaves it.
template <class F> void each_city(const Cpu& c, const Player& p, F f) {
	for (int32_t i = 0; i <= civ3::the_city_list(c).last(); ++i)
		if (const City city = city_at(c, i); owns(p, city)) f(city);
}

void summary(Cpu& c, uint32_t depth, uint32_t key) {
	civ3::direct_at<civ3::ui::main_gui_show_notice>(c, depth, civ3::MainGui(c, civ3::the_main_gui(c).addr), key,
		nullptr);
}
// The tile at a place, as the original inlines tile_at's index, and its
// territory.
Tile tile_at(Cpu& c, uint32_t depth, int32_t x, int32_t y) {
	const Map map = civ3::the_map(c);
	const int32_t index = static_cast<int32_t>((u32(map.width() >> 1) * u32(y) + ((u32(x) & 0xFFFF) >> 1)) & 0xFFFF);
	return civ3::direct_at<civ3::map::tile>(c, depth, map, index);
}
int32_t territory(Cpu& c, uint32_t depth, int32_t x, int32_t y) {
	return static_cast<int32_t>(static_cast<uint32_t>(::civ3::Tile(c, tile_at(c, depth, x, y).addr).get_territory_at(c, depth)) & 0xFF);
}

// The popup's destructor as the revolution's confirmation inlines it: its
// members' destructors called.
void destruct_popup(Cpu& c, uint32_t depth, civ3::GamePopup popup) {
	civ3::ui::destruct_game_popup<civ3::ui::GamePopupInlines{}>(c, depth, popup);
}

// Whether a unit counts in a war's weariness: one with an attack, a
// defence, a bombard without ability 3, or else unit_has_military_ability's
// (ability 0x10, or a bombard with ability 3), as the original tests them.
bool military(Cpu& c, uint32_t depth, const Unit& u) {
	if (civ3::direct_at<civ3::units::attack_strength>(c, depth, u) > 0) return true;
	if (civ3::direct_at<civ3::units::defence_strength>(c, depth, u) > 0) return true;
	const auto type = civ3::the_scenario(c).unit_types()[u32(u.type())];
	if (type.bombard_strength() > 0 && !civ3::direct_at<civ3::units::has_ability>(c, depth, u, civ3::biq::UnitType::cruise_missile)) return true;
	return static_cast<uint8_t>(civ3::direct_at<civ3::units::has_military_ability>(c, depth, civ3::Unit(c, u.addr))) != 0;
}

} // namespace

namespace civ3::players {

// The original calls the optimal number twice where the quotient is at
// most 3 and reads the city count again for the second.
int32_t anarchy_length(rc::Cpu& c, int32_t id) {
	if (static_cast<uint8_t>(civ_of(c, player(c, u32(id)).race()).has_trait_at(c, 4, trait_short_anarchy)))
		return least_anarchy;
	constexpr uint32_t depth = 0x10;
	const Game game = the_game(c);
	int32_t turns = plus(direct_at<random::draw>(c, depth, game.random(), anarchy_draw) & 0xFFFF, least_anarchy);
	turns = plus(turns, direct_at<random::draw>(c, depth, game.random(), anarchy_draw) & 0xFFFF);
	const Player p = player(c, u32(id));
	const auto for_cities = [&] {
		const int32_t count = player(c, u32(id)).city_count();
		return quotient(c, times(count, 3), direct_at<optimal_city_count>(c, depth, p), "player_anarchy_length");
	};
	int32_t extra = for_cities();
	if (extra > most_for_cities) extra = most_for_cities;
	else extra = for_cities();
	turns = plus(turns, extra);
	if (human(c, player(c, u32(id)).id())) return turns;
	const int32_t most =
		civ3::the_scenario(c).difficulties()[u32(game.difficulty())].max_government_transition();
	return most != 0 && most < turns ? most : turns;
}

// The old government is read before the new one is set, as the
// resettlement asks whether they differ.
void set_government(rc::Cpu& c, Player p, int32_t g) {
	constexpr uint32_t depth = 0x10;
	const int32_t old = p.government();
	p.government() = g;
	if (old != g && government(c, g).force_resettlement())
		each_city(c, p, [&](const City& city) { direct_at<cities::force_resettlement>(c, depth, city); });
	civ3::direct_at<civ3::players::recompute_auto_improvements>(c, depth, civ3::Player(c, p.addr));
	direct_at<recompute_maintenance>(c, depth, p);
	each_city(c, p, [&](const City& city) { direct_at<cities::recompute_yields_and_happiness>(c, depth, city); });
}

// The AI's choice is its vtable's; the person's, on the game's popup, of
// the governments but anarchy whose tech it knows or that need none (a tech
// of the count's index, which no one knows, rules one out). In a network
// game the network asks instead.
void choose_government(rc::Cpu& c, Player p) {
	constexpr uint32_t depth = 0x1c;
	const Popup popup{c, civ3::direct_at<civ3::ui::get_popup_form>(c, depth).addr};
	if (!human(c, p.id())) {
		const int32_t g = p.best_government_at(c, depth);
		if (g != -1) direct_at<set_government>(c, depth, p, g);
		return;
	}
	if (p.id() != screen_player(c)) return;
	if (multiplayer(c, depth)) {
		const civ3::MpObject deferred_owner = civ3::the_mp_object(c);
		deferred_owner.deferred_popup() = pending_choose_government;
		for (uint32_t k = 1; k < 5; ++k) deferred_owner.deferred_args()[k - 1] = static_cast<int32_t>(none);
		return;
	}
	popup.set_script_text_at(c, depth, civ3::script_path(c).addr, ::civ3::source_literals::str_change_government.ptr(), -1, 0, popup_flags_government, 0);
	const Scenario scenario = the_scenario(c);
	int32_t choices = 0;
	for (int32_t g = 0; g < scenario.government_count(); ++g) {
		if (g == scenario.transition_government()) continue;
		const int32_t tech = government(c, g).required_tech();
		if (tech != -1) {
			if (tech == civ3::the_scenario(c).tech_count()) continue;
			if (!(static_cast<uint32_t>(the_game(c).per_tech_1()[u32(tech)].get()) & bit(p.id()))) continue;
		}
		civ3::direct_at<civ3::ui::popup_add_choice>(c, depth, popup.choices().addr,
			government(c, g).name().addr, g);
		++choices;
	}
	if (choices == 0) return;
	const int32_t answer = civ3::direct_at<civ3::ui::popup_show>(c, depth,
		popup, 0, 0);
	if (answer >= 0) direct_at<set_government>(c, depth, p, answer);
}

// The choice is called from the entry esp, as the original's tail jump to
// it is.
void start_revolution(rc::Cpu& c, Player p) {
	constexpr uint32_t depth = 0xc;
	const Popup popup{c, civ3::direct_at<civ3::ui::get_popup_form>(c, depth).addr};
	const int32_t old = p.government();
	const int32_t anarchy = the_scenario(c).transition_government();
	if (anarchy == -1 || old == anarchy) return;
	direct_at<set_government>(c, depth, p, anarchy);
	const int32_t turns = direct_at<anarchy_length>(c, depth, p.id());
	if (turns <= 1) {
		direct<choose_government>(c, p);
		return;
	}
	p.anarchy_turns() = turns;
	if (p.id() != screen_player(c)) return;
	civ3::direct_at<civ3::engine::text_param_string>(c, depth, 0, government(c, old).name().addr,
		static_cast<int32_t>(none), static_cast<int32_t>(none));
	const uint32_t flag = popup_flag(c, depth);
	popup.set_script_text_at(c, depth, civ3::script_path(c).addr, ::source_literals::str_revolution.ptr(), -1, 0, flag, 0);
	civ3::direct_at<civ3::ui::popup_show>(c, depth, popup, 0, 0);
}

// The weariness of its wars: the mean over the players in the game it has
// contact with (0 for none) of its weariness toward those it is at war
// with.
int32_t war_weariness(rc::Cpu& c, Player p) {
	int32_t sum = 0, count = 0;
	for (int32_t q = 1; q < int32_t{Player::count}; ++q) {
		if (!player_in_game(c, player(c, u32(q)).id()) || !(p.contact()[u32(q)] & 1)) continue;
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
void update_war_weariness(rc::Cpu& c, Player p) {
	constexpr uint32_t depth = 0x2c;
	for (int32_t q = 1; q < int32_t{Player::count}; ++q) {
		if (!player_in_game(c, player(c, u32(q)).id())) continue;
		Field<int32_t> weariness = p.unknown_cb0()[u32(q)];
		if (!p.at_war()[u32(q)]) {
			if (p.mobilized() != mobilized && weariness > 0) weariness = times(weariness, 19) / 20;
			continue;
		}
		bool theirs_entered = false, ours_seen = false;
		weariness = plus(weariness, p.relations()[u32(q)][relation_weariness]);
		const int32_t other = player(c, u32(q)).relations()[u32(p.id())][relation_weariness];
		weariness = plus(weariness, other);
		const IdList units = the_unit_list(c);
		for (int32_t i = 0; i <= units.last(); ++i) {
			const Unit u = find_unit(units, i);
			if (!u || !military(c, depth, u)) continue;
			if (u.owner() == p.id() && territory(c, depth, u.x(), u.y()) == q) theirs_entered = true;
			const int32_t id = p.id();
			const int32_t seen =
				direct_at<units::has_ability>(c, depth, u, civ3::biq::UnitType::hidden_nationality) && id != -1 && id != 0 && id != u.owner()
					? 0
					: u.owner();
			if (seen == q && direct_at<units::is_visible_to>(c, depth, u, p.id(), 1) &&
			    territory(c, depth, u.x(), u.y()) == p.id())
				ours_seen = true;
		}
		if (theirs_entered) weariness = plus(weariness, 1);
		else if (!ours_seen && weariness > weariness_floor) weariness = weariness - 1;
		if (p.mobilized() == mobilized) weariness = plus(weariness, 1);
	}
	const Map map = the_map(c);
	for (int32_t t = 0; t < int32_t{map.tile_count()}; ++t) {
		const int32_t half = map.width() >> 1;
		const int32_t y = quotient(c, t, half, "player_update_war_weariness");
		const int32_t x = (y & 1) + remainder(c, t, half, "player_update_war_weariness") * 2;
		if (territory(c, depth, x, y) != p.id()) continue;
		const int32_t invader =
			civ3::direct_at<civ3::map::military_owner_at>(c, depth,
				static_cast<int32_t>(u32(x) & 0xFFFF), static_cast<int32_t>(u32(y) & 0xFFFF), p.id(), true);
		if (invader <= 0 || !p.at_war()[u32(invader)]) continue;
		for (int32_t r = 1; r < int32_t{Player::count}; ++r) {
			const Player ally = player(c, u32(r));
			if (r == p.id() || r == invader || !player_in_game(c, ally.id())) continue;
			const uint32_t treaty = p.treaties()[u32(r)];
			if (!(treaty & treaty_4) && !(treaty & treaty_1)) continue;
			if (ally.at_war()[u32(invader)]) continue;
			direct_at<declare_war>(c, depth, ally, invader, plus(p.id(), war_reason_offset));
		}
	}
}

// A golden age of the RULE's turns, none for 0, from this turn: its cities
// anew, the person's summary, and the replay's event at its capital.
void start_golden_age(rc::Cpu& c, Player p) {
	const int32_t turns = the_scenario(c).rules().golden_age_turns();
	if (turns == 0) return;
	p.golden_age_end() = plus(turns, the_game(c).turn());
	each_city(c, p, [&](const City& city) { direct_at<cities::recompute_yields_and_happiness>(c, 0x10, city); });
	if (p.id() == screen_player(c)) summary(c, 8, ::civ3::source_literals::str_summary_golden_age.ptr().addr);
	const City capital = city_at(c, p.capital());
	if (capital)
		direct_at<replay::add>(c, 8, the_replay(c), replay_golden_age, static_cast<uint8_t>(p.id()),
		                       capital.x(), capital.y(), gaddr<const char>(0), 0);
}

// A scientific age of 20 turns from this one, with the person's summary,
// or its end.
void set_science_age(rc::Cpu& c, Player p, bool start) {
	if (!start) {
		p.age_flags() = p.age_flags() & ~1u;
		return;
	}
	p.age_flags() = p.age_flags() | 1;
	p.science_age_end() = plus(the_game(c).turn(), science_age_turns);
	if (p.id() == screen_player(c)) summary(c, 0, ::source_literals::str_summary_science_age.ptr().addr);
}

// Each of its cities' upkeep, a turn off the loss of its capital, the end
// of a scientific age past its turn (the flag cleared whether or not it was
// set), and its airbases' airlifts of the turn cleared.
void update_cities_and_units(rc::Cpu& c, Player p) {
	constexpr uint32_t depth = 0x10;
	each_city(c, p, [&](const City& city) { civ3::direct_at<civ3::cities::do_upkeep>(c, depth,
		civ3::City(c, city.addr)); });
	if (p.capital_loss_turns() > 0) p.capital_loss_turns() = p.capital_loss_turns() - 1;
	const bool age = (p.age_flags() & 1) != 0;
	if (!age || the_game(c).turn() > p.science_age_end()) {
		if (age && p.id() == screen_player(c)) summary(c, depth, ::source_literals::str_summary_end_science_age.ptr().addr);
		p.age_flags() = p.age_flags() & ~1u;
	}
	const IdList bases = airbases(c);
	for (int32_t i = 0; i <= bases.last(); ++i) {
		const MapBuilding b{c, bases.object(i)};
		if (b && int32_t{b.owner()} == p.id()) civ3::direct_at<civ3::buildings::reset_airlift>(c, depth,
			civ3::MapBuilding(c, b.addr));
	}
}

} // namespace civ3::players

namespace civ3::cities {

// A city of a government that forces resettlement loses citizens by its
// size: 3 above the second level's largest size, 2 above the first's, else
// 1, and none that would leave it with none.
void force_resettlement(rc::Cpu& c, City city) {
	const int32_t size = city.population().size();
	const auto level_max = [&](uint32_t k) {
		return int32_t{the_scenario(c).rules().city_level_max_size()[k]};
	};
	const int32_t most = size > level_max(1) ? resettle_large : size > level_max(0) ? resettle_medium : resettle_small;
	for (int32_t lose = most; lose >= resettle_small; --lose)
		if (size > lose) {
			direct<remove_population>(c, city, lose, -1, false);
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
void confirm_revolution(rc::Cpu& c, gaddr<void> screen) {
	constexpr uint32_t depth = 0x26d4;
	const GamePopup popup_local = Frame(c).local<GamePopup>(0x26c0);
	const auto who = [&] { return MainScreen(c, screen.addr).screen_player().get(); };
	const Popup popup{c, civ3::direct_at<civ3::ui::get_popup_form>(c, depth).addr};
	const Scenario scenario = the_scenario(c);
	if (scenario.transition_government() == player(c, u32(who())).government()) {
		direct_at<engine::text_param_string>(c, depth, 0,
			direct_at<players::civ_noun>(c, depth, player(c, u32(who()))).as<const char>(), -1, -1);
		const uint32_t flag = popup_flag(c, depth);
		civ3::direct_at<civ3::ui::popup_form_set_text>(c, depth, popup, civ3::script_path(c).addr,
			::source_literals::str_already_revolting.ptr().addr, static_cast<int32_t>(none), 0, flag, 0);
		civ3::direct_at<civ3::ui::popup_show>(c, depth, popup, 0, 0);
		return;
	}
	int32_t open = 0;
	for (int32_t g = 0; g < scenario.government_count(); ++g)
		if (g != scenario.transition_government() &&
		    direct_at<players::has_tech>(c, depth, player(c, u32(who())), government(c, g).required_tech()))
			++open;
	if (open <= 1) {
		const uint32_t flag = popup_flag(c, depth);
		popup.set_script_text_at(c, depth, civ3::script_path(c).addr, ::source_literals::str_revolution_not_available.ptr(), -1, 0, flag, 0);
		civ3::direct_at<civ3::ui::popup_show>(c, depth, popup, 0, 0);
		return;
	}
	civ3::ui::construct_game_popup(c, depth, popup_local);
	net::set_base_script_text(c, depth, popup_local.popup(), ::source_literals::str_confirm_revolution.ptr());
	if (static_cast<uint32_t>(civ3::direct_at<civ3::ui::popup_show>(c, depth, popup_local.popup(), 0, 0)) == 0) {
		if (multiplayer(c, depth))
			direct_at<net::start_revolution>(c, depth, the_mp_object(c), who());
		else
			direct_at<players::start_revolution>(c, depth, player(c, u32(who())));
	}
	destruct_popup(c, depth, popup_local);
}

} // namespace civ3::main_screen

CIV3_ADAPTER(player_anarchy_length, civ3::players::anarchy_length);
CIV3_ADAPTER(player_set_government, civ3::players::set_government);
CIV3_ADAPTER(player_choose_government, civ3::players::choose_government);
CIV3_ADAPTER(player_start_revolution, civ3::players::start_revolution);
CIV3_ADAPTER(player_war_weariness, civ3::players::war_weariness);
CIV3_ADAPTER(player_update_war_weariness, civ3::players::update_war_weariness);
CIV3_ADAPTER(player_start_golden_age, civ3::players::start_golden_age);
CIV3_ADAPTER(player_set_science_age, civ3::players::set_science_age);
CIV3_ADAPTER(player_update_cities_and_units, civ3::players::update_cities_and_units);
CIV3_ADAPTER(city_force_resettlement, civ3::cities::force_resettlement);
CIV3_ADAPTER(main_screen_confirm_revolution, civ3::main_screen::confirm_revolution);
