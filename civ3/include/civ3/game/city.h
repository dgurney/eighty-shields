// The cities: the city object, its parts that are records
// of their own, its citizens and the list of the game's cities. Not to be
// confused with biq::City (civ3/include/civ3/game/biq/map_objects.h), a
// scenario's CITY section record, from which a scenario's cities are made. The constructor and the
// CITY record's functions are in civ3/game/city.cpp.
#pragma once

#include "civ3/guest/virtual.h"
#include "civ3/engine/animation.h"
#include "civ3/engine/dataio.h"
#include "civ3/game/game.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/id_list.h"
#include "civ3/guest/override.h"
#include "civ3/guest/view.h"

namespace civ3 {
struct Surface;
}

namespace civ3 {

struct WonderSplash;

struct Unit;

namespace biq {
struct UnitType;
}

// What a city has of each improvement, one per BLDG record ("BINF"): its
// record is the count, and the array follows it raw.
struct BuildingEntryLayout {
	int32_t year;                      // 0x0, the year it was built in (a DATE's year), 0 if not
	int32_t civ;                       // 0x4, the player who built it, -1 if none
	int32_t culture;                   // 0x8, culture it has earned [likely]
};
static_assert(offsetof(BuildingEntryLayout, civ) == 0x4);
static_assert(offsetof(BuildingEntryLayout, culture) == 0x8);
static_assert(sizeof(BuildingEntryLayout) == 0xc);

struct BuildingEntry : View<BuildingEntry, BuildingEntryLayout> {
	using View::View;
	CIV3_FIELDS(year, civ, culture)
};

struct CityBuildingsLayout {
	embed<DataIO> io;                  // 0x00, "BINF": a record of `count`, then the entries
	gaddr<BuildingEntry> entries;      // 0x1c, `count` of them, or null
	int32_t count;                     // 0x20, the scenario's building count
};
// Original CityBuildingsLayout.entries = 0x1c.
// Original CityBuildingsLayout.count = 0x20.
// Original CityBuildingsLayout size = 0x24.
struct CityBuildings : View<CityBuildings, CityBuildingsLayout> {
	using View::View;
	CIV3_FIELDS(io, entries, count)
	CIV3_SAVE_FIELDS((count, 0x20, 0x4))
};

inline constexpr SavedRange<CityBuildings> city_buildings_block = CIV3_SAVED(CityBuildings, count, count);

// The city's size ("POPD"): its record is both fields; saved games before
// major 0x0b have them as two bytes.
struct CityPopulationLayout {
	embed<DataIO> io;                  // 0x00, "POPD"
	int32_t specialists;               // 0x1c, its citizens of another worker type than the scenario's default [likely]
	int32_t size;                      // 0x20, the number of citizens
};
// Original CityPopulationLayout.specialists = 0x1c.
// Original CityPopulationLayout.size = 0x20.
// Original CityPopulationLayout size = 0x24.
struct CityPopulation : View<CityPopulation, CityPopulationLayout> {
	using View::View;
	CIV3_FIELDS(io, specialists, size)
	CIV3_SAVE_FIELDS((specialists, 0x1c, 0x4), (size, 0x20, 0x4))
};

// Its record's block, both counts as dwords (city_population_read reads
// the older saves' two bytes).
inline constexpr SavedRange<CityPopulation> city_population_block = CIV3_SAVED(CityPopulation, specialists, size);

// A set of up to 256 bits ("BITM"), one per improvement in a city's: its
// record is 0x1c to 0x43.
struct BitmapLayout {
	embed<DataIO> io;                  // 0x00, "BITM"
	uint8_t bits[32];                  // 0x1c, bit i in bits[i / 8]
	int32_t bit_count;                 // 0x3c
	int32_t byte_count;                // 0x40, (bit_count + 7) / 8
};
// Original BitmapLayout.bits = 0x1c.
// Original BitmapLayout.bit_count = 0x3c.
// Original BitmapLayout.byte_count = 0x40.
// Original BitmapLayout size = 0x44.
struct Bitmap : View<Bitmap, BitmapLayout> {
	using View::View;
	CIV3_FIELDS(io, bits, bit_count, byte_count)
	CIV3_SAVE_FIELDS((bits, 0x1c, 0x20), (bit_count, 0x3c, 0x4), (byte_count, 0x40, 0x4))
};

inline constexpr SavedRange<Bitmap> bitmap_block = CIV3_SAVED(Bitmap, bits, byte_count);

// A city's plague ("CTPG", City PlaGue [likely], two records: 0x1c, and
// 0x20 to 0x2f): whether it has it, since when and what it lost to it
// (civ3/game/world_turn.cpp).
struct CityCtpgLayout {
	embed<DataIO> io;                  // 0x00, "CTPG"
	int32_t unknown_1c;                // 0x1c, 1 when set up
	int32_t unknown_20;                // 0x20, 0 when set up
	int32_t year;                      // 0x24, a new DATE's year (1 for 0) when set up; the year it caught the plague
	uint8_t infected;                  // 0x28, 0 when set up: it has the plague (cities::plague_turn)
	uint8_t pad0[0x2c - 0x29];
	int32_t losses;                    // 0x2c, 0 when set up: its turns of the plague and the units it lost to it
};
// Original CityCtpgLayout.unknown_1c = 0x1c.
// Original CityCtpgLayout.unknown_20 = 0x20.
// Original CityCtpgLayout.year = 0x24.
// Original CityCtpgLayout.infected = 0x28.
// Original CityCtpgLayout.losses = 0x2c.
// Original CityCtpgLayout size = 0x30.
struct CityCtpg : View<CityCtpg, CityCtpgLayout> {
	using View::View;
	CIV3_FIELDS(io, unknown_1c, unknown_20, year, infected, losses)
	CIV3_SAVE_FIELDS((unknown_1c, 0x1c, 0x4), (unknown_20, 0x20, 0x4), (year, 0x24, 0x4), (infected, 0x28, 0x1),
	                 (losses, 0x2c, 0x4))
};

// One of a city's citizens (`new 0x14c`, "CTZN"), in its city's citizens
// list at `index`. Its record is 0x20 to 0x14b; what is in it is not known
// beyond what the CITY read's constructor sets.
struct CitizenLayout {
	embed<DataIO> io;                  // 0x000, "CTZN"
	embed<IdItem> list_item;           // 0x01c, what its city's IdList points to
	uint8_t status;                    // 0x020, not 0 for one that resists its city's owner, and neither works nor eats; 0 when made
	// The tile of its city's area it works, by its index among the 21 (0
	// for none, a specialist's), which the city screen's toggles and the
	// citizens' menu set and the city's capture stops working.
	uint8_t tile;                      // 0x021, 0 when made
	// Its tip, which the city screen shows as the mouse is over it and
	// citizen_set_tip (0x004abce0) writes; empty when made.
	char tip[0x106];                   // 0x022
	int32_t mood;                      // 0x128, Citizen::Mood; 1 when made
	int32_t unknown_12c;               // 0x12c, 0 when made
	int32_t race_turn;                 // 0x130, the turn it took its city's owner's race as its own; 0 when made
	int32_t city_id;                   // 0x134, its city's id; -1 when made
	int32_t index;                     // 0x138, its slot in the city's citizens; -1 when made
	int32_t worker_type;               // 0x13c, a CTZN record's index (biq::Citizen); 0 when made
	int32_t race;                      // 0x140, the RACE record of its nationality [likely]; 0 when made
	int32_t owner_race;                // 0x144, the race of its city's owner where it is not its own, else -1; -1 when made
	int32_t owner_turn;                // 0x148, the turn that owner took the city, else -1; -1 when made
};
// Original CitizenLayout.list_item = IdList::item_base.
// Original CitizenLayout.status = 0x020.
// Original CitizenLayout.tile = 0x021.
// Original CitizenLayout.tip = 0x022.
// Original CitizenLayout.mood = 0x128.
// Original CitizenLayout.unknown_12c = 0x12c.
// Original CitizenLayout.race_turn = 0x130.
// Original CitizenLayout.city_id = 0x134.
// Original CitizenLayout.index = 0x138.
// Original CitizenLayout.worker_type = 0x13c.
// Original CitizenLayout.race = 0x140.
// Original CitizenLayout.owner_race = 0x144.
// Original CitizenLayout.owner_turn = 0x148.
// Original CitizenLayout size = 0x14c.
struct Citizen : View<Citizen, CitizenLayout> {
	using View::View;
	CIV3_FIELDS(io, list_item, status, tile, tip, mood, unknown_12c, race_turn, city_id, index, worker_type,
	            race, owner_race, owner_turn)
	CIV3_SAVE_FIELDS((status, 0x20, 0x1), (tile, 0x21, 0x1), (tip, 0x22, 0x106), (mood, 0x128, 0x4), (unknown_12c, 0x12c, 0x4),
	                 (race_turn, 0x130, 0x4), (city_id, 0x134, 0x4), (index, 0x138, 0x4), (worker_type, 0x13c, 0x4),
	                 (race, 0x140, 0x4), (owner_race, 0x144, 0x4), (owner_turn, 0x148, 0x4))
	static Citizen from_list_item(IdItem item) {
		return civ3::containing<Citizen>(item, static_cast<uint32_t>(offsetof(CitizenLayout, list_item)));
	}

