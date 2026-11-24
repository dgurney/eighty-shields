// The start of a new game: the
// game reset, every player started anew, then the players of the game
// matched with the map's start locations and their civilizations, the
// seafaring ones moved to the coast, each one started at its place, and
// their colours, alliances and embassies.
//
// The civilizations left to chance are drawn on the C runtime's rand, in
// the original's order. The debug printf of a player left without one, an
// empty function, is not called. The players' numbers in the progress
// dialog's texts are formatted on the host: the original's _itoa buffer
// in its frame is read by nothing else.

#include "platform/input.h"
#include "civ3/crt/strings.h"
#include "civ3/game/biq/civilization.h"
#include "civ3/game/biq/era.h"
#include "civ3/game/biq/tech.h"
#include "civ3/game/biq/game_rules.h"
#include "civ3/game/biq/leader.h"
#include "civ3/game/espionage.h"
#include "civ3/game/game.h"
#include "civ3/game/labels.h"
#include "civ3/game/map.h"
#include "civ3/net/mp_player.h"
#include "civ3/game/new_game.h"
#include "civ3/game/player.h"
#include "civ3/game/save.h"
#include "civ3/game/scenario.h"
#include "civ3/guest/override.h"
#include "civ3/ui/popup.h"

#include <charconv>
#include <cstring>

CIV3_HAND_WRITTEN(game_setup_is_playable);
CIV3_HAND_WRITTEN(count_bits);
CIV3_HAND_WRITTEN(window_shown);
CIV3_HAND_WRITTEN(form_reset);
CIV3_HAND_WRITTEN(error_message);
CIV3_HAND_WRITTEN(map_largest_adjacent_sea);
CIV3_HAND_WRITTEN(message_log_begin_progress);
CIV3_HAND_WRITTEN(message_log_progress);
CIV3_HAND_WRITTEN(race_in_play);
CIV3_HAND_WRITTEN(text_buffer_check_ptr);
CIV3_HAND_WRITTEN(rand);
CIV3_HAND_WRITTEN(get_popup_form);
CIV3_HAND_WRITTEN(date_append_text);
CIV3_HAND_WRITTEN(text_param_string);
CIV3_HAND_WRITTEN(player_leader_name);
CIV3_HAND_WRITTEN(player_leader_gender);
CIV3_HAND_WRITTEN(government_leader_title);
CIV3_HAND_WRITTEN(scenario_researcher_name);
CIV3_HAND_WRITTEN(append_trait_name);
CIV3_HAND_WRITTEN(player_tech_cost);
CIV3_HAND_WRITTEN(civilopedia_link);
CIV3_HAND_WRITTEN(is_multiplayer);
CIV3_HAND_WRITTEN(popup_set_title);
CIV3_HAND_WRITTEN(popup_show);
CIV3_HAND_WRITTEN(dataio_construct);
CIV3_HAND_WRITTEN(dataio_destruct);
CIV3_HAND_WRITTEN(date_construct);
CIV3_HAND_WRITTEN(date_set_turn);

namespace {

using civ3::Field;
using civ3::Game;
using civ3::Map;
using civ3::Player;
using civ3::Scenario;
using civ3::Tile;
using civ3::gaddr;
using rc::Cpu;
namespace biq = civ3::biq;
namespace globals = civ3::globals;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t plus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) + u32(b)); }
// A bit by a shift of its index's low five bits, as `shl r, cl`.
uint32_t bit(int32_t i) { return 1u << (u32(i) & 31); }

constexpr uint32_t depth = 0;
constexpr uint32_t idc_wait = 0x7f02;
// The save format a new game is written in (0x00593f00).
constexpr int32_t current_save_major = 0x18, current_save_minor = 0xa;

// The text labels of the progress dialog's steps.
namespace labels = civ3::labels;
constexpr uint32_t label_starting = labels::initializing_game, label_clearing = labels::initializing_players;
constexpr uint32_t label_players = labels::customizing_players, label_civilizations = labels::configuring_barbarians;
constexpr uint32_t label_placing = labels::configuring_human, label_player = labels::configuring_ai;
constexpr uint32_t label_relations = labels::assigning_colors;

// The network game's players' records (mp_player.h), which a hotseat game's
// players come from: the custom leader's fields, the civilization (-1 none,
// the RACE count for a random one) and the kind of player, a person (3 or
// 4) or the AI (2).
constexpr uint32_t mp_record_size = civ3::mp_player::size;
constexpr uint32_t mp_leader_name = 0x000, mp_formal_name = 0x104, mp_noun = 0x208, mp_adjective = 0x30c;
constexpr uint32_t mp_leader_title = 0x410, mp_gender = 0x514, mp_civ = 0x628, mp_kind = 0x630;
constexpr int32_t mp_ai = 2, mp_person = 3, mp_host = 4;

