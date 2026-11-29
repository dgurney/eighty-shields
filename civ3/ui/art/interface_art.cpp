#include "platform/lifetime.h"
#include "civ3/engine/state.h"
#include "civ3/crt/host.h"
#include "civ3/crt/runtime.h"
#include "civ3/crt/strings.h"
#include "civ3/engine/files.h"
#include "civ3/engine/pcx.h"
#include "civ3/engine/snippets.h"
#include "civ3/engine/sprites.h"
#include "civ3/engine/text.h"
#include "civ3/game/biq/building.h"
#include "civ3/game/biq/civilization.h"
#include "civ3/game/paths.h"
#include "civ3/game/player.h"
#include "civ3/game/scenario.h"
#include "civ3/guest/override.h"
#include "civ3/source_literals.h"
#include "civ3/ui/art_assets.h"
#include "civ3/ui/art_loader.h"
#include "civ3/ui/control_art.h"
#include "civ3/ui/error_message.h"
#include "civ3/ui/front_end.h"
#include "civ3/ui/image_strings.h"
#include "civ3/ui/interface_art.h"
#include "civ3/ui/map_renderer.h"
#include "civ3/ui/source_literals.h"
#include "civ3/game/state.h"
#include "civ3/ui/state.h"
#include "civ3/guest/frame.h"
#include "civ3/text.h"

#include <cstring>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>

namespace civ3::image_strings {
namespace {

CIV3_GLOBAL_INIT(city_icons_file, city_icons_file, gaddr<const char>, str_city_icons_file_text.ptr());

} // namespace
} // namespace civ3::image_strings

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

