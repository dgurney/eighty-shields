#pragma once

#include "civ3/engine/animation.h"
#include "civ3/engine/dataio.h"
#include "civ3/game/game.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/id_list.h"
#include "civ3/exe_names.h"
#include "civ3/classes.h"
#include "civ3/game/clamp.h"
#include "civ3/by_value.h"

// The cities: the city object, its parts that are records
// of their own, its citizens and the list of the game's cities. Not to be
// confused with biq::City (civ3/include/civ3/game/biq/map_objects.h), a
// scenario's CITY section record, from which a scenario's cities are made. The constructor and the
// CITY record's functions are in civ3/game/city.cpp.
namespace civ3 {

struct GameState;
struct Surface;
}

namespace civ3 {

struct Unit;

namespace biq {
struct UnitType;
}

// What a city has of each improvement, one per BLDG record ("BINF"): its
// record is the count, and the array follows it raw.
struct BuildingEntry {
	int32_t year;                      // 0x0, the year it was built in (a DATE's year), 0 if not
	int32_t civ;                       // 0x4, the player who built it, -1 if none
	int32_t culture;                   // 0x8, culture it has earned [likely]
	CIV3_FIELDS(year, civ, culture)
};
static_assert(offsetof(BuildingEntry, civ) == 0x4);
static_assert(offsetof(BuildingEntry, culture) == 0x8);
static_assert(sizeof(BuildingEntry) == 0xc);

struct CityBuildings : DataIO {
	// The DataIO base: 0x00, "BINF": a record of `count`, then the entries
	const DataIO& io() const { return *this; }
	explicit CityBuildings(GameState&);
	Vtable dataio_class() const override;
	DataIO* delete_this(uint32_t) override;
	uint32_t write(GameState&, void*) override;
	uint32_t read(GameState&, void*) override;
	uint32_t record_size(GameState&) override;
	BuildingEntry* entries;      // 0x1c, `count` of them, or null
	int32_t count;                     // 0x20, the scenario's building count
	CIV3_FIELDS(io, entries, count)
	CIV3_SAVE_FIELDS((count, 0x20, 0x4))

	// Its entries freed.
	~CityBuildings() override;
	void resize(int32_t count);
	int32_t age(GameState&, uint32_t improvement);
};

inline constexpr SavedRange<CityBuildings> city_buildings_block = CIV3_SAVED(CityBuildings, count, count);

// The city's size ("POPD"): its record is both fields; saved games before
// major 0x0b have them as two bytes.
struct CityPopulation : DataIO {
	// The DataIO base: 0x00, "POPD"
	const DataIO& io() const { return *this; }
	CityPopulation();
	Vtable dataio_class() const override;
	DataIO* delete_this(uint32_t) override;
	uint32_t write(GameState&, void*) override;
	uint32_t read(GameState&, void*) override;
	uint32_t record_size(GameState&) override;
	int32_t specialists;               // 0x1c, its citizens of another worker type than the scenario's default [likely]
	int32_t size;                      // 0x20, the number of citizens
	CIV3_FIELDS(io, specialists, size)
	CIV3_SAVE_FIELDS((specialists, 0x1c, 0x4), (size, 0x20, 0x4))
};

// Its record's block, both counts as dwords (CityPopulation::read reads
// the older saves' two bytes).
inline constexpr SavedRange<CityPopulation> city_population_block = CIV3_SAVED(CityPopulation, specialists, size);

// A set of up to 256 bits ("BITM"), one per improvement in a city's: its
// record is 0x1c to 0x43.
struct Bitmap : DataIO {
	// The DataIO base: 0x00, "BITM"
	const DataIO& io() const { return *this; }
	explicit Bitmap(int32_t bit_count);
	Vtable dataio_class() const override;
	DataIO* delete_this(uint32_t) override;
	uint32_t record_size(GameState&) override;
	uint8_t bits[32];                  // 0x1c, bit i in bits[i / 8]
	int32_t bit_count;                 // 0x3c
	int32_t byte_count;                // 0x40, (bit_count + 7) / 8
	CIV3_FIELDS(io, bits, bit_count, byte_count)
	CIV3_SAVE_FIELDS((bits, 0x1c, 0x20), (bit_count, 0x3c, 0x4), (byte_count, 0x40, 0x4))

	// Its bits (civ3/game/city_queries.cpp): bit i, of the byte at i >> 3
	// (arithmetic, unchecked), whether it is set, and setting it or clearing it.
	bool contains(int32_t i);
	// Its counts for `count` bits, and with `clear` its bits cleared.
	void init(int32_t count, bool clear);
	void set(int32_t i, bool on);
};

inline constexpr SavedRange<Bitmap> bitmap_block = CIV3_SAVED(Bitmap, bits, byte_count);

// A city's plague ("CTPG", City PlaGue [likely], two records: 0x1c, and
// 0x20 to 0x2f): whether it has it, since when and what it lost to it
// (civ3/game/world_turn.cpp).
struct CityCtpg : DataIO {
	// The DataIO base: 0x00, "CTPG"
	const DataIO& io() const { return *this; }
	explicit CityCtpg(GameState&);
	Vtable dataio_class() const override;
	DataIO* delete_this(uint32_t) override;
	uint32_t write(GameState&, void*) override;
	uint32_t read(GameState&, void*) override;
	uint32_t record_size(GameState&) override;
	int32_t unknown_1c;                // 0x1c, 1 when set up
	int32_t unknown_20;                // 0x20, 0 when set up
	int32_t year;                      // 0x24, a new DATE's year (1 for 0) when set up; the year it caught the plague
	uint8_t infected;                  // 0x28, 0 when set up: it has the plague (cities::plague_turn)
	uint8_t pad0[0x2c - 0x29];
	int32_t losses;                    // 0x2c, 0 when set up: its turns of the plague and the units it lost to it
	CIV3_FIELDS(io, unknown_1c, unknown_20, year, infected, losses)
	CIV3_SAVE_FIELDS((unknown_1c, 0x1c, 0x4), (unknown_20, 0x20, 0x4), (year, 0x24, 0x4), (infected, 0x28, 0x1),
	                 (losses, 0x2c, 0x4))

