// The art and texts the interface loads at the start and after a scenario
// loads (civ3/include/civ3/ui/interface_art.h).

#include "civ3/ui/image_strings.h"
#include "civ3/engine/files.h"
#include "civ3/ui/native/interface_art.h"
#include "civ3/source_literals.h"
#include "civ3/ui/source_literals.h"
#include "civ3/guest/override.h"

namespace {
namespace source_literals {

CIV3_LITERAL(interface_box_files, char[6][260], {
	"art\\interface\\box right color.pcx",
	"art\\interface\\box right alpha.pcx",
	"art\\interface\\box left color.pcx",
	"art\\interface\\box left alpha.pcx",
	"art\\interface\\box trans color.pcx",
	"art\\interface\\box trans alpha.pcx"
});
CIV3_STRING(str_art_global_warming, "art\\interface\\GlobalWarming.pcx");
CIV3_STRING(str_button_alpha, "art\\interface\\ButtonAlpha.pcx");
CIV3_STRING(str_city_destroyed, "art\\Cities\\destroy.pcx");
CIV3_STRING(str_console_buttons, "art\\interface\\consoleButtons.pcx");
CIV3_STRING(str_cycle_alpha, "art\\interface\\x_cycle button alpha.pcx");
CIV3_STRING(str_cycle_normal, "art\\interface\\x_cycle button normal.pcx");
CIV3_STRING(str_cycle_rollover, "art\\interface\\x_cycle button rollover.pcx");
CIV3_STRING(str_cycle_select, "art\\interface\\x_cycle button select.pcx");
CIV3_STRING(str_domestic_icons_aux, "art\\Advisors\\domestic_icons_aux.pcx");
CIV3_STRING(str_explosion_palette, "Art\\ExplosionPalette.pcx");
CIV3_STRING(str_foreign_tabs, "art\\Advisors\\foreignTAB.pcx");
CIV3_STRING(str_game_end, "art\\interface\\gameEnd.pcx");
CIV3_STRING(str_highlighted_buttons, "art\\interface\\HighlightedButtons.pcx");
CIV3_STRING(str_interface_labels, "INTERFACE_LABELS");
CIV3_STRING(str_menu_buttons, "art\\interface\\menuButtons.pcx");
CIV3_STRING(str_menu_buttons_alpha, "art\\interface\\menuButtonsAlpha.pcx");
CIV3_STRING(str_more_civs_button, "art\\Advisors\\MoreCivs_but.pcx");
CIV3_STRING(str_movement_leds, "art\\interface\\MovementLED.pcx");
CIV3_STRING(str_next_turn_alpha, "art\\interface\\nextturn states alpha.pcx");
CIV3_STRING(str_next_turn_color, "art\\interface\\nextturn states color.pcx");
CIV3_STRING(str_norm_buttons, "art\\interface\\NormButtons.pcx");
CIV3_STRING(str_planes, "art\\units\\planes.pcx");
CIV3_STRING(str_player_list_arrow_alpha, "art\\multiplayer\\x_playerlist arrow_alpha.pcx");
CIV3_STRING(str_player_list_arrows_rollover, "art\\multiplayer\\x_playerlist arrows rollover.pcx");
CIV3_STRING(str_player_list_arrows_select, "art\\multiplayer\\x_playerlist arrows select.pcx");
CIV3_STRING(str_player_list_bar, "art\\multiplayer\\x_playerlist bar.pcx");
CIV3_STRING(str_player_list_parts, "art\\multiplayer\\x_playerlist parts.pcx");
CIV3_STRING(str_rollover_buttons, "art\\interface\\RollOverButtons.pcx");
CIV3_STRING(str_small_planes, "art\\units\\s_planes.pcx");
CIV3_STRING(str_unit_actions, "UNIT_ACTIONS");
CIV3_STRING(str_units_32, "Art\\units\\units_32.PCX");

} // namespace source_literals
} // namespace

#include "civ3/ui/interface_art.h"

#include <cstring>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>

#include "civ3/crt/runtime.h"
#include "civ3/crt/strings.h"
#include "civ3/engine/pcx.h"
#include "civ3/game/biq/building.h"
#include "civ3/game/biq/civilization.h"
#include "civ3/game/paths.h"
#include "civ3/game/scenario.h"
#include "civ3/ui/art_loader.h"
#include "civ3/ui/control_art.h"
#include "civ3/ui/front_end.h"

