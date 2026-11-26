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

namespace civ3::state {

namespace {

class Hasher;

// The layout fields that held a guest address as an integer until #481 gave
// them a pointer's type (`gaddr`): the walk hashes and records them as the
// dwords they were, so that a session's hashes and the ranges record stay
// those of the same state. A field that had a pointer's type before keeps
// hashing as what it points to. By layout, as type_name gives it, and field
// (scratch generator vh_dwords.py of #481, from the layouts at the commit
// before it and after).
// BEGIN dword_pointers
constexpr std::pair<std::string_view, std::string_view> dword_pointers[] = {
	{"civ3::AdvisorsFormLayout", "bold_font"},
	{"civ3::AdvisorsFormLayout", "plain_font"},
	{"civ3::AdvisorsFormLayout", "screens"},
	{"civ3::AerialViewLayout", "building_shadows"},
	{"civ3::AerialViewLayout", "building_sprites"},
	{"civ3::AerialViewLayout", "high_tower_shadows"},
	{"civ3::AerialViewLayout", "high_tower_sprites"},
	{"civ3::AerialViewLayout", "house_shadows"},
	{"civ3::AerialViewLayout", "house_sprites"},
	{"civ3::AerialViewLayout", "low_tower_shadows"},
	{"civ3::AerialViewLayout", "low_tower_sprites"},
	{"civ3::AerialViewLayout", "pieces"},
	{"civ3::AerialViewLayout", "plot_shadows"},
	{"civ3::AerialViewLayout", "plot_sprites"},
	{"civ3::AerialViewLayout", "road_sprites"},
	{"civ3::AnimationLayout", "sounds"},
	{"civ3::AnimatorLayout", "messages"},
	{"civ3::AnimatorLayout", "moving"},
	{"civ3::AnimatorLayout", "timers"},
	{"civ3::ArenaVirtualBaseLayout", "arena"},
	{"civ3::ButtonLayout", "alpha"},
	{"civ3::ButtonLayout", "colors"},
	{"civ3::ButtonLayout", "colors0"},
	{"civ3::ButtonLayout", "images"},
	{"civ3::ButtonLayout", "unknown_664"},
	{"civ3::CheckBoxLayout", "images"},
	{"civ3::CityFormLayout", "city"},
	{"civ3::CityFormLayout", "city_name_texts"},
	{"civ3::CityFormLayout", "culture_texts"},
	{"civ3::CityFormLayout", "garrison_texts"},
	{"civ3::CityFormLayout", "hover_tile"},
	{"civ3::CityFormLayout", "line_copy"},
	{"civ3::CityFormLayout", "queue_texts"},
	{"civ3::CityFormLayout", "section_labels"},
	{"civ3::CivilopediaEntryLayout", "lines"},
	{"civ3::CivilopediaEntryLayout", "more_lines"},
	{"civ3::CivilopediaLayout", "fonts"},
	{"civ3::CivilopediaMadeEntryLayout", "record_at"},
	{"civ3::CivilopediaRecordEntryLayout", "record_at"},
	{"civ3::CivilopediaStepLayout", "next"},
	{"civ3::CivilopediaStepLayout", "previous"},
	{"civ3::ContextMenuLayout", "owner"},
	{"civ3::ControlListLayout", "arena"},
	{"civ3::ControlListLayout", "cursor"},
	{"civ3::ControlListLayout", "first"},
	{"civ3::ControlNodeLayout", "allocation"},
	{"civ3::ControlNodeLayout", "control"},
	{"civ3::ControlNodeLayout", "next"},
	{"civ3::ControlNodeLayout", "previous"},
	{"civ3::CreditsEntryLayout", "next"},
	{"civ3::CreditsLayout", "entries"},
	{"civ3::CreditsLayout", "scroll_font"},
	{"civ3::CreditsLayout", "sprites"},
	{"civ3::CreditsLayout", "stack"},
	{"civ3::DemographicsLayout", "background"},
	{"civ3::DrawingFontLayout", "jgl_font"},
	{"civ3::FileBrowserLayout", "window"},
	{"civ3::FlcLayout", "owned_5c"},
	{"civ3::FlcLayout", "owned_60"},
	{"civ3::FlcLayout", "owned_6c"},
	{"civ3::FlcLayout", "owned_70"},
	{"civ3::FlcPlayerLayout", "cache"},
	{"civ3::FormLayout", "background_surface"},
	{"civ3::FormLayout", "frame_sprites"},
	{"civ3::HighScoreLayout", "next"},
	{"civ3::IdSlotLayout", "item"},
	{"civ3::ListBoxBaseLayout", "external_arena"},
	{"civ3::ListBoxBaseLayout", "fonts"},
	{"civ3::ListBoxLayout", "frame"},
	{"civ3::ListBoxLayout", "unknown_44"},
	{"civ3::ListNodeLayout", "next"},
	{"civ3::ListNodeLayout", "prev"},
	{"civ3::ListNodeLayout", "value"},
	{"civ3::ListPartLiveDefaultsLayout", "fonts"},
	{"civ3::MainScreenLayout", "city_font"},
	{"civ3::MainScreenLayout", "clicked_city"},
	{"civ3::MainScreenLayout", "clicked_unit"},
	{"civ3::MainScreenLayout", "current_unit"},
	{"civ3::MainScreenLayout", "cycle_cursor"},
	{"civ3::MainScreenLayout", "map_font"},
	{"civ3::MapMessageLayout", "font"},
	{"civ3::MapRedrawListLayout", "end"},
	{"civ3::MapRedrawListLayout", "first"},
	{"civ3::MapRedrawListLayout", "last"},
	{"civ3::MapRendererLayout", "city"},
	{"civ3::MapRendererLayout", "map_at"},
	{"civ3::MapViewLayout", "shown"},
	{"civ3::MapViewLayout", "target"},
	{"civ3::MenuItemLayout", "icon"},
	{"civ3::MenuUnitItemLayout", "unit"},
	{"civ3::MenuUnitItemsLayout", "end"},
	{"civ3::MenuUnitItemsLayout", "last"},
	{"civ3::NameListLayout", "arena"},
	{"civ3::NameListLayout", "base_arena"},
	{"civ3::NameListLayout", "cursor"},
	{"civ3::NameListLayout", "first"},
	{"civ3::NameNodeLayout", "base_arena"},
	{"civ3::NameNodeLayout", "next"},
	{"civ3::NameNodeLayout", "prev"},
	{"civ3::PalaceViewLayout", "palace"},
	{"civ3::PalaceViewLayout", "part_needs"},
	{"civ3::PalaceViewLayout", "places"},
	{"civ3::PalaceViewLayout", "style_sprites"},
	{"civ3::PaletteEffectLayout", "buffer"},
	{"civ3::PaletteEffectLayout", "object"},
	{"civ3::PaletteLayout", "jgl_palette"},
	{"civ3::PaletteListLayout", "arena"},
	{"civ3::PaletteListLayout", "current"},
	{"civ3::PaletteListLayout", "head"},
	{"civ3::PaletteListNodeLayout", "base_arena"},
	{"civ3::PaletteListNodeLayout", "item"},
	{"civ3::PaletteListNodeLayout", "next"},
	{"civ3::PaletteListNodeLayout", "prev"},
	{"civ3::PickerDropListLayout", "picker"},
	{"civ3::PickerFieldLayout", "picker"},
	{"civ3::PickerLayout", "button_sprites"},
	{"civ3::PickerLayout", "field_sprites"},
	{"civ3::PickerLayout", "parent"},
	{"civ3::PickerLayout", "window"},
	{"civ3::PickerPopupLayout", "picker"},
	{"civ3::PlayerHashLayout", "buckets"},
	{"civ3::PlayerSetupPickerLayout", "screen"},
	{"civ3::PopupChoicesStorageLayout", "words"},
	{"civ3::PopupLayout", "button_colors"},
	{"civ3::PopupLayout", "button_fonts"},
	{"civ3::PopupLayout", "cancel_pictures"},
	{"civ3::PopupLayout", "default_parent"},
	{"civ3::PopupLayout", "fonts"},
	{"civ3::PopupLayout", "frame"},
	{"civ3::PopupLayout", "ok_pictures"},
	{"civ3::PopupLayout", "owner"},
	{"civ3::PopupLayout", "picture"},
	{"civ3::PopupLayout", "title"},
	{"civ3::PopupLayout", "unknown_13d8"},
	{"civ3::PopupLayout", "unknown_13dc"},
	{"civ3::PtrListLayout", "head"},
	{"civ3::RadioListDefaultsLayout", "images"},
	{"civ3::RadioListLayout", "images"},
	{"civ3::RegionMapLayout", "font"},
	{"civ3::RegionMapLayout", "owner"},
	{"civ3::ReplayEntryLayout", "text"},
	{"civ3::ReplayLayout", "cursor"},
	{"civ3::ReplayLayout", "turns"},
	{"civ3::ReplayScreenLayout", "popup_form"},
	{"civ3::ReplayTurnLayout", "cursor"},
	{"civ3::ReplayTurnLayout", "entries"},
	{"civ3::ScenarioScreenLayout", "frame"},
	{"civ3::ScienceAdvisorLayout", "bold_font"},
	{"civ3::ScienceAdvisorLayout", "font"},
	{"civ3::ScienceAdvisorLayout", "small_font"},
	{"civ3::ScrollBarLayout", "colors"},
	{"civ3::SoundChannelLayout", "cursor"},
	{"civ3::SoundChannelLayout", "first"},
	{"civ3::SoundChannelLayout", "last"},
	{"civ3::SoundDeviceLayout", "inner"},
	{"civ3::SoundMemberLayout", "next"},
	{"civ3::SoundMemberLayout", "previous"},
	{"civ3::SoundMemberLayout", "sound"},
	{"civ3::SoundPlaylistLayout", "tracks"},
	{"civ3::SoundPlaylistProxyLayout", "tracks"},
	{"civ3::SoundProxyLayout", "filename"},
	{"civ3::SoundProxyLayout", "inner"},
	{"civ3::SoundProxyLayout", "next"},
	{"civ3::SoundProxyLayout", "previous"},
	{"civ3::SpriteLayout", "jgl_sprite"},
	{"civ3::SurfaceLayout", "dropdown_arrow"},
	{"civ3::SurfaceLayout", "fonts"},
	{"civ3::SurfaceLayout", "jgl_surface"},
	{"civ3::SurfaceLayout", "link_names"},
	{"civ3::TaggedListBoxLayout", "parent"},
	{"civ3::TaggedListBoxLayout", "values"},
	{"civ3::TextListItemLayout", "text"},
	{"civ3::TextListStagingLayout", "arena"},
	{"civ3::TextListStagingLayout", "text"},
	{"civ3::TileEffectLayout", "next"},
	{"civ3::TileEffectLayout", "prev"},
	{"civ3::TileLayout", "effect"},
	{"civ3::TradeAdvisorLayout", "label_font"},
	{"civ3::TradeNetLayout", "key_unit"},
	{"civ3::TutorialLayout", "texts"},
	{"civ3::UnitIdListLayout", "first"},
	{"civ3::UnitIdListLayout", "last"},
	{"civ3::UnitIdNodeLayout", "next"},
	{"civ3::UnitIdNodeLayout", "prev"},
	{"civ3::UnitTypeArtLayout", "palette"},
	{"civ3::VictoryStatusPickerLayout", "screen"},
	{"civ3::WindowHookDefaultsLayout", "event_hooks"},
	{"civ3::WindowHooksLayout", "event_hooks"},
	{"civ3::WindowLayout", "background_sprite"},
	{"civ3::WindowLayout", "caption_buttons"},
	{"civ3::WindowLayout", "closed_hook"},
	{"civ3::WindowLayout", "companion"},
	{"civ3::WindowLayout", "cursor_214"},
	{"civ3::WindowLayout", "cursor_image"},
	{"civ3::WindowLayout", "event_hooks"},
	{"civ3::WindowLayout", "frame_surfaces"},
	{"civ3::WindowLayout", "opened_hook"},
	{"civ3::WindowLayout", "parent"},
	{"civ3::WindowLayout", "refreshed_with"},
	{"civ3::WindowLayout", "routing_root"},
	{"civ3::WindowLayout", "scroll_h"},
	{"civ3::WindowLayout", "scroll_v"},
	{"civ3::WindowLayout", "title_font"},
	{"civ3::crt::scan::Text", "at"},
	{"civ3::net::DequeIteratorLayout", "node"},
	{"civ3::net::MessageDequeLayout", "map"},
	{"civ3::ui::CultureAdvisorLayout", "arrow"},
	{"civ3::ui::CultureAdvisorLayout", "map"},
	{"civ3::ui::CultureAdvisorLayout", "meter"},
	{"civ3::ui::CultureAdvisorLayout", "row_font"},
	{"civ3::ui::CultureAdvisorLayout", "view_icons"},
	{"civ3::ui::DomesticAdvisorLayout", "row_font"},
	{"civ3::ui::MilitaryAdvisorLayout", "first_leader"},
	{"civ3::ui::MilitaryAdvisorLayout", "hovered_city"},
	{"civ3::ui::MilitaryAdvisorLayout", "hovered_unit"},
	{"civ3::ui::MilitaryAdvisorLayout", "sounded_city"},
	{"civ3::ui::MilitaryAdvisorLayout", "sounded_unit"},
};
// END dword_pointers

// A type's name as the compiler spells it, `civ3::CityLayout`.
template <class T> constexpr std::string_view type_name() {
#if defined(_MSC_VER) && !defined(__clang__)
	std::string_view s = __FUNCSIG__;
	s = s.substr(s.find("type_name<") + 10);
	s = s.substr(0, s.rfind(">(void)"));
	for (const std::string_view tag : {std::string_view("struct "), std::string_view("class ")})
		if (s.starts_with(tag)) s.remove_prefix(tag.size());
	return s;
#else
	std::string_view s = __PRETTY_FUNCTION__;
	s = s.substr(s.find("T = ") + 4);
	return s.substr(0, s.find_first_of(";]"));
#endif
}

// Which of a view's fields, in their order, are dword_pointers.
template <class V> const std::vector<bool>& dword_fields() {
	static const std::vector<bool> fields = [] {
		std::vector<bool> d;
		const std::string_view layout = type_name<typename V::Layout>();
		V::for_each_layout_field([&](auto, std::string_view name, uint32_t) {
			d.push_back(std::find(std::begin(dword_pointers), std::end(dword_pointers),
			                      std::pair<std::string_view, std::string_view>{layout, name}) != std::end(dword_pointers));
		});
		return d;
	}();
	return fields;
}

// What the ranges record (CIV3R_RANGES, below) learns of the walk's values:
// for each base (a static object, an element of an array in one, or an
// object elsewhere that the walk reaches: a unit, a tile, a BLDG record),
// each of its fields' values.
struct Dim {
	uint32_t stride = 0, count = 0;
};
struct ValueStat {
	// i signed, u unsigned, f float, p pointer; I and U a signed and an
	// unsigned number that the walk declares (Hasher::as_numbers), which has no
	// `addresses`.
	char type = 'i';
	uint32_t size = 0, offset = 0;     // the field's, from its base's address
	std::vector<Dim> dims;             // the arrays in the base that it is an element of
	// Of an integer, `addresses` held a guest or image address (a vtable,
	// a pointer kept as a number), which the range leaves out.
	uint64_t n = 0, nulls = 0, nans = 0, addresses = 0;
	int64_t lo = 0, hi = 0;
	double flo = 0, fhi = 0;
	std::vector<int64_t> values;       // its distinct values, up to `distinct`
	bool many = false;
	static constexpr size_t distinct = 16;

