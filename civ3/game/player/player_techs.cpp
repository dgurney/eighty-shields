// What a new tech does for a player (civ3/include/civ3/game/player.h): the
// tech given and what
// follows from it, the cities' works and builds it changes, a new era with
// its free techs, and the barbarians' uprising at an era's second player.
//
// Its calls keep the original depths below the locals whose addresses it passes.

#include "civ3/engine/flc.h"
#include "civ3/net/state.h"
#include "civ3/engine/state.h"
#include "civ3/net/mp_object.h"
#include "civ3/engine/unit_art.h"
#include "civ3/game/replay.h"
#include "civ3/engine/snippets.h"
#include "civ3/engine/files.h"
#include "civ3/engine/sprites.h"
#include "civ3/game/audio.h"
#include "civ3/source_literals.h"
#include "civ3/net/multiplayer.h"
#include "civ3/game/map_queries.h"
#include "civ3/game/palace.h"
#include "civ3/game/trade_net.h"
#include "civ3/game/interface.h"
#include "civ3/globals.h"
#include "civ3/exe_names.h"
#include "civ3/game/biq/worker_job.h"
#include "civ3/game/tutorial.h"
#include "civ3/game/unit_state.h"
#include "civ3/net/layer_globals.h"
#include <bit>

#include "civ3/game/biq/building.h"
#include "civ3/game/biq/civilization.h"
#include "civ3/game/biq/game_rules.h"
#include "civ3/game/biq/government.h"
#include "civ3/game/biq/leader.h"
#include "civ3/game/biq/resource.h"
#include "civ3/game/biq/tech.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/city.h"
#include "civ3/game/game.h"
#include "civ3/game/map.h"
#include "civ3/game/map_scenario.h"
#include "civ3/game/player.h"
#include "civ3/game/random.h"
#include "civ3/game/scenario.h"
#include "civ3/game/tile.h"
#include "civ3/game/unit.h"
#include "civ3/net/senders.h"
#include "civ3/game/state.h"

namespace {
namespace source_literals {

CIV3_STRING(str_achieved, "ACHIEVED_");
CIV3_STRING(str_newscileader, "NEWSCILEADER");
CIV3_STRING(str_summary_barbarian_explosion_city, "SUMMARY_BARBARIAN_EXPLOSION_CITY");
CIV3_STRING(str_summary_reveal_map, "SUMMARY_REVEAL_MAP");
CIV3_STRING(str_summary_wonder_obsolete, "SUMMARY_WONDER_OBSOLETE");
CIV3_STRING(str_tech_free, "TECH_FREE");

} // namespace source_literals
} // namespace