uint32_t mp_record(int32_t i) { return globals::mp_player_records + u32(i) * mp_record_size; }
Field<int32_t> mp_civ_of(const Cpu& c, int32_t i) { return {c.mem, mp_record(i) + mp_civ}; }
int32_t mp_kind_of(const Cpu& c, int32_t i) { return Field<int32_t>(c.mem, mp_record(i) + mp_kind); }
bool mp_human(const Cpu& c, int32_t i) {
	const int32_t k = mp_kind_of(c, i);
	return k == mp_host || k == mp_person;
}

// The Game::flags bit by which a random civilization goes first to one of
// the culture group of a player on the same landmass: the player setup's
// "Culturally Linked Start Loc." rule.
constexpr uint32_t culture_neighbours = 1u << 6;
// The largest sea beside a start location that makes it coastal.
constexpr int32_t coastal_sea = 20;
// What a war between two alliances of the scenario sets of each side's
// relations with the other.
constexpr int32_t alliance_war_bb0 = 1000000, alliance_war_weariness = 0x78;
// Player::contact and Player::treaties bits that the alliances set.
constexpr uint32_t contact_met = 1, contact_allied = 3, treaty_alliance = 4;

Player player_at(const Cpu& c, int32_t i) { return {c, globals::players + u32(i) * civ3::elem_size<Player>}; }
Field<int32_t> screen_player(const Cpu& c) { return {c.mem, globals::screen_player}; }
uint32_t civilization(const Cpu& c, int32_t index) {
	return civ3::the_scenario(c).civilizations().get() + u32(index) * civ3::elem_size<biq::Civilization>;
}
biq::Civilization race(const Cpu& c, int32_t index) { return {c.mem, civilization(c, index)}; }
// A LEAD record by a player's slot, the barbarians' slot 0 giving the one
// before the array, as the original indexes it.
biq::Leader leader_of(const Cpu& c, int32_t slot) { return civ3::the_scenario(c).leaders()[u32(slot - 1)]; }
// The same by a player's id: one less where it is not below 0.
biq::Leader leader_by_id(const Cpu& c, int32_t id) {
	return civ3::the_scenario(c).leaders()[u32(id >= 0 ? id - 1 : id)];
}
bool scenario_players(const Scenario& s) { return s.leader_count() > 0 && s.first_human_player() > -1; }

// The civilization a player of the game was given (`civs`), for the
// players other than the barbarians and the screen player, in their order.
Field<int32_t> civ_of(const Cpu& c, gaddr<int32_t> civs, int32_t i, int32_t screen) {
	const uint32_t at = u32(i) * 4 - 4 - (i >= screen ? 4u : 0u);
	return {c.mem, civs.addr + at};
}

bool seafaring(Cpu& c, int32_t civ) {
	return static_cast<uint8_t>(civ3::virtual_at(c, depth, civilization(c, civ), biq::Civilization::has_trait_slot,
	                                             {biq::Civilization::seafaring})) != 0;
}
bool playable(Cpu& c, int32_t civ) {
	return civ3::method_at(c, depth, civ3_game_setup_is_playable, globals::game_setup, {u32(civ)}) != 0;
}
bool in_play(Cpu& c, int32_t civ) { return civ3::method_at(c, depth, civ3_race_in_play, civilization(c, civ)) != 0; }
int16_t landmass_at(Cpu& c, Tile t) { return static_cast<int16_t>(civ3::virtual_at(c, depth, t.addr, Tile::get_landmass_slot)); }

// The progress dialog's step with the text of a label (cleared, then the
// label appended, as the original's strcat).
uint32_t label_text(Cpu& c, uint32_t label) {
	rc::wr8(c.mem, globals::temp_str, 0);
	const uint32_t text = Field<uint32_t>(c.mem, Field<uint32_t>(c.mem, globals::text_labels) + label);
	civ3::copy_str(c, globals::temp_str, civ3::method_at(c, depth, civ3_text_buffer_check_ptr, globals::text_buffer, {text}));
	return globals::temp_str;
}
void log_progress(Cpu& c, uint32_t flag, uint32_t text) {
	civ3::method_at(c, depth, civ3_message_log_progress, globals::main_gui, {flag, text});
}
void log_label(Cpu& c, uint32_t label, uint32_t flag = 1) { log_progress(c, flag, label_text(c, label)); }
// A player's step: the label, the image's " ", its number, the image's
// "...".
void log_player(Cpu& c, int32_t i) {
	label_text(c, label_player);
	uint32_t end = globals::temp_str;
	while (rc::rd8(c.mem, end)) ++end;
	const auto append = [&](uint32_t from) {
		for (uint8_t b; (b = rc::rd8(c.mem, from++)) != 0;) rc::wr8(c.mem, end++, b);
		rc::wr8(c.mem, end, 0);
	};
	char number[16] = {};
	std::to_chars(number, number + sizeof number - 1, i);
	append(globals::str_space);
	for (const char* d = number; *d; ++d) rc::wr8(c.mem, end++, static_cast<uint8_t>(*d));
	append(globals::str_ellipsis);
	log_progress(c, 1, globals::temp_str);
}

