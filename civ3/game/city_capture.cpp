// The taking of a city (civ3/include/civ3/game/city.h, player.h): a player's
// capture of a city (C3X's Leader_capture_city), the barbarians' raid that
// takes its place, the change of owner (C3X's Leader_do_capture_city), a city
// razed by its taker, the loser's new capital and lost spaceship, the
// citizens' resistance and the city's animation off the map. The original
// moves the link's constant strings into place inline.
//
// The original reads some of the players' fields through the player's
// address and others through the players_ globals of the first player's,
// indexed by a player: the game has each in one place, so the hand-written
// code's choice for a few (the loser's treasury in the gold taken) differs
// from the original's without effect. The locals whose addresses go to
// callees stay in frames of their own, and the calls are below them: the
// city order's type and id, the
// change of owner's copy of the city's CTPG, a sea's direction and
// neighbor_offset's offsets.

#include "civ3/engine/unit_art.h"
#include "civ3/game/native/audio_policy.h"
#include "civ3/guest/bytes.h"
#include "civ3/game/replay.h"
#include "civ3/net/layer_globals.h"
#include "civ3/net/screen_views.h"
#include "civ3/guest/frame.h"
#include "civ3/engine/native/snippets.h"
#include "civ3/engine/native/dataio.h"
#include "civ3/net/mp_object.h"
#include "civ3/ui/animator.h"
#include "civ3/engine/files.h"
#include "civ3/game/native/city.h"
#include "civ3/game/source_literals.h"
#include "civ3/net/multiplayer.h"
#include "civ3/game/map_queries.h"
#include "civ3/ui/main_screen.h"
#include "civ3/ui/map_view.h"
#include "civ3/source_literals.h"
#include "civ3/guest/override.h"
#include "civ3/game/biq/building.h"
#include "civ3/game/biq/civilization.h"
#include "civ3/game/biq/government.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/biq/worker_job.h"
#include "civ3/game/city.h"
#include "civ3/game/game.h"
#include "civ3/game/id_list.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/random.h"
#include "civ3/game/scenario.h"
#include "civ3/game/tile.h"
#include "civ3/game/unit.h"
#include "civ3/net/mp_queries.h"
#include "civ3/net/senders.h"
#include "civ3/ui/popup.h"

namespace {
namespace source_literals {

CIV3_STRING(str_barbarian_capture_city_gold, "BARBARIAN_CAPTURE_CITY_GOLD");
CIV3_STRING(str_barbarian_capture_city_population, "BARBARIAN_CAPTURE_CITY_POPULATION");
CIV3_STRING(str_barbarian_capture_city_production, "BARBARIAN_CAPTURE_CITY_PRODUCTION");
CIV3_STRING(str_barbarian_destroy_walls, "BARBARIAN_DESTROY_WALLS");
CIV3_STRING(str_city_lost_with_wonder, "CITY_LOST_WITH_WONDER");
CIV3_STRING(str_city_razed_with_wonder, "CITY_RAZED_WITH_WONDER");
CIV3_STRING(str_destroyedspaceship, "DESTROYEDSPACESHIP");
CIV3_STRING(str_lostspaceship, "LOSTSPACESHIP");
CIV3_STRING(str_resisters, "RESISTERS");
CIV3_STRING(str_seize_city_with_wonder, "SEIZE_CITY_WITH_WONDER");
CIV3_STRING(str_they_capture_city_gold, "THEY_CAPTURE_CITY_GOLD");
CIV3_STRING(str_they_convert_city, "THEY_CONVERT_CITY");
CIV3_STRING(str_they_convert_city_with_wonder, "THEY_CONVERT_CITY_WITH_WONDER");
CIV3_STRING(str_they_destroy_city_gold, "THEY_DESTROY_CITY_GOLD");
CIV3_STRING(str_they_raze_city_gold, "THEY_RAZE_CITY_GOLD");
CIV3_STRING(str_they_refused_to_convert_city, "THEY_REFUSED_TO_CONVERT_CITY");
CIV3_STRING(str_we_capture_city_gold, "WE_CAPTURE_CITY_GOLD");
CIV3_STRING(str_we_destroy_city_gold, "WE_DESTROY_CITY_GOLD");

} // namespace source_literals
} // namespace

