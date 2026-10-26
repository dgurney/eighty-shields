// The golden master's state hash by value (docs/ARCHITECTURE.md, "Testing
// aids"): the game's state as its typed views declare it, hashed field by
// field, so that it does not depend on where the heap put anything.
//
// The walk starts at the game's static objects (the game, the scenario and
// its map, the players, the unit and city lists, the units on each tile, the
// trade network, the replay log, the C runtime's rand) and
// goes through each view's fields in order (CIV3_FIELDS): integers and
// floats hash as their bytes, strings up to their NUL, arrays as their
// elements, and a structure in place as its fields. What a layout does not
// declare (its padding) is left out. A pointer hashes as what it points to:
// null, an address in an image (which does not move), or an object of the
// walk, by its kind, index and the offset in it; any other pointer only as
// not null. The containers that own heap blocks (the map's tiles, the lists
// by id, the vectors, the scenario's sections, the players' arrays) hash as
// their elements, in order. Fields that hold memory the game never set
// (docs/re/heap.md) are left out where the walks below say so.
//
// What changes between the golden master's hashes and is not walked (python
// -m recomp value-coverage, #106) is the platform's, the media's and the
// interface's, freed memory, and these, which are not the game's state:
// - the dates' bytes but for the year, which the game copies from a stack
//   temporary that nothing set (docs/re/saves.md, "Dates");
// - the replay's cursors, the nodes that its write and read are at;
// - a citizen's 0x23 to 0x127, which nothing sets: a new citizen holds the
//   heap's bytes there and a read one the save's (docs/re/heap.md, "The
//   saves");
// - the trade network's second pair of arrays, which each search without
//   flag 1 clears before it uses them (civ3/include/civ3/game/trade_net.h),
//   and its per-tile array, the counts of a unit's visits to each tile as
//   it moves, which catch a go-to that loops: the go-to (Steam 0x00464110)
//   clears it first, and the unit's turn (0x00469965) does when it starts a
//   move afresh, but until the first move it holds the heap's bytes, with
//   nothing that tells when it was cleared;
// - the scenario's bytes from 0x743 to 0x847, a buffer of the paths of the
//   art and sounds the game opens;
// - the object at the scenario's 0x3e40 (Steam 0x009e9b48), the combat
//   odds' (Steam 0x004adf40): each computation writes the units and tiles
//   in it before it reads them;
// - the map's object at 0x234 (Steam 0x004ca200), its renderer, with the
//   terrain's sprites and the city the city screen shows (at 0x40c8 of the
//   map);
// - the statics from Steam 0x009d4a58 to 0x009dc100 and 0x00b4eb00 to
//   0x00b50000, the interface's forms with their timers, controls and
//   surfaces, and 0x009d4a58, the advisor's mood that script.txt's text
//   picks; 0x00ccd414 to 0x00ccdbf0, the engine's (its list of 0x00ccd5c4,
//   palettes, temp_str); 0x00ce54c8 to 0x00ce6218, the interface's message
//   pump; 0x00ceea30, the path that the file search (0x006521a0) builds;
//   0x00cf1b14, the C runtime's count of streams; and after the replay log,
//   from 0x00caadf0, the replay screen's.
//
// With a dump file, each value is written there with its path, so that two
// runs' dumps can be diffed. In a stack audit build with the heap audit on,
// a value with bytes that the game never set is marked `(unset)`, or
// `(freed)`: the dumps of the golden master's sessions find the fields to
// leave out. The hash runs on the main thread, at the
// script's `hash` step (hle/src/autotest.cpp), which this file registers it
// with.

#include "civ3/game/city.h"
#include "civ3/game/game.h"
#include "civ3/game/player.h"
#include "civ3/game/replay.h"
#include "civ3/game/scenario.h"
#include "civ3/game/trade_net.h"
#include "civ3/game/unit.h"
#include "hle/autotest.h"
#include "rc/log.h"
#include "rc/runtime.h"
#ifdef RC_STACK_AUDIT
#include "rc/audit.h"
#endif

#include <algorithm>
#include <cinttypes>
#include <cstdio>
#include <cstdlib>
#include <initializer_list>
#include <map>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