#include "civ3/engine/native/files.h"
#include "civ3/engine/native/shade_tables.h"
#include "civ3/engine/native/snippets.h"
#include "civ3/engine/native/text_fields.h"
#include "civ3/game/player.h"
#include "civ3/ui/art_assets.h"
#include "civ3/ui/map_renderer.h"
#include "civ3/ui/native/error_message.h"

namespace civ3::ui {

namespace {

CIV3_GLOBAL(loaded_city_art, loaded_city_art, char[0x104]);
CIV3_GLOBAL(loaded_city_walls, loaded_city_walls, char[0x104]);
CIV3_GLOBAL(loaded_city_destroyed, loaded_city_destroyed, char[0x104]);
CIV3_GLOBAL(loaded_domestic_aux_icon, loaded_domestic_aux_icon, char[0x104]);
CIV3_GLOBAL(loaded_foreign_tabs, loaded_foreign_tabs, char[0x104]);
CIV3_GLOBAL(loaded_more_civs_button, loaded_more_civs_button, char[0x104]);
CIV3_GLOBAL(loaded_city_icons, loaded_city_icons, char[0x104]);
CIV3_GLOBAL(loaded_movement_leds, loaded_movement_leds, char[0x104]);
CIV3_GLOBAL(city_wall_sprites, city_wall_sprites, embed<Sprite>[20]);
CIV3_GLOBAL(unit_icons, unit_icons, gaddr<Sprite>);
CIV3_GLOBAL(improvements, improvement_art, gaddr<ImprovementArt>);

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

gaddr<const char> temp(rc::Cpu& c, std::string_view text) {
	const Bytes buffer = civ3::bytes_of(civ3::temp_str(c));
	buffer.copy(text.data(), text.size());
	buffer.at<uint8_t>(static_cast<uint32_t>(text.size())) = 0;
	return buffer.ptr<const char>();
}

// The MSVC vector iterator receives the first object. Its allocation also
// holds the count immediately before it (0x0054a2c0 and 0x0054bef0).
template <class T> struct ArtArrayLayout {
	int32_t count;
	embed<T> first;
};

template <class T> struct ArtArray : View<ArtArray<T>, ArtArrayLayout<T>> {
	using View<ArtArray<T>, ArtArrayLayout<T>>::View;
	using Layout = ArtArrayLayout<T>;
	CIV3_FIELDS(count, first)
	static constexpr uint32_t header_size = offsetof(ArtArrayLayout<T>, first);

	static ArtArray from_first(rc::Cpu&, T first) { return civ3::containing<ArtArray>(first, header_size); }
};

template <class T, auto Construct, auto Destroy>
gaddr<T> make_art_array(rc::Cpu& c, uint32_t depth, int32_t count) {
	const gaddr<void> block = direct_at<crt::operator_new>(
		c, depth, u32(count) * T::size + ArtArray<T>::header_size);
	if (!block) return 0u;
	const ArtArray<T> array = ArtArray<T>(c, block.as<ArtArray<T>>());
	array.count() = count;
	const gaddr<T> first = array.first().ptr();
	direct_at<crt::eh_vector_constructor_iterator>(c, depth, first.template as<void>(), T::size, count,
		code_of<Construct>(), code_of<Destroy>());
	return first;
}

// The culture groups' names in the cities' file names, by the group.
constexpr std::string_view culture_groups[5] = {"AMER", "EURO", "ROMAN", "MIDEAST", "ASIAN"};

} // namespace

void startup_load_art(rc::Cpu& c) {
	direct<title_load_art>(c);
	const Ptr<Field<uint8_t>> tables = the_scenario(c).explosion_palette();
	if (tables) direct<crt::operator_delete>(c, gaddr<void>(tables.get()));
	tables.set(0);
	const gaddr<char> path = direct<paths::scenario_resolve>(
		c, the_scenario(c), ::source_literals::str_explosion_palette.ptr(), true);
	direct<engine::shade_tables_make>(c, tables.ptr().as<gaddr<uint8_t>>(), path.as<const char>());
	direct<controls_load_art>(c);
	direct<cursors_load_art>(c);
}

void interface_load_art(rc::Cpu& c) {
	startup_load_art(c);
	direct<cities_load_art>(c);
	direct<domestic_load_aux_icon>(c);
	direct<cities_load_icons>(c);
	direct<movement_leds_load>(c);
	direct<foreign_advisor_load_art>(c);
	direct<improvement_art_load>(c, gaddr<const char>(nullptr));
	the_map_renderer(c).load_images(c);
	direct<units_load_art>(c);
}

void cities_load_art(rc::Cpu& c) {
	const Art art(c, 0x2e8);
	for (uint32_t group = 0; group < 5; ++group) {
		// Its cities, by size across and by era down, each a third of the
		// picture's width and a quarter of its height.
		std::string name = "Art\\Cities\\r";
		name += culture_groups[group];
		name += ".pcx";
		gaddr<char> path = art.resolve(temp(c, name));
		if (art.changed(path, loaded_city_art(c))) {
			art.read(path);
			const int32_t w = art.width() / 3, h = art.height() / 4;
			for (int32_t era = 0; era < 4; ++era)
				for (int32_t size = 0; size < 3; ++size)
					art.cut(art_assets::city_sprites(c)[(u32(size) * 4 + u32(era)) * 5 + group], size * w, era * h, w, h,
					        1);
		}
		// Its walls by era down, each a quarter of the picture's height and
		// the whole width, which it asks for each.
		name = "Art\\Cities\\";
		name += culture_groups[group];
		name += "WALL.pcx";
		path = art.resolve(temp(c, name));
		if (art.changed(path, loaded_city_walls(c))) {
			art.read(path);
			const int32_t h = art.height() / 4;
			for (int32_t era = 0; era < 4; ++era)
				art.cut(city_wall_sprites(c)[u32(era) * 5 + group], 0, era * h, art.width(), h, 1);
		}
	}
	// A destroyed city's three, side by side.
	const gaddr<char> path = art.resolve(::source_literals::str_city_destroyed.ptr());
	if (art.changed(path, loaded_city_destroyed(c))) {
		art.read(path);
		const int32_t h = art.height(), w = art.width() / 3;
		for (uint32_t k = 0; k < 3; ++k) art.cut(art_assets::destroyed_city_sprites(c)[k], static_cast<int32_t>(k) * w, 0, w, h, 1);
	}
}

void units_load_art(rc::Cpu& c) {
	const Art art(c, 0x2d4);
	const Ptr<Sprite> icons = unit_icons(c);
	if (const Sprite first = *icons; first) {
		first.delete_vector_at(c, 0x2d4, 3);
		icons.set(0);
	}
	if (the_scenario(c).unit_type_count()) {
		// The icons in rows of the picture's width, 33 pixels apart, each
		// 32 square inside its frame.
		art.read(art.resolve(::source_literals::str_units_32.ptr()));
		art.transparent();
		const int32_t across = art.width() / 0x21, down = art.height() / 0x21;
		if (across && down) {
			const int32_t n = down * across;
			// operator new's block (of the count and the sprites) is never
			// null where the game runs on: the cuts write through it unchecked.
			icons.set(make_art_array<Sprite, &engine::sprite_construct, &engine::sprite_destruct>(c, 0x2d8, n));
			for (int32_t k = 0; k < n; ++k)
				art.cut(icons[u32(k)], k % across * 0x21 + 1, k / across * 0x21 + 1, 0x20, 0x20, 0);
		}
		art.release();
	}
	// Six pictures in a row, 78 pixels apart, of each.
	for (const auto& [name, sprites] : {std::pair{::source_literals::str_planes.ptr(), art_assets::plane_sprites(c)},
	                                   std::pair{::source_literals::str_small_planes.ptr(), art_assets::small_plane_sprites(c)}}) {
		art.read(art.resolve(name));
		for (uint32_t k = 0; k < 6; ++k) art.cut(sprites[k], static_cast<int32_t>(k) * 0x4e + 1, 1, 0x4d, 0x47, 1);
		art.release();
	}
}

void domestic_load_aux_icon(rc::Cpu& c) {
	const Art art(c, 0x2c8);
	const gaddr<char> path = art.resolve(::source_literals::str_domestic_icons_aux.ptr());
	if (!art.changed(path, loaded_domestic_aux_icon(c))) return;
	art.read(path);
	art.cut(art_assets::domestic_gold_icon(c), 0, 0, 0x13, 0x22, 1);
	art.release();
}

void foreign_advisor_load_art(rc::Cpu& c) {
	const Art art(c, 0x2c8);
	gaddr<char> path = art.resolve(::source_literals::str_foreign_tabs.ptr());
	if (art.changed(path, loaded_foreign_tabs(c))) {
		// Three tabs side by side, of which the third is the deals'.
		art.read(path);
		art.transparent();
		art.cut(art_assets::foreign_tab_sprite(c), 0, 0, 0xe0, 0xed, 1);
		art.cut(art_assets::foreign_trade_tab_sprite(c), 0xe0, 0, 0xe0, 0xed, 1);
		art.cut(art_assets::foreign_deals_sprite(c), 0x1c0, 0, 0xe0, 0xed, 1);
		art.release();
	}
	path = art.resolve(::source_literals::str_more_civs_button.ptr());
	if (art.changed(path, loaded_more_civs_button(c))) {
		// The button's three states, one below another.
		art.read(path);
		for (uint32_t k = 0; k < 3; ++k)
			art.cut(art_assets::advisor_button_sprites(c)[k], 2, 3 + static_cast<int32_t>(k) * 0x3c, 0x94, 0x1a, 1);
		art.release();
	}
}

void cities_load_icons(rc::Cpu& c) {
	const Art art(c, 0x2c8);
	const gaddr<char> path = art.resolve(::civ3::image_strings::city_icons_file(c).get());
	if (!art.changed(path, loaded_city_icons(c))) return;
	art.read(path);
	for (uint32_t k = 0; k < 3; ++k) art.cut(art_assets::city_icon_sprites(c)[k], 1 + static_cast<int32_t>(k) * 0x13, 1, 0x12, 0x12, 1);
	art.release();
}

void movement_leds_load(rc::Cpu& c) {
	const Art art(c, 0x2c8);
	const gaddr<char> path = art.resolve(::source_literals::str_movement_leds.ptr());
	if (!art.changed(path, loaded_movement_leds(c))) return;
	if (!art.read(path))
		for (uint32_t k = 0; k < 3; ++k) art.cut(art_assets::movement_led_sprites(c)[k], 1 + static_cast<int32_t>(k) * 0xe, 1, 6, 6, 1);
	art.release();
}

void improvement_art_free(rc::Cpu& c) {
	const Ptr<ImprovementArt> records = improvements(c);
	if (const ImprovementArt first = *records; first) {
		const ArtArray<ImprovementArt> array = ArtArray<ImprovementArt>::from_first(c, first);
		direct<crt::eh_vector_destructor_iterator>(c, first.ptr(), ImprovementArt::size,
			array.count(), code_of<&improvement_art_destruct>());
		direct<crt::operator_delete>(c, array.ptr());
		records.set(0);
	}
}

void improvement_art_load(rc::Cpu& c, gaddr<const char> file) {
	// The text reader and a surface that nothing reads into, where the
	// original's frame has them; the calls go below them.
	constexpr uint32_t depth = 0x4fc;

	civ3::storage_t<TextReader> reader_storage{};
	const TextReader reader = civ3::local_view<TextReader>(reader_storage);
	civ3::storage_t<Surface> surface_storage{};
	const Surface surface = civ3::local_view<Surface>(surface_storage);
	direct_at<engine::text_reader_construct>(c, depth, reader);
	direct_at<engine::surface_construct>(c, depth, surface);
	direct_at<engine::text_reader_init>(c, depth, reader, 0x400);
	const gaddr<const char> name = file ? file : ::civ3::source_literals::str_pedia_icons.ptr();
	const Ptr<ImprovementArt> records = improvements(c);
	improvement_art_free(c);
	const Scenario scenario = the_scenario(c);
	if (const int32_t count = scenario.building_count()) {
		// The records' setup writes through the allocation unchecked.
		records.set(make_art_array<ImprovementArt, &improvement_art_construct, &improvement_art_destruct>(
			c, depth, count));
	}
	const auto line = [&] { return gaddr<const char>(direct_at<engine::text_reader_read_line>(c, depth, reader)); };
	const auto record = [&](int32_t k) { return records[u32(k)]; };
	// A record of `kind` set up for building `k`, its number the line's
	// where it starts with a digit (then the next line read); the line after.
	const auto init = [&](int32_t kind, int32_t k, gaddr<const char> at) {
		if (crt::is_digit(Bytes(c, at).at<int8_t>(0))) {
			direct_at<improvement_art_init>(c, depth, record(k), kind, crt::read_decimal(c, at.as<char>()));
			return line();
		}
		direct_at<improvement_art_init>(c, depth, record(k), kind, k);
		return at;
	};
	// A picture's path is a copy of its line, or the empty text when the
	// line is empty or starts with '#'.
	const auto keep = [&](Ptr<Field<char>> name, gaddr<const char> at) {
		const Bytes source(c, at);
		const uint8_t first = source.at<uint8_t>(0);
		const Bytes text = first == '#' || !first ? Bytes(c, ::civ3::source_literals::str_none.ptr()) : source;
		const gaddr<void> copy = direct_at<crt::operator_new>(
			c, depth, static_cast<uint32_t>(text.str().size()) + 1);
		name.set(copy.as<char>());
		Bytes(c, copy).strcpy(text);
	};
	// The large pictures' paths, then the small ones', n of each.
	const auto names = [&](int32_t k, gaddr<const char> first, int32_t n) {
		gaddr<const char> at = first;
		for (int32_t i = 0; i < n; ++i) {
			if (i > 0) at = line();
			keep(record(k).large()[u32(i)], at);
		}
		for (int32_t i = 0; i < n; ++i) keep(record(k).small()[u32(i)], line());
	};
	for (int32_t k = 0; k < scenario.building_count(); ++k) {
		std::string key = "ICON_";
		key += scenario.buildings()[u32(k)].civilopedia().get();
		const gaddr<const char> entry = temp(c, key);
		const gaddr<char> path = direct_at<paths::scenario_resolve>(c, depth, scenario, name, true);
		if (direct_at<engine::text_reader_open>(c, depth, reader, path.as<const char>(), entry)) {
			const gaddr<char> list = direct_at<paths::scenario_resolve>(
				c, depth, scenario, ::civ3::source_literals::str_pedia_icons.ptr(), true);
			direct_at<engine::text_param_string>(c, depth, 0, list.as<const char>(), -1, -1);
			direct_at<engine::text_param_string>(c, depth, 1, entry, -1, -1);
			direct_at<error_message>(c, depth, ::civ3::source_literals::str_pedia_icons_missing_entry.ptr(), 1);
			direct_at<improvement_art_init>(c, depth, record(k), ImprovementArt::single, k);
			continue;
		}
		const std::string_view kind = Bytes(c, line()).str();
		// The records' set-up has just given each its kind, so that each name
		// fits its array: the original's test of the kind and the index
		// against the arrays' sizes always passes.
		if (kind == "SINGLE") {
			names(k, init(ImprovementArt::single, k, line()), 1);
			record(k).unknown_08() = 0;
		} else if (kind == "ERA") {
			const gaddr<const char> first = init(ImprovementArt::by_era, k, line());
			names(k, first, scenario.era_count());
		} else if (kind == "CULTURE") {
			names(k, init(ImprovementArt::by_culture, k, line()), static_cast<int32_t>(ImprovementArt::cultures));
		}
	}
	direct_at<engine::text_reader_close>(c, depth, reader);
	// The surface goes first, then the reader, its vtable its base's.
	direct_at<engine::surface_destruct>(c, depth, surface);
	reader.vtable() = CIV3_VTABLE(text_reader_vtable);
	direct_at<engine::text_reader_base_destruct>(c, depth, reader);
}

Sprite improvement_art_load_icon(rc::Cpu& c, ImprovementArt self, int32_t player, bool large) {
	constexpr uint32_t depth = 0x2c8;
	civ3::storage_t<Surface> surface_storage{};
	const Surface surface = civ3::local_view<Surface>(surface_storage);
	direct_at<engine::surface_construct>(c, depth, surface);
	const gaddr<const char> path = direct_at<improvement_art_path>(c, depth, self, player, large);
	const gaddr<char> file = direct_at<paths::scenario_resolve>(c, depth, the_scenario(c), path, true);
	direct_at<engine::pcx_read>(c, depth, surface, file, civ3::Palette::none(c), 0, 0x100, 1);
	const int32_t size = large ? 0x80 : 0x20;
	const Sprite sprite = self.sprite();
	direct_at<engine::sprite_copy_surface>(c, depth, sprite, surface, 0, 0, size, size, 1, 1);
	direct_at<engine::surface_destruct>(c, depth, surface);
	return sprite;
}

void improvement_art_init(rc::Cpu& c, ImprovementArt self, int32_t kind, int32_t number) {
	self.kind() = kind;
	self.number() = number;
	self.unknown_08() = -1;
	// The names' arrays, the small pictures' first, both nulls; operator
	// new's blocks are never null where the game runs on, as they are
	// written through unchecked.
	const auto make = [&](uint32_t count) {
		self.small().set(direct<crt::operator_new>(c, count * sizeof(gaddr<char>)).as<gaddr<char>>());
		self.large().set(direct<crt::operator_new>(c, count * sizeof(gaddr<char>)).as<gaddr<char>>());
	};
	const auto clear = [&](uint32_t i) {
		self.small()[i] = nullptr;
		self.large()[i] = nullptr;
	};
	switch (kind) {
	case ImprovementArt::single:
		make(1);
		clear(0);
		break;
	case ImprovementArt::by_era: {
		const Scenario scenario = the_scenario(c);
		if (const int32_t n = scenario.era_count()) make(u32(n));
		for (int32_t i = 0; i < scenario.era_count(); ++i) clear(u32(i));
		break;
	}
	case ImprovementArt::by_culture:
		make(ImprovementArt::cultures);
		for (uint32_t i = 0; i < ImprovementArt::cultures; ++i) clear(i);
		break;
	default:
		break;
	}
}

void improvement_art_destruct(rc::Cpu& c, ImprovementArt self) {
	const auto free_names = [&](uint32_t n) {
		for (uint32_t k = 0; k < n; ++k)
			for (const Ptr<Ptr<Field<char>>>& array : {self.small(), self.large()}) {
				const gaddr<void> name = array[k].get();
				if (name) direct<crt::operator_delete>(c, name);
			}
	};
	switch (self.kind()) {
	case ImprovementArt::single: free_names(1); break;
	case ImprovementArt::by_era: {
		const int32_t eras = static_cast<int32_t>(static_cast<uint32_t>(civ3::the_scenario(c).era_count().get()));
		free_names(eras > 0 ? static_cast<uint32_t>(eras) : 0);
		break;
	}
	case ImprovementArt::by_culture: free_names(ImprovementArt::cultures); break;
	default: break;
	}
	for (const gaddr<gaddr<char>> array : {self.small().get(), self.large().get()})
		if (array) direct<crt::operator_delete>(c, array);
	self.sprite().vtable() = CIV3_VTABLE(sprite_vtable);
	direct<engine::sprite_release>(c, self.sprite());
}

void main_gui_load_art(rc::Cpu& c, MainGui self) {
	// The pictures' surface and the text reader, where the original's frame
	// has them; the calls go below them.
	constexpr uint32_t depth = 0x4fc;
	const Art art(c, depth);
	civ3::storage_t<TextReader> reader_storage{};
	const TextReader reader = civ3::local_view<TextReader>(reader_storage);
	direct_at<engine::text_reader_construct>(c, depth, reader);
	const gaddr<char> labels = art.resolve(::civ3::source_literals::str_main_gui_labels.ptr());
	if (art.changed(labels, self.loaded_labels())) {
		for (uint32_t k = 0; k < 26; ++k) self.labels()[k].bytes()[0] = 0;
		direct_at<engine::text_reader_init>(c, depth, reader, 0x104);
		const auto section = [&]<size_t N>(gaddr<const char> key, Array<Text<0x104>, N> output) {
			if (direct_at<engine::text_reader_open>(c, depth, reader, labels.as<const char>(), key)) return;
			for (uint32_t k = 0; k < N; ++k)
				copy_art_line(c, output[k], direct_at<engine::text_reader_read_line>(c, depth, reader));
		};
		section(::source_literals::str_interface_labels.ptr(), self.labels());
		section(::source_literals::str_unit_actions.ptr(), self.unit_actions());
		direct_at<engine::text_reader_close>(c, depth, reader);
	}
	const auto load = [&](gaddr<const char> name, Text<0x104> loaded) {
		const gaddr<char> path = art.resolve(name);
		if (!art.changed(path, loaded)) return false;
		art.read(path);
		return true;
	};
	const Array<Sprite, 252> images = self.images();
	// The menu's buttons, three rows of three, and their alpha.
	if (load(::source_literals::str_menu_buttons.ptr(), self.loaded_menu_buttons()[0])) {
		for (uint32_t row = 0; row < 3; ++row) {
			const int32_t y = 1 + static_cast<int32_t>(row) * 0x3c;
			art.cut(images[MainGui::menu_first_images + row], 1, y, 0x24, 0x1e, 0);
			art.cut(images[MainGui::menu_second_images + row], 0x25, y, 0x24, 0x1e, 0);
			art.cut(images[MainGui::menu_third_images + row], 0x4a, y, 0x22, 0x1e, 0);
		}
		art.release();
	}
	if (load(::source_literals::str_menu_buttons_alpha.ptr(), self.loaded_menu_buttons()[1])) {
		art.cut(images[MainGui::menu_alpha_images], 1, 1, 0x24, 0x1e, 0);
		art.cut(images[MainGui::menu_alpha_images + 1], 0x25, 1, 0x24, 0x1e, 0);
		art.cut(images[MainGui::menu_alpha_images + 2], 0x4a, 1, 0x22, 0x1e, 0);
		art.release();
	}
	// The six boxes, each whole, its height asked first.
	const Array<Text<0x104>, 6> boxes = Bytes(c, ::source_literals::interface_box_files.ptr()).at<char[6][0x104]>(0);
	for (uint32_t k = 0; k < 6; ++k) {
		if (!load(boxes[k].ptr().as<const char>(), self.loaded_boxes()[k])) continue;
		const int32_t h = art.height(), w = art.width();
		art.cut(images[MainGui::box_images + k], 0, 0, w, h, 0);
		art.release();
	}
	// The next turn's three states and their alpha, side by side.
	for (const auto& [name, which, first] :
	     {std::tuple{::source_literals::str_next_turn_color.ptr(), 0u, MainGui::next_turn_images},
	      std::tuple{::source_literals::str_next_turn_alpha.ptr(), 1u, MainGui::next_turn_alpha_images}}) {
		if (!load(name, self.loaded_next_turn()[which])) continue;
		const int32_t w = art.width() / 3, h = art.height();
		for (uint32_t k = 0; k < 3; ++k) art.cut(images[first + k], static_cast<int32_t>(k) * w, 0, w, h, 0);
		art.release();
	}
	// The commands' buttons, eight across and ten rows down, normal, under
	// the mouse and highlighted.
	for (const auto& [name, which, first] :
	     {std::tuple{::source_literals::str_norm_buttons.ptr(), 0u, MainGui::command_images},
	      std::tuple{::source_literals::str_rollover_buttons.ptr(), 2u, MainGui::command_images + MainGui::command_row},
	      std::tuple{::source_literals::str_highlighted_buttons.ptr(), 3u, MainGui::command_images + 2 * MainGui::command_row}}) {
		if (!load(name, self.loaded_buttons()[which])) continue;
		const int32_t w = art.width() / 8, h = art.height() / 10;
		for (uint32_t k = 0; k < MainGui::command_row; ++k)
			art.cut(images[first + k], static_cast<int32_t>(k % 8) * w, static_cast<int32_t>(k / 8) * h, w, h, 0);
		art.release();
	}
	if (load(::source_literals::str_button_alpha.ptr(), self.loaded_buttons()[1])) {
		const int32_t w = art.width() / 8, h = art.height() / 10;
		art.cut(images[MainGui::alpha_image], 0, 0, w, h, 0);
		art.release();
	}
	if (load(::source_literals::str_art_global_warming.ptr(), self.loaded_global_warming())) {
		for (uint32_t k = 0; k < 3; ++k)
			art.cut(images[MainGui::global_warming_images + k], 1 + static_cast<int32_t>(k) * 0x25, 1, 0x24, 0x24, 1);
		art.release();
	}
	// The game's end's and the console's buttons, read every time and the
	// surface not released after them.
	art.read(art.resolve(::source_literals::str_game_end.ptr()));
	art.cut(self.game_end_image(), 0, 0, 0xff, 0x2e, 1);
	art.read(art.resolve(::source_literals::str_console_buttons.ptr()));
	for (uint32_t k = 0; k < 3; ++k)
		art.cut(images[MainGui::console_images + k], 1 + static_cast<int32_t>(k) * 0x10, 1, 0xf, 0xf, 1);
	// The x_cycle buttons' four pictures (normal, rollover, select, alpha),
	// each cut into its eight parts, a sprite of each picture in each part's
	// four.
	const gaddr<const char> cycle_files[4] = {::source_literals::str_cycle_normal.ptr(), ::source_literals::str_cycle_rollover.ptr(), ::source_literals::str_cycle_select.ptr(),
	                                     ::source_literals::str_cycle_alpha.ptr()};
	for (uint32_t k = 0; k < 4; ++k) {
		if (!load(cycle_files[k], self.loaded_cycle_buttons()[k])) continue;
		const auto part = [&](uint32_t n) { return images[MainGui::cycle_images + 4 * n + k]; };
		art.cut(part(0), 0x3a, 0x1d, 0xe, 0x1c, 1);
		art.cut(part(1), 0x3a, 0, 0xe, 0x1c, 1);
		for (uint32_t row = 0; row < 3; ++row) {
			const int32_t y = static_cast<int32_t>(row) * 0x1c;
			art.cut(part(2 + 2 * row), 0, y, 0x1c, 0x1c, 1);
			art.cut(part(3 + 2 * row), 0x1d, y, 0x1c, 0x1c, 1);
		}
		art.release();
	}
	// The network game's player list: its parts, its bar, and its arrows'
	// alpha, rollover and select pictures, two each.
	const auto list = [&](uint32_t k) { return images[MainGui::player_list_images + k]; };
	if (load(::source_literals::str_player_list_parts.ptr(), self.loaded_player_list_parts())) {
		art.cut(list(0), 1, 1, 0x1d1, 0x18, 1);
		art.cut(list(1), 0x56, 0x2d, 0x1b, 0xc, 1);
		art.cut(list(2), 0xcd, 0x2d, 0x12, 0x10, 1);
		art.cut(self.player_list_divider(), 0x9b, 0x2d, 1, 0x10, 1);
		art.cut(list(6), 1, 0x32, 0x28, 0x1e, 1);
		art.cut(list(3), 0x2b, 0x32, 0x28, 0x1e, 1);
		art.release();
	}
	if (load(::source_literals::str_player_list_bar.ptr(), self.loaded_player_list_bar())) {
		art.cut(list(11), 0, 1, 0x111, 0x18, 1);
		art.release();
	}
	for (const auto& [name, which, left, right, flag] :
	     {std::tuple{::source_literals::str_player_list_arrow_alpha.ptr(), 0u, 10u, 9u, 0u},
	      std::tuple{::source_literals::str_player_list_arrows_rollover.ptr(), 1u, 7u, 4u, 1u},
	      std::tuple{::source_literals::str_player_list_arrows_select.ptr(), 2u, 8u, 5u, 1u}}) {
		if (!load(name, self.loaded_player_list_arrows()[which])) continue;
		art.cut(list(left), 1, 0x32, 0x28, 0x1e, flag);
		art.cut(list(right), 0x2b, 0x32, 0x28, 0x1e, flag);
		art.release();
	}
	// The reader goes first, its vtable its base's, then the surface.
	reader.vtable() = CIV3_VTABLE(text_reader_vtable);
	direct_at<engine::text_reader_base_destruct>(c, depth, reader);
}

// The path of an improvement's picture for `player`, its large one with
// `large`: a single record's one, a by_era record's of the player's era, a
// by_culture record's of its civilization's culture group (each 0 where it
// is not positive); the empty text for none, or for a record of no kind.
gaddr<const char> improvement_art_path(rc::Cpu& c, ImprovementArt self, int32_t player, bool large) {
	const civ3::Array<Ptr<Field<char>>, 0> table = civ3::elements(c, (large ? self.large() : self.small()).get());
	const auto at_least_0 = [](int32_t v) { return v < 1 ? 0u : static_cast<uint32_t>(v); };
	uint32_t index = 0;
	switch (self.kind()) {
	case ImprovementArt::single: break;
	case ImprovementArt::by_era:
		index = at_least_0(the_players(c)[u32(player)].era());
		break;
	case ImprovementArt::by_culture: {
		const Player owner = the_players(c)[u32(player)];
		index = at_least_0(the_scenario(c).civilizations()[u32(owner.race())].culture_group());
		break;
	}
	default: return ::civ3::source_literals::str_none.ptr();
	}
	const gaddr<const char> path = table[index].get();
	return path ? path : ::civ3::source_literals::str_none.ptr();
}

} // namespace civ3::ui