namespace {

using civ3::City;
using civ3::gaddr;
using civ3::Citizen;
using civ3::CityCtpg;
using civ3::Field;
using civ3::Game;
using civ3::IdList;
using civ3::Map;
using civ3::Player;
using civ3::Ptr;
using civ3::Tile;
using civ3::Unit;
using civ3::biq::Building;
using civ3::biq::Civilization;
using civ3::biq::Government;
using civ3::biq::UnitType;
using civ3::biq::WorkerJob;
constexpr uint32_t none = 0xFFFFFFFFu;
// The barbarians' raid: the shields up to which it takes a citizen or gold
// rather than the production, and the sound of a raid (play_city_sound's
// 0; its 1 to 3 are a riot's).
constexpr int32_t raid_shields = 10;
constexpr uint32_t raid_sound = 0;
// The city's levels (city_size_level): a town, a city, a metropolis.
constexpr int32_t town = 0, city_level = 1;
// The unit types' special actions that double the gold taken [guess: which
// actions].
constexpr uint32_t plunders = 0x10080000;
// The game's flags of the score of cities taken and of the end of a player
// who loses as many cities as unknown_340[0] [guess: which modes], and
// unknown_340's points of a citizen taken and that count.
constexpr uint32_t score_games = 0x26000, elimination_games = 0x400;
constexpr uint32_t city_points = 8, cities_to_eliminate = 0;
// A player's relations with another (Player::relations) that a capture
// counts [guess: what they mean]: 13 and 14 the cities taken by force, 15 a
// conversion refused, 16 a city razed; and what a capture adds to them.
constexpr uint32_t taken_13 = 13, taken_14 = 14, refused = 15;
constexpr int32_t taken_weight = 0x10;
// The network object's pending message of a city converted (0x0074cfc4
// on): its kind, the city's id, the taker, the loser and -1;
// the kinds of a city with a wonder and of one without.
constexpr uint32_t pending_wonder = 0x1000, pending_plain = 0x800;
// The BLDG flags a change of owner asks: the palace's (removed with the
// capital), and the small wonders' (removed); and the chance in 4 of a
// building's survival lost to a city taken by force without its
// taker's citizens.
constexpr uint32_t palace = Building::center_of_empire, small_wonder = Building::small_wonder;
constexpr uint32_t sacked = 4;
// The city's status bits a change of owner clears [guess: what they are].
constexpr uint32_t status_cleared = 0x1f;
// The turns of grace from the culture flip of a city taken by force, and of
// one that changed hands otherwise.
constexpr int32_t grace_taken = 1, grace_other = 10;
// The replay's kind of a city taken.
constexpr uint32_t replay_taken = 4;
// The city's animation kind that a change of owner leaves [guess: what it
// is], and CTPG's byte that keeps it.
constexpr int32_t kept_animation = 0xb;
// The tiles around a city that the change of owner's refresh looks at, and
// the 288 the new capital counts.
constexpr int32_t area_tiles = 21, capital_tiles = 0x121;
// The roads of a city's tile.
constexpr uint32_t road = 1, road_and_railroad = 3;
constexpr int32_t railroad_job = 4;
// The class of sea units, and the seas a ship flees to its capital on
// (more tiles than this).
constexpr int32_t sea = 1, small_sea = 0x14;
// count_units_at's filter of the units a new capital counts [guess].
constexpr uint32_t capital_units = 4;
// The orders (Unit::State) of a unit of the loser's sent home.
constexpr int32_t no_orders = 0;
// The city order's kinds (City::OrderType).
constexpr int32_t order_improvement = 1, order_unit = 2;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t plus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) + u32(b)); }
int32_t minus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) - u32(b)); }
int32_t times(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) * u32(b)); }
uint32_t bit(int32_t id) { return 1u << (u32(id) & 31); }

Player player_of(int32_t p) { return civ3::player(u32(p)); }
int32_t screen_player() { return civ3::the_main_screen().screen_player(); }
bool multiplayer() { return static_cast<uint8_t>(civ3::net::is_multiplayer()) != 0; }
uint32_t network() { return multiplayer() ? civ3::Popup::not_now : 0u; }
bool human(int32_t id) { return (civ3::the_game().human_players() & bit(id)) != 0; }
Civilization civ_of(int32_t race) {
	return civ3::the_scenario().civilizations()[u32(race)];
}
Building building(int32_t b) { return civ3::the_scenario().buildings()[u32(b)]; }
int32_t building_count() { return civ3::the_scenario().building_count(); }
UnitType type_of(int32_t t) { return civ3::the_scenario().unit_types()[u32(t)]; }
int32_t level_size(uint32_t k) {
	return civ3::the_scenario().rules().city_level_max_size()[k];
}
// The city's level, as the original inlines city_size_level.
int32_t inlined_size_level(const City& city) {
	const int32_t size = city.population().size();
	return size > level_size(1) ? 2 : size > level_size(0) ? 1 : 0;
}
// A relation of `p` with another (Player::relations).
Field<int32_t> relation(const Player& p, int32_t other, uint32_t k) { return p.relations()[u32(other)][k]; }

// idiv's: a divide error for none and for the one quotient that does not fit.
int32_t quotient(int32_t a, int32_t b, const char* fn) {
	if (b == 0 || (a == INT32_MIN && b == -1)) civ3::divide_error(fn);
	return a / b;
}

void set_gold(const Player& p, int32_t total) {
	civ3::players::split_treasury(p.gold_key(), p.gold_rest(), total);
}
int32_t gold(const Player& p) { return plus(p.gold_rest(), p.gold_key()); }

void text_param(uint32_t index, gaddr<const char> text) {
	civ3::engine::text_param_string(index, text, static_cast<int32_t>(none), static_cast<int32_t>(none));
}
void int_param(uint32_t index, int32_t value) {
	civ3::engine::text_param_int(index, value);
}
// The leader's title of a player of its government and gender, as the
// original inlines player_leader_gender; the noun and adjective of its
// civilization, as it inlines player_civ_noun and player_civ_adjective.
gaddr<char> ruler_title(const Player& p) {
	const int32_t gender = p.custom_leader_name().bytes()[0] ? p.custom_gender().get()
	                                                                     : civ_of(p.race()).leader_gender().get();
	return civ3::biq::government::leader_title(civ3::biq::government::leader_title_receiver().ptr(), p.government(), gender);
}
gaddr<const char> noun(const Player& p) {
	if (p.custom_noun().bytes()[0]) return p.custom_noun().ptr();
	return civ_of(p.race()).get_noun();
}
gaddr<const char> adjective(const Player& p) {
	if (p.custom_adjective().bytes()[0]) return p.custom_adjective().ptr();
	return civ_of(p.race()).get_adjective();
}
// A raiding barbarian's tribe: the first RACE record's city names, 0x18
// bytes each.
gaddr<const char> tribe_name(const Unit& u) {
	return civ3::the_scenario().civilizations()[0].city_names()[u32(u.barbarian_tribe())].text().ptr();
}

