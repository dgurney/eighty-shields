// The colonies' labels on the map (civ3/include/civ3/ui/main_screen.h): over
// each colony's tile a framed box of its owner's name and, where the tile has
// a resource, the resource's name, which its owner sees only with the
// resource's tech, and its icon.

#include "civ3/game/biq/resource.h"
#include "civ3/game/id_list.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/tile.h"
#include "civ3/override.h"
#include "civ3/ui/main_screen.h"

CIV3_HAND_WRITTEN(window_shown);
CIV3_HAND_WRITTEN(opengl_init);
CIV3_HAND_WRITTEN(opengl_set_opacity);
CIV3_HAND_WRITTEN(opengl_set_color);
CIV3_HAND_WRITTEN(opengl_set_line_width);
CIV3_HAND_WRITTEN(opengl_draw_line);
CIV3_HAND_WRITTEN(map_tile);
CIV3_HAND_WRITTEN(tile_has_colony);
CIV3_HAND_WRITTEN(text_buffer_check_ptr);
CIV3_HAND_WRITTEN(player_civ_formal_name);
CIV3_HAND_WRITTEN(player_color);
CIV3_HAND_WRITTEN(player_has_tech);
CIV3_HAND_WRITTEN(main_screen_tile_to_point);
CIV3_HAND_WRITTEN(surface_set_font);
CIV3_HAND_WRITTEN(surface_text_width);
CIV3_HAND_WRITTEN(surface_set_style0);
CIV3_HAND_WRITTEN(surface_draw_text_in_rect);
CIV3_HAND_WRITTEN(map_scenario_record);
CIV3_HAND_WRITTEN(map_resource_sprite);
CIV3_HAND_WRITTEN(sprite_draw_shaded_scaled);
CIV3_HAND_WRITTEN(sprite_draw_scaled);

namespace civ3::ui {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t rd(const rc::Cpu& c, uint32_t a) { return static_cast<int32_t>(rc::rd32(c.mem, a)); }

// The label's text label (text_labels' 0xacc) and the colours of its box: the
// frame's text and the resource's band, each in jgl's pixel format (RGB 565
// or 555), and the name's background.
constexpr uint32_t colony_label = 0xacc;
constexpr uint32_t name_back = 0x80000000;
constexpr uint32_t good_record = 0x444f4f47; // "GOOD"

void append(rc::Cpu& c, uint32_t to, uint32_t text) {
	while (rc::rd8(c.mem, to)) ++to;
	for (;; ++text, ++to) {
		const uint8_t b = rc::rd8(c.mem, text);
		rc::wr8(c.mem, to, b);
		if (!b) break;
	}
}

uint32_t length(const rc::Cpu& c, uint32_t text) {
	uint32_t n = 0;
	while (rc::rd8(c.mem, text + n)) ++n;
	return n;
}

} // namespace

