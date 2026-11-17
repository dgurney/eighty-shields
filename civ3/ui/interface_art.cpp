// The art and texts the interface loads at the start and after a scenario
// loads (civ3/include/civ3/ui/interface_art.h).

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
#include "civ3/override.h"
#include "civ3/ui/art_loader.h"
#include "civ3/ui/control_art.h"
#include "civ3/ui/front_end.h"

CIV3_HAND_WRITTEN(sprite_release);
CIV3_HAND_WRITTEN(surface_construct);
CIV3_HAND_WRITTEN(surface_destruct);
CIV3_HAND_WRITTEN(surface_release);
CIV3_HAND_WRITTEN(surface_set_transparent);
CIV3_HAND_WRITTEN(pcx_read);
CIV3_HAND_WRITTEN(sprite_from_surface);
CIV3_HAND_WRITTEN(sprite_construct);
CIV3_HAND_WRITTEN(shade_tables_make);
CIV3_HAND_WRITTEN(text_reader_construct);
CIV3_HAND_WRITTEN(text_reader_init);
CIV3_HAND_WRITTEN(text_reader_open);
CIV3_HAND_WRITTEN(text_reader_read_line);
CIV3_HAND_WRITTEN(text_reader_close);
CIV3_HAND_WRITTEN(text_reader_base_destruct);
CIV3_HAND_WRITTEN(text_param_string);
CIV3_HAND_WRITTEN(error_message);
CIV3_HAND_WRITTEN(improvement_art_path);
CIV3_HAND_WRITTEN(sprite_copy_surface);
CIV3_RECOMPILED(crt_isdigit);

namespace civ3::ui {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

// The sprite `k` of an array of them at `at`.
uint32_t sprite(uint32_t at, uint32_t k) { return at + Sprite::size * k; }

// temp_str made `text`, which the original builds there with the
// compiler's inlined strcats of its literals.
uint32_t temp(rc::Cpu& c, std::string_view text) {
	civ3::guest_copy(c, globals::temp_str, text.data(), text.size());
	rc::wr8(c.mem, globals::temp_str + static_cast<uint32_t>(text.size()), 0);
	return globals::temp_str;
}

// The map renderer's slot that loads its images (map_renderer_load_images),
// of the map's renderer at globals::map_renderer.
constexpr uint32_t map_renderer_load_images_slot = 0x120;

// lstrcpynA's: at most n - 1 bytes, and a NUL after them.
void lstrcpyn(rc::Cpu& c, uint32_t to, uint32_t from, uint32_t n) {
	uint32_t k = 0;
	for (; k + 1 < n; ++k) {
		const uint8_t b = rc::rd8(c.mem, from + k);
		if (!b) break;
		rc::wr8(c.mem, to + k, b);
	}
	rc::wr8(c.mem, to + k, 0);
}

// The culture groups' names in the cities' file names, by the group.
constexpr std::string_view culture_groups[5] = {"AMER", "EURO", "ROMAN", "MIDEAST", "ASIAN"};

} // namespace

void startup_load_art(rc::Cpu& c) {
	direct<title_load_art>(c);
	if (const uint32_t tables = rc::rd32(c.mem, globals::explosion_shade_tables))
		direct<crt::operator_delete>(c, gaddr<void>(tables));
	rc::wr32(c.mem, globals::explosion_shade_tables, 0);
	const uint32_t path = direct<paths::scenario_resolve>(c, the_scenario(c),
	                                                       gaddr<const char>(globals::str_explosion_palette), true)
	                          .addr;
	call(c, civ3_shade_tables_make, {globals::explosion_shade_tables, path});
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
	direct<improvement_art_load>(c, gaddr<const char>(0));
	call_virtual(c, globals::map_renderer, map_renderer_load_images_slot);
	direct<units_load_art>(c);
}