CIV3_ADAPTER(startup_load_art, civ3::ui::startup_load_art);
CIV3_ADAPTER(interface_load_art, civ3::ui::interface_load_art);
CIV3_ADAPTER(cities_load_art, civ3::ui::cities_load_art);
CIV3_ADAPTER(units_load_art, civ3::ui::units_load_art);
CIV3_ADAPTER(domestic_load_aux_icon, civ3::ui::domestic_load_aux_icon);
CIV3_ADAPTER(foreign_advisor_load_art, civ3::ui::foreign_advisor_load_art);
CIV3_ADAPTER(cities_load_icons, civ3::ui::cities_load_icons);
CIV3_ADAPTER(movement_leds_load, civ3::ui::movement_leds_load);
CIV3_ADAPTER(improvement_art_load, civ3::ui::improvement_art_load);
CIV3_ADAPTER(main_gui_load_art, civ3::ui::main_gui_load_art);
CIV3_ADAPTER(improvement_art_init, civ3::ui::improvement_art_init);
CIV3_ADAPTER(improvement_art_destruct, civ3::ui::improvement_art_destruct);
CIV3_ADAPTER(improvement_art_load_icon, civ3::ui::improvement_art_load_icon);
CIV3_ADAPTER(improvement_art_path, civ3::ui::improvement_art_path);

// A building's art record as the vector constructor makes each (0x0054c820):
// its sprite constructed, no kind, number or names.
civ3::ImprovementArt civ3::ui::improvement_art_construct(rc::Cpu& c, const civ3::ImprovementArt art) {
	civ3::direct<civ3::engine::sprite_construct>(c, art.sprite());
	art.kind() = -1;
	art.number() = -1;
	art.unknown_08() = -1;
	art.small() = nullptr;
	art.large() = nullptr;
	return art;
}
CIV3_ADAPTER(improvement_art_construct, civ3::ui::improvement_art_construct);
