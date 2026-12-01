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
#include "civ3/game/interface.h"
#include "civ3/engine/state.h"
#include "civ3/net/state.h"
#include "civ3/game/audio.h"
#include "civ3/game/replay.h"
#include "civ3/net/layer_globals.h"
#include "civ3/globals.h"
#include "civ3/engine/snippets.h"
#include "civ3/engine/dataio.h"
#include "civ3/net/mp_object.h"
#include "civ3/engine/files.h"
#include "civ3/game/city.h"
#include "civ3/game/source_literals.h"
#include "civ3/net/multiplayer.h"
#include "civ3/game/map_queries.h"
#include "civ3/source_literals.h"
#include "civ3/exe_names.h"
#include "civ3/game/biq/building.h"
#include "civ3/game/biq/civilization.h"
#include "civ3/game/biq/government.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/biq/worker_job.h"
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
#include "civ3/game/state.h"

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
using civ3::Game;
using civ3::IdList;
using civ3::Map;
using civ3::Player;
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

uint32_t network() { return civ3::net::is_multiplayer() ? civ3::game::Popup::not_now : 0u; }
Civilization* civ_of(civ3::GameState& rules_state, int32_t race) {
	return &rules_state.scenario.civilizations[race];
}
int32_t& relation(Player* p, int32_t other, uint32_t k) { return p->relations[other][static_cast<int32_t>(k)]; }

// idiv's: a divide error for none and for the one quotient that does not fit.

void text_param(uint32_t index, const char* text) {
	civ3::engine::text_param_string(index, text, static_cast<int32_t>(none), static_cast<int32_t>(none));
}
void int_param(uint32_t index, int32_t value) {
	civ3::engine::text_param_int(index, value);
}
// The leader's title of a player of its government and gender, as the
// original inlines player_leader_gender; the noun and adjective of its
// civilization, as it inlines player_civ_noun and player_civ_adjective.
char* ruler_title(civ3::GameState& rules_state, Player* p) {
	const int32_t gender = p->custom_leader_name[0] ? p->custom_gender
	                                                                     : civ_of(rules_state, p->race)->leader_gender;
	return civ3::biq::government::leader_title(rules_state, &rules_state.leader_titles, p->government, gender);
}
const char* noun(civ3::GameState& rules_state, Player* p) {
	if (p->custom_noun[0]) return p->custom_noun.ptr();
	return civ_of(rules_state, p->race)->get_noun();
}
const char* adjective(civ3::GameState& rules_state, Player* p) {
	if (p->custom_adjective[0]) return p->custom_adjective.ptr();
	return civ_of(rules_state, p->race)->get_adjective();
}
// A raiding barbarian's tribe: the first RACE record's city names, 0x18
// bytes each.
const char* tribe_name(civ3::GameState& rules_state, Unit* u) {
	return rules_state.scenario.civilizations[0].city_names[u->barbarian_tribe].text.ptr();
}

// The popup's text (the original reaches its text slot through the
// virtual method, Popup::form_set_text or Popup::set_text_key alike), and its
// show.
void popup_text(civ3::game::Popup& popup, const char* key) {
	const uint32_t flag = network();
	popup.text(key, static_cast<int32_t>(none), nullptr, flag);
}
int32_t show(civ3::game::Popup& popup) {
	return popup.show();
}

// The C runtime's strcat into the game's temporary string.
void append(const char* s) { civ3::temp_str().append(s); }
// The city's great wonders as a link in the temporary string, the text's
// fourth parameter: each wonder's link starts the string anew, so only the
// last one's is in it. Whether it has one.
bool wonders_param(civ3::GameState& rules_state, City* city) {
	bool any = false;
	for (int32_t b = 0; b < rules_state.scenario.building_count; ++b) {
		if ((civ3::scenario::building(rules_state, b)->characteristics & 0xff & Building::wonder) != Building::wonder) continue;
		if (!city->has_improvement(rules_state, b, false)) continue;
		civ3::temp_str()[0] = 0;
		append(::civ3::source_literals::str_link_open.ptr());
		append(civ3::scenario::building(rules_state, b)->name.ptr());
		append(::civ3::source_literals::str_link_equals.ptr());
		append(civ3::scenario::building(rules_state, b)->civilopedia.ptr());
		append(::civ3::source_literals::str_link_close.ptr());
		any = true;
	}
	if (any) text_param(3, civ3::temp_str().ptr());
	return any;
}