void cities_load_art(rc::Cpu& c) {
	const Art art(c, 0x2e8, 0x2c4);
	for (uint32_t group = 0; group < 5; ++group) {
		// Its cities, by size across and by era down, each a third of the
		// picture's width and a quarter of its height.
		std::string name = "Art\\Cities\\r";
		name += culture_groups[group];
		name += ".pcx";
		uint32_t path = art.resolve(temp(c, name));
		if (art.changed(path, globals::loaded_city_art)) {
			art.read(path);
			const int32_t w = art.width() / 3, h = art.height() / 4;
			for (int32_t era = 0; era < 4; ++era)
				for (int32_t size = 0; size < 3; ++size)
					art.cut(sprite(globals::city_sprites, (u32(size) * 4 + u32(era)) * 5 + group), size * w, era * h, w, h,
					        1);
		}
		// Its walls by era down, each a quarter of the picture's height and
		// the whole width, which it asks for each.
		name = "Art\\Cities\\";
		name += culture_groups[group];
		name += "WALL.pcx";
		path = art.resolve(temp(c, name));
		if (art.changed(path, globals::loaded_city_walls)) {
			art.read(path);
			const int32_t h = art.height() / 4;
			for (int32_t era = 0; era < 4; ++era)
				art.cut(sprite(globals::city_wall_sprites, u32(era) * 5 + group), 0, era * h, art.width(), h, 1);
		}
	}
	// A destroyed city's three, side by side.
	const uint32_t path = art.resolve(globals::str_city_destroyed);
	if (art.changed(path, globals::loaded_city_destroyed)) {
		art.read(path);
		const int32_t h = art.height(), w = art.width() / 3;
		for (uint32_t k = 0; k < 3; ++k) art.cut(sprite(globals::destroyed_city_sprites, k), static_cast<int32_t>(k) * w, 0, w, h, 1);
	}
}

void units_load_art(rc::Cpu& c) {
	const Art art(c, 0x2d4, 0x2c4);
	if (const uint32_t icons = rc::rd32(c.mem, globals::unit_icons)) {
		// The array's deleting destructor, slot 0 of its first sprite's.
		virtual_at(c, 0x2d4, icons, 0, {3});
		rc::wr32(c.mem, globals::unit_icons, 0);
	}
	if (the_scenario(c).unit_type_count()) {
		// The icons in rows of the picture's width, 33 pixels apart, each
		// 32 square inside its frame.
		art.read(art.resolve(globals::str_units_32));
		art.transparent();
		const int32_t across = art.width() / 0x21, down = art.height() / 0x21;
		if (across && down) {
			const int32_t n = down * across;
			// operator new's block (of the count and the sprites) is never
			// null where the game runs on: the cuts write through it unchecked.
			const uint32_t block = direct_at<crt::operator_new>(c, 0x2d8, u32(n) * Sprite::size + 4).addr;
			uint32_t icons = 0;
			if (block) {
				icons = block + 4;
				rc::wr32(c.mem, block, u32(n));
				direct_at<crt::eh_vector_constructor_iterator>(c, 0x2d8, gaddr<void>(icons), Sprite::size, n,
				                                               entries::sprite_construct, entries::sprite_destruct);
			}
			rc::wr32(c.mem, globals::unit_icons, icons);
			for (int32_t k = 0; k < n; ++k)
				art.cut(rc::rd32(c.mem, globals::unit_icons) + u32(k) * Sprite::size, k % across * 0x21 + 1,
				        k / across * 0x21 + 1, 0x20, 0x20, 0);
		}
		art.release();
	}
	// Six pictures in a row, 78 pixels apart, of each.
	for (const auto& [name, sprites] : {std::pair{globals::str_planes, globals::plane_sprites},
	                                   std::pair{globals::str_small_planes, globals::small_plane_sprites}}) {
		art.read(art.resolve(name));
		for (uint32_t k = 0; k < 6; ++k) art.cut(sprite(sprites, k), static_cast<int32_t>(k) * 0x4e + 1, 1, 0x4d, 0x47, 1);
		art.release();
	}
}

void domestic_load_aux_icon(rc::Cpu& c) {
	const Art art(c, 0x2c8, 0x2c4);
	const uint32_t path = art.resolve(globals::str_domestic_icons_aux);
	if (!art.changed(path, globals::loaded_domestic_aux_icon)) return;
	art.read(path);
	art.cut(globals::domestic_gold_icon, 0, 0, 0x13, 0x22, 1);
	art.release();
}