	// Its moods, as the happiness changes them (city_change_moods), and as
	// its resistance sets them: resisting, and once that ends content, or
	// for one of another worker_type than the scenario's default citizen 4
	// [likely: a specialist].
	enum Mood : int32_t { happy = 0, content = 1, unhappy = 2, resisting = 3, specialist = 4 };
};

inline constexpr SavedRange<Citizen> citizen_block = CIV3_SAVED(Citizen, status, owner_turn);

// What a city builds, or has queued.
struct CityOrderLayout {
	int32_t id;                        // 0x0, an improvement's or a unit type's index
	int32_t type;                      // 0x4, City::OrderType
};
static_assert(sizeof(CityOrderLayout) == 0x8);

struct CityOrder : View<CityOrder, CityOrderLayout> {
	using View::View;
	CIV3_FIELDS(id, type)
};

// A city: a class derived from an abstract base, laid out flat. The base
// holds every field; the derived class gives the base's pure methods (the
// AI's) and the two vptrs. The constructor writes the parts' vtables and
// FOURCCs and few fields, the new-city setup (0x004ae2a0) the others; the
// CITY record saves 0x20 to 0x273 but for the parts in it, which are records
// of their own, and then the parts, 0x36c to 0x377, the timers and
// extra_shields (not the timers' vector itself, 0x378 to 0x387).
struct CityLayout {
	embed<DataIO> io;                  // 0x000, "CITY": several records
	vptr item_vtable;                  // 0x01c, the list-item base's, whose address the city list holds
	int32_t id;                        // 0x020, its slot in the city list
	int16_t x;                         // 0x024
	int16_t y;                         // 0x026
	uint8_t owner;                     // 0x028, a player
	uint8_t unknown_29[3];             // 0x029, saved; nothing of the city's writes it
	int32_t upkeep;                    // 0x02c, the improvements' maintenance, added to as they are
	uint32_t status;                   // 0x030, flags: City::Status's, and others [guess]
	uint32_t governor;                 // 0x034, the governor's settings, a bit each [likely]
	uint32_t build_never;              // 0x038, the governor's kinds of builds it never makes, a bit each [likely]
	uint32_t build_often;              // 0x03c, and those it makes often [likely]
	int32_t food;                      // 0x040, stored [likely]
	int32_t shields;                   // 0x044, stored toward the order
	int32_t pollution;                 // 0x048, the improvements' [likely]
	embed<CityOrder> order;            // 0x04c, what it builds
	int32_t old_founding_year;         // 0x054, the founding date's year in saved games before minor 4 [likely]
	int32_t flip_grace;                // 0x058, the turns before its people may go over to another player by culture
	int32_t culture_level;             // 0x05c, 1 to 6, its borders' radius (city_recompute_cultural_level); 1 in a new city
	uint8_t unknown_60[8];             // 0x060
	uint8_t diseased;                  // 0x068, it loses a citizen a turn until it recovers (city_disease); 0 in a new city
	uint8_t unknown_69[3];             // 0x069
	int32_t draft_count;               // 0x06c, counted up by city_draft, which city_can_draft holds below the government's draft_limit
	int32_t draft_unhappy_turns;       // 0x070, 0 in a new city: the happiness counts a face per draft_turn_penalty
	int32_t variants[6];               // 0x074, distinct rand() % 8 in a new city [guess: art]
	int32_t variants_too[4];           // 0x08c, the first four of `variants`
	uint32_t resources;                // 0x09c, a bit per GOOD record it has
	uint8_t hud_drawn;                 // 0x0a0, set where city_draw_hud_icon drew an icon; 0 in a new city
	uint8_t unknown_a1[3];             // 0x0a1
	int32_t animation_id;              // 0x0a4, its animation's id in the map's animations; reading the record sets it up
	embed<CityBuildings> buildings;    // 0x0a8
	uint8_t unhappiness[9];            // 0x0cc, the unhappy faces by cause (City::Unhappiness), as percentages once recomputed
	uint8_t unknown_d5[3];             // 0x0d5
	// The disease's cause, which its popup names: 0 not known, 1 jungle, 2 a
	// terrain or flood plain, 3 a terrain or none named; 3 as a terrain's
	// disease starts, 0 as it ends and in a new city.
	int32_t disease_kind;              // 0x0d8
	embed<IdList> citizens;            // 0x0dc, of Citizen
	int32_t hud_icons[9];              // 0x0f4, the HUD's icons city_draw_hud_icon drew: three of a city_icon_sprites index, x and y; -1 in a new city
	embed<CityPopulation> population;  // 0x118
	int32_t culture_income;            // 0x13c, the culture it earns a turn [likely]
	int32_t culture[32];               // 0x140, per player [likely]
	int32_t propaganda_unhappy;        // 0x1c0, unhappy faces of propaganda [community: C3X's]; 0 in a new city
	int32_t rush_unhappy_turns;        // 0x1c4, 0 in a new city: the happiness counts a face per RULE's 0xd8 [community: C3X's, of rushing by population]
	int32_t tile_yields[3];            // 0x1c8, food, shields and commerce of its tiles [likely]
	int32_t queue_row;                 // 0x1d4, 0 from the constructor; the production queue's row chosen on the city screen
	int32_t rally_x;                   // 0x1d8, where its new units go [community: C3X's rally point]; -1 in a new city and for none
	int32_t rally_y;                   // 0x1dc, read as words
	char name[24];                     // 0x1e0
	int32_t queue_count;               // 0x1f8, 0 to 9
	embed<CityOrder> queue[9];         // 0x1fc
	int32_t yields[12];                // 0x244, what it makes a turn, recomputed; the first is the food it eats
	embed<Bitmap> improvements;        // 0x274, the improvements it has
	embed<Bitmap> improvements_too;    // 0x2b8, set with `improvements`; not saved, a copy of it when read
	embed<Date> founded;               // 0x2fc
	int32_t teleports;                 // 0x36c, its teleports this turn: city_can_teleport (0x004c0f00) wants none, 0x004c0ff0 adds one, the upkeep (0x004be999) clears it
	int32_t record_version;            // 0x370, the CITY record's: City::current_record_version as written
	int32_t timer_count;               // 0x374, the timers' when written
	embed<biq::IntVector> timer_vector; // 0x378, one timer per improvement
	embed<CityCtpg> ctpg;              // 0x388
	int32_t extra_shields;             // 0x3b8, added to `shields` toward an improvement [guess]
	embed<Animation> animation;        // 0x3bc, its animation on the map, as a unit's
};
// Original CityLayout.item_vtable = IdList::item_base.
// Original CityLayout.id = 0x020.
// Original CityLayout.x = 0x024.
// Original CityLayout.y = 0x026.
// Original CityLayout.owner = 0x028.
// Original CityLayout.unknown_29 = 0x029.
// Original CityLayout.upkeep = 0x02c.
// Original CityLayout.status = 0x030.
// Original CityLayout.governor = 0x034.
// Original CityLayout.build_never = 0x038.
// Original CityLayout.build_often = 0x03c.
// Original CityLayout.food = 0x040.
// Original CityLayout.shields = 0x044.
// Original CityLayout.pollution = 0x048.
// Original CityLayout.order = 0x04c.
// Original CityLayout.old_founding_year = 0x054.
// Original CityLayout.flip_grace = 0x058.
// Original CityLayout.culture_level = 0x05c.
// Original CityLayout.unknown_60 = 0x060.
// Original CityLayout.diseased = 0x068.
// Original CityLayout.unknown_69 = 0x069.
// Original CityLayout.draft_count = 0x06c.
// Original CityLayout.draft_unhappy_turns = 0x070.
// Original CityLayout.variants = 0x074.
// Original CityLayout.variants_too = 0x08c.
// Original CityLayout.resources = 0x09c.
// Original CityLayout.hud_drawn = 0x0a0.
// Original CityLayout.unknown_a1 = 0x0a1.
// Original CityLayout.animation_id = 0x0a4.
// Original CityLayout.buildings = 0x0a8.
// Original CityLayout.unhappiness = 0x0cc.
// Original CityLayout.unknown_d5 = 0x0d5.
// Original CityLayout.disease_kind = 0x0d8.
// Original CityLayout.citizens = 0x0dc.
// Original CityLayout.hud_icons = 0x0f4.
// Original CityLayout.population = 0x118.
// Original CityLayout.culture_income = 0x13c.
// Original CityLayout.culture = 0x140.
// Original CityLayout.propaganda_unhappy = 0x1c0.
// Original CityLayout.rush_unhappy_turns = 0x1c4.
// Original CityLayout.tile_yields = 0x1c8.
// Original CityLayout.queue_row = 0x1d4.
// Original CityLayout.rally_x = 0x1d8.
// Original CityLayout.rally_y = 0x1dc.
// Original CityLayout.name = 0x1e0.
// Original CityLayout.queue_count = 0x1f8.
// Original CityLayout.queue = 0x1fc.
// Original CityLayout.yields = 0x244.
// Original CityLayout.improvements = 0x274.
// Original CityLayout.improvements_too = 0x2b8.
// Original CityLayout.founded = 0x2fc.
// Original CityLayout.teleports = 0x36c.
// Original CityLayout.record_version = 0x370.
// Original CityLayout.timer_count = 0x374.
// Original CityLayout.timer_vector = 0x378.
// Original CityLayout.ctpg = 0x388.
// Original CityLayout.extra_shields = 0x3b8.
// Original CityLayout.animation = 0x3bc.
// Original CityLayout size = 0x544.
struct City : View<City, CityLayout> {
	using View::View;
	CIV3_FIELDS(io, item_vtable, id, x, y, owner, unknown_29, upkeep, status, governor, build_never, build_often,
	            food, shields, pollution, order, old_founding_year, flip_grace, culture_level, unknown_60, diseased,
	            unknown_69, draft_count, draft_unhappy_turns, variants, variants_too, resources, hud_drawn, unknown_a1,
	            animation_id, buildings, unhappiness, unknown_d5, disease_kind, citizens, hud_icons, population, culture_income,
	            culture, propaganda_unhappy, rush_unhappy_turns, tile_yields, queue_row, rally_x, rally_y, name,
	            queue_count, queue, yields, improvements, improvements_too, founded, teleports, record_version,
	            timer_count, timer_vector, ctpg, extra_shields, animation)
	CIV3_SAVE_FIELDS((id, 0x20, 0x4), (x, 0x24, 0x2), (y, 0x26, 0x2), (owner, 0x28, 0x1), (unknown_29, 0x29, 0x3),
	                 (upkeep, 0x2c, 0x4), (status, 0x30, 0x4), (governor, 0x34, 0x4), (build_never, 0x38, 0x4),
	                 (build_often, 0x3c, 0x4), (food, 0x40, 0x4), (shields, 0x44, 0x4), (pollution, 0x48, 0x4),
	                 (order, 0x4c, 0x8), (old_founding_year, 0x54, 0x4), (flip_grace, 0x58, 0x4), (culture_level, 0x5c, 0x4),
	                 (unknown_60, 0x60, 0x8), (diseased, 0x68, 0x1), (unknown_69, 0x69, 0x3), (draft_count, 0x6c, 0x4),
	                 (draft_unhappy_turns, 0x70, 0x4), (variants, 0x74, 0x18), (variants_too, 0x8c, 0x10),
	                 (resources, 0x9c, 0x4), (hud_drawn, 0xa0, 0x1), (unknown_a1, 0xa1, 0x3), (animation_id, 0xa4, 0x4),
	                 (unhappiness, 0xcc, 0x9), (unknown_d5, 0xd5, 0x3), (disease_kind, 0xd8, 0x4), (hud_icons, 0xf4, 0x24),
	                 (culture_income, 0x13c, 0x4), (culture, 0x140, 0x80), (propaganda_unhappy, 0x1c0, 0x4),
	                 (rush_unhappy_turns, 0x1c4, 0x4), (tile_yields, 0x1c8, 0xc), (queue_row, 0x1d4, 0x4),
	                 (rally_x, 0x1d8, 0x4), (rally_y, 0x1dc, 0x4), (name, 0x1e0, 0x18), (queue_count, 0x1f8, 0x4),
	                 (queue, 0x1fc, 0x48), (yields, 0x244, 0x30), (teleports, 0x36c, 0x4), (record_version, 0x370, 0x4),
	                 (timer_count, 0x374, 0x4), (extra_shields, 0x3b8, 0x4))
	static City from_list_item(IdItem item) {
		return civ3::containing<City>(item, static_cast<uint32_t>(offsetof(CityLayout, item_vtable)));
	}

