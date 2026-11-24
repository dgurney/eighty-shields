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
#include "civ3/guest/bytes.h"
#include "civ3/game/native/count_bits.h"
#include "civ3/ui/native/popup_setters.h"
#include "civ3/engine/native/snippets.h"
#include "civ3/engine/native/text_fields.h"
#include "civ3/engine/native/dataio.h"
#include "civ3/engine/native/form.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/native/error_message.h"
#include "civ3/guest/frame.h"
#include "civ3/crt/runtime.h"
#include "civ3/net/multiplayer.h"
#include "civ3/game/native/game_start.h"
#include "civ3/game/biq/government.h"
#include "civ3/game/map_queries.h"
#include "civ3/game/native/dates.h"
#include "civ3/ui/civilopedia.h"
#include "civ3/ui/main_screen.h"
#include "civ3/source_literals.h"
#include "civ3/guest/override.h"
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
#include "civ3/ui/popup.h"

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

using civ3::Bytes;
using civ3::Field;
using civ3::Local;
using civ3::Game;
using civ3::Map;
using civ3::Player;
using civ3::Scenario;
using civ3::Tile;
using civ3::gaddr;
using rc::Cpu;
namespace biq = civ3::biq;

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

Player player_at(const Cpu& c, int32_t i) { return civ3::player(c, u32(i)); }
Field<int32_t> screen_player(const Cpu& c) { return civ3::the_main_screen(c).screen_player(); }
biq::Civilization race(const Cpu& c, int32_t index) { return civ3::the_scenario(c).civilizations()[u32(index)]; }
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
Local<int32_t> civ_of(const Cpu& c, gaddr<int32_t> civs, int32_t i, int32_t screen) {
	const uint32_t at = (u32(i) - 1 - (i >= screen ? 1u : 0u)) * sizeof(int32_t);
	return Bytes(c, civs).at<int32_t>(at);
}

bool seafaring(Cpu& c, int32_t civ) {
	return static_cast<uint8_t>(race(c, civ).has_trait_at(c, depth, static_cast<int32_t>(biq::Civilization::seafaring))) != 0;
}
bool playable(Cpu& c, int32_t civ) {
	return static_cast<uint32_t>(civ3::direct_at<civ3::biq::game_setup::is_playable>(c, depth,
		civ3::the_scenario(c).game_setup(), civ)) != 0;
}
bool in_play(Cpu& c, int32_t civ) { return civ3::direct_at<civ3::biq::civilization::in_play>(c, depth,
	race(c, civ)) != 0; }
int16_t landmass_at(Cpu& c, Tile t) { return static_cast<int16_t>(::civ3::Tile(c, t.addr).get_landmass_at(c, depth)); }

// The progress dialog's step with the text of a label (cleared, then the
// label appended, as the original's strcat).
uint32_t label_text(Cpu& c, uint32_t label) {
	civ3::temp_str(c).bytes()[0] = 0;
	const uint32_t text = civ3::text_labels(c)[label / sizeof(uint32_t)].get();
	const gaddr<char> value = civ3::direct_at<civ3::engine::text_buffer_check_ptr>(c, depth,
		civ3::the_text_buffer(c), text);
	Bytes(c, civ3::temp_str(c).addr).strcpy(Bytes(c, value));
	return civ3::temp_str(c).addr;
}
void log_progress(Cpu& c, uint32_t flag, uint32_t text) {
	civ3::direct_at<civ3::ui::message_log_progress>(c, depth, civ3::the_main_gui(c), flag, text);
}
void log_label(Cpu& c, uint32_t label, uint32_t flag = 1) { log_progress(c, flag, label_text(c, label)); }
// A player's step: the label, the image's " ", its number, the image's
// "...".
void log_player(Cpu& c, int32_t i) {
	label_text(c, label_player);
	const Bytes out(c, civ3::temp_str(c).addr);
	char number[16] = {};
	std::to_chars(number, number + sizeof number - 1, i);
	out.strcat(::civ3::source_literals::str_space.get());
	out.strcat(number);
	out.strcat(::civ3::source_literals::str_ellipsis.get());
	log_progress(c, 1, out.addr);
}