// The popup's text through its virtual method, popup_form_set_text or
// popup_set_text_key, and its show.
void popup_text(::civ3::Popup popup, gaddr<const char> key) {
	const uint32_t flag = network();
	popup.set_script_text(civ3::script_path().ptr(), key, static_cast<int32_t>(none), 0, flag, 0);
}
void popup_form_text(civ3::Popup popup, gaddr<const char> key) {
	const uint32_t flag = network();
	civ3::ui::popup_form_set_text(popup, civ3::script_path().ptr(), key, static_cast<int32_t>(none), nullptr, flag, nullptr);
}
void popup_key(civ3::Popup popup, gaddr<const char> key) {
	const uint32_t flag = network();
	civ3::ui::popup_set_text_key(popup, civ3::script_path().ptr(), key, static_cast<int32_t>(none), nullptr, flag);
}
int32_t show(civ3::Popup popup) {
	return civ3::ui::popup_show(popup, 0, 0);
}

// The C runtime's strcat into the game's temporary string.
void append(gaddr<const char> s) {
	const civ3::Bytes text = civ3::bytes_of(civ3::temp_str()), source(s);
	text.strcat(source);
}
// The city's great wonders as a link in the temporary string, the text's
// fourth parameter: each wonder's link starts the string anew, so only the
// last one's is in it. Whether it has one.
bool wonders_param(const City& city) {
	bool any = false;
	for (int32_t b = 0; b < building_count(); ++b) {
		if ((building(b).characteristics() & 0xff & Building::wonder) != Building::wonder) continue;
		if (!civ3::cities::has_improvement(city, b, false)) continue;
		civ3::temp_str().bytes()[0] = 0;
		append(::civ3::source_literals::str_link_open.ptr());
		append(building(b).name().ptr());
		append(::civ3::source_literals::str_link_equals.ptr());
		append(building(b).civilopedia().ptr());
		append(::civ3::source_literals::str_link_close.ptr());
		any = true;
	}
	if (any) text_param(3, civ3::temp_str().ptr());
	return any;
}

// The loser's count of cities lost, and its end checked: in the game of
// elimination it is out with as many as the game's count.
void count_loss(const Player& loser, int32_t landmass, int32_t taker) {
	loser.cities_lost() += 1;
	const Game game = civ3::the_game();
	const bool out = (game.flags() & elimination_games) && loser.cities_lost() >= game.unknown_340()[cities_to_eliminate];
	civ3::players::check_elimination(loser, landmass, taker, out);
}

} // namespace