namespace civ3::state {

namespace {

class Hasher;

// The views whose walks are not just their fields in order (below).
void visit(Hasher& h, const biq::IntVector& v);
void visit(Hasher& h, const biq::Government& v);
void visit(Hasher& h, const biq::Civilization& v);
void visit(Hasher& h, const biq::City& v);
void visit(Hasher& h, const biq::Leader& v);
void visit(Hasher& h, const biq::GameSetup& v);
void visit(Hasher& h, const biq::Rules& v);
void visit(Hasher& h, const biq::Terrain& v);
void visit(Hasher& h, const DataIO& v);
void visit(Hasher& h, const Game& v);
void visit(Hasher& h, const UnitEscorters& v);
void visit(Hasher& h, const Unit& v);
void visit(Hasher& h, const IdSlot& v);
void visit(Hasher& h, const IdList& v);
void visit(Hasher& h, const Tile& v);
void visit(Hasher& h, const Map& v);
void visit(Hasher& h, const Scenario& v);
void visit(Hasher& h, const TripleList& v);
void visit(Hasher& h, const PlayerHash& v);
void visit(Hasher& h, const Player& v);
void visit(Hasher& h, const CityBuildings& v);
void visit(Hasher& h, const City& v);
void visit(Hasher& h, const TileUnits& v);
void visit(Hasher& h, const TradeNet& v);
void visit(Hasher& h, const ReplayTurn& v);
void visit(Hasher& h, const ReplayEntry& v);
void visit(Hasher& h, const Replay& v);

template <class V> concept view = requires { typename V::Layout; };
template <class V> concept walked = requires(Hasher& h, const V& v) { visit(h, v); };

class Hasher {
public:
	Hasher(uint8_t* mem, std::FILE* dump, std::vector<std::pair<uint32_t, uint32_t>>* covered)
	    : mem_(mem), dump_(dump), covered_(covered) {}

	uint8_t* mem() const { return mem_; }
	uint64_t value() const { return h_; }
	uint64_t elsewhere() const { return elsewhere_; }

	// An object of the walk, which pointers into [addr, addr + size) resolve
	// to: kind[index], or kind[outer][index] for one inside another.
	void object(const char* kind, int32_t outer, int32_t index, uint32_t addr, uint32_t size) {
		if (addr && size) objects_[addr] = {addr + size, kind, outer, index};
	}

	// A field (named as for_each_field names it), an element, or a group of
	// values that `f` hashes.
	template <class P> void operator()(const char* name, const P& p) {
		const Path path(*this, name);
		any(p);
	}
	template <class P> void at(int64_t index, const P& p) {
		const Path path(*this, index);
		any(p);
	}
	template <class F> void group(const char* name, F&& f) {
		const Path path(*this, name);
		f();
	}

	// A view's fields in order, but for those `skip` names.
	template <class V> void fields(const V& v, std::initializer_list<std::string_view> skip = {}) {
		v.for_each_field([&](const char* name, const auto& p) {
			for (const std::string_view s : skip)
				if (s == name) return;
			(*this)(name, p);
		});
	}

	// `count` elements at the pointer, or what the pointer is when it points
	// at no memory for them.
	template <class P> void array(const char* name, const Ptr<P>& p, int64_t count) {
		const Path path(*this, name);
		cover(p.addr, 4);
		const uint64_t bytes = count > 0 ? static_cast<uint64_t>(count) * elem_size<P> : 0;
		if (!bytes || bytes > 0xFFFFFFFFu - p.get() || !rc::vm_is_committed(p.get(), static_cast<uint32_t>(bytes))) {
			pointer(p.get());
			return;
		}
		for (int64_t i = 0; i < count; ++i) at(i, p[static_cast<uint32_t>(i)]);
	}
	// An MSVC std::vector's elements, from first to last.
	template <class P> void vector(const char* name, const Ptr<P>& first, const Ptr<P>& last) {
		const uint32_t a = first.get(), b = last.get();
		array(name, first, a && b >= a ? (b - a) / elem_size<P> : 0);
	}

	// A C string at a guest address that a uint32_t field holds, or what the
	// field is when it is null.
	void string(const char* name, const Field<uint32_t>& f) {
		const Path path(*this, name);
		cover(f.addr, 4);
		const uint32_t a = f.get();
		if (!a || !rc::vm_is_committed(a, 1)) {
			pointer(a);
			return;
		}
		uint32_t n = 0;
		while (rc::vm_is_committed(a + n, 1) && mem_[a + n]) ++n;
		const std::string_view s(reinterpret_cast<const char*>(mem_ + a), n);
		mix(s.data(), s.size());
		cover(a, n + 1);
		mark_ = marked(a, n + 1);
		leaf('s', s.size(), dump_ ? quoted(s).c_str() : "");
	}
	// An element of `n` bytes as they are, which the dump shows as their
	// hash: for large tables, which a line per value would make too long to
	// diff.
	void bytes(int64_t index, uint32_t a, uint32_t n) {
		const Path path(*this, index);
		mix(mem_ + a, n);
		cover(a, n);
		mark_ = marked(a, n);
		char text[24] = {};
		if (dump_) std::snprintf(text, sizeof text, "%016" PRIx64, rc::fnv1a64(mem_ + a, n, rc::kFnvBasis));
		leaf('b', n, text);
	}

