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
using rc::Cpu;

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
int32_t quotient(Cpu& c, int32_t a, int32_t b, const char* fn) {
	if (b == 0 || (a == INT32_MIN && b == -1)) civ3::divide_error(c, fn);
	return a / b;
}
int32_t remainder(Cpu& c, int32_t a, int32_t b, const char* fn) {
	if (b == 0 || (a == INT32_MIN && b == -1)) civ3::divide_error(c, fn);
	return a % b;
}
uint32_t bit(int32_t id) { return 1u << (u32(id) & 31); }
// A coordinate wrapped onto a map that wraps that way.
int32_t wrap(bool wraps, int32_t size, int32_t v) {
	if (!wraps) return v;
	if (v < 0) return plus(size, v);
	return v >= size ? v - size : v;
}

int32_t screen_player(const Cpu& c) { return civ3::the_main_screen(c).screen_player(); }
bool diplomacy_open(const Cpu& c) { return civ3::net::net_globals::diplomacy_form_is_open(c) != 0; }

int32_t tech_count(const Cpu& c) { return civ3::the_scenario(c).tech_count(); }
civ3::biq::Tech tech(const Cpu& c, int32_t t) { return civ3::the_scenario(c).techs()[u32(t)]; }
uint32_t tech_mask(const Cpu& c, int32_t t) { return static_cast<uint32_t>(civ3::the_game(c).per_tech_1()[u32(t)].get()); }
civ3::biq::Civilization civ_of(const Cpu& c, int32_t race) {
	return civ3::the_scenario(c).civilizations()[u32(race)];
}
civ3::biq::Government government(const Cpu& c, int32_t g) {
	return civ3::the_scenario(c).governments()[u32(g)];
}
civ3::biq::Rules rules(const Cpu& c) { return civ3::the_scenario(c).rules(); }
City city_at(const Cpu& c, int32_t i) { return civ3::find_city(civ3::the_city_list(c), i); }
bool owns(const Player& p, const City& city) { return city && int32_t{city.owner()} == p.id(); }

bool multiplayer(Cpu& c, uint32_t depth) { return static_cast<uint8_t>(civ3::direct_at<civ3::net::is_multiplayer>(c,
	depth)) != 0; }
void text_param(Cpu& c, uint32_t depth, uint32_t i, uint32_t text) {
	civ3::direct_at<civ3::engine::text_param_string>(c, depth, i, text, static_cast<int32_t>(none),
		static_cast<int32_t>(none));
}
void summary(Cpu& c, uint32_t depth, uint32_t key) {
	civ3::direct_at<civ3::ui::main_gui_show_notice>(c, depth, civ3::MainGui(c, civ3::the_main_gui(c).addr), key,
		nullptr);
}
// The popup's picture: of the tech, or the government's of a tech, kept in
// the popup unless it has one of its own.
void show_picture(Cpu& c, uint32_t depth, civ3::Popup popup, civ3::Sprite picture, int32_t t) {
	const civ3::ChoiceGrid grid = popup.picture_grid();
	popup.unknown_13d8() = static_cast<int32_t>(grid.pictures().count() == 0 ? picture.addr : 0);
	civ3::direct_at<civ3::ui::popup_picture_set>(c, depth, grid, picture.addr, 0, t);
}
// A unit's name: its own, else its type's.
uint32_t unit_name(const Cpu& c, const Unit& u) {
	return u.name().bytes()[0]
	           ? u.name().addr
	           : civ3::the_scenario(c).unit_types()[u32(u.type())].name().addr;
}

// The tile at a place of the map, as the original inlines tile_at's index.
Tile tile_at(Cpu& c, uint32_t depth, int32_t x, int32_t y) {
	const Map map = civ3::the_map(c);
	const int32_t index = static_cast<int32_t>((u32(map.width() >> 1) * u32(y) + ((u32(x) & 0xFFFF) >> 1)) & 0xFFFF);
	return civ3::direct_at<civ3::map::tile>(c, depth, map, index);
}