void start(Cpu& c, int32_t i, int32_t civ) { civ3::direct_at<civ3::players::start>(c, depth, player_at(c, i), civ); }
void error(Cpu& c) { civ3::direct_at<civ3::ui::error_message>(c, depth,
	::civ3::source_literals::str_start_loc_error.ptr().addr, 1); }

// A civilization by a draw of the C runtime's rand: the offset of the
// first one looked at, of the RACE count less one (none for a count of 1
// in its low word, without a draw).
int32_t draw(Cpu& c, int32_t civ_count) {
	const uint32_t n = u32(civ_count - 1) & 0xffff;
	if (n == 0) return 0;
	const int32_t r = static_cast<int32_t>(civ3::direct_at<civ3::crt::rand>(c, depth));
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
	Bytes(c, player_at(c, slot).custom_leader_name().addr).copy(Bytes(c, leader.addr), sizeof(civ3::CustomLeaderLayout));
}

// A hotseat player's custom leader from its network record: the name, and
// the other texts and the gender where they are set.
void copy_mp_leader(Cpu& c, int32_t i) {
	const Player p = player_at(c, i);
	const civ3::mp_player::Record record = civ3::mp_player::record(c, u32(i));
	const auto copy = [&](uint32_t to, uint32_t from) { Bytes(c, to).strcpy(Bytes(c, from)); };
	copy(p.custom_leader_name().addr, record.name().addr);
	if (record.adjective().bytes()[0]) copy(p.custom_adjective().addr, record.adjective().addr);
	if (record.formal_name().bytes()[0]) copy(p.custom_formal_name().addr, record.formal_name().addr);
	if (const int32_t gender = record.gender()) p.custom_gender() = gender;
	if (record.noun().bytes()[0]) copy(p.custom_noun().addr, record.noun().addr);
	if (record.title().bytes()[0]) copy(p.custom_leader_title().addr, record.title().addr);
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
	const biq::GameSetup setup = civ3::the_scenario(c).game_setup();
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
			if (setup.alliance_wars()[u32(a)][u32(b)] == 0) continue;
			// Its first relation with the other, of the 19 a player has.
			++p.relations()[u32(k)][0];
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
	const biq::GameSetup setup = civ3::the_scenario(c).game_setup();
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
	const bool started = civ3::the_main_screen(c).cursor_busy_flag() == 0;
	if (started) civ3::direct_at<civ3::ui::message_log_begin_progress>(c, depth,
		civ3::the_main_gui(c), u32(plus(count, 5)), 1, 0);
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
			Bytes(c, p.custom_leader_name().addr).strcpy(Bytes(c, r.name().addr));
			if (p.custom_leader_name().bytes()[0].get()) p.custom_gender() = r.gender().get();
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
			if (!mp_player::record(c, u32(i)).human()) continue;
			screen_player(c) = i;
			if (start_at(i) < 0) {
				error(c);
				continue;
			}
			const int32_t civ = mp_player::record(c, u32(i)).civ();
			if (civ == -1) continue;
			game.human_players() |= bit(i);
			placed[i] = 1;
			game.races() |= bit(civ);
			copy_mp_leader(c, i);
		}
		for (int32_t i = 1; i <= count; ++i) {
			const int32_t civ = mp_player::record(c, u32(i)).civ();
			if (mp_player::record(c, u32(i)).kind() != mp_player::ai || placed[i] || start_at(i) < 0 || civ == s.civilization_count()) continue;
			placed[i] = 1;
			game.races() |= bit(civ);
		}
		for (int32_t i = 1; i <= count; ++i) {
			if (mp_player::record(c, u32(i)).kind() != mp_player::ai || placed[i] || start_at(i) < 0) continue;
			if (mp_player::record(c, u32(i)).civ() != s.civilization_count()) continue;
			const int32_t civ = random_civ(c, i, count, placed);
			mp_player::record(c, u32(i)).civ() = civ;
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
			Local<int32_t> slot = civ_of(c, civs, i, screen_player(c));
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
			static_cast<uint32_t>(civ3::direct_at<civ3::map::largest_adjacent_sea>(c, depth, civ3::Map(c, map.addr),
				static_cast<int32_t>(u32(x) & 0xffff), static_cast<int32_t>(u32(y) & 0xffff))));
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
				if (!mp_player::record(c, u32(i)).human()) continue;
				const int32_t civ = mp_player::record(c, u32(i)).civ();
				if (civ == 0 || civ == -1 || !seafaring(c, civ)) continue;
				if (start_at(i) >= 0 && coastal[i] == 1) coastal[i] = 0;
			}
			for (int32_t i = 0; i <= count; ++i) {
				const int32_t kind = mp_player::record(c, u32(i)).kind();
				if (kind != mp_player::remote && kind != mp_player::person && kind != mp_player::ai) continue;
				const int32_t civ = mp_player::record(c, u32(i)).civ();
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
			if (!mp_player::record(c, u32(i)).human()) continue;
			screen_player(c) = i;
			if (start_at(i) < 0 || mp_player::record(c, u32(i)).civ() == -1) continue;
			game.player_bits() |= bit(i);
			start(c, i, mp_player::record(c, u32(i)).civ());
		}
		for (int32_t i = 1; i <= count; ++i) {
			if (mp_player::record(c, u32(i)).kind() != mp_player::ai || !placed[i] || start_at(i) < 0) continue;
			if (mp_player::record(c, u32(i)).civ() == s.civilization_count()) continue;
			log_player(c, i);
			game.player_bits() |= bit(i);
			start(c, i, mp_player::record(c, u32(i)).civ());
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
	game.last_player() = plus(static_cast<int32_t>(direct<count_bits>(c, game.player_bits().get())), -1);
	log_label(c, label_relations);
	choose_colours(c, count);
	set_alliances(c, count);
	set_embassies(c, count);
	log_progress(c, 1, 0);

	if (started) {
		Field<uint8_t> busy = civ3::the_main_screen(c).cursor_busy_flag();
		if (busy || civ3::direct_at<civ3::engine::window_shown>(c, depth, civ3::Form(c, civ3::the_main_screen(c).cursor_object().addr).window()) != 0) {
			civ3::platform_at<platform::input::set_cursor>(c, depth, civ3::the_main_screen(c).cursor_handle().get());
			busy = 0;
		}
		civ3::direct_at<civ3::engine::form_reset>(c, depth, civ3::Form(c, civ3::the_main_screen(c).cursor_object().addr));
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
	Bytes(c, civ3::temp_str(c).addr).strcat(Bytes(c, src));
}

// A list's separator after an item, `left` the items still to come: " and "
// before the last, ", " before the others.
void separate(Cpu& c, int32_t left) {
	if (left == 1) {
		append(c, ::civ3::source_literals::str_space.ptr().addr);
		append(c, civ3::direct_at<civ3::engine::text_buffer_check_ptr>(c, dawn_depth,
			civ3::the_text_buffer(c),
			civ3::text_labels(c)[label_and / sizeof(uint32_t)].get()).addr);
		append(c, ::civ3::source_literals::str_space.ptr().addr);
	} else if (left != 0) {
		append(c, ::civ3::source_literals::str_comma_space.ptr().addr);
	}
}

void param(Cpu& c, uint32_t depth, uint32_t k, uint32_t text) {
	civ3::direct_at<civ3::engine::text_param_string>(c, depth, k, text, static_cast<int32_t>(none),
		static_cast<int32_t>(none));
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
void civ3::game::game_start_single(rc::Cpu& c) {
	constexpr uint32_t depth = dawn_depth;
	const Popup popup = deref(c, direct_at<ui::get_popup_form>(c, 0xac));
	const Game game = civ3::the_game(c);
	if (static_cast<int32_t>(game.human_players().get()) <= 0) return;
	const int32_t sp = screen_player(c);
	const Player p = player_at(c, sp);
	civ3::temp_str(c).bytes()[0] = 0;
	civ3::direct_at<civ3::game::date_append_text>(c, depth);
	param(c, depth, param_date, civ3::temp_str(c).addr);
	param(c, depth, param_leader, civ3::direct_at<civ3::players::leader_name>(c, depth + 8, civ3::Player(c, p.addr)).addr);
	{
		const uint32_t government = u32(p.government());
		const uint32_t gender = static_cast<uint32_t>(civ3::direct_at<civ3::players::leader_gender>(c, depth + 8, civ3::Player(c, p.addr)));
		param(c, depth, param_title, civ3::direct_at<civ3::biq::government::leader_title>(c, depth + 8,
			biq::government::leader_title_receiver(c).addr, static_cast<int32_t>(government), static_cast<int32_t>(gender)).addr);
	}
	param(c, depth, param_researcher, civ3::direct_at<civ3::biq::researcher_name>(c, depth + 8,
		the_scenario(c), u32(p.era())).addr);
	const biq::Civilization civ = race(c, p.race());
	const auto has_trait = [&](int32_t t) { return static_cast<uint8_t>(::civ3::biq::Civilization(c, civ.addr).has_trait_at(c, depth, t)) != 0; };
	int32_t traits = 0;
	for (int32_t t = 0; t < 8; ++t)
		if (has_trait(t)) ++traits;
	civ3::temp_str(c).bytes()[0] = 0;
	bool any_trait = false;
	for (int32_t t = 0; t < 8 && traits != 0; ++t) {
		if (!has_trait(t)) continue;
		append(c, ::civ3::source_literals::str_link_open.ptr().addr);
		any_trait = true;
		civ3::direct_at<append_trait_name>(c, depth, *civ3::the_scenario(c).flavors(), t);
		append(c, ::civ3::source_literals::str_link_equals.ptr().addr);
		append(c, ::source_literals::str_gcon_strengths.ptr().addr);
		append(c, ::civ3::source_literals::str_link_close.ptr().addr);
		separate(c, --traits);
	}
	if (any_trait) param(c, depth, param_traits, civ3::temp_str(c).addr);

	// The leader's slot: its index less one, as the scenario's LEAD records
	// count the barbarians' out.
	const civ3::Scenario s = civ3::the_scenario(c);
	const int32_t slot = sp >= 0 ? sp - 1 : sp;
	const auto own_techs = [&] { return scenario_players(s) && s.leaders()[u32(slot)].custom_civ_data() != 0; };
	const int32_t free_techs = own_techs() ? int32_t{s.leaders()[u32(slot)].start_tech_count()} : default_free_techs;
	const auto free_tech = [&](int32_t k) -> int32_t {
		if (own_techs()) return s.leaders()[u32(slot)].start_techs()[u32(k)];
		return static_cast<int32_t>(::civ3::biq::Civilization(c, civ.addr).get_free_tech_at(c, depth, k));
	};
	int32_t listed = 0;
	for (int32_t k = 0; k < free_techs; ++k)
		if (free_tech(k) > -1) ++listed;
	if (listed >= most_listed) listed = most_listed;
	civ3::temp_str(c).bytes()[0] = 0;
	bool any_tech = false;
	struct Kept {
		int32_t tech, cost;
	} kept[most_listed];
	for (auto& e : kept) e = {-1, 0};
	for (int32_t k = 0; k < free_techs; ++k) {
		const int32_t tech = free_tech(k);
		if (tech <= -1) continue;
		const int32_t cost = civ3::direct_at<civ3::players::tech_cost>(c, depth,
			civ3::Player(c, p.addr), tech, true);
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
	const uint32_t digits = civ3::Frame(c).local<char[sizeof(civ3::DateLayout)]>(dawn_date_at).addr;
	for (int32_t k = 0; k < most_listed && listed > 0; ++k) {
		const int32_t tech = kept[k].tech;
		if (tech == -1) continue;
		append(c, ::civ3::source_literals::str_link_open.ptr().addr);
		any_tech = true;
		append(c, civ3::the_scenario(c).techs()[u32(tech)].name().addr);
		append(c, ::civ3::source_literals::str_link_equals.ptr().addr);
		civ3::crt::write_decimal(c, digits, civ3::direct_at<civ3::ui::civilopedia_link>(c,
			depth, civ3::the_civilopedia(c), tech, 6));
		append(c, digits);
		append(c, ::civ3::source_literals::str_link_close.ptr().addr);
		separate(c, --listed);
	}
	if (any_tech) param(c, depth, param_techs, civ3::temp_str(c).addr);

	const bool scenario_intro = civ3::the_scenario(c).game_setup().unknown_1a72().get() != 0;
	uint32_t key;
	if (scenario_intro) {
		param(c, depth, param_adjective, ::civ3::biq::Civilization(c, civ.addr).get_adjective_at(c, depth + 8).addr);
		param(c, depth, param_researcher, ::civ3::biq::Civilization(c, civ.addr).get_noun_at(c, depth + 8).addr);
		key = ::source_literals::str_dawn_of_scenario.ptr().addr;
	} else if (!any_tech) {
		key = any_trait ? ::source_literals::str_dawn_of_man_no_techs.ptr().addr : ::source_literals::str_dawn_of_man_bare.ptr().addr;
	} else {
		key = any_trait ? ::source_literals::str_dawn_of_man.ptr().addr : ::source_literals::str_dawn_of_man_no_bonus.ptr().addr;
	}
	const uint32_t flags = static_cast<uint8_t>(civ3::direct_at<civ3::net::is_multiplayer>(c, depth)) ? 0x4000u : 0u;
	popup.set_script_text_at(c, depth, civ3::script_path(c).addr, key, static_cast<int32_t>(none), 0, flags, 0);
	if (scenario_intro) {
		civ3::direct_at<civ3::ui::popup_set_title>(c, depth, popup, the_scenario(c).version().title().addr);
	} else {
		const civ3::Date date = civ3::Frame(c).local<civ3::Date>(dawn_date_at);
		civ3::direct_at<civ3::engine::dataio_construct>(c, depth, civ3::DataIO(c, date.addr));
		date.io().vtable() = CIV3_VTABLE(date_vtable).addr;
		civ3::direct_at<civ3::date::construct>(c, depth, civ3::Date(c, date.addr));
		civ3::direct_at<civ3::date::set_turn>(c, depth, civ3::Date(c, date.addr), game.turn());
		if (date.unit() != 0 || date.year() == 0 || date.year() != first_year) {
			const biq::Era era = civ3::the_scenario(c).eras()[u32(p.era())];
			civ3::direct_at<civ3::ui::popup_set_title>(c, depth, popup, era.name().addr);
		}
		civ3::direct_at<civ3::engine::dataio_destruct>(c, depth, civ3::DataIO(c, date.addr));
	}
	civ3::direct_at<civ3::ui::popup_show>(c, depth, popup, 0, 0);
}
CIV3_ADAPTER(game_start_single, civ3::game::game_start_single);


// The save format set to the current one, which a new game is written in
// (start_players inlines it).
void civ3::game::save_version_reset(rc::Cpu& c) {
	civ3::save_major(c) = current_save_major;
	civ3::save_minor(c) = current_save_minor;
	return;
}
CIV3_ADAPTER(save_version_reset, civ3::game::save_version_reset);

// append_trait_name(trait): the trait's name (its label, through the text
// buffer's check) appended to the temporary string. Its callers' ecx is
// the scenario's flavours, which it does not read.
void civ3::game::append_trait_name(rc::Cpu& c, biq::Flavors, int32_t trait) {
	constexpr uint32_t depth = 8;
	const uint32_t label = civ3::labels::traits / sizeof(uint32_t) + u32(trait);
	append(c, civ3::direct_at<civ3::engine::text_buffer_check_ptr>(c, depth,
		civ3::the_text_buffer(c), civ3::text_labels(c)[label].get()).addr);
}
CIV3_ADAPTER(append_trait_name, civ3::game::append_trait_name);
