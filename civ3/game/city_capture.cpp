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
using rc::Cpu;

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

Player player_of(const Cpu& c, int32_t p) { return civ3::player(c, u32(p)); }
int32_t screen_player(const Cpu& c) { return civ3::the_main_screen(c).screen_player(); }
bool multiplayer(Cpu& c, uint32_t depth) { return static_cast<uint8_t>(civ3::direct_at<civ3::net::is_multiplayer>(c,
	depth)) != 0; }
uint32_t network(Cpu& c, uint32_t depth) { return multiplayer(c, depth) ? civ3::Popup::not_now : 0u; }
bool human(const Cpu& c, int32_t id) { return (civ3::the_game(c).human_players() & bit(id)) != 0; }
Civilization civ_of(const Cpu& c, int32_t race) {
	return civ3::the_scenario(c).civilizations()[u32(race)];
}
Building building(const Cpu& c, int32_t b) { return civ3::the_scenario(c).buildings()[u32(b)]; }
int32_t building_count(const Cpu& c) { return civ3::the_scenario(c).building_count(); }
UnitType type_of(const Cpu& c, int32_t t) { return civ3::the_scenario(c).unit_types()[u32(t)]; }
int32_t level_size(const Cpu& c, uint32_t k) {
	return civ3::the_scenario(c).rules().city_level_max_size()[k];
}
// The city's level, as the original inlines city_size_level.
int32_t inlined_size_level(const Cpu& c, const City& city) {
	const int32_t size = city.population().size();
	return size > level_size(c, 1) ? 2 : size > level_size(c, 0) ? 1 : 0;
}
// A relation of `p` with another (Player::relations).
Field<int32_t> relation(const Player& p, int32_t other, uint32_t k) { return p.relations()[u32(other)][k]; }

// idiv's: a divide error for none and for the one quotient that does not fit.
int32_t quotient(Cpu& c, int32_t a, int32_t b, const char* fn) {
	if (b == 0 || (a == INT32_MIN && b == -1)) civ3::divide_error(c, fn);
	return a / b;
}

void set_gold(Cpu& c, uint32_t depth, const Player& p, int32_t total) {
	civ3::players::split_treasury(c, depth, p.gold_key(), p.gold_rest(), total);
}
int32_t gold(const Player& p) { return plus(p.gold_rest(), p.gold_key()); }

void text_param(Cpu& c, uint32_t depth, uint32_t index, uint32_t text) {
	civ3::direct_at<civ3::engine::text_param_string>(c, depth, index, text, static_cast<int32_t>(none),
		static_cast<int32_t>(none));
}
void int_param(Cpu& c, uint32_t depth, uint32_t index, int32_t value) {
	civ3::direct_at<civ3::engine::text_param_int>(c, depth, index, value);
}
// The leader's title of a player of its government and gender, as the
// original inlines player_leader_gender; the noun and adjective of its
// civilization, as it inlines player_civ_noun and player_civ_adjective.
uint32_t ruler_title(Cpu& c, uint32_t depth, const Player& p) {
	const int32_t gender = p.custom_leader_name().bytes()[0] ? p.custom_gender().get()
	                                                                     : civ_of(c, p.race()).leader_gender().get();
	return civ3::direct_at<civ3::biq::government::leader_title>(c, depth, civ3::biq::government::leader_title_receiver(c).addr,
		p.government(), gender).addr;
}
uint32_t noun(Cpu& c, uint32_t depth, const Player& p) {
	if (p.custom_noun().bytes()[0]) return p.custom_noun().addr;
	return ::civ3::biq::Civilization(c, civ_of(c, p.race()).addr).get_noun_at(c, depth).addr;
}
uint32_t adjective(Cpu& c, uint32_t depth, const Player& p) {
	if (p.custom_adjective().bytes()[0]) return p.custom_adjective().addr;
	return ::civ3::biq::Civilization(c, civ_of(c, p.race()).addr).get_adjective_at(c, depth).addr;
}
// A raiding barbarian's tribe: the first RACE record's city names, 0x18
// bytes each.
uint32_t tribe_name(const Cpu& c, const Unit& u) {
	return civ3::the_scenario(c).civilizations()[0].city_names()[u32(u.barbarian_tribe())].text().addr;
}

// The popup's text through its virtual method, popup_form_set_text or
// popup_set_text_key, and its show.
void popup_text(Cpu& c, uint32_t depth, uint32_t popup, uint32_t key) {
	const uint32_t flag = network(c, depth);
	::civ3::Popup(c, popup).set_script_text_at(c, depth, civ3::script_path(c).addr, key, static_cast<int32_t>(none), 0, flag, 0);
}
void popup_form_text(Cpu& c, uint32_t depth, uint32_t popup, uint32_t key) {
	const uint32_t flag = network(c, depth);
	civ3::direct_at<civ3::ui::popup_form_set_text>(c, depth, civ3::Popup(c, popup), civ3::script_path(c).addr, key,
		static_cast<int32_t>(none), 0, flag, 0);
}
void popup_key(Cpu& c, uint32_t depth, uint32_t popup, uint32_t key) {
	const uint32_t flag = network(c, depth);
	civ3::direct_at<civ3::ui::popup_set_text_key>(c, depth, civ3::Popup(c, popup), civ3::script_path(c).addr, key,
		static_cast<int32_t>(none), 0, flag);
}
int32_t show(Cpu& c, uint32_t depth, uint32_t popup) {
	return civ3::direct_at<civ3::ui::popup_show>(c, depth, civ3::Popup(c, popup), 0, 0);
}