void main_screen_draw_colony_labels(rc::Cpu& c, MainScreen self, uint32_t surface) {
	// The frame's texts, rectangles and the callees' outputs where the
	// original has them; its calls go below its 0x290 bytes, those before the
	// loop's two pushes below 0x288.
	constexpr uint32_t outer = 0x288, depth = 0x290;
	const uint32_t owner_text = c.esp - 0x200, good_text = c.esp - 0x100;
	const uint32_t px = c.esp - 0x244, py = c.esp - 0x260, record = c.esp - 0x264;
	const uint32_t name_box = c.esp - 0x230, owner_band = c.esp - 0x210, good_band = c.esp - 0x220, flag_box = c.esp - 0x258;
	if (method_at(c, outer, civ3_window_shown, globals::advisors)) return;
	const uint32_t gl = globals::opengl_renderer;
	method_at(c, outer, civ3_opengl_init, gl, {surface});
	method_at(c, outer, civ3_opengl_set_opacity, gl, {0xff});
	virtual_at(c, outer, rc::rd32(c.mem, globals::jgl), 0xb4);
	method_at(c, outer, civ3_opengl_set_color, gl, {0x80000000});
	method_at(c, outer, civ3_opengl_set_line_width, gl, {1});
	const Map map = the_map(c);
	const auto zoomed = [&] { return static_cast<uint8_t>(virtual_at(c, depth, globals::map, Map::zoomed_slot)) != 0; };
	const auto width = [&] { return zoomed() ? 0x40 : 0x80; };
	const auto height = [&] { return zoomed() ? 0x20 : 0x40; };
	// A tile's height's seven eighths, halved: where the box starts below the
	// tile's top.
	const auto below = [&] { return (height() / 4 * 7) / 2; };
	const auto rgb565 = [&](uint32_t at) { return virtual_at(c, at, rc::rd32(c.mem, globals::jgl), 0xb4) == 1; };
	const auto tile = [&](int32_t i) { return Tile(c, method_at(c, depth, civ3_map_tile, globals::map, {u32(i)})); };
	const auto fill = [&](uint32_t rect, uint32_t color, uint32_t percent) {
		if (const uint32_t jgl = rc::rd32(c.mem, surface + 4)) virtual_at(c, depth, jgl, jgl_surface::tint, {rect, color, percent});
	};
	const auto set_rect = [&](uint32_t rect, int32_t left, int32_t right, int32_t top, int32_t bottom) {
		rc::wr32(c.mem, rect, u32(left));
		rc::wr32(c.mem, rect + 8, u32(right));
		rc::wr32(c.mem, rect + 4, u32(top));
		rc::wr32(c.mem, rect + 0xc, u32(bottom));
	};
	const auto style = [&] {
		const uint32_t color = rgb565(depth) ? 0x8000ffffu : 0x80007fffu;
		method_at(c, depth, civ3_surface_set_style0, surface, {color, 0xffffffff, 2, 2});
	};
	const auto has_tech = [&](int32_t owner, int32_t good) {
		const biq::Resource g = Ptr<biq::Resource>(c.mem, globals::scenario_goods)[u32(good)];
		return static_cast<uint8_t>(method_at(c, depth, civ3_player_has_tech, player(c, u32(owner)).addr, {u32(g.required_tech())})) != 0;
	};
	const IdList buildings(c, globals::colony_list);
	for (int32_t i = 0; i < static_cast<int32_t>(static_cast<uint16_t>(map.tile_count())); ++i) {
		if (!static_cast<uint8_t>(method_at(c, depth, civ3_tile_has_colony, tile(i).addr))) continue;
		bool has_good = false;
		rc::wr8(c.mem, good_text, 0);
		rc::wr8(c.mem, owner_text, 0);
		method_at(c, depth, civ3_surface_set_font, surface, {self.city_font(), 0, 0, 0});
		if (!static_cast<uint8_t>(method_at(c, depth, civ3_tile_has_colony, tile(i).addr))) continue;
		const Tile here = tile(i);
		const int32_t id = static_cast<int16_t>(virtual_at(c, depth, here.addr, Tile::get_building));
		const MapBuilding colony(c, buildings.object(id));
		if (!colony) continue;
		// "Colony, " and its owner's name.
		const uint32_t label = method_at(c, depth, civ3_text_buffer_check_ptr, globals::text_buffer,
		                                 {rc::rd32(c.mem, rc::rd32(c.mem, globals::text_labels) + colony_label)});
		append(c, owner_text, label);
		append(c, owner_text, globals::str_comma_space);
		const int32_t owner = colony.owner();
		append(c, owner_text, method_at(c, depth, civ3_player_civ_formal_name, player(c, u32(owner)).addr));
		// The tile's resource, by its x and y's words as the original
		// indexes the tile, asked again for its name and its index.
		int32_t good = 0;
		const auto resource = [&] {
			const uint32_t i = (static_cast<uint32_t>(static_cast<int32_t>(map.width()) >> 1) * static_cast<uint16_t>(colony.y()) +
			                    static_cast<uint32_t>(static_cast<uint16_t>(colony.x()) >> 1)) & 0xffff;
			return static_cast<int32_t>(virtual_at(c, depth, tile(static_cast<int32_t>(i)).addr, Tile::get_resource));
		};
		if (resource() > -1) {
			has_good = true;
			append(c, good_text, Ptr<biq::Resource>(c.mem, globals::scenario_goods)[u32(resource())].name().addr);
			good = resource();
		}
		method_at(c, depth, civ3_main_screen_tile_to_point, self.addr, {u32(colony.x()), u32(colony.y()), px, py});
		const int32_t top = rd(c, py) + 10;
		rc::wr32(c.mem, py, u32(top));
		const int32_t owner_width = static_cast<int32_t>(method_at(c, depth, civ3_surface_text_width, surface, {owner_text}));
		const int32_t good_width = static_cast<int32_t>(method_at(c, depth, civ3_surface_text_width, surface, {good_text}));
		const int32_t text_width =
			static_cast<int32_t>(method_at(c, depth, civ3_surface_text_width, surface, {good_width > owner_width ? good_text : owner_text}));
		const int32_t half = text_width / 2, x = rd(c, px);
		// The frame: its top, its left and right sides and its bottom, the
		// four asks of the map's zoom before each.
		const auto edge = [&](bool left) { return left ? -half - 0x1c : half + 5; };
		const auto frame = [&](bool left1, int32_t dy1, bool left2, int32_t dy2) {
			const int32_t a = width(), b = height(), e = width(), d = height();
			const int32_t y2 = (d / 4 * 7) / 2 + top + dy2;
			const int32_t x2 = a / 2 + edge(left2) + x;
			const int32_t y1 = (b / 4 * 7) / 2 + top + dy1;
			const int32_t x1 = e / 2 + edge(left1) + x;
			method_at(c, depth, civ3_opengl_draw_line, gl, {u32(x1), u32(y1), u32(x2), u32(y2)});
		};
		frame(true, 0, false, 0);
		frame(true, 0, true, 0x15);
		frame(false, 0, false, 0x15);
		frame(true, 0x15, false, 0x15);
		// The owner's name on its background.
		const auto box = [&](uint32_t rect, int32_t left, int32_t right, int32_t top_by, int32_t bottom_by) {
			const int32_t l = width() / 2 + left + x;
			const int32_t r = width() / 2 + right + x;
			const int32_t t = below() + top + top_by;
			const int32_t bt = below() + top + bottom_by;
			set_rect(rect, l, r, t, bt);
		};
		box(name_box, -half - 4, half + 4, 0, 0xa);
		style();
		rgb565(depth);
		fill(name_box, name_back, 0x32);
		method_at(c, depth, civ3_surface_draw_text_in_rect, surface, {owner_text, name_box, length(c, owner_text)});
		// The bands of the owner's colour and of the resource, its name in the
		// second where its owner has the tech it needs.
		box(owner_band, -half - 4, half + 4, 0xa, 0xb);
		fill(owner_band, method_at(c, depth, civ3_player_color, player(c, u32(owner)).addr), 0x19);
		box(good_band, -half - 4, half + 4, 0xb, 0x15);
		fill(good_band, rgb565(depth) ? 0x80004945u : 0x800024a5u, 0x19);
		style();
		if (has_good && has_tech(owner, good))
			method_at(c, depth, civ3_surface_draw_text_in_rect, surface, {good_text, good_band, length(c, good_text)});
		// The box at the left in the owner's colour, with the resource's icon
		// shaded on the screen and drawn on the surface.
		box(flag_box, -half - 0x1c, -half - 4, 0, 0x15);
		fill(flag_box, method_at(c, depth, civ3_player_color, player(c, u32(owner)).addr), 0x19);
		if (!has_good || !has_tech(owner, good)) continue;
		method_at(c, depth, civ3_map_scenario_record, globals::map, {good_record, u32(good), record});
		if (!rc::rd32(c.mem, record)) continue;
		const int32_t fx = rd(c, flag_box), fy = rd(c, flag_box + 4);
		const uint32_t art = rc::rd32(c.mem, rc::rd32(c.mem, record) + 0x48);
		const uint32_t shaded = method_at(c, depth, civ3_map_resource_sprite, globals::map_grid_object, {art, 1});
		method_at(c, depth, civ3_sprite_draw_shaded_scaled, shaded,
		          {self.addr + Form::surface_at, u32(fx), u32(fy), rc::rd32(c.mem, globals::resource_shade), 1, 1, 2, 0});
		const uint32_t plain = method_at(c, depth, civ3_map_resource_sprite, globals::map_grid_object, {rc::rd32(c.mem, rc::rd32(c.mem, record) + 0x48), 0});
		method_at(c, depth, civ3_sprite_draw_scaled, plain, {surface, u32(rd(c, flag_box)), u32(rd(c, flag_box + 4)), 1, 1, 2, 0});
	}
}

} // namespace civ3::ui

CIV3_ADAPTER(main_screen_draw_colony_labels, civ3::ui::main_screen_draw_colony_labels);