// The loser's count of cities lost, and its end checked: in the game of
// elimination it is out with as many as the game's count.
void count_loss(civ3::GameState& rules_state, Player* loser, int32_t landmass, int32_t taker) {
	loser->cities_lost += 1;
	Game* game = &rules_state.game;
	const bool out = (game->flags & elimination_games) && loser->cities_lost >= game->unknown_340[static_cast<int32_t>(cities_to_eliminate)];
	loser->check_elimination(rules_state, landmass, taker, out);
}

} // namespace

// The city order's type and id are below the entry esp, at -4 and -8.
bool civ3::Player::capture_city(civ3::GameState& rules_state, City* city, Unit* u, bool involuntary, bool converted) {
	Player* p = this;

	int32_t order_id_storage{};
	int32_t order_type_storage{};
	int32_t& order_type = order_type_storage, &order_id = order_id_storage;
	int32_t bonus = 0;
	civ3::game::Popup popup(civ3::game::PopupKind::shared);
	bool wonders = false;
	const int32_t owner = city->owner;
	Tile* here = map::tile_at(rules_state, city->x, city->y);
	const int32_t landmass = static_cast<int16_t>(here->get_landmass());
	const int32_t level = city->culture_level;
	Player* loser = civ3::player(rules_state, owner);

	if (p->id == 0) {
		if (!u) return true;
		const auto count_owners = [&] {
			return city->count_citizens_of_race(civ3::player(rules_state, owner)->race);
		};
		const auto owner_gold = [&] {
			return civ3::player(rules_state, owner)->gold_rest + civ3::player(rules_state, owner)->gold_key;
		};
		bool production = false;
		if (city->size_level(rules_state) <= town &&
		    city->bombard_defence(rules_state) > 0) {
			// The walls go.
			const int32_t b = city->bombard_building(rules_state, nullptr);
			if (b != -1 && owner == civ3::game::the_interface().screen_player()) {
				text_param(0, ruler_title(rules_state, loser));
				text_param(1, city->name.ptr());
				text_param(2, tribe_name(rules_state, u));
				text_param(3, civ3::scenario::building(rules_state, b)->name.ptr());
				game::play_city_sound(rules_state, raid_sound);
				popup_text(popup, ::source_literals::str_barbarian_destroy_walls.ptr());
				show(popup);
			}
		} else if (city->shields > raid_shields || (count_owners() <= 1 && owner_gold() == 0)) {
			production = true;
		} else if (count_owners() > 1) {
			// A citizen.
			city->remove_population(rules_state, 1, civ3::player(rules_state, owner)->race, false);
			if (owner == civ3::game::the_interface().screen_player()) {
				text_param(0, city->name.ptr());
				text_param(1, tribe_name(rules_state, u));
				popup_text(popup, ::source_literals::str_barbarian_capture_city_population.ptr());
				game::play_city_sound(rules_state, raid_sound);
				show(popup);
			}
		} else {
			// The gold of a city of its owner's: at least 1 of what there is.
			int32_t taken = civ3::checked_div(owner_gold(), civ3::player(rules_state, owner)->city_count, "Player::capture_city");
			if (taken == 0) taken = owner_gold() > 1 ? 1 : owner_gold();
			civ3::players::split_treasury(civ3::player(rules_state, owner)->gold_key, civ3::player(rules_state, owner)->gold_rest, owner_gold() - taken);
			if (owner == civ3::game::the_interface().screen_player()) {
				text_param(0, city->name.ptr());
				text_param(1, tribe_name(rules_state, u));
				int_param(0, taken);
				popup_text(popup, ::source_literals::str_barbarian_capture_city_gold.ptr());
				game::play_city_sound(rules_state, raid_sound);
				show(popup);
			}
		}
		if (production) {
			// The production: the shields, or what an order with none
			// costs.
			const auto cost = [&] { return city->order_cost(rules_state); };
			city->shields = cost() > 0 ? 0 : cost();
			if (owner == civ3::game::the_interface().screen_player()) {
				text_param(0, city->name.ptr());
				text_param(1, tribe_name(rules_state, u));
				city->get_order(&order_type, &order_id);
				const int32_t type = order_type, id = order_id;
				if (type == order_improvement)
					text_param(2, civ3::scenario::building(rules_state, id)->name.ptr());
				else if (type == order_unit)
					text_param(2, civ3::scenario::unit_type(rules_state, id)->name.ptr());
				popup_text(popup, ::source_literals::str_barbarian_capture_city_production.ptr());
				game::play_city_sound(rules_state, raid_sound);
				show(popup);
			}
		}
		u->despawn(rules_state, 0, false, false, false, false, false, false);
		return true;
	}

	if (civ3::net::is_multiplayer()) {
		City* listed(static_cast<City*>(id_list::object(&rules_state.city_list, city->id)));
		if (listed) mp_city_flags()[listed->id] = 1;
		the_mp_object().MpObject::forget_city(city->id);
	}

	if (converted) {
		// The city's people go over to the taker: a person is asked, unless
		// in a network game, where the answer is a pending message; the AI
		// asks its accepts_converted_city.
		wonders = wonders_param(rules_state, city);
		if (p->id == civ3::game::the_interface().screen_player()) {
			if (civ3::net::is_multiplayer()) {
				MpObject* mp = &the_mp_object();
				mp->deferred_popup = wonders ? pending_wonder : pending_plain;
				mp->deferred_args[2] = owner;
				mp->deferred_args[1] = p->id;
				mp->deferred_args[0] = city->id;
				mp->deferred_args[3] = -1;
				return false;
			}
			text_param(0, ruler_title(rules_state, p));
			text_param(1, city->name.ptr());
			popup_text(popup, wonders ? ::civ3::source_literals::str_we_convert_city_with_wonder.ptr() : ::civ3::source_literals::str_we_convert_city.ptr());
			if (show(popup) == 1) {
				relation(loser, p->id, refused) += 1;
				return false;
			}
			return p->do_capture_city(rules_state, city, involuntary, converted);
		}
		if (!civ3::game::player_is_human(rules_state, p->id) && !static_cast<uint8_t>(p->accepts_converted_city(rules_state, city))) {
			if (owner == civ3::game::the_interface().screen_player()) {
				text_param(0, ruler_title(rules_state, loser));
				text_param(1, city->name.ptr());
				text_param(2, adjective(rules_state, p));
				text_param(3, noun(rules_state, p));
				popup_text(popup, ::source_literals::str_they_refused_to_convert_city.ptr());
				show(popup);
			}
			relation(loser, p->id, refused) += 1;
			return false;
		}
		if (civ3::game::player_is_human(rules_state, p->id) && civ3::net::is_multiplayer()) return false;
		if (owner == civ3::game::the_interface().screen_player()) {
			text_param(0, ruler_title(rules_state, loser));
			text_param(1, city->name.ptr());
			text_param(2, noun(rules_state, p));
			popup_text(popup, wonders ? ::source_literals::str_they_convert_city_with_wonder.ptr() : ::source_literals::str_they_convert_city.ptr());
			show(popup);
		}
		return p->do_capture_city(rules_state, city, involuntary, converted);
	}
	if (!involuntary) return p->do_capture_city(rules_state, city, involuntary, converted);

	// Taken by force: the loser's counts of it, the score, and the gold.
	if (p->id != 0 && civ3::player(rules_state, owner)->id != 0 && owner != p->id) {
		relation(loser, p->id, taken_13) += taken_weight;
		loser->set_relation(static_cast<uint32_t>(p->id), taken_14, relation(loser, p->id, taken_14) + taken_weight);
	}
	Game* game = &rules_state.game;
	if (game->flags & score_games) {
		p->victory_points[0] += game->unknown_340[static_cast<int32_t>(city_points)] * city->population.size;
		p->unknown_15b8[3] += game->unknown_340[static_cast<int32_t>(city_points)] * city->population.size;
	}
	// All of the gold of a last city, else a share by its level, twice that
	// for a unit that plunders.
	int32_t taken;
	if (civ3::player(rules_state, owner)->city_count == 1) {
		taken = loser->treasury();
	} else {
		taken = civ3::checked_div(loser->treasury(), civ3::player(rules_state, owner)->city_count, "Player::capture_city");
		const int32_t at = city->size_level(rules_state);
		if (at == town)
			taken /= 2;
		else if (at == city_level)
			taken = (taken * 3) / 4;
		if (u && (civ3::scenario::unit_type(rules_state, u->type)->actions[UnitType::special_actions] & plunders)) bonus = taken;
	}
	p->set_treasury(p->gold_rest + bonus + taken + p->gold_key);
	loser->set_treasury(loser->treasury() - taken);

	// A city of none of the taker's citizens and none of its culture: a lone
	// citizen of the loser's in a city of the first cultural level is
	// destroyed with it, else the city loses a citizen.
	if (static_cast<uint32_t>(city->count_citizens_of_race(p->race)) == 0 &&
	    city->culture[p->id] == 0) {
		if (city->population.size == 1) {
			if (city->count_citizens_of_race(civ3::player(rules_state, owner)->race) == 1 &&
			    level == 1) {
				if (p->id == civ3::game::the_interface().screen_player()) {
					text_param(0, ruler_title(rules_state, p));
					text_param(1, city->name.ptr());
					int_param(0, bonus + taken);
					popup_text(popup, ::source_literals::str_we_destroy_city_gold.ptr());
					show(popup);
				} else if (owner == civ3::game::the_interface().screen_player()) {
					text_param(0, ruler_title(rules_state, loser));
					text_param(1, city->name.ptr());
					text_param(2, noun(rules_state, p));
					int_param(0, taken);
					popup_text(popup, ::source_literals::str_they_destroy_city_gold.ptr());
					show(popup);
				}
				city->raze(rules_state, p->id, false);
				count_loss(rules_state, loser, landmass, p->id);
				return false;
			}
		} else {
			if (p->id != 0 && civ3::player(rules_state, owner)->id != 0 && owner != p->id) {
				relation(loser, p->id, taken_13) += 1;
				relation(loser, p->id, taken_14) += 1;
			}
			city->remove_population(rules_state, 1, -1, false);
		}
	}

	// Kept or razed: a person on the screen chooses, the AI by its razes_captured_city.
	wonders = wonders_param(rules_state, city);
	if (p->id == civ3::game::the_interface().screen_player() && !civ3::net::is_multiplayer()) {
		text_param(0, ruler_title(rules_state, p));
		text_param(1, city->name.ptr());
		int_param(0, bonus + taken);
		popup_text(popup, wonders ? ::source_literals::str_seize_city_with_wonder.ptr() : ::source_literals::str_we_capture_city_gold.ptr());
		if (show(popup) != 1) return p->do_capture_city(rules_state, city, involuntary, converted);
		p->raze_captured_city(rules_state, city);
		count_loss(rules_state, loser, landmass, p->id);
		return false;
	}
	if (!civ3::game::player_is_human(rules_state, p->id) && static_cast<uint8_t>(p->razes_captured_city(rules_state, city))) {
		if (owner == civ3::game::the_interface().screen_player()) {
			text_param(0, ruler_title(rules_state, loser));
			text_param(1, city->name.ptr());
			text_param(2, noun(rules_state, p));
			int_param(0, taken);
			popup_text(popup, wonders ? ::source_literals::str_city_razed_with_wonder.ptr() : ::source_literals::str_they_raze_city_gold.ptr());
			show(popup);
		}
		p->raze_captured_city(rules_state, city);
		count_loss(rules_state, loser, landmass, p->id);
		return false;
	}
	if (owner == civ3::game::the_interface().screen_player()) {
		text_param(0, ruler_title(rules_state, loser));
		text_param(1, city->name.ptr());
		text_param(2, noun(rules_state, p));
		int_param(0, taken);
		popup_text(popup, wonders ? ::source_literals::str_city_lost_with_wonder.ptr() : ::source_literals::str_they_capture_city_gold.ptr());
		show(popup);
	}
	return p->do_capture_city(rules_state, city, involuntary, converted);
}