	void init(GameState&);
};

// One of a city's citizens (`new 0x14c`, "CTZN"), in its city's citizens
// list at `index`. Its record is 0x20 to 0x14b; what is in it is not known
// beyond what the CITY read's constructor sets.
struct Citizen : DataIO, IdItem {
	// The DataIO base: 0x000, "CTZN"
	const DataIO& io() const { return *this; }
	Citizen();
	Vtable dataio_class() const override;
	Vtable item_class() const override;
	void delete_with(uint32_t flags) override;
	DataIO* delete_this(uint32_t) override;
	uint32_t record_size(GameState&) override;
	// The list-item base: 0x01c, what its city's IdList points to
	const IdItem& list_item() const { return *this; }
	uint8_t status;                    // 0x020, not 0 for one that resists its city's owner, and neither works nor eats; 0 when made
	// The tile of its city's area it works, by its index among the 21 (0
	// for none, a specialist's), which the city screen's toggles and the
	// citizens' menu set and the city's capture stops working.
	uint8_t tile;                      // 0x021, 0 when made
	// Its tip, which the city screen shows as the mouse is over it and
	// citizen_set_tip (0x004abce0) writes; empty when made.
	FixedString<0x106> tip;            // 0x022
	int32_t mood;                      // 0x128, Citizen::Mood; 1 when made
	int32_t unknown_12c;               // 0x12c, 0 when made
	int32_t race_turn;                 // 0x130, the turn it took its city's owner's race as its own; 0 when made
	int32_t city_id;                   // 0x134, its city's id; -1 when made
	int32_t index;                     // 0x138, its slot in the city's citizens; -1 when made
	int32_t worker_type;               // 0x13c, a CTZN record's index (biq::Citizen); 0 when made
	int32_t race;                      // 0x140, the RACE record of its nationality [likely]; 0 when made
	int32_t owner_race;                // 0x144, the race of its city's owner where it is not its own, else -1; -1 when made
	int32_t owner_turn;                // 0x148, the turn that owner took the city, else -1; -1 when made
	CIV3_FIELDS(io, list_item, status, tile, tip, mood, unknown_12c, race_turn, city_id, index, worker_type,
	            race, owner_race, owner_turn)
	CIV3_SAVE_FIELDS((status, 0x20, 0x1), (tile, 0x21, 0x1), (tip, 0x22, 0x106), (mood, 0x128, 0x4), (unknown_12c, 0x12c, 0x4),
	                 (race_turn, 0x130, 0x4), (city_id, 0x134, 0x4), (index, 0x138, 0x4), (worker_type, 0x13c, 0x4),
	                 (race, 0x140, 0x4), (owner_race, 0x144, 0x4), (owner_turn, 0x148, 0x4))
	static Citizen* from_list_item(IdItem* item) {
		return static_cast<Citizen*>(item);
	}

	// Its moods, as the happiness changes them (city_change_moods), and as
	// its resistance sets them: resisting, and once that ends content, or
	// for one of another worker_type than the scenario's default citizen 4
	// [likely: a specialist].
	enum Mood : int32_t { happy = 0, content = 1, unhappy = 2, resisting = 3, specialist = 4 };