	// A guest address that a uint32_t field holds.
	void pointer(const char* name, uint32_t a) {
		const Path path(*this, name);
		pointer(a);
	}
	void pointer(const char* name, const Field<uint32_t>& f) {
		const Path path(*this, name);
		cover(f.addr, 4);
		pointer(f.get());
	}

private:
	struct Object {
		uint32_t end;
		const char* kind;
		int32_t outer, index;
	};

	// A component of the path, while it is visited; the dump's only.
	class Path {
	public:
		Path(Hasher& h, const char* name) : h_(h), size_(h.path_.size()) {
			if (h.dump_) h.path_.append(h.path_.empty() ? "" : ".").append(name);
		}
		Path(Hasher& h, int64_t index) : h_(h), size_(h.path_.size()) {
			if (h.dump_) h.path_.append("[").append(std::to_string(index)).append("]");
		}
		~Path() { h_.path_.resize(size_); }
		Path(const Path&) = delete;
		Path& operator=(const Path&) = delete;

	private:
		Hasher& h_;
		size_t size_;
	};

	// The bytes as the game stores them, floats too, so that a NaN keeps its
	// bits.
	template <class T> void any(const Field<T>& f) {
		mix(mem_ + f.addr, sizeof(T));
		cover(f.addr, sizeof(T));
		mark_ = marked(f.addr, sizeof(T));
		char text[48] = {};
		if (dump_) {
			const T v = f.get();
			if constexpr (std::is_floating_point_v<T>) {
				std::snprintf(text, sizeof text, "%.17g", static_cast<double>(v));
			} else if constexpr (std::is_enum_v<T>) {
				std::snprintf(text, sizeof text, "%" PRId64, static_cast<int64_t>(v));
			} else if constexpr (std::is_signed_v<T>) {
				std::snprintf(text, sizeof text, "%" PRId64, static_cast<int64_t>(v));
			} else {
				std::snprintf(text, sizeof text, "%#" PRIx64, static_cast<uint64_t>(v));
			}
		}
		leaf('i', sizeof(T), text);
	}
	template <class P> void any(const Ptr<P>& p) {
		cover(p.addr, 4);
		pointer(p.get());
	}
	template <class P, size_t N> void any(const Array<P, N>& a) {
		for (size_t i = 0; i < N; ++i) at(static_cast<int64_t>(i), a[static_cast<uint32_t>(i)]);
	}
	template <size_t N> void any(const Text<N>& t) {
		const std::string_view s = t.get();
		mix(s.data(), s.size());
		cover(t.addr, static_cast<uint32_t>(s.size() < N ? s.size() + 1 : N));
		mark_ = marked(t.addr, static_cast<uint32_t>(s.size() < N ? s.size() + 1 : N));
		leaf('s', s.size(), dump_ ? quoted(s).c_str() : "");
	}
	template <view V> void any(const V& v) {
		if constexpr (walked<V>) visit(*this, v);
		else fields(v);
	}

	void pointer(uint32_t a) {
		char text[96] = {};
		if (!a) {
			leaf('p', 0, "null");
			return;
		}
		for (const rc::LoadedModule* m : rc::loaded_modules())
			if (a - m->base < m->size) {
				mix(&a, 4);
				if (dump_) std::snprintf(text, sizeof text, "%s+%#x", m->name.c_str(), a - m->base);
				leaf('p', 1, text);
				return;
			}
		const auto it = objects_.upper_bound(a);
		if (it != objects_.begin() && a < std::prev(it)->second.end) {
			const auto& [base, o] = *std::prev(it);
			const uint32_t off = a - base;
			mix(o.kind, std::strlen(o.kind));
			mix(&o.outer, 4);
			mix(&o.index, 4);
			mix(&off, 4);
			if (dump_) {
				if (o.outer >= 0) std::snprintf(text, sizeof text, "%s[%d][%d]+%#x", o.kind, o.outer, o.index, off);
				else std::snprintf(text, sizeof text, "%s[%d]+%#x", o.kind, o.index, off);
			}
			leaf('p', 2, text);
			return;
		}
		++elsewhere_;
		leaf('p', 3, "elsewhere");
	}