namespace {

using civ3::City;
using civ3::Map;
using civ3::Player;
using civ3::Tile;
using civ3::Unit;
constexpr uint32_t none = 0xFFFFFFFFu;
// TECH flags: the contact's offer of the diplomats' screen (WRITING), two
// that change the trade network's connections [guess: roads and harbours],
// a free tech to the first to learn it, and the map revealed.
constexpr uint32_t tech_writing = 1, tech_connections = 0x2000 | 0x4000, tech_free = 0x200000, tech_reveal_map = 0x400000;
// Game::flags of a score kept (the wonders' and techs' points) and of
// scientific leaders.
constexpr uint32_t score_rules = 0x26000, science_leaders = 0x40000;
// The game's victory conditions' points of an advance (Game::unknown_340).
constexpr uint32_t advance_points = 7;
// A scientific leader's chance in 100, more for a scientific civilization
// (trait 3), and the replay's event of one.
constexpr int32_t leader_chance = 3, scientific_leader_chance = 5;
constexpr uint32_t trait_scientific = 3, replay_leader = 0xd;
// The civilopedia's kind of a tech's links.
constexpr uint32_t link_tech = 6;
// The network's pending message (the mp object's 0x2064 on): its kind of
// the diplomats' offer.
constexpr uint32_t pending_writing = 1;
// The worker job whose tech, once known, has the cities' tiles' flags
// set [guess: which], by its offset in the TFRM records.
// A city's tile's flags so set, a city's order of a unit, and the sound of
// a new era.
constexpr uint32_t tile_flags_kind = 0, tile_flags_mask = 3;
constexpr int32_t order_unit = 2;
constexpr uint32_t sound_new_era = 0x36;
// The palace's upgrade of each era, and the eras.
constexpr uint32_t era_palace[4] = {1, 2, 4, 8};
constexpr int32_t last_era = 3;
// A sea's size above which it is no lake.
constexpr int32_t lake_tiles = 20;
// TECH flags of a tech that an era's end does not need, and the main
// screen's player.
constexpr uint32_t tech_optional = 0x20000;

// A coordinate wrapped onto a map that wraps that way.

bool diplomacy_open() { return civ3::game::the_interface().in_diplomacy(); }

uint32_t tech_mask(civ3::GameState& rules_state, int32_t t) { return static_cast<uint32_t>(rules_state.game.per_tech_1[t]); }
civ3::biq::Civilization* civ_of(civ3::GameState& rules_state, int32_t race) {
	return &rules_state.scenario.civilizations[race];
}
bool owns(Player* p, City* city) { return city && int32_t{city->owner} == p->id; }

void text_param(uint32_t i, char* text) {
	civ3::engine::text_param_string(i, text, static_cast<int32_t>(none), static_cast<int32_t>(none));
}
void summary(const char* key) {
	civ3::game::the_interface().notice(key, civ3::game::NoticeAction::none);
}
// A unit's name: its own, else its type's.
char* unit_name(civ3::GameState& rules_state, Unit* u) {
	return u->name[0]
	           ? u->name.ptr()
	           : rules_state.scenario.unit_types[u->type].name.ptr();
}

// The tile at a place of the map, as the original inlines tile_at's index.

// A tech to a player, by the network in a network game but for `local`.
void give(civ3::GameState& rules_state, Player* p, int32_t t, uint32_t researched, uint32_t silent, uint32_t era_check, bool local) {
	if (civ3::net::is_multiplayer() && !local)
		civ3::the_mp_object().MpObject::unlock_technology(p->id, t, researched, silent, era_check);
	else
		p->unlock_technology(rules_state, t, researched, silent, era_check);
}

// The C runtime's strcat onto the game's temporary string, which the
// original inlines.

} // namespace

