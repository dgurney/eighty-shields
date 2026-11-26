// A scenario's GOVT record, a government: a class with a vtable, laid out
// flat, whose fields from 0x08 on are the BIQ record's, not all in the
// file's order (the reader reads xenophobic and force_resettlement last, and
// relation_count before the relations), with the relations in an array of
// their own. Its functions are in civ3/game/biq/government.cpp.
#pragma once

#include "civ3/guest/virtual.h"

#include "civ3/crt/runtime.h"
#include "civ3/guest/override.h"
#include "civ3/guest/native.h"
#include "civ3/guest/view.h"

namespace civ3::biq {

// What a government's record says of each government, by its index.
struct GovernmentRelationLayout {
	int32_t unknown_0;                 // 0x00 [guess: the BIQ's "can bribe"]; 0xcdcdcdcd in conquests.biq
	int32_t bribery_modifier;          // 0x04
	int32_t resistance_modifier;       // 0x08
};
static_assert(offsetof(GovernmentRelationLayout, bribery_modifier) == 0x04);
static_assert(offsetof(GovernmentRelationLayout, resistance_modifier) == 0x08);
static_assert(sizeof(GovernmentRelationLayout) == 0x0c);

struct GovernmentRelation : View<GovernmentRelation, GovernmentRelationLayout> {
	using View::View;
	CIV3_FIELDS(unknown_0, bribery_modifier, resistance_modifier)
};

struct GovernmentLayout {
	vptr vtable;                   // 0x000, globals::government_vtable
	uint32_t relations_borrowed;       // 0x004, `relations` is not this record's to free
	uint32_t unread;                   // 0x008, the record's length, then what is left of it
	int32_t is_default;                // 0x00c, the scenario's default government is the last with it set
	int32_t is_transition;             // 0x010, and its transition government (anarchy)
	int32_t requires_maintenance;      // 0x014
	int32_t unknown_18;                // 0x018; the constructor leaves it
	int32_t tile_penalty;              // 0x01c
	int32_t trade_bonus;               // 0x020
	int32_t xenophobic;                // 0x024, read last but one
	int32_t force_resettlement;        // 0x028, read last
	char name[64];                     // 0x02c
	char civilopedia[32];              // 0x06c
	char ruler_titles[4][2][32];       // 0x08c, masculine and feminine, read as one field
	int32_t corruption;                // 0x18c, 0 (minimal) to 6
	int32_t immune_to;                 // 0x190, or -1
	int32_t diplomat_level;            // 0x194
	int32_t spy_level;                 // 0x198
	gaddr<GovernmentRelation> relations; // 0x19c, relation_count of them, or null
	int32_t hurrying;                  // 0x1a0, Government::Hurrying
	int32_t assimilation;              // 0x1a4
	int32_t draft_limit;               // 0x1a8
	int32_t military_police_limit;     // 0x1ac
	int32_t relation_count;            // 0x1b0, the record's own, set with the array
	int32_t ruler_title_pairs;         // 0x1b4, of ruler_titles in use
	int32_t required_tech;             // 0x1b8, or -1
	int32_t rate_cap;                  // 0x1bc
	int32_t worker_rate;               // 0x1c0
	int32_t unknown_1c4[3];            // 0x1c4, read as one field; the constructor leaves them
	int32_t free_units;                // 0x1d0, read with the four after it as one field
	int32_t free_units_per_town;       // 0x1d4
	int32_t free_units_per_city;       // 0x1d8
	int32_t free_units_per_metropolis; // 0x1dc
	int32_t unit_cost;                 // 0x1e0
	int32_t war_weariness;             // 0x1e4
};
static_assert(offsetof(GovernmentLayout, relations_borrowed) == 0x004);
static_assert(offsetof(GovernmentLayout, unread) == 0x008);
static_assert(offsetof(GovernmentLayout, is_default) == 0x00c);
static_assert(offsetof(GovernmentLayout, is_transition) == 0x010);
static_assert(offsetof(GovernmentLayout, requires_maintenance) == 0x014);
static_assert(offsetof(GovernmentLayout, unknown_18) == 0x018);
static_assert(offsetof(GovernmentLayout, tile_penalty) == 0x01c);
static_assert(offsetof(GovernmentLayout, trade_bonus) == 0x020);
static_assert(offsetof(GovernmentLayout, xenophobic) == 0x024);
static_assert(offsetof(GovernmentLayout, force_resettlement) == 0x028);
static_assert(offsetof(GovernmentLayout, name) == 0x02c);
static_assert(offsetof(GovernmentLayout, civilopedia) == 0x06c);
static_assert(offsetof(GovernmentLayout, ruler_titles) == 0x08c);
static_assert(offsetof(GovernmentLayout, corruption) == 0x18c);
static_assert(offsetof(GovernmentLayout, immune_to) == 0x190);
static_assert(offsetof(GovernmentLayout, diplomat_level) == 0x194);
static_assert(offsetof(GovernmentLayout, spy_level) == 0x198);
static_assert(offsetof(GovernmentLayout, relations) == 0x19c);
static_assert(offsetof(GovernmentLayout, hurrying) == 0x1a0);
static_assert(offsetof(GovernmentLayout, assimilation) == 0x1a4);
static_assert(offsetof(GovernmentLayout, draft_limit) == 0x1a8);
static_assert(offsetof(GovernmentLayout, military_police_limit) == 0x1ac);
static_assert(offsetof(GovernmentLayout, relation_count) == 0x1b0);
static_assert(offsetof(GovernmentLayout, ruler_title_pairs) == 0x1b4);
static_assert(offsetof(GovernmentLayout, required_tech) == 0x1b8);
static_assert(offsetof(GovernmentLayout, rate_cap) == 0x1bc);
static_assert(offsetof(GovernmentLayout, worker_rate) == 0x1c0);
static_assert(offsetof(GovernmentLayout, unknown_1c4) == 0x1c4);
static_assert(offsetof(GovernmentLayout, free_units) == 0x1d0);
static_assert(offsetof(GovernmentLayout, free_units_per_town) == 0x1d4);
static_assert(offsetof(GovernmentLayout, free_units_per_city) == 0x1d8);
static_assert(offsetof(GovernmentLayout, free_units_per_metropolis) == 0x1dc);
static_assert(offsetof(GovernmentLayout, unit_cost) == 0x1e0);
static_assert(offsetof(GovernmentLayout, war_weariness) == 0x1e4);
static_assert(sizeof(GovernmentLayout) == 0x1e8);

struct Government : View<Government, GovernmentLayout> {
	using View::View;
	static constexpr uint32_t tag = fourcc("GOVT");
	// How a city rushes its order (city_can_hurry): not at all, with its
	// citizens, or with gold.
	enum Hurrying : int32_t { no_hurrying = 0, forced_labor = 1, paid = 2 };
	CIV3_FIELDS(vtable, relations_borrowed, unread, is_default, is_transition, requires_maintenance, unknown_18,
	            tile_penalty, trade_bonus, xenophobic, force_resettlement, name, civilopedia, ruler_titles,
	            corruption, immune_to, diplomat_level, spy_level, relations, hurrying, assimilation, draft_limit,
	            military_police_limit, relation_count, ruler_title_pairs, required_tech, rate_cap, worker_rate,
	            unknown_1c4, free_units, free_units_per_town, free_units_per_city, free_units_per_metropolis,
	            unit_cost, war_weariness)