void foreign_advisor_load_art(rc::Cpu& c) {
	const Art art(c, 0x2c8, 0x2c4);
	uint32_t path = art.resolve(globals::str_foreign_tabs);
	if (art.changed(path, globals::loaded_foreign_tabs)) {
		// Three tabs side by side, of which the third is the deals'.
		art.read(path);
		art.transparent();
		art.cut(globals::foreign_tab_sprite, 0, 0, 0xe0, 0xed, 1);
		art.cut(globals::foreign_trade_tab_sprite, 0xe0, 0, 0xe0, 0xed, 1);
		art.cut(globals::foreign_deals_sprite, 0x1c0, 0, 0xe0, 0xed, 1);
		art.release();
	}
	path = art.resolve(globals::str_more_civs_button);
	if (art.changed(path, globals::loaded_more_civs_button)) {
		// The button's three states, one below another.
		art.read(path);
		for (uint32_t k = 0; k < 3; ++k)
			art.cut(sprite(globals::advisor_button_sprites, k), 2, 3 + static_cast<int32_t>(k) * 0x3c, 0x94, 0x1a, 1);
		art.release();
	}
}

void cities_load_icons(rc::Cpu& c) {
	const Art art(c, 0x2c8, 0x2c4);
	const uint32_t path = art.resolve(rc::rd32(c.mem, globals::city_icons_file));
	if (!art.changed(path, globals::loaded_city_icons)) return;
	art.read(path);
	for (uint32_t k = 0; k < 3; ++k) art.cut(sprite(globals::city_icon_sprites, k), 1 + static_cast<int32_t>(k) * 0x13, 1, 0x12, 0x12, 1);
	art.release();
}

void movement_leds_load(rc::Cpu& c) {
	const Art art(c, 0x2c8, 0x2c4);
	const uint32_t path = art.resolve(globals::str_movement_leds);
	if (!art.changed(path, globals::loaded_movement_leds)) return;
	if (!art.read(path))
		for (uint32_t k = 0; k < 3; ++k) art.cut(sprite(globals::movement_led_sprites, k), 1 + static_cast<int32_t>(k) * 0xe, 1, 6, 6, 1);
	art.release();
}