	void mix(const void* p, size_t n) { h_ = rc::fnv1a64(p, n, h_); }
	// The guest bytes the walk hashed, for CIV3R_VALUE_COVERAGE.
	void cover(uint32_t a, uint32_t n) {
		if (covered_ && n) covered_->emplace_back(a, n);
	}
	// After a value's bytes, its kind and size, which keep apart the values
	// that their bytes alone would not (a string and the next field's bytes).
	void leaf(char kind, uint64_t size, const char* text) {
		uint8_t tag[5] = {static_cast<uint8_t>(kind)};
		for (int k = 0; k < 4; ++k) tag[1 + k] = static_cast<uint8_t>(size >> 8 * k);
		mix(tag, sizeof tag);
		if (dump_) std::fprintf(dump_, "%s = %s%s\n", path_.c_str(), text, mark_);
		mark_ = "";
	}
	// What the heap audit knows of the bytes, for the dump.
	const char* marked(uint32_t a, uint32_t n) const {
#ifdef RC_STACK_AUDIT
		if (dump_ && rc::audit::heap_shadow && rc::audit::heap_marked(a, n)) {
			for (uint32_t k = 0; k < n; ++k)
				if (rc::audit::heap_shadow[a + k] & rc::audit::heap_unset) return " (unset)";
			return " (freed)";
		}
#else
		(void)a, (void)n;
#endif
		return "";
	}
	static std::string quoted(std::string_view s) {
		std::string out = "\"";
		for (const char ch : s) {
			const auto u = static_cast<unsigned char>(ch);
			if (u < 0x20 || u >= 0x7f || ch == '"' || ch == '\\') {
				char esc[5];
				std::snprintf(esc, sizeof esc, "\\x%02x", u);
				out += esc;
			} else {
				out += ch;
			}
		}
		return out + "\"";
	}