// A tech to a player, by the network in a network game but for `local`.
void give(Cpu& c, uint32_t depth, const Player& p, int32_t t, uint32_t researched, uint32_t silent, uint32_t era_check, bool local) {
	if (multiplayer(c, depth) && !local)
		civ3::direct_at<civ3::net::unlock_technology>(c, depth, civ3::the_mp_object(c), p.id(), t, researched, silent,
		                                              era_check);
	else
		civ3::direct_at<civ3::players::unlock_technology>(c, depth, p, t, researched, silent, era_check);
}

// The C runtime's strcat onto the game's temporary string, which the
// original inlines.
void append(Cpu& c, uint32_t from) {
	civ3::Bytes(c, civ3::temp_str(c).addr).strcat(civ3::Bytes(c, from));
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
void unlock_technology(rc::Cpu& c, Player p, int32_t t, uint32_t researched_arg, uint32_t silent_arg, uint32_t era_check) {
	const bool researched = static_cast<uint8_t>(researched_arg) != 0, silent = static_cast<uint8_t>(silent_arg) != 0;
	constexpr uint32_t depth = 0x50, inner = 0x54, picture_at = 0x38;
	const Sprite picture = Frame(c).local<Sprite>(picture_at);
	civ3::direct_at<civ3::engine::sprite_construct>(c, depth, picture);
	bool free_tech = false;
	const Popup popup{c, civ3::direct_at<civ3::ui::get_popup_form>(c, depth).addr};
	const auto finish = [&] {
		civ3::ui::popup_drop_picture(c, popup, picture.addr);
		picture.vtable() = CIV3_VTABLE(sprite_vtable);
		civ3::direct_at<civ3::engine::sprite_release>(c, depth, picture);
	};
	if (t < 0) return finish();
	if (t == tech_count(c)) {
		p.research_bulbs() = 0;
		p.research_turns() = 0;
		p.future_techs() = p.future_techs() + 1;
		return finish();
	}
	if (t == -1 || (tech_mask(c, t) & bit(p.id()))) return finish();
	the_game(c).per_tech_1()[u32(t)] = static_cast<int32_t>(tech_mask(c, t) | bit(p.id()));
	p.tech_count() = p.tech_count() + 1;
	const bool screen = p.id() == screen_player(c);
	if (screen && !researched && !silent) {
		const int32_t gender = p.custom_leader_name().bytes()[0].get() ? p.custom_gender().get()
		                                                                     : int32_t{civ_of(c, p.race()).leader_gender()};
		text_param(c, inner, 0, civ3::direct_at<civ3::biq::government::leader_title>(c, inner,
			leader_titles(c).addr, p.government(), gender).addr);
		text_param(c, inner, 1, civ3::direct_at<civ3::biq::researcher_name>(c, inner,
			the_scenario(c), u32(p.era())).addr);
		const uint32_t link = static_cast<uint32_t>(civ3::direct_at<civ3::ui::civilopedia_link>(c, inner,
			civ3::the_civilopedia(c), t, static_cast<int32_t>(link_tech)));
		civ3::direct_at<civ3::engine::text_param_link>(c, inner, 0, tech(c, t).name().addr,
			static_cast<int32_t>(link));
		const uint32_t flag = multiplayer(c, inner) ? civ3::Popup::not_now : 0u;
		civ3::direct_at<civ3::ui::popup_set_text_key>(c, inner, popup, civ3::script_path(c).addr,
			::source_literals::str_tech_free.ptr().addr, static_cast<int32_t>(none), 0, flag);
		civ3::direct_at<civ3::ui::tech_picture>(c, inner, the_tech_tree(c).addr, t, picture);
		show_picture(c, inner, popup, picture, t);
		civ3::direct_at<civ3::ui::popup_show>(c, inner, popup, 0, 0);
	}
	direct_at<after_new_tech>(c, inner, p);
	civ3::direct_at<civ3::players::recompute_auto_improvements>(c, inner, civ3::Player(c, p.addr));
	const Game game = the_game(c);
	if (game.turn() > 0 && (game.flags() & score_rules)) {
		const int32_t points = game.unknown_340()[advance_points];
		p.victory_points()[0] = plus(times(tech(c, t).cost(), points), p.victory_points()[0]);
		p.unknown_15b8()[2] = plus(times(tech(c, t).cost(), points), p.unknown_15b8()[2]);
	}
	if (tech(c, t).flags() & tech_connections)
		(civ3::direct_at<civ3::trade_net::recompute_city_connections>(c, inner,
			civ3::the_trade_net(c), 0), civ3::previous_result(c));
	for (int32_t g = 0; g < civ3::the_scenario(c).resource_count(); ++g) {
		if (civ3::the_scenario(c).resources()[u32(g)].required_tech() != t) continue;
		civ3::direct_at<civ3::trade_net::recompute_player_connections>(c, inner,
			civ3::the_trade_net(c), p.id(), true, false, static_cast<int32_t>(none));
		direct_at<trade_net::recompute_resources>(c, inner, the_trade_net(c), static_cast<uint8_t>(silent_arg) != 0);
		for (int32_t i = 0; i <= the_city_list(c).last(); ++i) {
			const City city{c, direct_at<id_list::object>(c, inner, the_city_list(c), i)};
			if (city && int32_t{city.owner()} == p.id()) direct_at<cities::recompute_yields_and_happiness>(c, inner, city);
		}
		break;
	}
	// The first to learn it.
	bool first = true;
	for (int32_t q = 1; q < int32_t{Player::count} && first; ++q) {
		const int32_t id = player(c, u32(q)).id();
		if (id != p.id() && t != tech_count(c) && (tech_mask(c, t) & bit(id))) first = false;
	}
	if (first) {
		free_tech = (tech(c, t).flags() & tech_free) != 0;
		if (researched && game.turn() > 0 && (game.flags() & science_leaders)) {
			const int32_t type = rules(c).battle_created_unit();
			const int32_t chance = static_cast<uint8_t>(::civ3::biq::Civilization(c, civ_of(c, p.race()).addr).has_trait_at(c, inner, static_cast<int32_t>(trait_scientific)))
			                           ? scientific_leader_chance
			                           : leader_chance;
			const City capital = find_city(the_city_list(c), p.capital());
			if ((direct_at<random::draw>(c, inner, game.random(), 100) & 0xFFFF) < chance && capital) {
				const Unit u{c, civ3::direct_at<civ3::players::spawn_unit>(c, inner, civ3::Player(c, p.addr),
					type, int32_t{capital.x()}, int32_t{capital.y()}, static_cast<int32_t>(none),
					static_cast<int32_t>(none), 1, 2, static_cast<int32_t>(none)).addr};
				if (u) {
					if (screen_player(c) == p.id()) {
						text_param(c, inner, 0, unit_name(c, u));
						civ3::direct_at<civ3::ui::main_screen_map_message>(c, inner,
							civ3::the_main_screen(c), u.x(), u.y(),
							::source_literals::str_newscileader.ptr().addr, 0);
					}
					direct_at<replay::add>(c, inner, the_replay(c), replay_leader, static_cast<uint8_t>(u.owner()),
					                       static_cast<int16_t>(u.x()), static_cast<int16_t>(u.y()), unit_name(c, u), 0);
				}
			}
		}
	}
	if (static_cast<uint8_t>(era_check))
		while (direct_at<advance_era>(c, inner, p)) direct_at<enter_new_era>(c, inner, p, silent_arg, 0);
	if (p.research() == t) {
		const int32_t next = direct_at<choose_research>(c, inner, p, researched_arg);
		if (next != p.research()) {
			p.research() = next;
			p.research_bulbs() = 0;
			p.research_turns() = 0;
		}
		if (multiplayer(c, inner) && p.id() == screen_player(c))
			direct_at<net::send_research>(c, inner, the_mp_object(c), p.research());
	}
	// What the screen's player hears of, but while the diplomacy screen is
	// open.
	const auto told = [&] { return p.id() == screen_player(c) && !diplomacy_open(c) && (researched || !silent); };
	if (game.human_players() & bit(p.id())) {
		if (told() && !multiplayer(c, inner))
			direct_at<main_screen::new_government_available>(c, inner, gaddr<void>(civ3::the_main_screen(c).addr), t);
	} else {
		for (int32_t g = 0; g < the_scenario(c).government_count(); ++g) {
			if (government(c, g).required_tech() == t) {
				p.update_government_at(c, inner);
				break;
			}
		}
	}
	if (told()) {
		const auto buildings = civ3::the_scenario(c).buildings();
		for (int32_t b = 0; b < civ3::the_scenario(c).building_count(); ++b) {
			const biq::Building bldg = buildings[u32(b)];
			if (!(bldg.characteristics() & biq::Building::wonder) || bldg.obsolete_by() != t) continue;
			const City city = find_city(the_city_list(c), direct_at<game::wonder_city>(c, inner, game, b));
			if (!city || int32_t{city.owner()} != p.id()) continue;
			text_param(c, inner, 0, tech(c, t).name().addr);
			text_param(c, inner, 1, civ3::the_scenario(c).buildings()[u32(b)].name().addr);
			summary(c, inner, ::source_literals::str_summary_wonder_obsolete.ptr().addr);
		}
		if ((tech(c, t).flags() & tech_writing) &&
		    direct_at<players::contact_count>(c, inner, player(c, u32(screen_player(c)))) > 0) {
			if (multiplayer(c, inner)) {
				const civ3::MpObject deferred_owner = civ3::the_mp_object(c);
				deferred_owner.deferred_popup() = pending_writing;
				for (uint32_t k = 1; k < 5; ++k) deferred_owner.deferred_args()[k - 1] = static_cast<int32_t>(none);
			} else {
				popup.set_script_text_at(c, inner, script_path(c).addr, ::civ3::source_literals::str_writing.ptr(), -1, 0, 0, 0);
				if (civ3::direct_at<civ3::ui::popup_show>(c, inner, popup, 0,
					0) == 0)
					(civ3::direct_at<civ3::ui::espionage_screen_open>(c, inner, net::screens::espionage_screen(c).addr,
						static_cast<int32_t>(none)), civ3::previous_result(c));
			}
		}
	}
	if (tech(c, t).flags() & tech_reveal_map) {
		direct_at<map::reveal>(c, inner, the_map(c), true);
		if (told()) {
			text_param(c, inner, 0, tech(c, t).name().addr);
			summary(c, inner, ::source_literals::str_summary_reveal_map.ptr().addr);
		}
	}
	if (!multiplayer(c, inner) && !multiplayer(c, inner) && the_tutorial(c).on() && told()) {
		civ3::temp_str(c).bytes()[0] = 0;
		append(c, ::source_literals::str_achieved.ptr().addr);
		append(c, tech(c, t).civilopedia().addr);
		civ3::direct_at<civ3::ui::main_gui_show_notice>(c, inner, civ3::MainGui(c, civ3::the_main_gui(c).addr),
			civ3::temp_str(c).addr, nullptr);
	}
	if (free_tech) {
		int32_t next = p.research();
		if (next == -1) next = static_cast<int32_t>(p.choose_research_at(c, depth, 1));
		if (next != -1) give(c, depth, p, next, 1, 1, 1, false);
	}
	finish();
}

// Where it knows the tech of the fifth worker job [guess: which], each of
// its cities' tiles has flags set; and each city building a unit builds
// the type it upgrades to, if any.
void after_new_tech(rc::Cpu& c, Player p) {
	constexpr uint32_t depth = 0x18;
	const int32_t job_tech = the_scenario(c).worker_jobs()[biq::WorkerJob::railroad].required_tech();
	const bool knows = job_tech == -1 ? true : job_tech == tech_count(c) ? false : (tech_mask(c, job_tech) & bit(p.id())) != 0;
	for (int32_t i = 0; i <= the_city_list(c).last(); ++i) {
		const City city = city_at(c, i);
		if (!owns(p, city)) continue;
		if (knows) {
			const int32_t x = city.x(), y = city.y();
			::civ3::Tile(c, tile_at(c, depth, x, y).addr).set_flags_at(c, depth, static_cast<int32_t>(tile_flags_kind), tile_flags_mask, x, y);
		}
		if (city.order().type() != order_unit) continue;
		const int32_t upgrade = civ3::direct_at<civ3::cities::upgrade_type>(c, depth,
			civ3::City(c, city.addr), city.order().id());
		if (upgrade != -1) civ3::direct_at<civ3::cities::set_production>(c, depth, civ3::City(c, city.addr),
			order_unit, upgrade, 0);
	}
}

// Whether it enters the next era: none of the techs of its era or before
// that the era needs (not TECH flag 0x20000) is left that it lacks and
// could reach (player_tech_reachable of each prerequisite). The first in
// the game to enter it earns its palace's upgrade of the era; the era is
// counted up to the last.
bool advance_era(rc::Cpu& c, Player p) {
	constexpr uint32_t depth = 0x10;
	civ3::direct_at<civ3::ui::get_popup_form>(c, depth);
	bool done = true;
	for (int32_t t = 0; t < tech_count(c) && done; ++t) {
		const biq::Tech record = tech(c, t);
		const int32_t era = record.era();
		if (era == -1 || era > p.era() || (record.flags() & tech_optional) || t == -1 ||
		    (t != tech_count(c) && (tech_mask(c, t) & bit(p.id()))))
			continue;
		if (direct_at<has_tech>(c, depth, p, t)) {
			done = false;
			continue;
		}
		if (tech(c, t).era() == -1 && !direct_at<has_tech>(c, depth, p, t)) continue;
		bool reachable = true;
		for (uint32_t k = 0; k < 4 && reachable; ++k)
			reachable = static_cast<uint8_t>(civ3::direct_at<civ3::players::tech_reachable>(c, depth,
				civ3::Player(c, p.addr), tech(c, t).prerequisites()[k])) != 0;
		if (reachable) done = false;
	}
	if (!done) return false;
	bool ahead = true;
	for (int32_t q = 0; q < int32_t{Player::count}; ++q)
		if ((the_game(c).player_bits() & bit(player(c, u32(q)).id())) &&
		    player(c, u32(q)).era() > p.era())
			ahead = false;
	if (ahead && u32(p.era()) <= u32(last_era))
		(civ3::direct_at<civ3::palaces::earn_upgrade>(c, depth,
			the_palaces(c)[u32(p.id())], era_palace[u32(p.era())]), civ3::previous_result(c));
	if (p.era() >= last_era) return false;
	p.era() = p.era() + 1;
	return true;
}

// The screen player's music and the era's splash; the era's free techs,
// of its LEAD record in a scenario that has them, else its
// civilization's; a scientific civilization's tech of the era; the
// barbarians' uprising where it is the second player in the era; and its
// units' art.
void enter_new_era(rc::Cpu& c, Player p, uint32_t silent, uint32_t local_arg) {
	const bool local = static_cast<uint8_t>(local_arg) != 0;
	constexpr uint32_t depth = 0x10;
	const Game game = the_game(c);
	if (p.id() == screen_player(c)) {
		direct_at<game::initialize_map_music>(c, depth, u32(p.id()), u32(p.era()), 1);
		civ3::direct_at<civ3::game::advisor_close>(c, depth);
		if (!diplomacy_open(c) && !multiplayer(c, depth) && game.turn() > 0) {
			civ3::direct_at<civ3::game::play_sound_effect>(c, depth, sound_new_era);
			direct_at<ui::era_splash_show>(c, depth, the_era_splash(c), p.era());
		}
	}
	const auto era_tech = [&](int32_t t) {
		if (tech(c, t).era() == p.era()) give(c, depth, p, t, 0, silent, 0, local);
	};
	const int32_t lead = p.id() >= 0 ? p.id() - 1 : p.id();
	const Scenario scenario = the_scenario(c);
	if (scenario.leader_count() > 0 && scenario.first_human_player() > -1 &&
	    scenario.leaders()[u32(lead)].custom_civ_data() != 0) {
		for (int32_t i = 0; i < the_scenario(c).leaders()[u32(lead)].start_tech_count(); ++i)
			era_tech(the_scenario(c).leaders()[u32(lead)].start_techs()[u32(i)]);
	} else {
		for (uint32_t k = 0; k < 4; ++k) {
			const int32_t t = static_cast<int32_t>(::civ3::biq::Civilization(c, civ_of(c, p.race()).addr).get_free_tech(c, static_cast<int32_t>(k)));
			if (t > -1) era_tech(t);
		}
	}
	if (static_cast<uint8_t>(::civ3::biq::Civilization(c, civ_of(c, p.race()).addr).has_trait(c, static_cast<int32_t>(trait_scientific)))) {
		const int32_t t = direct_at<era_free_tech>(c, depth, p, true);
		if (t != -1) give(c, depth, p, t, 0, silent, 0, local);
	}
	if (game.turn() > 0) {
		int32_t in_era = 0;
		for (int32_t q = 1; q < int32_t{Player::count}; ++q)
			if ((game.player_bits() & bit(player(c, u32(q)).id())) &&
			    player(c, u32(q)).era() == p.era())
				++in_era;
		if (in_era == 2) direct_at<barbarian_uprising>(c, depth, player(c, 0));
	}
	for (int32_t i = 0; i <= the_unit_list(c).last(); ++i) {
		const Unit u{c, the_unit_list(c).object(i)};
		if (u && u.owner() == p.id()) civ3::direct_at<civ3::engine::unit_refresh_art>(c, depth,
			civ3::the_unit_art(c), civ3::Unit(c, u.addr));
	}
}

// A tech it lacks below the count, of its era or before (`this_era`: of
// its era alone), whose prerequisites it knows (or that have none), drawn
// at random among them by the game's random number; -1 for none, or where
// the list's allocation fails.
int32_t era_free_tech(rc::Cpu& c, Player p, bool this_era) {
	constexpr uint32_t depth = 0x1c;
	const gaddr<void> storage = direct_at<crt::operator_new>(c, depth, u32(tech_count(c)) * sizeof(int32_t));
	const Array<Field<int32_t>, 0> list = elements(c, storage.as<int32_t>());
	if (!storage.addr) return -1;
	int32_t n = 0;
	for (int32_t t = 0; t < tech_count(c); ++t) {
		if (t == -1 || t == tech_count(c) || (tech_mask(c, t) & bit(p.id())) || t >= tech_count(c)) continue;
		const int32_t era = tech(c, t).era();
		if (era > p.era() || era == -1) continue;
		bool ready = true;
		for (uint32_t k = 0; k < 4 && ready; ++k) {
			const int32_t pre = tech(c, t).prerequisites()[k];
			ready = pre == -1 || (pre != tech_count(c) && (tech_mask(c, pre) & bit(p.id())));
		}
		if (!ready || (this_era && era != p.era())) continue;
		list[u32(n++)] = t;
	}
	int32_t chosen = -1;
	if (n > 0) {
		const int32_t k = direct_at<random::draw>(c, depth, the_game(c).random(), u32(n)) & 0xFFFF;
		chosen = list[u32(k)];
	}
	direct_at<crt::operator_delete>(c, depth, storage);
	return chosen;
}

// The barbarians' uprising (on the barbarians' player): new camps up to one
// fewer than the players in the game, then at each camp the activity times
// 8 of the advanced barbarian unit, and one of the sea unit on a sea beside
// it that is no lake; where there were camps, the screen's player hears of
// it in a city of its own (SUMMARY_BARBARIAN_EXPLOSION_CITY). The
// direction toward the sea and neighbor_offset's offsets are locals below
// the entry esp.
void barbarian_uprising(rc::Cpu& c, Player p) {
	constexpr uint32_t depth = 0x30, inner = 0x34, direction_at = 0xc, dx_at = 8, dy_at = 4;
	const Frame frame(c);
	const Map map = the_map(c);
	if (p.id() != 0 || map.world().barbarian_activity() <= 0) return;
	int32_t camps = 0;
	for (int32_t i = 0; i < int32_t{map.tile_count()}; ++i)
		if (static_cast<uint8_t>(::civ3::Tile(c, direct_at<map::tile>(c, depth, map, i).addr).has_camp_at(c, depth, 0)))
			++camps;
	const auto players = [&] { return std::popcount(uint32_t{the_game(c).player_bits()}); };
	for (int32_t k = 0; k < players() - camps - 1; ++k) direct_at<place_barbarian_camp>(c, depth, p);
	int32_t erupted = 0;
	const auto spawn = [&](int32_t type, int32_t x, int32_t y, const Tile& camp) {
		const auto tribe = static_cast<int16_t>(camp.get_barbarian_tribe_at(c, inner));
		const Unit u{c, civ3::direct_at<civ3::players::spawn_unit>(c, inner, civ3::Player(c, p.addr), type, x,
			y, int32_t{tribe}, static_cast<int32_t>(none), 0, 0, static_cast<int32_t>(none)).addr};
		if (u) u.experience() = 0;
	};
	for (int32_t i = 0; i < int32_t{map.tile_count()}; ++i) {
		const int32_t half = map.width() >> 1;
		const int32_t y = quotient(c, i & 0xFFFF, half, "player_barbarian_uprising");
		const int32_t x = plus(y & 1, times(remainder(c, i & 0xFFFF, half, "player_barbarian_uprising"), 2));
		if (!static_cast<uint8_t>(::civ3::Tile(c, tile_at(c, inner, x, y).addr).has_camp_at(c, inner, 0))) continue;
		++erupted;
		const int32_t cx = x & 0xFFFF, cy = y & 0xFFFF;
		for (int32_t k = 0; k < times(map.world().barbarian_activity(), 8); ++k)
			spawn(rules(c).advanced_barbarian(), cx, cy, tile_at(c, inner, x, y));
		const Local<int32_t> direction = frame.local<int32_t>(direction_at);
		if (!civ3::direct_at<civ3::map::sea_direction>(c, inner, map,
			cx, cy, p.id(), direction.ptr(), 0) ||
		    direction == 0)
			continue;
		const Local<int32_t> dx = frame.local<int32_t>(dx_at), dy = frame.local<int32_t>(dy_at);
		direct_at<map::neighbor_offset>(c, inner, direction, dx.ptr(), dy.ptr());
		const int32_t nx = wrap(map.wrap_flags() & Map::wraps_x, map.width(), plus(cx, dx));
		const int32_t ny = wrap(map.wrap_flags() & Map::wraps_y, map.height(), plus(cy, dy));
		const int16_t landmass = static_cast<int16_t>(::civ3::Tile(c, tile_at(c, inner, nx, ny).addr).get_landmass_at(c, inner));
		if (civ3::the_map(c).continents()[u32(int32_t{landmass})].tile_count() <= lake_tiles) continue;
		spawn(rules(c).barbarian_sea_unit(), nx, ny, tile_at(c, inner, x, y));
	}
	if (erupted <= 0 || diplomacy_open(c)) return;
	const City city{c, civ3::direct_at<civ3::players::city_for_message>(c, depth,
		player(c, u32(screen_player(c))), static_cast<int32_t>(none), 0).addr};
	if (!city) return;
	text_param(c, depth, 0, city.name().addr);
	summary(c, depth, ::source_literals::str_summary_barbarian_explosion_city.ptr().addr);
}

} // namespace civ3::players

