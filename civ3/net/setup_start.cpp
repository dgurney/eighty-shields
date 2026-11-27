// The game's start from the network game's setup (civ3/include/civ3/net/session.h):
// the setup's limits and rules into the game, then a saved game's players or a
// new game's civilizations, map and players.

#include "civ3/game/native/audio_policy.h"
#include "civ3/net/mp_setup.h"
#include "civ3/game/clamp.h"
#include "civ3/guest/bytes.h"
#include "civ3/guest/frame.h"
#include "civ3/game/scenario.h"
#include "civ3/crt/runtime.h"
#include "civ3/ui/mp_setup_screen.h"
#include "civ3/game/biq/civilization.h"
#include "civ3/game/biq/game_rules.h"
#include "civ3/game/biq/world_size.h"
#include "civ3/game/game.h"
#include "civ3/game/map.h"
#include "civ3/game/map_scenario.h"
#include "civ3/game/map_slots.h"
#include "civ3/game/new_game.h"
#include "civ3/game/player.h"
#include "civ3/net/session.h"
#include "civ3/ui/main_screen.h"


namespace civ3::net {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

int32_t civ_count(const rc::Cpu& c) { return civ3::the_scenario(c).civilization_count(); }

int32_t clamp(int32_t v, int32_t lo, int32_t hi) { return v < lo ? lo : v > hi ? hi : v; }

// The setup's limits, rules and victory conditions into the game, the
// game's own where the setup's are 0.
void take_limits(rc::Cpu& c) {
	const mp_setup::MpSetup s = mp_setup::the_mp_setup(c);
	const Game game = the_game(c);
	game.difficulty() = s.difficulty().get();
	game.flags() = s.rules().get();
	const int32_t turns = s.turn_limit() ? s.turn_limit().get() : 540;
	game.turn_limit() = civ3::direct<civ3::clamp_int>(c, turns, 1, 1000);
	game.victory_point_limit() = s.victory_points() ? s.victory_points().get() : 50000;
	game.time_limit() = s.time_limit() ? u32(s.time_limit().get()) * 60000u : 0u;
	// The first five conditions' defaults; the others are taken as they are.
	constexpr int32_t defaults[] = {1, 20000, 100000, 0x42, 0x42};
	for (uint32_t k = 0; k < 11; ++k) {
		const int32_t v = s.victory()[k];
		game.unknown_340()[k] = k < 5 && v == 0 ? defaults[k] : v;
	}
	game.gold_for_capture() = s.gold_for_capture().get();
	game.aggression() = s.aggression().get();
}

// A saved game's start: the people's players marked, and the players of the
// slots nobody plays out of the game, the others' too past the eight.
void start_saved(rc::Cpu& c) {
	const Game game = the_game(c);
	game.human_players() = 0;
	for (uint32_t k = 1; k <= mp_player::machines; ++k) {
		const int32_t kind = mp_player::record(c, k).kind();
		if (kind == mp_player::person || kind == mp_player::remote) game.human_players() |= 1u << k;
		if ((kind == mp_player::open || kind == mp_player::closed) &&
		    (game.player_bits() & (1u << (u32(player(c, k).id()) & 31))))
			direct<players::check_elimination>(c, player(c, k), -1, 0, false);
	}
	for (uint32_t p = mp_player::records; p < 32; ++p)
		if (game.player_bits() & (1u << (u32(player(c, p).id()) & 31)))
			direct<players::check_elimination>(c, player(c, p), -1, 0, true);
}

// A random civilization (the RACE count) drawn for a slot: on from a draw of
// rand modulo the civilizations less the barbarians, the first that the
// scenario lets play and no slot has. Where none is, the slot keeps the
// random one.
void draw_civ(rc::Cpu& c, mp_player::Record r) {
	const uint32_t others = u32(civ_count(c) - 1) & 0xffff;
	const uint32_t start = others ? u32(static_cast<int32_t>(civ3::direct<civ3::crt::rand>(c)) % static_cast<int32_t>(others)) & 0xffff : 0u;
	for (int32_t k = 1; k < civ_count(c); ++k) {
		const int32_t civ = (k + static_cast<int32_t>(start)) % (civ_count(c) - 1) + 1;
		if (!direct<biq::game_setup::is_playable>(c, civ3::the_scenario(c).game_setup(), civ)) continue;
		bool taken = false;
		for (uint32_t s = 1; s <= mp_player::machines && !taken; ++s) taken = mp_player::record(c, s).civ() == civ;
		if (taken) continue;
		r.civ() = civ;
		return;
	}
}

// A new map's choices clamped into the map, and the map generated with the
// count of the players' civilizations that are seafaring.
void generate_map(rc::Cpu& c) {
	int32_t seafaring = 0;
	for (uint32_t k = 1; k <= mp_player::machines; ++k) {
		const mp_player::Record r = mp_player::record(c, k);
		const int32_t civ = r.civ();
		if (r.kind() == mp_player::open || r.kind() == mp_player::closed || civ == 0 || civ == -1 || civ >= civ_count(c))
			continue;
		const biq::Civilization record = the_scenario(c).civilizations()[u32(civ)];
		if (static_cast<uint8_t>(record.has_trait(c, biq::Civilization::seafaring)))
			++seafaring;
	}
	const mp_setup::MpSetup s = mp_setup::the_mp_setup(c);
	const Map map = the_map(c);
	const WorldCharacteristics world = map.world();
	world.world_size() = clamp(s.world_size(), 0, 4);
	const biq::WorldSize size = civ3::the_scenario(c).world_sizes()[u32(world.world_size().get())];
	// Even, as the new game's setup makes them.
	map.width() = clamp(size.width(), 0x10, 0x16a) & ~1;
	map.height() = clamp(size.height(), 0x10, 0x16a) & ~1;
	map.civ_distance() = clamp(size.civ_distance(), 1, 0x16a);
	world.aridity() = clamp(s.aridity(), 0, 3);
	world.chosen_barbarian_activity() = clamp(s.barbarians(), -1, 4);
	world.ocean_coverage() = clamp(s.ocean_coverage(), 0, 4);
	world.age() = clamp(s.age(), 0, 3);
	world.landmass() = clamp(s.landmass(), 0, 3);
	world.temperature() = clamp(s.temperature(), 0, 3);
	direct<map::prepare_generation>(c, map);
	direct<map::generate_world>(c, map, static_cast<int32_t>(s.seed().get()), seafaring);
}

// A scenario's map set up for the players, each of whose civilization the
// scenario's set-up can change: none (-1) taken as a random one, and a random
// one passed as -2.
void set_up_scenario_map(rc::Cpu& c, int32_t players) {
	constexpr uint32_t civs_at = 0x138;
	civ3::storage_t<int32_t[32]> civs_storage{};
	const Array<Field<int32_t>, 32> civs = civ3::local_view<int32_t[32]>(civs_storage);
	for (uint32_t k = 0; k < 32; ++k) civs[k] = -1;
	for (uint32_t k = 1; k <= mp_player::machines; ++k) {
		const mp_player::Record r = mp_player::record(c, k);
		if (r.kind() == mp_player::open || r.kind() == mp_player::closed) continue;
		if (r.civ() < 0) r.civ() = civ_count(c);
		const int32_t civ = r.civ();
		civs[k - 1] = civ >= civ_count(c) ? -2 : civ;
	}
	direct_at<map::set_up_scenario>(c, civs_at, the_map(c), players, civs.ptr().as<int32_t>());
	const int32_t random = civ_count(c);
	for (int32_t k = 0; k < players; ++k) {
		const int32_t civ = civs[u32(k)].get();
		mp_player::record(c, u32(k) + 1).civ() = civ == -2 ? random : civ;
	}
}

} // namespace