	void add(int64_t v) {
		if (n++ == 0) lo = hi = v;
		lo = std::min(lo, v);
		hi = std::max(hi, v);
		if (many || std::find(values.begin(), values.end(), v) != values.end()) return;
		if (values.size() == distinct) many = true;
		else values.push_back(v);
	}
};
struct BaseStat {
	char kind = 'r';                   // r a static object, e an element in its parent, h one elsewhere
	std::string parent;
	uint32_t addr = 0;                 // a static's
	uint32_t size = 0, offset = 0;     // an element's, from its parent's address
	std::vector<Dim> dims;
	uint64_t n = 0;
	std::map<std::string, ValueStat> fields;
	// The fields a walk of it walks apart (fields()' `skip`) and its groups,
	// which it may name only under a condition (a go-to's path, a player's
	// arrays): the merge keeps their values where the sessions it is given
	// name none.
	std::set<std::string> declared;
};
// A last-walk object: its allocation identity rejects freed/reused buffers,
// including ones with no vtable. The vtable check also detects a different
// object constructed in a still-live block. Fixed objects live in the image.
struct Instance {
	uint32_t addr, size;
	const std::string* key;
	uint32_t check_addr, check;
	platform::host::autotest::Allocation allocation;
	bool fixed;
};
struct Ranges {
	std::map<std::string, BaseStat> bases;
	std::vector<Instance> instances;
	uint64_t walks = 0;
};

// The views whose walks are not just their fields in order (below).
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
	Hasher(std::FILE* dump, std::vector<std::pair<uint32_t, uint32_t>>* covered)
	    : dump_(dump), covered_(covered) {}

