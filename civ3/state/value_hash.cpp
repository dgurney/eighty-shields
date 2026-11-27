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
// What changes between the golden master's hashes and is not walked (`recomp
// value-coverage`, #106) is the platform's, the media's and the
// interface's, freed memory, and these, which are not the game's state:
// - the dates' bytes but for the year, which the game copies from a stack
//   temporary that nothing set (docs/re/stack.md, "Loading the date's bytes");
// - the replay's cursors, the nodes that its write and read are at;
// - a citizen's 0x23 to 0x127, which nothing sets: a new citizen holds the
//   heap's bytes there and a read one the save's (docs/re/heap.md, "The
//   saves");
// - the trade network's second pair of arrays, which each search without
//   flag 1 clears before it uses them (civ3/include/civ3/game/trade_net.h),
//   and its per-tile array, the counts of a unit's visits to each tile as
//   it moves, which catch a go-to that loops: the go-to (0x00461c90)
//   clears it first, and the unit's turn does when it starts a
//   move afresh, but until the first move it holds the heap's bytes, with
//   nothing that tells when it was cleared;
// - the scenario's bytes from 0x743 to 0x847, a buffer of the paths of the
//   art and sounds the game opens;
// - the map's object at 0x234, its renderer, but for its vtable, with the
//   terrain's sprites and the city the city screen shows (at 0x40c8 of the
//   map);
// - the statics of the interface's forms with their timers, controls and
//   surfaces, and the advisor's mood that script.txt's text picks
//   (0x009b22b0); the engine's (its lists, palettes, temp_str); the
//   interface's message pump; the path that the file search (0x0062e6f0)
//   builds; the C runtime's count of streams; and after the replay log,
//   the replay screen's.
//
// With a dump file, each value is written there with its path, so that two
// runs' dumps can be diffed. In a stack audit build with the heap audit on,
// a value with bytes that the game never set is marked `(unset)`, or
// `(freed)`: the dumps of the golden master's sessions find the fields to
// leave out. The hash runs on the main thread, at the
// script's `hash` step (platform/src/autotest.cpp), which this file registers it
// with.

#include "platform/log.h"
#include "civ3/game/city.h"
#include "civ3/guest/code.h"
#include "civ3/game/game.h"
#include "civ3/game/player.h"
#include "civ3/game/replay.h"
#include "civ3/game/scenario.h"
#include "civ3/game/trade_net.h"
#include "civ3/game/unit.h"
#include "civ3/ui/main_screen.h"
#include "civ3/ui/mp_filters.h"
#include "civ3/ui/replay_screen.h"
#include "platform/host/autotest.h"
#include "civ3/guest/inspect.h"
#include "platform/hash.h"
#include "civ3/guest/word.h"

#include <algorithm>
#include <cinttypes>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <initializer_list>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <type_traits>
#include <unordered_map>
#include <utility>
#include <vector>

#include "original_offsets.h"