namespace civ3::players {

// The city order's type and id are below the entry esp, at -4 and -8.
bool capture_city(Player p, City city, Unit u, bool involuntary, bool converted) {

	civ3::storage_t<int32_t> order_id_storage{};
	civ3::storage_t<int32_t> order_type_storage{};
	const auto order_type = civ3::local_view<int32_t>(order_type_storage), order_id = civ3::local_view<int32_t>(order_id_storage);
	int32_t bonus = 0;
	const civ3::Popup popup(civ3::ui::get_popup_form());
	bool wonders = false;
	const int32_t owner = city.owner();
	const Tile here = map::tile_at(city.x(), city.y());
	const int32_t landmass = static_cast<int16_t>(here.get_landmass());
	const int32_t level = city.culture_level();
	const Player loser = player_of(owner);

	if (p.id() == 0) {
		if (!u) return true;
		const auto count_owners = [&] {
			return civ3::cities::count_citizens_of_race(city, civ3::player(owner).race());
		};
		const auto owner_gold = [&] {
			return plus(civ3::player(owner).gold_rest(),
			            civ3::player(owner).gold_key());
		};
		bool production = false;
		if (cities::size_level(city) <= town &&
		    civ3::cities::bombard_defence(city) > 0) {
			// The walls go.
			const int32_t b = civ3::cities::bombard_building(city, nullptr);
			if (b != -1 && owner == screen_player()) {
				text_param(0, ruler_title(loser));
				text_param(1, city.name().ptr());
				text_param(2, tribe_name(u));
				text_param(3, building(b).name().ptr());
				game::play_city_sound(raid_sound);
				popup_key(popup, ::source_literals::str_barbarian_destroy_walls.ptr());
				show(popup);
			}
		} else if (city.shields() > raid_shields || (count_owners() <= 1 && owner_gold() == 0)) {
			production = true;
		} else if (count_owners() > 1) {
			// A citizen.
			cities::remove_population(city, 1, civ3::player(owner).race(), false);
			if (owner == screen_player()) {
				text_param(0, city.name().ptr());
				text_param(1, tribe_name(u));
				popup_form_text(popup, ::source_literals::str_barbarian_capture_city_population.ptr());
				game::play_city_sound(raid_sound);
				show(popup);
			}
		} else {
			// The gold of a city of its owner's: at least 1 of what there is.
			int32_t taken = quotient(owner_gold(), civ3::player(owner).city_count(), "player_capture_city");
			if (taken == 0) taken = owner_gold() > 1 ? 1 : owner_gold();
			civ3::players::split_treasury(civ3::player(owner).gold_key(), civ3::player(owner).gold_rest(), minus(owner_gold(), taken));
			if (owner == screen_player()) {
				text_param(0, city.name().ptr());
				text_param(1, tribe_name(u));
				int_param(0, taken);
				popup_form_text(popup, ::source_literals::str_barbarian_capture_city_gold.ptr());
				game::play_city_sound(raid_sound);
				show(popup);
			}
		}
		if (production) {
			// The production: the shields, or what an order with none
			// costs.
			const auto cost = [&] { return civ3::cities::order_cost(city); };
			city.shields() = cost() > 0 ? 0 : cost();
			if (owner == screen_player()) {
				text_param(0, city.name().ptr());
				text_param(1, tribe_name(u));
				civ3::cities::get_order(city, order_type.ptr(), order_id.ptr());
				const int32_t type = order_type, id = order_id;
				if (type == order_improvement)
					text_param(2, building(id).name().ptr());
				else if (type == order_unit)
					text_param(2, type_of(id).name().ptr());
				popup_key(popup, ::source_literals::str_barbarian_capture_city_production.ptr());
				game::play_city_sound(raid_sound);
				show(popup);
			}
		}
		units::despawn(u, 0, false, false, false, false, false, false);
		return true;
	}

	if (multiplayer()) {
		const City listed(id_list::object(the_city_list(), city.id()).as<City>());
		if (listed) net::net_globals::city_flags()[u32(listed.id())] = 1;
		net::forget_city(the_mp_object(), city.id());
	}

	if (converted) {
		// The city's people go over to the taker: a person is asked, unless
		// in a network game, where the answer is a pending message; the AI
		// asks its accepts_converted_city.
		wonders = wonders_param(city);
		if (p.id() == screen_player()) {
			if (multiplayer()) {
				const MpObject mp = the_mp_object();
				mp.deferred_popup() = wonders ? pending_wonder : pending_plain;
				mp.deferred_args()[2] = owner;
				mp.deferred_args()[1] = p.id();
				mp.deferred_args()[0] = city.id();
				mp.deferred_args()[3] = -1;
				return false;
			}
			text_param(0, ruler_title(p));
			text_param(1, city.name().ptr());
			popup_form_text(popup, wonders ? ::civ3::source_literals::str_we_convert_city_with_wonder.ptr() : ::civ3::source_literals::str_we_convert_city.ptr());
			if (show(popup) == 1) {
				relation(loser, p.id(), refused) += 1;
				return false;
			}
			return do_capture_city(p, city, involuntary, converted);
		}
		if (!human(p.id()) && !static_cast<uint8_t>(p.accepts_converted_city(city))) {
			if (owner == screen_player()) {
				text_param(0, ruler_title(loser));
				text_param(1, city.name().ptr());
				text_param(2, adjective(p));
				text_param(3, noun(p));
				popup_form_text(popup, ::source_literals::str_they_refused_to_convert_city.ptr());
				show(popup);
			}
			relation(loser, p.id(), refused) += 1;
			return false;
		}
		if (human(p.id()) && multiplayer()) return false;
		if (owner == screen_player()) {
			text_param(0, ruler_title(loser));
			text_param(1, city.name().ptr());
			text_param(2, noun(p));
			popup_form_text(popup, wonders ? ::source_literals::str_they_convert_city_with_wonder.ptr() : ::source_literals::str_they_convert_city.ptr());
			show(popup);
		}
		return do_capture_city(p, city, involuntary, converted);
	}
	if (!involuntary) return do_capture_city(p, city, involuntary, converted);

	// Taken by force: the loser's counts of it, the score, and the gold.
	if (p.id() != 0 && civ3::player(owner).id() != 0 && owner != p.id()) {
		relation(loser, p.id(), taken_13) += taken_weight;
		civ3::players::set_relation(loser, u32(p.id()), taken_14, plus(relation(loser, p.id(), taken_14), taken_weight));
	}
	const Game game = the_game();
	if (game.flags() & score_games) {
		p.victory_points()[0] += times(game.unknown_340()[city_points], city.population().size());
		p.unknown_15b8()[3] += times(game.unknown_340()[city_points], city.population().size());
	}
	// All of the gold of a last city, else a share by its level, twice that
	// for a unit that plunders.
	int32_t taken;
	if (civ3::player(owner).city_count() == 1) {
		taken = gold(loser);
	} else {
		taken = quotient(gold(loser), civ3::player(owner).city_count(), "player_capture_city");
		const int32_t at = inlined_size_level(city);
		if (at == town)
			taken /= 2;
		else if (at == city_level)
			taken = times(taken, 3) / 4;
		if (u && (type_of(u.type()).actions()[UnitType::special_actions] & plunders)) bonus = taken;
	}
	set_gold(p, plus(plus(plus(p.gold_rest(), bonus), taken), p.gold_key()));
	set_gold(loser, minus(gold(loser), taken));

	// A city of none of the taker's citizens and none of its culture: a lone
	// citizen of the loser's in a city of the first cultural level is
	// destroyed with it, else the city loses a citizen.
	if (static_cast<uint32_t>(civ3::cities::count_citizens_of_race(city, p.race())) == 0 &&
	    city.culture()[u32(p.id())] == 0) {
		if (city.population().size() == 1) {
			if (civ3::cities::count_citizens_of_race(city, civ3::player(owner).race()) == 1 &&
			    level == 1) {
				if (p.id() == screen_player()) {
					text_param(0, ruler_title(p));
					text_param(1, city.name().ptr());
					int_param(0, plus(bonus, taken));
					popup_text(popup, ::source_literals::str_we_destroy_city_gold.ptr());
					show(popup);
				} else if (owner == screen_player()) {
					text_param(0, ruler_title(loser));
					text_param(1, city.name().ptr());
					text_param(2, noun(p));
					int_param(0, taken);
					popup_text(popup, ::source_literals::str_they_destroy_city_gold.ptr());
					show(popup);
				}
				cities::raze(city, p.id(), false);
				count_loss(loser, landmass, p.id());
				return false;
			}
		} else {
			if (p.id() != 0 && civ3::player(owner).id() != 0 && owner != p.id()) {
				relation(loser, p.id(), taken_13) += 1;
				relation(loser, p.id(), taken_14) += 1;
			}
			cities::remove_population(city, 1, -1, false);
		}
	}

	// Kept or razed: a person on the screen chooses, the AI by its razes_captured_city.
	wonders = wonders_param(city);
	if (p.id() == screen_player() && !multiplayer()) {
		text_param(0, ruler_title(p));
		text_param(1, city.name().ptr());
		int_param(0, plus(bonus, taken));
		popup_text(popup, wonders ? ::source_literals::str_seize_city_with_wonder.ptr() : ::source_literals::str_we_capture_city_gold.ptr());
		if (show(popup) != 1) return do_capture_city(p, city, involuntary, converted);
		raze_captured_city(p, city);
		count_loss(loser, landmass, p.id());
		return false;
	}
	if (!human(p.id()) && static_cast<uint8_t>(p.razes_captured_city(city))) {
		if (owner == screen_player()) {
			text_param(0, ruler_title(loser));
			text_param(1, city.name().ptr());
			text_param(2, noun(p));
			int_param(0, taken);
			popup_text(popup, wonders ? ::source_literals::str_city_razed_with_wonder.ptr() : ::source_literals::str_they_raze_city_gold.ptr());
			show(popup);
		}
		raze_captured_city(p, city);
		count_loss(loser, landmass, p.id());
		return false;
	}
	if (owner == screen_player()) {
		text_param(0, ruler_title(loser));
		text_param(1, city.name().ptr());
		text_param(2, noun(p));
		int_param(0, taken);
		popup_text(popup, wonders ? ::source_literals::str_city_lost_with_wonder.ptr() : ::source_literals::str_they_capture_city_gold.ptr());
		show(popup);
	}
	return do_capture_city(p, city, involuntary, converted);
}

// The copy of the city's CTPG is a local at -0x3c to -0xc, a sea's
// direction at -0x44 and neighbor_offset's offsets at -0x4c and -0x48.
bool do_capture_city(Player p, City city, bool involuntary, bool converted) {

	civ3::storage_t<CityCtpg> saved_storage{};
	const CityCtpg saved = civ3::local_view<CityCtpg>(saved_storage);
	civ3::storage_t<int32_t> direction_storage{};
	const auto direction = civ3::local_view<int32_t>(direction_storage);
	civ3::storage_t<int32_t> dy_storage{};
	civ3::storage_t<int32_t> dx_storage{};
	const auto dx = civ3::local_view<int32_t>(dx_storage), dy = civ3::local_view<int32_t>(dy_storage);

	// The city's CTPG is kept through the change and put back after it.
	civ3::game::city_ctpg_construct(saved);
	engine::dataio_assign(saved.io(), city.ctpg().io());
	saved.unknown_1c() = city.ctpg().unknown_1c();
	saved.unknown_20() = city.ctpg().unknown_20();
	saved.year() = city.ctpg().year();
	saved.infected() = city.ctpg().infected();
	saved.losses() = city.ctpg().losses();
	const int32_t owner = city.owner();
	const int32_t level = city.culture_level();
	const Tile here = map::tile_at(city.x(), city.y());
	const int32_t landmass = static_cast<int16_t>(here.get_landmass());
	const Player loser = player_of(owner);
	const auto has = [&](int32_t b) { return cities::has_improvement(city, b, false); };
	const auto remove = [&](int32_t b) { cities::add_or_remove_improvement(city, b, 0u, 0u); };
	const auto unprotected = [&](int32_t b) {
		return static_cast<uint8_t>(civ3::cities::has_unprotected_improvement(city, b)) != 0;
	};

	// The capital: the spaceship lost, the loser's new capital, the palace
	// gone.
	if (city.id() == civ3::player(owner).capital()) {
		lose_spaceship(loser, p.id());
		loser.capital_taker() = p.id();
		loser.capital_loss_turns() = 1;
		choose_capital(loser, city);
		for (int32_t b = 0; b < building_count(); ++b)
			if (has(b) && (building(b).flags() & palace)) remove(b);
	}
	// The buildings of culture go, and by force without the taker's
	// citizens a building in 4 more; the small wonders.
	for (int32_t b = 0; b < building_count(); ++b)
		if (unprotected(b) && building(b).culture() > 0) remove(b);
	if (involuntary && !converted &&
	    static_cast<uint32_t>(civ3::cities::count_citizens_of_race(city, p.race())) == 0) {
		for (int32_t b = 0; b < building_count(); ++b) {
			if (!unprotected(b)) continue;
			if ((random::draw(the_game().random(), sacked) & 0xffff) == 0) remove(b);
		}
	}
	for (int32_t b = 0; b < building_count(); ++b)
		if (has(b) && (building(b).characteristics() & 0xff & small_wonder) == small_wonder) remove(b);

	// The players' cities by landmass that it was [guess: their targets].
	const Game game = the_game();
	for (uint32_t k = 1; k < Player::count; ++k) {
		const Player q = player(k);
		if (!(game.player_bits() & bit(q.id()))) continue;
		if (q.unknown_1608()[u32(landmass)] == city.id()) q.unknown_1608()[u32(landmass)] = -1;
		if (q.unknown_160c()[u32(landmass)] == city.id()) q.unknown_160c()[u32(landmass)] = -1;
	}
	// The units it was the city of wake.
	const IdList units = the_unit_list();
	for (int32_t i = 0; i <= units.last(); ++i) {
		const Unit u = find_unit(units, i);
		if (u && u.ai_city() == city.id()) units::wake(u);
	}
	cities::set_production(city, 0, -1, 0u);

	// The counts of its buildings, cities and cities by landmass, and its
	// owner.
	for (int32_t b = 0; b < building_count(); ++b) {
		if (!has(b)) continue;
		Field<int16_t> lost = civ3::player(owner).building_counts()[u32(b)];
		if (lost > 0) lost -= 1;
		p.building_counts()[u32(b)] += 1;
	}
	civ3::player(owner).city_count() -= 1;
	p.city_count() += 1;
	loser.cities_on_landmass()[u32(landmass)] -= 1;
	p.cities_on_landmass()[u32(landmass)] += 1;
	city.owner() = static_cast<uint8_t>(p.id());

	// Its tile's roads, with the railroad where the taker knows its tech.
	const int32_t x = city.x(), y = city.y();
	const Map map = the_map();
	const int32_t index = static_cast<int32_t>((u32(map.width() >> 1) * u32(y) + ((u32(x) & 0xffff) >> 1)) & 0xffff);
	if (tile::road_bonus(map::tile(map, index))) {
		const auto jobs = civ3::the_scenario().worker_jobs();
		const bool railroad = has_tech(p, jobs[railroad_job].required_tech());
		map::tile(map, index).set_flags(0, railroad ? road_and_railroad : road, x, y);
	}

	// The loser's units there: by force they go; else they go home to its
	// capital, ships of a small sea to the sea near the city, and those left
	// go.
	for (int32_t i = 0; i <= units.last(); ++i) {
		const Unit u = find_unit(units, i);
		if (!u || u.x() != city.x() || u.y() != city.y() || u.owner() != owner) continue;
		if (units::containing_army(u)) continue;
		if (involuntary) {
			units::despawn(u, p.id(), false, false, false, false, false, false);
			continue;
		}
		const City capital = find_city(the_city_list(), civ3::player(owner).capital());
		if (capital) {
			units::set_state(u, no_orders);
			bool home = true;
			if (type_of(u.type()).unit_class() == sea) {
				const int32_t s = civ3::cities::largest_adjacent_sea(capital);
				if (s == -1 || map.continents()[u32(s)].tile_count() <= small_sea) {
					home = false;
					civ3::map::sea_direction(civ3::the_map(), int32_t{city.x()}, int32_t{city.y()}, owner, direction.ptr(), nullptr);
					const int32_t dir = direction;
					if (dir) {
						map::neighbor_offset(dir, dx.ptr(), dy.ptr());
						const int32_t nx = map::wrap_x(map, plus(city.x(), dx));
						const int32_t ny = map::wrap_y(map, plus(city.y(), dy));
						if (nx >= 0 && nx < map.width() && ny >= 0 && ny < map.height())
							units::move(u, nx, ny);
					}
				}
			}
			if (home) units::move(u, capital.x(), capital.y());
		}
		if (u.x() == city.x() && u.y() == city.y())
			units::despawn(u, owner, false, false, false, false, false, false);
	}
	if (multiplayer()) net::send_city(the_mp_object(), city.id(), 0);

	// The taker's first city is its capital, with the palace.
	if (p.city_count() == 1) {
		civ3::players::set_capital(p, city);
		for (int32_t b = 0; b < building_count(); ++b) {
			if (!(building(b).flags() & palace)) continue;
			cities::add_or_remove_improvement(city, b, 1u, 0u);
			break;
		}
	}
	civ3::players::recompute_auto_improvements(p);
	civ3::players::recompute_auto_improvements(loser);

	// Its fields anew: no food, no shields toward its new order, its grace,
	// the unhappiness of the draft and of rushing halved by force but
	// between people, its status bits, propaganda and CTPG.
	city.food() = 0;
	const auto cost = [&] { return civ3::cities::order_cost(city); };
	city.shields() = cost() > 0 ? 0 : cost();
	cities::set_flip_grace(city, involuntary && !converted ? grace_taken : grace_other);
	if (involuntary && (!human(p.id()) || !human(civ3::player(owner).id()))) {
		city.draft_unhappy_turns() = city.draft_unhappy_turns() / 2;
		city.rush_unhappy_turns() = city.rush_unhappy_turns() / 2;
	}
	city.status() &= ~status_cleared;
	city.propaganda_unhappy() = 0;
	// The original restores the saved DataIO fields and CTPG values while
	// retaining the city's vtable (player_do_capture_city at 0x00564800).
	const DataIO io = city.ctpg().io();
	io.last_error() = saved.io().last_error();
	io.fourcc() = saved.io().fourcc();
	io.size() = saved.io().size();
	io.reserved() = saved.io().reserved();
	io.block_begin() = saved.io().block_begin();
	io.block_end() = saved.io().block_end();
	city.ctpg().unknown_1c() = saved.unknown_1c();
	city.ctpg().unknown_20() = saved.unknown_20();
	city.ctpg().year() = saved.year();
	city.ctpg().infected() = saved.infected();
	city.ctpg().losses() = saved.losses();
	cities::release_animation(city, false);

	// Its governor, a network game's person's left to the network.
	if (multiplayer() && human(civ3::player(city.owner()).id())) {
		if (int32_t{city.owner()} == screen_player())
			net::send_city_owner(the_mp_object(), city.id(), screen_player());
	} else {
		cities::set_default_governor(city);
	}
	// Its culture: the loser's, with the GAME section's rule, else its own
	// income anew.
	if (civ3::the_scenario().game_setup().retain_culture()) {
		const int32_t kept = city.culture()[u32(owner)];
		city.culture()[u32(int32_t{city.owner()})] = kept > 0 ? kept : 0;
	} else {
		cities::recompute_culture_income(city);
	}
	civ3::cities::recompute_cultural_level(city, true, false, false);
	const auto governments = civ3::the_scenario().governments();
	if (governments[u32(p.government())].force_resettlement()) cities::force_resettlement(city);
	cities::capture_citizens(city, p.id(), owner, involuntary, converted);
	cities::recompute_yields_and_happiness(city);
	players::recompute_maintenance(p);
	players::recompute_maintenance(loser);
	city.assign_citizens(0);
	city.ai_set_production(0);
	replay::add(the_replay(), replay_taken, p.id().get(), static_cast<int16_t>(city.x()), static_cast<int16_t>(city.y()), city.name().ptr(), 0);

	// A defender for a converted city, or one that changed hands between
	// AIs; the taker on the screen sees a city taken by force.
	if (converted || (!involuntary && !human(p.id()) && !human(civ3::player(owner).id()))) {
		const uint32_t type = static_cast<uint32_t>(city.best_defender(0, 1));
		civ3::players::spawn_unit(p, static_cast<int32_t>(type), int32_t{city.x()}, int32_t{city.y()}, static_cast<int32_t>(none), static_cast<int32_t>(none), 0, 0, static_cast<int32_t>(none));
	}
	if (involuntary && p.id() == screen_player() && !multiplayer())
		civ3::cities::zoom_to(city, 0);

	// The map around it refreshed: the original looks for a tile of the area
	// that the screen player sees, but its index is the flag, which is not 0
	// past the last tile, so the refresh always comes.
	for (int32_t k = 0; k < area_tiles; ++k) {
		map::neighbor_offset(k, dx.ptr(), dy.ptr());
		const int32_t nx = plus(city.x(), dx);
		const int32_t ny = plus(city.y(), dy);
		const int32_t wx = !(map.wrap_flags() & Map::wraps_x) ? nx : nx < 0 ? plus(nx, map.width()) : nx >= map.width() ? minus(nx, map.width()) : nx;
		const int32_t wy = !(map.wrap_flags() & Map::wraps_y) ? ny : ny < 0 ? plus(ny, map.height()) : ny >= map.height() ? minus(ny, map.height()) : ny;
		if (wx < 0 || wx >= map.width() || wy < 0 || wy >= map.height()) continue;
		const int32_t at = static_cast<int32_t>((u32(map.width() >> 1) * u32(wy) + ((u32(wx) & 0xffff) >> 1)) & 0xffff);
		const int32_t viewer = civ3::player(screen_player()).id();
		if (map::tile(map, at).explored() & bit(viewer)) break;
	}
	civ3::ui::map_view_refresh(civ3::net::screens::map_view(), int32_t{city.x()}, int32_t{city.y()}, level);
	civ3::the_animator().map_redraw() = 1;

	count_loss(loser, landmass, p.id());
	for (uint32_t k = 1; k < Player::count; ++k) {
		const Player q = player(k);
		if (game.player_bits() & bit(q.id())) civ3::players::recompute_landmasses(q, true);
	}
	engine::dataio_destruct(saved.io());
	return false;
}

void raze_captured_city(Player p, City city) {
	const int32_t owner = city.owner();
	civ3::player(owner).relations()[u32(p.id())][Player::abandoned_cities] += 1;
	for (int32_t n = city.population().size() / 2; n > 0; --n) {
		civ3::players::spawn_unit(p, static_cast<int32_t>(civ3::the_scenario().rules().captured_unit()), int32_t{city.x()}, int32_t{city.y()}, static_cast<int32_t>(none), static_cast<int32_t>(none), 0, 0, civ3::player(city.owner()).race());
	}
	cities::raze(city, p.id(), false);
}

// neighbor_offset's offsets are at -8 and -4.
void choose_capital(Player p, City lost) {

	civ3::storage_t<int32_t> dy_storage{};
	civ3::storage_t<int32_t> dx_storage{};
	const auto dx = civ3::local_view<int32_t>(dx_storage), dy = civ3::local_view<int32_t>(dy_storage);
	City best{0};
	int32_t most = 0;
	const IdList cities = the_city_list();
	const Map map = the_map();
	for (int32_t i = 0; i <= cities.last(); ++i) {
		const City city = find_city(cities, i);
		if (!city || city == lost || int32_t{city.owner()} != p.id()) continue;
		const int32_t race = p.race();
		int32_t score = city.population().size();
		score = plus(score, map::count_units_at(city.x(), city.y(), capital_units, -1, 0, -1));
		score = plus(score, times(civ3::cities::count_citizens_of_race(city, race), 2));
		for (int32_t k = 1; k < capital_tiles; ++k) {
			map::neighbor_offset(k, dx.ptr(), dy.ptr());
			int32_t x = plus(city.x(), dx);
			if (map.wrap_flags() & Map::wraps_x) x = x < 0 ? plus(x, map.width()) : x >= map.width() ? minus(x, map.width()) : x;
			int32_t y = plus(city.y(), dy);
			if (map.wrap_flags() & Map::wraps_y) y = y < 0 ? plus(y, map.height()) : y >= map.height() ? minus(y, map.height()) : y;
			if (x < 0 || x >= map.width() || y < 0 || y >= map.height()) continue;
			const City near = map::city_at(x, y);
			if (!near || near == lost || int32_t{near.owner()} != p.id()) continue;
			score = plus(score, plus(inlined_size_level(near), 1));
		}
		if (score > most) {
			most = score;
			best = city;
		}
	}
	if (!best) {
		civ3::players::set_capital(p, civ3::City(0));
		return;
	}
	civ3::players::set_capital(p, best);
	for (int32_t b = 0; b < building_count(); ++b) {
		if (!(building(b).flags() & palace)) continue;
		cities::add_or_remove_improvement(best, b, 1u, 0u);
		return;
	}
}

void lose_spaceship(Player p, int32_t taker) {
	const civ3::Popup popup(civ3::ui::get_popup_form());
	bool lost = false;
	for (int32_t k = 0; k < civ3::the_scenario().rules().spaceship_part_count(); ++k) {
		if (p.spaceship_parts()[u32(k)] <= 0) continue;
		p.spaceship_parts()[u32(k)] = 0;
		lost = true;
	}
	if (!lost) return;
	if (p.id() == screen_player()) {
		text_param(0, noun(player_of(taker)));
		popup_text(popup, ::source_literals::str_lostspaceship.ptr());
	} else if (taker == screen_player()) {
		text_param(0, adjective(p));
		popup_text(popup, ::source_literals::str_destroyedspaceship.ptr());
	} else {
		return;
	}
	show(popup);
}

} // namespace civ3::players

