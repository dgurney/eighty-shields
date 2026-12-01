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

#include "civ3/engine/files.h"
#include "civ3/net/state.h"
#include "civ3/engine/state.h"
#include "civ3/raw.h"
#include "civ3/text.h"
#include "civ3/game/clamp.h"
#include "civ3/engine/snippets.h"
#include "civ3/engine/text.h"
#include "civ3/engine/dataio.h"
#include "civ3/engine/window.h"
#include "civ3/globals.h"
#include "civ3/crt/runtime.h"
#include "civ3/net/multiplayer.h"
#include "civ3/game/game.h"
#include "civ3/game/biq/government.h"
#include "civ3/game/map_queries.h"
#include "civ3/game/dates.h"
#include "civ3/game/interface.h"
#include "civ3/source_literals.h"
#include "civ3/exe_names.h"
#include "platform/input.h"
#include "civ3/crt/strings.h"
#include "civ3/game/biq/civilization.h"
#include "civ3/game/biq/era.h"
#include "civ3/game/biq/tech.h"
#include "civ3/game/biq/game_rules.h"
#include "civ3/game/biq/leader.h"
#include "civ3/game/espionage.h"
#include "civ3/game/labels.h"
#include "civ3/game/map.h"
#include "civ3/net/mp_player.h"
#include "civ3/game/new_game.h"
#include "civ3/game/player.h"
#include "civ3/game/save.h"
#include "civ3/game/scenario.h"
#include "civ3/game/state.h"

#include <charconv>
#include <cstring>

namespace {
namespace source_literals {

CIV3_STRING(str_dawn_of_man, "DAWN_OF_MAN");
CIV3_STRING(str_dawn_of_man_bare, "DAWN_OF_MAN_BARE");
CIV3_STRING(str_dawn_of_man_no_bonus, "DAWN_OF_MAN_NO_BONUS");
CIV3_STRING(str_dawn_of_man_no_techs, "DAWN_OF_MAN_NO_TECHS");
CIV3_STRING(str_dawn_of_scenario, "DAWN_OF_SCENARIO");
CIV3_STRING(str_gcon_strengths, "GCON_Strengths");

} // namespace source_literals
} // namespace