void start(Cpu& c, int32_t i, int32_t civ) { civ3::direct_at<civ3::players::start>(c, depth, player_at(c, i), civ); }
void error(Cpu& c) { civ3::call_at(c, depth, civ3_error_message, {globals::str_start_loc_error, 1}); }

// A civilization by a draw of the C runtime's rand: the offset of the
// first one looked at, of the RACE count less one (none for a count of 1
// in its low word, without a draw).
int32_t draw(Cpu& c, int32_t civ_count) {
	const uint32_t n = u32(civ_count - 1) & 0xffff;
	if (n == 0) return 0;
	const int32_t r = static_cast<int32_t>(civ3::call_at(c, depth, civ3_rand));
	return (r % static_cast<int32_t>(n)) & 0xffff;
}

// A random civilization for the player in slot i, at the start location
// `at`: with Game::flags' culture_neighbours, first one of the culture group
// of another player of the game whose start location is on the same
// landmass; else the first one in a drawn order that is playable and not in
// play yet. -1 for none.
//
// The game's bug, kept: the other players have no race until they start,
// after every choice, so the culturally linked choice never finds their
// culture, and only its draw is left. The original compares the culture
// group of the RACE array's record before the first, whatever the heap holds
// there (docs/re/departures.md, "The culture of a player not started"): in
// its random-map games no group, the same, and in a scenario it can be the
// American group, which brings in the Americas' civilizations. The network
// game's start (0x005a1b20) compares the civilizations chosen in its lobby,
// as the option was meant to.
int32_t random_civ(Cpu& c, int32_t i, int32_t count, const uint8_t (&placed)[32]) {
	const Scenario s = civ3::the_scenario(c);
	const Map map = civ3::the_map(c);
	if (civ3::the_game(c).flags() & culture_neighbours) {
		const int32_t r = draw(c, s.civilization_count());
		for (int32_t t = 1; t < s.civilization_count(); ++t) {
			const int32_t civ = (r + t) % (s.civilization_count() - 1) + 1;
			if (!playable(c, civ) || in_play(c, civ) || count < 1) continue;
			for (int32_t k = 1; k <= count; ++k) {
				if (k == i || !placed[k]) continue;
				const int32_t other = player_at(c, k).race();
				if (other < 0 || race(c, other).culture_group() != race(c, civ).culture_group()) continue;
				const Tile here = civ3::direct_at<civ3::map::tile>(c, depth, map, map.start_locations()[u32(i)].get());
				const Tile there = civ3::direct_at<civ3::map::tile>(c, depth, map, map.start_locations()[u32(k)].get());
				if (landmass_at(c, there) == landmass_at(c, here)) return civ;
			}
		}
	}
	const int32_t r = draw(c, s.civilization_count());
	for (int32_t t = 1; t < s.civilization_count(); ++t) {
		const int32_t civ = (t + r) % (s.civilization_count() - 1) + 1;
		if (playable(c, civ) && !in_play(c, civ)) return civ;
	}
	return -1;
}

void copy_leader(Cpu& c, const civ3::CustomLeader& leader, int32_t slot) {
	civ3::guest_copy(c, player_at(c, slot).custom_leader_name().addr, leader.addr, sizeof(civ3::CustomLeaderLayout));
}

// A hotseat player's custom leader from its network record: the name, and
// the other texts and the gender where they are set.
void copy_mp_leader(Cpu& c, int32_t i) {
	const Player p = player_at(c, i);
	const uint32_t r = mp_record(i);
	civ3::copy_str(c, p.custom_leader_name().addr, r + mp_leader_name);
	if (rc::rd8(c.mem, r + mp_adjective)) civ3::copy_str(c, p.custom_adjective().addr, r + mp_adjective);
	if (rc::rd8(c.mem, r + mp_formal_name)) civ3::copy_str(c, p.custom_formal_name().addr, r + mp_formal_name);
	if (const int32_t g = Field<int32_t>(c.mem, r + mp_gender)) p.custom_gender() = g;
	if (rc::rd8(c.mem, r + mp_noun)) civ3::copy_str(c, p.custom_noun().addr, r + mp_noun);
	if (rc::rd8(c.mem, r + mp_leader_title)) civ3::copy_str(c, p.custom_leader_title().addr, r + mp_leader_title);
}

// A seafaring player's start location swapped with the first coastal one
// of the slots 1 to `last` not yet taken, where its own is not coastal.
void move_to_coast(Field<int32_t> at, int32_t i, int32_t last, int32_t (&coastal)[32], const Map& map) {
	if (coastal[i] == 1) {
		coastal[i] = 0;
		return;
	}
	for (int32_t k = 1; k <= last; ++k) {
		if (coastal[k] != 1) continue;
		const int32_t mine = at;
		at = map.start_locations()[u32(k)].get();
		map.start_locations()[u32(k)] = mine;
		coastal[k] = 0;
		return;
	}
}