	Field<uint8_t> timers_allocator() const { return timer_vector().allocator(); }
	Ptr<Field<int32_t>> timers() const { return timer_vector().first(); }
	Ptr<Field<int32_t>> timers_last() const { return timer_vector().last(); }
	Ptr<Field<int32_t>> timers_end() const { return timer_vector().end(); }

	// The CITY record's version the game writes. Reads skip the timers before
	// version 2 (and give one per improvement, 0), set CTPG up before 3 and
	// clear extra_shields before 4.
	static constexpr int32_t current_record_version = 4;

	// Bits of `status`: civil disorder (set by 0x004bdff0 with
	// CIVIL_DISORDER, cleared with CIVIL_DISORDER_OVER; C3X's
	// CSF_Civil_Disorder) and We Love the King Day (set by 0x004be440 with
	// WELOVEKING, cleared with WELOVEKINGOVER).
	enum Status : uint32_t { civil_disorder = 1, celebrating = 2 };

	// What `order` and the queue's entries are.
	enum OrderType : int32_t { nothing = 0, improvement = 1, unit = 2 };
	// The orders its production queue holds (`queue`).
	static constexpr int32_t queue_capacity = 9;

	// The vtable's slots (thiscall). The base's are pure from 0x14 on; the
	// derived class gives them, mostly the AI's. Arguments are by the `ret`.
	enum Slot : uint32_t {
		scalar_deleting_destructor = 0x00, // (flags)
		serialize = 0x04,                  // (write, bytes): DataIO's
		write = 0x08,                      // (bytes) -> bytes written, 0 on a failure
		read = 0x0c,                       // (bytes) -> bytes read, 0 on a failure
		record_size = 0x10,                // () -> the records' bytes
		sell_replaced_slot = 0x14,              // (): sells the improvements that a better one replaces
		ai_manage_slot = 0x18,                  // (): the AI's defence, drafts, rushes and upgrades
		best_attacker_slot = 0x1c,              // () -> the cheapest of the best attackers (strategy 0) it can build, or -1
		best_defender_slot = 0x20,              // (draftable, offence) -> the cheapest of the best defenders, or -1
		best_warship_slot = 0x24,               // () -> the cheapest of the best of strategy 8, or -1
		ai_keeps = 0x28,                   // (unit type) -> bool, whether a defender of the type stays in it [guess]
		enough_defenders_slot = 0x2c,           // () -> bool: as many defenders as it wants, fewer with no enemy near (ai_city_slots.cpp)
		has_polluted_tile_slot = 0x30,          // () -> bool: a tile of its area it controls has pollution or craters
		// () -> the tile of its area that it works (1 to 20) that
		// 0x0042b670 values least of its yield there, or 0: the one it
		// gives up first.
		worst_worked_tile_slot = 0x34,
		// (a): its citizens put to work anew: its specialists reset, its
		// tiles' work started and stopped (city_reset_specialists,
		// city_start_working_tile, city_stop_working_tile).
		assign_citizens_slot = 0x38,
		instruct_worker_slot = 0x3c,            // (x, y, exact, unit) -> a worker's state for its job on (x, y), or 0
		best_worker_tile_slot = 0x40,           // (unit, exact) -> the tile of its area a worker should work, 1 to 20, or 0
		tiles_without_jobs_slot = 0x44,         // (exact) -> the tiles of its area, landmass and territory with no worker's job
		supported_units_slot = 0x48,            // () -> the units of its owner of its id's ai_city [likely: whose home it is]
		rush_unit_slot = 0x4c,                  // (): its production chosen anew if need be, a unit of offence or defence rushed
		build_costliest_slot = 0x50,            // (): sets its production to the costliest it can build
		take_wonder_slot = 0x54,                // (): another city's wonder taken over, or its production chosen anew
		ai_set_production_slot = 0x58,          // (ask): the AI's choice of its production
		defenders_wanted_slot = 0x5c,           // () -> the defenders the AI wants in it
		is_metropolis_slot = 0x60,              // () -> bool: size above Rules::city_level_max_size[1] [likely]
		is_city_or_larger_slot = 0x64,          // () -> bool: above city_level_max_size[0] [likely]
		flag_needs_slot = 0x68,                 // (flags, holds, ships) -> bool: in a capture-the-flag game, its flags and ships
		counts_unit_slot = 0x6c,                // (unit, type) -> bool: a land defender, or a ship or aircraft with room
	};
	static constexpr uint32_t slot_count = 0x70 / 4;

	// What `yields` holds, recomputed each turn: the food its citizens eat,
	// the shields wasted and the commerce lost to corruption, the food over,
	// the shields and commerce left, the commerce's luxury, science and tax,
	// and the luxury, science and tax its specialists add.
	enum Yield : uint32_t {
		food_eaten = 0, shield_waste = 1, corruption = 2, food_surplus = 3, shields_net = 4, commerce_net = 5,
		luxury = 6, science = 7, tax = 8, specialist_luxury = 9, specialist_science = 10, specialist_tax = 11,
	};
	// The causes of `unhappiness` (C3X's names).
	enum Unhappiness : uint32_t {
		unhappy_no_reason = 0, unhappy_crowding = 1, unhappy_war_weariness = 2, unhappy_aggression = 3,
		unhappy_propaganda = 4, unhappy_draft = 5, unhappy_oppression = 6, unhappy_this_city_improvements = 7,
		unhappy_other_city_improvements = 8,
	};
	static constexpr uint32_t unhappy_causes = 9;