	uint8_t* mem_;
	std::FILE* dump_;
	std::vector<std::pair<uint32_t, uint32_t>>* covered_;
	uint64_t h_ = rc::kFnvBasis;
	uint64_t elsewhere_ = 0;
	const char* mark_ = "";
	std::string path_;
	std::map<uint32_t, Object> objects_;

public:
	// What the players', the game's and the trade network's arrays are sized
	// by.
	int32_t building_count = 0, unit_type_count = 0, resource_count = 0, spaceship_part_count = 0, tech_count = 0;
	uint32_t tile_count = 0;
};

// The scenario's sections.

// An MSVC 6 std::vector's allocator is an empty class's byte, copied from
// the stack where the vector is made: not the game's.
void visit(Hasher& h, const biq::IntVector& v) { h.vector("items", v.first(), v.last()); }
// `relations_borrowed` and the terrain's `resource_bits_borrowed` hold
// another record's pointer, or 0.
void visit(Hasher& h, const biq::Government& v) {
	h.fields(v, {"relations_borrowed", "relations"});
	h.pointer("relations_borrowed", v.relations_borrowed());
	h.array("relations", v.relations(), v.relation_count());
}
void visit(Hasher& h, const biq::Civilization& v) {
	h.fields(v, {"city_names", "military_leaders", "scientific_leaders"});
	h.array("city_names", v.city_names(), v.city_name_count());
	h.array("military_leaders", v.military_leaders(), v.military_leader_count());
	h.array("scientific_leaders", v.scientific_leaders(), v.scientific_leader_count());
}
void visit(Hasher& h, const biq::City& v) {
	h.fields(v, {"buildings"});
	h.array("buildings", v.buildings(), v.building_count());
}
void visit(Hasher& h, const biq::Leader& v) {
	h.fields(v, {"start_units", "start_techs"});
	h.array("start_units", v.start_units(), v.start_unit_count());
	h.array("start_techs", v.start_techs(), v.start_tech_count());
}
void visit(Hasher& h, const biq::GameSetup& v) {
	h.fields(v, {"playable_civs", "civ_alliances"});
	h.array("playable_civs", v.playable_civs(), v.playable_civ_count());
	h.array("civ_alliances", v.civ_alliances(), v.playable_civ_count());
}
void visit(Hasher& h, const biq::Rules& v) {
	h.fields(v, {"spaceship_parts", "culture_level_names"});
	h.array("spaceship_parts", v.spaceship_parts(), v.spaceship_part_count());
	h.array("culture_level_names", v.culture_level_names(), v.culture_level_count());
}
void visit(Hasher& h, const biq::Terrain& v) {
	h.fields(v, {"resource_bits_borrowed", "resource_bits"});
	h.pointer("resource_bits_borrowed", v.resource_bits_borrowed());
	h.array("resource_bits", v.resource_bits(), (static_cast<int64_t>(v.resource_count()) + 7) / 8);
}

void visit(Hasher& h, const Scenario& s) {
	h.fields(s, {"buildings", "citizens", "cities", "colonies", "cultures", "difficulties", "eras", "espionage",
	             "experience", "civilizations", "resources", "governments", "leaders", "unit_types",
	             "start_locations", "techs", "worker_jobs", "terrains", "units", "world_sizes"});
	h.array("buildings", s.buildings(), s.building_count());
	h.array("citizens", s.citizens(), s.citizen_count());
	h.array("cities", s.cities(), s.city_count());
	h.array("colonies", s.colonies(), s.colony_count());
	h.array("cultures", s.cultures(), s.culture_count());
	h.array("difficulties", s.difficulties(), s.difficulty_count());
	h.array("eras", s.eras(), s.era_count());
	h.array("espionage", s.espionage(), s.espionage_count());
	h.array("experience", s.experience(), s.experience_count());
	h.array("civilizations", s.civilizations(), s.civilization_count());
	h.array("resources", s.resources(), s.resource_count());
	h.array("governments", s.governments(), s.government_count());
	h.array("leaders", s.leaders(), s.leader_count());
	h.array("unit_types", s.unit_types(), s.unit_type_count());
	h.array("start_locations", s.start_locations(), s.start_location_count());
	h.array("techs", s.techs(), s.tech_count());
	h.array("worker_jobs", s.worker_jobs(), s.worker_job_count());
	h.array("terrains", s.terrains(), s.terrain_count());
	h.array("units", s.units(), s.unit_count());
	h.array("world_sizes", s.world_sizes(), s.world_size_count());
}

// The fields that hold what the heap held where the game made the object,
// as nothing writes them (docs/re/heap.md, "The saves"): those that the heap
// audit finds unset in the golden master's sessions. The DataIO's
// last_error is the constructor's to leave, and set only by a failed read.
void visit(Hasher& h, const DataIO& v) { h.fields(v, {"last_error"}); }

// The game object's arrays, by the scenario's counts as the GAME record has
// them.
void visit(Hasher& h, const Game& g) {
	h.fields(g, {"per_continent", "per_tech_1", "per_building_1", "per_building_2", "per_building_3",
	             "per_building_4", "per_unit_type_1", "per_unit_type_2", "per_tech_2"});
	h.array("per_continent", g.per_continent(), g.continent_count());
	h.array("per_tech_1", g.per_tech_1(), h.tech_count);
	h.array("per_building_1", g.per_building_1(), h.building_count);
	h.array("per_building_2", g.per_building_2(), h.building_count);
	h.array("per_building_3", g.per_building_3(), h.building_count);
	h.array("per_building_4", g.per_building_4(), h.building_count);
	h.array("per_unit_type_1", g.per_unit_type_1(), h.unit_type_count);
	h.array("per_unit_type_2", g.per_unit_type_2(), h.unit_type_count);
	h.array("per_tech_2", g.per_tech_2(), h.tech_count);
}

// The map and its tiles. A tile's `effect` is an animation's address.
void visit(Hasher& h, const Tile& t) {
	h.fields(t, {"effect", "unknown_06", "unknown_21"});
	h.pointer("effect", t.effect());
}
void visit(Hasher& h, const Map& m) {
	h.fields(m, {"tiles"});
	h.group("tiles", [&] {
		for (uint32_t i = 0; i < m.tile_count(); ++i) {
			const Ptr<Tile> t = m.tiles()[i];
			if (t.get() && rc::vm_is_committed(t.get(), sizeof(TileLayout))) h.at(i, *t);
			else h.at(i, t);
		}
	});
}

// The lists by id: a slot's `item` is its object's list-item base, which
// resolves to the object, hashed apart.
void visit(Hasher& h, const IdSlot& s) {
	h("next_free", s.next_free());
	h.pointer("item", s.item());
}
void visit(Hasher& h, const IdList& l) {
	h.fields(l, {"slots"});
	h.array("slots", l.slots(), l.capacity());
}

void visit(Hasher& h, const UnitEscorters& v) {
	h.fields(v, {"allocator", "first", "last", "end"});
	h.vector("ids", v.first(), v.last());
}
// The go-to's path is its first path_length directions, of which it takes
// the last next; where the unit was drawn is not the game's.
void visit(Hasher& h, const Unit& u) {
	h.fields(u, {"path", "unknown_1cc", "screen_rect", "unknown_26c"});
	const int32_t n = u.path_length();
	h.group("path", [&] {
		for (int32_t i = 0; i < n && i < static_cast<int32_t>(decltype(u.path())::count); ++i) h.at(i, u.path()[i]);
	});
}

void visit(Hasher& h, const CityBuildings& b) {
	h.fields(b, {"entries"});
	h.array("entries", b.entries(), b.count());
}
void visit(Hasher& h, const City& c) {
	h.fields(c, {"timers_allocator", "timers", "timers_last", "timers_end", "unknown_29", "old_founding_year",
	             "unknown_60", "unknown_69", "unknown_a1", "unknown_d5", "unknown_36c"});
	h.vector("timers", c.timers(), c.timers_last());
	const IdList citizens = c.citizens();
	h.group("citizen_objects", [&] {
		for (int32_t id = 0; id <= citizens.last(); ++id)
			if (const uint32_t a = citizens.object(id)) h.at(id, Citizen(h.mem(), a));
	});
}

// A player's lists of three dwords: their nodes, from the head, by their
// items (the links are the nodes' addresses).
void visit(Hasher& h, const TripleList& l) {
	h.fields(l, {"head", "tail"});
	h.group("nodes", [&] {
		uint32_t a = l.head().get();
		for (int32_t i = 0; i < l.count() && a && rc::vm_is_committed(a, sizeof(TripleNodeLayout)); ++i) {
			const TripleNode n(h.mem(), a);
			h.at(i, n.item());
			a = n.next().get();
		}
	});
}
void visit(Hasher& h, const PlayerHash& v) {
	h.fields(v, {"buckets"});
	h.pointer("buckets", v.buckets());
}
void visit(Hasher& h, const Player& p) {
	h.fields(p, {"building_counts", "unknown_15e0", "unknown_15e4", "unknown_15e8", "unknown_15ec", "unit_type_counts",
	             "unknown_15f4", "unknown_15f8", "spaceship_parts", "unknown_1600", "unknown_1604", "unknown_1608",
	             "unknown_160c", "cities_on_landmass", "unknown_1614", "unknown_1618"});
	// Not allocated, the arrays' pointers are whatever they were.
	if (p.arrays_allocated()) {
		h.array("building_counts", p.building_counts(), h.building_count);
		h.array("unknown_15e0", p.unknown_15e0(), h.building_count);
		h.array("unknown_15e4", p.unknown_15e4(), h.building_count);
		h.array("unknown_15e8", p.unknown_15e8(), h.building_count);
		h.array("unknown_15ec", p.unknown_15ec(), h.building_count);
		h.array("unit_type_counts", p.unit_type_counts(), h.unit_type_count);
		h.array("unknown_15f4", p.unknown_15f4(), h.unit_type_count);
		h.array("unknown_15f8", p.unknown_15f8(), h.unit_type_count);
		h.array("spaceship_parts", p.spaceship_parts(), h.spaceship_part_count);
		h.array("unknown_1614", p.unknown_1614(), static_cast<int64_t>(h.resource_count) * Player::count * 3);
		h.array("unknown_1618", p.unknown_1618(), h.resource_count);
	}
	h.array("unknown_1600", p.unknown_1600(), p.landmass_count());
	h.array("unknown_1604", p.unknown_1604(), p.landmass_count());
	h.array("unknown_1608", p.unknown_1608(), p.landmass_count());
	h.array("unknown_160c", p.unknown_160c(), p.landmass_count());
	h.array("cities_on_landmass", p.cities_on_landmass(), p.landmass_count());
}

void visit(Hasher& h, const TileUnits& l) {
	h.fields(l, {"slots"});
	h.array("slots", l.slots(), l.capacity());
}

// The searches' key, the kept arrays from the first search with flag 1
// that clears them on (before, they are the heap's), and the cities'
// connections, a row each in the dump.
void visit(Hasher& h, const TradeNet& t) {
	h.fields(t, {"key_unit", "per_tile", "kept_steps", "kept_frontier", "steps", "frontier", "count",
	             "connections"});
	h.pointer("key_unit", t.key_unit());
	if (t.kept_count()) {
		h.array("kept_steps", t.kept_steps(), h.tile_count);
		h.array("kept_frontier", t.kept_frontier(), h.tile_count);
	}
	h.group("connections", [&] {
		for (uint32_t i = 0; i < decltype(t.connections())::count; ++i)
			h.bytes(i, t.connections()[i].addr, sizeof(TradeNetLayout::connections[0]));
	});
}

// The replay's lists, by their items in order. The bytes that the
// constructors copy from their frames or arguments are left out.
template <class V> void std_list(Hasher& h, const char* name, uint32_t head, int32_t count) {
	h.group(name, [&] {
		if (!head || !rc::vm_is_committed(head, sizeof(ListNodeLayout))) return;
		uint32_t a = ListNode(h.mem(), head).next();
		for (int32_t i = 0; i < count && a != head && rc::vm_is_committed(a, sizeof(ListNodeLayout)); ++i) {
			const uint32_t item = ListNode(h.mem(), a).value();
			if (item && rc::vm_is_committed(item, sizeof(typename V::Layout))) h.at(i, V(h.mem(), item));
			else h.at(i, Field<uint32_t>(h.mem(), a + offsetof(ListNodeLayout, value)));
			a = ListNode(h.mem(), a).next();
		}
	});
}
void visit(Hasher& h, const ReplayEntry& e) {
	h.fields(e, {"text"});
	h.string("text", e.text());
}
void visit(Hasher& h, const ReplayTurn& t) {
	h.fields(t, {"unset_24", "entries", "cursor"});
	std_list<ReplayEntry>(h, "entries", t.entries(), t.entry_count());
}
void visit(Hasher& h, const Replay& r) {
	h.fields(r, {"unset_1c", "turns", "cursor"});
	std_list<ReplayTurn>(h, "turns", r.turns(), r.turn_count());
}

// The scenario's records, by section, as objects that pointers resolve to.
template <class V> void sections(Hasher& h, const char* kind, const Ptr<V>& p, int32_t count) {
	for (int32_t i = 0; i < count; ++i) h.object(kind, -1, i, p.get() + i * elem_size<V>, elem_size<V>);
}

// With CIV3R_VALUE_COVERAGE=<dir>, each hash writes there the guest bytes it
// hashed to <n>_covered.txt, as merged runs of `address size` in hex, the
// HLE's allocations to <n>_hle.txt (hle::autotest::write_allocations), and in a stack
// audit build with the heap audit on, the C runtime's heap blocks to
// <n>_blocks.txt (rc::audit::write_heap_blocks). With CIV3R_STATE_DUMP's
// memory, `python -m recomp value-coverage` finds the state the walk leaves
// out.
void write_coverage(const char* dir, int n, std::vector<std::pair<uint32_t, uint32_t>>& covered) {
	std::sort(covered.begin(), covered.end());
	const std::string base = std::string(dir) + "/" + std::to_string(n);
	std::FILE* f = std::fopen((base + "_covered.txt").c_str(), "w");
	if (!f) {
		RC_ERROR("CIV3R_VALUE_COVERAGE: cannot write %s_covered.txt", base.c_str());
		rc::process_exit(1);
	}
	uint64_t from = 0, to = 0;
	for (const auto& [a, size] : covered) {
		if (a > to) {
			if (to > from) std::fprintf(f, "%08" PRIx64 " %" PRIx64 "\n", from, to - from);
			from = a;
		}
		to = std::max<uint64_t>(to, uint64_t{a} + size);
	}
	if (to > from) std::fprintf(f, "%08" PRIx64 " %" PRIx64 "\n", from, to - from);
	std::fclose(f);
	if (!(f = std::fopen((base + "_hle.txt").c_str(), "w"))) {
		RC_ERROR("CIV3R_VALUE_COVERAGE: cannot write %s_hle.txt", base.c_str());
		rc::process_exit(1);
	}
	hle::autotest::write_allocations(f);
	std::fclose(f);
#ifdef RC_STACK_AUDIT
	if (rc::audit::heap_shadow) {
		if (!(f = std::fopen((base + "_blocks.txt").c_str(), "w"))) {
			RC_ERROR("CIV3R_VALUE_COVERAGE: cannot write %s_blocks.txt", base.c_str());
			rc::process_exit(1);
		}
		rc::audit::write_heap_blocks(f);
		std::fclose(f);
	}
#endif
}

uint64_t value_hash(std::FILE* dump, uint64_t& elsewhere) {
	static int n_hash = 0;
	const int n = n_hash++;
	const char* coverage_dir = std::getenv("CIV3R_VALUE_COVERAGE");
	std::vector<std::pair<uint32_t, uint32_t>> covered;
	uint8_t* const mem = rc::mem();
	Hasher h(mem, dump, coverage_dir ? &covered : nullptr);
	const Scenario scenario(mem, globals::scenario);
	const Map map = scenario.map();
	const IdList units(mem, globals::unit_list), cities(mem, globals::city_list);

	h.building_count = scenario.building_count();
	h.unit_type_count = scenario.unit_type_count();
	h.resource_count = scenario.resource_count();
	h.spaceship_part_count = scenario.rules().spaceship_part_count();
	h.tech_count = scenario.tech_count();
	h.tile_count = map.tile_count();

	// The objects, first: a pointer resolves to one that is hashed later.
	for (uint32_t i = 0; i < map.tile_count() && map.tiles().get(); ++i)
		h.object("tile", -1, static_cast<int32_t>(i), map.tiles()[i].get(), sizeof(TileLayout));
	for (int32_t id = 0; id <= units.last(); ++id) h.object("unit", -1, id, units.object(id), sizeof(UnitLayout));
	for (int32_t id = 0; id <= cities.last(); ++id) {
		const uint32_t a = cities.object(id);
		h.object("city", -1, id, a, sizeof(CityLayout));
		if (!a) continue;
		const IdList citizens = City(mem, a).citizens();
		for (int32_t k = 0; k <= citizens.last(); ++k)
			h.object("citizen", id, k, citizens.object(k), sizeof(CitizenLayout));
	}
	sections(h, "BLDG", scenario.buildings(), scenario.building_count());
	sections(h, "CTZN", scenario.citizens(), scenario.citizen_count());
	sections(h, "CITY", scenario.cities(), scenario.city_count());
	sections(h, "CLNY", scenario.colonies(), scenario.colony_count());
	sections(h, "CULT", scenario.cultures(), scenario.culture_count());
	sections(h, "DIFF", scenario.difficulties(), scenario.difficulty_count());
	sections(h, "ERAS", scenario.eras(), scenario.era_count());
	sections(h, "ESPN", scenario.espionage(), scenario.espionage_count());
	sections(h, "EXPR", scenario.experience(), scenario.experience_count());
	sections(h, "RACE", scenario.civilizations(), scenario.civilization_count());
	sections(h, "GOOD", scenario.resources(), scenario.resource_count());
	sections(h, "GOVT", scenario.governments(), scenario.government_count());
	sections(h, "LEAD", scenario.leaders(), scenario.leader_count());
	sections(h, "PRTO", scenario.unit_types(), scenario.unit_type_count());
	sections(h, "SLOC", scenario.start_locations(), scenario.start_location_count());
	sections(h, "TECH", scenario.techs(), scenario.tech_count());
	sections(h, "TFRM", scenario.worker_jobs(), scenario.worker_job_count());
	sections(h, "TERR", scenario.terrains(), scenario.terrain_count());
	sections(h, "UNIT", scenario.units(), scenario.unit_count());
	sections(h, "WSIZ", scenario.world_sizes(), scenario.world_size_count());

	h("game", Game(mem, globals::game));
	h("scenario", scenario);
	h("players", Array<Player, Player::count>(mem, globals::players));
	h("unit_list", units);
	h.group("units", [&] {
		for (int32_t id = 0; id <= units.last(); ++id)
			if (const uint32_t a = units.object(id)) h.at(id, Unit(mem, a));
	});
	h("city_list", cities);
	h.group("cities", [&] {
		for (int32_t id = 0; id <= cities.last(); ++id)
			if (const uint32_t a = cities.object(id)) h.at(id, City(mem, a));
	});
	h("tile_units", TileUnits(mem, globals::tile_units));
	h("trade_net", TradeNet(mem, globals::trade_net));
	h("replay", Replay(mem, globals::replay));
	// The C runtime's rand, in the main thread's data block (docs/re/rand.md).
	const uint32_t tls = rc::current_thread()->teb + 0xE10 + 4 * rc::rd32(mem, globals::__tlsindex);
	if (const uint32_t ptd = rc::rd32(mem, tls)) h("holdrand", Field<uint32_t>(mem, ptd + 0x14));
	elsewhere = h.elsewhere();
	if (coverage_dir) write_coverage(coverage_dir, n, covered);
	return h.value();
}

[[maybe_unused]] const bool registered = (hle::autotest::set_value_hash(value_hash), true);

} // namespace

} // namespace civ3::state