void setup_start_game(rc::Cpu& c, MpSession self) {
	const Game game = the_game(c);
	game.is_offline_mp() = 1;
	if (mp_setup::the_mp_setup(c).game_type() == mp_setup::email) game.is_pbem() = 1;
	if (!self.from_save()) take_limits(c);
	civ3::direct<civ3::ui::mp_sort_player_records>(c);
	if (self.from_save()) {
		start_saved(c);
		return;
	}
	// The players: the slots somebody plays, each of whom takes its name, and
	// a civilization drawn for those of a random one.
	int32_t players = 0;
	for (uint32_t k = 1; k <= mp_player::machines; ++k) {
		const int32_t kind = mp_player::record(c, k).kind();
		if (kind != mp_player::open && kind != mp_player::closed) ++players;
	}
	for (uint32_t k = 1; k <= mp_player::machines; ++k) {
		const mp_player::Record r = mp_player::record(c, k);
		if (r.kind() != mp_player::remote && r.kind() != mp_player::ai && r.kind() != mp_player::person) continue;
		civ3::bytes_of(player(c, k).custom_leader_name()).strcpy(civ3::bytes_of(r.name()));
		if (r.civ() >= civ_count(c)) draw_civ(c, r);
	}
	civ3::the_map(c).civ_count() = players < 1 ? 1 : players > 0x1f ? 0x1f : players;
	const bool scenario_map = the_scenario(c).sections_loaded()[1] != 0;
	if (!scenario_map) generate_map(c);
	else set_up_scenario_map(c, players);
	// The progress's steps: a scenario's map of a new setup takes nine more.
	const uint32_t steps = u32(players) + (scenario_map && !self.from_save() ? 0xe : 5);
	direct<ui::message_log_begin_progress>(c, civ3::the_main_gui(c), steps, 1, civ3::DrawingFont::none(c));
	// The custom leader passed is the frame's, which a hotseat game's start
	// never reads (game_start.cpp): a frame of zeros, but the adjective's first
	// byte, which the original clears (0x0048e010).
	constexpr uint32_t leader_at = 0xb8;
	civ3::storage_t<CustomLeader> leader_storage{};
	const CustomLeader leader = civ3::local_view<CustomLeader>(leader_storage);
	civ3::bytes_of(leader).fill(0, sizeof(CustomLeaderLayout));
	direct_at<game::start_players>(c, leader_at, players, gaddr<int32_t>(nullptr), -1, by_value<CustomLeader>{leader}, true);
	const uint32_t sp = static_cast<uint32_t>(civ3::the_main_screen(c).screen_player().get());
	direct<game::initialize_map_music>(c, sp, u32(player(c, sp).era().get()), uint8_t{1});
}

} // namespace civ3::net

CIV3_ADAPTER(mp_setup_start_game, civ3::net::setup_start_game);