	uint64_t value() const { return h_; }
	// The walk's values go to `r` too (the ranges record), by base and field.
	void record(Ranges* r) { ranges_ = r; }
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
		if (ranges_ && bases_.empty()) {
			const Scope scope(*this, -1, inspect::address(p), size_of<P>(), true);
			any(p);
			return;
		}
		any(p);
	}
	template <class P> void at(int64_t index, const P& p) {
		const Path path(*this, index);
		if (ranges_) {
			const Scope scope(*this, index, inspect::address(p), size_of<P>(), view<P>);
			any(p);
			return;
		}
		any(p);
	}
	template <class F> void group(const char* name, F&& f) {
		declare(name);
		const Path path(*this, name);
		f();
	}

	// A view's fields in order, but for those `skip` names, and with those
	// `numbers` names as numbers (below). Each name must name one of them: a
	// field renamed in its layout but not here would otherwise be hashed
	// again, and the hashes move with no change of state.
	template <class V>
	void fields(const V& v, std::initializer_list<std::string_view> skip = {},
	            std::initializer_list<std::string_view> numbers = {}) {
		uint64_t skipped = 0, numbered = 0;
		const auto find = [](std::initializer_list<std::string_view> names, const char* name) {
			uint32_t k = 0;
			for (const std::string_view s : names) {
				if (s == name) return k;
				++k;
			}
			return ~0u;
		};
		const std::vector<bool>& dwords = dword_fields<V>();
		size_t field = 0;
		v.for_each_field([&](const char* name, const auto& p) {
			const bool was_dword = dwords[field++];
			const bool kept = dwords_;
			dwords_ = was_dword;
			if (const uint32_t k = find(skip, name); k != ~0u) {
				skipped |= uint64_t{1} << k;
				declare(name);
			} else if (const uint32_t k = find(numbers, name); k != ~0u) {
				numbered |= uint64_t{1} << k;
				as_numbers([&] { (*this)(name, p); });
			} else {
				(*this)(name, p);
			}
			dwords_ = kept;
		});
		const auto check = [](std::initializer_list<std::string_view> names, uint64_t found) {
			uint32_t k = 0;
			for (const std::string_view s : names) {
				if (!(found >> k++ & 1)) {
					std::fprintf(stderr, "value hash: %.*s names no field of its view\n", static_cast<int>(s.size()), s.data());
					std::abort();
				}
			}
		};
		check(skip, skipped);
		check(numbers, numbered);
	}

	// The integers that `f` visits are numbers, which may fall in guest memory
	// but are never addresses (a FOURCC, a random state, a bit set): the
	// ranges record keeps all their values, under a type of their own
	// (ValueStat), where of another integer it only counts the values that
	// are addresses. The hash is the same either way.
	template <class F> void as_numbers(F&& f) {
		const bool was = number_;
		number_ = true;
		f();
		number_ = was;
	}

	// `count` elements at the pointer, or what the pointer is when it points
	// at no memory for them.
	template <class P> void array(const char* name, const Ptr<P>& p, int64_t count) {
		const Path path(*this, name);
		cover(inspect::address(p), 4);
		const uint64_t bytes = count > 0 ? static_cast<uint64_t>(count) * elem_size<P> : 0;
		leaf_addr_ = inspect::address(p);
		const uint32_t a = inspect::address(p.get());
		if (!bytes || bytes > 0xFFFFFFFFu - a || !inspect::readable(a, static_cast<uint32_t>(bytes))) {
			pointer(a);
			return;
		}
		record_pointer(a);
		for (int64_t i = 0; i < count; ++i) at(i, p[static_cast<uint32_t>(i)]);
	}
	// An MSVC std::vector's elements, from first to last.
	template <class P> void vector(const char* name, const Ptr<P>& first, const Ptr<P>& last) {
		const uint32_t a = inspect::address(first.get()), b = inspect::address(last.get());
		array(name, first, a && b >= a ? (b - a) / elem_size<P> : 0);
	}