// The copy of the city's CTPG is a local at -0x3c to -0xc, a sea's
// direction at -0x44 and neighbor_offset's offsets at -0x4c and -0x48.
bool civ3::Player::do_capture_city(civ3::GameState& rules_state, City* city, bool involuntary, bool converted) {
	Player* p = this;

	int32_t direction{};
	int32_t dy_storage{};
	int32_t dx_storage{};
	int32_t& dx = dx_storage, &dy = dy_storage;

	// The city's CTPG is kept through the change and put back after it.
	ZeroFilled<CityCtpg> saved_storage(rules_state);
	CityCtpg* saved = saved_storage.get();
	saved->DataIO::assign(&city->ctpg);
	saved->unknown_1c = city->ctpg.unknown_1c;
	saved->unknown_20 = city->ctpg.unknown_20;
	saved->year = city->ctpg.year;
	saved->infected = city->ctpg.infected;
	saved->losses = city->ctpg.losses;
	const int32_t owner = city->owner;
	const int32_t level = city->culture_level;
	Tile* here = map::tile_at(rules_state, city->x, city->y);
	const int32_t landmass = static_cast<int16_t>(here->get_landmass());
	Player* loser = civ3::player(rules_state, owner);
	const auto has = [&](int32_t b) { return city->has_improvement(rules_state, b, false); };
	const auto remove = [&](int32_t b) { city->add_or_remove_improvement(rules_state, b, 0u, 0u); };
	const auto unprotected = [&](int32_t b) {
		return static_cast<uint8_t>(city->has_unprotected_improvement(rules_state, b)) != 0;
	};

	// The capital: the spaceship lost, the loser's new capital, the palace
	// gone.
	if (city->id == civ3::player(rules_state, owner)->capital) {
		loser->lose_spaceship(rules_state, p->id);
		loser->capital_taker = p->id;
		loser->capital_loss_turns = 1;
		loser->choose_capital(rules_state, city);
		for (int32_t b = 0; b < rules_state.scenario.building_count; ++b)
			if (has(b) && (civ3::scenario::building(rules_state, b)->flags & palace)) remove(b);
	}
	// The buildings of culture go, and by force without the taker's
	// citizens a building in 4 more; the small wonders.
	for (int32_t b = 0; b < rules_state.scenario.building_count; ++b)
		if (unprotected(b) && civ3::scenario::building(rules_state, b)->culture > 0) remove(b);
	if (involuntary && !converted &&
	    static_cast<uint32_t>(city->count_citizens_of_race(p->race)) == 0) {
		for (int32_t b = 0; b < rules_state.scenario.building_count; ++b) {
			if (!unprotected(b)) continue;
			if ((rules_state.game.random.draw(sacked) & 0xffff) == 0) remove(b);
		}
	}
	for (int32_t b = 0; b < rules_state.scenario.building_count; ++b)
		if (has(b) && (civ3::scenario::building(rules_state, b)->characteristics & 0xff & small_wonder) == small_wonder) remove(b);

	// The players' cities by landmass that it was [guess: their targets].
	Game* game = &rules_state.game;
	for (uint32_t k = 1; k < Player::count; ++k) {
		Player* q = player(rules_state, k);
		if (!(game->player_bits & civ3::bit(q->id))) continue;
		if (q->unknown_1608[landmass] == city->id) q->unknown_1608[landmass] = -1;
		if (q->unknown_160c[landmass] == city->id) q->unknown_160c[landmass] = -1;
	}
	// The units it was the city of wake.
	IdList* units = &rules_state.unit_list;
	for (int32_t i = 0; i <= units->last; ++i) {
		Unit* u = find_unit(units, i);
		if (u && u->ai_city == city->id) u->wake(rules_state);
	}
	city->set_production(rules_state, 0, -1, 0u);

	// The counts of its buildings, cities and cities by landmass, and its
	// owner.
	for (int32_t b = 0; b < rules_state.scenario.building_count; ++b) {
		if (!has(b)) continue;
		int16_t& lost = civ3::player(rules_state, owner)->building_counts[b];
		if (lost > 0) lost -= 1;
		p->building_counts[b] += 1;
	}
	civ3::player(rules_state, owner)->city_count -= 1;
	p->city_count += 1;
	loser->cities_on_landmass[landmass] -= 1;
	p->cities_on_landmass[landmass] += 1;
	city->owner = static_cast<uint8_t>(p->id);

	// Its tile's roads, with the railroad where the taker knows its tech.
	const int32_t x = city->x, y = city->y;
	Map* map = &rules_state.scenario.map;
	const int32_t index = static_cast<int32_t>((static_cast<uint32_t>(map->width >> 1) * static_cast<uint32_t>(y) + ((static_cast<uint32_t>(x) & 0xffff) >> 1)) & 0xffff);
	if (map->tile(rules_state, index)->road_bonus(rules_state)) {
		const auto jobs = rules_state.scenario.worker_jobs;
		const bool railroad = p->has_tech(rules_state, jobs[railroad_job].required_tech);
		map->tile(rules_state, index)->set_flags(rules_state, 0, railroad ? road_and_railroad : road, x, y);
	}

	// The loser's units there: by force they go; else they go home to its
	// capital, ships of a small sea to the sea near the city, and those left
	// go.
	for (int32_t i = 0; i <= units->last; ++i) {
		Unit* u = find_unit(units, i);
		if (!u || u->x != city->x || u->y != city->y || u->owner != owner) continue;
		if (u->containing_army(rules_state)) continue;
		if (involuntary) {
			u->despawn(rules_state, p->id, false, false, false, false, false, false);
			continue;
		}
		City* capital = find_city(&rules_state.city_list, civ3::player(rules_state, owner)->capital);
		if (capital) {
			u->set_state(rules_state, no_orders);
			bool home = true;
			if (civ3::scenario::unit_type(rules_state, u->type)->unit_class == sea) {
				const int32_t s = capital->largest_adjacent_sea(rules_state);
				if (s == -1 || map->continents[s].tile_count <= small_sea) {
					home = false;
					rules_state.scenario.map.sea_direction(rules_state, int32_t{city->x}, int32_t{city->y}, owner, &direction, nullptr);
					const int32_t dir = direction;
					if (dir) {
						map::neighbor_offset(dir, &dx, &dy);
						const int32_t nx = map->wrap_x(city->x + dx);
						const int32_t ny = map->wrap_y(city->y + dy);
						if (nx >= 0 && nx < map->width && ny >= 0 && ny < map->height)
							u->move(rules_state, nx, ny);
					}
				}
			}
			if (home) u->move(rules_state, capital->x, capital->y);
		}
		if (u->x == city->x && u->y == city->y)
			u->despawn(rules_state, owner, false, false, false, false, false, false);
	}
	if (civ3::net::is_multiplayer()) the_mp_object().MpObject::send_city(city->id, 0);

	// The taker's first city is its capital, with the palace.
	if (p->city_count == 1) {
		p->set_capital(rules_state, city);
		for (int32_t b = 0; b < rules_state.scenario.building_count; ++b) {
			if (!(civ3::scenario::building(rules_state, b)->flags & palace)) continue;
			city->add_or_remove_improvement(rules_state, b, 1u, 0u);
			break;
		}
	}
	p->recompute_auto_improvements(rules_state);
	loser->recompute_auto_improvements(rules_state);

	// Its fields anew: no food, no shields toward its new order, its grace,
	// the unhappiness of the draft and of rushing halved by force but
	// between people, its status bits, propaganda and CTPG.
	city->food = 0;
	const auto cost = [&] { return city->order_cost(rules_state); };
	city->shields = cost() > 0 ? 0 : cost();
	city->set_flip_grace(rules_state, involuntary && !converted ? grace_taken : grace_other);
	if (involuntary && (!civ3::game::player_is_human(rules_state, p->id) || !civ3::game::player_is_human(rules_state, civ3::player(rules_state, owner)->id))) {
		city->draft_unhappy_turns = city->draft_unhappy_turns / 2;
		city->rush_unhappy_turns = city->rush_unhappy_turns / 2;
	}
	city->status &= ~status_cleared;
	city->propaganda_unhappy = 0;
	// The original restores the saved DataIO fields and CTPG values while
	// retaining the city's vtable (player_do_capture_city at 0x00564800).
	DataIO* io = &city->ctpg;
	io->last_error = saved->last_error;
	io->fourcc = saved->fourcc;
	io->size = saved->size;
	io->reserved = saved->reserved;
	io->block_begin = saved->block_begin;
	io->block_end = saved->block_end;
	city->ctpg.unknown_1c = saved->unknown_1c;
	city->ctpg.unknown_20 = saved->unknown_20;
	city->ctpg.year = saved->year;
	city->ctpg.infected = saved->infected;
	city->ctpg.losses = saved->losses;
	city->release_animation(false);

	// Its governor, a network game's person's left to the network.
	if (civ3::net::is_multiplayer() && civ3::game::player_is_human(rules_state, civ3::player(rules_state, city->owner)->id)) {
		if (int32_t{city->owner} == civ3::game::the_interface().screen_player())
			the_mp_object().MpObject::send_city_owner(city->id, civ3::game::the_interface().screen_player());
	} else {
		city->set_default_governor(rules_state);
	}
	// Its culture: the loser's, with the GAME section's rule, else its own
	// income anew.
	if (rules_state.scenario.game_setup.retain_culture) {
		const int32_t kept = city->culture[owner];
		city->culture[int32_t{city->owner}] = kept > 0 ? kept : 0;
	} else {
		city->recompute_culture_income(rules_state);
	}
	city->recompute_cultural_level(rules_state, true, false, false);
	const auto governments = rules_state.scenario.governments;
	if (governments[p->government].force_resettlement) city->force_resettlement(rules_state);
	city->capture_citizens(rules_state, p->id, owner, involuntary, converted);
	city->recompute_yields_and_happiness(rules_state);
	p->recompute_maintenance(rules_state);
	loser->recompute_maintenance(rules_state);
	city->assign_citizens(rules_state, 0);
	city->ai_set_production(rules_state, 0);
	rules_state.replay.add(rules_state, replay_taken, p->id, static_cast<int16_t>(city->x), static_cast<int16_t>(city->y), city->name.ptr(), 0);

	// A defender for a converted city, or one that changed hands between
	// AIs; the taker on the screen sees a city taken by force.
	if (converted || (!involuntary && !civ3::game::player_is_human(rules_state, p->id) && !civ3::game::player_is_human(rules_state, civ3::player(rules_state, owner)->id))) {
		const uint32_t type = static_cast<uint32_t>(city->best_defender(rules_state, 0, 1));
		p->spawn_unit(rules_state, static_cast<int32_t>(type), int32_t{city->x}, int32_t{city->y}, static_cast<int32_t>(none), static_cast<int32_t>(none), 0, 0, static_cast<int32_t>(none));
	}
	if (involuntary && p->id == civ3::game::the_interface().screen_player() && !civ3::net::is_multiplayer())
		city->zoom_to(0);

	// The map around it refreshed: the original looks for a tile of the area
	// that the screen player sees, but its index is the flag, which is not 0
	// past the last tile, so the refresh always comes.
	for (int32_t k = 0; k < area_tiles; ++k) {
		map::neighbor_offset(k, &dx, &dy);
		const int32_t nx = city->x + dx;
		const int32_t ny = city->y + dy;
		const int32_t wx = !(map->wrap_flags & Map::wraps_x) ? nx : nx < 0 ? nx + map->width : nx >= map->width ? nx - map->width : nx;
		const int32_t wy = !(map->wrap_flags & Map::wraps_y) ? ny : ny < 0 ? ny + map->height : ny >= map->height ? ny - map->height : ny;
		if (wx < 0 || wx >= map->width || wy < 0 || wy >= map->height) continue;
		const int32_t at = static_cast<int32_t>((static_cast<uint32_t>(map->width >> 1) * static_cast<uint32_t>(wy) + ((static_cast<uint32_t>(wx) & 0xffff) >> 1)) & 0xffff);
		const int32_t viewer = civ3::player(rules_state, civ3::game::the_interface().screen_player())->id;
		if (map->tile(rules_state, at)->explored & civ3::bit(viewer)) break;
	}
	civ3::game::the_interface().refresh_map(int32_t{city->x}, int32_t{city->y}, level);
	civ3::game::the_interface().redraw_map();

	count_loss(rules_state, loser, landmass, p->id);
	for (uint32_t k = 1; k < Player::count; ++k) {
		Player* q = player(rules_state, k);
		if (game->player_bits & civ3::bit(q->id)) q->recompute_landmasses(rules_state, true);
	}
	return false;
}