	// The vtable's one slot (thiscall).
	enum Slot : uint32_t {
		deleting_destructor = 0x00, // (flags): 2 an array of them (the count before it), 1 freed too; returns the block
	};
	static constexpr uint32_t slot_count = 1;
	// The deleting destructor's flags for an array that is freed.
	static constexpr uint32_t delete_array = 3;
	CIV3_VIRTUAL(delete_records, deleting_destructor, gaddr<void>(uint32_t))
};

namespace government {

int32_t read(rc::Cpu& c, Government g, gaddr<CrtFile> file);

// write(file): the record's length and fields (writer.h), as its reader
// reads them. Returns fseek's result.
int32_t write(rc::Cpu& c, Government g, gaddr<CrtFile> file);
// A ruler's title of government `gov` for a leader of `gender` (0 or 1),
// one of its pairs at random (civ3/game/player_names.cpp); thiscall on an
// object it does not read.
CIV3_GLOBAL(leader_title_receiver, leader_titles, uint8_t);
gaddr<char> leader_title(rc::Cpu& c, gaddr<const void> unread, int32_t gov, int32_t gender);

} // namespace government

} // namespace civ3::biq

CIV3_NATIVE(thiscall, civ3::biq::government::write, biq_government_write);
CIV3_NATIVE(thiscall, civ3::biq::government::leader_title, government_leader_title);
CIV3_NATIVE(thiscall, civ3::biq::government::read, biq_government_read);
