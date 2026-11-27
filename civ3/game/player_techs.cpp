// What a new tech does for a player (civ3/include/civ3/game/player.h): the
// tech given and what
// follows from it, the cities' works and builds it changes, a new era with
// its free techs, the barbarians' uprising at an era's second player, and
// the person's offer of a new government.
//
// Its calls keep the original depths below the locals whose addresses it passes.

#include "civ3/engine/flc.h"
#include "civ3/ui/civilopedia_records.h"
#include "civ3/net/mp_object.h"
#include "civ3/engine/unit_art.h"
#include "civ3/game/replay.h"
#include "civ3/engine/native/snippets.h"
#include "civ3/engine/files.h"
#include "civ3/engine/native/sprites.h"
#include "civ3/engine/native/unit_art.h"
#include "civ3/game/audio.h"
#include "civ3/source_literals.h"
#include "civ3/net/multiplayer.h"
#include "civ3/game/map_queries.h"
#include "civ3/game/native/audio_policy.h"
#include "civ3/game/palace.h"
#include "civ3/game/trade_net.h"
#include "civ3/ui/advisor_espionage.h"
#include "civ3/ui/civilopedia.h"
#include "civ3/ui/main_screen.h"
#include "civ3/guest/bytes.h"
#include "civ3/guest/frame.h"
#include "civ3/guest/override.h"
#include "civ3/game/biq/worker_job.h"
#include "civ3/game/tutorial.h"
#include "civ3/game/unit_state.h"
#include "civ3/net/layer_globals.h"
#include "civ3/net/screen_views.h"
#include "civ3/ui/native/choice_grid.h"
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
#include "civ3/ui/era_splash.h"
#include "civ3/ui/popup.h"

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
using civ3::Field;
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
// The civilopedia's kinds of a tech's and a government's links.
constexpr uint32_t link_tech = 6, link_government = 4;
// The network's pending message (the mp object's 0x2064 on): its kind of
// the diplomats' offer and of a new government.
constexpr uint32_t pending_writing = 1, pending_government = 0x40;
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
// A coordinate wrapped onto a map that wraps that way.
int32_t wrap(bool wraps, int32_t size, int32_t v) {
	if (!wraps) return v;
	if (v < 0) return plus(size, v);
	return v >= size ? v - size : v;
}

int32_t screen_player() { return civ3::the_main_screen().screen_player(); }
bool diplomacy_open() { return civ3::net::net_globals::diplomacy_form_is_open() != 0; }

int32_t tech_count() { return civ3::the_scenario().tech_count(); }
civ3::biq::Tech tech(int32_t t) { return civ3::the_scenario().techs()[u32(t)]; }
uint32_t tech_mask(int32_t t) { return static_cast<uint32_t>(civ3::the_game().per_tech_1()[u32(t)].get()); }
civ3::biq::Civilization civ_of(int32_t race) {
	return civ3::the_scenario().civilizations()[u32(race)];
}
civ3::biq::Government government(int32_t g) {
	return civ3::the_scenario().governments()[u32(g)];
}
civ3::biq::Rules rules() { return civ3::the_scenario().rules(); }
City city_at(int32_t i) { return civ3::find_city(civ3::the_city_list(), i); }
bool owns(const Player& p, const City& city) { return city && int32_t{city.owner()} == p.id(); }

bool multiplayer() { return static_cast<uint8_t>(civ3::net::is_multiplayer()) != 0; }
void text_param(uint32_t i, civ3::gaddr<char> text) {
	civ3::engine::text_param_string(i, text, static_cast<int32_t>(none), static_cast<int32_t>(none));
}
void summary(civ3::gaddr<const char> key) {
	civ3::ui::main_gui_show_notice(civ3::the_main_gui(), key, nullptr);
}
// The popup's picture: of the tech, or the government's of a tech, kept in
// the popup unless it has one of its own.
void show_picture(civ3::Popup popup, civ3::Sprite picture, int32_t t) {
	const civ3::ChoiceGrid grid = popup.picture_grid();
	popup.unknown_13d8() = grid.pictures().count() == 0 ? picture.ptr() : civ3::gaddr<civ3::Sprite>(nullptr);
	civ3::ui::popup_picture_set(grid, picture.ptr(), nullptr, t);
}
// A unit's name: its own, else its type's.
civ3::gaddr<char> unit_name(const Unit& u) {
	return u.name().bytes()[0]
	           ? u.name().ptr()
	           : civ3::the_scenario().unit_types()[u32(u.type())].name().ptr();
}