void civ3::Player::raze_captured_city(civ3::GameState& rules_state, City* city) {
	Player* p = this;
	const int32_t owner = city->owner;
	civ3::player(rules_state, owner)->relations[p->id][Player::abandoned_cities] += 1;
	for (int32_t n = city->population.size / 2; n > 0; --n) {
		p->spawn_unit(rules_state, static_cast<int32_t>(rules_state.scenario.rules.captured_unit), int32_t{city->x}, int32_t{city->y}, static_cast<int32_t>(none), static_cast<int32_t>(none), 0, 0, civ3::player(rules_state, city->owner)->race);
	}
	city->raze(rules_state, p->id, false);
}

// neighbor_offset's offsets are at -8 and -4.
void civ3::Player::choose_capital(civ3::GameState& rules_state, City* lost) {
	Player* p = this;

	int32_t dy_storage{};
	int32_t dx_storage{};
	int32_t& dx = dx_storage, &dy = dy_storage;
	City* best = nullptr;
	int32_t most = 0;
	IdList* cities = &rules_state.city_list;
	Map* map = &rules_state.scenario.map;
	for (int32_t i = 0; i <= cities->last; ++i) {
		City* city = find_city(cities, i);
		if (!city || city == lost || int32_t{city->owner} != p->id) continue;
		const int32_t race = p->race;
		int32_t score = city->population.size;
		score = score + map::count_units_at(rules_state, city->x, city->y, capital_units, -1, 0, -1);
		score = score + city->count_citizens_of_race(race) * 2;
		for (int32_t k = 1; k < capital_tiles; ++k) {
			map::neighbor_offset(k, &dx, &dy);
			int32_t x = city->x + dx;
			if (map->wrap_flags & Map::wraps_x) x = x < 0 ? x + map->width : x >= map->width ? x - map->width : x;
			int32_t y = city->y + dy;
			if (map->wrap_flags & Map::wraps_y) y = y < 0 ? y + map->height : y >= map->height ? y - map->height : y;
			if (x < 0 || x >= map->width || y < 0 || y >= map->height) continue;
			City* near = map::city_at(rules_state, x, y);
			if (!near || near == lost || int32_t{near->owner} != p->id) continue;
			score = score + near->size_level(rules_state) + 1;
		}
		if (score > most) {
			most = score;
			best = city;
		}
	}
	if (!best) {
		p->set_capital(rules_state, nullptr);
		return;
	}
	p->set_capital(rules_state, best);
	for (int32_t b = 0; b < rules_state.scenario.building_count; ++b) {
		if (!(civ3::scenario::building(rules_state, b)->flags & palace)) continue;
		best->add_or_remove_improvement(rules_state, b, 1u, 0u);
		return;
	}
}