	// A citizen under a player: owner_race and owner_turn that player's race
	// and the turn, or for its own nationality -1 and its resistance ended;
	// and its resistance begun or ended, with its city's tiles and
	// specialists, and RESISTANCEENDS to the city's owner on the screen once
	// none resists.
	// Whether it is a specialist: of another CTZN record than the scenario's
	// default citizen (civ3/game/citizens.cpp).
	bool is_specialist(GameState&);
	// A new citizen's fields: its slot, city and race, the turn, a draw of two,
	// the default citizen's kind, content, working nothing and of no other
	// owner; and a new citizen put in a city's list, its slot into `id` unless
	// that is null (civ3/game/city_tiles.cpp).
	void init(GameState&, int32_t index, int32_t city_id, int32_t race);
	// Its resistance anew, `first` for one just conquered, and its status
	// after; and its taking of its owner's race (civ3/game/citizens.cpp).
	uint8_t update_resistance(GameState&, bool first);
	bool assimilate(GameState&);
	void set_owner(GameState&, int32_t player);
	void set_resisting(GameState&, bool resisting);
};
// Original Citizen.list_item = IdList::item_base.

inline constexpr SavedRange<Citizen> citizen_block = CIV3_SAVED(Citizen, status, owner_turn);

// What a city builds, or has queued.
struct CityOrder {
	int32_t id;                        // 0x0, an improvement's or a unit type's index
	int32_t type;                      // 0x4, City::OrderType
	CIV3_FIELDS(id, type)
};
static_assert(sizeof(CityOrder) == 0x8);

// A city: a class derived from an abstract base, laid out flat. The base
// holds every field; the derived class gives the base's pure methods (the
// AI's) and the two vptrs. The constructor writes the parts' vtables and
// FOURCCs and few fields, the new-city setup (0x004ae2a0) the others; the
// CITY record saves 0x20 to 0x273 but for the parts in it, which are records
// of their own, and then the parts, 0x36c to 0x377, the timers and
// extra_shields (not the timers' vector itself, 0x378 to 0x387).
struct City;

struct CityBase : DataIO, IdItem {
	// The DataIO base: 0x000, "CITY": several records
	const DataIO& io() const { return *this; }
	explicit CityBase(GameState&);
	Vtable dataio_class() const override;
	Vtable item_class() const override;
	void delete_with(uint32_t flags) override;
	DataIO* delete_this(uint32_t) override;
	uint32_t write(GameState&, void*) override;
	uint32_t read(GameState&, void*) override;
	uint32_t record_size(GameState&) override;
	virtual uint8_t keeps_defender(GameState&, int32_t);
	virtual void ai_manage(GameState&);
	virtual void ai_set_production(GameState&, uint32_t);
	virtual void assign_citizens(GameState&, uint32_t);
	virtual int32_t best_attacker(GameState&);
	virtual int32_t best_defender(GameState&, uint32_t, uint32_t);
	virtual int32_t best_warship(GameState&);
	virtual int32_t best_worker_tile(GameState&, Unit*, uint32_t);
	virtual void build_costliest(GameState&);
	// The AI tests the whole result (city_ai_counts_unit, 0x0042c210).
	virtual uint32_t counts_unit(GameState&, Unit*, int32_t);
	virtual int32_t defenders_wanted(GameState&);
	virtual uint8_t enough_defenders(GameState&);
	virtual uint8_t flag_needs(GameState&, int32_t*, uint8_t*, uint8_t*);
	virtual uint8_t has_polluted_tile(GameState&);
	virtual int32_t instruct_worker(GameState&, int32_t, int32_t, uint32_t, Unit*);
	virtual uint32_t is_city_or_larger(GameState&);
	virtual uint32_t is_metropolis(GameState&);
	virtual void rush_unit(GameState&);
	virtual void sell_replaced(GameState&);
	virtual int32_t supported_units(GameState&);
	virtual void take_wonder(GameState&);
	virtual int32_t tiles_without_jobs(GameState&, uint32_t);
	virtual int32_t worst_worked_tile(GameState&);
	// The list-item base: 0x01c, whose address the city list holds
	Vtable item_vtable() const { return item_class(); }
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
	CityOrder order;            // 0x04c, what it builds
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
	CityBuildings buildings;    // 0x0a8
	uint8_t unhappiness[9];            // 0x0cc, the unhappy faces by cause (City::Unhappiness), as percentages once recomputed
	uint8_t unknown_d5[3];             // 0x0d5
	// The disease's cause, which its popup names: 0 not known, 1 jungle, 2 a
	// terrain or flood plain, 3 a terrain or none named; 3 as a terrain's
	// disease starts, 0 as it ends and in a new city.
	int32_t disease_kind;              // 0x0d8
	CitizensList citizens;      // 0x0dc, of Citizen
	int32_t hud_icons[9];              // 0x0f4, the HUD's icons city_draw_hud_icon drew: three of a city_icon_sprites index, x and y; -1 in a new city
	CityPopulation population;  // 0x118
	int32_t culture_income;            // 0x13c, the culture it earns a turn [likely]
	int32_t culture[32];               // 0x140, per player [likely]
	int32_t propaganda_unhappy;        // 0x1c0, unhappy faces of propaganda [community: C3X's]; 0 in a new city
	int32_t rush_unhappy_turns;        // 0x1c4, 0 in a new city: the happiness counts a face per RULE's 0xd8 [community: C3X's, of rushing by population]
	int32_t tile_yields[3];            // 0x1c8, food, shields and commerce of its tiles [likely]
	int32_t queue_row;                 // 0x1d4, 0 from the constructor; the production queue's row chosen on the city screen
	int32_t rally_x;                   // 0x1d8, where its new units go [community: C3X's rally point]; -1 in a new city and for none
	int32_t rally_y;                   // 0x1dc, read as words
	FixedString<24> name;              // 0x1e0
	int32_t queue_count;               // 0x1f8, 0 to 9
	CityOrder queue[9];         // 0x1fc
	int32_t yields[12];                // 0x244, what it makes a turn, recomputed; the first is the food it eats
	Bitmap improvements;        // 0x274, the improvements it has
	Bitmap improvements_too;    // 0x2b8, set with `improvements`; not saved, a copy of it when read
	Date founded;               // 0x2fc
	int32_t teleports;                 // 0x36c, its teleports this turn: city_can_teleport (0x004c0f00) wants none, 0x004c0ff0 adds one, the upkeep (0x004be999) clears it
	int32_t record_version;            // 0x370, the CITY record's: City::current_record_version as written
	int32_t timer_count;               // 0x374, the timers' when written
	biq::IntVector timer_vector;       // 0x378, one timer per improvement
	CityCtpg ctpg;              // 0x388
	int32_t extra_shields;             // 0x3b8, added to `shields` toward an improvement [guess]
	Animation animation;        // 0x3bc, its animation on the map, as a unit's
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
	static City* from_list_item(IdItem* item);