// The tile at a place of the map, as the original inlines tile_at's index.
Tile tile_at(int32_t x, int32_t y) {
	const Map map = civ3::the_map();
	const int32_t index = static_cast<int32_t>((u32(map.width() >> 1) * u32(y) + ((u32(x) & 0xFFFF) >> 1)) & 0xFFFF);
	return civ3::map::tile(map, index);
}

// A tech to a player, by the network in a network game but for `local`.
void give(const Player& p, int32_t t, uint32_t researched, uint32_t silent, uint32_t era_check, bool local) {
	if (multiplayer() && !local)
		civ3::net::unlock_technology(civ3::the_mp_object(), p.id(), t, researched, silent, era_check);
	else
		civ3::players::unlock_technology(p, t, researched, silent, era_check);
}

// The C runtime's strcat onto the game's temporary string, which the
// original inlines.
void append(civ3::gaddr<const char> from) {
	civ3::bytes_of(civ3::temp_str()).strcat(civ3::Bytes(from));
}

} // namespace

namespace civ3::players {

// The future tech (the tech count) counts one more and leaves the research
// at none; another tech it lacks goes into the game's mask of who knows it.
// What the person learns other than by research and not silently it is
// told of (TECH_FREE). Then its cities and trade, the score, a scientific
// leader to the first to learn it, the eras, the next research, the
// governments it allows, the wonders it makes obsolete, its contacts'
// diplomats, the revealed map, the achievement, and the free tech of
// Philosophy's kind. The popup's picture is a local below the entry esp.
void unlock_technology(Player p, int32_t t, uint32_t researched_arg, uint32_t silent_arg, uint32_t era_check) {
	const bool researched = static_cast<uint8_t>(researched_arg) != 0, silent = static_cast<uint8_t>(silent_arg) != 0;
	civ3::storage_t<Sprite> picture_storage{};
	const Sprite picture = civ3::local_view<Sprite>(picture_storage);
	civ3::engine::sprite_construct(picture);
	bool free_tech = false;
	const Popup popup{civ3::ui::get_popup_form()};
	const auto finish = [&] {
		civ3::ui::popup_drop_picture(popup, picture);
		picture.vtable() = CIV3_VTABLE(sprite_vtable);
		civ3::engine::sprite_release(picture);
	};
	if (t < 0) return finish();
	if (t == tech_count()) {
		p.research_bulbs() = 0;
		p.research_turns() = 0;
		p.future_techs() = p.future_techs() + 1;
		return finish();
	}
	if (t == -1 || (tech_mask(t) & bit(p.id()))) return finish();
	the_game().per_tech_1()[u32(t)] = static_cast<int32_t>(tech_mask(t) | bit(p.id()));
	p.tech_count() = p.tech_count() + 1;
	const bool screen = p.id() == screen_player();
	if (screen && !researched && !silent) {
		const int32_t gender = p.custom_leader_name().bytes()[0].get() ? p.custom_gender().get()
		                                                                     : int32_t{civ_of(p.race()).leader_gender()};
		text_param(0, civ3::biq::government::leader_title(leader_titles().ptr(), p.government(), gender));
		text_param(1, civ3::biq::researcher_name(the_scenario(), u32(p.era())));
		const uint32_t link = static_cast<uint32_t>(civ3::ui::civilopedia_link(civ3::the_civilopedia(), t, static_cast<int32_t>(link_tech)));
		civ3::engine::text_param_link(0, tech(t).name().ptr(), static_cast<int32_t>(link));
		const uint32_t flag = multiplayer() ? civ3::Popup::not_now : 0u;
		civ3::ui::popup_set_text_key(popup, civ3::script_path().ptr(), ::source_literals::str_tech_free.ptr(), static_cast<int32_t>(none), nullptr, flag);
		civ3::ui::tech_picture(the_tech_tree(), t, picture);
		show_picture(popup, picture, t);
		civ3::ui::popup_show(popup, 0, 0);
	}
	after_new_tech(p);
	civ3::players::recompute_auto_improvements(p);
	const Game game = the_game();
	if (game.turn() > 0 && (game.flags() & score_rules)) {
		const int32_t points = game.unknown_340()[advance_points];
		p.victory_points()[0] = plus(times(tech(t).cost(), points), p.victory_points()[0]);
		p.unknown_15b8()[2] = plus(times(tech(t).cost(), points), p.unknown_15b8()[2]);
	}
	if (tech(t).flags() & tech_connections)
		civ3::trade_net::recompute_city_connections(civ3::the_trade_net(), 0);
	for (int32_t g = 0; g < civ3::the_scenario().resource_count(); ++g) {
		if (civ3::the_scenario().resources()[u32(g)].required_tech() != t) continue;
		civ3::trade_net::recompute_player_connections(civ3::the_trade_net(), p.id(), true, false, static_cast<int32_t>(none));
		trade_net::recompute_resources(the_trade_net(), static_cast<uint8_t>(silent_arg) != 0);
		for (int32_t i = 0; i <= the_city_list().last(); ++i) {
			const City city{id_list::object(the_city_list(), i).as<City>()};
			if (city && int32_t{city.owner()} == p.id()) cities::recompute_yields_and_happiness(city);
		}
		break;
	}
	// The first to learn it.
	bool first = true;
	for (int32_t q = 1; q < int32_t{Player::count} && first; ++q) {
		const int32_t id = player(u32(q)).id();
		if (id != p.id() && t != tech_count() && (tech_mask(t) & bit(id))) first = false;
	}
	if (first) {
		free_tech = (tech(t).flags() & tech_free) != 0;
		if (researched && game.turn() > 0 && (game.flags() & science_leaders)) {
			const int32_t type = rules().battle_created_unit();
			const int32_t chance = static_cast<uint8_t>(civ_of(p.race()).has_trait(static_cast<int32_t>(trait_scientific)))
			                           ? scientific_leader_chance
			                           : leader_chance;
			const City capital = find_city(the_city_list(), p.capital());
			if ((random::draw(game.random(), 100) & 0xFFFF) < chance && capital) {
				const Unit u = civ3::players::spawn_unit(p, type, int32_t{capital.x()}, int32_t{capital.y()}, static_cast<int32_t>(none), static_cast<int32_t>(none), 1, 2, static_cast<int32_t>(none));
				if (u) {
					if (screen_player() == p.id()) {
						text_param(0, unit_name(u));
						civ3::ui::main_screen_map_message(civ3::the_main_screen(), u.x(), u.y(), ::source_literals::str_newscileader.ptr(), 0);
					}
					replay::add(the_replay(), replay_leader, static_cast<uint8_t>(u.owner()), static_cast<int16_t>(u.x()), static_cast<int16_t>(u.y()), unit_name(u), 0);
				}
			}
		}
	}
	if (static_cast<uint8_t>(era_check))
		while (advance_era(p)) enter_new_era(p, silent_arg, 0);
	if (p.research() == t) {
		const int32_t next = choose_research(p, researched_arg);
		if (next != p.research()) {
			p.research() = next;
			p.research_bulbs() = 0;
			p.research_turns() = 0;
		}
		if (multiplayer() && p.id() == screen_player())
			net::send_research(the_mp_object(), p.research());
	}
	// What the screen's player hears of, but while the diplomacy screen is
	// open.
	const auto told = [&] { return p.id() == screen_player() && !diplomacy_open() && (researched || !silent); };
	if (game.human_players() & bit(p.id())) {
		if (told() && !multiplayer())
			main_screen::new_government_available(civ3::the_main_screen().ptr(), t);
	} else {
		for (int32_t g = 0; g < the_scenario().government_count(); ++g) {
			if (government(g).required_tech() == t) {
				p.update_government();
				break;
			}
		}
	}
	if (told()) {
		const auto buildings = civ3::the_scenario().buildings();
		for (int32_t b = 0; b < civ3::the_scenario().building_count(); ++b) {
			const biq::Building bldg = buildings[u32(b)];
			if (!(bldg.characteristics() & biq::Building::wonder) || bldg.obsolete_by() != t) continue;
			const City city = find_city(the_city_list(), game::wonder_city(game, b));
			if (!city || int32_t{city.owner()} != p.id()) continue;
			text_param(0, tech(t).name().ptr());
			text_param(1, civ3::the_scenario().buildings()[u32(b)].name().ptr());
			summary(::source_literals::str_summary_wonder_obsolete.ptr());
		}
		if ((tech(t).flags() & tech_writing) &&
		    players::contact_count(player(u32(screen_player()))) > 0) {
			if (multiplayer()) {
				const civ3::MpObject deferred_owner = civ3::the_mp_object();
				deferred_owner.deferred_popup() = pending_writing;
				for (uint32_t k = 1; k < 5; ++k) deferred_owner.deferred_args()[k - 1] = static_cast<int32_t>(none);
			} else {
				popup.set_script_text(script_path().ptr(), ::civ3::source_literals::str_writing.ptr(), -1, 0, 0, 0);
				if (civ3::ui::popup_show(popup, 0, 0) == 0)
					civ3::ui::espionage_screen_open(net::screens::espionage_screen(), static_cast<int32_t>(none));
			}
		}
	}
	if (tech(t).flags() & tech_reveal_map) {
		map::reveal(the_map(), true);
		if (told()) {
			text_param(0, tech(t).name().ptr());
			summary(::source_literals::str_summary_reveal_map.ptr());
		}
	}
	if (!multiplayer() && !multiplayer() && the_tutorial().on() && told()) {
		civ3::temp_str().bytes()[0] = 0;
		append(::source_literals::str_achieved.ptr());
		append(tech(t).civilopedia().ptr());
		civ3::ui::main_gui_show_notice(civ3::the_main_gui(), civ3::temp_str().ptr(), nullptr);
	}
	if (free_tech) {
		int32_t next = p.research();
		if (next == -1) next = static_cast<int32_t>(p.choose_research(1));
		if (next != -1) give(p, next, 1, 1, 1, false);
	}
	finish();
}

// Where it knows the tech of the fifth worker job [guess: which], each of
// its cities' tiles has flags set; and each city building a unit builds
// the type it upgrades to, if any.
void after_new_tech(Player p) {
	const int32_t job_tech = the_scenario().worker_jobs()[biq::WorkerJob::railroad].required_tech();
	const bool knows = job_tech == -1 ? true : job_tech == tech_count() ? false : (tech_mask(job_tech) & bit(p.id())) != 0;
	for (int32_t i = 0; i <= the_city_list().last(); ++i) {
		const City city = city_at(i);
		if (!owns(p, city)) continue;
		if (knows) {
			const int32_t x = city.x(), y = city.y();
			tile_at(x, y).set_flags(static_cast<int32_t>(tile_flags_kind), tile_flags_mask, x, y);
		}
		if (city.order().type() != order_unit) continue;
		const int32_t upgrade = civ3::cities::upgrade_type(city, city.order().id());
		if (upgrade != -1) civ3::cities::set_production(city, order_unit, upgrade, 0);
	}
}

// Whether it enters the next era: none of the techs of its era or before
// that the era needs (not TECH flag 0x20000) is left that it lacks and
// could reach (player_tech_reachable of each prerequisite). The first in
// the game to enter it earns its palace's upgrade of the era; the era is
// counted up to the last.
bool advance_era(Player p) {
	civ3::ui::get_popup_form();
	bool done = true;
	for (int32_t t = 0; t < tech_count() && done; ++t) {
		const biq::Tech record = tech(t);
		const int32_t era = record.era();
		if (era == -1 || era > p.era() || (record.flags() & tech_optional) || t == -1 ||
		    (t != tech_count() && (tech_mask(t) & bit(p.id()))))
			continue;
		if (has_tech(p, t)) {
			done = false;
			continue;
		}
		if (tech(t).era() == -1 && !has_tech(p, t)) continue;
		bool reachable = true;
		for (uint32_t k = 0; k < 4 && reachable; ++k)
			reachable = static_cast<uint8_t>(civ3::players::tech_reachable(p, tech(t).prerequisites()[k])) != 0;
		if (reachable) done = false;
	}
	if (!done) return false;
	bool ahead = true;
	for (int32_t q = 0; q < int32_t{Player::count}; ++q)
		if ((the_game().player_bits() & bit(player(u32(q)).id())) &&
		    player(u32(q)).era() > p.era())
			ahead = false;
	if (ahead && u32(p.era()) <= u32(last_era))
		civ3::palaces::earn_upgrade(the_palaces()[u32(p.id())], era_palace[u32(p.era())]);
	if (p.era() >= last_era) return false;
	p.era() = p.era() + 1;
	return true;
}

// The screen player's music and the era's splash; the era's free techs,
// of its LEAD record in a scenario that has them, else its
// civilization's; a scientific civilization's tech of the era; the
// barbarians' uprising where it is the second player in the era; and its
// units' art.
void enter_new_era(Player p, uint32_t silent, uint32_t local_arg) {
	const bool local = static_cast<uint8_t>(local_arg) != 0;
	const Game game = the_game();
	if (p.id() == screen_player()) {
		game::initialize_map_music(u32(p.id()), u32(p.era()), 1);
		civ3::game::advisor_close();
		if (!diplomacy_open() && !multiplayer() && game.turn() > 0) {
			civ3::game::play_sound_effect(sound_new_era);
			ui::era_splash_show(the_era_splash(), p.era());
		}
	}
	const auto era_tech = [&](int32_t t) {
		if (tech(t).era() == p.era()) give(p, t, 0, silent, 0, local);
	};
	const int32_t lead = p.id() >= 0 ? p.id() - 1 : p.id();
	const Scenario scenario = the_scenario();
	if (scenario.leader_count() > 0 && scenario.first_human_player() > -1 &&
	    scenario.leaders()[u32(lead)].custom_civ_data() != 0) {
		for (int32_t i = 0; i < the_scenario().leaders()[u32(lead)].start_tech_count(); ++i)
			era_tech(the_scenario().leaders()[u32(lead)].start_techs()[u32(i)]);
	} else {
		for (uint32_t k = 0; k < 4; ++k) {
			const int32_t t = static_cast<int32_t>(civ_of(p.race()).get_free_tech(static_cast<int32_t>(k)));
			if (t > -1) era_tech(t);
		}
	}
	if (static_cast<uint8_t>(civ_of(p.race()).has_trait(static_cast<int32_t>(trait_scientific)))) {
		const int32_t t = era_free_tech(p, true);
		if (t != -1) give(p, t, 0, silent, 0, local);
	}
	if (game.turn() > 0) {
		int32_t in_era = 0;
		for (int32_t q = 1; q < int32_t{Player::count}; ++q)
			if ((game.player_bits() & bit(player(u32(q)).id())) &&
			    player(u32(q)).era() == p.era())
				++in_era;
		if (in_era == 2) barbarian_uprising(player(0));
	}
	for (int32_t i = 0; i <= the_unit_list().last(); ++i) {
		const Unit u{the_unit_list().object(i).as<Unit>()};
		if (u && u.owner() == p.id()) civ3::engine::unit_refresh_art(civ3::the_unit_art(), u);
	}
}

// A tech it lacks below the count, of its era or before (`this_era`: of
// its era alone), whose prerequisites it knows (or that have none), drawn
// at random among them by the game's random number; -1 for none, or where
// the list's allocation fails.
int32_t era_free_tech(Player p, bool this_era) {
	const gaddr<void> storage = crt::operator_new(u32(tech_count()) * sizeof(int32_t));
	const Array<Field<int32_t>, 0> list = elements(storage.as<int32_t>());
	if (!storage) return -1;
	int32_t n = 0;
	for (int32_t t = 0; t < tech_count(); ++t) {
		if (t == -1 || t == tech_count() || (tech_mask(t) & bit(p.id())) || t >= tech_count()) continue;
		const int32_t era = tech(t).era();
		if (era > p.era() || era == -1) continue;
		bool ready = true;
		for (uint32_t k = 0; k < 4 && ready; ++k) {
			const int32_t pre = tech(t).prerequisites()[k];
			ready = pre == -1 || (pre != tech_count() && (tech_mask(pre) & bit(p.id())));
		}
		if (!ready || (this_era && era != p.era())) continue;
		list[u32(n++)] = t;
	}
	int32_t chosen = -1;
	if (n > 0) {
		const int32_t k = random::draw(the_game().random(), u32(n)) & 0xFFFF;
		chosen = list[u32(k)];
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
void barbarian_uprising(Player p) {

	const Map map = the_map();
	if (p.id() != 0 || map.world().barbarian_activity() <= 0) return;
	int32_t camps = 0;
	for (int32_t i = 0; i < int32_t{map.tile_count()}; ++i)
		if (static_cast<uint8_t>(map::tile(map, i).has_camp(0)))
			++camps;
	const auto players = [&] { return std::popcount(uint32_t{the_game().player_bits()}); };
	for (int32_t k = 0; k < players() - camps - 1; ++k) place_barbarian_camp(p);
	int32_t erupted = 0;
	const auto spawn = [&](int32_t type, int32_t x, int32_t y, const Tile& camp) {
		const auto tribe = static_cast<int16_t>(camp.get_barbarian_tribe());
		const Unit u = civ3::players::spawn_unit(p, type, x, y, int32_t{tribe}, static_cast<int32_t>(none), 0, 0, static_cast<int32_t>(none));
		if (u) u.experience() = 0;
	};
	for (int32_t i = 0; i < int32_t{map.tile_count()}; ++i) {
		const int32_t half = map.width() >> 1;
		const int32_t y = quotient(i & 0xFFFF, half, "player_barbarian_uprising");
		const int32_t x = plus(y & 1, times(remainder(i & 0xFFFF, half, "player_barbarian_uprising"), 2));
		if (!static_cast<uint8_t>(tile_at(x, y).has_camp(0))) continue;
		++erupted;
		const int32_t cx = x & 0xFFFF, cy = y & 0xFFFF;
		for (int32_t k = 0; k < times(map.world().barbarian_activity(), 8); ++k)
			spawn(rules().advanced_barbarian(), cx, cy, tile_at(x, y));
		civ3::storage_t<int32_t> direction_storage{};
		const Local<int32_t> direction = civ3::local_view<int32_t>(direction_storage);
		if (!civ3::map::sea_direction(map, cx, cy, p.id(), direction.ptr(), nullptr) ||
		    direction == 0)
			continue;
		civ3::storage_t<int32_t> dy_storage{};
		civ3::storage_t<int32_t> dx_storage{};
		const Local<int32_t> dx = civ3::local_view<int32_t>(dx_storage), dy = civ3::local_view<int32_t>(dy_storage);
		map::neighbor_offset(direction, dx.ptr(), dy.ptr());
		const int32_t nx = wrap(map.wrap_flags() & Map::wraps_x, map.width(), plus(cx, dx));
		const int32_t ny = wrap(map.wrap_flags() & Map::wraps_y, map.height(), plus(cy, dy));
		const int16_t landmass = static_cast<int16_t>(tile_at(nx, ny).get_landmass());
		if (civ3::the_map().continents()[u32(int32_t{landmass})].tile_count() <= lake_tiles) continue;
		spawn(rules().barbarian_sea_unit(), nx, ny, tile_at(x, y));
	}
	if (erupted <= 0 || diplomacy_open()) return;
	const City city = civ3::players::city_for_message(player(u32(screen_player())), static_cast<int32_t>(none), nullptr);
	if (!city) return;
	text_param(0, city.name().ptr());
	summary(::source_literals::str_summary_barbarian_explosion_city.ptr());
}

} // namespace civ3::players

namespace civ3::main_screen {

// Outside a network game (where it is a pending message), for each
// government the tech allows: the offer of a revolution
// (NEW_GOVERNMENT_AVAILABLE) with its civilopedia entry, until it is
// answered; the second answer starts one.
void new_government_available(gaddr<void> screen, int32_t t) {
	const auto who = [&] { return MainScreen(screen.as<MainScreen>()).screen_player().get(); };
	const Popup popup{civ3::ui::get_popup_form()};
	if (multiplayer()) {
		const civ3::MpObject deferred_owner = civ3::the_mp_object();
		deferred_owner.deferred_popup() = pending_government;
		deferred_owner.deferred_args()[0] = t;
		for (uint32_t k = 2; k < 5; ++k) deferred_owner.deferred_args()[k - 1] = static_cast<int32_t>(none);
		return;
	}
	for (int32_t g = 0; g < the_scenario().government_count(); ++g) {
		if (multiplayer()) return;
		if (government(g).required_tech() != t) continue;
		const int32_t gov = player(u32(who())).government();
		const uint32_t gender = static_cast<uint32_t>(civ3::players::leader_gender(player(u32(who()))));
		text_param(0, civ3::biq::government::leader_title(leader_titles().ptr(), gov, static_cast<int32_t>(gender)));
		text_param(2, government(player(u32(who())).government()).name().ptr());
		const gaddr<char> name = government(g).name().ptr();
		engine::text_param_link(0, name, ui::civilopedia_link(the_civilopedia(), g, static_cast<int32_t>(link_government)));
		popup.set_script_text(script_path().ptr(), ::civ3::source_literals::str_new_government_available.ptr(), -1, 0, 0, 0);
		show_picture(popup, tech_icons()[u32(t)], t);
		int32_t answer;
		while ((answer = civ3::ui::popup_show(popup, 0, 0)) == 0)
			civ3::ui::civilopedia_open(civ3::the_civilopedia(), government(g).civilopedia().ptr(), 1);
		if (answer == 1) players::start_revolution(player(u32(who())));
	}
}

} // namespace civ3::main_screen