namespace civ3::cities {

void capture_citizens(City city, int32_t taker, int32_t loser, bool involuntary, bool converted) {
	const civ3::Popup popup(civ3::ui::get_popup_form());
	int32_t resisting = 0;
	const IdList zs = city.citizens();
	for (int32_t i = 0; i <= zs.last(); ++i) {
		const Citizen z{zs.object(i).as<Citizen>()};
		if (!z) continue;
		citizens::set_owner(z, taker);
		if (involuntary) {
			if (!converted && civ3::citizens::update_resistance(z, true))
				++resisting;
		} else if (z.race() == civ3::player(loser).race()) {
			z.race() = z.owner_race();
			z.race_turn() = the_game().turn();
			z.owner_race() = -1;
			z.owner_turn() = -1;
		}
	}
	if (screen_player() != int32_t{city.owner()} || resisting <= 0) return;
	int_param(0, resisting);
	const int32_t owner = city.owner();
	const int32_t government = civ3::player(owner).government();
	const uint32_t gender = static_cast<uint32_t>(civ3::players::leader_gender(player_of(owner)));
	text_param(0, civ3::biq::government::leader_title(civ3::biq::government::leader_title_receiver().ptr(), government, static_cast<int32_t>(gender)));
	text_param(1, city.name().ptr());
	popup_text(popup, ::source_literals::str_resisters.ptr());
	show(popup);
}

void release_animation(City city, bool force) {
	const int32_t kind = city.animation_id();
	if (!kind) return;
	if (!force && kind == kept_animation && city.ctpg().infected()) return;
	engine::unit_animation_release(the_unit_art(), city.animation());
	city.animation_id() = 0;
}

} // namespace civ3::cities