void civ3::Player::lose_spaceship(civ3::GameState& rules_state, int32_t taker) {
	Player* p = this;
	civ3::game::Popup popup(civ3::game::PopupKind::shared);
	bool lost = false;
	for (int32_t k = 0; k < rules_state.scenario.rules.spaceship_part_count; ++k) {
		if (p->spaceship_parts[k] <= 0) continue;
		p->spaceship_parts[k] = 0;
		lost = true;
	}
	if (!lost) return;
	if (p->id == civ3::game::the_interface().screen_player()) {
		text_param(0, noun(rules_state, civ3::player(rules_state, taker)));
		popup_text(popup, ::source_literals::str_lostspaceship.ptr());
	} else if (taker == civ3::game::the_interface().screen_player()) {
		text_param(0, adjective(rules_state, p));
		popup_text(popup, ::source_literals::str_destroyedspaceship.ptr());
	} else {
		return;
	}
	show(popup);
}

void civ3::City::capture_citizens(civ3::GameState& rules_state, int32_t taker, int32_t loser, bool involuntary, bool converted) {
	City* city = this;
	civ3::game::Popup popup(civ3::game::PopupKind::shared);
	int32_t resisting = 0;
	IdList* zs = &city->citizens;
	for (int32_t i = 0; i <= zs->last; ++i) {
		Citizen* z{static_cast<Citizen*>(zs->object(i))};
		if (!z) continue;
		z->set_owner(rules_state, taker);
		if (involuntary) {
			if (!converted && z->update_resistance(rules_state, true))
				++resisting;
		} else if (z->race == civ3::player(rules_state, loser)->race) {
			z->race = z->owner_race;
			z->race_turn = rules_state.game.turn;
			z->owner_race = -1;
			z->owner_turn = -1;
		}
	}
	if (civ3::game::the_interface().screen_player() != int32_t{city->owner} || resisting <= 0) return;
	int_param(0, resisting);
	const int32_t owner = city->owner;
	const int32_t government = civ3::player(rules_state, owner)->government;
	const uint32_t gender = static_cast<uint32_t>(civ3::player(rules_state, owner)->leader_gender(rules_state));
	text_param(0, civ3::biq::government::leader_title(rules_state, &rules_state.leader_titles, government, static_cast<int32_t>(gender)));
	text_param(1, city->name.ptr());
	popup_text(popup, ::source_literals::str_resisters.ptr());
	show(popup);
}