namespace civ3::state {

namespace {

// Globals can contain widened pointers and arrays of widened records. Resolve a
// field through its owning layout before falling back to a literal or other symbol.
struct ImageObject {
	inspect::Address first;
	size_t bytes;
	uint32_t identity;
	uint32_t (*offset)(size_t);
};
template <class T, class V> ImageObject image_object(V v, uint32_t id) {
	return {inspect::address(v), sizeof(T), id, &original::offset<T>};
}
std::optional<uint32_t> image_symbol(inspect::Address address) {
	const GlobalMemory memory = inspect::memory();
	static const ImageObject objects[] = {
		image_object<GameLayout>(the_game(memory), globals::game),
		image_object<ScenarioLayout>(the_scenario(memory), globals::scenario),
		image_object<PlayerLayout[Player::count]>(the_players(memory), globals::players),
	};
	for (const auto& object : objects) {
		const auto delta = reinterpret_cast<uintptr_t>(address) - reinterpret_cast<uintptr_t>(object.first);
		if (delta < object.bytes) return object.identity + object.offset(delta);
	}
	if (const auto at = inspect::source_image().locate(address)) return at->symbol;
	return {};
}

class Hasher;

void visit(Hasher& h, const biq::IntVector& v);
void visit(Hasher& h, const biq::Building& v);
void visit(Hasher& h, const biq::Government& v);
void visit(Hasher& h, const biq::Civilization& v);
void visit(Hasher& h, const biq::City& v);
void visit(Hasher& h, const biq::Leader& v);
void visit(Hasher& h, const biq::GameSetup& v);
void visit(Hasher& h, const biq::Rules& v);
void visit(Hasher& h, const biq::Tech& v);
void visit(Hasher& h, const biq::Terrain& v);
void visit(Hasher& h, const biq::UnitType& v);
void visit(Hasher& h, const DataIO& v);
void visit(Hasher& h, const Random& v);
void visit(Hasher& h, const Date& v);
void visit(Hasher& h, const Game& v);
void visit(Hasher& h, const UnitEscorters& v);
void visit(Hasher& h, const Animation& v);
void visit(Hasher& h, const Unit& v);
void visit(Hasher& h, const IdSlot& v);
void visit(Hasher& h, const IdList& v);
void visit(Hasher& h, const Tile& v);
void visit(Hasher& h, const MapJob& v);
void visit(Hasher& h, const Map& v);
void visit(Hasher& h, const Scenario& v);
void visit(Hasher& h, const TripleList& v);
void visit(Hasher& h, const PlayerHash& v);
void visit(Hasher& h, const Culture& v);
void visit(Hasher& h, const Player& v);
void visit(Hasher& h, const CityBuildings& v);
void visit(Hasher& h, const CityOrder& v);
void visit(Hasher& h, const City& v);
void visit(Hasher& h, const TileUnits& v);
void visit(Hasher& h, const PathStep& v);
void visit(Hasher& h, const TradeNet& v);
void visit(Hasher& h, const ReplayTurn& v);
void visit(Hasher& h, const ReplayEntry& v);
void visit(Hasher& h, const Replay& v);

template <class V> concept view = requires { typename V::Layout; };
template <class V> concept walked = requires(Hasher& h, const V& v) { visit(h, v); };

class Hasher {
public:
	explicit Hasher(std::FILE* dump) : dump_(dump) {}

	// Counts read from the active scenario bound the game-owned arrays.
	int32_t building_count{}, unit_type_count{}, resource_count{}, spaceship_part_count{}, tech_count{};
	uint32_t tile_count{};

	uint64_t value() const { return h_; }
	uint64_t elsewhere() const { return elsewhere_; }