// The players' colours (Player::colour): a scenario's LEAD record's
// where it has custom civilization data, then each civilization's default
// colour, its unique one where that is taken, or the default's taker moved
// to its own unique colour, then the first free one.
void choose_colours(Cpu& c, int32_t count) {
	const Scenario s = civ3::the_scenario(c);
	uint32_t used = 0, fixed = 0, clash = 0, unresolved = 0;
	if (scenario_players(s) && count >= 0) {
		for (int32_t i = 1; i <= count; ++i) {
			const biq::Leader r = leader_of(c, i);
			if (r.custom_civ_data() == 0) continue;
			const int32_t colour = r.color();
			if (used & bit(colour)) continue;
			player_at(c, i).colour() = colour;
			fixed |= bit(i);
			used |= bit(colour);
		}
	}
	for (int32_t i = 0; i <= count; ++i) {
		if (fixed & bit(i)) continue;
		const int32_t colour = race(c, player_at(c, i).race()).default_colour();
		if (used & bit(colour)) {
			clash |= bit(i);
		} else {
			used |= bit(colour);
			player_at(c, i).colour() = colour;
		}
	}
	if (clash) {
		for (int32_t i = 0; i <= count; ++i) {
			if (!(clash & bit(i))) continue;
			const Player p = player_at(c, i);
			const biq::Civilization own = race(c, p.race());
			const int32_t unique = own.unique_colour();
			if (!(used & bit(unique))) {
				p.colour() = unique;
				used |= bit(race(c, p.race()).unique_colour());
				continue;
			}
			// The player that took its default colour, or itself.
			int32_t j = 0;
			while (j < i && ((clash & bit(j)) || player_at(c, j).colour() != own.default_colour())) ++j;
			const Player q = player_at(c, j);
			if ((used & bit(race(c, q.race()).unique_colour())) || (fixed & bit(j))) {
				unresolved |= bit(i);
				continue;
			}
			p.colour() = unique;
			q.colour() = race(c, q.race()).unique_colour().get();
			used |= bit(race(c, q.race()).unique_colour());
		}
	}
	if (!unresolved) return;
	for (int32_t i = 0; i <= count; ++i) {
		if (!(unresolved & bit(i))) continue;
		for (int32_t colour = 0; colour < 32; ++colour) {
			if (used & bit(colour)) continue;
			unresolved &= ~bit(i);
			player_at(c, i).colour() = colour;
			used |= bit(colour);
			break;
		}
	}
}

// The scenario's alliances: players of one alliance allied, those of two
// alliances at war at war with each other, their deals cancelled.
void set_alliances(Cpu& c, int32_t count) {
	const biq::GameSetup setup{c.mem, globals::game_setup};
	for (int32_t o = 0; o <= count; ++o) {
		if (setup.playable_civ_count() <= 0) break;
		const Player p = player_at(c, o);
		const int32_t a = civ3::direct_at<biq::game_setup::civ_alliance>(c, depth, setup, p.race().get());
		if (a == 0) continue;
		for (int32_t k = 0; k <= count; ++k) {
			if (k == o) continue;
			const int32_t b = civ3::direct_at<biq::game_setup::civ_alliance>(c, depth, setup, player_at(c, k).race().get());
			if (a == b) {
				p.treaties()[u32(k)] |= treaty_alliance;
				p.contact()[u32(k)] |= contact_allied;
				continue;
			}
			const uint32_t war = globals::game_setup + uint32_t{offsetof(biq::GameSetupLayout, alliance_wars)} +
			                     u32(a) * 20 + u32(b) * 4;
			if (Field<int32_t>(c.mem, war) == 0) continue;
			// Its first relation with the other, of the 19 a player has.
			Field<int32_t> relation{c.mem, p.addr + uint32_t{offsetof(civ3::PlayerLayout, relations)} + u32(k) * 0x4c};
			++relation;
			p.at_war()[u32(k)] = 1;
			p.contact()[u32(k)] |= contact_met;
			p.unknown_bb0()[u32(k)] = alliance_war_bb0;
			civ3::direct_at<civ3::triple_list::clear>(c, depth, p.lists()[u32(k)]);
			p.unknown_cb0()[u32(k)] += alliance_war_weariness;
		}
	}
}

// The embassies of the scenario's players whose LEAD records start with
// them, with each other. The barbarians' record is the one before the
// array, as the original reads it.
void set_embassies(Cpu& c, int32_t count) {
	const Scenario s = civ3::the_scenario(c);
	const biq::GameSetup setup{c.mem, globals::game_setup};
	if (!scenario_players(s) || count < 0) return;
	for (int32_t o = 0; o <= count; ++o) {
		if (setup.playable_civ_count() <= 0) break;
		const Player p = player_at(c, o);
		if (!leader_by_id(c, p.id()).start_embassies()) continue;
		for (int32_t k = 0; k <= count; ++k) {
			if (k == o) continue;
			const Player q = player_at(c, k);
			if (!leader_by_id(c, q.id()).start_embassies()) continue;
			q.contact()[u32(o)] |= contact_met;
			civ3::direct_at<civ3::players::establish_embassy>(c, depth, q, o);
			civ3::direct_at<civ3::players::establish_embassy>(c, depth, p, k);
		}
	}
}

} // namespace