void improvement_art_load(rc::Cpu& c, gaddr<const char> file) {
	// The text reader and a surface that nothing reads into, where the
	// original's frame has them; the calls go below them.
	constexpr uint32_t depth = 0x4fc;
	const uint32_t reader = c.esp - 0x4e0, surface = c.esp - 0x2c4;
	method_at(c, depth, civ3_text_reader_construct, reader);
	method_at(c, depth, civ3_surface_construct, surface);
	method_at(c, depth, civ3_text_reader_init, reader, {0x400});
	const uint32_t name = file.addr ? file.addr : globals::str_pedia_icons;
	if (const uint32_t old = rc::rd32(c.mem, globals::improvement_art)) {
		direct_at<crt::eh_vector_destructor_iterator>(c, depth, gaddr<void>(old), ImprovementArt::size,
		                                              static_cast<int32_t>(rc::rd32(c.mem, old - 4)),
		                                              entries::improvement_art_destruct);
		direct_at<crt::operator_delete>(c, depth, gaddr<void>(old - 4));
		rc::wr32(c.mem, globals::improvement_art, 0);
	}
	const Scenario scenario = the_scenario(c);
	if (const int32_t n = scenario.building_count()) {
		// Never null where the game runs on: the records' set-up writes
		// through it unchecked.
		const uint32_t block = direct_at<crt::operator_new>(c, depth, u32(n) * ImprovementArt::size + 4).addr;
		uint32_t records = 0;
		if (block) {
			records = block + 4;
			rc::wr32(c.mem, block, u32(n));
			direct_at<crt::eh_vector_constructor_iterator>(c, depth, gaddr<void>(records), ImprovementArt::size, n,
			                                               entries::improvement_art_construct,
			                                               entries::improvement_art_destruct);
		}
		rc::wr32(c.mem, globals::improvement_art, records);
	}
	const auto line = [&] { return method_at(c, depth, civ3_text_reader_read_line, reader); };
	const auto record = [&](int32_t k) { return ImprovementArt(c, rc::rd32(c.mem, globals::improvement_art) + u32(k) * ImprovementArt::size); };
	// A record of `kind` set up for building `k`, its number the line's
	// where it starts with a digit (then the next line read); the line after.
	const auto init = [&](int32_t kind, int32_t k, uint32_t at) {
		if (call_at(c, depth, civ3_crt_isdigit, {u32(static_cast<int8_t>(rc::rd8(c.mem, at)))})) {
			direct_at<improvement_art_init>(c, depth, record(k), kind, crt::read_decimal(c, at));
			return line();
		}
		direct_at<improvement_art_init>(c, depth, record(k), kind, k);
		return at;
	};
	// A picture's path in its array, a copy of the line in operator new's
	// block (whose failure the copy writes through), none for a line that
	// starts with '#' or is empty.
	const auto keep = [&](uint32_t names, uint32_t i, uint32_t at) {
		const uint8_t first = rc::rd8(c.mem, at);
		const uint32_t text = first == '#' || !first ? globals::str_none : at;
		const uint32_t copy = direct_at<crt::operator_new>(c, depth, u32(std::strlen(ptr(c, text))) + 1).addr;
		rc::wr32(c.mem, names + 4 * i, copy);
		copy_str(c, rc::rd32(c.mem, names + 4 * i), text);
	};
	// The large pictures' paths, then the small ones', `n` of each.
	const auto names = [&](int32_t k, uint32_t first, int32_t n) {
		uint32_t at = first;
		for (int32_t i = 0; i < n; ++i) {
			if (i > 0) at = line();
			keep(record(k).large().get(), u32(i), at);
		}
		for (int32_t i = 0; i < n; ++i) keep(record(k).small().get(), u32(i), line());
	};
	for (int32_t k = 0; k < scenario.building_count(); ++k) {
		std::string key = "ICON_";
		key += ptr(c, scenario.buildings()[u32(k)].civilopedia().addr);
		const uint32_t entry = temp(c, key);
		const uint32_t path = direct_at<paths::scenario_resolve>(c, depth, scenario, gaddr<const char>(name), true).addr;
		if (method_at(c, depth, civ3_text_reader_open, reader, {path, entry})) {
			const uint32_t list = direct_at<paths::scenario_resolve>(c, depth, scenario,
			                                                         gaddr<const char>(globals::str_pedia_icons), true)
			                          .addr;
			call_at(c, depth, civ3_text_param_string, {0, list, ~0u, ~0u});
			call_at(c, depth, civ3_text_param_string, {1, globals::temp_str, ~0u, ~0u});
			call_at(c, depth, civ3_error_message, {globals::str_pedia_icons_missing_entry, 1});
			direct_at<improvement_art_init>(c, depth, record(k), ImprovementArt::single, k);
			continue;
		}
		const std::string_view kind = ptr(c, line());
		// The records' set-up has just given each its kind, so that each name
		// fits its array: the original's test of the kind and the index
		// against the arrays' sizes always passes.
		if (kind == "SINGLE") {
			names(k, init(ImprovementArt::single, k, line()), 1);
			record(k).unknown_08() = 0;
		} else if (kind == "ERA") {
			const uint32_t first = init(ImprovementArt::by_era, k, line());
			names(k, first, scenario.era_count());
		} else if (kind == "CULTURE") {
			names(k, init(ImprovementArt::by_culture, k, line()), static_cast<int32_t>(ImprovementArt::cultures));
		}
	}
	method_at(c, depth, civ3_text_reader_close, reader);
	// The surface goes first, then the reader, its vtable its base's.
	method_at(c, depth, civ3_surface_destruct, surface);
	rc::wr32(c.mem, reader, globals::text_reader_vtable);
	method_at(c, depth, civ3_text_reader_base_destruct, reader);
}

Sprite improvement_art_load_icon(rc::Cpu& c, ImprovementArt self, int32_t player, bool large) {
	constexpr uint32_t depth = 0x2c8;
	const uint32_t surface = c.esp - 0x2c4;
	method_at(c, depth, civ3_surface_construct, surface);
	const uint32_t path = method_at(c, depth, civ3_improvement_art_path, self.addr, {u32(player), large ? 1u : 0u});
	const gaddr<char> file = direct_at<paths::scenario_resolve>(c, depth, the_scenario(c), gaddr<const char>(path), true);
	method_at(c, depth, civ3_pcx_read, surface, {file.addr, 0, 0, 0x100, 1});
	const uint32_t size = large ? 0x80 : 0x20;
	const Sprite sprite = self.sprite();
	method_at(c, depth, civ3_sprite_copy_surface, sprite.addr, {surface, 0, 0, size, size, 1, 1});
	method_at(c, depth, civ3_surface_destruct, surface);
	return sprite;
}