namespace civ3::citizens {

void set_owner(Citizen z, int32_t player) {
	const int32_t race = civ3::player(player).race();
	if (race != z.race()) {
		z.owner_race() = race;
		z.owner_turn() = the_game().turn();
		return;
	}
	set_resisting(z, false);
	z.owner_race() = -1;
	z.owner_turn() = -1;
}

// The flag is compared and stored as the byte it is.
void set_resisting(Citizen z, bool resisting) {
	if (z.status() == static_cast<uint8_t>(resisting)) return;
	const City city = find_city(the_city_list(), z.city_id());
	if (!city) return;
	z.status() = static_cast<uint8_t>(resisting);
	city.assign_citizens(0);
	const int32_t worker = the_scenario().default_citizen();
	if (z.status()) {
		if (z.worker_type() != worker)
			civ3::cities::reset_specialists(city, 1, z.index());
		else
			civ3::cities::stop_working_tile(city, z.tile().get());
		city.assign_citizens(0);
		z.mood() = Citizen::resisting;
		return;
	}
	z.mood() = z.worker_type() == worker ? Citizen::content : Citizen::specialist;
	if (int32_t{city.owner()} != screen_player()) return;
	if (static_cast<uint32_t>(civ3::cities::resisting_citizens(city, static_cast<int32_t>(none)))) return;
	text_param(0, city.name().ptr());
	civ3::ui::main_screen_map_message(civ3::the_main_screen(), int32_t{city.x()}, int32_t{city.y()}, ::civ3::source_literals::str_resistanceends.ptr(), 1);
}

} // namespace civ3::citizens