void civ3::City::release_animation(bool force) {
	City* city = this;
	const int32_t kind = city->animation_id;
	if (!kind) return;
	if (!force && kind == kept_animation && city->ctpg.infected) return;
	the_unit_art().release_animation(&city->animation);
	city->animation_id = 0;
}

void civ3::Citizen::set_owner(civ3::GameState& rules_state, int32_t player) {
	Citizen* z = this;
	const int32_t race = civ3::player(rules_state, player)->race;
	if (race != z->race) {
		z->owner_race = race;
		z->owner_turn = rules_state.game.turn;
		return;
	}
	z->set_resisting(rules_state, false);
	z->owner_race = -1;
	z->owner_turn = -1;
}

// The flag is compared and stored as the byte it is.
void civ3::Citizen::set_resisting(civ3::GameState& rules_state, bool resisting) {
	Citizen* z = this;
	if (z->status == static_cast<uint8_t>(resisting)) return;
	City* city = find_city(&rules_state.city_list, z->city_id);
	if (!city) return;
	z->status = static_cast<uint8_t>(resisting);
	city->assign_citizens(rules_state, 0);
	const int32_t worker = rules_state.scenario.default_citizen;
	if (z->status) {
		if (z->worker_type != worker)
			city->reset_specialists(rules_state, 1, z->index);
		else
			city->stop_working_tile(rules_state, z->tile);
		city->assign_citizens(rules_state, 0);
		z->mood = Citizen::resisting;
		return;
	}
	z->mood = z->worker_type == worker ? Citizen::content : Citizen::specialist;
	if (int32_t{city->owner} != civ3::game::the_interface().screen_player()) return;
	if (static_cast<uint32_t>(city->resisting_citizens(static_cast<int32_t>(none)))) return;
	text_param(0, city->name.ptr());
	civ3::game::the_interface().map_message(int32_t{city->x}, int32_t{city->y}, ::civ3::source_literals::str_resistanceends.ptr(), 1);
}

