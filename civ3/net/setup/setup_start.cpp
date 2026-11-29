// The game's start from the network game's setup (civ3/include/civ3/net/session.h):
// the setup's limits and rules into the game, then a saved game's players or a
// new game's civilizations, map and players.

#include "civ3/game/audio.h"
#include "civ3/net/state.h"
#include "civ3/net/mp_setup.h"
#include "civ3/game/clamp.h"
#include "civ3/raw.h"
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
#include "civ3/game/state.h"
#include "civ3/ui/state.h"

namespace civ3::net {

namespace {

// The setup's limits, rules and victory conditions into the game, the
// game's own where the setup's are 0.
void take_limits() {
	const mp_setup::MpSetup s = mp_setup::the_mp_setup();
	const Game game = the_game();
	game.difficulty() = s.difficulty().get();
	game.flags() = s.rules().get();
	const int32_t turns = s.turn_limit() ? s.turn_limit().get() : 540;
	game.turn_limit() = civ3::clamp_int(turns, 1, 1000);
	game.victory_point_limit() = s.victory_points() ? s.victory_points().get() : 50000;
	game.time_limit() = s.time_limit() ? static_cast<uint32_t>(s.time_limit().get()) * 60000u : 0u;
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
void start_saved() {
	const Game game = the_game();
	game.human_players() = 0;
	for (uint32_t k = 1; k <= mp_player::machines; ++k) {
		const int32_t kind = mp_player::record(k).kind();
		if (kind == mp_player::person || kind == mp_player::remote) game.human_players() |= 1u << k;
		if ((kind == mp_player::open || kind == mp_player::closed) &&
		    (game.player_bits() & (1u << (static_cast<uint32_t>(player(k).id()) & 31))))
			players::check_elimination(player(k), -1, 0, false);
	}
	for (uint32_t p = mp_player::records; p < 32; ++p)
		if (game.player_bits() & (1u << (static_cast<uint32_t>(player(p).id()) & 31)))
			players::check_elimination(player(p), -1, 0, true);
}

// A random civilization (the RACE count) drawn for a slot: on from a draw of
// rand modulo the civilizations less the barbarians, the first that the
// scenario lets play and no slot has. Where none is, the slot keeps the
// random one.
void draw_civ(mp_player::Record r) {
	const uint32_t others = static_cast<uint32_t>(civ3::the_scenario().civilization_count().get() - 1) & 0xffff;
	const uint32_t start = others ? static_cast<uint32_t>(static_cast<int32_t>(civ3::crt::rand()) % static_cast<int32_t>(others)) & 0xffff : 0u;
	for (int32_t k = 1; k < civ3::the_scenario().civilization_count().get(); ++k) {
		const int32_t civ = (k + static_cast<int32_t>(start)) % (civ3::the_scenario().civilization_count().get() - 1) + 1;
		if (!biq::game_setup::is_playable(civ3::the_scenario().game_setup(), civ)) continue;
		bool taken = false;
		for (uint32_t s = 1; s <= mp_player::machines && !taken; ++s) taken = mp_player::record(s).civ() == civ;
		if (taken) continue;
		r.civ() = civ;
		return;
	}
}

// A new map's choices clamped into the map, and the map generated with the
// count of the players' civilizations that are seafaring.
void generate_map() {
	int32_t seafaring = 0;
	for (uint32_t k = 1; k <= mp_player::machines; ++k) {
		const mp_player::Record r = mp_player::record(k);
		const int32_t civ = r.civ();
		if (r.kind() == mp_player::open || r.kind() == mp_player::closed || civ == 0 || civ == -1 || civ >= civ3::the_scenario().civilization_count().get())
			continue;
		const biq::Civilization record = the_scenario().civilizations()[civ];
		if (static_cast<uint8_t>(record.has_trait(biq::Civilization::seafaring)))
			++seafaring;
	}
	const mp_setup::MpSetup s = mp_setup::the_mp_setup();
	const Map map = the_map();
	const WorldCharacteristics world = map.world();
	world.world_size() = civ3::clamp_int(s.world_size(), 0, 4);
	const biq::WorldSize size = civ3::the_scenario().world_sizes()[world.world_size().get()];
	// Even, as the new game's setup makes them.
	map.width() = civ3::clamp_int(size.width(), 0x10, 0x16a) & ~1;
	map.height() = civ3::clamp_int(size.height(), 0x10, 0x16a) & ~1;
	map.civ_distance() = civ3::clamp_int(size.civ_distance(), 1, 0x16a);
	world.aridity() = civ3::clamp_int(s.aridity(), 0, 3);
	world.chosen_barbarian_activity() = civ3::clamp_int(s.barbarians(), -1, 4);
	world.ocean_coverage() = civ3::clamp_int(s.ocean_coverage(), 0, 4);
	world.age() = civ3::clamp_int(s.age(), 0, 3);
	world.landmass() = civ3::clamp_int(s.landmass(), 0, 3);
	world.temperature() = civ3::clamp_int(s.temperature(), 0, 3);
	map::prepare_generation(map);
	map::generate_world(map, static_cast<int32_t>(s.seed().get()), seafaring);
}

// A scenario's map set up for the players, each of whose civilization the
// scenario's set-up can change: none (-1) taken as a random one, and a random
// one passed as -2.
void set_up_scenario_map(int32_t players) {
	civ3::storage_t<int32_t[32]> civs_storage{};
	const Array<Field<int32_t>, 32> civs = civ3::local_view<int32_t[32]>(civs_storage);
	for (uint32_t k = 0; k < 32; ++k) civs[k] = -1;
	for (uint32_t k = 1; k <= mp_player::machines; ++k) {
		const mp_player::Record r = mp_player::record(k);
		if (r.kind() == mp_player::open || r.kind() == mp_player::closed) continue;
		if (r.civ() < 0) r.civ() = civ3::the_scenario().civilization_count().get();
		const int32_t civ = r.civ();
		civs[k - 1] = civ >= civ3::the_scenario().civilization_count().get() ? -2 : civ;
	}
	map::set_up_scenario(the_map(), players, civs.ptr().as<int32_t>());
	const int32_t random = civ3::the_scenario().civilization_count().get();
	for (int32_t k = 0; k < players; ++k) {
		const int32_t civ = civs[k].get();
		mp_player::record(static_cast<uint32_t>(k) + 1).civ() = civ == -2 ? random : civ;
	}
}

} // namespace

void setup_start_game(MpSession self) {
	const Game game = the_game();
	game.is_offline_mp() = 1;
	if (mp_setup::the_mp_setup().game_type() == mp_setup::email) game.is_pbem() = 1;
	if (!self.from_save()) take_limits();
	civ3::ui::mp_sort_player_records();
	if (self.from_save()) {
		start_saved();
		return;
	}
	// The players: the slots somebody plays, each of whom takes its name, and
	// a civilization drawn for those of a random one.
	int32_t players = 0;
	for (uint32_t k = 1; k <= mp_player::machines; ++k) {
		const int32_t kind = mp_player::record(k).kind();
		if (kind != mp_player::open && kind != mp_player::closed) ++players;
	}
	for (uint32_t k = 1; k <= mp_player::machines; ++k) {
		const mp_player::Record r = mp_player::record(k);
		if (r.kind() != mp_player::remote && r.kind() != mp_player::ai && r.kind() != mp_player::person) continue;
		// strcpy into a field of 0x20 bytes, which a record's name of up to
		// 0x103 characters runs past into the player's fields after it.
		civ3::players::copy_custom_text(player(k), civ3::players::CustomText::leader_name, r.name().view());
		if (r.civ() >= civ3::the_scenario().civilization_count().get()) draw_civ(r);
	}
	civ3::the_map().civ_count() = players < 1 ? 1 : players > 0x1f ? 0x1f : players;
	const bool scenario_map = the_scenario().sections_loaded()[1] != 0;
	if (!scenario_map) generate_map();
	else set_up_scenario_map(players);
	// The progress's steps: a scenario's map of a new setup takes nine more.
	const uint32_t steps = static_cast<uint32_t>(players) + (scenario_map && !self.from_save() ? 0xe : 5);
	ui::message_log_begin_progress(civ3::the_main_gui(), steps, 1, civ3::DrawingFont::none());
	// The custom leader passed is the frame's, which a hotseat game's start
	// never reads (game_start.cpp): a frame of zeros, but the adjective's first
	// byte, which the original clears (0x0048e010).
	civ3::storage_t<CustomLeader> leader_storage{};
	const CustomLeader leader = civ3::local_view<CustomLeader>(leader_storage);
	std::memset(civ3::raw_bytes(leader.ptr()), 0, sizeof(CustomLeaderLayout));
	game::start_players(players, gaddr<int32_t>(nullptr), -1, by_value<CustomLeader>{leader}, true);
	const uint32_t sp = static_cast<uint32_t>(civ3::the_main_screen().screen_player().get());
	game::initialize_map_music(sp, static_cast<uint32_t>(player(sp).era().get()), uint8_t{1});
}

} // namespace civ3::net