// The C runtime's strcat into the game's temporary string.
void append(Cpu& c, uint32_t s) {
	const civ3::Bytes text(c, civ3::temp_str(c).addr), source(c, s);
	text.strcat(source);
}
// The city's great wonders as a link in the temporary string, the text's
// fourth parameter: each wonder's link starts the string anew, so only the
// last one's is in it. Whether it has one.
bool wonders_param(Cpu& c, uint32_t depth, const City& city) {
	bool any = false;
	for (int32_t b = 0; b < building_count(c); ++b) {
		if ((building(c, b).characteristics() & 0xff & Building::wonder) != Building::wonder) continue;
		if (!civ3::direct_at<civ3::cities::has_improvement>(c, depth, city, b, false)) continue;
		civ3::temp_str(c).bytes()[0] = 0;
		append(c, ::civ3::source_literals::str_link_open.ptr().addr);
		append(c, building(c, b).name().addr);
		append(c, ::civ3::source_literals::str_link_equals.ptr().addr);
		append(c, building(c, b).civilopedia().addr);
		append(c, ::civ3::source_literals::str_link_close.ptr().addr);
		any = true;
	}
	if (any) text_param(c, depth, 3, civ3::temp_str(c).addr);
	return any;
}

// The loser's count of cities lost, and its end checked: in the game of
// elimination it is out with as many as the game's count.
void count_loss(Cpu& c, uint32_t depth, const Player& loser, int32_t landmass, int32_t taker) {
	loser.cities_lost() += 1;
	const Game game = civ3::the_game(c);
	const bool out = (game.flags() & elimination_games) && loser.cities_lost() >= game.unknown_340()[cities_to_eliminate];
	civ3::direct_at<civ3::players::check_elimination>(c, depth, loser, landmass, taker, out);
}

} // namespace