void improvement_art_init(rc::Cpu& c, ImprovementArt self, int32_t kind, int32_t number) {
	self.kind() = kind;
	self.number() = number;
	self.unknown_08() = -1;
	// The names' arrays, the small pictures' first, both nulls; operator
	// new's blocks are never null where the game runs on, as they are
	// written through unchecked.
	const auto make = [&](uint32_t small_size, uint32_t large_size) {
		self.small().set(direct<crt::operator_new>(c, small_size).addr);
		self.large().set(direct<crt::operator_new>(c, large_size).addr);
	};
	const auto clear = [&](uint32_t i) {
		self.small()[i] = nullptr;
		self.large()[i] = nullptr;
	};
	switch (kind) {
	case ImprovementArt::single:
		make(4, 4);
		clear(0);
		break;
	case ImprovementArt::by_era: {
		const Scenario scenario = the_scenario(c);
		if (const int32_t n = scenario.era_count()) make(u32(n) * 4, u32(scenario.era_count()) << 2);
		for (int32_t i = 0; i < scenario.era_count(); ++i) clear(u32(i));
		break;
	}
	case ImprovementArt::by_culture:
		make(4 * ImprovementArt::cultures, 4 * ImprovementArt::cultures);
		for (uint32_t i = 0; i < ImprovementArt::cultures; ++i) clear(i);
		break;
	default:
		break;
	}
}

void improvement_art_destruct(rc::Cpu& c, ImprovementArt self) {
	const auto free_names = [&](uint32_t n) {
		for (uint32_t k = 0; k < n; ++k)
			for (const uint32_t array : {self.small().get(), self.large().get()})
				if (const uint32_t name = rc::rd32(c.mem, array + 4 * k)) direct<crt::operator_delete>(c, gaddr<void>(name));
	};
	switch (self.kind()) {
	case ImprovementArt::single: free_names(1); break;
	case ImprovementArt::by_era: {
		const int32_t eras = static_cast<int32_t>(rc::rd32(c.mem, globals::scenario_era_count));
		free_names(eras > 0 ? static_cast<uint32_t>(eras) : 0);
		break;
	}
	case ImprovementArt::by_culture: free_names(ImprovementArt::cultures); break;
	default: break;
	}
	for (const uint32_t array : {self.small().get(), self.large().get()})
		if (array) direct<crt::operator_delete>(c, gaddr<void>(array));
	self.sprite().vtable() = globals::sprite_vtable;
	call_method(c, civ3_sprite_release, self.sprite().addr);
}