	// A C string at a guest address that a uint32_t field holds, or what the
	// field is when it is null.
	void string(const char* name, const Field<uint32_t>& f) { string_at(name, inspect::address(f), f.get()); }
	template <class P> void string(const char* name, const Ptr<P>& f) { string_at(name, inspect::address(f), inspect::address(f.get())); }
	void string_at(const char* name, uint32_t field, uint32_t a) {
		const Path path(*this, name);
		cover(field, 4);
		if (!a || !inspect::readable(a, 1)) {
			leaf_addr_ = field;
			pointer(a);
			return;
		}
		const std::string_view s = inspect::string(a);
		const uint32_t n = static_cast<uint32_t>(s.size());
		mix(s.data(), s.size());
		cover(a, n + 1);
		mark_ = marked(a, n + 1);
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
	void bytes(int64_t index, uint32_t a, uint32_t n) {
		const Path path(*this, index);
		mix(inspect::bytes(a), n);
		cover(a, n);
		mark_ = marked(a, n);
		char text[24] = {};
		if (dump_) std::snprintf(text, sizeof text, "%016" PRIx64, inspect::fnv1a64(inspect::bytes(a), n, inspect::kFnvBasis));
		leaf('b', n, text);
	}

	// A pointer field that the walk goes through otherwise (a map's tiles),
	// for the ranges alone: it changes no hash.
	template<class P> void note(const char* name, const Ptr<P>& field) {
		if (!ranges_) return;
		const Path path(*this, name);
		leaf_addr_ = inspect::address(field);
		record_pointer(inspect::address(field.get()));
	}

	// A guest address that a uint32_t field holds.
	void pointer(const char* name, uint32_t a) {
		const Path path(*this, name);
		pointer(a);
	}
	void pointer(const char* name, const Field<uint32_t>& f) {
		const Path path(*this, name);
		cover(inspect::address(f), 4);
		leaf_addr_ = inspect::address(f);
		pointer(f.get());
	}
	template <class P> void pointer(const char* name, const Ptr<P>& f) {
		const Path path(*this, name);
		cover(inspect::address(f), 4);
		leaf_addr_ = inspect::address(f);
		pointer(inspect::address(f.get()));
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
		Path(Hasher& h, const char* name) : h_(h), size_(h.path_.size()), pattern_(h.pattern_.size()) {
			if (h.dump_) h.path_.append(h.path_.empty() ? "" : ".").append(name);
			if (h.ranges_) h.pattern_.append(h.pattern_.empty() ? "" : ".").append(name);
		}
		Path(Hasher& h, int64_t index) : h_(h), size_(h.path_.size()), pattern_(h.pattern_.size()) {
			if (h.dump_) h.path_.append("[").append(std::to_string(index)).append("]");
			if (h.ranges_) h.pattern_.append("[]");
		}
		~Path() {
			h_.path_.resize(size_);
			h_.pattern_.resize(pattern_);
		}
		Path(const Path&) = delete;
		Path& operator=(const Path&) = delete;

	private:
		Hasher& h_;
		size_t size_, pattern_;
	};

	// The bytes of a field or an element, for the ranges' bases.
	template <class P> static constexpr uint32_t size_of() {
		if constexpr (view<P>) return sizeof(typename P::Layout);
		else return elem_size<P>;
	}

	// A base of the ranges, or an element of an array in place, while it is
	// visited: a static object (a root), an element in place (of a view, a
	// base of its own; of a scalar, an index of its fields), or an element
	// elsewhere, which is a base.
	struct Base {
		std::string key;
		uint32_t addr, size;
		size_t indices;                    // where its own indices start in `indices_`
		BaseStat* stat;
		uint32_t check_addr, check;        // Instance's
		bool fixed;
	};
	// A heap object's liveness check (Instance): its own vtable, else the
	// heap object `parent` is reached through, which owns it.
	std::pair<uint32_t, uint32_t> heap_check(uint32_t addr, const Base* parent) const {
		if (inspect::readable(addr, 4))
			if (const uint32_t v = inspect::object<Field<uint32_t>>(addr).get(); inspect::in_exe(v)) return {addr, v};
		return parent ? std::pair{parent->check_addr, parent->check} : std::pair{0u, 0u};
	}
	struct Index {
		int64_t index;
		uint32_t stride;
	};
	class Scope {
	public:
		Scope(Hasher& h, int64_t index, uint32_t addr, uint32_t size, bool is_view) : h_(h) {
			Ranges& r = *h.ranges_;
			if (index < 0 || h.bases_.empty()) {
				BaseStat& b = r.bases[h.pattern_];
				b.kind = index < 0 ? 'r' : 'h';
				b.addr = index < 0 ? addr : 0;
				b.size = size;
				++b.n;
				const auto [check_addr, check] = index < 0 ? std::pair{0u, 0u} : h.heap_check(addr, nullptr);
				h.bases_.push_back({h.pattern_, addr, size, h.indices_.size(), &b, check_addr, check, index < 0});
				r.instances.push_back({addr, size, &r.bases.find(h.pattern_)->first, check_addr, check, index < 0 ? platform::host::autotest::Allocation{} : platform::host::autotest::allocation_at(addr), index < 0});
				pushed_ = 1;
				return;
			}
			const Base& cur = h.bases_.back();
			if (addr - cur.addr < cur.size) {
				h.indices_.push_back({index, size});
				indexed_ = true;
				if (!is_view) return;
				BaseStat& b = r.bases[h.pattern_];
				b.kind = 'e';
				b.parent = cur.key;
				b.size = size;
				b.offset = h.offset(cur, addr, &b.dims);
				++b.n;
				// push_back can invalidate cur.
				const uint32_t check_addr = cur.check_addr, check = cur.check;
				const bool fixed = cur.fixed;
				h.bases_.push_back({h.pattern_, addr, size, h.indices_.size(), &b, check_addr, check, fixed});
				r.instances.push_back({addr, size, &r.bases.find(h.pattern_)->first, check_addr, check, fixed ? platform::host::autotest::Allocation{} : platform::host::autotest::allocation_at(addr), fixed});
				pushed_ = 1;
				return;
			}
			BaseStat& b = r.bases[h.pattern_];
			b.kind = 'h';
			b.parent = cur.key;
			b.size = size;
			++b.n;
			const auto [check_addr, check] = h.heap_check(addr, &cur);
			h.bases_.push_back({h.pattern_, addr, size, h.indices_.size(), &b, check_addr, check, false});
			r.instances.push_back({addr, size, &r.bases.find(h.pattern_)->first, check_addr, check, platform::host::autotest::allocation_at(addr), false});
			pushed_ = 1;
		}
		~Scope() {
			if (pushed_) h_.bases_.pop_back();
			if (indexed_) h_.indices_.pop_back();
		}
		Scope(const Scope&) = delete;
		Scope& operator=(const Scope&) = delete;

	private:
		Hasher& h_;
		int pushed_ = 0;
		bool indexed_ = false;
	};

	// The offset of `addr` in the base `b` as of its first elements (the
	// indices in place since `b`, whose strides and counts go to `dims`).
	uint32_t offset(const Base& b, uint32_t addr, std::vector<Dim>* dims) const {
		uint32_t off = addr - b.addr;
		if (dims->size() < indices_.size() - b.indices) dims->resize(indices_.size() - b.indices);
		for (size_t k = b.indices; k < indices_.size(); ++k) {
			off -= static_cast<uint32_t>(indices_[k].index) * indices_[k].stride;
			Dim& d = (*dims)[k - b.indices];
			d.stride = indices_[k].stride;
			d.count = std::max(d.count, static_cast<uint32_t>(indices_[k].index + 1));
		}
		return off;
	}

	// A field walked apart, by its name in the base it is a field of.
	void declare(const char* field) {
		if (!ranges_ || bases_.empty()) return;
		const Base& b = bases_.back();
		std::string name = pattern_.empty() ? field : pattern_ + "." + field;
		name.erase(0, std::min(name.size(), b.key.size()));
		if (!name.empty() && name[0] == '.') name.erase(0, 1);
		b.stat->declared.insert(name);
	}

	// A field's value, for the ranges.
	ValueStat* stat(uint32_t addr, char type, uint32_t size) {
		if (!ranges_ || bases_.empty() || !addr) return nullptr;
		const Base& b = bases_.back();
		std::string_view name(pattern_);
		name.remove_prefix(std::min(name.size(), b.key.size()));
		if (!name.empty() && name[0] == '.') name.remove_prefix(1);
		ValueStat& v = b.stat->fields[std::string(name)];
		v.type = type;
		v.size = size;
		v.offset = offset(b, addr, &v.dims);
		return &v;
	}
	template <class T> void record_value(uint32_t addr, T value) {
		if constexpr (std::is_floating_point_v<T>) {
			ValueStat* v = stat(addr, 'f', sizeof(T));
			if (!v) return;
			const double d = static_cast<double>(value);
			if (d != d) {
				++v->nans;
				return;
			}
			if (v->n++ == 0) v->flo = v->fhi = d;
			v->flo = std::min(v->flo, d);
			v->fhi = std::max(v->fhi, d);
		} else {
			using I = std::conditional_t<std::is_enum_v<T>, std::underlying_type<T>, std::type_identity<T>>::type;
			ValueStat* v = stat(addr, std::is_signed_v<I> ? (number_ ? 'I' : 'i') : (number_ ? 'U' : 'u'), sizeof(T));
			if (!v) return;
			if constexpr (sizeof(T) == 4) {
				if (!number_ && inspect::is_address(static_cast<uint32_t>(value))) {
					++v->addresses;
					return;
				}
			}
			v->add(static_cast<int64_t>(static_cast<I>(value)));
		}
	}
	void record_pointer(uint32_t a) {
		ValueStat* v = stat(leaf_addr_, 'p', 4);
		leaf_addr_ = 0;
		if (!v) return;
		++v->n;
		if (!a) ++v->nulls;
	}

	// The bytes as the game stores them, floats too, so that a NaN keeps its
	// bits.
	template <class T> void any(const Field<T>& f) {
		const uint32_t at = inspect::address(f);
		if (ranges_) record_value(at, f.get());
		mix(inspect::bytes(at), sizeof(T));
		cover(at, sizeof(T));
		mark_ = marked(at, sizeof(T));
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
		if (dwords_) return any(civ3::cast<Field<uint32_t>>(p));
		cover(inspect::address(p), 4);
		leaf_addr_ = inspect::address(p);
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
		cover(inspect::address(t), static_cast<uint32_t>(s.size() < N ? s.size() + 1 : N));
		mark_ = marked(inspect::address(t), static_cast<uint32_t>(s.size() < N ? s.size() + 1 : N));
		leaf('s', s.size(), dump_ ? quoted(s).c_str() : "");
	}
	// A vfptr, a vbptr or a function pointer is hashed as the dword it is, as
	// before it had a type of its own: an address in the image, the same in
	// every process.
	void any(const VptrField& f) { any(civ3::cast<Field<uint32_t>>(f)); }
	template <class Sig, Convention C> void any(const CodeField<Sig, C>& f) { any(civ3::cast<Field<uint32_t>>(f)); }
	// A word that holds a pointer or an integer by the path that set it.
	void any(const WordField& f) { any(civ3::cast<Field<uint32_t>>(f)); }
	template <view V> void any(const V& v) {
		if constexpr (walked<V>) visit(*this, v);
		else fields(v);
	}

	void pointer(uint32_t a) {
		if (ranges_) record_pointer(a);
		leaf_addr_ = 0;
		char text[96] = {};
		if (!a) {
			leaf('p', 0, "null");
			return;
		}
		if (const auto module = inspect::module_offset(a)) {
			mix(&a, 4);
			if (dump_) std::snprintf(text, sizeof text, "%.*s+%#x", static_cast<int>(module->name.size()), module->name.data(), module->offset);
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

	void mix(const void* p, size_t n) { h_ = inspect::fnv1a64(p, n, h_); }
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
		return dump_ ? inspect::heap_mark(a, n) : "";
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
	std::vector<std::pair<uint32_t, uint32_t>>* covered_;
	uint64_t h_ = inspect::kFnvBasis;
	uint64_t elsewhere_ = 0;
	const char* mark_ = "";
	std::string path_;
	std::map<uint32_t, Object> objects_;
	Ranges* ranges_ = nullptr;
	std::string pattern_;
	std::vector<Base> bases_;
	std::vector<Index> indices_;
	uint32_t leaf_addr_ = 0;
	bool number_ = false;
	// The field being walked is one of dword_pointers: a pointer in it hashes
	// as its dword.
	bool dwords_ = false;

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
// The records' bit sets and formats, which the readers read from the file.
void visit(Hasher& h, const biq::Building& v) { h.fields(v, {}, {"flags", "flavours", "format"}); }
void visit(Hasher& h, const biq::Government& v) {
	h.fields(v, {"relations"});
	h.array("relations", v.relations(), v.relation_count());
}
void visit(Hasher& h, const biq::Civilization& v) {
	h.fields(v, {"city_names", "military_leaders", "scientific_leaders"}, {"flavours", "format"});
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
void visit(Hasher& h, const biq::Tech& v) { h.fields(v, {}, {"flags", "flavours", "format"}); }
// The landmark's yields and bonuses are numbers as the terrain's are
// (map_yields.cpp, terrain_default_landmark).
void visit(Hasher& h, const biq::Terrain& v) {
	h.fields(v, {"resource_bits"},
	         {"flags", "landmark_shields", "landmark_commerce", "landmark_irrigation_bonus", "landmark_mining_bonus",
	          "landmark_movement_cost", "landmark_defence_bonus"});
	h.array("resource_bits", v.resource_bits(), (static_cast<int64_t>(v.resource_count()) + 7) / 8);
}
void visit(Hasher& h, const biq::UnitType& v) {
	h.fields(v, {}, {"abilities", "available_to", "old_orders", "old_air_missions"});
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
void visit(Hasher& h, const DataIO& v) { h.fields(v, {"last_error"}, {"fourcc", "size"}); }

void visit(Hasher& h, const Random& v) { h.fields(v, {}, {"state"}); }

// A date's text, whose bytes past its NUL are the heap's or a temporary's
// that nothing set ("the dates' bytes" above), and the dword after its year.
void visit(Hasher& h, const Date& v) { h.fields(v, {"text", "unknown_6c"}); }

// The game object's arrays, by the scenario's counts as the GAME record has
// them.
void visit(Hasher& h, const Game& g) {
	h.fields(g,
	         {"per_continent", "per_tech_1", "wonder_cities", "wonders_built", "building_kinds",
	          "building_kinds_often", "unit_type_kinds", "unit_type_kinds_often", "tech_kinds"},
	         {"races", "play_time"});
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
	h.fields(t, {"effect", "unknown_06", "unknown_21"},
	         {"resource", "unit", "old_flags", "flags", "shake", "explored", "visible", "sight_mask",
	          "visible_by_recon", "radar_cover"});
	h.pointer("effect", t.effect());
}
void visit(Hasher& h, const MapJob& j) { h.fields(j, {}, {"adds"}); }
void visit(Hasher& h, const Map& m) {
	h.fields(m, {"tiles"});
	h.note("tiles", m.tiles());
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
	h.fields(u, {"path", "unknown_1cc", "screen_rect", "unknown_26c"}, {"leader_kind"});
	const int32_t n = u.path_length();
	h.group("path", [&] {
		for (int32_t i = 0; i < n && i < static_cast<int32_t>(decltype(u.path())::count); ++i) h.at(i, u.path()[i]);
	});
}

void visit(Hasher& h, const CityBuildings& b) {
	h.fields(b, {"entries"});
	h.array("entries", b.entries(), b.count());
}
void visit(Hasher& h, const CityOrder& o) { h.fields(o, {}, {"id", "type"}); }
void visit(Hasher& h, const City& c) {
	h.fields(c,
	         {"timer_vector", "unknown_29", "old_founding_year",
	          "unknown_60", "unknown_69", "unknown_a1", "unknown_d5", "teleports"},
	         {"status", "governor", "build_never", "shields", "pollution", "flip_grace", "culture_level",
	          "draft_count", "draft_unhappy_turns", "variants", "variants_too", "animation_id", "hud_icons",
	          "culture", "propaganda_unhappy", "rush_unhappy_turns", "tile_yields", "rally_x", "rally_y",
	          "queue_count", "yields"});
	const biq::IntVector timers = c.timer_vector();
	h.vector("timers", timers.first(), timers.last());
	const IdList citizens = c.citizens();
	h.group("citizen_objects", [&] {
		for (int32_t id = 0; id <= citizens.last(); ++id)
			if (const uint32_t a = inspect::address(citizens.object(id))) h.at(id, inspect::object<Citizen>(a));
	});
}

// A player's lists of three dwords: their nodes, from the head, by their
// items (the links are the nodes' addresses).
void visit(Hasher& h, const TripleList& l) {
	h.fields(l, {"head", "tail"});
	h.group("nodes", [&] {
		uint32_t a = inspect::address(l.head().get());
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
void visit(Hasher& h, const Culture& v) { h.fields(v, {}, {"total"}); }
void visit(Hasher& h, const Player& p) {
	h.fields(p, {"building_counts", "improvements_ordered", "improvement_weights", "small_wonder_cities", "small_wonders_announced", "unit_type_counts",
	             "units_ordered", "unit_weights", "spaceship_parts", "unknown_1600", "unknown_1604", "unknown_1608",
	             "unknown_160c", "cities_on_landmass", "unknown_1614", "spare_resources"}, {"gold_rest"});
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
	h.as_numbers([&] { h.array("unknown_1600", p.unknown_1600(), p.landmass_count()); });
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
void visit(Hasher& h, const PathStep& s) { h.fields(s, {}, {"cost", "estimate"}); }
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
template <class V> void std_list(Hasher& h, const char* name, uint32_t head, int32_t count) {
	h.group(name, [&] {
		if (!head || !inspect::readable(head, sizeof(ListNodeLayout))) return;
		uint32_t a = inspect::address(inspect::object<ListNode>(head).next().get());
		for (int32_t i = 0; i < count && a != head && inspect::readable(a, sizeof(ListNodeLayout)); ++i) {
			const ListNode node = inspect::object<ListNode>(a);
			const uint32_t item = inspect::address(node.value().get());
			if (item && inspect::readable(item, sizeof(typename V::Layout))) h.at(i, inspect::object<V>(item));
			// The dword as it is, as before the field had a pointer's type.
			else h.at(i, civ3::cast<Field<uint32_t>>(node.value()));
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
	for (int32_t i = 0; i < count; ++i) h.object(kind, -1, i, inspect::address(p.get()) + i * elem_size<V>, elem_size<V>);
}

// With CIV3R_VALUE_COVERAGE=<dir>, each hash writes there the guest bytes it
// hashed to <n>_covered.txt, as merged runs of `address size` in hex, the
// HLE's allocations to <n>_hle.txt (platform::host::autotest::write_allocations), and in a stack
// audit build with the heap audit on, the C runtime's heap blocks to
// <n>_blocks.txt (rc::audit::write_heap_blocks). With CIV3R_STATE_DUMP's
// memory, `recomp value-coverage` finds the state the walk leaves
// out.
void write_coverage(const char* dir, int n, std::vector<std::pair<uint32_t, uint32_t>>& covered) {
	std::sort(covered.begin(), covered.end());
	const std::string base = std::string(dir) + "/" + std::to_string(n);
	std::FILE* f = std::fopen((base + "_covered.txt").c_str(), "w");
	if (!f) {
		RC_ERROR("CIV3R_VALUE_COVERAGE: cannot write %s_covered.txt", base.c_str());
		inspect::process_exit(1);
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
		inspect::process_exit(1);
	}
	platform::host::autotest::write_allocations(f);
	std::fclose(f);
#ifdef RC_STACK_AUDIT
	if (inspect::has_heap_audit()) {
		if (!(f = std::fopen((base + "_blocks.txt").c_str(), "w"))) {
			RC_ERROR("CIV3R_VALUE_COVERAGE: cannot write %s_blocks.txt", base.c_str());
			inspect::process_exit(1);
		}
		inspect::write_heap_blocks(f);
		std::fclose(f);
	}
#endif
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
		h.object("tile", -1, static_cast<int32_t>(i), inspect::address(map.tiles()[i].get()), sizeof(TileLayout));
	for (int32_t id = 0; id <= units.last(); ++id)
		h.object("unit", -1, id, inspect::address(units.object(id)), sizeof(UnitLayout));
	for (int32_t id = 0; id <= cities.last(); ++id) {
		const uint32_t a = inspect::address(cities.object(id));
		h.object("city", -1, id, a, sizeof(CityLayout));
		if (!a) continue;
		const IdList citizens = inspect::object<City>(a).citizens();
		for (int32_t k = 0; k <= citizens.last(); ++k)
			h.object("citizen", id, k, inspect::address(citizens.object(k)), sizeof(CitizenLayout));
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
			if (const uint32_t a = inspect::address(units.object(id))) h.at(id, inspect::object<Unit>(a));
	});
	h("city_list", cities);
	h.group("cities", [&] {
		for (int32_t id = 0; id <= cities.last(); ++id)
			if (const uint32_t a = inspect::address(cities.object(id))) h.at(id, inspect::object<City>(a));
	});
	h("tile_units", the_tile_units(memory));
	h("trade_net", the_trade_net(memory));
	h("replay", the_replay(memory));
	// The C runtime's rand: the hand-written one's state, or the original's
	// in the main thread's data block.
	if (const platform::host::autotest::RandState state = platform::host::autotest::rand_state()) {
		h.as_numbers([&] { h.host_dword("holdrand", state()); });
	} else if (const auto field = inspect::original_holdrand()) {
		h.as_numbers([&] { h("holdrand", *field); });
	}
}

void record_ranges();

uint64_t value_hash(std::FILE* dump, uint64_t& elsewhere) {
	static int n_hash = 0;
	const int n = n_hash++;
	const char* coverage_dir = std::getenv("CIV3R_VALUE_COVERAGE");
	std::vector<std::pair<uint32_t, uint32_t>> covered;
	Hasher h(dump, coverage_dir ? &covered : nullptr);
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
	if (coverage_dir) write_coverage(coverage_dir, n, covered);
	record_ranges();
	return h.value();
}

[[maybe_unused]] const bool registered = (platform::host::autotest::set_value_hash(value_hash), true);

// The ranges record (CIV3R_RANGES=<file>, tools/tests/ranges.sh): the
// values that the game's states give the hand-written functions' inputs,
// which the overrides suite checks its made-up states against (README.md,
// "Real values"). At each call of a hand-written function in a shadow build
// (civ3/state/shadow.cpp, which every call goes through), its registers
// eax, ecx and edx, its first `stack_args` stack dwords and the globals that
// CIV3R_RANGES_PROBES lists for it (lines of `<function> <name> <hex
// address> <size>`); and at each value hash, and every CIV3R_RANGES_EVERY
// calls (none by default) up to CIV3R_RANGES_WALKS times (100), each field
// that the walk above reaches, by its base and place in it, and the fields
// of each base that the walk walks apart (a `declare` line each), which it
// may reach only under a condition. The record is written at exit, with the
// names of the build's hand-written functions (a `stamp` line each, from the
// shadow check's tables): those a session that calls them has values of,
// which tells a function no session calls from one added since.
constexpr int stack_args = 12;

struct InputStat {
	uint64_t n = 0, nulls = 0, pointers = 0, scalars = 0;
	int64_t lo = 0, hi = 0;
	std::vector<int64_t> values;
	bool many = false;
	// What the pointers point into, of the last walk's objects: a base
	// (a key of Ranges::bases) and the offset in it.
	std::map<std::pair<const std::string*, uint32_t>, uint64_t> pointees;
	// The last pointer's, the walk it was of and its object's liveness check
	// (Instance's): a function is mostly called on the same objects again.
	uint32_t last = 0;
	uint64_t last_walk = ~0ull;
	std::pair<const std::string*, uint32_t> last_pointee{nullptr, 0};
	const Instance* last_instance = nullptr;
	uint64_t last_allocation_revision = 0;

	// A value: null, an address of guest memory or the image (a pointer), or
	// another, as a signed int of its size.
	void add(uint32_t v, uint32_t size, bool pointer) {
		++n;
		if (!v) ++nulls;
		if (v && pointer) {
			++pointers;
			return;
		}
		const int64_t x = size == 1 ? static_cast<int8_t>(v) : size == 2 ? static_cast<int16_t>(v) : static_cast<int32_t>(v);
		if (scalars++ == 0) lo = hi = x;
		lo = std::min(lo, x);
		hi = std::max(hi, x);
		if (many || std::find(values.begin(), values.end(), x) != values.end()) return;
		if (values.size() == ValueStat::distinct) many = true;
		else values.push_back(x);
	}
};
struct Probe {
	std::string name;
	uint32_t addr, size;
};
// The registers' and stack dwords' inputs, then the probes'.
constexpr int fixed_inputs = 3 + stack_args;
struct FunctionStat {
	uint64_t calls = 0;
	InputStat fixed[fixed_inputs];
	std::vector<Probe> probes;
	std::vector<InputStat> probed;
};
struct Record {
	bool ready = false, on = false;
	std::string out;
	uint64_t every = 0, calls = 0, walks_left = 100;
	Ranges ranges;
	std::map<std::string, FunctionStat> functions;
	// By the address of the name the wrapper passes, which is the same at
	// each call.
	std::unordered_map<const char*, FunctionStat*> by_name;
	std::map<std::string, std::vector<Probe>> probes;
	std::vector<const char*> hand_written;
};

// Native WinMain return runs the platform's final callback after game statics.
// A record first constructed during play would already have been destroyed.
Record g_record;

std::string input_name(int k) {
	static const char* regs[] = {"eax", "ecx", "edx"};
	return k < 3 ? regs[k] : "s" + std::to_string(k - 3);
}

Record& record() {
	return g_record;
}

void write_dims(std::FILE* f, const std::vector<Dim>& dims) {
	if (dims.empty()) std::fputs("-", f);
	for (size_t k = 0; k < dims.size(); ++k) std::fprintf(f, "%s%u:%u", k ? "," : "", dims[k].stride, dims[k].count);
}
// "*" for more than the record keeps, "-" for none.
void write_values(std::FILE* f, const std::vector<int64_t>& values, bool many) {
	if (many || values.empty()) std::fputs(many ? "*" : "-", f);
	else
		for (size_t k = 0; k < values.size(); ++k) std::fprintf(f, "%s%" PRId64, k ? "," : "", values[k]);
}

// Tab-separated lines, which `recomp ranges merge` reads
// (tools/tester/crates/recomp/src/ranges.rs): each base with its fields after it,
// each function with its inputs after it and each input's pointees after that.
void write_record() {
	Record& r = record();
	const std::string temporary = r.out + ".tmp";
	std::FILE* f = std::fopen(temporary.c_str(), "w");
	if (!f) {
		RC_ERROR("CIV3R_RANGES: cannot write %s", r.out.c_str());
		std::_Exit(1);
	}
	std::fprintf(f, "record\t%" PRIu64 "\t%" PRIu64 "\nrecorder\t1\n", r.ranges.walks, r.calls);
	for (const char* name : r.hand_written) std::fprintf(f, "stamp\t%s\n", name);
	for (const auto& [key, b] : r.ranges.bases) {
		std::fprintf(f, "base\t%s\t%c\t%s\t%u\t%u\t%u\t%" PRIu64 "\t", key.c_str(), b.kind, b.parent.c_str(), b.addr, b.size, b.offset, b.n);
		write_dims(f, b.dims);
		std::fputs("\n", f);
		for (const auto& [name, v] : b.fields) {
			std::fprintf(f, "field\t%s\t%c\t%u\t%u\t", name.c_str(), v.type, v.size, v.offset);
			write_dims(f, v.dims);
			std::fprintf(f, "\t%" PRIu64, v.n);
			if (v.type == 'p') std::fprintf(f, "\t%" PRIu64, v.nulls);
			else if (v.type == 'f') std::fprintf(f, "\t%.17g\t%.17g\t%" PRIu64, v.flo, v.fhi, v.nans);
			else {
				std::fprintf(f, "\t%" PRIu64 "\t%" PRId64 "\t%" PRId64 "\t", v.addresses, v.lo, v.hi);
				write_values(f, v.values, v.many);
			}
			std::fputs("\n", f);
		}
		for (const std::string& name : b.declared) std::fprintf(f, "declare\t%s\n", name.c_str());
	}
	for (const auto& [name, fs] : r.functions) {
		std::fprintf(f, "function\t%s\t%" PRIu64 "\n", name.c_str(), fs.calls);
		for (size_t k = 0; k < fixed_inputs + fs.probed.size(); ++k) {
			const InputStat& v = k < fixed_inputs ? fs.fixed[k] : fs.probed[k - fixed_inputs];
			if (!v.n) continue;
			const std::string input = k < fixed_inputs ? input_name(static_cast<int>(k)) : fs.probes[k - fixed_inputs].name;
			std::fprintf(f, "input\t%s\t%" PRIu64 "\t%" PRIu64 "\t%" PRIu64 "\t%" PRIu64, input.c_str(), v.n, v.nulls, v.pointers, v.scalars);
			if (v.scalars) {
				std::fprintf(f, "\t%" PRId64 "\t%" PRId64 "\t", v.lo, v.hi);
				write_values(f, v.values, v.many);
			}
			std::fputs("\n", f);
			for (const auto& [where, count] : v.pointees)
				std::fprintf(f, "pointee\t%s+%#x\t%" PRIu64 "\n", where.first->c_str(), where.second, count);
		}
	}
	const bool failed = std::ferror(f) != 0;
	const int closed = std::fclose(f);
	std::error_code error;
	if (!failed && !closed) std::filesystem::rename(temporary, r.out, error);
	if (failed || closed || error) {
		RC_ERROR("CIV3R_RANGES: cannot finish %s", r.out.c_str());
		std::_Exit(1);
	}
}

void setup_record() {
	Record& r = record();
	r.ready = true;
	const char* out = std::getenv("CIV3R_RANGES");
	if (!out || !*out) return;
	r.on = true;
	r.out = out;
	if (const char* e = std::getenv("CIV3R_RANGES_EVERY")) r.every = std::strtoull(e, nullptr, 0);
	if (const char* e = std::getenv("CIV3R_RANGES_WALKS")) r.walks_left = std::strtoull(e, nullptr, 0);
	if (const char* path = std::getenv("CIV3R_RANGES_PROBES")) {
		std::FILE* f = std::fopen(path, "r");
		if (!f) {
			RC_ERROR("CIV3R_RANGES_PROBES: cannot read %s", path);
			inspect::process_exit(1);
		}
		char fn[256], name[256];
		unsigned addr = 0, size = 0;
		while (std::fscanf(f, "%255s %255s %x %x", fn, name, &addr, &size) == 4)
			r.probes[fn].push_back({std::string("g:") + name, addr, size});
		std::fclose(f);
	}
	inspect::at_process_exit(write_record);
}

void walk_ranges() {
	Record& r = record();
	r.ranges.instances.clear();
	Hasher h(nullptr, nullptr);
	h.record(&r.ranges);
	walk(h);
	++r.ranges.walks;
	std::sort(r.ranges.instances.begin(), r.ranges.instances.end(),
	          [](const Instance& a, const Instance& b) { return a.addr < b.addr; });
}

// Whether the heap object of an Instance's check still holds what the walk
// saw there.
bool still_there(const Instance& instance, bool check_allocation = true) {
	if (instance.allocation.generation) {
		if (check_allocation && !platform::host::autotest::allocation_alive(instance.allocation, instance.addr, instance.size)) return false;
	} else if (!instance.fixed) {
		return false;
	}
	return !instance.check_addr || inspect::probe(instance.check_addr, 4) == instance.check;
}

// The innermost object of the last walk that `a` is in, as its base and
// the offset in it, or none: of those that hold it, the one that starts
// last, which is among the few nearest before it. One freed since the walk
// is none (Instance): its memory may hold another allocation by now.
const Instance* pointee(uint32_t a) {
	const std::vector<Instance>& in = record().ranges.instances;
	auto it = std::upper_bound(in.begin(), in.end(), a, [](uint32_t v, const Instance& i) { return v < i.addr; });
	const Instance* best = nullptr;
	for (int k = 0; k < 64 && it != in.begin() && !best; ++k) {
		--it;
		if (a - it->addr < it->size) best = &*it;
	}
	if (!best || !still_there(*best)) return nullptr;
	return best;
}

void record_ranges() {
	Record& r = record();
	if (!r.ready) setup_record();
	if (r.on) walk_ranges();
}

} // namespace

// A call of the hand-written function `name`, at its entry (c.esp at its
// return address).
void ranges_hand_written(const char* const* names, uint32_t count) {
	record().hand_written.insert(record().hand_written.end(), names, names + count);
}

void ranges_call(const char* name, const rc::Cpu& c) {
	Record& r = record();
	if (!r.ready) setup_record();
	if (!r.on) return;
	++r.calls;
	FunctionStat*& at = r.by_name[name];
	if (!at) {
		at = &r.functions[name];
		if (const auto it = r.probes.find(name); it != r.probes.end()) at->probes = it->second;
		at->probed.resize(at->probes.size());
	}
	FunctionStat& fs = *at;
	++fs.calls;
	const auto add = [&](InputStat& in, uint32_t v, uint32_t size) {
		const bool pointer = size == 4 && inspect::is_address(v);
		in.add(v, size, pointer);
		if (!pointer) return;
		const uint64_t allocation_revision = platform::host::autotest::allocation_revision();
		if (in.last != v || in.last_walk != r.ranges.walks || (in.last_instance && !still_there(*in.last_instance, in.last_allocation_revision != allocation_revision))) {
			in.last = v;
			in.last_walk = r.ranges.walks;
			const Instance* at = pointee(v);
			in.last_pointee = at ? std::pair{at->key, v - at->addr} : std::pair<const std::string*, uint32_t>{nullptr, 0};
			in.last_instance = at;
		}
		in.last_allocation_revision = allocation_revision;
		if (in.last_pointee.first) ++in.pointees[in.last_pointee];
	};
	inspect::call_inputs(c, stack_args, [&](size_t k, uint32_t v) { add(fs.fixed[k], v, 4); });
	for (size_t k = 0; k < fs.probes.size(); ++k) {
		const Probe& p = fs.probes[k];
		if (const auto v = inspect::probe(p.addr, p.size)) add(fs.probed[k], *v, p.size);
	}
	if (r.every && r.calls % r.every == 0 && r.walks_left) {
		--r.walks_left;
		walk_ranges();
	}
}

} // namespace civ3::state