	CIV3_VIRTUAL(keeps_defender, ai_keeps, uint8_t(int32_t))
	CIV3_VIRTUAL(ai_manage, ai_manage_slot, void())
	CIV3_VIRTUAL(ai_set_production, ai_set_production_slot, void(uint32_t))
	CIV3_VIRTUAL(assign_citizens, assign_citizens_slot, void(uint32_t))
	CIV3_VIRTUAL(best_attacker, best_attacker_slot, int32_t())
	CIV3_VIRTUAL(best_defender, best_defender_slot, int32_t(uint32_t, uint32_t))
	CIV3_VIRTUAL(best_warship, best_warship_slot, int32_t())
	CIV3_VIRTUAL(best_worker_tile, best_worker_tile_slot, int32_t(Unit, uint32_t))
	CIV3_VIRTUAL(build_costliest, build_costliest_slot, void())
	// The AI tests the whole result (city_ai_counts_unit, 0x0042c210).
	CIV3_VIRTUAL(counts_unit, counts_unit_slot, uint32_t(Unit, int32_t))
	CIV3_VIRTUAL(defenders_wanted, defenders_wanted_slot, int32_t())
	CIV3_VIRTUAL(enough_defenders, enough_defenders_slot, uint8_t())
	CIV3_VIRTUAL(flag_needs, flag_needs_slot, uint8_t(gaddr<int32_t>, gaddr<uint8_t>, gaddr<uint8_t>))
	CIV3_VIRTUAL(has_polluted_tile, has_polluted_tile_slot, uint8_t())
	CIV3_VIRTUAL(instruct_worker, instruct_worker_slot, int32_t(int32_t, int32_t, uint32_t, Unit))
	CIV3_VIRTUAL(is_city_or_larger, is_city_or_larger_slot, uint32_t())
	CIV3_VIRTUAL(is_metropolis, is_metropolis_slot, uint32_t())
	CIV3_VIRTUAL(rush_unit, rush_unit_slot, void())
	CIV3_VIRTUAL(sell_replaced, sell_replaced_slot, void())
	CIV3_VIRTUAL(supported_units, supported_units_slot, int32_t())
	CIV3_VIRTUAL(take_wonder, take_wonder_slot, void())
	CIV3_VIRTUAL(tiles_without_jobs, tiles_without_jobs_slot, int32_t(uint32_t))
	CIV3_VIRTUAL(worst_worked_tile, worst_worked_tile_slot, int32_t())
};

// The game's cities by id (a static object, not the game's), and a city in
// it.
CIV3_GLOBAL(the_city_list, city_list, IdList);
inline City find_city(const IdList& cities, int32_t id) { return cities.at_address<City>(cities.object(id)); }
inline Citizen find_citizen(const IdList& citizens, int32_t id) { return citizens.at_address<Citizen>(citizens.object(id)); }

// A bitmap's bits (civ3/game/city_queries.cpp): bit i, of the byte at i >> 3
// (arithmetic, unchecked), whether it is set, and setting it or clearing it.
namespace bitmap {

bool contains(rc::Cpu& c, Bitmap bits, int32_t i);
// Its counts for `count` bits, and with `clear` its bits cleared.
void init(rc::Cpu& c, Bitmap bits, int32_t count, bool clear);
void set(rc::Cpu& c, Bitmap bits, int32_t i, bool on);

} // namespace bitmap

// The cities' queries (civ3/game/city_queries.cpp). An improvement a city
// "has" that its owner's government may have: built, or with `include_auto`
// among the owner's improvements its cities have without building them
// (PlayerHash), of all its cities or of the city's landmass. One is obsolete
// where the owner knows its obsolete_by tech.
namespace cities {

// Whether it has an improvement: -1, none, it has.
bool has_improvement(rc::Cpu& c, City city, int32_t building, bool include_auto);
// Whether the city has barracks (0x004ae0d0): a building of
// veteran_land_units its owner has not made obsolete.
uint32_t has_barracks(rc::Cpu& c, City city);
// Whether the screen's player can carry out espionage from the city's box
// (0x004b9e40).
uint8_t can_conduct_espionage(rc::Cpu& c, City city);
// Whether the improvement is obsolete for its owner.
bool improvement_obsolete(rc::Cpu& c, City city, int32_t building);
// Whether an improvement beats the best so far: more production, the
// same with less maintenance, or the same with less pollution.
bool improvement_beats(rc::Cpu& c, City city, int32_t building, int32_t production, int32_t maintenance, int32_t pollution);
// Whether it has a resource (a GOOD record's index): the city's own where
// its owner has no capital or it has no trade route to it, else one the
// owner imports or the city's own of an owner in the game.
bool has_resource(rc::Cpu& c, City city, int32_t resource);
// Whether one of its improvements that are not obsolete allows trade by air
// (an airport) or by water (a harbour).
bool can_trade_via_air(rc::Cpu& c, City city);
bool can_trade_via_water(rc::Cpu& c, City city);
// What an improvement costs it a turn: nothing for one its owner's cities
// have without building it, or for a commercial one where the owner has a
// wonder that pays for them, else its maintenance.
int32_t improvement_maintenance(rc::Cpu& c, City city, int32_t building);
// One of its three kinds of commerce a turn, two of its yields summed; with
// `science_age`, kind 1's (its science [likely]) a quarter more, truncated,
// while its owner's science age lasts.
int32_t net_commerce(rc::Cpu& c, City city, int32_t kind, bool science_age);
// Whether it works or controls the n-th tile around it (neighbor_offset's
// n, below 21): its own, one on the map in its owner's territory, and with
// `consider_enemies` none with a unit there that can attack or defend, that
// its owner takes for an enemy's and that is visible (is_visible_to for no
// player in particular, -1).
bool controls_tile(rc::Cpu& c, City city, int32_t n, bool consider_enemies);
// The improvement it needs to grow past its size, or -1: from the town's
// largest size an aqueduct, unless it has one that is not obsolete or fresh
// water, from the city's a hospital, unless it has one.
int32_t requires_improvement_to_grow(rc::Cpu& c, City city);
// Whether it can build a unit type: its owner can (with `passed_on` and
// `allow_kings`, the caller's dwords, which it passes on), with
// `exclude_upgradable` not one whose upgrade it can build (but a type that
// starts a golden age before its owner has had one), a sea unit on a sea of
// more than 20 tiles, with its resources, and an army with a wonder that
// builds them without a leader.
bool can_build_unit(rc::Cpu& c, City city, int32_t type, bool exclude_upgradable, int32_t passed_on,
                    uint32_t allow_kings);
// Whether it can build an improvement: its owner can (with `strict`, the
// caller's dword, whose low byte is the flag), one it does not have and that
// is not obsolete, with its resources (where flags say so on its own tiles)
// and the place, size and buildings it needs; with `strict` not a building
// that is not plain while it has shields towards an order of status 0x10;
// none its owner's cities have without building it.
bool can_build_improvement(rc::Cpu& c, City city, int32_t building, uint32_t strict);
// The defence bonus of its improvements: the largest of those that are not
// obsolete, twice that of one with a bombard_defence where the owner has a
// wonder that doubles them, and of those only in a town.
int32_t building_defence_bonus(rc::Cpu& c, City city);
// Of the improvements it has that are not obsolete for its owner: the sum
// of their naval power (a zone of control's against ships); whether one
// lets a special bombard strike it (Building::takes_special_bombard), one
// stops a stealth attack's choice of target in it; and the one of the most
// naval bombard defence that a ship's bombard destroys (-1 for none),
// `none_destroyed` cleared. (A unit's teleport from it: unit.h.)
int32_t naval_power(rc::Cpu& c, City city);
bool takes_special_bombard(rc::Cpu& c, City city);
bool stops_stealth_attack(rc::Cpu& c, City city);
int32_t naval_bombard_building(rc::Cpu& c, City city, gaddr<uint8_t> none_destroyed);
// A land bombard's: the improvement of a town that it destroys (-1 for
// none), with the same flag.
int32_t bombard_building(rc::Cpu& c, City city, gaddr<uint8_t> none_destroyed);
// The type a unit of `type` upgrades to in it, or -1.
int32_t upgrade_type(rc::Cpu& c, City city, int32_t type);
// Its HUD icons (the intelligence agency's, the capital's, a spy's and an
// embassy's): whether it has one, and their drawing at (x, y).
bool has_hud_icon(rc::Cpu& c, City city);
void draw_hud_icon(rc::Cpu& c, City city, Surface surface, int32_t x, int32_t y);
// The kind of the icon it drew at (x, y), but the capital's, or -1; the
// third argument is unread.
int32_t hud_icon_at(rc::Cpu& c, City city, int32_t x, int32_t y, uint32_t unread);
// Its picture on `surface` (0x004bfbf0), centred on (x, y), of its era,
// culture group and level: 0 to 2 by its size against the scenario's
// sizes, a level higher for its owner's capital (at most 2), and 3 for a
// level 0 city with a defence against bombards but no size level; the
// sprite drawn scaled by `shift` with its two flags. The fourth argument
// is not read.
void draw_framed(rc::Cpu& c, City city, Surface surface, int32_t x, int32_t y, uint32_t unused, uint32_t a5,
                 uint32_t a6, int32_t shift);
// A teleport from it this turn; the argument is not read.
void count_teleport(rc::Cpu& c, City city, Unit unused);

// Its yields, corruption and happiness (civ3/game/city_yields.cpp).
// A tile's food, shields or commerce (kinds 0 to 2, else 0) for the city's
// owner, as the map's yields give them for the tile's terrain.
int32_t tile_yield_at(rc::Cpu& c, City city, int32_t kind, int32_t x, int32_t y);
// The yields of its tiles (its own and those of its area it works), the food
// its citizens eat, then its production, commerce and happiness.
void recompute_yields_and_happiness(rc::Cpu& c, City city);
// The shields its tiles yield less waste, with its buildings' bonuses.
void recompute_production(rc::Cpu& c, City city);
// The commerce of its tiles and tourism less corruption, shared out by its
// owner's rates, with its buildings' bonuses; and its specialists' commerce.
void recompute_commerce(rc::Cpu& c, City city);
// Its citizens' moods, from its buildings, luxuries, police, the draft and
// war, and the causes of their unhappiness.
void recompute_happiness(rc::Cpu& c, City city);
// The share of a yield that corruption (or waste) takes; `reduced` is the
// shields' (status bits 0 and 1 reduce it).
int32_t corrupted_yield(rc::Cpu& c, City city, int32_t yield, bool reduced);
// Adds the contentment of its buildings and of those of its owner's other
// cities to `content`; the second count is passed and not read.
void add_happiness_from_buildings(rc::Cpu& c, City city, gaddr<int32_t> content, gaddr<int32_t> unused);

// Its pollution and culture (civ3/game/city_pollution.cpp,
// city_culture.cpp). Its citizens' pollution, of
// those over the city's largest size, and its buildings', each 1 with a
// building that removes or reduces it, and their sum.
int32_t pollution_from_population(rc::Cpu& c, City city);
int32_t pollution_from_buildings(rc::Cpu& c, City city);
int32_t total_pollution(rc::Cpu& c, City city);
// Its level by its size (0x00427540): a town (0) up to the RULE's
// city_level_max_size[0], a city (1) up to its [1], else a metropolis (2).
int32_t size_level(rc::Cpu& c, City city);
// With a chance of the pollution in a hundred, pollution on a tile of its
// area that is not water, and the message for the screen's player.
void spawn_pollution(rc::Cpu& c, City city);
// The culture its buildings earn it a turn.
void recompute_culture_income(rc::Cpu& c, City city);
// That income, then, but for a government of no culture or a xenophobic
// one's city of too few of its race, the culture of its buildings and its
// owner's in it gathered, and its cultural level recomputed.
void update_culture(rc::Cpu& c, City city);

// Its production and growth (civ3/game/city_production.cpp). The turns an
// order takes at its production, at least 1 (9999 without production), with
// `use_stored` from the shields it has.
int32_t turns_to_build(rc::Cpu& c, City city, int32_t type, int32_t id, bool use_stored);
// Changes its order; `ask`'s byte has the screen's player confirm it, and
// the whole dword is the cost of an order of no known type.
void set_production(rc::Cpu& c, City city, int32_t type, int32_t id, uint32_t ask);
// Completes its unit, or its improvement, where it has the shields.
void spawn_unit_if_done(rc::Cpu& c, City city);
void add_building_if_done(rc::Cpu& c, City city);
// Adds (`add` not 0) or removes an improvement, and what goes with it;
// `quiet`'s byte shows nothing, and its dword is passed to a free tech's
// unlocking.
void add_or_remove_improvement(rc::Cpu& c, City city, int32_t building, uint32_t add, uint32_t quiet);
// Grows by `count` citizens of a race (the owner's for -1).
void add_population(rc::Cpu& c, City city, int32_t count, int32_t race);

// Its order (civ3/game/city_orders.cpp): its type and id into the
// pointers that are not null; the shields of `extra_shields` that go toward
// an improvement; the shields toward it, at least 0; what it costs its owner
// (nothing for none); the turns an order takes at its production; and the
// city screen opened on it, `opener` passed on.
gaddr<int32_t> get_order(rc::Cpu& c, City city, gaddr<int32_t> type, gaddr<int32_t> id);
int32_t order_extra_shields(rc::Cpu& c, City city);
int32_t shields_toward_order(rc::Cpu& c, City city);
int32_t order_cost(rc::Cpu& c, City city);
int32_t order_turns(rc::Cpu& c, City city, gaddr<CityOrder> order, bool use_stored);
void zoom_to(rc::Cpu& c, City city, int32_t opener);
// Its production queue: an entry set (op 1, the count grown where it is at
// or past it) or removed (op 0); the first entry it can build made its
// order, those before it dropped; and an entry added at an index (-1 its
// end), whether it was.
enum QueueOp : int32_t { queue_remove = 0, queue_put = 1 };
void queue_set(rc::Cpu& c, City city, int32_t type, int32_t id, int32_t index, int32_t op);
bool next_in_queue(rc::Cpu& c, City city);
// Whether its queue holds (type, id) (0x004b31e0).
bool queue_has(rc::Cpu& c, City city, int32_t type, int32_t id);
bool queue_add(rc::Cpu& c, City city, int32_t type, int32_t id, int32_t index, bool insert);

// Its citizens (civ3/game/citizens.cpp): those that resist, of a race
// or of any (-1); all of them; those of a race; its specialists of a CTZN
// record; those in a mood (Citizen::Mood); and its workers that work no
// tile, neither resisting nor specialists.
int32_t resisting_citizens(rc::Cpu& c, City city, int32_t race);
int32_t citizen_count(rc::Cpu& c, City city);
int32_t count_citizens_of_race(rc::Cpu& c, City city, int32_t race);
int32_t specialists_of(rc::Cpu& c, City city, int32_t worker_type);
int32_t citizens_in_mood(rc::Cpu& c, City city, int32_t mood);
int32_t idle_workers(rc::Cpu& c, City city);
// Its citizens of its owner's race over all of them, 1 for none.
double nationals_share(rc::Cpu& c, City city);
// The citizen that works the city's tile `tile` (an index of its 21), one
// of its workers that are no specialists, or none.
Citizen worker_of_tile(rc::Cpu& c, City city, uint32_t tile);

// More of its queries (civ3/game/city_queries.cpp): its improvements that
// are not obsolete with a flag; whether it has an improvement that a
// bombardment can destroy (no wonder, palace, aqueduct or hospital), any or
// that one; an improvement's cost in gold, and the quarter of its cost that
// a sale puts toward the order with a tech of flag 0x40 where the order is
// none or a plain improvement; whether shields from outside (a sale, a
// worker's job) go toward its order; the commerce a building draws in
// tourists; the gold of its wealth; the defences of its improvements against
// a bombardment (a town's only), a naval one and aircraft; whether it is a
// walled town; whether its trade reaches its owner's capital; the largest
// sea next to it; whether one of the eight tiles round it is of the
// landmass `sea`; whether the n-th tile around it is in its area; and its
// specialists' and its rates' commerce of a kind (as net_commerce).
int32_t count_improvements_with_flag(rc::Cpu& c, City city, uint32_t flag);
bool has_improvements(rc::Cpu& c, City city);
bool has_unprotected_improvement(rc::Cpu& c, City city, int32_t b);
int32_t improvement_gold(rc::Cpu& c, City city, int32_t b);
int32_t improvement_shields(rc::Cpu& c, City city, int32_t b);
bool can_take_outside_shields(rc::Cpu& c, City city, int32_t unused);
int32_t tourism(rc::Cpu& c, City city, int32_t b);
int32_t wealth_income(rc::Cpu& c, City city);
int32_t bombard_defence(rc::Cpu& c, City city);
bool is_walled_town(rc::Cpu& c, City city);
int32_t naval_bombard_defence(rc::Cpu& c, City city);
int32_t air_defence(rc::Cpu& c, City city);
bool reaches_capital(rc::Cpu& c, City city);
int32_t largest_adjacent_sea(rc::Cpu& c, City city);
bool on_sea(rc::Cpu& c, City city, int32_t sea);
bool tile_in_area(rc::Cpu& c, City city, int32_t n);
int32_t specialist_commerce(rc::Cpu& c, City city, int32_t kind, bool science_age);
int32_t rate_commerce(rc::Cpu& c, City city, int32_t kind, bool science_age);

// Its citizens at work (civ3/game/city_tiles.cpp): its tiles' yields with
// those of the n-th tile around it added or taken; the food its citizens
// eat and the food over; that and its production, commerce and happiness
// anew; up to `count` specialists made workers again, `first` first, and
// how many; a worker made a specialist of a kind (-1 the best); a worker
// put to work the n-th tile, and the worker of that tile let go of it.
void add_or_remove_tile_yield(rc::Cpu& c, City city, int32_t n, bool add);
void update_food_consumption(rc::Cpu& c, City city);
void recompute_food_and_yields(rc::Cpu& c, City city);
int32_t reset_specialists(rc::Cpu& c, City city, int32_t count, int32_t first);
bool make_specialist(rc::Cpu& c, City city, Citizen z, int32_t kind);
// The kind of specialist of the highest yield `k` (0 luxury) that its owner
// has the tech of; whether a worker can be made one (with `any`, whether
// one does not resist and is no specialist); up to `count` made, the
// count made; and entertainers made while its unhappy outnumber its happy.
int32_t best_specialist(rc::Cpu& c, City city, int32_t k);
bool can_add_specialist(rc::Cpu& c, City city, bool any);
int32_t add_specialists(rc::Cpu& c, City city, int32_t count, bool any, int32_t kind);
void restore_order(rc::Cpu& c, City city);
bool start_working_tile(rc::Cpu& c, City city, int32_t n);
bool stop_working_tile(rc::Cpu& c, City city, int32_t n);
void set_tile_worked(rc::Cpu& c, City city, int32_t n, bool worked);

// The steps of its happiness (civ3/game/city_moods.cpp): its citizens'
// first moods by its owner's difficulty; the content faces of the wars
// that others started, to `happy` (the second count); the unhappy faces of
// war weariness and of its citizens of an enemy's nation, taken from it; up to `n` citizens of
// one mood put in another, and how many; and how many of its owner's other
// cities on its landmass have a building.
void set_base_moods(rc::Cpu& c, City city);
void add_war_happiness(rc::Cpu& c, City city, gaddr<int32_t> unused, gaddr<int32_t> happy);
void add_war_weariness(rc::Cpu& c, City city, gaddr<int32_t> unused, gaddr<int32_t> happy);
void add_nationality_unhappiness(rc::Cpu& c, City city, gaddr<int32_t> unused, gaddr<int32_t> happy);
int32_t change_moods(rc::Cpu& c, City city, int32_t n, int32_t from, int32_t to);
int32_t count_on_continent(rc::Cpu& c, City city, int32_t b);

// Parts of its turn (civ3/game/city_upkeep.cpp): the experience of a unit
// of a type it makes, regular or veteran by its buildings; its resistance
// quelled by its units; and the units its buildings make.
int32_t unit_experience(rc::Cpu& c, City city, gaddr<biq::UnitType> type);
void quell_resistance(rc::Cpu& c, City city);
void produce_units(rc::Cpu& c, City city);
// An improvement lost (civ3/game/city_raze.cpp): destroyed by another
// `player`, or sold by its owner for want of gold; and the shields toward
// its order set, at most the order's cost.
bool destroy_building(rc::Cpu& c, City city, int32_t player);
void set_shields(rc::Cpu& c, City city, int32_t shields);
// The rally point of its owner's cities on its landmass (civ3/game/city_orders.cpp).
void set_landmass_rally(rc::Cpu& c, City city, int32_t x, int32_t y);
// The AI city's slots (civ3/game/ai_city_slots.cpp, City::Slot's), and the
// value of a tile it could work, short of `food_needed` food.
int32_t ai_tile_value(rc::Cpu& c, City city, int32_t x, int32_t y, int32_t food_needed);
bool ai_keeps(rc::Cpu& c, City city, int32_t type);
bool ai_enough_defenders(rc::Cpu& c, City city);
bool ai_has_polluted_tile(rc::Cpu& c, City city);
int32_t worst_worked_tile(rc::Cpu& c, City city);
void assign_citizens(rc::Cpu& c, City city, uint32_t keep);
int32_t ai_tiles_without_jobs(rc::Cpu& c, City city, uint32_t exact);
int32_t supported_units(rc::Cpu& c, City city);
void ai_rush_unit(rc::Cpu& c, City city);
void ai_take_wonder(rc::Cpu& c, City city);
bool ai_counts_unit(rc::Cpu& c, City city, Unit unit, int32_t type);
bool ai_flags(rc::Cpu& c, City city, gaddr<int32_t> flags, gaddr<uint8_t> holds, gaddr<uint8_t> ships);
// Whether it switches its production to (type, id), the screen's player
// asked where it loses shields (civ3/game/city_wonders.cpp).
bool confirm_production_switch(rc::Cpu& c, City city, int32_t type, int32_t id);
// The splash of wonder `building` built in `city` (civ3/game/city_wonders.cpp),
// on the splash's window `self`.
void wonder_movie_play(rc::Cpu& c, WonderSplash self, int32_t building, City city);
// The splash's key, button, idle, pointer's move and click (its vtable's
// slots 0x8c, 0xd4, 0x118, 0x6c, 0x74 and 0x80).
int32_t wonder_movie_key(rc::Cpu& c, WonderSplash self, uint32_t modifiers, int32_t key);
void wonder_movie_button(rc::Cpu& c, WonderSplash self, int32_t id);
int32_t wonder_movie_idle(rc::Cpu& c, WonderSplash self);
void wonder_movie_mouse_move(rc::Cpu& c, WonderSplash self, int32_t x, int32_t y);
void wonder_movie_click(rc::Cpu& c, WonderSplash self, int32_t x, int32_t y);
// The popup of (type, id) done and the choice of what the city builds next
// (0x004b8740, civ3/game/city_wonders.cpp).
void show_production_done(rc::Cpu& c, City city, int32_t type, int32_t id);

// Drafting and hurrying (civ3/game/city_hurry.cpp). Whether the city can
// draft (`citizen` of the owner's race, or none), and the draft: true if it
// made a unit.
bool can_draft(rc::Cpu& c, City city, Citizen citizen);
bool draft(rc::Cpu& c, City city);
// The AI's price of a rush by `reason`, of `n` gold (kind 0) or citizens
// (kind 1); the citizens that rushing its order takes, the AI's price by
// `reason`.
int32_t hurry_price(rc::Cpu& c, City city, int32_t n, int32_t kind, int32_t reason);
int32_t hurry_citizens(rc::Cpu& c, City city, int32_t reason);
// Whether it can rush its order, the screen's player told why not or asked
// to pay; and the rush where it can.
bool can_hurry(rc::Cpu& c, City city, int32_t reason);
// The rush paid, in citizens or gold by the government's hurrying.
void pay_hurry(rc::Cpu& c, City city, int32_t reason);
void hurry(rc::Cpu& c, City city, int32_t reason);

// Its founding (civ3/game/city_founding.cpp). A new city's set-up, at its id
// and place, of its owner: its name (`name`, or for none or an empty one the
// owner's next), its fields, its governor and grace from the culture flip,
// its area's tiles marked, a first city its owner's capital with the palace
// (and an AI's its free units), the borders recomputed with
// `recompute_borders`, a citizen of `race` (the owner's for -1), a colony,
// airbase, radar tower or outpost off its tile, and its variants drawn.
void set_up(rc::Cpu& c, City city, int32_t id, int32_t x, int32_t y, int32_t owner, int32_t race,
            gaddr<const char> name, bool recompute_borders);
// Its turns of grace from the culture flip, and at least as many for the
// cities of other players among the 76 tiles around it.
void set_flip_grace(rc::Cpu& c, City city, int32_t turns);
// Its governor's settings and kinds of builds: for a person's city outside
// a network game, its owner's capital's with the preference, else the
// preferences'; else its owner's civilization's.
void set_default_governor(rc::Cpu& c, City city);
// Its citizens' list emptied, its citizens handed to the deferred deletion,
// and given its starting slots, as the CITY record's read and the set-up do
// it; the calls `depth` below c.esp.
void renew_citizens(rc::Cpu& c, uint32_t depth, City city);

// Its change of owner (civ3/game/city_capture.cpp). Its citizens under
// `taker`, which took it from `loser`: `involuntary` (and not `converted`)
// those that resist the taker, which the screen player hears of as the owner
// (RESISTERS); else the loser's nationals take the taker's race. Its
// animation off the map, and its id cleared: with `force`, or for any but a
// kind 0xb with CTPG's byte set.
void capture_citizens(rc::Cpu& c, City city, int32_t taker, int32_t loser, bool involuntary, bool converted);
void release_animation(rc::Cpu& c, City city, bool force);
// Its animation of `kind` set up on its tile (0x004c0ac0,
// civ3/game/city_upkeep.cpp), from a frame at random where `random_start`;
// the third argument is not read.
void animation_setup(rc::Cpu& c, City city, int32_t kind, bool random_start, uint32_t unread);

// Its disasters (civ3/game/city_disasters.cpp): its disease's turn
// (0x004b45a0) and the screen's player's popup of it (0x004b40d0, whose first
// argument is not read), and its nuclear plants' meltdown (0x004b4970).
void disease(rc::Cpu& c, City city);
void disease_popup(rc::Cpu& c, City city, uint32_t unread, int32_t terrain);
void meltdown(rc::Cpu& c, City city);
// Its civil disorder's turn (0x004bdff0) and its celebration's (0x004be440),
// civ3/game/city_disorder.cpp.
void disorder(rc::Cpu& c, City city);
void celebration(rc::Cpu& c, City city);
// Its food's turn: its store, starvation and growth (0x004b2030,
// civ3/game/city_growth.cpp).
void grow(rc::Cpu& c, City city);
// Its turn's upkeep (0x004be970, civ3/game/city_upkeep.cpp).
void do_upkeep(rc::Cpu& c, City city);
// Its cultural level from its owner's culture in it (0x004b0c60,
// civ3/game/city_culture.cpp).
void recompute_cultural_level(rc::Cpu& c, City city, bool force, bool quiet, bool keep_borders);
// Its production's turn: shields toward its order, and what is done made
// (0x004b9950, civ3/game/city_production.cpp).
void do_production(rc::Cpu& c, City city);

// The culture flip (civ3/game/city_flip.cpp), its test each turn: its grace
// counted down, or with the game's cultural conversions, for a city that is
// not its owner's capital, each other player's claim on it (its citizens and
// resisters of the player's race and the player's territory around it, by
// its disorder or celebration, the two players' culture and the units that
// quell it) against a draw by the distances from the two capitals, and the
// city offered to the first that wins it (players::capture_city). Whether it
// went over.
bool culture_flip(rc::Cpu& c, City city);

// Its razing and losses (civ3/game/city_raze.cpp). Razed by `player` (C3X's
// City_raze): its citizens and its owner's orders of it, its ships and
// aircraft on its tile, its place in the players' cities by landmass and the
// units' cities, its owner's capital and spaceship, its buildings, area and
// counts, its slot and trade routes, its tile's road and railroad without
// their techs, the borders, the replay, its unhappiness to the nearest of its
// owner's cities where the owner razes it, and unless `ending` (a player's
// end, which razes its cities) its owner's end checked.
void raze(rc::Cpu& c, City city, int32_t player, bool ending);
// Takes `count` of its citizens, each drawn at random among those of a race
// (any for -1), with its tiles' yields, food and happiness anew; with
// `count_nationals` each counted against its city's owner by its nation's
// player (relations' 17th). The number taken.
int32_t remove_population(rc::Cpu& c, City city, int32_t count, int32_t race, bool count_nationals);
// The citizens a government that forces resettlement takes from a city of
// its player's (cdecl, civ3/game/player_government.cpp): 3, 2 or 1 by its
// size's level, but one at least that it keeps.
void force_resettlement(rc::Cpu& c, City city);
// Its turn of the plague, and the plague's end in it
// (civ3/game/world_turn.cpp).
void plague_turn(rc::Cpu& c, City city);
void plague_end(rc::Cpu& c, City city);
// The plague caught (civ3/game/world_turn.cpp): infected, a citizen lost,
// and the screen player told.
void catch_plague(rc::Cpu& c, City city);
// Sells an improvement: its owner gets its cost over the RULE's shield cost
// in gold, and with a tech of flag 0x40 a quarter of its cost goes into an
// order that is not an improvement other than a plain one (with
// `set_status`'s byte, status bit 4 set). `set_status`'s whole dword is the
// cost of an order of no known type.
void sell_improvement(rc::Cpu& c, City city, int32_t building, uint32_t set_status);
// Its ships and aircraft on its tile despawned, for `player`.
void despawn_sea_and_air_units(rc::Cpu& c, City city, int32_t player);

} // namespace cities

// A citizen under a player: owner_race and
// owner_turn that player's race and the turn, or for its own nationality
// -1 and its resistance ended; and its resistance begun or ended, with its
// city's tiles and specialists, and RESISTANCEENDS to the city's owner on
// the screen once none resists.
namespace citizens {

// Whether it is a specialist: of another CTZN record than the scenario's
// default citizen (civ3/game/citizens.cpp).
bool is_specialist(rc::Cpu& c, Citizen z);
// A new citizen's fields: its slot, city and race, the turn, a draw of two,
// the default citizen's kind, content, working nothing and of no other
// owner; and a new citizen put in a city's list, its slot into `id` unless
// that is null (civ3/game/city_tiles.cpp).
void init(rc::Cpu& c, Citizen z, int32_t index, int32_t city_id, int32_t race);
Citizen add_to(rc::Cpu& c, IdList list, gaddr<int32_t> id);
// Its resistance anew, `first` for one just conquered, and its status
// after; and its taking of its owner's race (civ3/game/citizens.cpp).
uint8_t update_resistance(rc::Cpu& c, Citizen z, bool first);
bool assimilate(rc::Cpu& c, Citizen z);
void set_owner(rc::Cpu& c, Citizen z, int32_t player);
void set_resisting(rc::Cpu& c, Citizen z, bool resisting);

// Its tip: its kind's name and its nation's in the citizens' art's
// template of its mood, or a specialist's.
void set_tip(rc::Cpu& c, Citizen z);
} // namespace citizens

} // namespace civ3