// The future tech (the tech count) counts one more and leaves the research
// at none; another tech it lacks goes into the game's mask of who knows it.
// What the person learns other than by research and not silently it is
// told of (TECH_FREE). Then its cities and trade, the score, a scientific
// leader to the first to learn it, the eras, the next research, the
// governments it allows, the wonders it makes obsolete, its contacts'
// diplomats, the revealed map, the achievement, and the free tech of
// Philosophy's kind. The popup's picture is a local below the entry esp.
void civ3::Player::unlock_technology(civ3::GameState& rules_state, int32_t t, uint32_t researched_arg, uint32_t silent_arg, uint32_t era_check) {
	Player* p = this;
	const bool researched = static_cast<uint8_t>(researched_arg) != 0, silent = static_cast<uint8_t>(silent_arg) != 0;
	ZeroFilled<Sprite> picture_storage;
	Sprite* picture = picture_storage.get();
	bool free_tech = false;
	civ3::game::Popup popup(civ3::game::PopupKind::shared);
	const auto finish = [&] {
		popup.drop_picture(picture);
		picture->release();
	};
	if (t < 0) return finish();
	if (t == rules_state.scenario.tech_count) {
		p->research_bulbs = 0;
		p->research_turns = 0;
		p->future_techs = p->future_techs + 1;
		return finish();
	}
	if (t == -1 || (tech_mask(rules_state, t) & civ3::bit(p->id))) return finish();
	rules_state.game.per_tech_1[t] = static_cast<int32_t>(tech_mask(rules_state, t) | civ3::bit(p->id));
	p->tech_count = p->tech_count + 1;
	const bool screen = p->id == civ3::game::the_interface().screen_player();
	if (screen && !researched && !silent) {
		const int32_t gender = p->custom_leader_name[0] ? p->custom_gender
		                                                                     : int32_t{civ_of(rules_state, p->race)->leader_gender};
		text_param(0, civ3::biq::government::leader_title(rules_state, &rules_state.leader_titles, p->government, gender));
		text_param(1, rules_state.scenario.researcher_name(static_cast<uint32_t>(p->era)));
		const uint32_t link = static_cast<uint32_t>(civ3::game::the_interface().civilopedia_link(t, static_cast<int32_t>(link_tech)));
		civ3::engine::text_param_link(0, civ3::scenario::tech(rules_state, t)->name.ptr(), static_cast<int32_t>(link));
		const uint32_t flag = civ3::net::is_multiplayer() ? civ3::game::Popup::not_now : 0u;
		popup.text(::source_literals::str_tech_free.ptr(), static_cast<int32_t>(none), nullptr, flag);
		civ3::game::the_interface().tech_picture(t, picture);
		popup.sprite_picture(picture, t);
		popup.show();
	}
	p->after_new_tech(rules_state);
	p->recompute_auto_improvements(rules_state);
	Game* game = &rules_state.game;
	if (game->turn > 0 && (game->flags & score_rules)) {
		const int32_t points = game->unknown_340[static_cast<int32_t>(advance_points)];
		p->victory_points[0] = civ3::scenario::tech(rules_state, t)->cost * points + p->victory_points[0];
		p->unknown_15b8[2] = civ3::scenario::tech(rules_state, t)->cost * points + p->unknown_15b8[2];
	}
	if (civ3::scenario::tech(rules_state, t)->flags & tech_connections)
		rules_state.trade_net.recompute_city_connections(rules_state, 0);
	for (int32_t g = 0; g < rules_state.scenario.resource_count; ++g) {
		if (rules_state.scenario.resources[g].required_tech != t) continue;
		rules_state.trade_net.recompute_player_connections(rules_state, p->id, true, false, static_cast<int32_t>(none));
		rules_state.trade_net.recompute_resources(rules_state, static_cast<uint8_t>(silent_arg) != 0);
		for (int32_t i = 0; i <= rules_state.city_list.last; ++i) {
			City* city{static_cast<City*>(id_list::object(&rules_state.city_list, i))};
			if (city && int32_t{city->owner} == p->id) city->recompute_yields_and_happiness(rules_state);
		}
		break;
	}
	// The first to learn it.
	bool first = true;
	for (int32_t q = 1; q < int32_t{Player::count} && first; ++q) {
		const int32_t id = player(rules_state, q)->id;
		if (id != p->id && t != rules_state.scenario.tech_count && (tech_mask(rules_state, t) & civ3::bit(id))) first = false;
	}
	if (first) {
		free_tech = (civ3::scenario::tech(rules_state, t)->flags & tech_free) != 0;
		if (researched && game->turn > 0 && (game->flags & science_leaders)) {
			const int32_t type = rules_state.scenario.rules.battle_created_unit;
			const int32_t chance = static_cast<uint8_t>(civ_of(rules_state, p->race)->has_trait(static_cast<int32_t>(trait_scientific)))
			                           ? scientific_leader_chance
			                           : leader_chance;
			City* capital = find_city(&rules_state.city_list, p->capital);
			if ((game->random.draw(100) & 0xFFFF) < chance && capital) {
				Unit* u = p->spawn_unit(rules_state, type, int32_t{capital->x}, int32_t{capital->y}, static_cast<int32_t>(none), static_cast<int32_t>(none), 1, 2, static_cast<int32_t>(none));
				if (u) {
					if (civ3::game::the_interface().screen_player() == p->id) {
						text_param(0, unit_name(rules_state, u));
						civ3::game::the_interface().map_message(u->x, u->y, ::source_literals::str_newscileader.ptr(), 0);
					}
					rules_state.replay.add(rules_state, replay_leader, static_cast<uint8_t>(u->owner), static_cast<int16_t>(u->x), static_cast<int16_t>(u->y), unit_name(rules_state, u), 0);
				}
			}
		}
	}
	if (static_cast<uint8_t>(era_check))
		while (p->advance_era(rules_state)) p->enter_new_era(rules_state, silent_arg, 0);
	if (p->research == t) {
		const int32_t next = p->choose_next_research(rules_state, researched_arg);
		if (next != p->research) {
			p->research = next;
			p->research_bulbs = 0;
			p->research_turns = 0;
		}
		if (civ3::net::is_multiplayer() && p->id == civ3::game::the_interface().screen_player())
			the_mp_object().MpObject::send_research(p->research);
	}
	// What the screen's player hears of, but while the diplomacy screen is
	// open.
	const auto told = [&] { return p->id == civ3::game::the_interface().screen_player() && !diplomacy_open() && (researched || !silent); };
	if (game->human_players & civ3::bit(p->id)) {
		if (told() && !civ3::net::is_multiplayer())
			civ3::game::the_interface().new_government_available(t);
	} else {
		for (int32_t g = 0; g < rules_state.scenario.government_count; ++g) {
			if (civ3::scenario::government(rules_state, g)->required_tech == t) {
				p->update_government(rules_state);
				break;
			}
		}
	}
	if (told()) {
		const auto buildings = rules_state.scenario.buildings;
		for (int32_t b = 0; b < rules_state.scenario.building_count; ++b) {
			biq::Building* bldg = &buildings[b];
			if (!(bldg->characteristics & biq::Building::wonder) || bldg->obsolete_by != t) continue;
			City* city = find_city(&rules_state.city_list, game->wonder_city(b));
			if (!city || int32_t{city->owner} != p->id) continue;
			text_param(0, civ3::scenario::tech(rules_state, t)->name.ptr());
			text_param(1, rules_state.scenario.buildings[b].name.ptr());
			summary(::source_literals::str_summary_wonder_obsolete.ptr());
		}
		if ((civ3::scenario::tech(rules_state, t)->flags & tech_writing) &&
		    player(rules_state, civ3::game::the_interface().screen_player())->contact_count(rules_state) > 0) {
			if (civ3::net::is_multiplayer()) {
				civ3::MpObject* deferred_owner = &civ3::the_mp_object();
				deferred_owner->deferred_popup = pending_writing;
				for (uint32_t k = 1; k < 5; ++k) deferred_owner->deferred_args[static_cast<int32_t>(k - 1)] = static_cast<int32_t>(none);
			} else {
				popup.text(::civ3::source_literals::str_writing.ptr(), -1, nullptr, 0);
				if (popup.show() == 0) civ3::game::the_interface().open_espionage(static_cast<int32_t>(none));
			}
		}
	}
	if (civ3::scenario::tech(rules_state, t)->flags & tech_reveal_map) {
		rules_state.scenario.map.reveal(rules_state, true);
		if (told()) {
			text_param(0, civ3::scenario::tech(rules_state, t)->name.ptr());
			summary(::source_literals::str_summary_reveal_map.ptr());
		}
	}
	if (!civ3::net::is_multiplayer() && !civ3::net::is_multiplayer() && rules_state.tutorial.on && told()) {
		civ3::temp_str()[0] = 0;
		civ3::temp_append(::source_literals::str_achieved.ptr());
		civ3::temp_append(civ3::scenario::tech(rules_state, t)->civilopedia.ptr());
		civ3::game::the_interface().notice(civ3::temp_str().ptr(), civ3::game::NoticeAction::none);
	}
	if (free_tech) {
		int32_t next = p->research;
		if (next == -1) next = static_cast<int32_t>(p->choose_research(rules_state, 1));
		if (next != -1) give(rules_state, p, next, 1, 1, 1, false);
	}
	finish();
}