namespace civ3::main_screen {

// Outside a network game (where it is a pending message), for each
// government the tech allows: the offer of a revolution
// (NEW_GOVERNMENT_AVAILABLE) with its civilopedia entry, until it is
// answered; the second answer starts one.
void new_government_available(rc::Cpu& c, gaddr<void> screen, int32_t t) {
	const auto who = [&] { return MainScreen(c, screen.addr).screen_player().get(); };
	constexpr uint32_t depth = 0x18;
	const Popup popup{c, civ3::direct_at<civ3::ui::get_popup_form>(c, depth).addr};
	if (multiplayer(c, depth)) {
		const civ3::MpObject deferred_owner = civ3::the_mp_object(c);
		deferred_owner.deferred_popup() = pending_government;
		deferred_owner.deferred_args()[0] = t;
		for (uint32_t k = 2; k < 5; ++k) deferred_owner.deferred_args()[k - 1] = static_cast<int32_t>(none);
		return;
	}
	for (int32_t g = 0; g < the_scenario(c).government_count(); ++g) {
		if (multiplayer(c, depth)) return;
		if (government(c, g).required_tech() != t) continue;
		const int32_t gov = player(c, u32(who())).government();
		const uint32_t gender = static_cast<uint32_t>(civ3::direct_at<civ3::players::leader_gender>(c, depth,
			player(c, u32(who()))));
		text_param(c, depth, 0, civ3::direct_at<civ3::biq::government::leader_title>(c, depth,
			leader_titles(c).addr, gov, static_cast<int32_t>(gender)).addr);
		text_param(c, depth, 2, government(c, player(c, u32(who())).government()).name().addr);
		const uint32_t name = government(c, g).name().addr;
		direct_at<engine::text_param_link>(c, depth, 0, name, direct_at<ui::civilopedia_link>(c, depth,
			the_civilopedia(c), g, static_cast<int32_t>(link_government)));
		popup.set_script_text_at(c, depth, script_path(c).addr, ::civ3::source_literals::str_new_government_available.ptr(), -1, 0, 0, 0);
		show_picture(c, depth, popup, tech_icons(c)[u32(t)], t);
		int32_t answer;
		while ((answer = civ3::direct_at<civ3::ui::popup_show>(c, depth, popup,
			0, 0)) == 0)
			(civ3::direct_at<civ3::ui::civilopedia_open>(c, depth, civ3::the_civilopedia(c),
				government(c, g).civilopedia().addr, 1), civ3::previous_result(c));
		if (answer == 1) direct_at<players::start_revolution>(c, depth, player(c, u32(who())));
	}
}

} // namespace civ3::main_screen

CIV3_ADAPTER(player_unlock_technology, civ3::players::unlock_technology);
CIV3_ADAPTER(player_after_new_tech, civ3::players::after_new_tech);
CIV3_ADAPTER(player_advance_era, civ3::players::advance_era);
CIV3_ADAPTER(player_enter_new_era, civ3::players::enter_new_era);
CIV3_ADAPTER(player_era_free_tech, civ3::players::era_free_tech);
CIV3_ADAPTER(player_barbarian_uprising, civ3::players::barbarian_uprising);
CIV3_ADAPTER(main_screen_new_government_available, civ3::main_screen::new_government_available);