	uint8_t& timers_allocator() { return timer_vector.allocator; }
	int32_t*& timers() { return timer_vector.first; }
	int32_t*& timers_last() { return timer_vector.last; }
	int32_t*& timers_end() { return timer_vector.end; }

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
		write_slot = 0x08,                      // (bytes) -> bytes written, 0 on a failure
		read_slot = 0x0c,                       // (bytes) -> bytes read, 0 on a failure
		record_size_slot = 0x10,                // () -> the records' bytes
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

};

struct City : CityBase {
	Vtable item_class() const override;
	void delete_with(uint32_t flags) override;
	explicit City(GameState&);
	Vtable dataio_class() const override;
	DataIO* delete_this(uint32_t) override;
	uint8_t keeps_defender(GameState&, int32_t) override;
	void ai_manage(GameState&) override;
	void ai_set_production(GameState&, uint32_t) override;
	void assign_citizens(GameState&, uint32_t) override;
	int32_t best_attacker(GameState&) override;
	int32_t best_defender(GameState&, uint32_t, uint32_t) override;
	int32_t best_warship(GameState&) override;
	int32_t best_worker_tile(GameState&, Unit*, uint32_t) override;
	void build_costliest(GameState&) override;
	uint32_t counts_unit(GameState&, Unit*, int32_t) override;
	int32_t defenders_wanted(GameState&) override;
	uint8_t enough_defenders(GameState&) override;
	uint8_t flag_needs(GameState&, int32_t*, uint8_t*, uint8_t*) override;
	uint8_t has_polluted_tile(GameState&) override;
	int32_t instruct_worker(GameState&, int32_t, int32_t, uint32_t, Unit*) override;
	uint32_t is_city_or_larger(GameState&) override;
	uint32_t is_metropolis(GameState&) override;
	void rush_unit(GameState&) override;
	// Per-turn AI city management: selling obsoleted buildings and managing defence/drafts/rushes/upgrades.
	void sell_replaced(GameState&) override;
	int32_t supported_units(GameState&) override;
	void take_wonder(GameState&) override;
	int32_t tiles_without_jobs(GameState&, uint32_t) override;
	int32_t worst_worked_tile(GameState&) override;