namespace civ3::game {

void start_players(Cpu& c, int32_t count, gaddr<int32_t> civs, int32_t screen_civ, by_value<CustomLeader> leader,
                   bool hotseat) {
	const Scenario s = the_scenario(c);
	const Game game = the_game(c);
	const Map map = the_map(c);
	const uint32_t saved = civ3::platform_at<platform::input::cursor>(c, depth);
	civ3::platform_at<platform::input::set_cursor>(c, depth, civ3::platform_at<platform::input::load_cursor>(c, depth, 0, idc_wait));
	save_major(c) = current_save_major;
	save_minor(c) = current_save_minor;
	const bool started = Field<uint8_t>(c.mem, globals::cursor_busy_flag) == 0;
	if (started) method_at(c, depth, civ3_message_log_begin_progress, globals::main_gui, {u32(plus(count, 5)), 1, 0});
	log_label(c, label_starting, 0);

	if (count > s.civilization_count() - 1) count = s.civilization_count() - 1;
	if (plus(count, 1) > 32) count = 31;
	if (hotseat && count > 8) count = 8;

	direct_at<reset>(c, depth);
	direct_at<save::remove_autosaves>(c, depth);
	log_label(c, label_clearing);
	for (int32_t i = 0; i < int32_t{Player::count}; ++i) start(c, i, -1);
	log_label(c, label_players);
	if (!hotseat) copy_leader(c, leader.in, screen_player(c));
	// A scenario's players with custom civilization data take their LEAD
	// record's leader name (its whole string, which may run past the
	// field), and gender where the name is set.
	if (scenario_players(s) && !hotseat && count >= 0) {
		for (int32_t i = 1; i <= count; ++i) {
			if (i == screen_player(c)) continue;
			const biq::Leader r = leader_of(c, i);
			if (r.custom_civ_data() == 0) continue;
			const Player p = player_at(c, i);
			copy_str(c, p.custom_leader_name().addr, r.name().addr);
			if (rc::rd8(c.mem, p.custom_leader_name().addr)) p.custom_gender() = r.gender().get();
		}
	}
	game.is_offline_mp() = hotseat ? 1 : 0;
	if (!hotseat) game.is_pbem() = 0;
	log_label(c, label_civilizations);
	game.player_bits() |= 1;
	game.races() |= 1;
	start(c, 0, 0);

	// Which players of the game have a start location and a civilization.
	uint8_t placed[32] = {};
	const auto start_at = [&](int32_t i) -> civ3::Field<int32_t> { return map.start_locations()[u32(i)]; };
	if (hotseat) {
		// The people first (the last of them is the screen player), then
		// the AIs of a chosen civilization, then those of a random one.
		for (int32_t i = 1; i <= count; ++i) {
			if (!mp_human(c, i)) continue;
			screen_player(c) = i;
			if (start_at(i) < 0) {
				error(c);
				continue;
			}
			const int32_t civ = mp_civ_of(c, i);
			if (civ == -1) continue;
			game.human_players() |= bit(i);
			placed[i] = 1;
			game.races() |= bit(civ);
			copy_mp_leader(c, i);
		}
		for (int32_t i = 1; i <= count; ++i) {
			const int32_t civ = mp_civ_of(c, i);
			if (mp_kind_of(c, i) != mp_ai || placed[i] || start_at(i) < 0 || civ == s.civilization_count()) continue;
			placed[i] = 1;
			game.races() |= bit(civ);
		}
		for (int32_t i = 1; i <= count; ++i) {
			if (mp_kind_of(c, i) != mp_ai || placed[i] || start_at(i) < 0) continue;
			if (mp_civ_of(c, i) != s.civilization_count()) continue;
			const int32_t civ = random_civ(c, i, count, placed);
			mp_civ_of(c, i) = civ;
			if (civ == -1) continue;
			game.races() |= bit(civ);
			placed[i] = 1;
		}
	} else {
		// The screen player is the scenario's first person, else player 1.
		screen_player(c) = scenario_players(s) ? plus(s.first_human_player(), 1) : 1;
		const int32_t screen = screen_player(c);
		if (start_at(screen) < 0) {
			error(c);
		} else if (screen_civ != -1) {
			placed[screen] = 1;
			game.human_players() |= bit(screen);
			game.races() |= bit(screen_civ);
			copy_leader(c, leader.in, screen);
		}
		for (int32_t i = 1; i <= count; ++i) {
			if (i == screen_player(c) || placed[i] || start_at(i) < 0) continue;
			const int32_t civ = civ_of(c, civs, i, screen_player(c));
			if (civ == s.civilization_count()) continue;
			placed[i] = 1;
			game.races() |= bit(civ);
		}
		for (int32_t i = 1; i <= count; ++i) {
			if (i == screen_player(c) || placed[i] || start_at(i) < 0) continue;
			Field<int32_t> slot = civ_of(c, civs, i, screen_player(c));
			if (slot != s.civilization_count()) continue;
			const int32_t civ = random_civ(c, i, count, placed);
			slot = civ;
			if (civ == -1) continue;
			game.races() |= bit(civ);
			placed[i] = 1;
		}
	}

	// The start locations beside a sea of more than 20 tiles, then, where
	// the scenario has no SLOC records, the seafaring civilizations moved
	// to them.
	int32_t coastal[32] = {};
	for (int32_t k = 1; k < 32; ++k) {
		const int32_t at = start_at(k);
		if (at < 0) continue;
		const int32_t half = map.width() >> 1;
		if (half == 0) divide_error(c, "game_start_players");
		const int32_t index = static_cast<int32_t>(u32(at) & 0xffff);
		const int32_t y = index / half, x = plus(y & 1, (index % half) * 2);
		const int32_t sea = static_cast<int32_t>(
			method_at(c, depth, civ3_map_largest_adjacent_sea, map.addr, {u32(x) & 0xffff, u32(y) & 0xffff}));
		if (sea != -1 && map.continents()[u32(sea)].tile_count() > coastal_sea) coastal[k] = 1;
	}
	if (s.start_location_count() == 0) {
		if (!hotseat) {
			for (int32_t i = 1; i <= count; ++i) {
				const int32_t screen = screen_player(c);
				const int32_t civ = i == screen ? screen_civ : civ_of(c, civs, i, screen).get();
				if (civ < 0 || civ >= s.civilization_count() || !seafaring(c, civ)) continue;
				if (start_at(i) < 0) continue;
				move_to_coast(start_at(i), i, count, coastal, map);
			}
		} else {
			// The people keep a coastal start location of their own; then
			// everyone's is swapped for one of the first eight slots'.
			for (int32_t i = 0; i <= count; ++i) {
				if (!mp_human(c, i)) continue;
				const int32_t civ = mp_civ_of(c, i);
				if (civ == 0 || civ == -1 || !seafaring(c, civ)) continue;
				if (start_at(i) >= 0 && coastal[i] == 1) coastal[i] = 0;
			}
			for (int32_t i = 0; i <= count; ++i) {
				const int32_t kind = mp_kind_of(c, i);
				if (kind != mp_host && kind != mp_person && kind != mp_ai) continue;
				const int32_t civ = mp_civ_of(c, i);
				if (civ == 0 || civ == -1 || !seafaring(c, civ)) continue;
				if (start_at(i) < 0) continue;
				move_to_coast(start_at(i), i, 8, coastal, map);
			}
		}
	}

	// Each player started at its place: the screen player first (in a
	// hotseat game the people), then the others.
	log_label(c, label_placing);
	if (hotseat) {
		for (int32_t i = 0; i <= count; ++i) {
			if (!mp_human(c, i)) continue;
			screen_player(c) = i;
			if (start_at(i) < 0 || mp_civ_of(c, i) == -1) continue;
			game.player_bits() |= bit(i);
			start(c, i, mp_civ_of(c, i));
		}
		for (int32_t i = 1; i <= count; ++i) {
			if (mp_kind_of(c, i) != mp_ai || !placed[i] || start_at(i) < 0) continue;
			if (mp_civ_of(c, i) == s.civilization_count()) continue;
			log_player(c, i);
			game.player_bits() |= bit(i);
			start(c, i, mp_civ_of(c, i));
		}
	} else {
		const int32_t screen = screen_player(c);
		if (start_at(screen) >= 0 && screen_civ != -1) {
			game.player_bits() |= bit(screen);
			start(c, screen, screen_civ);
		}
		for (int32_t i = 1; i <= count; ++i) {
			if (i == screen_player(c) || !placed[i] || start_at(i) < 0) continue;
			if (civ_of(c, civs, i, screen_player(c)) == s.civilization_count()) continue;
			log_player(c, i);
			game.player_bits() |= bit(i);
			start(c, i, civ_of(c, civs, i, screen_player(c)));
		}
	}
	game.last_player() = plus(static_cast<int32_t>(call(c, civ3_count_bits, {game.player_bits().get()})), -1);
	log_label(c, label_relations);
	choose_colours(c, count);
	set_alliances(c, count);
	set_embassies(c, count);
	log_progress(c, 1, 0);

	if (started) {
		Field<uint8_t> busy{c.mem, globals::cursor_busy_flag};
		if (busy || method_at(c, depth, civ3_window_shown, globals::cursor_object) != 0) {
			civ3::platform_at<platform::input::set_cursor>(c, depth, Field<uint32_t>(c.mem, globals::cursor_handle));
			busy = 0;
		}
		method_at(c, depth, civ3_form_reset, globals::cursor_object);
	}
	civ3::platform_at<platform::input::set_cursor>(c, depth, saved);
}

} // namespace civ3::game