// Where it knows the tech of the fifth worker job [guess: which], each of
// its cities' tiles has flags set; and each city building a unit builds
// the type it upgrades to, if any.
void civ3::Player::after_new_tech(civ3::GameState& rules_state) {
	Player* p = this;
	const int32_t job_tech = rules_state.scenario.worker_jobs[biq::WorkerJob::railroad].required_tech;
	const bool knows = job_tech == -1 ? true : job_tech == rules_state.scenario.tech_count ? false : (tech_mask(rules_state, job_tech) & civ3::bit(p->id)) != 0;
	for (int32_t i = 0; i <= rules_state.city_list.last; ++i) {
		City* city = civ3::find_city(rules_state, i);
		if (!owns(p, city)) continue;
		if (knows) {
			const int32_t x = city->x, y = city->y;
			civ3::map::tile_at(rules_state, x, y)->set_flags(rules_state, static_cast<int32_t>(tile_flags_kind), tile_flags_mask, x, y);
		}
		if (city->order.type != order_unit) continue;
		const int32_t upgrade = city->upgrade_type(rules_state, city->order.id);
		if (upgrade != -1) city->set_production(rules_state, order_unit, upgrade, 0);
	}
}

// Whether it enters the next era: none of the techs of its era or before
// that the era needs (not TECH flag 0x20000) is left that it lacks and
// could reach (player_tech_reachable of each prerequisite). The first in
// the game to enter it earns its palace's upgrade of the era; the era is
// counted up to the last.
bool civ3::Player::advance_era(civ3::GameState& rules_state) {
	Player* p = this;
	// The original asks for the game's popup here, and uses nothing of it.
	{ civ3::game::Popup unused(civ3::game::PopupKind::shared); }
	bool done = true;
	for (int32_t t = 0; t < rules_state.scenario.tech_count && done; ++t) {
		biq::Tech* record = civ3::scenario::tech(rules_state, t);
		const int32_t era = record->era;
		if (era == -1 || era > p->era || (record->flags & tech_optional) || t == -1 ||
		    (t != rules_state.scenario.tech_count && (tech_mask(rules_state, t) & civ3::bit(p->id))))
			continue;
		if (p->has_tech(rules_state, t)) {
			done = false;
			continue;
		}
		if (civ3::scenario::tech(rules_state, t)->era == -1 && !p->has_tech(rules_state, t)) continue;
		bool reachable = true;
		for (uint32_t k = 0; k < 4 && reachable; ++k)
			reachable = static_cast<uint8_t>(p->tech_reachable(rules_state, civ3::scenario::tech(rules_state, t)->prerequisites[k])) != 0;
		if (reachable) done = false;
	}
	if (!done) return false;
	bool ahead = true;
	for (int32_t q = 0; q < int32_t{Player::count}; ++q)
		if ((rules_state.game.player_bits & civ3::bit(player(rules_state, q)->id)) &&
		    player(rules_state, q)->era > p->era)
			ahead = false;
	if (ahead && static_cast<uint32_t>(p->era) <= static_cast<uint32_t>(last_era))
		rules_state.palaces[p->id].earn_upgrade(era_palace[p->era]);
	if (p->era >= last_era) return false;
	p->era = p->era + 1;
	return true;
}