namespace civ3::ui {

namespace {

CIV3_GLOBAL(loaded_city_art, loaded_city_art, ::civ3::FixedString<0x104>);
CIV3_GLOBAL(loaded_city_walls, loaded_city_walls, ::civ3::FixedString<0x104>);
CIV3_GLOBAL(loaded_city_destroyed, loaded_city_destroyed, ::civ3::FixedString<0x104>);
CIV3_GLOBAL(loaded_domestic_aux_icon, loaded_domestic_aux_icon, ::civ3::FixedString<0x104>);
CIV3_GLOBAL(loaded_foreign_tabs, loaded_foreign_tabs, ::civ3::FixedString<0x104>);
CIV3_GLOBAL(loaded_more_civs_button, loaded_more_civs_button, ::civ3::FixedString<0x104>);
CIV3_GLOBAL(loaded_city_icons, loaded_city_icons, ::civ3::FixedString<0x104>);
CIV3_GLOBAL(loaded_movement_leds, loaded_movement_leds, ::civ3::FixedString<0x104>);

gaddr<const char> temp(std::string_view text) {
	civ3::temp_str().assign(text);
	return civ3::temp_str().ptr();
}

// MSVC vector allocations store the element count before the first object (0x0054a2c0, 0x0054bef0).
template <class T> struct ArtArrayLayout {
	int32_t count;
	embed<T> first;
};

template <class T> struct ArtArray : View<ArtArray<T>, ArtArrayLayout<T>> {
	using View<ArtArray<T>, ArtArrayLayout<T>>::View;
	using Layout = ArtArrayLayout<T>;
	CIV3_FIELDS(count, first)
	static constexpr uint32_t header_size = offsetof(ArtArrayLayout<T>, first);

	static ArtArray from_first(T first) { return civ3::containing<ArtArray>(first, header_size); }
};

template <class T, auto Construct, auto Destroy>
gaddr<T> make_art_array(int32_t count) {
	const gaddr<void> block = crt::operator_new(static_cast<uint32_t>(count) * T::size + ArtArray<T>::header_size);
	if (!block) return 0u;
	const ArtArray<T> array = ArtArray<T>(block.as<ArtArray<T>>());
	array.count() = count;
	const gaddr<T> first = array.first().ptr();
	crt::eh_vector_constructor_iterator(first.template as<void>(), T::size, count, code_of<Construct>(), code_of<Destroy>());
	return first;
}

constexpr std::string_view culture_groups[5] = {"AMER", "EURO", "ROMAN", "MIDEAST", "ASIAN"};

} // namespace

uint32_t font_table_static_initialize() {
	engine::font_table_construct(font_table());
	return platform::lifetime::on_exit(&font_table_static_destroy);
}

void font_table_static_destroy() {
	font_table().vtable() = CIV3_VTABLE(font_table_vtable);
	engine::font_table_release(font_table());
}

void startup_load_art() {
	title_load_art();
	const Ptr<Field<uint8_t>> tables = the_scenario().explosion_palette();
	if (tables) crt::operator_delete(gaddr<void>(tables.get()));
	tables.set(0);
	const gaddr<char> path = paths::scenario_resolve(the_scenario(), ::source_literals::str_explosion_palette.ptr(), true);
	engine::shade_tables_make(tables.ptr().as<gaddr<uint8_t>>(), path.as<const char>());
	controls_load_art();
	cursors_load_art();
}

void interface_load_art() {
	startup_load_art();
	cities_load_art();
	domestic_load_aux_icon();
	cities_load_icons();
	movement_leds_load();
	foreign_advisor_load_art();
	improvement_art_load(gaddr<const char>(nullptr));
	the_map_renderer().load_images();
	units_load_art();
}

void cities_load_art() {
	const Art art;
	for (uint32_t group = 0; group < 5; ++group) {
		std::string name = "Art\\Cities\\r";
		name += culture_groups[group];
		name += ".pcx";
		gaddr<char> path = art.resolve(temp(name));
		if (art.changed(path, loaded_city_art())) {
			art.read(path);
			const int32_t w = art.width() / 3, h = art.height() / 4;
			for (int32_t era = 0; era < 4; ++era)
				for (int32_t size = 0; size < 3; ++size)
					art.cut(art_assets::city_sprites()[(static_cast<uint32_t>(size) * 4 + static_cast<uint32_t>(era)) * 5 + group], size * w, era * h, w, h,
					        1);
		}
		name = "Art\\Cities\\";
		name += culture_groups[group];
		name += "WALL.pcx";
		path = art.resolve(temp(name));
		if (art.changed(path, loaded_city_walls())) {
			art.read(path);
			const int32_t h = art.height() / 4;
			for (int32_t era = 0; era < 4; ++era)
				art.cut(art_assets::city_wall_sprites()[static_cast<uint32_t>(era) * 5 + group], 0, era * h, art.width(), h, 1);
		}
	}
	const gaddr<char> path = art.resolve(::source_literals::str_city_destroyed.ptr());
	if (art.changed(path, loaded_city_destroyed())) {
		art.read(path);
		const int32_t h = art.height(), w = art.width() / 3;
		for (uint32_t k = 0; k < 3; ++k) art.cut(art_assets::destroyed_city_sprites()[k], static_cast<int32_t>(k) * w, 0, w, h, 1);
	}
}

void units_load_art() {
	const Art art;
	const Ptr<Sprite> icons = the_unit_icons();
	if (const Sprite first = *icons; first) {
		first.delete_vector(3);
		icons.set(0);
	}
	if (the_scenario().unit_type_count()) {
		art.read(art.resolve(::source_literals::str_units_32.ptr()));
		art.transparent();
		const int32_t across = art.width() / 0x21, down = art.height() / 0x21;
		if (across && down) {
			const int32_t n = down * across;
			icons.set(make_art_array<Sprite, &engine::sprite_construct, &engine::sprite_destruct>(n));
			for (int32_t k = 0; k < n; ++k)
				art.cut(icons[k], k % across * 0x21 + 1, k / across * 0x21 + 1, 0x20, 0x20, 0);
		}
		art.release();
	}
	for (const auto& [name, sprites] : {std::pair{::source_literals::str_planes.ptr(), art_assets::plane_sprites()},
	                                   std::pair{::source_literals::str_small_planes.ptr(), art_assets::small_plane_sprites()}}) {
		art.read(art.resolve(name));
		for (uint32_t k = 0; k < 6; ++k) art.cut(sprites[k], static_cast<int32_t>(k) * 0x4e + 1, 1, 0x4d, 0x47, 1);
		art.release();
	}
}

void domestic_load_aux_icon() {
	const Art art;
	const gaddr<char> path = art.resolve(::source_literals::str_domestic_icons_aux.ptr());
	if (!art.changed(path, loaded_domestic_aux_icon())) return;
	art.read(path);
	art.cut(art_assets::domestic_gold_icon(), 0, 0, 0x13, 0x22, 1);
	art.release();
}

void foreign_advisor_load_art() {
	const Art art;
	gaddr<char> path = art.resolve(::source_literals::str_foreign_tabs.ptr());
	if (art.changed(path, loaded_foreign_tabs())) {
		art.read(path);
		art.transparent();
		art.cut(art_assets::foreign_tab_sprite(), 0, 0, 0xe0, 0xed, 1);
		art.cut(art_assets::foreign_trade_tab_sprite(), 0xe0, 0, 0xe0, 0xed, 1);
		art.cut(art_assets::foreign_deals_sprite(), 0x1c0, 0, 0xe0, 0xed, 1);
		art.release();
	}
	path = art.resolve(::source_literals::str_more_civs_button.ptr());
	if (art.changed(path, loaded_more_civs_button())) {
		art.read(path);
		for (uint32_t k = 0; k < 3; ++k)
			art.cut(art_assets::advisor_button_sprites()[k], 2, 3 + static_cast<int32_t>(k) * 0x3c, 0x94, 0x1a, 1);
		art.release();
	}
}

void cities_load_icons() {
	const Art art;
	const gaddr<char> path = art.resolve(::civ3::image_strings::city_icons_file().get());
	if (!art.changed(path, loaded_city_icons())) return;
	art.read(path);
	for (uint32_t k = 0; k < 3; ++k) art.cut(art_assets::city_icon_sprites()[k], 1 + static_cast<int32_t>(k) * 0x13, 1, 0x12, 0x12, 1);
	art.release();
}

void movement_leds_load() {
	const Art art;
	const gaddr<char> path = art.resolve(::source_literals::str_movement_leds.ptr());
	if (!art.changed(path, loaded_movement_leds())) return;
	if (!art.read(path))
		for (uint32_t k = 0; k < 3; ++k) art.cut(art_assets::movement_led_sprites()[k], 1 + static_cast<int32_t>(k) * 0xe, 1, 6, 6, 1);
	art.release();
}

void improvement_art_free() {
	const Ptr<ImprovementArt> records = the_improvement_art();
	if (const ImprovementArt first = *records; first) {
		const ArtArray<ImprovementArt> array = ArtArray<ImprovementArt>::from_first(first);
		crt::eh_vector_destructor_iterator(first.ptr(), ImprovementArt::size, array.count(), code_of<&improvement_art_destruct>());
		crt::operator_delete(array.ptr());
		records.set(0);
	}
}

void improvement_art_load(gaddr<const char> file) {
	civ3::storage_t<TextReader> reader_storage{};
	const TextReader reader = civ3::local_view<TextReader>(reader_storage);
	civ3::storage_t<Surface> surface_storage{};
	const Surface surface = civ3::local_view<Surface>(surface_storage);
	engine::text_reader_construct(reader);
	engine::surface_construct(surface);
	engine::text_reader_init(reader, 0x400);
	const gaddr<const char> name = file ? file : ::civ3::source_literals::str_pedia_icons.ptr();
	const Ptr<ImprovementArt> records = the_improvement_art();
	improvement_art_free();
	const Scenario scenario = the_scenario();
	if (const int32_t count = scenario.building_count()) {
		records.set(make_art_array<ImprovementArt, &improvement_art_construct, &improvement_art_destruct>(count));
	}
	const auto line = [&] { return gaddr<const char>(engine::text_reader_read_line(reader)); };
	const auto record = [&](int32_t k) { return records[k]; };
	const auto init = [&](int32_t kind, int32_t k, gaddr<const char> at) {
		if (crt::is_digit(static_cast<int8_t>(chars(at)[0]))) {
			improvement_art_init(record(k), kind, crt::read_decimal(at.as<char>()));
			return line();
		}
		improvement_art_init(record(k), kind, k);
		return at;
	};
	const auto keep = [&](proxy_t<gaddr<char>> name, gaddr<const char> at) {
		const char* const source = chars(at);
		const uint8_t first = static_cast<uint8_t>(source[0]);
		const std::string_view text = first == '#' || !first ? cstr::view(chars(::civ3::source_literals::str_none.ptr())) : cstr::view(source);
		const gaddr<void> copy = crt::operator_new(static_cast<uint32_t>(text.size()) + 1);
		name.set(copy.as<char>());
		cstr::copy(chars(copy.as<char>()), text);
	};
	const auto names = [&](int32_t k, gaddr<const char> first, int32_t n) {
		gaddr<const char> at = first;
		for (int32_t i = 0; i < n; ++i) {
			if (i > 0) at = line();
			keep(record(k).large()[i], at);
		}
		for (int32_t i = 0; i < n; ++i) keep(record(k).small()[i], line());
	};
	for (int32_t k = 0; k < scenario.building_count(); ++k) {
		std::string key = "ICON_";
		key += scenario.buildings()[k].civilopedia().view();
		const gaddr<const char> entry = temp(key);
		const gaddr<char> path = paths::scenario_resolve(scenario, name, true);
		if (engine::text_reader_open(reader, path.as<const char>(), entry)) {
			const gaddr<char> list = paths::scenario_resolve(scenario, ::civ3::source_literals::str_pedia_icons.ptr(), true);
			engine::text_param_string(0, list.as<const char>(), -1, -1);
			engine::text_param_string(1, entry, -1, -1);
			error_message(::civ3::source_literals::str_pedia_icons_missing_entry.ptr(), 1);
			improvement_art_init(record(k), ImprovementArt::single, k);
			continue;
		}
		const std::string_view kind = cstr::view(chars(line()));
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
	engine::text_reader_close(reader);
	engine::surface_destruct(surface);
	reader.vtable() = CIV3_VTABLE(text_reader_vtable);
	engine::text_reader_base_destruct(reader);
}

Sprite improvement_art_load_icon(ImprovementArt self, int32_t player, bool large) {
	civ3::storage_t<Surface> surface_storage{};
	const Surface surface = civ3::local_view<Surface>(surface_storage);
	engine::surface_construct(surface);
	const gaddr<const char> path = improvement_art_path(self, player, large);
	const gaddr<char> file = paths::scenario_resolve(the_scenario(), path, true);
	engine::pcx_read(surface, file, civ3::Palette::none(), 0, 0x100, 1);
	const int32_t size = large ? 0x80 : 0x20;
	const Sprite sprite = self.sprite();
	engine::sprite_copy_surface(sprite, surface, 0, 0, size, size, 1, 1);
	engine::surface_destruct(surface);
	return sprite;
}

void improvement_art_init(ImprovementArt self, int32_t kind, int32_t number) {
	self.kind() = kind;
	self.number() = number;
	self.unknown_08() = -1;
	const auto make = [&](uint32_t count) {
		self.small().set(crt::operator_new(count * sizeof(gaddr<char>)).as<gaddr<char>>());
		self.large().set(crt::operator_new(count * sizeof(gaddr<char>)).as<gaddr<char>>());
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
		const Scenario scenario = the_scenario();
		if (const int32_t n = scenario.era_count()) make(static_cast<uint32_t>(n));
		for (int32_t i = 0; i < scenario.era_count(); ++i) clear(static_cast<uint32_t>(i));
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

void improvement_art_destruct(ImprovementArt self) {
	const auto free_names = [&](uint32_t n) {
		for (uint32_t k = 0; k < n; ++k)
			for (const proxy_t<gaddr<gaddr<char>>>& array : {self.small(), self.large()}) {
				const gaddr<void> name = array[k].get();
				if (name) crt::operator_delete(name);
			}
	};
	switch (self.kind()) {
	case ImprovementArt::single: free_names(1); break;
	case ImprovementArt::by_era: {
		const int32_t eras = static_cast<int32_t>(static_cast<uint32_t>(civ3::the_scenario().era_count().get()));
		free_names(eras > 0 ? static_cast<uint32_t>(eras) : 0);
		break;
	}
	case ImprovementArt::by_culture: free_names(ImprovementArt::cultures); break;
	default: break;
	}
	for (const gaddr<gaddr<char>> array : {self.small().get(), self.large().get()})
		if (array) crt::operator_delete(array);
	self.sprite().vtable() = CIV3_VTABLE(sprite_vtable);
	engine::sprite_release(self.sprite());
}

void main_gui_load_art(MainGui self) {
	const Art art;
	civ3::storage_t<TextReader> reader_storage{};
	const TextReader reader = civ3::local_view<TextReader>(reader_storage);
	engine::text_reader_construct(reader);
	const gaddr<char> labels = art.resolve(::civ3::source_literals::str_main_gui_labels.ptr());
	if (art.changed(labels, self.loaded_labels())) {
		for (uint32_t k = 0; k < 26; ++k) self.labels()[k][0] = 0;
		engine::text_reader_init(reader, 0x104);
		const auto section = [&]<size_t N>(gaddr<const char> key, Array<civ3::FixedString<0x104>&, N> output) {
			if (engine::text_reader_open(reader, labels.as<const char>(), key)) return;
			for (uint32_t k = 0; k < N; ++k)
				copy_art_line(output[k], engine::text_reader_read_line(reader));
		};
		section(::source_literals::str_interface_labels.ptr(), self.labels());
		section(::source_literals::str_unit_actions.ptr(), self.unit_actions());
		engine::text_reader_close(reader);
	}
	const auto load = [&](gaddr<const char> name, civ3::FixedString<0x104>& loaded) {
		const gaddr<char> path = art.resolve(name);
		if (!art.changed(path, loaded)) return false;
		art.read(path);
		return true;
	};
	const Array<Sprite, 252> images = self.images();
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
	const gaddr<const char[0x104]> boxes = ::source_literals::interface_box_files.ptr();
	for (uint32_t k = 0; k < 6; ++k) {
		if (!load(boxes.plus(static_cast<int32_t>(k)).as<const char>(), self.loaded_boxes()[k])) continue;
		const int32_t h = art.height(), w = art.width();
		art.cut(images[MainGui::box_images + k], 0, 0, w, h, 0);
		art.release();
	}
	for (const auto& [name, which, first] :
	     {std::tuple{::source_literals::str_next_turn_color.ptr(), 0u, MainGui::next_turn_images},
	      std::tuple{::source_literals::str_next_turn_alpha.ptr(), 1u, MainGui::next_turn_alpha_images}}) {
		if (!load(name, self.loaded_next_turn()[which])) continue;
		const int32_t w = art.width() / 3, h = art.height();
		for (uint32_t k = 0; k < 3; ++k) art.cut(images[first + k], static_cast<int32_t>(k) * w, 0, w, h, 0);
		art.release();
	}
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
	art.read(art.resolve(::source_literals::str_game_end.ptr()));
	art.cut(self.game_end_image(), 0, 0, 0xff, 0x2e, 1);
	art.read(art.resolve(::source_literals::str_console_buttons.ptr()));
	for (uint32_t k = 0; k < 3; ++k)
		art.cut(images[MainGui::console_images + k], 1 + static_cast<int32_t>(k) * 0x10, 1, 0xf, 0xf, 1);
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
	reader.vtable() = CIV3_VTABLE(text_reader_vtable);
	engine::text_reader_base_destruct(reader);
}

gaddr<const char> improvement_art_path(ImprovementArt self, int32_t player, bool large) {
	const civ3::Array<proxy_t<gaddr<char>>, 0> table = civ3::elements((large ? self.large() : self.small()).get());
	const auto at_least_0 = [](int32_t v) { return v < 1 ? 0u : static_cast<uint32_t>(v); };
	uint32_t index = 0;
	switch (self.kind()) {
	case ImprovementArt::single: break;
	case ImprovementArt::by_era:
		index = at_least_0(the_players()[player].era());
		break;
	case ImprovementArt::by_culture: {
		const Player owner = the_players()[player];
		index = at_least_0(the_scenario().civilizations()[owner.race()].culture_group());
		break;
	}
	default: return ::civ3::source_literals::str_none.ptr();
	}
	const gaddr<const char> path = table[index].get();
	return path ? path : ::civ3::source_literals::str_none.ptr();
}

// 0x0054c820
ImprovementArt improvement_art_construct(const ImprovementArt art) {
	engine::sprite_construct(art.sprite());
	art.kind() = -1;
	art.number() = -1;
	art.unknown_08() = -1;
	art.small() = nullptr;
	art.large() = nullptr;
	return art;
}

} // namespace civ3::ui