	// An object of the walk, which pointers into [addr, addr + size) resolve
	// to: kind[index], or kind[outer][index] for one inside another.
	template <class Layout> void object(const char* kind, int32_t outer, int32_t index, inspect::Address addr) {
		if (addr) objects_[addr] = {addr + sizeof(Layout), kind, outer, index, &original::offset<Layout>};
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

	// An exclusion must still name a field. A rename otherwise changes the
	// hash without changing the game state.
	template <class V> void fields(const V& v, std::initializer_list<std::string_view> skip = {}) {
		size_t skipped = 0;
		v.for_each_field([&](const char* name, const auto& p) {
			if (std::find(skip.begin(), skip.end(), name) == skip.end()) (*this)(name, p);
			else ++skipped;
		});
		if (skipped != skip.size()) platform::fatal("value hash: an excluded field is missing");
	}

	// `count` elements at the pointer, or what the pointer is when it points
	// at no memory for them.
	template <class P> void array(const char* name, const Ptr<P>& p, int64_t count) {
		const Path path(*this, name);

		const size_t bytes = count > 0 ? static_cast<size_t>(count) * elem_size<P> : 0;

		inspect::Address a = inspect::address(p.get());
		if (!bytes || !inspect::readable(a, bytes)) {
			pointer(a);
			return;
		}

		for (int64_t i = 0; i < count; ++i) at(i, p[static_cast<uint32_t>(i)]);
	}
	// An MSVC std::vector's elements, from first to last.
	template <class P> void vector(const char* name, const Ptr<P>& first, const Ptr<P>& last) {
		inspect::Address a = inspect::address(first.get()), b = inspect::address(last.get());
		array(name, first, a && !std::less<inspect::Address>{}(b, a) ? (b - a) / elem_size<P> : 0);
	}

	// A C string at a guest address that a uint32_t field holds, or what the
	// field is when it is null.

	template <class P> void string(const char* name, const Ptr<P>& f) { string_at(name, inspect::address(f.get())); }
	void string_at(const char* name, inspect::Address a) {
		const Path path(*this, name);

		if (!a || !inspect::readable(a, 1)) {

			pointer(a);
			return;
		}
		const std::string_view s = inspect::string(a);
		mix(s.data(), s.size());

		leaf('s', s.size(), dump_ ? quoted(s).c_str() : "");
	}
	// A dword kept in host memory, hashed as a Field<uint32_t> of guest
	// memory with the same value is: a state that a build keeps in the host
	// and the other in the guest (the C runtime's rand's). The ranges record
	// has no address for it.
	void host_dword(const char* name, uint32_t v) {
		const Path path(*this, name);
		uint8_t bytes[4];
		for (int k = 0; k < 4; ++k) bytes[k] = static_cast<uint8_t>(v >> 8 * k);
		mix(bytes, sizeof bytes);
		char text[24] = {};
		if (dump_) std::snprintf(text, sizeof text, "%#" PRIx64, static_cast<uint64_t>(v));
		leaf('i', sizeof v, text);
	}
	// An element of `n` bytes as they are, which the dump shows as their
	// hash: for large tables, which a line per value would make too long to
	// diff.
	void bytes(int64_t index, inspect::Address a, uint32_t n) {
		const Path path(*this, index);
		mix(a, n);

		char text[24] = {};
		if (dump_) std::snprintf(text, sizeof text, "%016" PRIx64, platform::fnv1a64(a, n, platform::fnv_basis));
		leaf('b', n, text);
	}

	template <class P> void pointer(const char* name, const Ptr<P>& f) {
		const Path path(*this, name);

		pointer(inspect::address(f.get()));
	}

private:
	struct Object {
		inspect::Address end;
		const char* kind;
		int32_t outer, index;
		uint32_t (*original_offset)(size_t);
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
		~Path() {
			h_.path_.resize(size_);

		}
		Path(const Path&) = delete;
		Path& operator=(const Path&) = delete;

	private:
		Hasher& h_;
		size_t size_;
	};

	// The bytes as the game stores them, floats too, so that a NaN keeps its
	// bits.
	template <class T> void any(const Field<T>& f) {

		if constexpr (std::is_floating_point_v<T>) {
			const auto bits = f.bits().get();
			mix(&bits, sizeof(bits));
		} else {
			const T value = f.get();
			mix(&value, sizeof(value));
		}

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

		pointer(inspect::address(p.get()));
	}
	template <class P, size_t N> void any(const Array<P, N>& a) {
		for (size_t i = 0; i < N; ++i) at(static_cast<int64_t>(i), a[static_cast<uint32_t>(i)]);
	}
	// A text is hashed whole and goes to no field of the ranges: the overrides
	// check has no record of its bytes (game|password[], tools/tester/data/limits.toml).
	template <size_t N> void any(const Text<N>& t) {
		const std::string_view s = t.get();
		mix(s.data(), s.size());

		leaf('s', s.size(), dump_ ? quoted(s).c_str() : "");
	}
	// A vfptr, a vbptr or a function pointer is hashed as the dword it is, as
	// before it had a type of its own: an address in the image, the same in
	// every process.
	void any(const VptrField& f) { image_word(f.get() ? f.get().table()->identity : 0); }
	template <class Sig, Convention C> void any(const CodeField<Sig, C>& f) { image_word(f.get() ? function_identities().at(f.get().target()) : 0); }
	// A word that holds a pointer or an integer by the path that set it.
	void any(const WordField& f) {
		const auto word = f.get().bits();
		image_word(image_symbol(reinterpret_cast<inspect::Address>(word)).value_or(static_cast<uint32_t>(word)));
	}
	void image_word(uint32_t value) {
		mix(&value, sizeof(value));
		char text[24]{};
		if (dump_) std::snprintf(text, sizeof(text), "%#x", value);
		leaf('i', sizeof(value), text);
	}
	template <view V> void any(const V& v) {
		if constexpr (walked<V>) visit(*this, v);
		else fields(v);
	}

	void pointer(inspect::Address a) {

		char text[96] = {};
		if (!a) {
			leaf('p', 0, "null");
			return;
		}
		if (const auto location = image_symbol(a)) {
			const uint32_t symbol = *location;
			mix(&symbol, sizeof(symbol));
			const bool jgl = symbol >= 0x10000000;
			if (dump_) std::snprintf(text, sizeof text, "%s+%#x", jgl ? "jgl.dll" : "Civ3Conquests.exe",
			                        symbol - (jgl ? 0x10000000u : 0x00400000u));
			leaf('p', 1, text);
			return;
		}
		const auto it = objects_.upper_bound(a);
		if (it != objects_.begin() && a < std::prev(it)->second.end) {
			const auto& [base, o] = *std::prev(it);
			const uint32_t off = o.original_offset(static_cast<size_t>(a - base));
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

	void mix(const void* p, size_t n) { h_ = platform::fnv1a64(p, n, h_); }
	// After a value's bytes, its kind and size, which keep apart the values
	// that their bytes alone would not (a string and the next field's bytes).
	void leaf(char kind, uint64_t size, const char* text) {
		uint8_t tag[5] = {static_cast<uint8_t>(kind)};
		for (int k = 0; k < 4; ++k) tag[1 + k] = static_cast<uint8_t>(size >> 8 * k);
		mix(tag, sizeof tag);
		if (dump_) std::fprintf(dump_, "%s = %s\n", path_.c_str(), text);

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

	std::FILE* dump_;

	uint64_t h_ = platform::fnv_basis;
	uint64_t elsewhere_ = 0;

	std::string path_;
	std::map<inspect::Address, Object> objects_;

};

// The scenario's sections.

// An MSVC 6 std::vector's allocator is an empty class's byte, copied from
// the stack where the vector is made: not the game's.
void visit(Hasher& h, const biq::IntVector& v) { h.vector("items", v.first(), v.last()); }
// The records' bit sets and formats, which the readers read from the file.
void visit(Hasher& h, const biq::Building& v) { h.fields(v); }
void visit(Hasher& h, const biq::Government& v) {
	h.fields(v, {"relations"});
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
void visit(Hasher& h, const biq::Tech& v) { h.fields(v); }
// The landmark's yields and bonuses are numbers as the terrain's are
// (map_yields.cpp, terrain_default_landmark).
void visit(Hasher& h, const biq::Terrain& v) {
	h.fields(v, {"resource_bits"});
	h.array("resource_bits", v.resource_bits(), (static_cast<int64_t>(v.resource_count()) + 7) / 8);
}
void visit(Hasher& h, const biq::UnitType& v) {
	h.fields(v);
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

void visit(Hasher& h, const Random& v) { h.fields(v); }

// A date's text, whose bytes past its NUL are the heap's or a temporary's
// that nothing set ("the dates' bytes" above), and the dword after its year.
void visit(Hasher& h, const Date& v) { h.fields(v, {"text", "unknown_6c"}); }

// The game object's arrays, by the scenario's counts as the GAME record has
// them.
void visit(Hasher& h, const Game& g) {
	h.fields(g, {"per_continent", "per_tech_1", "wonder_cities", "wonders_built", "building_kinds",
	          "building_kinds_often", "unit_type_kinds", "unit_type_kinds_often", "tech_kinds"});
	h.array("per_continent", g.per_continent(), g.continent_count());
	h.array("per_tech_1", g.per_tech_1(), h.tech_count);
	h.array("wonder_cities", g.wonder_cities(), h.building_count);
	h.array("wonders_built", g.wonders_built(), h.building_count);
	h.array("building_kinds", g.building_kinds(), h.building_count);
	h.array("building_kinds_often", g.building_kinds_often(), h.building_count);
	h.array("unit_type_kinds", g.unit_type_kinds(), h.unit_type_count);
	h.array("unit_type_kinds_often", g.unit_type_kinds_often(), h.unit_type_count);
	h.array("tech_kinds", g.tech_kinds(), h.tech_count);
}

// The map and its tiles. A tile's `effect` is an animation's address.
void visit(Hasher& h, const Tile& t) {
	h.fields(t, {"effect", "unknown_06", "unknown_21"});
	h.pointer("effect", t.effect());
}
void visit(Hasher& h, const MapJob& j) { h.fields(j); }
void visit(Hasher& h, const Map& m) {
	h.fields(m, {"tiles", "renderer"});
	h("renderer", m.renderer().surface().vfptr());

	h.group("tiles", [&] {
		for (uint32_t i = 0; i < m.tile_count(); ++i) {
			const Ptr<Tile> t = m.tiles()[i];
			if (t && inspect::readable(inspect::address(t.get()), sizeof(TileLayout))) h.at(i, *t);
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

// An animation (units' and cities'): its kinds' sounds are the media's heap
// objects, which it holds as numbers; the step's playback state that the
// constructor leaves as the heap's bytes (0x00402270 writes none of 0x54,
// 0xe0, 0xec, 0x100, 0x10c, 0x114 to 0x120 and 0x128) until a step, a move or
// its art's load sets it, and its two FLC playback objects at 0x58 and 0x9c
// (the animation view previously exposed neither). These are media state,
// which the builds with and without the hand-written
// code leave differently while they play the same game.
void visit(Hasher& h, const Animation& a) {
	h.fields(a, {"unknown_54", "player", "player2", "unknown_e0", "pending", "frame_length", "unknown_10c", "last_kind", "next_kind",
	             "last_direction", "next_direction", "race", "sounds"});
}

void visit(Hasher& h, const UnitEscorters& v) {
	h.fields(v, {"ids"});
	const biq::IntVector ids = v.ids();
	h.vector("ids", ids.first(), ids.last());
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
void visit(Hasher& h, const CityOrder& o) { h.fields(o); }
void visit(Hasher& h, const City& c) {
	h.fields(c, {"timer_vector", "unknown_29", "old_founding_year",
	          "unknown_60", "unknown_69", "unknown_a1", "unknown_d5", "teleports"});
	const biq::IntVector timers = c.timer_vector();
	h.vector("timers", timers.first(), timers.last());
	const IdList citizens = c.citizens();
	h.group("citizen_objects", [&] {
		for (int32_t id = 0; id <= citizens.last(); ++id)
			if (inspect::Address a = inspect::address(citizens.object(id))) h.at(id, inspect::object<Citizen>(a));
	});
}

// A player's lists of three dwords: their nodes, from the head, by their
// items (the links are the nodes' addresses).
void visit(Hasher& h, const TripleList& l) {
	h.fields(l, {"head", "tail"});
	h.group("nodes", [&] {
		inspect::Address a = inspect::address(l.head().get());
		for (int32_t i = 0; i < l.count() && a && inspect::readable(a, sizeof(TripleNodeLayout)); ++i) {
			const TripleNode n = inspect::object<TripleNode>(a);
			h.at(i, n.item());
			a = inspect::address(n.next().get());
		}
	});
}
void visit(Hasher& h, const PlayerHash& v) {
	h.fields(v, {"buckets"});
	h.pointer("buckets", v.buckets());
}
void visit(Hasher& h, const Culture& v) { h.fields(v); }
void visit(Hasher& h, const Player& p) {
	h.fields(p, {"building_counts", "improvements_ordered", "improvement_weights", "small_wonder_cities", "small_wonders_announced", "unit_type_counts",
	             "units_ordered", "unit_weights", "spaceship_parts", "unknown_1600", "unknown_1604", "unknown_1608",
	             "unknown_160c", "cities_on_landmass", "unknown_1614", "spare_resources"});
	// Not allocated, the arrays' pointers are whatever they were.
	if (p.arrays_allocated()) {
		h.array("building_counts", p.building_counts(), h.building_count);
		h.array("improvements_ordered", p.improvements_ordered(), h.building_count);
		h.array("improvement_weights", p.improvement_weights(), h.building_count);
		h.array("small_wonder_cities", p.small_wonder_cities(), h.building_count);
		h.array("small_wonders_announced", p.small_wonders_announced(), h.building_count);
		h.array("unit_type_counts", p.unit_type_counts(), h.unit_type_count);
		h.array("units_ordered", p.units_ordered(), h.unit_type_count);
		h.array("unit_weights", p.unit_weights(), h.unit_type_count);
		h.array("spaceship_parts", p.spaceship_parts(), h.spaceship_part_count);
		h.array("unknown_1614", p.unknown_1614(), static_cast<int64_t>(h.resource_count) * Player::count * 3);
		h.array("spare_resources", p.spare_resources(), h.resource_count);
	}
	// A bit set by landmass (ai_player.cpp's recompute_landmasses).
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
void visit(Hasher& h, const PathStep& s) { h.fields(s); }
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
			h.bytes(i, inspect::address(t.connections()[i]), sizeof(TradeNetLayout::connections[0]));
	});
}

// The replay's lists, by their items in order. The bytes that the
// constructors copy from their frames or arguments are left out.
template <class V> void std_list(Hasher& h, const char* name, inspect::Address head, int32_t count) {
	h.group(name, [&] {
		if (!head || !inspect::readable(head, sizeof(ListNodeLayout))) return;
		inspect::Address a = inspect::address(inspect::object<ListNode>(head).next().get());
		for (int32_t i = 0; i < count && a != head && inspect::readable(a, sizeof(ListNodeLayout)); ++i) {
			const ListNode node = inspect::object<ListNode>(a);
			inspect::Address item = inspect::address(node.value().get());
			if (item && inspect::readable(item, sizeof(typename V::Layout))) h.at(i, inspect::object<V>(item));
			else h.at(i, node.value());
			a = inspect::address(node.next().get());
		}
	});
}
void visit(Hasher& h, const ReplayEntry& e) {
	h.fields(e, {"text"});
	h.string("text", e.text());
}
void visit(Hasher& h, const ReplayTurn& t) {
	h.fields(t, {"entries_allocator", "entries", "cursor"});
	std_list<ReplayEntry>(h, "entries", inspect::address(t.entries().get()), t.entry_count());
}
void visit(Hasher& h, const Replay& r) {
	h.fields(r, {"turns_allocator", "turns", "cursor"});
	std_list<ReplayTurn>(h, "turns", inspect::address(r.turns().get()), r.turn_count());
}

// The scenario's records, by section, as objects that pointers resolve to.
template <class V> void sections(Hasher& h, const char* kind, const Ptr<V>& p, int32_t count) {
	if (!p) return;
	for (int32_t i = 0; i < count; ++i) h.object<typename V::Layout>(kind, -1, i, inspect::address(p.get()) + i * elem_size<V>);
}

// The walk of the game's state, from its static objects.
void walk(Hasher& h) {
	const GlobalMemory memory = inspect::memory();
	const Scenario scenario = the_scenario(memory);
	const Map map = scenario.map();
	const IdList units = the_unit_list(memory), cities = the_city_list(memory);

	h.building_count = scenario.building_count();
	h.unit_type_count = scenario.unit_type_count();
	h.resource_count = scenario.resource_count();
	h.spaceship_part_count = scenario.rules().spaceship_part_count();
	h.tech_count = scenario.tech_count();
	h.tile_count = map.tile_count();

	// The objects, first: a pointer resolves to one that is hashed later.
	for (uint32_t i = 0; i < map.tile_count() && map.tiles().get(); ++i)
		h.object<TileLayout>("tile", -1, static_cast<int32_t>(i), inspect::address(map.tiles()[i].get()));
	for (int32_t id = 0; id <= units.last(); ++id)
		h.object<UnitLayout>("unit", -1, id, inspect::address(units.object(id)));
	for (int32_t id = 0; id <= cities.last(); ++id) {
		inspect::Address a = inspect::address(cities.object(id));
		h.object<CityLayout>("city", -1, id, a);
		if (!a) continue;
		const IdList citizens = inspect::object<City>(a).citizens();
		for (int32_t k = 0; k <= citizens.last(); ++k)
			h.object<CitizenLayout>("citizen", id, k, inspect::address(citizens.object(k)));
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

	h("game", the_game(memory));
	h("scenario", scenario);
	h("players", the_players(memory));
	h("unit_list", units);
	h.group("units", [&] {
		for (int32_t id = 0; id <= units.last(); ++id)
			if (inspect::Address a = inspect::address(units.object(id))) h.at(id, inspect::object<Unit>(a));
	});
	h("city_list", cities);
	h.group("cities", [&] {
		for (int32_t id = 0; id <= cities.last(); ++id)
			if (inspect::Address a = inspect::address(cities.object(id))) h.at(id, inspect::object<City>(a));
	});
	h("tile_units", the_tile_units(memory));
	h("trade_net", the_trade_net(memory));
	h("replay", the_replay(memory));
	// The C runtime's rand state.
	if (const platform::host::autotest::RandState state = platform::host::autotest::rand_state()) {
		h.host_dword("holdrand", state());
	}
}

uint64_t value_hash(std::FILE* dump, uint64_t& elsewhere) {
	Hasher h(dump);
	walk(h);
	if (const char* chat = std::getenv("CIV3R_HASH_CHAT"); chat && *chat) {
		// Multiplayer replays can check the text delivered to the chat log
		// (0x00554050) without hashing its fonts or when it was drawn.
		const MainGui gui = the_main_gui(inspect::memory());
		const uint32_t count = gui.message_from().count;
		const uint32_t first = gui.next_message();
		h.group("received_chat", [&] {
			for (uint32_t i = 0; i < count; ++i) {
				const uint32_t slot = (first + i) % count;
				const int32_t sender = gui.message_from()[slot];
				if (sender <= 0 || sender >= 32) continue;
				h("sender", gui.message_from()[slot]);
				h("text", gui.messages()[slot]);
			}
		});
	}
	// Back removes the golden-age row from the event list (0x0058f950).
	// Track the list contents' count while Summary Replay is open.
	const ReplayScreen replay = the_replay_screen(inspect::memory());
	if (replay.form().window().style() & Window::open_style)
		h("summary_replay_event_count", replay.events().base().rows().count());

	// Reopening the lobby's Filters screen loads the checked boxes and
	// ping cap that Apply kept (0x0047d580, 0x0047b850).
	const MpFilters filters = the_mp_filters(inspect::memory());
	if (filters.form().window().style() & Window::open_style) {
		h("mp_filter_boxes", filters.checked());
		h("mp_filter_ping", filters.ping());
	}
	elsewhere = h.elsewhere();
	return h.value();
}

[[maybe_unused]] const bool registered = (platform::host::autotest::set_value_hash(value_hash), true);

} // namespace
} // namespace civ3::state