CIV3_ADAPTER(game_start_players, civ3::game::start_players);

namespace {

// The Dawn of Man popup's frame: its depth (0xac, then 0x10 more of its
// four saved registers) and its one local whose address goes to a callee,
// at the same place: the date of its title and, before it, _itoa's buffer
// of a link's number.
constexpr uint32_t dawn_depth = 0xbc, dawn_date_at = 0x7c;
constexpr uint32_t none = 0xffffffffu;
// The popup's text parameters, and the label "and" between a list's last
// two.
constexpr uint32_t param_leader = 0, param_title = 1, param_researcher = 2, param_techs = 3, param_traits = 4,
                   param_date = 5, param_adjective = 6;
constexpr uint32_t label_and = 0x510;
// The free techs' shortest list: the leader's own where the scenario has
// players and the screen player's (its slot less one) is custom, else
// four of its civilization's; the list shows four at most.
constexpr int32_t default_free_techs = 4, most_listed = 4;
// The first turn's date, 4000 BC in years, whose title is none.
constexpr int32_t first_year = -4000;

void append(Cpu& c, uint32_t src) {
	uint32_t end = globals::temp_str;
	while (rc::rd8(c.mem, end)) ++end;
	for (;; ++src, ++end) {
		const uint8_t b = rc::rd8(c.mem, src);
		rc::wr8(c.mem, end, b);
		if (!b) break;
	}
}

// A list's separator after an item, `left` the items still to come: " and "
// before the last, ", " before the others.
void separate(Cpu& c, int32_t left) {
	if (left == 1) {
		append(c, globals::str_space);
		append(c, civ3::method_at(c, dawn_depth, civ3_text_buffer_check_ptr, globals::text_buffer,
		                          {Field<uint32_t>(c.mem, Field<uint32_t>(c.mem, globals::text_labels) + label_and)}));
		append(c, globals::str_space);
	} else if (left != 0) {
		append(c, globals::str_comma_space);
	}
}

void param(Cpu& c, uint32_t depth, uint32_t k, uint32_t text) {
	civ3::call_at(c, depth, civ3_text_param_string, {k, text, none, none});
}

} // namespace