	bool builds_for_mobilization(GameState&);
	// Worker automation: terrain-change payoff, irrigation vs. mining preference,
	// job selection for a tile, and best city-radius tile (1..20, or 0 for none).
	bool terraform_pays(GameState&, int32_t x, int32_t y, int32_t kind, int32_t to, bool exact);
	bool prefers_irrigation(GameState&, int32_t x, int32_t y, int32_t kind, uint32_t exact);
	// Production selection and unit-type evaluations.
	void choose_production(GameState&, CityOrder* out);
	void cheapest_defender_order(GameState&, CityOrder* out);
	int32_t luxury_faces(GameState&, bool marketplace);
	int32_t defenders_short(GameState&, int32_t type);
	int32_t unit_value(GameState&, int32_t type);
	// Whether it has an improvement: -1, none, it has.
	bool has_improvement(GameState&, int32_t building, bool include_auto);
	// Whether the city has barracks (0x004ae0d0): a building of
	// veteran_land_units its owner has not made obsolete.
	uint32_t has_barracks(GameState&);
	// Whether the screen's player can carry out espionage from the city's box
	// (0x004b9e40).
	uint8_t can_conduct_espionage(GameState&);
	// Whether the improvement is obsolete for its owner.
	bool improvement_obsolete(GameState&, int32_t building);
	// Whether an improvement beats the best so far: more production, the
	// same with less maintenance, or the same with less pollution.
	bool improvement_beats(GameState&, int32_t building, int32_t production, int32_t maintenance, int32_t pollution);
	// Whether it has a resource (a GOOD record's index): the city's own where
	// its owner has no capital or it has no trade route to it, else one the
	// owner imports or the city's own of an owner in the game.
	bool has_resource(GameState&, int32_t resource);
	// Whether one of its improvements that are not obsolete allows trade by air
	// (an airport) or by water (a harbour).
	bool can_trade_via_air(GameState&);
	bool can_trade_via_water(GameState&);
	// What an improvement costs it a turn: nothing for one its owner's cities
	// have without building it, or for a commercial one where the owner has a
	// wonder that pays for them, else its maintenance.
	int32_t improvement_maintenance(GameState&, int32_t building);
	// One of its three kinds of commerce a turn, two of its yields summed; with
	// `science_age`, kind 1's (its science [likely]) a quarter more, truncated,
	// while its owner's science age lasts.
	int32_t net_commerce(GameState&, int32_t kind, bool science_age);
	// Whether it works or controls the n-th tile around it (neighbor_offset's
	// n, below 21): its own, one on the map in its owner's territory, and with
	// `consider_enemies` none with a unit there that can attack or defend, that
	// its owner takes for an enemy's and that is visible (is_visible_to for no
	// player in particular, -1).
	bool controls_tile(GameState&, int32_t n, bool consider_enemies);
	// The improvement it needs to grow past its size, or -1: from the town's
	// largest size an aqueduct, unless it has one that is not obsolete or fresh
	// water, from the city's a hospital, unless it has one.
	int32_t requires_improvement_to_grow(GameState&);
	// Whether it can build a unit type: its owner can (with `passed_on` and
	// `allow_kings`, the caller's dwords, which it passes on), with
	// `exclude_upgradable` not one whose upgrade it can build (but a type that
	// starts a golden age before its owner has had one), a sea unit on a sea of
	// more than 20 tiles, with its resources, and an army with a wonder that
	// builds them without a leader.
	bool can_build_unit(GameState&, int32_t type, bool exclude_upgradable, int32_t passed_on, uint32_t allow_kings);
	// Whether it can build an improvement: its owner can (with `strict`, the
	// caller's dword, whose low byte is the flag), one it does not have and that
	// is not obsolete, with its resources (where flags say so on its own tiles)
	// and the place, size and buildings it needs; with `strict` not a building
	// that is not plain while it has shields towards an order of status 0x10;
	// none its owner's cities have without building it.
	bool can_build_improvement(GameState&, int32_t building, uint32_t strict);
	// The defence bonus of its improvements: the largest of those that are not
	// obsolete, twice that of one with a bombard_defence where the owner has a
	// wonder that doubles them, and of those only in a town.
	int32_t building_defence_bonus(GameState&);
	// Of the improvements it has that are not obsolete for its owner: the sum
	// of their naval power (a zone of control's against ships); whether one
	// lets a special bombard strike it (Building::takes_special_bombard), one
	// stops a stealth attack's choice of target in it; and the one of the most
	// naval bombard defence that a ship's bombard destroys (-1 for none),
	// `none_destroyed` cleared. (A unit's teleport from it: unit.h.)
	int32_t naval_power(GameState&);
	bool takes_special_bombard(GameState&);
	bool stops_stealth_attack(GameState&);
	int32_t naval_bombard_building(GameState&, uint8_t* none_destroyed);
	// A land bombard's: the improvement of a town that it destroys (-1 for
	// none), with the same flag.
	int32_t bombard_building(GameState&, uint8_t* none_destroyed);
	// The type a unit of `type` upgrades to in it, or -1.
	int32_t upgrade_type(GameState&, int32_t type);
	// Whether it has a HUD icon (the intelligence agency's, the capital's, a
	// spy's or an embassy's).
	bool has_hud_icon(GameState&);
	// A teleport from it this turn; the argument is not read.
	void count_teleport(Unit* unused);
	// Its yields, corruption and happiness (civ3/game/city_yields.cpp).
	// A tile's food, shields or commerce (kinds 0 to 2, else 0) for the city's
	// owner, as the map's yields give them for the tile's terrain.
	int32_t tile_yield_at(GameState&, int32_t kind, int32_t x, int32_t y);
	// The yields of its tiles (its own and those of its area it works), the food
	// its citizens eat, then its production, commerce and happiness.
	void recompute_yields_and_happiness(GameState&);
	// The shields its tiles yield less waste, with its buildings' bonuses.
	void recompute_production(GameState&);
	// The commerce of its tiles and tourism less corruption, shared out by its
	// owner's rates, with its buildings' bonuses; and its specialists' commerce.
	void recompute_commerce(GameState&);
	// Its citizens' moods, from its buildings, luxuries, police, the draft and
	// war, and the causes of their unhappiness.
	void recompute_happiness(GameState&);
	// The share of a yield that corruption (or waste) takes; `reduced` is the
	// shields' (status bits 0 and 1 reduce it).
	int32_t corrupted_yield(GameState&, int32_t yield, bool reduced);
	// Adds the contentment of its buildings and of those of its owner's other
	// cities to `content`; the second count is passed and not read.
	void add_happiness_from_buildings(GameState&, int32_t* content, int32_t* unused);
	// Its pollution and culture (civ3/game/city_pollution.cpp,
	// city_culture.cpp). Its citizens' pollution, of
	// those over the city's largest size, and its buildings', each 1 with a
	// building that removes or reduces it, and their sum.
	int32_t pollution_from_population(GameState&);
	int32_t pollution_from_buildings(GameState&);
	int32_t total_pollution(GameState&);
	// Its level by its size (0x00427540): a town (0) up to the RULE's
	// city_level_max_size[0], a city (1) up to its [1], else a metropolis (2).
	int32_t size_level(GameState&);
	// With a chance of the pollution in a hundred, pollution on a tile of its
	// area that is not water, and the message for the screen's player.
	void spawn_pollution(GameState&);
	// The culture its buildings earn it a turn.
	void recompute_culture_income(GameState&);
	// That income, then, but for a government of no culture or a xenophobic
	// one's city of too few of its race, the culture of its buildings and its
	// owner's in it gathered, and its cultural level recomputed.
	void update_culture(GameState&);
	// Its production and growth (civ3/game/city_production.cpp). The turns an
	// order takes at its production, at least 1 (9999 without production), with
	// `use_stored` from the shields it has.
	int32_t turns_to_build(GameState&, int32_t type, int32_t id, bool use_stored);
	// Changes its order; `ask`'s byte has the screen's player confirm it, and
	// the whole dword is the cost of an order of no known type.
	void set_production(GameState&, int32_t type, int32_t id, uint32_t ask);
	// Completes its unit, or its improvement, where it has the shields.
	void spawn_unit_if_done(GameState&);
	void add_building_if_done(GameState&);
	// Adds (`add` not 0) or removes an improvement, and what goes with it;
	// `quiet`'s byte shows nothing, and its dword is passed to a free tech's
	// unlocking.
	void add_or_remove_improvement(GameState&, int32_t building, uint32_t add, uint32_t quiet);
	// Grows by `count` citizens of a race (the owner's for -1).
	void add_population(GameState&, int32_t count, int32_t race);
	// Its order (civ3/game/city_orders.cpp): its type and id into the
	// pointers that are not null; the shields of `extra_shields` that go toward
	// an improvement; the shields toward it, at least 0; what it costs its owner
	// (nothing for none); the turns an order takes at its production; and the
	// city screen opened on it, `opener` passed on.
	int32_t* get_order(int32_t* type, int32_t* id);
	int32_t order_extra_shields();
	int32_t shields_toward_order();
	int32_t order_cost(GameState&);
	int32_t order_turns(GameState&, CityOrder* order, bool use_stored);
	void zoom_to(int32_t opener);
	void queue_set(int32_t type, int32_t id, int32_t index, int32_t op);
	bool next_in_queue(GameState&);
	// Whether its queue holds (type, id) (0x004b31e0).
	bool queue_has(int32_t type, int32_t id);
	bool queue_add(int32_t type, int32_t id, int32_t index, bool insert);
	// Its citizens (civ3/game/citizens.cpp): those that resist, of a race
	// or of any (-1); all of them; those of a race; its specialists of a CTZN
	// record; those in a mood (Citizen::Mood); and its workers that work no
	// tile, neither resisting nor specialists.
	int32_t resisting_citizens(int32_t race);
	int32_t citizen_count();
	int32_t count_citizens_of_race(int32_t race);
	int32_t specialists_of(GameState&, int32_t worker_type);
	int32_t citizens_in_mood(int32_t mood);
	int32_t idle_workers(GameState&);
	// Its citizens of its owner's race over all of them, 1 for none.
	double nationals_share(GameState&);
	// The citizen that works the city's tile `tile` (an index of its 21), one
	// of its workers that are no specialists, or none.
	Citizen* worker_of_tile(GameState&, uint32_t tile);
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
	int32_t count_improvements_with_flag(GameState&, uint32_t flag);
	bool has_improvements(GameState&);
	bool has_unprotected_improvement(GameState&, int32_t b);
	int32_t improvement_gold(GameState&, int32_t b);
	int32_t improvement_shields(GameState&, int32_t b);
	bool can_take_outside_shields(GameState&, int32_t unused);
	int32_t tourism(GameState&, int32_t b);
	int32_t wealth_income(GameState&);
	int32_t bombard_defence(GameState&);
	bool is_walled_town(GameState&);
	int32_t naval_bombard_defence(GameState&);
	int32_t air_defence(GameState&);
	bool reaches_capital(GameState&);
	int32_t largest_adjacent_sea(GameState&);
	bool on_sea(GameState&, int32_t sea);
	bool tile_in_area(GameState&, int32_t n);
	int32_t specialist_commerce(GameState&, int32_t kind, bool science_age);
	int32_t rate_commerce(GameState&, int32_t kind, bool science_age);
	// Its citizens at work (civ3/game/city_tiles.cpp): its tiles' yields with
	// those of the n-th tile around it added or taken; the food its citizens
	// eat and the food over; that and its production, commerce and happiness
	// anew; up to `count` specialists made workers again, `first` first, and
	// how many; a worker made a specialist of a kind (-1 the best); a worker
	// put to work the n-th tile, and the worker of that tile let go of it.
	void add_or_remove_tile_yield(GameState&, int32_t n, bool add);
	void update_food_consumption(GameState&);
	void recompute_food_and_yields(GameState&);
	int32_t reset_specialists(GameState&, int32_t count, int32_t first);
	bool make_specialist(GameState&, Citizen* z, int32_t kind);
	// The kind of specialist of the highest yield `k` (0 luxury) that its owner
	// has the tech of; whether a worker can be made one (with `any`, whether
	// one does not resist and is no specialist); up to `count` made, the
	// count made; and entertainers made while its unhappy outnumber its happy.
	int32_t best_specialist(GameState&, int32_t k);
	bool can_add_specialist(GameState&, bool any);
	int32_t add_specialists(GameState&, int32_t count, bool any, int32_t kind);
	void restore_order(GameState&);
	bool start_working_tile(GameState&, int32_t n);
	bool stop_working_tile(GameState&, int32_t n);
	void set_tile_worked(GameState&, int32_t n, bool worked);
	// The steps of its happiness (civ3/game/city_moods.cpp): its citizens'
	// first moods by its owner's difficulty; the content faces of the wars
	// that others started, to `happy` (the second count); the unhappy faces of
	// war weariness and of its citizens of an enemy's nation, taken from it; up to `n` citizens of
	// one mood put in another, and how many; and how many of its owner's other
	// cities on its landmass have a building.
	void set_base_moods(GameState&);
	void add_war_happiness(GameState&, int32_t* unused, int32_t* happy);
	void add_war_weariness(GameState&, int32_t* unused, int32_t* happy);
	void add_nationality_unhappiness(GameState&, int32_t* unused, int32_t* happy);
	int32_t change_moods(GameState&, int32_t n, int32_t from, int32_t to);
	int32_t count_on_continent(GameState&, int32_t b);
	// Parts of its turn (civ3/game/city_upkeep.cpp): the experience of a unit
	// of a type it makes, regular or veteran by its buildings; its resistance
	// quelled by its units; and the units its buildings make.
	int32_t unit_experience(GameState&, biq::UnitType* type);
	void quell_resistance(GameState&);
	void produce_units(GameState&);
	// An improvement lost (civ3/game/city_raze.cpp): destroyed by another
	// `player`, or sold by its owner for want of gold; and the shields toward
	// its order set, at most the order's cost.
	bool destroy_building(GameState&, int32_t player);
	void set_shields(GameState&, int32_t shields);
	// The rally point of its owner's cities on its landmass (civ3/game/city_orders.cpp).
	void set_landmass_rally(GameState&, int32_t x, int32_t y);
	// The AI city's slots (civ3/game/ai_city_slots.cpp, City::Slot's), and the
	// value of a tile it could work, short of `food_needed` food.
	int32_t ai_tile_value(GameState&, int32_t x, int32_t y, int32_t food_needed);
	// Whether it switches its production to (type, id), the screen's player
	// asked where it loses shields (civ3/game/city_wonders.cpp).
	bool confirm_production_switch(GameState&, int32_t type, int32_t id);
	// The popup of (type, id) done and the choice of what the city builds next
	// (0x004b8740, civ3/game/city_wonders.cpp).
	void show_production_done(GameState&, int32_t type, int32_t id);
	// Drafting and hurrying (civ3/game/city_hurry.cpp). Whether the city can
	// draft (`citizen` of the owner's race, or none), and the draft: true if it
	// made a unit.
	bool can_draft(GameState&, Citizen* citizen);
	bool draft(GameState&);
	// The AI's price of a rush by `reason`, of `n` gold (kind 0) or citizens
	// (kind 1); the citizens that rushing its order takes, the AI's price by
	// `reason`.
	int32_t hurry_price(GameState&, int32_t n, int32_t kind, int32_t reason);
	int32_t hurry_citizens(GameState&, int32_t reason);
	// Whether it can rush its order, the screen's player told why not or asked
	// to pay; and the rush where it can.
	bool can_hurry(GameState&, int32_t reason);
	// The rush paid, in citizens or gold by the government's hurrying.
	void pay_hurry(GameState&, int32_t reason);
	void hurry(GameState&, int32_t reason);
	// Its founding (civ3/game/city_founding.cpp). A new city's set-up, at its id
	// and place, of its owner: its name (`name`, or for none or an empty one the
	// owner's next), its fields, its governor and grace from the culture flip,
	// its area's tiles marked, a first city its owner's capital with the palace
	// (and an AI's its free units), the borders recomputed with
	// `recompute_borders`, a citizen of `race` (the owner's for -1), a colony,
	// airbase, radar tower or outpost off its tile, and its variants drawn.
	void set_up(GameState&, int32_t id, int32_t x, int32_t y, int32_t owner, int32_t race, const char* name, bool recompute_borders);
	// Its turns of grace from the culture flip, and at least as many for the
	// cities of other players among the 76 tiles around it.
	void set_flip_grace(GameState&, int32_t turns);
	// Its governor's settings and kinds of builds: for a person's city outside
	// a network game, its owner's capital's with the preference, else the
	// preferences'; else its owner's civilization's.
	void set_default_governor(GameState&);
	// Its citizens' list emptied, its citizens handed to the deferred deletion,
	// and given its starting slots, as the CITY record's read and the set-up do
	// it; the calls `depth` below c.esp.
	void renew_citizens(GameState&);
	// Its change of owner (civ3/game/city_capture.cpp). Its citizens under
	// `taker`, which took it from `loser`: `involuntary` (and not `converted`)
	// those that resist the taker, which the screen player hears of as the owner
	// (RESISTERS); else the loser's nationals take the taker's race. Its
	// animation off the map, and its id cleared: with `force`, or for any but a
	// kind 0xb with CTPG's byte set.
	void capture_citizens(GameState&, int32_t taker, int32_t loser, bool involuntary, bool converted);
	void release_animation(bool force);
	// Its animation of `kind` set up on its tile (0x004c0ac0,
	// civ3/game/city_upkeep.cpp), from a frame at random where `random_start`;
	// the third argument is not read.
	void animation_setup(int32_t kind, bool random_start, uint32_t unread);
	// Its disasters (civ3/game/city_disasters.cpp): its disease's turn
	// (0x004b45a0) and the screen's player's popup of it (0x004b40d0, whose first
	// argument is not read), and its nuclear plants' meltdown (0x004b4970).
	void disease(GameState&);
	void disease_popup(GameState&, uint32_t unread, int32_t terrain);
	void meltdown(GameState&);
	// Its civil disorder's turn (0x004bdff0) and its celebration's (0x004be440),
	// civ3/game/city_disorder.cpp.
	void disorder(GameState&);
	void celebration(GameState&);
	// Its food's turn: its store, starvation and growth (0x004b2030,
	// civ3/game/city_growth.cpp).
	void grow(GameState&);
	// Its turn's upkeep (0x004be970, civ3/game/city_upkeep.cpp).
	void do_upkeep(GameState&);
	// Its cultural level from its owner's culture in it (0x004b0c60,
	// civ3/game/city_culture.cpp).
	void recompute_cultural_level(GameState&, bool force, bool quiet, bool keep_borders);
	// Its production's turn: shields toward its order, and what is done made
	// (0x004b9950, civ3/game/city_production.cpp).
	void do_production(GameState&);
	// The culture flip (civ3/game/city_flip.cpp), its test each turn: its grace
	// counted down, or with the game's cultural conversions, for a city that is
	// not its owner's capital, each other player's claim on it (its citizens and
	// resisters of the player's race and the player's territory around it, by
	// its disorder or celebration, the two players' culture and the units that
	// quell it) against a draw by the distances from the two capitals, and the
	// city offered to the first that wins it (players::capture_city). Whether it
	// went over.
	bool culture_flip(GameState&);
	// Its razing and losses (civ3/game/city_raze.cpp). Razed by `player` (C3X's
	// City_raze): its citizens and its owner's orders of it, its ships and
	// aircraft on its tile, its place in the players' cities by landmass and the
	// units' cities, its owner's capital and spaceship, its buildings, area and
	// counts, its slot and trade routes, its tile's road and railroad without
	// their techs, the borders, the replay, its unhappiness to the nearest of its
	// owner's cities where the owner razes it, and unless `ending` (a player's
	// end, which razes its cities) its owner's end checked.
	void raze(GameState&, int32_t player, bool ending);
	// Takes `count` of its citizens, each drawn at random among those of a race
	// (any for -1), with its tiles' yields, food and happiness anew; with
	// `count_nationals` each counted against its city's owner by its nation's
	// player (relations' 17th). The number taken.
	int32_t remove_population(GameState&, int32_t count, int32_t race, bool count_nationals);
	// The citizens a government that forces resettlement takes from a city of
	// its player's (cdecl, civ3/game/player_government.cpp): 3, 2 or 1 by its
	// size's level, but one at least that it keeps.
	void force_resettlement(GameState&);
	// Its turn of the plague, and the plague's end in it
	// (civ3/game/world_turn.cpp).
	void plague_turn(GameState&);
	void plague_end();
	// The plague caught (civ3/game/world_turn.cpp): infected, a citizen lost,
	// and the screen player told.
	void catch_plague(GameState&);
	// Sells an improvement: its owner gets its cost over the RULE's shield cost
	// in gold, and with a tech of flag 0x40 a quarter of its cost goes into an
	// order that is not an improvement other than a plain one (with
	// `set_status`'s byte, status bit 4 set). `set_status`'s whole dword is the
	// cost of an order of no known type.
	void sell_improvement(GameState&, int32_t building, uint32_t set_status);
	// Its ships and aircraft on its tile despawned, for `player`.
	void despawn_sea_and_air_units(GameState&, int32_t player);
	// Whether a city grows: it needs no improvement to (C3X's
	// is_not_pop_capped_or_starving), and its field at 0x250 is not below 0
	// [guess: its food].
	bool not_capped_or_starving(GameState&);
	// Whether a unit can teleport from it: by an improvement it has, not
	// obsolete for its owner, that the unit's type lists as a telepad
	// (Building::unit_telepad), once a turn (City::teleports).
	bool can_teleport(GameState&, Unit* u);

	uint32_t set_governor(uint32_t settings);
	uint32_t get_governor();
	uint32_t set_build_never(uint32_t settings);
	uint32_t get_build_never();
	uint32_t set_build_often(uint32_t settings);
	uint32_t get_build_often();
};
inline City* CityBase::from_list_item(IdItem* item) { return static_cast<City*>(item); }
// Original City.item_vtable = IdList::item_base.

inline City* find_city(IdList* cities, int32_t id) { return static_cast<City*>(cities->object(id)); }
inline Citizen* find_citizen(IdList* citizens, int32_t id) { return static_cast<Citizen*>(citizens->object(id)); }

// The cities' queries (civ3/game/city_queries.cpp). An improvement a city
// "has" that its owner's government may have: built, or with `include_auto`
// among the owner's improvements its cities have without building them
// (PlayerHash), of all its cities or of the city's landmass. One is obsolete
// where the owner knows its obsolete_by tech.
namespace cities {

// Its production queue: an entry set (op 1, the count grown where it is at
// or past it) or removed (op 0); the first entry it can build made its
// order, those before it dropped; and an entry added at an index (-1 its
// end), whether it was.
enum QueueOp : int32_t { queue_remove = 0, queue_put = 1 };

} // namespace cities
} // namespace civ3