namespace civ3::players {

// The city order's type and id are below the entry esp, at -4 and -8.
bool capture_city(rc::Cpu& c, Player p, City city, Unit u, bool involuntary, bool converted) {
	constexpr uint32_t depth = 8;
	const Frame frame(c);
	const auto order_type = frame.local<int32_t>(4), order_id = frame.local<int32_t>(8);
	int32_t bonus = 0;
	const uint32_t popup = civ3::direct_at<civ3::ui::get_popup_form>(c, depth).addr;
	bool wonders = false;
	const int32_t owner = city.owner();
	const Tile here = direct_at<map::tile_at>(c, depth, city.x(), city.y());
	const int32_t landmass = static_cast<int16_t>(here.get_landmass_at(c, depth));
	const int32_t level = city.culture_level();
	const Player loser = player_of(c, owner);

	if (p.id() == 0) {
		if (!u) return true;
		const auto count_owners = [&] {
			return civ3::direct_at<civ3::cities::count_citizens_of_race>(c, depth,
				civ3::City(c, city.addr), civ3::player(c, owner).race());
		};
		const auto owner_gold = [&] {
			return plus(civ3::player(c, owner).gold_rest(),
			            civ3::player(c, owner).gold_key());
		};
		bool production = false;
		if (direct_at<cities::size_level>(c, depth, city) <= town &&
		    civ3::direct_at<civ3::cities::bombard_defence>(c, depth, civ3::City(c, city.addr)) > 0) {
			// The walls go.
			const int32_t b = civ3::direct_at<civ3::cities::bombard_building>(c, depth,
				civ3::City(c, city.addr), 0);
			if (b != -1 && owner == screen_player(c)) {
				text_param(c, depth, 0, ruler_title(c, depth, loser));
				text_param(c, depth, 1, city.name().addr);
				text_param(c, depth, 2, tribe_name(c, u));
				text_param(c, depth, 3, building(c, b).name().addr);
				direct_at<game::play_city_sound>(c, depth, raid_sound);
				popup_key(c, depth, popup, ::source_literals::str_barbarian_destroy_walls.ptr().addr);
				show(c, depth, popup);
			}
		} else if (city.shields() > raid_shields || (count_owners() <= 1 && owner_gold() == 0)) {
			production = true;
		} else if (count_owners() > 1) {
			// A citizen.
			direct_at<cities::remove_population>(c, depth, city, 1, civ3::player(c, owner).race(), false);
			if (owner == screen_player(c)) {
				text_param(c, depth, 0, city.name().addr);
				text_param(c, depth, 1, tribe_name(c, u));
				popup_form_text(c, depth, popup, ::source_literals::str_barbarian_capture_city_population.ptr().addr);
				direct_at<game::play_city_sound>(c, depth, raid_sound);
				show(c, depth, popup);
			}
		} else {
			// The gold of a city of its owner's: at least 1 of what there is.
			int32_t taken = quotient(c, owner_gold(), civ3::player(c, owner).city_count(),
			                         "player_capture_city");
			if (taken == 0) taken = owner_gold() > 1 ? 1 : owner_gold();
			civ3::players::split_treasury(c, depth, civ3::player(c, owner).gold_key(),
			                              civ3::player(c, owner).gold_rest(), minus(owner_gold(), taken));
			if (owner == screen_player(c)) {
				text_param(c, depth, 0, city.name().addr);
				text_param(c, depth, 1, tribe_name(c, u));
				int_param(c, depth, 0, taken);
				popup_form_text(c, depth, popup, ::source_literals::str_barbarian_capture_city_gold.ptr().addr);
				direct_at<game::play_city_sound>(c, depth, raid_sound);
				show(c, depth, popup);
			}
		}
		if (production) {
			// The production: the shields, or what an order with none
			// costs.
			const auto cost = [&] { return civ3::direct_at<civ3::cities::order_cost>(c, depth,
				civ3::City(c, city.addr)); };
			city.shields() = cost() > 0 ? 0 : cost();
			if (owner == screen_player(c)) {
				text_param(c, depth, 0, city.name().addr);
				text_param(c, depth, 1, tribe_name(c, u));
				civ3::direct_at<civ3::cities::get_order>(c, depth, civ3::City(c, city.addr), order_type.ptr(), order_id.ptr());
				const int32_t type = order_type, id = order_id;
				if (type == order_improvement)
					text_param(c, depth, 2, building(c, id).name().addr);
				else if (type == order_unit)
					text_param(c, depth, 2, type_of(c, id).name().addr);
				popup_key(c, depth, popup, ::source_literals::str_barbarian_capture_city_production.ptr().addr);
				direct_at<game::play_city_sound>(c, depth, raid_sound);
				show(c, depth, popup);
			}
		}
		direct_at<units::despawn>(c, depth, u, 0, false, false, false, false, false, false);
		return true;
	}

	if (multiplayer(c, depth)) {
		const uint32_t listed = direct_at<id_list::object>(c, depth, the_city_list(c), city.id());
		if (listed) net::net_globals::city_flags(c)[u32(City(c, listed).id())] = 1;
		direct_at<net::forget_city>(c, depth, the_mp_object(c), city.id());
	}

	if (converted) {
		// The city's people go over to the taker: a person is asked, unless
		// in a network game, where the answer is a pending message; the AI
		// asks its accepts_converted_city.
		wonders = wonders_param(c, depth, city);
		if (p.id() == screen_player(c)) {
			if (multiplayer(c, depth)) {
				const MpObject mp = the_mp_object(c);
				mp.deferred_popup() = wonders ? pending_wonder : pending_plain;
				mp.deferred_args()[2] = owner;
				mp.deferred_args()[1] = p.id();
				mp.deferred_args()[0] = city.id();
				mp.deferred_args()[3] = -1;
				return false;
			}
			text_param(c, depth, 0, ruler_title(c, depth, p));
			text_param(c, depth, 1, city.name().addr);
			popup_form_text(c, depth, popup, wonders ? ::civ3::source_literals::str_we_convert_city_with_wonder.ptr().addr : ::civ3::source_literals::str_we_convert_city.ptr().addr);
			if (show(c, depth, popup) == 1) {
				relation(loser, p.id(), refused) += 1;
				return false;
			}
			return direct_at<do_capture_city>(c, depth, p, city, involuntary, converted);
		}
		if (!human(c, p.id()) && !static_cast<uint8_t>(::civ3::Player(c, p.addr).accepts_converted_city_at(c, depth, city.addr))) {
			if (owner == screen_player(c)) {
				text_param(c, depth, 0, ruler_title(c, depth, loser));
				text_param(c, depth, 1, city.name().addr);
				text_param(c, depth, 2, adjective(c, depth, p));
				text_param(c, depth, 3, noun(c, depth, p));
				popup_form_text(c, depth, popup, ::source_literals::str_they_refused_to_convert_city.ptr().addr);
				show(c, depth, popup);
			}
			relation(loser, p.id(), refused) += 1;
			return false;
		}
		if (human(c, p.id()) && multiplayer(c, depth)) return false;
		if (owner == screen_player(c)) {
			text_param(c, depth, 0, ruler_title(c, depth, loser));
			text_param(c, depth, 1, city.name().addr);
			text_param(c, depth, 2, noun(c, depth, p));
			popup_form_text(c, depth, popup,
			                wonders ? ::source_literals::str_they_convert_city_with_wonder.ptr().addr : ::source_literals::str_they_convert_city.ptr().addr);
			show(c, depth, popup);
		}
		return direct_at<do_capture_city>(c, depth, p, city, involuntary, converted);
	}
	if (!involuntary) return direct_at<do_capture_city>(c, depth, p, city, involuntary, converted);

	// Taken by force: the loser's counts of it, the score, and the gold.
	if (p.id() != 0 && civ3::player(c, owner).id() != 0 && owner != p.id()) {
		relation(loser, p.id(), taken_13) += taken_weight;
		civ3::direct_at<civ3::players::set_relation>(c, depth, civ3::Player(c, loser.addr), u32(p.id()), taken_14,
			plus(relation(loser, p.id(), taken_14), taken_weight));
	}
	const Game game = the_game(c);
	if (game.flags() & score_games) {
		p.victory_points()[0] += times(game.unknown_340()[city_points], city.population().size());
		p.unknown_15b8()[3] += times(game.unknown_340()[city_points], city.population().size());
	}
	// All of the gold of a last city, else a share by its level, twice that
	// for a unit that plunders.
	int32_t taken;
	if (civ3::player(c, owner).city_count() == 1) {
		taken = gold(loser);
	} else {
		taken = quotient(c, gold(loser), civ3::player(c, owner).city_count(), "player_capture_city");
		const int32_t at = inlined_size_level(c, city);
		if (at == town)
			taken /= 2;
		else if (at == city_level)
			taken = times(taken, 3) / 4;
		if (u && (type_of(c, u.type()).actions()[UnitType::special_actions] & plunders)) bonus = taken;
	}
	set_gold(c, depth, p, plus(plus(plus(p.gold_rest(), bonus), taken), p.gold_key()));
	set_gold(c, depth, loser, minus(gold(loser), taken));

	// A city of none of the taker's citizens and none of its culture: a lone
	// citizen of the loser's in a city of the first cultural level is
	// destroyed with it, else the city loses a citizen.
	if (static_cast<uint32_t>(civ3::direct_at<civ3::cities::count_citizens_of_race>(c, depth, civ3::City(c, city.addr), p.race())) == 0 &&
	    city.culture()[u32(p.id())] == 0) {
		if (city.population().size() == 1) {
			if (civ3::direct_at<civ3::cities::count_citizens_of_race>(c, depth,
				civ3::City(c, city.addr), civ3::player(c, owner).race()) == 1 &&
			    level == 1) {
				if (p.id() == screen_player(c)) {
					text_param(c, depth, 0, ruler_title(c, depth, p));
					text_param(c, depth, 1, city.name().addr);
					int_param(c, depth, 0, plus(bonus, taken));
					popup_text(c, depth, popup, ::source_literals::str_we_destroy_city_gold.ptr().addr);
					show(c, depth, popup);
				} else if (owner == screen_player(c)) {
					text_param(c, depth, 0, ruler_title(c, depth, loser));
					text_param(c, depth, 1, city.name().addr);
					text_param(c, depth, 2, noun(c, depth, p));
					int_param(c, depth, 0, taken);
					popup_text(c, depth, popup, ::source_literals::str_they_destroy_city_gold.ptr().addr);
					show(c, depth, popup);
				}
				direct_at<cities::raze>(c, depth, city, p.id(), false);
				count_loss(c, depth, loser, landmass, p.id());
				return false;
			}
		} else {
			if (p.id() != 0 && civ3::player(c, owner).id() != 0 && owner != p.id()) {
				relation(loser, p.id(), taken_13) += 1;
				relation(loser, p.id(), taken_14) += 1;
			}
			direct_at<cities::remove_population>(c, depth, city, 1, -1, false);
		}
	}

	// Kept or razed: a person on the screen chooses, the AI by its razes_captured_city.
	wonders = wonders_param(c, depth, city);
	if (p.id() == screen_player(c) && !multiplayer(c, depth)) {
		text_param(c, depth, 0, ruler_title(c, depth, p));
		text_param(c, depth, 1, city.name().addr);
		int_param(c, depth, 0, plus(bonus, taken));
		popup_text(c, depth, popup, wonders ? ::source_literals::str_seize_city_with_wonder.ptr().addr : ::source_literals::str_we_capture_city_gold.ptr().addr);
		if (show(c, depth, popup) != 1) return direct_at<do_capture_city>(c, depth, p, city, involuntary, converted);
		direct_at<raze_captured_city>(c, depth, p, city);
		count_loss(c, depth, loser, landmass, p.id());
		return false;
	}
	if (!human(c, p.id()) && static_cast<uint8_t>(::civ3::Player(c, p.addr).razes_captured_city_at(c, depth, city.addr))) {
		if (owner == screen_player(c)) {
			text_param(c, depth, 0, ruler_title(c, depth, loser));
			text_param(c, depth, 1, city.name().addr);
			text_param(c, depth, 2, noun(c, depth, p));
			int_param(c, depth, 0, taken);
			popup_text(c, depth, popup, wonders ? ::source_literals::str_city_razed_with_wonder.ptr().addr : ::source_literals::str_they_raze_city_gold.ptr().addr);
			show(c, depth, popup);
		}
		direct_at<raze_captured_city>(c, depth, p, city);
		count_loss(c, depth, loser, landmass, p.id());
		return false;
	}
	if (owner == screen_player(c)) {
		text_param(c, depth, 0, ruler_title(c, depth, loser));
		text_param(c, depth, 1, city.name().addr);
		text_param(c, depth, 2, noun(c, depth, p));
		int_param(c, depth, 0, taken);
		popup_text(c, depth, popup, wonders ? ::source_literals::str_city_lost_with_wonder.ptr().addr : ::source_literals::str_they_capture_city_gold.ptr().addr);
		show(c, depth, popup);
	}
	return direct_at<do_capture_city>(c, depth, p, city, involuntary, converted);
}

// The copy of the city's CTPG is a local at -0x3c to -0xc, a sea's
// direction at -0x44 and neighbor_offset's offsets at -0x4c and -0x48.
bool do_capture_city(rc::Cpu& c, Player p, City city, bool involuntary, bool converted) {
	constexpr uint32_t depth = 0x4c;
	const Frame frame(c);
	const CityCtpg saved = frame.local<CityCtpg>(0x3c);
	const auto direction = frame.local<int32_t>(0x44);
	const auto dx = frame.local<int32_t>(0x4c), dy = frame.local<int32_t>(0x48);

	// The city's CTPG is kept through the change and put back after it.
	civ3::direct_at<civ3::game::city_ctpg_construct>(c, depth, saved);
	direct_at<engine::dataio_assign>(c, depth, saved.io(), city.ctpg().io());
	saved.unknown_1c() = city.ctpg().unknown_1c();
	saved.unknown_20() = city.ctpg().unknown_20();
	saved.year() = city.ctpg().year();
	saved.infected() = city.ctpg().infected();
	saved.losses() = city.ctpg().losses();
	const int32_t owner = city.owner();
	const int32_t level = city.culture_level();
	const Tile here = direct_at<map::tile_at>(c, depth, city.x(), city.y());
	const int32_t landmass = static_cast<int16_t>(here.get_landmass_at(c, depth));
	const Player loser = player_of(c, owner);
	const auto has = [&](int32_t b) { return direct_at<cities::has_improvement>(c, depth, city, b, false); };
	const auto remove = [&](int32_t b) { direct_at<cities::add_or_remove_improvement>(c, depth, city, b, 0u, 0u); };
	const auto unprotected = [&](int32_t b) {
		return static_cast<uint8_t>(civ3::direct_at<civ3::cities::has_unprotected_improvement>(c, depth,
			civ3::City(c, city.addr), b)) != 0;
	};

	// The capital: the spaceship lost, the loser's new capital, the palace
	// gone.
	if (city.id() == civ3::player(c, owner).capital()) {
		direct_at<lose_spaceship>(c, depth, loser, p.id());
		loser.capital_taker() = p.id();
		loser.capital_loss_turns() = 1;
		direct_at<choose_capital>(c, depth, loser, city);
		for (int32_t b = 0; b < building_count(c); ++b)
			if (has(b) && (building(c, b).flags() & palace)) remove(b);
	}
	// The buildings of culture go, and by force without the taker's
	// citizens a building in 4 more; the small wonders.
	for (int32_t b = 0; b < building_count(c); ++b)
		if (unprotected(b) && building(c, b).culture() > 0) remove(b);
	if (involuntary && !converted &&
	    static_cast<uint32_t>(civ3::direct_at<civ3::cities::count_citizens_of_race>(c, depth, civ3::City(c, city.addr), p.race())) == 0) {
		for (int32_t b = 0; b < building_count(c); ++b) {
			if (!unprotected(b)) continue;
			if ((direct_at<random::draw>(c, depth, the_game(c).random(), sacked) & 0xffff) == 0) remove(b);
		}
	}
	for (int32_t b = 0; b < building_count(c); ++b)
		if (has(b) && (building(c, b).characteristics() & 0xff & small_wonder) == small_wonder) remove(b);

	// The players' cities by landmass that it was [guess: their targets].
	const Game game = the_game(c);
	for (uint32_t k = 1; k < Player::count; ++k) {
		const Player q = player(c, k);
		if (!(game.player_bits() & bit(q.id()))) continue;
		if (q.unknown_1608()[u32(landmass)] == city.id()) q.unknown_1608()[u32(landmass)] = -1;
		if (q.unknown_160c()[u32(landmass)] == city.id()) q.unknown_160c()[u32(landmass)] = -1;
	}
	// The units it was the city of wake.
	const IdList units = the_unit_list(c);
	for (int32_t i = 0; i <= units.last(); ++i) {
		const Unit u = find_unit(units, i);
		if (u && u.ai_city() == city.id()) direct_at<units::wake>(c, depth, u);
	}
	direct_at<cities::set_production>(c, depth, city, 0, -1, 0u);

	// The counts of its buildings, cities and cities by landmass, and its
	// owner.
	for (int32_t b = 0; b < building_count(c); ++b) {
		if (!has(b)) continue;
		Field<int16_t> lost = civ3::player(c, owner).building_counts()[u32(b)];
		if (lost > 0) lost -= 1;
		p.building_counts()[u32(b)] += 1;
	}
	civ3::player(c, owner).city_count() -= 1;
	p.city_count() += 1;
	loser.cities_on_landmass()[u32(landmass)] -= 1;
	p.cities_on_landmass()[u32(landmass)] += 1;
	city.owner() = static_cast<uint8_t>(p.id());

	// Its tile's roads, with the railroad where the taker knows its tech.
	const int32_t x = city.x(), y = city.y();
	const Map map = the_map(c);
	const int32_t index = static_cast<int32_t>((u32(map.width() >> 1) * u32(y) + ((u32(x) & 0xffff) >> 1)) & 0xffff);
	if (direct_at<tile::road_bonus>(c, depth, direct_at<map::tile>(c, depth, map, index))) {
		const auto jobs = civ3::the_scenario(c).worker_jobs();
		const bool railroad = direct_at<has_tech>(c, depth, p, jobs[railroad_job].required_tech());
		direct_at<map::tile>(c, depth, map, index).set_flags_at(c, depth, 0, railroad ? road_and_railroad : road, x, y);
	}

	// The loser's units there: by force they go; else they go home to its
	// capital, ships of a small sea to the sea near the city, and those left
	// go.
	for (int32_t i = 0; i <= units.last(); ++i) {
		const Unit u = find_unit(units, i);
		if (!u || u.x() != city.x() || u.y() != city.y() || u.owner() != owner) continue;
		if (direct_at<units::containing_army>(c, depth, u)) continue;
		if (involuntary) {
			direct_at<units::despawn>(c, depth, u, p.id(), false, false, false, false, false, false);
			continue;
		}
		const City capital = find_city(the_city_list(c), civ3::player(c, owner).capital());
		if (capital) {
			direct_at<units::set_state>(c, depth, u, no_orders);
			bool home = true;
			if (type_of(c, u.type()).unit_class() == sea) {
				const int32_t s = civ3::direct_at<civ3::cities::largest_adjacent_sea>(c, depth,
					civ3::City(c, capital.addr));
				if (s == -1 || map.continents()[u32(s)].tile_count() <= small_sea) {
					home = false;
					civ3::direct_at<civ3::map::sea_direction>(c, depth, civ3::the_map(c),
						int32_t{city.x()}, int32_t{city.y()}, owner, direction.ptr(), 0);
					const int32_t dir = direction;
					if (dir) {
						direct_at<map::neighbor_offset>(c, depth, dir, dx.ptr(), dy.ptr());
						const int32_t nx = direct_at<map::wrap_x>(c, depth, map, plus(city.x(), dx));
						const int32_t ny = direct_at<map::wrap_y>(c, depth, map, plus(city.y(), dy));
						if (nx >= 0 && nx < map.width() && ny >= 0 && ny < map.height())
							direct_at<units::move>(c, depth, u, nx, ny);
					}
				}
			}
			if (home) direct_at<units::move>(c, depth, u, capital.x(), capital.y());
		}
		if (u.x() == city.x() && u.y() == city.y())
			direct_at<units::despawn>(c, depth, u, owner, false, false, false, false, false, false);
	}
	if (multiplayer(c, depth)) direct_at<net::send_city>(c, depth, the_mp_object(c), city.id(), 0);

	// The taker's first city is its capital, with the palace.
	if (p.city_count() == 1) {
		civ3::direct_at<civ3::players::set_capital>(c, depth, civ3::Player(c, p.addr), civ3::City(c, city.addr));
		for (int32_t b = 0; b < building_count(c); ++b) {
			if (!(building(c, b).flags() & palace)) continue;
			direct_at<cities::add_or_remove_improvement>(c, depth, city, b, 1u, 0u);
			break;
		}
	}
	civ3::direct_at<civ3::players::recompute_auto_improvements>(c, depth, civ3::Player(c, p.addr));
	civ3::direct_at<civ3::players::recompute_auto_improvements>(c, depth, civ3::Player(c, loser.addr));

	// Its fields anew: no food, no shields toward its new order, its grace,
	// the unhappiness of the draft and of rushing halved by force but
	// between people, its status bits, propaganda and CTPG.
	city.food() = 0;
	const auto cost = [&] { return civ3::direct_at<civ3::cities::order_cost>(c, depth,
		civ3::City(c, city.addr)); };
	city.shields() = cost() > 0 ? 0 : cost();
	direct_at<cities::set_flip_grace>(c, depth, city, involuntary && !converted ? grace_taken : grace_other);
	if (involuntary && (!human(c, p.id()) || !human(c, civ3::player(c, owner).id()))) {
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
	direct_at<cities::release_animation>(c, depth, city, false);

	// Its governor, a network game's person's left to the network.
	if (multiplayer(c, depth) && human(c, civ3::player(c, city.owner()).id())) {
		if (int32_t{city.owner()} == screen_player(c))
			direct_at<net::send_city_owner>(c, depth, the_mp_object(c), city.id(), screen_player(c));
	} else {
		direct_at<cities::set_default_governor>(c, depth, city);
	}
	// Its culture: the loser's, with the GAME section's rule, else its own
	// income anew.
	if (civ3::the_scenario(c).game_setup().retain_culture()) {
		const int32_t kept = city.culture()[u32(owner)];
		city.culture()[u32(int32_t{city.owner()})] = kept > 0 ? kept : 0;
	} else {
		direct_at<cities::recompute_culture_income>(c, depth, city);
	}
	civ3::direct_at<civ3::cities::recompute_cultural_level>(c, depth, civ3::City(c, city.addr), true, false, false);
	const auto governments = civ3::the_scenario(c).governments();
	if (governments[u32(p.government())].force_resettlement()) direct_at<cities::force_resettlement>(c, depth, city);
	direct_at<cities::capture_citizens>(c, depth, city, p.id(), owner, involuntary, converted);
	direct_at<cities::recompute_yields_and_happiness>(c, depth, city);
	direct_at<players::recompute_maintenance>(c, depth, p);
	direct_at<players::recompute_maintenance>(c, depth, loser);
	::civ3::City(c, city.addr).assign_citizens_at(c, depth, 0);
	::civ3::City(c, city.addr).ai_set_production_at(c, depth, 0);
	direct_at<replay::add>(c, depth, the_replay(c), replay_taken, p.id().get(),
	                                       static_cast<int16_t>(city.x()), static_cast<int16_t>(city.y()), city.name().addr, 0);

	// A defender for a converted city, or one that changed hands between
	// AIs; the taker on the screen sees a city taken by force.
	if (converted || (!involuntary && !human(c, p.id()) && !human(c, civ3::player(c, owner).id()))) {
		const uint32_t type = static_cast<uint32_t>(::civ3::City(c, city.addr).best_defender_at(c, depth, 0, 1));
		civ3::direct_at<civ3::players::spawn_unit>(c, depth, civ3::Player(c, p.addr), static_cast<int32_t>(type),
			int32_t{city.x()}, int32_t{city.y()}, static_cast<int32_t>(none), static_cast<int32_t>(none), 0, 0,
			static_cast<int32_t>(none));
	}
	if (involuntary && p.id() == screen_player(c) && !multiplayer(c, depth))
		civ3::direct_at<civ3::cities::zoom_to>(c, depth, civ3::City(c, city.addr), 0);

	// The map around it refreshed: the original looks for a tile of the area
	// that the screen player sees, but its index is the flag, which is not 0
	// past the last tile, so the refresh always comes.
	for (int32_t k = 0; k < area_tiles; ++k) {
		direct_at<map::neighbor_offset>(c, depth, k, dx.ptr(), dy.ptr());
		const int32_t nx = plus(city.x(), dx);
		const int32_t ny = plus(city.y(), dy);
		const int32_t wx = !(map.wrap_flags() & Map::wraps_x) ? nx : nx < 0 ? plus(nx, map.width()) : nx >= map.width() ? minus(nx, map.width()) : nx;
		const int32_t wy = !(map.wrap_flags() & Map::wraps_y) ? ny : ny < 0 ? plus(ny, map.height()) : ny >= map.height() ? minus(ny, map.height()) : ny;
		if (wx < 0 || wx >= map.width() || wy < 0 || wy >= map.height()) continue;
		const int32_t at = static_cast<int32_t>((u32(map.width() >> 1) * u32(wy) + ((u32(wx) & 0xffff) >> 1)) & 0xffff);
		const int32_t viewer = civ3::player(c, screen_player(c)).id();
		if (direct_at<map::tile>(c, depth, map, at).explored() & bit(viewer)) break;
	}
	civ3::direct_at<civ3::ui::map_view_refresh>(c, depth, civ3::net::screens::map_view(c), int32_t{city.x()},
		int32_t{city.y()}, level);
	civ3::the_animator(c).map_redraw() = 1;

	count_loss(c, depth, loser, landmass, p.id());
	for (uint32_t k = 1; k < Player::count; ++k) {
		const Player q = player(c, k);
		if (game.player_bits() & bit(q.id())) civ3::direct_at<civ3::players::recompute_landmasses>(c, depth,
			civ3::Player(c, q.addr), true);
	}
	direct_at<engine::dataio_destruct>(c, depth, saved.io());
	return false;
}

void raze_captured_city(rc::Cpu& c, Player p, City city) {
	constexpr uint32_t depth = 0;
	const int32_t owner = city.owner();
	civ3::player(c, owner).relations()[u32(p.id())][Player::abandoned_cities] += 1;
	for (int32_t n = city.population().size() / 2; n > 0; --n) {
		civ3::direct_at<civ3::players::spawn_unit>(c, depth, civ3::Player(c, p.addr),
			static_cast<int32_t>(civ3::the_scenario(c).rules().captured_unit()), int32_t{city.x()},
			int32_t{city.y()}, static_cast<int32_t>(none), static_cast<int32_t>(none), 0, 0,
			civ3::player(c, city.owner()).race());
	}
	direct_at<cities::raze>(c, depth, city, p.id(), false);
}

// neighbor_offset's offsets are at -8 and -4.
void choose_capital(rc::Cpu& c, Player p, City lost) {
	constexpr uint32_t depth = 8;
	const Frame frame(c);
	const auto dx = frame.local<int32_t>(8), dy = frame.local<int32_t>(4);
	City best{c, 0};
	int32_t most = 0;
	const IdList cities = the_city_list(c);
	const Map map = the_map(c);
	for (int32_t i = 0; i <= cities.last(); ++i) {
		const City city = find_city(cities, i);
		if (!city || city == lost || int32_t{city.owner()} != p.id()) continue;
		const int32_t race = p.race();
		int32_t score = city.population().size();
		score = plus(score, direct_at<map::count_units_at>(c, depth, city.x(), city.y(), capital_units, -1, 0, -1));
		score = plus(score, times(civ3::direct_at<civ3::cities::count_citizens_of_race>(c,
			depth, civ3::City(c, city.addr), race), 2));
		for (int32_t k = 1; k < capital_tiles; ++k) {
			direct_at<map::neighbor_offset>(c, depth, k, dx.ptr(), dy.ptr());
			int32_t x = plus(city.x(), dx);
			if (map.wrap_flags() & Map::wraps_x) x = x < 0 ? plus(x, map.width()) : x >= map.width() ? minus(x, map.width()) : x;
			int32_t y = plus(city.y(), dy);
			if (map.wrap_flags() & Map::wraps_y) y = y < 0 ? plus(y, map.height()) : y >= map.height() ? minus(y, map.height()) : y;
			if (x < 0 || x >= map.width() || y < 0 || y >= map.height()) continue;
			const City near = direct_at<map::city_at>(c, depth, x, y);
			if (!near || near == lost || int32_t{near.owner()} != p.id()) continue;
			score = plus(score, plus(inlined_size_level(c, near), 1));
		}
		if (score > most) {
			most = score;
			best = city;
		}
	}
	if (!best) {
		civ3::direct_at<civ3::players::set_capital>(c, depth, civ3::Player(c, p.addr), civ3::City(c, 0));
		return;
	}
	civ3::direct_at<civ3::players::set_capital>(c, depth, civ3::Player(c, p.addr), civ3::City(c, best.addr));
	for (int32_t b = 0; b < building_count(c); ++b) {
		if (!(building(c, b).flags() & palace)) continue;
		direct_at<cities::add_or_remove_improvement>(c, depth, best, b, 1u, 0u);
		return;
	}
}

void lose_spaceship(rc::Cpu& c, Player p, int32_t taker) {
	constexpr uint32_t depth = 0;
	const uint32_t popup = civ3::direct_at<civ3::ui::get_popup_form>(c, depth).addr;
	bool lost = false;
	for (int32_t k = 0; k < civ3::the_scenario(c).rules().spaceship_part_count(); ++k) {
		if (p.spaceship_parts()[u32(k)] <= 0) continue;
		p.spaceship_parts()[u32(k)] = 0;
		lost = true;
	}
	if (!lost) return;
	if (p.id() == screen_player(c)) {
		text_param(c, depth, 0, noun(c, depth, player_of(c, taker)));
		popup_text(c, depth, popup, ::source_literals::str_lostspaceship.ptr().addr);
	} else if (taker == screen_player(c)) {
		text_param(c, depth, 0, adjective(c, depth, p));
		popup_text(c, depth, popup, ::source_literals::str_destroyedspaceship.ptr().addr);
	} else {
		return;
	}
	show(c, depth, popup);
}

} // namespace civ3::players

namespace civ3::cities {

void capture_citizens(rc::Cpu& c, City city, int32_t taker, int32_t loser, bool involuntary, bool converted) {
	constexpr uint32_t depth = 0;
	const uint32_t popup = civ3::direct_at<civ3::ui::get_popup_form>(c, depth).addr;
	int32_t resisting = 0;
	const IdList zs = city.citizens();
	for (int32_t i = 0; i <= zs.last(); ++i) {
		const Citizen z{c, zs.object(i)};
		if (!z) continue;
		direct_at<citizens::set_owner>(c, depth, z, taker);
		if (involuntary) {
			if (!converted && civ3::direct_at<civ3::citizens::update_resistance>(c, depth,
				civ3::Citizen(c, z.addr), true))
				++resisting;
		} else if (z.race() == civ3::player(c, loser).race()) {
			z.race() = z.owner_race();
			z.race_turn() = the_game(c).turn();
			z.owner_race() = -1;
			z.owner_turn() = -1;
		}
	}
	if (screen_player(c) != int32_t{city.owner()} || resisting <= 0) return;
	int_param(c, depth, 0, resisting);
	const int32_t owner = city.owner();
	const int32_t government = civ3::player(c, owner).government();
	const uint32_t gender = static_cast<uint32_t>(civ3::direct_at<civ3::players::leader_gender>(c, depth,
		civ3::Player(c, player_of(c, owner).addr)));
	text_param(c, depth, 0, civ3::direct_at<civ3::biq::government::leader_title>(c, depth, civ3::biq::government::leader_title_receiver(c).addr,
		government, static_cast<int32_t>(gender)).addr);
	text_param(c, depth, 1, city.name().addr);
	popup_text(c, depth, popup, ::source_literals::str_resisters.ptr().addr);
	show(c, depth, popup);
}

void release_animation(rc::Cpu& c, City city, bool force) {
	const int32_t kind = city.animation_id();
	if (!kind) return;
	if (!force && kind == kept_animation && city.ctpg().infected()) return;
	direct_at<engine::unit_animation_release>(c, 0, the_unit_art(c), city.animation());
	city.animation_id() = 0;
}

} // namespace civ3::cities

namespace civ3::citizens {

void set_owner(rc::Cpu& c, Citizen z, int32_t player) {
	const int32_t race = civ3::player(c, player).race();
	if (race != z.race()) {
		z.owner_race() = race;
		z.owner_turn() = the_game(c).turn();
		return;
	}
	direct<set_resisting>(c, z, false);
	z.owner_race() = -1;
	z.owner_turn() = -1;
}

// The flag is compared and stored as the byte it is.
void set_resisting(rc::Cpu& c, Citizen z, bool resisting) {
	constexpr uint32_t depth = 0;
	if (z.status() == static_cast<uint8_t>(resisting)) return;
	const City city = find_city(the_city_list(c), z.city_id());
	if (!city) return;
	z.status() = static_cast<uint8_t>(resisting);
	::civ3::City(c, city.addr).assign_citizens_at(c, depth, 0);
	const int32_t worker = the_scenario(c).default_citizen();
	if (z.status()) {
		if (z.worker_type() != worker)
			civ3::direct_at<civ3::cities::reset_specialists>(c, depth, civ3::City(c, city.addr), 1, z.index());
		else
			civ3::direct_at<civ3::cities::stop_working_tile>(c, depth, civ3::City(c, city.addr), z.tile().get());
		::civ3::City(c, city.addr).assign_citizens_at(c, depth, 0);
		z.mood() = Citizen::resisting;
		return;
	}
	z.mood() = z.worker_type() == worker ? Citizen::content : Citizen::specialist;
	if (int32_t{city.owner()} != screen_player(c)) return;
	if (static_cast<uint32_t>(civ3::direct_at<civ3::cities::resisting_citizens>(c, depth, civ3::City(c, city.addr),
		static_cast<int32_t>(none)))) return;
	text_param(c, depth, 0, city.name().addr);
	civ3::direct_at<civ3::ui::main_screen_map_message>(c, depth, civ3::the_main_screen(c),
		int32_t{city.x()}, int32_t{city.y()}, ::civ3::source_literals::str_resistanceends.ptr().addr, 1);
}

} // namespace civ3::citizens

CIV3_ADAPTER(player_capture_city, civ3::players::capture_city);
CIV3_ADAPTER(player_do_capture_city, civ3::players::do_capture_city);
CIV3_ADAPTER(player_raze_captured_city, civ3::players::raze_captured_city);
CIV3_ADAPTER(player_choose_capital, civ3::players::choose_capital);
CIV3_ADAPTER(player_lose_spaceship, civ3::players::lose_spaceship);
CIV3_ADAPTER(city_capture_citizens, civ3::cities::capture_citizens);
CIV3_ADAPTER(city_release_animation, civ3::cities::release_animation);
CIV3_ADAPTER(citizen_set_owner, civ3::citizens::set_owner);
CIV3_ADAPTER(citizen_set_resisting, civ3::citizens::set_resisting);