namespace {
using civ3::Game;
using civ3::Map;
using civ3::Player;
using civ3::Scenario;
using civ3::Tile;
namespace biq = civ3::biq;

// A bit by a shift of its index's low five bits, as `shl r, cl`.

constexpr platform::input::SystemCursor idc_wait = platform::input::SystemCursor::wait;
// The save format a new game is written in (0x00593f00).
constexpr int32_t current_save_major = 0x18, current_save_minor = 0xa;

// The text labels of the progress dialog's steps.
namespace labels = civ3::labels;
constexpr uint32_t label_starting = labels::initializing_game, label_clearing = labels::initializing_players;
constexpr uint32_t label_players = labels::customizing_players, label_civilizations = labels::configuring_barbarians;
constexpr uint32_t label_placing = labels::configuring_human, label_player = labels::configuring_ai;
constexpr uint32_t label_relations = labels::assigning_colors;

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

biq::Civilization* race(civ3::GameState& rules_state, int32_t index) { return &rules_state.scenario.civilizations[index]; }
// A LEAD record by a player's slot, the barbarians' slot 0 giving the one
// before the array, as the original indexes it.
biq::Leader* leader_of(civ3::GameState& rules_state, int32_t slot) { return &rules_state.scenario.leaders[slot - 1]; }
// The same by a player's id: one less where it is not below 0.
biq::Leader* leader_by_id(civ3::GameState& rules_state, int32_t id) {
	return &rules_state.scenario.leaders[id >= 0 ? id - 1 : id];
}
bool scenario_players(Scenario* s) { return s->leader_count > 0 && s->first_human_player > -1; }

// The civilization a player of the game was given (`civs`), for the
// players other than the barbarians and the screen player, in their order.
int32_t& civ_of(int32_t* civs, int32_t i, int32_t screen) {
	return civs[static_cast<int32_t>(static_cast<uint32_t>(i) - 1 - (i >= screen ? 1u : 0u))];
}

bool seafaring(civ3::GameState& rules_state, int32_t civ) {
	return static_cast<uint8_t>(race(rules_state, civ)->has_trait(static_cast<int32_t>(biq::Civilization::seafaring))) != 0;
}
bool playable(civ3::GameState& rules_state, int32_t civ) {
	return static_cast<uint32_t>(rules_state.scenario.game_setup.is_playable(civ)) != 0;
}
bool in_play(civ3::GameState& rules_state, int32_t civ) { return race(rules_state, civ)->in_play(rules_state) != 0; }
int16_t landmass_at(Tile* t) { return static_cast<int16_t>(t->get_landmass()); }

// The progress dialog's step with the text of a label (cleared, then the
// label appended, as the original's strcat).
char* label_text(civ3::GameState& rules_state, uint32_t label) {
	civ3::temp_str()[0] = 0;
	const char* const text = rules_state.text_labels[label / sizeof(uint32_t)];
	char* const value = civ3::the_text_buffer().check_ptr(text);
	civ3::temp_str().assign(value);
	return civ3::temp_str().ptr();
}
void log_progress(uint32_t flag, const char* text) {
	civ3::game::the_interface().progress(flag, text);
}
void log_label(civ3::GameState& rules_state, uint32_t label, uint32_t flag = 1) { log_progress(flag, label_text(rules_state, label)); }
// A player's step: the label, the image's " ", its number, the image's
// "...".
void log_player(civ3::GameState& rules_state, int32_t i) {
	label_text(rules_state, label_player);
	char number[16] = {};
	std::to_chars(number, number + sizeof number - 1, i);
	civ3::temp_str().append(::civ3::source_literals::str_space.get());
	civ3::temp_str().append(number);
	civ3::temp_str().append(::civ3::source_literals::str_ellipsis.get());
	log_progress(1, civ3::temp_str().ptr());
}

void start(civ3::GameState& rules_state, int32_t i, int32_t civ) { civ3::player(rules_state, i)->start(rules_state, civ); }
void error() { civ3::game::the_interface().error(::civ3::source_literals::str_start_loc_error.ptr(), 1); }

// A civilization by a draw of the C runtime's rand: the offset of the
// first one looked at, of the RACE count less one (none for a count of 1
// in its low word, without a draw).
int32_t draw(int32_t civ_count) {
	const uint32_t n = static_cast<uint32_t>(civ_count - 1) & 0xffff;
	if (n == 0) return 0;
	const int32_t r = static_cast<int32_t>(civ3::crt::rand());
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
// group of the RACE array's record before the first (reading stale heap
// memory): in random-map games that yields no group, the same, and in a
// scenario it can be the American group, which brings in the Americas'
// civilizations. The network
// game's start (0x005a1b20) compares the civilizations chosen in its lobby,
// as the option was meant to.
int32_t random_civ(civ3::GameState& rules_state, int32_t i, int32_t count, const uint8_t (&placed)[32]) {
	Scenario* s = &rules_state.scenario;
	Map* map = &rules_state.scenario.map;
	if (rules_state.game.flags & culture_neighbours) {
		const int32_t r = draw(s->civilization_count);
		for (int32_t t = 1; t < s->civilization_count; ++t) {
			const int32_t civ = (r + t) % (s->civilization_count - 1) + 1;
			if (!playable(rules_state, civ) || in_play(rules_state, civ) || count < 1) continue;
			for (int32_t k = 1; k <= count; ++k) {
				if (k == i || !placed[k]) continue;
				const int32_t other = civ3::player(rules_state, k)->race;
				if (other < 0 || race(rules_state, other)->culture_group != race(rules_state, civ)->culture_group) continue;
				Tile* here = map->tile(rules_state, map->start_locations[i]);
				Tile* there = map->tile(rules_state, map->start_locations[k]);
				if (landmass_at(there) == landmass_at(here)) return civ;
			}
		}
	}
	const int32_t r = draw(s->civilization_count);
	for (int32_t t = 1; t < s->civilization_count; ++t) {
		const int32_t civ = (t + r) % (s->civilization_count - 1) + 1;
		if (playable(rules_state, civ) && !in_play(rules_state, civ)) return civ;
	}
	return -1;
}

void copy_leader(civ3::GameState& rules_state, civ3::CustomLeader* leader, int32_t slot) {
	std::memmove(civ3::raw_bytes(civ3::player(rules_state, slot)->custom_leader_name.ptr()), civ3::raw_bytes(leader), sizeof(civ3::CustomLeader));
}

// A hotseat player's custom leader from its network record: the name, and
// the other texts and the gender where they are set.
void copy_mp_leader(civ3::GameState& rules_state, int32_t i) {
	Player* p = civ3::player(rules_state, i);
	civ3::mp_player::Record* record = civ3::mp_player::record(static_cast<uint32_t>(i));
	using CustomText = civ3::Player::CustomText;
	const auto copy = [&](CustomText to, std::string_view from) { p->copy_custom_text(to, from); };
	copy(CustomText::leader_name, record->name);
	if (record->adjective[0]) copy(CustomText::adjective, record->adjective);
	if (record->formal_name[0]) copy(CustomText::formal_name, record->formal_name);
	if (const int32_t gender = record->gender) p->custom_gender = gender;
	if (record->noun[0]) copy(CustomText::noun, record->noun);
	if (record->title[0]) copy(CustomText::leader_title, record->title);
}

// A seafaring player's start location swapped with the first coastal one
// of the slots 1 to `last` not yet taken, where its own is not coastal.
void move_to_coast(int32_t& at, int32_t i, int32_t last, int32_t (&coastal)[32], Map* map) {
	if (coastal[i] == 1) {
		coastal[i] = 0;
		return;
	}
	for (int32_t k = 1; k <= last; ++k) {
		if (coastal[k] != 1) continue;
		const int32_t mine = at;
		at = map->start_locations[k];
		map->start_locations[k] = mine;
		coastal[k] = 0;
		return;
	}
}

// The players' colours (Player::colour): a scenario's LEAD record's
// where it has custom civilization data, then each civilization's default
// colour, its unique one where that is taken, or the default's taker moved
// to its own unique colour, then the first free one.
void choose_colours(civ3::GameState& rules_state, int32_t count) {
	Scenario* s = &rules_state.scenario;
	uint32_t used = 0, fixed = 0, clash = 0, unresolved = 0;
	if (scenario_players(s) && count >= 0) {
		for (int32_t i = 1; i <= count; ++i) {
			biq::Leader* r = leader_of(rules_state, i);
			if (r->custom_civ_data == 0) continue;
			const int32_t colour = r->color;
			if (used & civ3::bit(colour)) continue;
			civ3::player(rules_state, i)->colour = colour;
			fixed |= civ3::bit(i);
			used |= civ3::bit(colour);
		}
	}
	for (int32_t i = 0; i <= count; ++i) {
		if (fixed & civ3::bit(i)) continue;
		const int32_t colour = race(rules_state, civ3::player(rules_state, i)->race)->default_colour;
		if (used & civ3::bit(colour)) {
			clash |= civ3::bit(i);
		} else {
			used |= civ3::bit(colour);
			civ3::player(rules_state, i)->colour = colour;
		}
	}
	if (clash) {
		for (int32_t i = 0; i <= count; ++i) {
			if (!(clash & civ3::bit(i))) continue;
			Player* p = civ3::player(rules_state, i);
			biq::Civilization* own = race(rules_state, p->race);
			const int32_t unique = own->unique_colour;
			if (!(used & civ3::bit(unique))) {
				p->colour = unique;
				used |= civ3::bit(race(rules_state, p->race)->unique_colour);
				continue;
			}
			// The player that took its default colour, or itself.
			int32_t j = 0;
			while (j < i && ((clash & civ3::bit(j)) || civ3::player(rules_state, j)->colour != own->default_colour)) ++j;
			Player* q = civ3::player(rules_state, j);
			if ((used & civ3::bit(race(rules_state, q->race)->unique_colour)) || (fixed & civ3::bit(j))) {
				unresolved |= civ3::bit(i);
				continue;
			}
			p->colour = unique;
			q->colour = race(rules_state, q->race)->unique_colour;
			used |= civ3::bit(race(rules_state, q->race)->unique_colour);
		}
	}
	if (!unresolved) return;
	for (int32_t i = 0; i <= count; ++i) {
		if (!(unresolved & civ3::bit(i))) continue;
		for (int32_t colour = 0; colour < 32; ++colour) {
			if (used & civ3::bit(colour)) continue;
			unresolved &= ~civ3::bit(i);
			civ3::player(rules_state, i)->colour = colour;
			used |= civ3::bit(colour);
			break;
		}
	}
}

// The scenario's alliances: players of one alliance allied, those of two
// alliances at war at war with each other, their deals cancelled.
void set_alliances(civ3::GameState& rules_state, int32_t count) {
	biq::GameSetup* setup = &rules_state.scenario.game_setup;
	for (int32_t o = 0; o <= count; ++o) {
		if (setup->playable_civ_count <= 0) break;
		Player* p = civ3::player(rules_state, o);
		const int32_t a = setup->civ_alliance(p->race);
		if (a == 0) continue;
		for (int32_t k = 0; k <= count; ++k) {
			if (k == o) continue;
			const int32_t b = setup->civ_alliance(civ3::player(rules_state, k)->race);
			if (a == b) {
				p->treaties[k] |= treaty_alliance;
				p->contact[k] |= contact_allied;
				continue;
			}
			if (setup->alliance_wars[a][b] == 0) continue;
			// Its first relation with the other, of the 19 a player has.
			++p->relations[k][0];
			p->at_war[k] = 1;
			p->contact[k] |= contact_met;
			p->unknown_bb0[k] = alliance_war_bb0;
			p->lists[k].clear();
			p->unknown_cb0[k] += alliance_war_weariness;
		}
	}
}

// The embassies of the scenario's players whose LEAD records start with
// them, with each other. The barbarians' record is the one before the
// array, as the original reads it.
void set_embassies(civ3::GameState& rules_state, int32_t count) {
	Scenario* s = &rules_state.scenario;
	biq::GameSetup* setup = &rules_state.scenario.game_setup;
	if (!scenario_players(s) || count < 0) return;
	for (int32_t o = 0; o <= count; ++o) {
		if (setup->playable_civ_count <= 0) break;
		Player* p = civ3::player(rules_state, o);
		if (!leader_by_id(rules_state, p->id)->start_embassies) continue;
		for (int32_t k = 0; k <= count; ++k) {
			if (k == o) continue;
			Player* q = civ3::player(rules_state, k);
			if (!leader_by_id(rules_state, q->id)->start_embassies) continue;
			q->contact[o] |= contact_met;
			q->establish_embassy(rules_state, o);
			p->establish_embassy(rules_state, k);
		}
	}
}

} // namespace

namespace civ3::game {

void start_players(civ3::GameState& rules_state, int32_t count, int32_t* civs, int32_t screen_civ, by_value<CustomLeader> leader, bool hotseat) {
	Scenario* s = &rules_state.scenario;
	Game* game = &rules_state.game;
	Map* map = &rules_state.scenario.map;
	const platform::input::SystemCursor saved = platform::input::cursor();
	platform::input::set_cursor(idc_wait);
	rules_state.save_major = current_save_major;
	rules_state.save_minor = current_save_minor;
	const bool started = !civ3::game::the_interface().busy();
	if (started) civ3::game::the_interface().progress_begin(static_cast<uint32_t>(count + 5));
	log_label(rules_state, label_starting, 0);

	if (count > s->civilization_count - 1) count = s->civilization_count - 1;
	if (count + 1 > 32) count = 31;
	if (hotseat && count > 8) count = 8;

	reset(rules_state);
	save::remove_autosaves(rules_state);
	log_label(rules_state, label_clearing);
	for (int32_t i = 0; i < int32_t{Player::count}; ++i) start(rules_state, i, -1);
	log_label(rules_state, label_players);
	if (!hotseat) copy_leader(rules_state, &leader.in, civ3::game::the_interface().screen_player());
	// A scenario's players with custom civilization data take their LEAD
	// record's leader name (its whole string, which may run past the
	// field), and gender where the name is set.
	if (scenario_players(s) && !hotseat && count >= 0) {
		for (int32_t i = 1; i <= count; ++i) {
			if (i == civ3::game::the_interface().screen_player()) continue;
			biq::Leader* r = leader_of(rules_state, i);
			if (r->custom_civ_data == 0) continue;
			Player* p = civ3::player(rules_state, i);
			p->copy_custom_text(civ3::Player::CustomText::leader_name, r->name);
			if (p->custom_leader_name[0]) p->custom_gender = r->gender;
		}
	}
	game->is_offline_mp = hotseat ? 1 : 0;
	if (!hotseat) game->is_pbem = 0;
	log_label(rules_state, label_civilizations);
	game->player_bits |= 1;
	game->races |= 1;
	start(rules_state, 0, 0);

	// Which players of the game have a start location and a civilization.
	uint8_t placed[32] = {};
	const auto start_at = [&](int32_t i) -> int32_t& { return map->start_locations[i]; };
	if (hotseat) {
		// The people first (the last of them is the screen player), then
		// the AIs of a chosen civilization, then those of a random one.
		for (int32_t i = 1; i <= count; ++i) {
			if (!mp_player::record(static_cast<uint32_t>(i))->human()) continue;
			civ3::game::the_interface().set_screen_player(i);
			if (start_at(i) < 0) {
				error();
				continue;
			}
			const int32_t civ = mp_player::record(static_cast<uint32_t>(i))->civ;
			if (civ == -1) continue;
			game->human_players |= civ3::bit(i);
			placed[i] = 1;
			game->races |= civ3::bit(civ);
			copy_mp_leader(rules_state, i);
		}
		for (int32_t i = 1; i <= count; ++i) {
			const int32_t civ = mp_player::record(static_cast<uint32_t>(i))->civ;
			if (mp_player::record(static_cast<uint32_t>(i))->kind != mp_player::ai || placed[i] || start_at(i) < 0 || civ == s->civilization_count) continue;
			placed[i] = 1;
			game->races |= civ3::bit(civ);
		}
		for (int32_t i = 1; i <= count; ++i) {
			if (mp_player::record(static_cast<uint32_t>(i))->kind != mp_player::ai || placed[i] || start_at(i) < 0) continue;
			if (mp_player::record(static_cast<uint32_t>(i))->civ != s->civilization_count) continue;
			const int32_t civ = random_civ(rules_state, i, count, placed);
			mp_player::record(static_cast<uint32_t>(i))->civ = civ;
			if (civ == -1) continue;
			game->races |= civ3::bit(civ);
			placed[i] = 1;
		}
	} else {
		// The screen player is the scenario's first person, else player 1.
		civ3::game::the_interface().set_screen_player(scenario_players(s) ? s->first_human_player + 1 : 1);
		const int32_t screen = civ3::game::the_interface().screen_player();
		if (start_at(screen) < 0) {
			error();
		} else if (screen_civ != -1) {
			placed[screen] = 1;
			game->human_players |= civ3::bit(screen);
			game->races |= civ3::bit(screen_civ);
			copy_leader(rules_state, &leader.in, screen);
		}
		for (int32_t i = 1; i <= count; ++i) {
			if (i == civ3::game::the_interface().screen_player() || placed[i] || start_at(i) < 0) continue;
			const int32_t civ = civ_of(civs, i, civ3::game::the_interface().screen_player());
			if (civ == s->civilization_count) continue;
			placed[i] = 1;
			game->races |= civ3::bit(civ);
		}
		for (int32_t i = 1; i <= count; ++i) {
			if (i == civ3::game::the_interface().screen_player() || placed[i] || start_at(i) < 0) continue;
			int32_t& slot = civ_of(civs, i, civ3::game::the_interface().screen_player());
			if (slot != s->civilization_count) continue;
			const int32_t civ = random_civ(rules_state, i, count, placed);
			slot = civ;
			if (civ == -1) continue;
			game->races |= civ3::bit(civ);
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
		const int32_t half = map->width >> 1;
		if (half == 0) divide_error("game_start_players");
		const int32_t index = static_cast<int32_t>(static_cast<uint32_t>(at) & 0xffff);
		const int32_t y = index / half, x = (y & 1) + (index % half) * 2;
		const int32_t sea = static_cast<int32_t>(
			static_cast<uint32_t>(map->largest_adjacent_sea(static_cast<int32_t>(static_cast<uint32_t>(x) & 0xffff), static_cast<int32_t>(static_cast<uint32_t>(y) & 0xffff))));
		if (sea != -1 && map->continents[sea].tile_count > coastal_sea) coastal[k] = 1;
	}
	if (s->start_location_count == 0) {
		if (!hotseat) {
			for (int32_t i = 1; i <= count; ++i) {
				const int32_t screen = civ3::game::the_interface().screen_player();
				const int32_t civ = i == screen ? screen_civ : civ_of(civs, i, screen);
				if (civ < 0 || civ >= s->civilization_count || !seafaring(rules_state, civ)) continue;
				if (start_at(i) < 0) continue;
				move_to_coast(start_at(i), i, count, coastal, map);
			}
		} else {
			// The people keep a coastal start location of their own; then
			// everyone's is swapped for one of the first eight slots'.
			for (int32_t i = 0; i <= count; ++i) {
				if (!mp_player::record(static_cast<uint32_t>(i))->human()) continue;
				const int32_t civ = mp_player::record(static_cast<uint32_t>(i))->civ;
				if (civ == 0 || civ == -1 || !seafaring(rules_state, civ)) continue;
				if (start_at(i) >= 0 && coastal[i] == 1) coastal[i] = 0;
			}
			for (int32_t i = 0; i <= count; ++i) {
				const int32_t kind = mp_player::record(static_cast<uint32_t>(i))->kind;
				if (kind != mp_player::remote && kind != mp_player::person && kind != mp_player::ai) continue;
				const int32_t civ = mp_player::record(static_cast<uint32_t>(i))->civ;
				if (civ == 0 || civ == -1 || !seafaring(rules_state, civ)) continue;
				if (start_at(i) < 0) continue;
				move_to_coast(start_at(i), i, 8, coastal, map);
			}
		}
	}

	// Each player started at its place: the screen player first (in a
	// hotseat game the people), then the others.
	log_label(rules_state, label_placing);
	if (hotseat) {
		for (int32_t i = 0; i <= count; ++i) {
			if (!mp_player::record(static_cast<uint32_t>(i))->human()) continue;
			civ3::game::the_interface().set_screen_player(i);
			if (start_at(i) < 0 || mp_player::record(static_cast<uint32_t>(i))->civ == -1) continue;
			game->player_bits |= civ3::bit(i);
			start(rules_state, i, mp_player::record(static_cast<uint32_t>(i))->civ);
		}
		for (int32_t i = 1; i <= count; ++i) {
			if (mp_player::record(static_cast<uint32_t>(i))->kind != mp_player::ai || !placed[i] || start_at(i) < 0) continue;
			if (mp_player::record(static_cast<uint32_t>(i))->civ == s->civilization_count) continue;
			log_player(rules_state, i);
			game->player_bits |= civ3::bit(i);
			start(rules_state, i, mp_player::record(static_cast<uint32_t>(i))->civ);
		}
	} else {
		const int32_t screen = civ3::game::the_interface().screen_player();
		if (start_at(screen) >= 0 && screen_civ != -1) {
			game->player_bits |= civ3::bit(screen);
			start(rules_state, screen, screen_civ);
		}
		for (int32_t i = 1; i <= count; ++i) {
			if (i == civ3::game::the_interface().screen_player() || !placed[i] || start_at(i) < 0) continue;
			if (civ_of(civs, i, civ3::game::the_interface().screen_player()) == s->civilization_count) continue;
			log_player(rules_state, i);
			game->player_bits |= civ3::bit(i);
			start(rules_state, i, civ_of(civs, i, civ3::game::the_interface().screen_player()));
		}
	}
	game->last_player = static_cast<int32_t>(count_bits(game->player_bits)) - 1;
	log_label(rules_state, label_relations);
	choose_colours(rules_state, count);
	set_alliances(rules_state, count);
	set_embassies(rules_state, count);
	log_progress(1, 0);

	if (started) civ3::game::the_interface().end_busy();
	platform::input::set_cursor(saved);
}

} // namespace civ3::game

namespace {

// The Dawn of Man popup's frame: its depth (0xac, then 0x10 more of its
// four saved registers) and its one local whose address goes to a callee,
// at the same place: the date of its title and, before it, _itoa's buffer
// of a link's number.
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

// A list's separator after an item, `left` the items still to come: " and "
// before the last, ", " before the others.
void separate(civ3::GameState& rules_state, int32_t left) {
	if (left == 1) {
		civ3::temp_append(::civ3::source_literals::str_space.ptr());
		civ3::temp_append(civ3::the_text_buffer().check_ptr(rules_state.text_labels[label_and / sizeof(uint32_t)]));
		civ3::temp_append(::civ3::source_literals::str_space.ptr());
	} else if (left != 0) {
		civ3::temp_append(::civ3::source_literals::str_comma_space.ptr());
	}
}

void param(uint32_t k, const char* text) {
	civ3::engine::text_param_string(k, text, static_cast<int32_t>(none), static_cast<int32_t>(none));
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
void civ3::game::game_start_single(civ3::GameState& rules_state) {
	civ3::FixedString<sizeof(civ3::Date)> digits_storage{};
	civ3::game::Popup popup(civ3::game::PopupKind::shared);
	Game* game = &rules_state.game;
	if (static_cast<int32_t>(game->human_players) <= 0) return;
	const int32_t sp = civ3::game::the_interface().screen_player();
	Player* p = civ3::player(rules_state, sp);
	civ3::temp_str()[0] = 0;
	civ3::game::date_append_text(rules_state);
	param(param_date, civ3::temp_str().ptr());
	param(param_leader, p->leader_name(rules_state));
	{
		const uint32_t government = static_cast<uint32_t>(p->government);
		const uint32_t gender = static_cast<uint32_t>(p->leader_gender(rules_state));
		param(param_title, civ3::biq::government::leader_title(rules_state, &rules_state.leader_titles, static_cast<int32_t>(government), static_cast<int32_t>(gender)));
	}
	param(param_researcher, rules_state.scenario.researcher_name(static_cast<uint32_t>(p->era)));
	biq::Civilization* civ = race(rules_state, p->race);
	const auto has_trait = [&](int32_t t) { return static_cast<uint8_t>(civ->has_trait(t)) != 0; };
	int32_t traits = 0;
	for (int32_t t = 0; t < 8; ++t)
		if (has_trait(t)) ++traits;
	civ3::temp_str()[0] = 0;
	bool any_trait = false;
	for (int32_t t = 0; t < 8 && traits != 0; ++t) {
		if (!has_trait(t)) continue;
		civ3::temp_append(::civ3::source_literals::str_link_open.ptr());
		any_trait = true;
		rules_state.scenario.flavors->Flavors::append_trait_name(rules_state, t);
		civ3::temp_append(::civ3::source_literals::str_link_equals.ptr());
		civ3::temp_append(::source_literals::str_gcon_strengths.ptr());
		civ3::temp_append(::civ3::source_literals::str_link_close.ptr());
		separate(rules_state, --traits);
	}
	if (any_trait) param(param_traits, civ3::temp_str().ptr());

	// The leader's slot: its index less one, as the scenario's LEAD records
	// count the barbarians' out.
	civ3::Scenario* s = &rules_state.scenario;
	const int32_t slot = sp >= 0 ? sp - 1 : sp;
	const auto own_techs = [&] { return scenario_players(s) && s->leaders[slot].custom_civ_data != 0; };
	const int32_t free_techs = own_techs() ? int32_t{s->leaders[slot].start_tech_count} : default_free_techs;
	const auto free_tech = [&](int32_t k) -> int32_t {
		if (own_techs()) return s->leaders[slot].start_techs[k];
		return static_cast<int32_t>(civ->get_free_tech(k));
	};
	int32_t listed = 0;
	for (int32_t k = 0; k < free_techs; ++k)
		if (free_tech(k) > -1) ++listed;
	if (listed >= most_listed) listed = most_listed;
	civ3::temp_str()[0] = 0;
	bool any_tech = false;
	struct Kept {
		int32_t tech, cost;
	} kept[most_listed];
	for (auto& e : kept) e = {-1, 0};
	for (int32_t k = 0; k < free_techs; ++k) {
		const int32_t tech = free_tech(k);
		if (tech <= -1) continue;
		const int32_t cost = p->tech_cost(rules_state, tech, true);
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
	char* const digits = digits_storage.ptr();
	for (int32_t k = 0; k < most_listed && listed > 0; ++k) {
		const int32_t tech = kept[k].tech;
		if (tech == -1) continue;
		civ3::temp_append(::civ3::source_literals::str_link_open.ptr());
		any_tech = true;
		civ3::temp_append(rules_state.scenario.techs[tech].name.ptr());
		civ3::temp_append(::civ3::source_literals::str_link_equals.ptr());
		civ3::crt::write_decimal(static_cast<char*>(digits), civ3::game::the_interface().civilopedia_link(tech, 6));
		civ3::temp_append(digits);
		civ3::temp_append(::civ3::source_literals::str_link_close.ptr());
		separate(rules_state, --listed);
	}
	if (any_tech) param(param_techs, civ3::temp_str().ptr());

	const bool scenario_intro = rules_state.scenario.game_setup.unknown_1a72 != 0;
	const char* key;
	if (scenario_intro) {
		param(param_adjective, civ->get_adjective());
		param(param_researcher, civ->get_noun());
		key = ::source_literals::str_dawn_of_scenario.ptr();
	} else if (!any_tech) {
		key = any_trait ? ::source_literals::str_dawn_of_man_no_techs.ptr() : ::source_literals::str_dawn_of_man_bare.ptr();
	} else {
		key = any_trait ? ::source_literals::str_dawn_of_man.ptr() : ::source_literals::str_dawn_of_man_no_bonus.ptr();
	}
	const uint32_t flags = static_cast<uint8_t>(civ3::net::is_multiplayer()) ? 0x4000u : 0u;
	popup.text(key, static_cast<int32_t>(none), nullptr, flags);
	if (scenario_intro) {
		popup.title(rules_state.scenario.version.title.ptr());
	} else {
		civ3::Date date_storage(rules_state);
		civ3::Date* date = &date_storage;
		date->set_turn(rules_state, game->turn);
		if (date->unit != 0 || date->year == 0 || date->year != first_year) {
			biq::Era* era = &rules_state.scenario.eras[p->era];
			popup.title(era->name.ptr());
		}
	}
	popup.show();
}
// The save format set to the current one, which a new game is written in
// (start_players inlines it).
void civ3::game::save_version_reset(civ3::GameState& rules_state) {
	rules_state.save_major = current_save_major;
	rules_state.save_minor = current_save_minor;
	return;
}
// append_trait_name(trait): the trait's name (its label, through the text
// buffer's check) appended to the temporary string. Its callers' ecx is
// the scenario's flavours, which it does not read.
void civ3::biq::Flavors::append_trait_name(civ3::GameState& rules_state, int32_t trait) {
	const uint32_t label = civ3::labels::traits / sizeof(uint32_t) + static_cast<uint32_t>(trait);
	civ3::temp_append(civ3::the_text_buffer().check_ptr(rules_state.text_labels[static_cast<int32_t>(label)]));
}
