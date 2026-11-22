// The network game's resets as a new game's setup begins
// (civ3/include/civ3/net/setup_resets.h).

#include "civ3/net/setup_resets.h"

#include "civ3/game/map.h"
#include "civ3/net/mp_player.h"
#include "platform/timer.h"

namespace civ3::net {

void reset_players(rc::Cpu&, MpPlayers self) {
	self.gos() = 0;
	self.unknown_04() = -1;
	self.unknown_08() = -1;
	self.unknown_0c() = 0;
	self.started_at() = 0;
	self.turn_player() = -1;
	self.turn_begun() = -2;
	// The flags' first eight as two dwords and the ninth as a byte
	// (0x00467d20).
	for (uint32_t k = 0; k < 9; ++k) self.turn_ended()[k] = 0;
}

void player_records_clear(rc::Cpu& c, MpSession) {
	for (uint32_t k = 0; k < mp_player::all; ++k) mp_player::record(c, k).reset();
}

void game_type_reset(rc::Cpu& c, mp_setup::MpSetup self, bool fresh) {
	self.game_type() = 0;
	self.game_kind() = 0;
	if (fresh) {
		const WorldCharacteristics world = the_map(c).world();
		self.barbarians() = world.barbarian_activity();
		self.landmass() = world.final_landmass();
		self.ocean_coverage() = world.final_ocean_coverage();
		self.temperature() = world.final_temperature();
		self.age() = world.final_age();
		self.world_size() = world.world_size();
		self.seed() = platform::timer::milliseconds(c);
		self.difficulty() = 2;
	}
	self.version_major() = Field<int32_t>(c.mem, globals::version_major).get();
	self.version_minor() = Field<int32_t>(c.mem, globals::version_minor).get();
	self.version_letter() = Field<uint8_t>(c.mem, globals::version_letter).get();
	self.time_limit() = 0;
	self.victory_points() = 50000;
	self.turn_limit() = 0;
	// Its low byte alone, as the original writes it (0x0048495d).
	Field<uint8_t>(c.mem, self.ai_patrol().addr) = 1;
	constexpr int32_t victory[] = {1, 20000, 100000, 0x42, 0x42, 10, 10, 5, 100, 0x19, 1000};
	for (uint32_t k = 0; k < 11; ++k) self.victory()[k] = victory[k];
	self.gold_for_capture() = 0;
	self.aggression() = 2;
	copy_str(c, self.rules_file().addr, globals::str_conquests_biq);
	if (fresh) {
		self.machine_count() = 0;
		rc::wr8(c.mem, self.session_address().addr, 0);
	}
	rc::wr8(c.mem, self.load_path().addr, 0);
	self.turn_timer() = 1;
	self.rules() = 0x481df;
}

} // namespace civ3::net

CIV3_ADAPTER(mp_reset_players, civ3::net::reset_players);
CIV3_ADAPTER(mp_player_records_clear, civ3::net::player_records_clear);
CIV3_ADAPTER(mp_game_type_reset, civ3::net::game_type_reset);