// The Dawn of Man popup at a single player's game's start (cdecl), where a
// person plays: its date, the leader's name and title, the era's
// researcher, its civilization's traits and the free techs (four at most,
// a list of links each: the first four, each later one taking the place of
// the first kept one that costs the screen player less, by
// player_tech_cost), and the script's DAWN_OF_MAN entry of what it has (a
// scenario's DAWN_OF_SCENARIO, with the civilization's adjective and noun,
// where the setup's 1a72 is set), "only OK" in a network game; its title
// the scenario's or the era's (none at 4000 BC).
CIV3_CDECL(game_start_single) {
	constexpr uint32_t depth = dawn_depth;
	const uint32_t popup = civ3::call_at(c, 0xac, civ3_get_popup_form);
	const Game game = civ3::the_game(c);
	if (static_cast<int32_t>(game.human_players().get()) <= 0) return popup;
	const int32_t sp = screen_player(c);
	const Player p = player_at(c, sp);
	rc::wr8(c.mem, globals::temp_str, 0);
	civ3::call_at(c, depth, civ3_date_append_text);
	param(c, depth, param_date, globals::temp_str);
	param(c, depth, param_leader, civ3::method_at(c, depth + 8, civ3_player_leader_name, p.addr));
	{
		const uint32_t government = u32(p.government());
		const uint32_t gender = civ3::method_at(c, depth + 8, civ3_player_leader_gender, p.addr);
		param(c, depth, param_title, civ3::method_at(c, depth + 8, civ3_government_leader_title, globals::leader_titles, {government, gender}));
	}
	param(c, depth, param_researcher, civ3::method_at(c, depth + 8, civ3_scenario_researcher_name, globals::scenario, {u32(p.era())}));
	const biq::Civilization civ = race(c, p.race());
	const auto has_trait = [&](int32_t t) { return static_cast<uint8_t>(civ3::virtual_at(c, depth, civ.addr, biq::Civilization::has_trait_slot, {u32(t)})) != 0; };
	int32_t traits = 0;
	for (int32_t t = 0; t < 8; ++t)
		if (has_trait(t)) ++traits;
	rc::wr8(c.mem, globals::temp_str, 0);
	bool any_trait = false;
	for (int32_t t = 0; t < 8 && traits != 0; ++t) {
		if (!has_trait(t)) continue;
		append(c, globals::str_link_open);
		any_trait = true;
		civ3::method_at(c, depth, civ3_append_trait_name, civ3::the_scenario(c).flavors().get(), {u32(t)});
		append(c, globals::str_link_equals);
		append(c, globals::str_gcon_strengths);
		append(c, globals::str_link_close);
		separate(c, --traits);
	}
	if (any_trait) param(c, depth, param_traits, globals::temp_str);

	// The leader's slot: its index less one, as the scenario's LEAD records
	// count the barbarians' out.
	const civ3::Scenario s = civ3::the_scenario(c);
	const int32_t slot = sp >= 0 ? sp - 1 : sp;
	const auto own_techs = [&] { return scenario_players(s) && s.leaders()[u32(slot)].custom_civ_data() != 0; };
	const int32_t free_techs = own_techs() ? int32_t{s.leaders()[u32(slot)].start_tech_count()} : default_free_techs;
	const auto free_tech = [&](int32_t k) -> int32_t {
		if (own_techs()) return Field<int32_t>(c.mem, s.leaders()[u32(slot)].start_techs().get() + 4 * u32(k));
		return static_cast<int32_t>(civ3::virtual_at(c, depth, civ.addr, biq::Civilization::get_free_tech_slot, {u32(k)}));
	};
	int32_t listed = 0;
	for (int32_t k = 0; k < free_techs; ++k)
		if (free_tech(k) > -1) ++listed;
	if (listed >= most_listed) listed = most_listed;
	rc::wr8(c.mem, globals::temp_str, 0);
	bool any_tech = false;
	struct Kept {
		int32_t tech, cost;
	} kept[most_listed];
	for (auto& e : kept) e = {-1, 0};
	for (int32_t k = 0; k < free_techs; ++k) {
		const int32_t tech = free_tech(k);
		if (tech <= -1) continue;
		const int32_t cost = static_cast<int32_t>(civ3::method_at(c, depth, civ3_player_tech_cost, p.addr, {u32(tech), 1}));
		bool placed = false;
		for (auto& e : kept)
			if (e.tech == -1) {
				e = {tech, cost};
				placed = true;
				break;
			}
		if (placed) continue;
		for (auto& e : kept)
			if (e.cost < cost) {
				e = {tech, cost};
				break;
			}
	}
	const uint32_t digits = c.esp - dawn_date_at;
	for (int32_t k = 0; k < most_listed && listed > 0; ++k) {
		const int32_t tech = kept[k].tech;
		if (tech == -1) continue;
		append(c, globals::str_link_open);
		any_tech = true;
		append(c, civ3::Ptr<biq::Tech>(c.mem, globals::scenario_techs)[u32(tech)].name().addr);
		append(c, globals::str_link_equals);
		civ3::crt::write_decimal(c, digits, static_cast<int32_t>(civ3::method_at(c, depth, civ3_civilopedia_link, globals::civilopedia, {u32(tech), 6})));
		append(c, digits);
		append(c, globals::str_link_close);
		separate(c, --listed);
	}
	if (any_tech) param(c, depth, param_techs, globals::temp_str);

	const bool scenario_intro = rc::rd8(c.mem, globals::game_setup_unknown_1a72) != 0;
	uint32_t key;
	if (scenario_intro) {
		param(c, depth, param_adjective, civ3::virtual_at(c, depth + 8, civ.addr, biq::Civilization::get_adjective_slot));
		param(c, depth, param_researcher, civ3::virtual_at(c, depth + 8, civ.addr, biq::Civilization::get_noun_slot));
		key = globals::str_dawn_of_scenario;
	} else if (!any_tech) {
		key = any_trait ? globals::str_dawn_of_man_no_techs : globals::str_dawn_of_man_bare;
	} else {
		key = any_trait ? globals::str_dawn_of_man : globals::str_dawn_of_man_no_bonus;
	}
	const uint32_t flags = static_cast<uint8_t>(civ3::call_at(c, depth, civ3_is_multiplayer)) ? 0x4000u : 0u;
	civ3::virtual_at(c, depth, popup, civ3::Popup::text_slot, {globals::script_path, key, none, 0, flags, 0});
	if (scenario_intro) {
		civ3::method_at(c, depth, civ3_popup_set_title, popup, {globals::scenario_title});
	} else {
		const civ3::Date date(c, c.esp - dawn_date_at);
		civ3::method_at(c, depth, civ3_dataio_construct, date.addr);
		date.io().vtable() = globals::date_vtable;
		civ3::method_at(c, depth, civ3_date_construct, date.addr);
		civ3::method_at(c, depth, civ3_date_set_turn, date.addr, {u32(game.turn())});
		if (date.unit() != 0 || date.year() == 0 || date.year() != first_year) {
			const biq::Era era = civ3::Ptr<biq::Era>(c.mem, globals::scenario_eras)[u32(p.era())];
			civ3::method_at(c, depth, civ3_popup_set_title, popup, {era.name().addr});
		}
		civ3::method_at(c, depth, civ3_dataio_destruct, date.addr);
	}
	return civ3::method_at(c, depth, civ3_popup_show, popup, {0, 0});
}
CIV3_HAND_WRITTEN(game_start_single);


// The save format set to the current one, which a new game is written in
// (start_players inlines it).
CIV3_CDECL(save_version_reset) {
	civ3::save_major(c) = current_save_major;
	civ3::save_minor(c) = current_save_minor;
	return c.eax;
}

// append_trait_name(trait): the trait's name (its label, through the text
// buffer's check) appended to the temporary string. Its callers' ecx is
// the scenario's flavours, which it does not read.
CIV3_THISCALL(append_trait_name, 1) {
	constexpr uint32_t depth = 8;
	const uint32_t label = rc::rd32(c.mem, rc::rd32(c.mem, globals::text_labels) + civ3::labels::traits + 4 * A(0));
	append(c, civ3::method_at(c, depth, civ3_text_buffer_check_ptr, globals::text_buffer, {label}));
	return c.eax;
}