// The screen player's music and the era's splash; the era's free techs,
// of its LEAD record in a scenario that has them, else its
// civilization's; a scientific civilization's tech of the era; the
// barbarians' uprising where it is the second player in the era; and its
// units' art.
void civ3::Player::enter_new_era(civ3::GameState& rules_state, uint32_t silent, uint32_t local_arg) {
	Player* p = this;
	const bool local = static_cast<uint8_t>(local_arg) != 0;
	Game* game = &rules_state.game;
	if (p->id == civ3::game::the_interface().screen_player()) {
		game::initialize_map_music(rules_state, static_cast<uint32_t>(p->id), static_cast<uint32_t>(p->era), 1);
		civ3::game::map_music_next_track(rules_state);
		if (!diplomacy_open() && !civ3::net::is_multiplayer() && game->turn > 0) {
			civ3::game::play_sound_effect(rules_state, sound_new_era);
			civ3::game::the_interface().era_splash(p->era);
		}
	}
	const auto era_tech = [&](int32_t t) {
		if (civ3::scenario::tech(rules_state, t)->era == p->era) give(rules_state, p, t, 0, silent, 0, local);
	};
	const int32_t lead = p->id >= 0 ? p->id - 1 : p->id;
	Scenario* scenario = &rules_state.scenario;
	if (scenario->leader_count > 0 && scenario->first_human_player > -1 &&
	    scenario->leaders[lead].custom_civ_data != 0) {
		for (int32_t i = 0; i < rules_state.scenario.leaders[lead].start_tech_count; ++i)
			era_tech(rules_state.scenario.leaders[lead].start_techs[i]);
	} else {
		for (uint32_t k = 0; k < 4; ++k) {
			const int32_t t = static_cast<int32_t>(civ_of(rules_state, p->race)->get_free_tech(static_cast<int32_t>(k)));
			if (t > -1) era_tech(t);
		}
	}
	if (static_cast<uint8_t>(civ_of(rules_state, p->race)->has_trait(static_cast<int32_t>(trait_scientific)))) {
		const int32_t t = p->era_free_tech(rules_state, true);
		if (t != -1) give(rules_state, p, t, 0, silent, 0, local);
	}
	if (game->turn > 0) {
		int32_t in_era = 0;
		for (int32_t q = 1; q < int32_t{Player::count}; ++q)
			if ((game->player_bits & civ3::bit(player(rules_state, q)->id)) &&
			    player(rules_state, q)->era == p->era)
				++in_era;
		if (in_era == 2) player(rules_state, 0)->barbarian_uprising(rules_state);
	}
	for (int32_t i = 0; i <= rules_state.unit_list.last; ++i) {
		Unit* u{static_cast<Unit*>(rules_state.unit_list.object(i))};
		if (u && u->owner == p->id) civ3::the_unit_art().refresh_unit(u);
	}
}