CIV3_NATIVE(thiscall, civ3::bitmap::contains, bitmap_contains);
CIV3_NATIVE(thiscall, civ3::bitmap::set, bitmap_set);
CIV3_NATIVE(thiscall, civ3::bitmap::init, bitmap_init);
CIV3_NATIVE(thiscall, civ3::cities::has_improvement, city_has_improvement);
CIV3_NATIVE(thiscall, civ3::cities::size_level, city_size_level);
CIV3_NATIVE(thiscall, civ3::cities::improvement_obsolete, city_improvement_obsolete);
CIV3_NATIVE(thiscall, civ3::cities::improvement_beats, city_improvement_beats);
CIV3_NATIVE(thiscall, civ3::cities::has_resource, city_has_resource);
CIV3_NATIVE(thiscall, civ3::cities::can_trade_via_air, city_can_trade_via_air);
CIV3_NATIVE(thiscall, civ3::cities::can_trade_via_water, city_can_trade_via_water);
CIV3_NATIVE(thiscall, civ3::cities::improvement_maintenance, city_improvement_maintenance);
CIV3_NATIVE(thiscall, civ3::cities::net_commerce, city_net_commerce);
CIV3_NATIVE(thiscall, civ3::cities::controls_tile, city_controls_tile);
CIV3_NATIVE(thiscall, civ3::cities::requires_improvement_to_grow, city_requires_improvement_to_grow);
CIV3_NATIVE(thiscall, civ3::cities::can_build_unit, city_can_build_unit);
CIV3_NATIVE(thiscall, civ3::cities::can_build_improvement, city_can_build_improvement);
CIV3_NATIVE(thiscall, civ3::cities::building_defence_bonus, city_building_defence_bonus);
CIV3_NATIVE(thiscall, civ3::cities::naval_power, city_naval_power);
CIV3_NATIVE(thiscall, civ3::cities::takes_special_bombard, city_takes_special_bombard);
CIV3_NATIVE(thiscall, civ3::cities::stops_stealth_attack, city_stops_stealth_attack);
CIV3_NATIVE(thiscall, civ3::cities::naval_bombard_building, city_naval_bombard_building);
CIV3_NATIVE(thiscall, civ3::cities::count_teleport, city_count_teleport);
CIV3_NATIVE(thiscall, civ3::cities::tile_yield_at, city_tile_yield_at);
CIV3_NATIVE(thiscall, civ3::cities::recompute_yields_and_happiness, city_recompute_yields_and_happiness);
CIV3_NATIVE(thiscall, civ3::cities::recompute_production, city_recompute_production);
CIV3_NATIVE(thiscall, civ3::cities::recompute_commerce, city_recompute_commerce);
CIV3_NATIVE(thiscall, civ3::cities::recompute_happiness, city_recompute_happiness);
CIV3_NATIVE(thiscall, civ3::cities::corrupted_yield, city_compute_corrupted_yield);
CIV3_NATIVE(thiscall, civ3::cities::add_happiness_from_buildings, city_add_happiness_from_buildings);
CIV3_NATIVE(thiscall, civ3::cities::pollution_from_population, city_pollution_from_population);
CIV3_NATIVE(thiscall, civ3::cities::pollution_from_buildings, city_pollution_from_buildings);
CIV3_NATIVE(thiscall, civ3::cities::total_pollution, city_total_pollution);
CIV3_NATIVE(thiscall, civ3::cities::spawn_pollution, city_spawn_pollution);
CIV3_NATIVE(thiscall, civ3::cities::recompute_culture_income, city_recompute_culture_income);
CIV3_NATIVE(thiscall, civ3::cities::update_culture, city_update_culture);
CIV3_NATIVE(thiscall, civ3::cities::turns_to_build, city_turns_to_build);
CIV3_NATIVE(thiscall, civ3::cities::set_production, city_set_production);
CIV3_NATIVE(thiscall, civ3::cities::spawn_unit_if_done, city_spawn_unit_if_done);
CIV3_NATIVE(thiscall, civ3::cities::add_building_if_done, city_add_building_if_done);
CIV3_NATIVE(thiscall, civ3::cities::add_or_remove_improvement, city_add_or_remove_improvement);
CIV3_NATIVE(thiscall, civ3::cities::add_population, city_add_population);
CIV3_NATIVE(thiscall, civ3::cities::get_order, city_get_order);
CIV3_NATIVE(thiscall, civ3::cities::order_extra_shields, city_order_extra_shields);
CIV3_NATIVE(thiscall, civ3::cities::shields_toward_order, city_shields_toward_order);
CIV3_NATIVE(thiscall, civ3::cities::order_cost, city_order_cost);
CIV3_NATIVE(thiscall, civ3::cities::order_turns, city_order_turns);
CIV3_NATIVE(thiscall, civ3::cities::zoom_to, city_zoom_to);
CIV3_NATIVE(thiscall, civ3::cities::queue_set, city_queue_set);
CIV3_NATIVE(thiscall, civ3::cities::next_in_queue, city_next_in_queue);
CIV3_NATIVE(thiscall, civ3::cities::queue_has, city_queue_has);
CIV3_NATIVE(thiscall, civ3::cities::queue_add, city_queue_add);
CIV3_NATIVE(thiscall, civ3::cities::resisting_citizens, city_resisting_citizens);
CIV3_NATIVE(thiscall, civ3::cities::citizen_count, city_citizen_count);
CIV3_NATIVE(thiscall, civ3::cities::count_citizens_of_race, city_count_citizens_of_race);
CIV3_NATIVE(thiscall, civ3::cities::has_barracks, city_has_barracks);
CIV3_NATIVE(thiscall, civ3::cities::can_conduct_espionage, city_can_conduct_espionage);
CIV3_NATIVE(thiscall, civ3::cities::specialists_of, city_specialists_of);
CIV3_NATIVE(thiscall, civ3::cities::citizens_in_mood, city_citizens_in_mood);
CIV3_NATIVE(thiscall, civ3::cities::idle_workers, city_idle_workers);
CIV3_NATIVE(thiscall, civ3::cities::nationals_share, city_nationals_share);
CIV3_NATIVE(thiscall, civ3::cities::worker_of_tile, city_worker_of_tile);
CIV3_NATIVE(thiscall, civ3::citizens::is_specialist, citizen_is_specialist);
CIV3_NATIVE(thiscall, civ3::citizens::update_resistance, citizen_update_resistance);
CIV3_NATIVE(thiscall, civ3::citizens::assimilate, citizen_assimilate);
CIV3_NATIVE(thiscall, civ3::cities::count_improvements_with_flag, city_count_improvements_with_flag);
CIV3_NATIVE(thiscall, civ3::cities::has_improvements, city_has_improvements);
CIV3_NATIVE(thiscall, civ3::cities::has_unprotected_improvement, city_has_unprotected_improvement);
CIV3_NATIVE(thiscall, civ3::cities::improvement_gold, city_improvement_gold);
CIV3_NATIVE(thiscall, civ3::cities::improvement_shields, city_improvement_shields);
CIV3_NATIVE(thiscall, civ3::cities::can_take_outside_shields, city_can_take_outside_shields);
CIV3_NATIVE(thiscall, civ3::cities::tourism, city_tourism);
CIV3_NATIVE(thiscall, civ3::cities::wealth_income, city_wealth_income);
CIV3_NATIVE(thiscall, civ3::cities::bombard_defence, city_bombard_defence);
CIV3_NATIVE(thiscall, civ3::cities::is_walled_town, city_is_walled_town);
CIV3_NATIVE(thiscall, civ3::cities::naval_bombard_defence, city_naval_bombard_defence);
CIV3_NATIVE(thiscall, civ3::cities::air_defence, city_air_defence);
CIV3_NATIVE(thiscall, civ3::cities::reaches_capital, city_reaches_capital);
CIV3_NATIVE(thiscall, civ3::cities::largest_adjacent_sea, city_largest_adjacent_sea);
CIV3_NATIVE(thiscall, civ3::cities::on_sea, city_on_sea);
CIV3_NATIVE(thiscall, civ3::cities::tile_in_area, city_tile_in_area);
CIV3_NATIVE(thiscall, civ3::cities::specialist_commerce, city_specialist_commerce);
CIV3_NATIVE(thiscall, civ3::cities::rate_commerce, city_rate_commerce);
CIV3_NATIVE(thiscall, civ3::cities::add_or_remove_tile_yield, city_add_or_remove_tile_yield);
CIV3_NATIVE(thiscall, civ3::cities::update_food_consumption, city_update_food_consumption);
CIV3_NATIVE(thiscall, civ3::cities::recompute_food_and_yields, city_recompute_food_and_yields);
CIV3_NATIVE(thiscall, civ3::cities::reset_specialists, city_reset_specialists);
CIV3_NATIVE(thiscall, civ3::cities::make_specialist, city_make_specialist);
CIV3_NATIVE(thiscall, civ3::cities::best_specialist, best_specialist);
CIV3_NATIVE(thiscall, civ3::cities::can_add_specialist, city_can_add_specialist);
CIV3_NATIVE(thiscall, civ3::cities::add_specialists, city_add_specialists);
CIV3_NATIVE(thiscall, civ3::cities::restore_order, city_restore_order);
CIV3_NATIVE(thiscall, civ3::cities::start_working_tile, city_start_working_tile);
CIV3_NATIVE(thiscall, civ3::cities::set_tile_worked, city_set_tile_worked);
CIV3_NATIVE(thiscall, civ3::cities::stop_working_tile, city_stop_working_tile);
CIV3_NATIVE(thiscall, civ3::citizens::init, citizen_init);
CIV3_NATIVE(thiscall, civ3::citizens::add_to, citizen_list_add);
CIV3_NATIVE(thiscall, civ3::cities::set_base_moods, city_set_base_moods);
CIV3_NATIVE(thiscall, civ3::cities::add_war_happiness, city_add_war_happiness);
CIV3_NATIVE(thiscall, civ3::cities::add_war_weariness, city_add_war_weariness);
CIV3_NATIVE(thiscall, civ3::cities::add_nationality_unhappiness, city_add_nationality_unhappiness);
CIV3_NATIVE(thiscall, civ3::cities::change_moods, city_change_moods);
CIV3_NATIVE(thiscall, civ3::cities::count_on_continent, city_count_on_continent);
CIV3_NATIVE(thiscall, civ3::cities::unit_experience, city_unit_experience);
CIV3_NATIVE(thiscall, civ3::cities::quell_resistance, city_quell_resistance);
CIV3_NATIVE(thiscall, civ3::cities::produce_units, city_produce_units);
CIV3_NATIVE(thiscall, civ3::cities::bombard_building, city_bombard_building);
CIV3_NATIVE(thiscall, civ3::cities::upgrade_type, city_upgrade_type);
CIV3_NATIVE(thiscall, civ3::cities::has_hud_icon, city_has_hud_icon);
CIV3_NATIVE(thiscall, civ3::cities::draw_hud_icon, city_draw_hud_icon);
CIV3_NATIVE(thiscall, civ3::cities::hud_icon_at, city_hud_icon_at);
CIV3_NATIVE(thiscall, civ3::cities::draw_framed, city_draw_framed);
CIV3_NATIVE(thiscall, civ3::cities::destroy_building, city_destroy_building);
CIV3_NATIVE(thiscall, civ3::cities::set_shields, city_set_shields);
CIV3_NATIVE(thiscall, civ3::cities::set_landmass_rally, city_set_landmass_rally);
CIV3_NATIVE(thiscall, civ3::cities::ai_tile_value, city_ai_tile_value);
CIV3_NATIVE(thiscall, civ3::cities::ai_keeps, city_ai_keeps);
CIV3_NATIVE(thiscall, civ3::cities::ai_enough_defenders, city_ai_enough_defenders);
CIV3_NATIVE(thiscall, civ3::cities::ai_has_polluted_tile, city_ai_has_polluted_tile);
CIV3_NATIVE(thiscall, civ3::cities::worst_worked_tile, city_worst_worked_tile);
CIV3_NATIVE(thiscall, civ3::cities::assign_citizens, city_assign_citizens);
CIV3_NATIVE(thiscall, civ3::cities::ai_tiles_without_jobs, city_ai_tiles_without_jobs);
CIV3_NATIVE(thiscall, civ3::cities::supported_units, city_supported_units);
CIV3_NATIVE(thiscall, civ3::cities::ai_rush_unit, city_ai_rush_unit);
CIV3_NATIVE(thiscall, civ3::cities::ai_take_wonder, city_ai_take_wonder);
CIV3_NATIVE(thiscall, civ3::cities::ai_counts_unit, city_ai_counts_unit);
CIV3_NATIVE(thiscall, civ3::cities::ai_flags, city_ai_flags);
CIV3_NATIVE(thiscall, civ3::cities::confirm_production_switch, city_confirm_production_switch);
CIV3_NATIVE(thiscall, civ3::cities::wonder_movie_play, wonder_movie_play);
CIV3_NATIVE(thiscall, civ3::cities::wonder_movie_key, wonder_movie_key);
CIV3_NATIVE(thiscall, civ3::cities::wonder_movie_button, wonder_movie_button);
CIV3_NATIVE(thiscall, civ3::cities::wonder_movie_idle, wonder_movie_idle);
CIV3_NATIVE(thiscall, civ3::cities::wonder_movie_mouse_move, wonder_movie_mouse_move);
CIV3_NATIVE(thiscall, civ3::cities::wonder_movie_click, wonder_movie_click);
CIV3_NATIVE(thiscall, civ3::cities::show_production_done, city_show_production_done);
CIV3_NATIVE(thiscall, civ3::citizens::set_tip, citizen_set_tip);
CIV3_NATIVE(thiscall, civ3::cities::can_draft, city_can_draft);
CIV3_NATIVE(thiscall, civ3::cities::draft, city_draft);
CIV3_NATIVE(thiscall, civ3::cities::hurry_price, city_hurry_price);
CIV3_NATIVE(thiscall, civ3::cities::hurry_citizens, city_hurry_citizens);
CIV3_NATIVE(thiscall, civ3::cities::can_hurry, city_can_hurry);
CIV3_NATIVE(thiscall, civ3::cities::pay_hurry, city_pay_hurry);
CIV3_NATIVE(thiscall, civ3::cities::hurry, city_hurry);
CIV3_NATIVE(thiscall, civ3::cities::set_up, city_set_up);
CIV3_NATIVE(thiscall, civ3::cities::set_flip_grace, city_set_flip_grace);
CIV3_NATIVE(thiscall, civ3::cities::set_default_governor, city_set_default_governor);
CIV3_NATIVE(thiscall, civ3::cities::capture_citizens, city_capture_citizens);
CIV3_NATIVE(thiscall, civ3::cities::release_animation, city_release_animation);
CIV3_NATIVE(thiscall, civ3::cities::animation_setup, city_animation_setup);
CIV3_NATIVE(thiscall, civ3::cities::disease, city_disease);
CIV3_NATIVE(thiscall, civ3::cities::disease_popup, city_disease_popup);
CIV3_NATIVE(thiscall, civ3::cities::meltdown, city_meltdown);
CIV3_NATIVE(thiscall, civ3::cities::disorder, city_disorder);
CIV3_NATIVE(thiscall, civ3::cities::celebration, city_celebration);
CIV3_NATIVE(thiscall, civ3::cities::grow, city_grow);
CIV3_NATIVE(thiscall, civ3::cities::do_upkeep, city_do_upkeep);
CIV3_NATIVE(thiscall, civ3::cities::recompute_cultural_level, city_recompute_cultural_level);
CIV3_NATIVE(thiscall, civ3::cities::do_production, city_do_production);
CIV3_NATIVE(thiscall, civ3::cities::culture_flip, city_culture_flip);
CIV3_NATIVE(thiscall, civ3::citizens::set_owner, citizen_set_owner);
CIV3_NATIVE(thiscall, civ3::citizens::set_resisting, citizen_set_resisting);
CIV3_NATIVE(thiscall, civ3::cities::raze, city_raze);
CIV3_NATIVE(thiscall, civ3::cities::remove_population, city_remove_population);
CIV3_NATIVE(cdecl, civ3::cities::force_resettlement, city_force_resettlement);
CIV3_NATIVE(thiscall, civ3::cities::plague_turn, city_plague_turn);
CIV3_NATIVE(thiscall, civ3::cities::catch_plague, city_catch_plague);
CIV3_NATIVE(thiscall, civ3::cities::plague_end, city_plague_end);
CIV3_NATIVE(thiscall, civ3::cities::sell_improvement, city_sell_improvement);
CIV3_NATIVE(thiscall, civ3::cities::despawn_sea_and_air_units, city_despawn_sea_and_air_units);
