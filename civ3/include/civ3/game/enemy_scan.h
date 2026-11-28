// The players' scan for an enemy near a tile (players::find_enemy_near,
// 0x00449810, civ3/game/combat/enemy_scan.cpp), and the memo of its work that
// one path search keeps (#63).
#pragma once

#include "civ3/game/player.h"

#include <cstdint>

namespace civ3::players {

// What the scans of one path search have learnt, by tile index: host state,
// never part of the game, hashed or saved. Each entry is valid only under
// the generation it was written in, so a new search starts in O(1).
//
// A scan is a pure function of the game, and a path search changes nothing
// it reads, so a search may answer a scan it has made before from memory
// and look at each tile only once:
// - The scan reads the tiles' explored, visible, recon, landmass, unit, city,
//   building and overlay (camp) fields, the tile units' list, the unit list
//   and the units' type, owner, container, position and unknown_1ed (through
//   attack_strength, defence_strength, has_ability, is_visible_to and
//   count_units_at), the scenario's unit types, the game setup's alliances,
//   the player's id, at_war and contact, the game's human_players, and the
//   map's size and wrap flags.
// - Between the guard's start and end, set_unit_path (0x00580540) writes only
//   its steps and frontier (the trade net's arrays, which the scan never
//   reads), the trade net's count, and with roads_only the tiles'
//   connected_city (where no scan runs: movement_cost returns before it);
//   the unit's path, which it writes after its loop, is outside the guard.
//   movement_cost (0x0057f360) and all it calls (holder_at, combat_occupier_at,
//   count_units_at, can_pass_between with select_transport not asking,
//   is_enemy_of_player and mood_toward, knows_tech_with_flags,
//   count_wonders_with_flag, has_road_for, building_defence_bonus_at, the
//   terrain's costs and bonuses, max_move_points) only read, and draw no
//   random numbers; the scans themselves write only their `found`.
// - The game runs on one thread (docs/ARCHITECTURE.md, "Network sessions":
//   the transport thread hands events to it), so the installed memo is a
//   plain pointer.
// In deterministic mode the memo is checked, not trusted: every scan is also
// made in full and the two must agree (docs/ARCHITECTURE.md, "Remembered
// enemy scans"). CIV3R_SCAN_MEMO=off, check or on overrides that.
struct EnemyScanMemo {
	// What the remembered answers depend on: the centre's on all of it, a
	// tile's verdict on the player and the flags, a landmass on none. A
	// scan under another key starts a new generation.
	struct Key {
		const void* player = nullptr;
		uint32_t flags = 0;
		int32_t neighbours = 0;
		friend bool operator==(const Key&, const Key&) = default;
	};
	enum Verdict : uint8_t { no = 0, yes = 1 };
	struct Entry {
		// As a centre: the scan's return word and its `found`.
		uint32_t centre_generation, centre_place, word;
		int32_t found;
		// As a neighbour: whether its enemy is one the scan takes.
		uint32_t verdict_generation, verdict_place;
		// Its landmass, as get_landmass gives it.
		uint32_t landmass_generation;
		int16_t landmass;
		uint8_t verdict;
	};
	static constexpr uint32_t tiles = 0x10000;

	Key key;
	uint32_t generation = 0;
	Entry entries[tiles];

	// A new generation, forgetting everything.
	void restart(const Key& k);

	// Installs a memo for its lifetime, keeping and putting back the one
	// before it, so that a search inside another has its own; none where the
	// memo is off.
	class Scope {
	public:
		Scope();
		~Scope();
		Scope(const Scope&) = delete;
		Scope& operator=(const Scope&) = delete;

	private:
		EnemyScanMemo* previous;
	};
};

// find_enemy_near, through the installed memo where there is one.
uint32_t find_enemy_near_memo(Player p, uint32_t x, uint32_t y, bool by_sight, bool at_war_only, bool at_peace_only, bool with_barbarians, bool camps_need_units, int32_t neighbours, gaddr<int32_t> found);

} // namespace civ3::players