// A tech it lacks below the count, of its era or before (`this_era`: of
// its era alone), whose prerequisites it knows (or that have none), drawn
// at random among them by the game's random number; -1 for none, or where
// the list's allocation fails.
int32_t civ3::Player::era_free_tech(civ3::GameState& rules_state, bool this_era) {
	Player* p = this;
	int32_t* const storage = static_cast<int32_t*>(crt::operator_new(static_cast<uint32_t>(rules_state.scenario.tech_count) * sizeof(int32_t)));
	auto&& list = storage;
	if (!storage) return -1;
	int32_t n = 0;
	for (int32_t t = 0; t < rules_state.scenario.tech_count; ++t) {
		if (t == -1 || t == rules_state.scenario.tech_count || (tech_mask(rules_state, t) & civ3::bit(p->id)) || t >= rules_state.scenario.tech_count) continue;
		const int32_t era = civ3::scenario::tech(rules_state, t)->era;
		if (era > p->era || era == -1) continue;
		bool ready = true;
		for (uint32_t k = 0; k < 4 && ready; ++k) {
			const int32_t pre = civ3::scenario::tech(rules_state, t)->prerequisites[k];
			ready = pre == -1 || (pre != rules_state.scenario.tech_count && (tech_mask(rules_state, pre) & civ3::bit(p->id)));
		}
		if (!ready || (this_era && era != p->era)) continue;
		list[n++] = t;
	}
	int32_t chosen = -1;
	if (n > 0) {
		const int32_t k = rules_state.game.random.draw(static_cast<uint32_t>(n)) & 0xFFFF;
		chosen = list[k];
	}
	crt::operator_delete(storage);
	return chosen;
}

