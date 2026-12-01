// Value-based state hash: walks game views field-by-field so hashes are
// independent of heap layout, skipping padding, unset fields, and UI/media state.
// With a dump file, logs each visited path and value for diffing.

#include "platform/log.h"
#include "civ3/game/city.h"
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
#include "civ3/inspect.h"
#include "platform/hash.h"

#include <algorithm>
#include <cinttypes>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>
#include <string_view>
#include <type_traits>

#include "original_offsets.h"
#include "civ3/game/state.h"
#include "civ3/ui/state.h"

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
template <class T> ImageObject image_object(const T& object, uint32_t id) {
	return {inspect::address(&object), sizeof(T), id, &original::offset<T>};
}
std::optional<uint32_t> image_symbol(inspect::Address address) {
	static const ImageObject objects[] = {
		image_object(the_game(), globals::game),
		image_object(the_scenario(), globals::scenario),
		image_object(the_players(), globals::players),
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
void visit(Hasher& h, const Fighter& v);
void visit(Hasher& h, const Date& v);
void visit(Hasher& h, const Game& v);
void visit(Hasher& h, const UnitEscorters& v);
void visit(Hasher& h, const DwordList& v);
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

// A type with a walk of its own: one for exactly it, not for a base (a
// class derived from DataIO is walked by its own fields, its base among them).
template <class V> concept walked = requires { static_cast<void (*)(Hasher&, const V&)>(&visit); };
// The class whose fields a class has: itself, or the base it takes them
// from where it adds none.
template <class V> using fields_class = std::remove_pointer_t<decltype(std::declval<const V&>().civ3_fields_class())>;

// The name from CIV3_FIELDS is a template argument so an omitted subtree
// is never instantiated, and an unclassified data pointer fails to compile.
template <size_t N> struct FieldName {
	char text[N];
	consteval FieldName(const char (&name)[N]) { std::copy_n(name, N, text); }
	constexpr std::string_view view() const { return {text, N - 1}; }
};

template <FieldName... names> constexpr bool named([[maybe_unused]] std::string_view field) {
	return ((field == names.view()) || ...);
}
template <FieldName... names> struct References {};
template <FieldName... names> struct Presence {};

template <class T> bool readable_array(const T* p, int64_t count) {
	return p && count >= 0 && static_cast<uint64_t>(count) <= inspect::available(inspect::address(p)) / sizeof(T);
}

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

	// Skipped members are excluded or emitted explicitly by the visitor in
	// their historical stream position. All other fields dispatch in place.
	template <FieldName... skipped, class V, FieldName... refs, FieldName... flags>
	void fields(const V& v, References<refs...> = {}, Presence<flags...> = {}) {
		static_assert([] {
			size_t found = 0;
			V::template for_each_layout_field<V>([&](auto, std::string_view name, auto) {
				if (named<skipped..., refs..., flags...>(name)) ++found;
			});
			return found == sizeof...(skipped) + sizeof...(refs) + sizeof...(flags);
		}(), "missing or duplicate value-hash field");
		v.for_each_field([&]<FieldName name>(const auto& value) {
			if constexpr (named<refs..., flags...>(name.view()))
				static_assert(std::is_pointer_v<std::remove_cvref_t<decltype(value)>>, "classify pointer arrays element by element");
			if constexpr (named<refs...>(name.view())) pointer(name.text, value);
			else if constexpr (named<flags...>(name.view())) presence(name.text, value);
			else if constexpr (!named<skipped...>(name.view())) (*this)(name.text, value);
		});
	}

	// Only owners call these readers. An extent bounds a read; it cannot
	// establish that the address still belongs to the original object.
	template <class T> void array(const char* name, T* p, int64_t count) {
		const Path path(*this, name);
		if (count == 0) return marker(p, "empty buffer", "empty buffer (null)");
		if (!readable_array(p, count))
			return marker(p, "unreadable buffer", "unreadable buffer (null)");
		for (int64_t i = 0; i < count; ++i) at(i, p[i]);
	}
	template <class T> void vector(const char* name, T* first, T* last) {
		// resize/insert keep first and last in one allocation, with last
		// allowed to be one past it. Two null endpoints are an empty vector.
		if (!first && !last) return array(name, first, 0);
		const auto a = reinterpret_cast<uintptr_t>(first), b = reinterpret_cast<uintptr_t>(last);
		if (!first || b < a || (b - a) % sizeof(T)) return array(name, first, -1);
		array(name, first, (b - a) / sizeof(T));
	}

	void string(const char* name, const char* text) {
		const Path path(*this, name);
		if (!text) return marker(nullptr, "", "null string");
		const auto a = inspect::address(text);
		if (!inspect::readable(a, 1)) return marker(text, "unreadable string", "");
		const std::string_view s = inspect::string(a);
		mix(s.data(), s.size());
		leaf('s', s.size(), dump_ ? quoted(s).c_str() : "");
	}
	template <class T> void item(int64_t index, const T* p) {
		if (inspect::readable(inspect::address(p), sizeof(T))) return at(index, *p);
		const Path path(*this, index);
		marker(p, "unreadable item", "null item");
	}
	// Some list and table failures historically contributed no hash bytes.
	void note(const char* text) {
		if (dump_) std::fprintf(dump_, "%s = %s\n", path_.c_str(), text);
	}
	// Hash a host uint32_t (e.g. CRT rand state) in little-endian order.
	void host_dword(const char* name, uint32_t v) {
		const Path path(*this, name);
		uint8_t bytes[4];
		for (int k = 0; k < 4; ++k) bytes[k] = static_cast<uint8_t>(v >> 8 * k);
		mix(bytes, sizeof bytes);
		char text[24] = {};
		if (dump_) std::snprintf(text, sizeof text, "%#" PRIx64, static_cast<uint64_t>(v));
		leaf('i', sizeof v, text);
	}
	// Hash a large table row as raw bytes (dumped as its hash to keep diffs readable).
	void bytes(int64_t index, inspect::Address a, uint32_t n) {
		const Path path(*this, index);
		mix(a, n);
		char text[24] = {};
		if (dump_) std::snprintf(text, sizeof text, "%016" PRIx64, platform::fnv1a64(a, n, platform::fnv_basis));
		leaf('b', n, text);
	}

	template <class T> void pointer(const char* name, const T* f) {
		const Path path(*this, name);
		pointer(inspect::address(f));
	}
	void presence(const char* name, const void* p) {
		const Path path(*this, name);
		marker(p, "present", "absent");
	}

	// set_unit_path compares only the complete Unit* passed by the caller.
	// An unrelated object or an interior pointer can never match that key.
	void path_unit(const Unit* key) {
		const Path path(*this, "key_unit");
		const auto a = inspect::address(key);
		const auto it = objects_.find(a);
		if (it != objects_.end() && std::string_view(it->second.kind) == "unit") pointer(a);
		else marker(key, "no live unit", "null");
	}

private:
	void marker(const void* p, const char* set, const char* empty) {
		if (p) ++elsewhere_;
		leaf('p', p ? 3 : 0, p ? set : empty);
	}

	struct Object {
		inspect::Address end;
		const char* kind;
		int32_t outer, index;
		uint32_t (*original_offset)(size_t);
	};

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

	// Hash raw representation bytes so float NaNs keep their exact bit pattern.
	template <class T> requires(std::is_arithmetic_v<T> || std::is_enum_v<T>) void any(const T& v) {
		mix(&v, sizeof(v));
		if constexpr (std::is_floating_point_v<T>) scalar_leaf(float_value(v));
		else scalar_leaf(v);
	}
	template <class T> void any(const Float<T>& f) {
		mix(&f.stored, sizeof(f.stored));
		scalar_leaf(static_cast<T>(f));
	}
	template <class T> void scalar_leaf(const T v) {
		char text[48] = {};
		if (dump_) {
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
	// Data pointers, including array elements, require a field-specific operation.
	template <class T> requires (!std::is_function_v<T>) void any(T* const&) = delete;
	template <class T, size_t N> void any(const T (&a)[N]) {
		for (size_t i = 0; i < N; ++i) at(static_cast<int64_t>(i), a[i]);
	}
	template <size_t N> void any(const civ3::FixedString<N>& t) {
		const std::string_view s = t.view();
		mix(s.data(), s.size());
		leaf('s', s.size(), dump_ ? quoted(s).c_str() : "");
	}
	// Hash vtable and function pointers by their original image address.
	void any(const Vtable& v) { image_word(v ? v.table()->identity : 0); }
	template <class R, class... A> void any(R (*f)(A...)) { image_word(f ? function_identity(f) : 0); }
	void image_word(uint32_t value) {
		mix(&value, sizeof(value));
		char text[24]{};
		if (dump_) std::snprintf(text, sizeof(text), "%#x", value);
		leaf('i', sizeof(value), text);
	}
	template <class V> requires(detail::plain_class<V>) void any(const V& v) {
		if constexpr (walked<V>) visit(*this, v);
		else if constexpr (!std::is_same_v<fields_class<V>, V>) any(static_cast<const fields_class<V>&>(v));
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
		marker(a, "unresolved reference", "null");
	}

	void mix(const void* p, size_t n) { h_ = platform::fnv1a64(p, n, h_); }
	// Mix a type+size tag after each value to prevent boundary collisions between fields.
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
void visit(Hasher& h, const biq::IntVector& v) {
	// first..last owns the elements; end is reserved capacity.
	h.fields<"allocator", "first", "last", "end">(v);
	h.vector("items", v.first, v.last);
}
// BIQ section resizers replace the owned record arrays. Each record's
// reader/reset likewise replaces its variable-length fields together with
// their counts (relations, names, buildings, starting units/techs, setup,
// rules and terrain resource bits). IntVector owns its reserved storage.
void visit(Hasher& h, const biq::Building& v) { h.fields(v); }
void visit(Hasher& h, const biq::Government& v) {
	h.fields<"relations">(v);
	h.array("relations", v.relations, v.relation_count);
}
void visit(Hasher& h, const biq::Civilization& v) {
	h.fields<"city_names", "military_leaders", "scientific_leaders">(v);
	h.array("city_names", v.city_names, v.city_name_count);
	h.array("military_leaders", v.military_leaders, v.military_leader_count);
	h.array("scientific_leaders", v.scientific_leaders, v.scientific_leader_count);
}
void visit(Hasher& h, const biq::City& v) {
	h.fields<"buildings">(v);
	h.array("buildings", v.buildings, v.building_count);
}
void visit(Hasher& h, const biq::Leader& v) {
	h.fields<"start_units", "start_techs">(v);
	h.array("start_units", v.start_units, v.start_unit_count);
	h.array("start_techs", v.start_techs, v.start_tech_count);
}
void visit(Hasher& h, const biq::GameSetup& v) {
	h.fields<"playable_civs", "civ_alliances">(v);
	h.array("playable_civs", v.playable_civs, v.playable_civ_count);
	h.array("civ_alliances", v.civ_alliances, v.playable_civ_count);
}
void visit(Hasher& h, const biq::Rules& v) {
	h.fields<"spaceship_parts", "culture_level_names">(v);
	h.array("spaceship_parts", v.spaceship_parts, v.spaceship_part_count);
	h.array("culture_level_names", v.culture_level_names, v.culture_level_count);
}
void visit(Hasher& h, const biq::Tech& v) { h.fields(v); }
void visit(Hasher& h, const biq::Terrain& v) {
	h.fields<"resource_bits">(v);
	h.array("resource_bits", v.resource_bits, (static_cast<int64_t>(v.resource_count) + 7) / 8);
}
void visit(Hasher& h, const biq::UnitType& v) {
	h.fields(v);
}

void visit(Hasher& h, const Scenario& s) {
	// renew_flavors owns the FLAV object; the palette belongs to interface
	// art. Neither allocation is itself a registered game object.
	h.fields<"buildings", "citizens", "cities", "colonies", "cultures", "difficulties", "eras", "espionage",
	             "experience", "civilizations", "resources", "governments", "leaders", "unit_types",
	             "start_locations", "techs", "worker_jobs", "terrains", "units", "world_sizes">(s, References<>{}, Presence<"flavors", "explosion_palette">{});
	h.array("buildings", s.buildings, s.building_count);
	h.array("citizens", s.citizens, s.citizen_count);
	h.array("cities", s.cities, s.city_count);
	h.array("colonies", s.colonies, s.colony_count);
	h.array("cultures", s.cultures, s.culture_count);
	h.array("difficulties", s.difficulties, s.difficulty_count);
	h.array("eras", s.eras, s.era_count);
	h.array("espionage", s.espionage, s.espionage_count);
	h.array("experience", s.experience, s.experience_count);
	h.array("civilizations", s.civilizations, s.civilization_count);
	h.array("resources", s.resources, s.resource_count);
	h.array("governments", s.governments, s.government_count);
	h.array("leaders", s.leaders, s.leader_count);
	h.array("unit_types", s.unit_types, s.unit_type_count);
	h.array("start_locations", s.start_locations, s.start_location_count);
	h.array("techs", s.techs, s.tech_count);
	h.array("worker_jobs", s.worker_jobs, s.worker_job_count);
	h.array("terrains", s.terrains, s.terrain_count);
	h.array("units", s.units, s.unit_count);
	h.array("world_sizes", s.world_sizes, s.world_size_count);
}

// Skip unset fields left uninitialized by constructors (e.g. DataIO::last_error).
void visit(Hasher& h, const DataIO& v) {
	// climate copies a frame-local Date's block into GAME. Only the date's
	// own block can still name fields at the checkpoint.
	const auto& date = the_game().date;
	if (&v == &date && v.block_begin != inspect::address(&date.text)) {
		h.fields<"last_error">(v, References<>{}, Presence<"block_begin", "block_end">{});
		return;
	}
	// set_block selects fields of the record or its enclosing owner. The
	// copied improvement bitmap can refer to its sibling in the same city.
	h.fields<"last_error">(v, References<"block_begin", "block_end">{});
}

void visit(Hasher& h, const Random& v) { h.fields(v); }

// The AI's weighing of an attack (eval_tile_vulnerability, 0x004a7280) leaves
// its attacker and defender in the record, and nothing clears them when those
// units die or another game is loaded: they then point at freed units.
void visit(Hasher& h, const Fighter& v) {
	h.fields(v, References<>{}, Presence<"attacker", "defender">{});
}

// Date::text and unknown_6c carry uninitialized stack/heap bytes.
void visit(Hasher& h, const Date& v) { h.fields<"text", "unknown_6c">(v); }

// GAME owns these allocations. Its record reader and the continent,
// wonder and kind array resizers free and replace the corresponding fields.
void visit(Hasher& h, const Game& g) {
	h.fields<"per_continent", "per_tech_1", "wonder_cities", "wonders_built", "building_kinds",
	          "building_kinds_often", "unit_type_kinds", "unit_type_kinds_often", "tech_kinds">(g);
	h.array("per_continent", g.per_continent, g.continent_count);
	h.array("per_tech_1", g.per_tech_1, h.tech_count);
	h.array("wonder_cities", g.wonder_cities, h.building_count);
	h.array("wonders_built", g.wonders_built, h.building_count);
	h.array("building_kinds", g.building_kinds, h.building_count);
	h.array("building_kinds_often", g.building_kinds_often, h.building_count);
	h.array("unit_type_kinds", g.unit_type_kinds, h.unit_type_count);
	h.array("unit_type_kinds_often", g.unit_type_kinds_often, h.unit_type_count);
	h.array("tech_kinds", g.tech_kinds, h.tech_count);
}

// The map and its tiles. A tile's `effect` is an animation's address.
void visit(Hasher& h, const Tile& t) {
	h.fields<"effect", "unknown_06", "unknown_21">(t);
	// The sizing copy in WorldRecord::record_size releases the last tile's
	// effect while the map can still hold its address.
	h.presence("effect", t.effect);
}
void visit(Hasher& h, const MapJob& j) { h.fields(j); }
void visit(Hasher& h, const Map& m) {
	// free_tiles deletes the tiles and clears their table. The other map
	// arrays are separate allocations; the renderer contributes its class.
	h.fields<"tiles", "renderer">(m, References<>{},
	    Presence<"landmass_regions", "tile_regions", "resource_counts", "continents">{});
	h("renderer", m.renderer.surface_vtable());

	h.group("tiles", [&] {
		if (!m.tile_count) return h.note("empty table");
		if (!readable_array(m.tiles, m.tile_count)) return h.note("unreadable tile table");
		for (uint32_t i = 0; i < m.tile_count; ++i) {
			h.item(i, m.tiles[i]);
		}
	});
}

// IdList::clear, Unit::despawn and the city reader remove or replace a
// slot when they hand its item to deferred deletion. Occupied slots retain
// their objects through the checkpoint, including a city's citizens.
// A slot's `item` is its object's list-item base, which
// resolves to the object, hashed apart.
void visit(Hasher& h, const IdSlot& s) {
	h.fields(s, References<"item">{});
}
void visit(Hasher& h, const IdList& l) {
	h.fields<"slots">(l);
	h.array("slots", l.slots, l.capacity);
}

// The list owns its allocation until ~DwordList. Its playback data is
// outside the checkpoint; the original stream records allocation presence.
void visit(Hasher& h, const DwordList& v) { h.fields(v, References<>{}, Presence<"array">{}); }

// release_animation (0x00406200) drops the last user without clearing info;
// refresh (0x00406120) can free the art while a city's animation survives.
// object points back to the unit containing the animation (0x00569a06).
// Skip uninitialized playback fields (0x00402270), FLC players, and sound handles.
void visit(Hasher& h, const Animation& a) {
	h.fields<"unknown_54", "player", "player2", "unknown_e0", "pending", "frame_length", "unknown_10c", "last_kind", "next_kind",
	             "last_direction", "next_direction", "race", "sounds">(a, References<"object">{}, Presence<"info">{});
}

void visit(Hasher& h, const UnitEscorters& v) {
	h.fields<"ids">(v);
	const biq::IntVector* ids = &v.ids;
	h.vector("ids", ids->first, ids->last);
}
// The go-to's path is its first path_length directions, of which it takes
// the last next; where the unit was drawn is not the game's.
void visit(Hasher& h, const Unit& u) {
	h.fields<"path", "unknown_1cc", "screen_rect", "unknown_26c">(u);
	const int32_t n = u.path_length;
	h.group("path", [&] {
		for (int32_t i = 0; i < n && i < static_cast<int32_t>(std::size(u.path)); ++i) h.at(i, u.path[i]);
	});
}

// CityBuildings::read and resize replace the entries together with count.
void visit(Hasher& h, const CityBuildings& b) {
	h.fields<"entries">(b);
	h.array("entries", b.entries, b.count);
}
void visit(Hasher& h, const CityOrder& o) { h.fields(o); }
// Occupied slots retain the list-item base until unlink. Use the same
// membership for registering identities and walking the owned records.
template <class T, class F> void list_objects(const IdList& list, F&& f) {
	for (int32_t id = 0; id <= list.last; ++id) {
		if (const auto* item = static_cast<const T*>(list.object(id))) f(id, *item);
	}
}

void visit(Hasher& h, const City& c) {
	h.fields<"timer_vector", "unknown_29", "old_founding_year",
	          "unknown_60", "unknown_69", "unknown_a1", "unknown_d5", "teleports">(c);
	const biq::IntVector* timers = &c.timer_vector;
	h.vector("timers", timers->first, timers->last);
	const IdList& citizens = c.citizens;
	h.group("citizen_objects", [&] {
		list_objects<Citizen>(citizens, [&](int32_t id, const Citizen& citizen) { h.at(id, citizen); });
	});
}

// These node types are projected by their lists, outside fields(). Require a
// decision about each link (including arrays of links) if their layouts grow.
template <class Node, FieldName... links> consteval bool node_links() {
	size_t found = 0;
	bool complete = true;
	Node::template for_each_layout_field<Node>([&](auto type, std::string_view name, auto) {
		using T = std::remove_all_extents_t<typename decltype(type)::type>;
		if constexpr (std::is_pointer_v<T> && !std::is_function_v<std::remove_pointer_t<T>>) {
			if (named<links...>(name)) ++found;
			else complete = false;
		}
	});
	return complete && found == sizeof...(links);
}

// TripleList::remove relinks both neighbours before deleting the node.
// Follow head/next; tail/prev are the same chain in reverse.
void visit(Hasher& h, const TripleList& l) {
	static_assert(node_links<TripleNode, "next", "prev">());
	h.fields<"head", "tail">(l);
	h.group("nodes", [&] {
		const TripleNode* node = l.head;
		if (l.count == 0) return h.note(l.head ? "list head with zero count" : "empty list");
		for (int32_t i = 0; i < l.count; ++i) {
			if (!inspect::readable(inspect::address(node), sizeof(*node))) return h.note("unreadable list node");
			h.at(i, node->item);
			node = node->next;
		}
	});
}
// PlayerHash owns its bucket array; only its allocation was in the stream.
void visit(Hasher& h, const PlayerHash& v) {
	h.fields<"buckets">(v);
	h.presence("buckets", v.buckets);
}
void visit(Hasher& h, const Culture& v) { h.fields(v); }
void visit(Hasher& h, const Player& p) {
	h.fields<"building_counts", "improvements_ordered", "improvement_weights", "small_wonder_cities", "small_wonders_announced", "unit_type_counts",
	             "units_ordered", "unit_weights", "spaceship_parts", "unknown_1600", "unknown_1604", "unknown_1608",
	             "unknown_160c", "cities_on_landmass", "unknown_1614", "spare_resources">(p);
	// allocate_arrays/free_arrays delimit the scenario arrays. The five
	// landmass arrays have a separate allocation and release cycle.
	if (p.arrays_allocated) {
		h.array("building_counts", p.building_counts, h.building_count);
		h.array("improvements_ordered", p.improvements_ordered, h.building_count);
		h.array("improvement_weights", p.improvement_weights, h.building_count);
		h.array("small_wonder_cities", p.small_wonder_cities, h.building_count);
		h.array("small_wonders_announced", p.small_wonders_announced, h.building_count);
		h.array("unit_type_counts", p.unit_type_counts, h.unit_type_count);
		h.array("units_ordered", p.units_ordered, h.unit_type_count);
		h.array("unit_weights", p.unit_weights, h.unit_type_count);
		h.array("spaceship_parts", p.spaceship_parts, h.spaceship_part_count);
		h.array("unknown_1614", p.unknown_1614, static_cast<int64_t>(h.resource_count) * Player::count * 3);
		h.array("spare_resources", p.spare_resources, h.resource_count);
	}
	h.array("unknown_1600", p.unknown_1600, p.landmass_count);
	h.array("unknown_1604", p.unknown_1604, p.landmass_count);
	h.array("unknown_1608", p.unknown_1608, p.landmass_count);
	h.array("unknown_160c", p.unknown_160c, p.landmass_count);
	h.array("cities_on_landmass", p.cities_on_landmass, p.landmass_count);
}

// Unit::enter copies the slots into a new table when it grows TileUnits.
void visit(Hasher& h, const TileUnits& l) {
	h.fields<"slots">(l);
	h.array("slots", l.slots, l.capacity);
}

// The searches' key, the kept arrays from the first search with flag 1
// that clears them on (before, they are the heap's), and the cities'
// connections, a row each in the dump.
void visit(Hasher& h, const PathStep& s) { h.fields(s); }
void visit(Hasher& h, const TradeNet& t) {
	h.fields<"key_unit", "per_tile", "kept_steps", "kept_frontier", "steps", "frontier", "count",
	             "connections">(t);
	// Despawn unlinks the unit before deferred deletion: at a hash in
	// between, no live search operand equals the key. Interturn recomputes
	// city connections (clearing the key) before flushing deletions; a
	// load sets up the network before placing the replacement units.
	// steps/frontier/count and per_tile are working storage for a search.
	h.path_unit(t.key_unit);
	if (t.kept_count) {
		h.array("kept_steps", t.kept_steps, h.tile_count);
		h.array("kept_frontier", t.kept_frontier, h.tile_count);
	}
	h.group("connections", [&] {
		for (uint32_t i = 0; i < std::size(t.connections); ++i)
			h.bytes(i, inspect::address(t.connections[i]), sizeof(TradeNet::connections[0]));
	});
}

// The replay's lists, by their items in order. The bytes that the
// constructors copy from their frames or arguments are left out.
template <class V> void std_list(Hasher& h, const char* name, const ListNode* head, int32_t count) {
	// Replay::clear owns the values and the nodes; prev is the reverse
	// link and the sentinel has no value. The save cursor is transient.
	static_assert(node_links<ListNode, "next", "prev", "value">());
	h.group(name, [&] {
		if (!inspect::readable(inspect::address(head), sizeof(*head))) return h.note("unreadable list head");
		const ListNode* node = head->next;
		if (count == 0) return h.note(node == head ? "empty list" : "list head with zero count");
		for (int32_t i = 0; i < count; ++i) {
			if (node == head) return h.note("short list");
			if (!inspect::readable(inspect::address(node), sizeof(*node))) return h.note("unreadable list node");
			h.item(i, static_cast<const V*>(node->value));
			node = node->next;
		}
	});
}
// ReplayEntry::read and Replay::add copy the text; the entry destructor frees it.
void visit(Hasher& h, const ReplayEntry& e) {
	h.fields<"text">(e);
	h.string("text", e.text);
}
void visit(Hasher& h, const ReplayTurn& t) {
	h.fields<"entries_allocator", "entries", "cursor">(t);
	std_list<ReplayEntry>(h, "entries", t.entries, t.entry_count);
}
void visit(Hasher& h, const Replay& r) {
	h.fields<"turns_allocator", "turns", "cursor">(r);
	std_list<ReplayTurn>(h, "turns", r.turns, r.turn_count);
}

// The scenario's records, by section, as objects that pointers resolve to.
template <class V> void sections(Hasher& h, const char* kind, V* p, int32_t count) {
	if (!readable_array(p, count)) return;
	for (int32_t i = 0; i < count; ++i) h.object<V>(kind, -1, i, inspect::address(p) + i * sizeof(V));
}

void walk(Hasher& h) {
	const Scenario& scenario = the_scenario();
	const Map& map = scenario.map;
	const IdList& units = the_unit_list(), &cities = the_city_list();

	h.building_count = scenario.building_count;
	h.unit_type_count = scenario.unit_type_count;
	h.resource_count = scenario.resource_count;
	h.spaceship_part_count = scenario.rules.spaceship_part_count;
	h.tech_count = scenario.tech_count;
	h.tile_count = map.tile_count;

	// The objects, first: a pointer resolves to one that is hashed later.
	if (readable_array(map.tiles, map.tile_count)) {
		for (uint32_t i = 0; i < map.tile_count; ++i) {
			const auto address = inspect::address(map.tiles[i]);
			if (inspect::readable(address, sizeof(Tile))) h.object<Tile>("tile", -1, static_cast<int32_t>(i), address);
		}
	}
	list_objects<Unit>(units, [&](int32_t id, const Unit& u) {
		h.object<Unit>("unit", -1, id, inspect::address(&u));
	});
	list_objects<City>(cities, [&](int32_t id, const City& city) {
		h.object<City>("city", -1, id, inspect::address(&city));
		list_objects<Citizen>(city.citizens, [&](int32_t k, const Citizen& citizen) {
			h.object<Citizen>("citizen", id, k, inspect::address(&citizen));
		});
	});
	sections(h, "BLDG", scenario.buildings, scenario.building_count);
	sections(h, "CTZN", scenario.citizens, scenario.citizen_count);
	sections(h, "CITY", scenario.cities, scenario.city_count);
	sections(h, "CLNY", scenario.colonies, scenario.colony_count);
	sections(h, "CULT", scenario.cultures, scenario.culture_count);
	sections(h, "DIFF", scenario.difficulties, scenario.difficulty_count);
	sections(h, "ERAS", scenario.eras, scenario.era_count);
	sections(h, "ESPN", scenario.espionage, scenario.espionage_count);
	sections(h, "EXPR", scenario.experience, scenario.experience_count);
	sections(h, "RACE", scenario.civilizations, scenario.civilization_count);
	sections(h, "GOOD", scenario.resources, scenario.resource_count);
	sections(h, "GOVT", scenario.governments, scenario.government_count);
	sections(h, "LEAD", scenario.leaders, scenario.leader_count);
	sections(h, "PRTO", scenario.unit_types, scenario.unit_type_count);
	sections(h, "SLOC", scenario.start_locations, scenario.start_location_count);
	sections(h, "TECH", scenario.techs, scenario.tech_count);
	sections(h, "TFRM", scenario.worker_jobs, scenario.worker_job_count);
	sections(h, "TERR", scenario.terrains, scenario.terrain_count);
	sections(h, "UNIT", scenario.units, scenario.unit_count);
	sections(h, "WSIZ", scenario.world_sizes, scenario.world_size_count);

	h("game", the_game());
	h("scenario", scenario);
	h("players", the_players());
	h("unit_list", units);
	h.group("units", [&] {
		list_objects<Unit>(units, [&](int32_t id, const Unit& item) { h.at(id, item); });
	});
	h("city_list", cities);
	h.group("cities", [&] {
		list_objects<City>(cities, [&](int32_t id, const City& item) { h.at(id, item); });
	});
	h("tile_units", the_tile_units());
	h("trade_net", the_trade_net());
	h("replay", the_replay());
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
		const MainGui& gui = the_main_gui();
		const uint32_t count = std::size(gui.message_from);
		const uint32_t first = gui.next_message;
		h.group("received_chat", [&] {
			for (uint32_t i = 0; i < count; ++i) {
				const uint32_t slot = (first + i) % count;
				const int32_t sender = gui.message_from[static_cast<int32_t>(slot)];
				if (sender <= 0 || sender >= 32) continue;
				h("sender", gui.message_from[static_cast<int32_t>(slot)]);
				h("text", gui.messages[static_cast<int32_t>(slot)]);
			}
		});
	}
	// Back removes the golden-age row from the event list (0x0058f950).
	// Track the list contents' count while Summary Replay is open.
	ReplayScreen& replay = the_replay_screen();
	if (replay.style & Window::open_style)
		h("summary_replay_event_count", replay.events.base()->rows.count);

	// Reopening the lobby's Filters screen loads the checked boxes and
	// ping cap that Apply kept (0x0047d580, 0x0047b850).
	const MpFilters& filters = the_mp_filters();
	if (filters.style & Window::open_style) {
		h("mp_filter_boxes", filters.checked);
		h("mp_filter_ping", filters.ping);
	}
	elsewhere = h.elsewhere();
	return h.value();
}

[[maybe_unused]] const bool registered = (platform::host::autotest::set_value_hash(value_hash), true);

} // namespace
} // namespace civ3::state