void main_gui_load_art(rc::Cpu& c, MainGui self) {
	// The pictures' surface and the text reader, where the original's frame
	// has them; the calls go below them.
	constexpr uint32_t depth = 0x4fc;
	const Art art(c, depth, 0x4e0);
	const uint32_t reader = c.esp - 0x228;
	method_at(c, depth, civ3_text_reader_construct, reader);
	// The labels, cleared first so that a section not found leaves them
	// empty, and the commands' texts: lstrcpynA's copies of a line each, at
	// most 0x103 bytes.
	const uint32_t labels = art.resolve(globals::str_main_gui_labels);
	if (art.changed(labels, self.loaded_labels().addr)) {
		for (uint32_t k = 0; k < 26; ++k) rc::wr8(c.mem, self.labels()[k].addr, 0);
		method_at(c, depth, civ3_text_reader_init, reader, {0x104});
		const auto section = [&](uint32_t key, uint32_t to, uint32_t n) {
			if (method_at(c, depth, civ3_text_reader_open, reader, {labels, key})) return;
			for (uint32_t k = 0; k < n; ++k)
				lstrcpyn(c, to + k * 0x104, method_at(c, depth, civ3_text_reader_read_line, reader), 0x104);
		};
		section(globals::str_interface_labels, self.labels()[0].addr, 26);
		section(globals::str_unit_actions, self.unit_actions()[0].addr, 59);
		method_at(c, depth, civ3_text_reader_close, reader);
	}
	// A picture read where the scenario resolves it to another path than
	// the one kept at `loaded`.
	const auto load = [&](uint32_t name, uint32_t loaded) {
		const uint32_t path = art.resolve(name);
		if (!art.changed(path, loaded)) return false;
		art.read(path);
		return true;
	};
	const auto image = [&](uint32_t k) { return self.image(k); };
	// The menu's buttons, three rows of three, and their alpha.
	if (load(globals::str_menu_buttons, self.loaded_menu_buttons()[0].addr)) {
		for (uint32_t row = 0; row < 3; ++row) {
			const int32_t y = 1 + static_cast<int32_t>(row) * 0x3c;
			art.cut(image(MainGui::menu_first_images + row), 1, y, 0x24, 0x1e, 0);
			art.cut(image(MainGui::menu_second_images + row), 0x25, y, 0x24, 0x1e, 0);
			art.cut(image(MainGui::menu_third_images + row), 0x4a, y, 0x22, 0x1e, 0);
		}
		art.release();
	}
	if (load(globals::str_menu_buttons_alpha, self.loaded_menu_buttons()[1].addr)) {
		art.cut(image(MainGui::menu_alpha_images), 1, 1, 0x24, 0x1e, 0);
		art.cut(image(MainGui::menu_alpha_images + 1), 0x25, 1, 0x24, 0x1e, 0);
		art.cut(image(MainGui::menu_alpha_images + 2), 0x4a, 1, 0x22, 0x1e, 0);
		art.release();
	}
	// The six boxes, each whole, its height asked first.
	for (uint32_t k = 0; k < 6; ++k) {
		if (!load(globals::interface_box_files + k * 0x104, self.loaded_boxes()[k].addr)) continue;
		const int32_t h = art.height(), w = art.width();
		art.cut(image(MainGui::box_images + k), 0, 0, w, h, 0);
		art.release();
	}
	// The next turn's three states and their alpha, side by side.
	for (const auto& [name, which, first] :
	     {std::tuple{globals::str_next_turn_color, 0u, MainGui::next_turn_images},
	      std::tuple{globals::str_next_turn_alpha, 1u, MainGui::next_turn_alpha_images}}) {
		if (!load(name, self.loaded_next_turn()[which].addr)) continue;
		const int32_t w = art.width() / 3, h = art.height();
		for (uint32_t k = 0; k < 3; ++k) art.cut(image(first + k), static_cast<int32_t>(k) * w, 0, w, h, 0);
		art.release();
	}
	// The commands' buttons, eight across and ten rows down, normal, under
	// the mouse and highlighted.
	for (const auto& [name, which, first] :
	     {std::tuple{globals::str_norm_buttons, 0u, MainGui::command_images},
	      std::tuple{globals::str_rollover_buttons, 2u, MainGui::command_images + MainGui::command_row},
	      std::tuple{globals::str_highlighted_buttons, 3u, MainGui::command_images + 2 * MainGui::command_row}}) {
		if (!load(name, self.loaded_buttons()[which].addr)) continue;
		const int32_t w = art.width() / 8, h = art.height() / 10;
		for (uint32_t k = 0; k < MainGui::command_row; ++k)
			art.cut(image(first + k), static_cast<int32_t>(k % 8) * w, static_cast<int32_t>(k / 8) * h, w, h, 0);
		art.release();
	}
	if (load(globals::str_button_alpha, self.loaded_buttons()[1].addr)) {
		const int32_t w = art.width() / 8, h = art.height() / 10;
		art.cut(image(MainGui::alpha_image), 0, 0, w, h, 0);
		art.release();
	}
	if (load(globals::str_art_global_warming, self.loaded_global_warming().addr)) {
		for (uint32_t k = 0; k < 3; ++k)
			art.cut(image(MainGui::global_warming_images + k), 1 + static_cast<int32_t>(k) * 0x25, 1, 0x24, 0x24, 1);
		art.release();
	}
	// The game's end's and the console's buttons, read every time and the
	// surface not released after them.
	art.read(art.resolve(globals::str_game_end));
	art.cut(self.game_end_image().addr, 0, 0, 0xff, 0x2e, 1);
	art.read(art.resolve(globals::str_console_buttons));
	for (uint32_t k = 0; k < 3; ++k)
		art.cut(image(MainGui::console_images + k), 1 + static_cast<int32_t>(k) * 0x10, 1, 0xf, 0xf, 1);
	// The x_cycle buttons' four pictures (normal, rollover, select, alpha),
	// each cut into its eight parts, a sprite of each picture in each part's
	// four.
	constexpr uint32_t cycle_files[4] = {globals::str_cycle_normal, globals::str_cycle_rollover, globals::str_cycle_select,
	                                     globals::str_cycle_alpha};
	for (uint32_t k = 0; k < 4; ++k) {
		if (!load(cycle_files[k], self.loaded_cycle_buttons()[k].addr)) continue;
		const auto part = [&](uint32_t n) { return image(MainGui::cycle_images + 4 * n + k); };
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
	const auto list = [&](uint32_t k) { return image(MainGui::player_list_images + k); };
	if (load(globals::str_player_list_parts, self.loaded_player_list_parts().addr)) {
		art.cut(list(0), 1, 1, 0x1d1, 0x18, 1);
		art.cut(list(1), 0x56, 0x2d, 0x1b, 0xc, 1);
		art.cut(list(2), 0xcd, 0x2d, 0x12, 0x10, 1);
		art.cut(self.player_list_divider().addr, 0x9b, 0x2d, 1, 0x10, 1);
		art.cut(list(6), 1, 0x32, 0x28, 0x1e, 1);
		art.cut(list(3), 0x2b, 0x32, 0x28, 0x1e, 1);
		art.release();
	}
	if (load(globals::str_player_list_bar, self.loaded_player_list_bar().addr)) {
		art.cut(list(11), 0, 1, 0x111, 0x18, 1);
		art.release();
	}
	for (const auto& [name, which, left, right, flag] :
	     {std::tuple{globals::str_player_list_arrow_alpha, 0u, 10u, 9u, 0u},
	      std::tuple{globals::str_player_list_arrows_rollover, 1u, 7u, 4u, 1u},
	      std::tuple{globals::str_player_list_arrows_select, 2u, 8u, 5u, 1u}}) {
		if (!load(name, self.loaded_player_list_arrows()[which].addr)) continue;
		art.cut(list(left), 1, 0x32, 0x28, 0x1e, flag);
		art.cut(list(right), 0x2b, 0x32, 0x28, 0x1e, flag);
		art.release();
	}
	// The reader goes first, its vtable its base's, then the surface.
	rc::wr32(c.mem, reader, globals::text_reader_vtable);
	method_at(c, depth, civ3_text_reader_base_destruct, reader);
}

// The path of an improvement's picture for `player`, its large one with
// `large`: a single record's one, a by_era record's of the player's era, a
// by_culture record's of its civilization's culture group (each 0 where it
// is not positive); the empty text for none, or for a record of no kind.
uint32_t improvement_art_path(rc::Cpu& c, ImprovementArt self, int32_t player, bool large) {
	constexpr uint32_t player_size = 0x20e4;
	const uint32_t table = rc::rd32(c.mem, self.addr + (large ? offsetof(ImprovementArtLayout, large) : offsetof(ImprovementArtLayout, small)));
	const auto at_least_0 = [](int32_t v) { return v < 1 ? 0u : static_cast<uint32_t>(v); };
	uint32_t index = 0;
	switch (self.kind()) {
	case ImprovementArt::single: break;
	case ImprovementArt::by_era:
		index = at_least_0(static_cast<int32_t>(rc::rd32(c.mem, globals::players_era + player_size * static_cast<uint32_t>(player))));
		break;
	case ImprovementArt::by_culture: {
		const uint32_t race = rc::rd32(c.mem, globals::players_race + player_size * static_cast<uint32_t>(player));
		index = at_least_0(static_cast<int32_t>(
			rc::rd32(c.mem, rc::rd32(c.mem, globals::scenario_civilizations) + offsetof(biq::CivilizationLayout, culture_group) +
			                    static_cast<uint32_t>(sizeof(biq::CivilizationLayout)) * race)));
		break;
	}
	default: return globals::str_none;
	}
	const uint32_t path = rc::rd32(c.mem, table + 4 * index);
	return path ? path : globals::str_none;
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
CIV3_THISCALL(improvement_art_construct, 0) {
	const civ3::ImprovementArt art(c, c.ecx);
	civ3::call_method(c, civ3_sprite_construct, art.sprite().addr);
	art.kind() = -1;
	art.number() = -1;
	art.unknown_08() = -1;
	art.small() = nullptr;
	art.large() = nullptr;
	return art.addr;
}