// The barbarians' uprising (on the barbarians' player): new camps up to one
// fewer than the players in the game, then at each camp the activity times
// 8 of the advanced barbarian unit, and one of the sea unit on a sea beside
// it that is no lake; where there were camps, the screen's player hears of
// it in a city of its own (SUMMARY_BARBARIAN_EXPLOSION_CITY). The
// direction toward the sea and neighbor_offset's offsets are locals below
// the entry esp.
void civ3::Player::barbarian_uprising(civ3::GameState& rules_state) {
	Player* p = this;

	Map* map = &rules_state.scenario.map;
	if (p->id != 0 || map->world.barbarian_activity <= 0) return;
	int32_t camps = 0;
	for (int32_t i = 0; i < int32_t{map->tile_count}; ++i)
		if (static_cast<uint8_t>(map->tile(rules_state, i)->has_camp(0)))
			++camps;
	const auto players = [&] { return std::popcount(uint32_t{rules_state.game.player_bits}); };
	for (int32_t k = 0; k < players() - camps - 1; ++k) p->place_barbarian_camp(rules_state);
	int32_t erupted = 0;
	const auto spawn = [&](int32_t type, int32_t x, int32_t y, Tile* camp) {
		const auto tribe = static_cast<int16_t>(camp->get_barbarian_tribe());
		Unit* u = p->spawn_unit(rules_state, type, x, y, int32_t{tribe}, static_cast<int32_t>(none), 0, 0, static_cast<int32_t>(none));
		if (u) u->experience = 0;
	};
	for (int32_t i = 0; i < int32_t{map->tile_count}; ++i) {
		const int32_t half = map->width >> 1;
		const int32_t y = civ3::checked_div(i & 0xFFFF, half, "Player::barbarian_uprising");
		const int32_t x = (y & 1) + civ3::checked_rem(i & 0xFFFF, half, "Player::barbarian_uprising") * 2;
		if (!static_cast<uint8_t>(civ3::map::tile_at(rules_state, x, y)->has_camp(0))) continue;
		++erupted;
		const int32_t cx = x & 0xFFFF, cy = y & 0xFFFF;
		for (int32_t k = 0; k < map->world.barbarian_activity * 8; ++k)
			spawn(rules_state.scenario.rules.advanced_barbarian, cx, cy, civ3::map::tile_at(rules_state, x, y));
		int32_t direction{};
		if (!map->sea_direction(rules_state, cx, cy, p->id, &direction, nullptr) ||
		    direction == 0)
			continue;
		int32_t dy_storage{};
		int32_t dx_storage{};
		int32_t& dx = dx_storage, &dy = dy_storage;
		map::neighbor_offset(direction, &dx, &dy);
		const int32_t nx = civ3::map::wrap_coord(cx + dx, map->width, map->wrap_flags & Map::wraps_x);
		const int32_t ny = civ3::map::wrap_coord(cy + dy, map->height, map->wrap_flags & Map::wraps_y);
		const int16_t landmass = static_cast<int16_t>(civ3::map::tile_at(rules_state, nx, ny)->get_landmass());
		if (rules_state.scenario.map.continents[int32_t{landmass}].tile_count <= lake_tiles) continue;
		spawn(rules_state.scenario.rules.barbarian_sea_unit, nx, ny, civ3::map::tile_at(rules_state, x, y));
	}
	if (erupted <= 0 || diplomacy_open()) return;
	City* city = player(rules_state, civ3::game::the_interface().screen_player())->city_for_message(rules_state, static_cast<int32_t>(none), nullptr);
	if (!city) return;
	text_param(0, city->name.ptr());
	summary(::source_literals::str_summary_barbarian_explosion_city.ptr());
}

