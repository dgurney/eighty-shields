// The colonies' labels on the map (civ3/include/civ3/ui/main_screen.h): over
// each colony's tile a framed box of its owner's name and, where the tile has
// a resource, the resource's name, which its owner sees only with the
// resource's tech, and its icon.

#include "civ3/guest/bytes.h"
#include "civ3/guest/frame.h"
#include "civ3/engine/native/text_flow.h"
#include "civ3/engine/native/text_markup.h"
#include "civ3/ui/advisors_form.h"
#include "civ3/engine/native/drawing.h"
#include "civ3/engine/native/lines.h"
#include "civ3/engine/native/sprites.h"
#include "civ3/engine/native/text_fields.h"
#include "civ3/ui/controls.h"
#include "civ3/engine/files.h"
#include "civ3/game/labels.h"
#include "civ3/game/scenario.h"
#include "civ3/game/map_slots.h"
#include "civ3/ui/map_renderer.h"
#include "civ3/source_literals.h"
#include "civ3/game/biq/resource.h"
#include "civ3/game/id_list.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/tile.h"
#include "civ3/guest/override.h"
#include "civ3/ui/main_screen.h"


namespace civ3::ui {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
CIV3_GLOBAL(colony_line_renderer, opengl_renderer, LineRenderer);
CIV3_GLOBAL(colony_resource_shade, resource_shade, gaddr<const uint16_t>);

// The label's text label (text_labels' 0xacc) and the colours of its box: the
// frame's text and the resource's band, RGB555's, and the name's background.
// The original asks jgl's IsRGB565 (slot 0xb4) for each colour, even black,
// which answers 0 (jgl/include/jgl/surface.h, SurfaceFormat).
constexpr uint32_t colony_label = 0xacc;
constexpr uint32_t name_back = 0x80000000;
constexpr uint32_t good_record = 0x444f4f47; // "GOOD"

} // namespace

void main_screen_draw_colony_labels(rc::Cpu& c, MainScreen self, Surface surface) {
	// The frame's texts, rectangles and the callees' outputs where the
	// original has them; its calls go below its 0x290 bytes, those before the
	// loop's two pushes below 0x288.
	constexpr uint32_t outer = 0x288, depth = 0x290;

	civ3::storage_t<char[0x100]> owner_text_storage{};
	const Bytes owner_text = civ3::bytes_of(civ3::local_view<char[0x100]>(owner_text_storage));
	civ3::storage_t<char[0x100]> good_text_storage{};
	const Bytes good_text = civ3::bytes_of(civ3::local_view<char[0x100]>(good_text_storage));
	civ3::storage_t<int32_t> px_storage{};
	const Local<int32_t> px = civ3::local_view<int32_t>(px_storage);
	civ3::storage_t<int32_t> py_storage{};
	Local<int32_t> py = civ3::local_view<int32_t>(py_storage);
	civ3::storage_t<gaddr<biq::Resource>> record_storage{};
	const Ptr<biq::Resource> record = civ3::local_view<gaddr<biq::Resource>>(record_storage);
	civ3::storage_t<Clip> owner_band_storage{};
	civ3::storage_t<Clip> name_box_storage{};
	const Clip name_box = civ3::local_view<Clip>(name_box_storage), owner_band = civ3::local_view<Clip>(owner_band_storage);
	civ3::storage_t<Clip> flag_box_storage{};
	civ3::storage_t<Clip> good_band_storage{};
	const Clip good_band = civ3::local_view<Clip>(good_band_storage), flag_box = civ3::local_view<Clip>(flag_box_storage);
	if (civ3::direct_at<civ3::engine::window_shown>(c, outer, civ3::the_advisors(c).as<civ3::Window>())) return;
	const LineRenderer gl = colony_line_renderer(c);
	const Surface dest = surface;
	civ3::direct_at<civ3::engine::opengl_init>(c, outer, gl, dest);
	civ3::direct_at<civ3::engine::opengl_set_opacity>(c, outer, gl, 0xff);
	civ3::direct_at<civ3::engine::opengl_set_color>(c, outer, gl, 0x80000000);
	civ3::direct_at<civ3::engine::opengl_set_line_width>(c, outer, gl, 1);
	const Map map = the_map(c);
	// The map's zoom (its slot 0x28), which the original asks anew for each
	// operand of the frame's and the boxes' sums; the getter only reads it,
	// so the rewrite asks it once a label.
	const auto zoomed = [&] { return static_cast<uint8_t>(map.zoomed_at(c, depth)) != 0; };
	const auto tile = [&](int32_t i) { return civ3::direct_at<civ3::map::tile>(c, depth,
		map, i); };
	const auto fill = [&](Clip rect, uint32_t color, int32_t percent) {
		const JglSurface jgl(c, dest.jgl_surface().get());
		if (jgl) jgl.tint_at(c, depth, rect, static_cast<int32_t>(color), percent);
	};
	const auto style = [&] {
		civ3::direct_at<civ3::engine::surface_set_style0>(c, depth, dest, 0x80007fffu,
			0xffffffff, 2, 2);
	};
	const auto has_tech = [&](int32_t owner, int32_t good) {
		const biq::Resource g = civ3::the_scenario(c).resources()[u32(good)];
		return static_cast<uint8_t>(civ3::direct_at<civ3::players::has_tech>(c, depth,
			player(c, u32(owner)), g.required_tech())) != 0;
	};
	const IdList buildings = colonies(c);
	for (int32_t i = 0; i < static_cast<int32_t>(static_cast<uint16_t>(map.tile_count())); ++i) {
		if (!civ3::direct_at<civ3::tile::has_colony>(c, depth, tile(i))) continue;
		bool has_good = false;
		good_text.at<int8_t>(0) = 0;
		owner_text.at<int8_t>(0) = 0;
		civ3::direct_at<civ3::engine::surface_set_font>(c, depth, dest,
			civ3::DrawingFont(c, self.city_font()), civ3::DrawingFont::none(c), civ3::DrawingFont::none(c),
			civ3::DrawingFont::none(c));
		if (!civ3::direct_at<civ3::tile::has_colony>(c, depth, tile(i))) continue;
		const Tile here = tile(i);
		const int32_t id = static_cast<int16_t>(here.get_building_at(c, depth));
		const MapBuilding colony(c, buildings.object(id).as<MapBuilding>());
		if (!colony) continue;
		// "Colony, " and its owner's name.
		const gaddr<const char> label = text_labels(c)[colony_label / sizeof(uint32_t)].get();
		owner_text.strcat(Bytes(c, direct_at<engine::text_buffer_check_ptr>(c, depth, the_text_buffer(c), label)));
		owner_text.strcat(Bytes(c, ::civ3::source_literals::str_comma_space.ptr()));
		const int32_t owner = colony.owner();
		owner_text.strcat(Bytes(c, direct_at<players::civ_formal_name>(c, depth, player(c, u32(owner)))));
		// The tile's resource, by its x and y's words as the original
		// indexes the tile, asked again for its name and its index.
		int32_t good = 0;
		const auto resource = [&] {
			const uint32_t i = (static_cast<uint32_t>(static_cast<int32_t>(map.width()) >> 1) * static_cast<uint16_t>(colony.y()) +
			                    static_cast<uint32_t>(static_cast<uint16_t>(colony.x()) >> 1)) & 0xffff;
			return static_cast<int32_t>(tile(static_cast<int32_t>(i)).get_resource_at(c, depth));
		};
		if (resource() > -1) {
			has_good = true;
			good_text.strcat(civ3::bytes_of(the_scenario(c).resources()[u32(resource())].name()));
			good = resource();
		}
		civ3::direct_at<civ3::ui::main_screen_tile_to_point>(c, depth, self, colony.x(),
			colony.y(), px.ptr(), py.ptr());
		const int32_t top = py.get() + 10;
		py = top;
		const auto width_of = [&](const Bytes& text) {
			return static_cast<int32_t>(direct_at<engine::surface_text_width>(c, depth, dest, text.ptr<const char>()));
		};
		const int32_t owner_width = width_of(owner_text);
		const int32_t good_width = width_of(good_text);
		const int32_t half = width_of(good_width > owner_width ? good_text : owner_text) / 2;
		const int32_t x = px.get();
		// The tile's size, and where the box starts below its top: its
		// height's seven eighths, halved.
		const bool zoom = zoomed();
		const int32_t width = zoom ? 0x40 : 0x80, below = ((zoom ? 0x20 : 0x40) / 4 * 7) / 2;
		// The frame: its top, its left and right sides and its bottom.
		const auto edge = [&](bool left) { return left ? -half - 0x1c : half + 5; };
		const auto frame = [&](bool left1, int32_t dy1, bool left2, int32_t dy2) {
			const int32_t y2 = below + top + dy2, x2 = width / 2 + edge(left2) + x;
			const int32_t y1 = below + top + dy1, x1 = width / 2 + edge(left1) + x;
			civ3::direct_at<civ3::engine::opengl_draw_line>(c, depth, gl, x1, y1, x2, y2);
		};
		frame(true, 0, false, 0);
		frame(true, 0, true, 0x15);
		frame(false, 0, false, 0x15);
		frame(true, 0x15, false, 0x15);
		// The owner's name on its background.
		const auto box = [&](Clip rect, int32_t left, int32_t right, int32_t top_by, int32_t bottom_by) {
			const int32_t l = width / 2 + left + x;
			const int32_t r = width / 2 + right + x;
			const int32_t t = below + top + top_by;
			const int32_t bt = below + top + bottom_by;
			rect.left() = l;
			rect.right() = r;
			rect.top() = t;
			rect.bottom() = bt;
		};
		box(name_box, -half - 4, half + 4, 0, 0xa);
		style();
		fill(name_box, name_back, 0x32);
		direct_at<engine::surface_draw_text_in_rect>(c, depth, dest, owner_text.ptr<const char>(), name_box,
		                                              static_cast<int32_t>(owner_text.str().size()));
		// The bands of the owner's colour and of the resource, its name in the
		// second where its owner has the tech it needs.
		box(owner_band, -half - 4, half + 4, 0xa, 0xb);
		fill(owner_band, civ3::direct_at<civ3::players::color>(c, depth,
			player(c, u32(owner))), 0x19);
		box(good_band, -half - 4, half + 4, 0xb, 0x15);
		fill(good_band, 0x800024a5u, 0x19);
		style();
		if (has_good && has_tech(owner, good))
			direct_at<engine::surface_draw_text_in_rect>(c, depth, dest, good_text.ptr<const char>(), good_band,
			                                              static_cast<int32_t>(good_text.str().size()));
		// The box at the left in the owner's colour, with the resource's icon
		// shaded on the screen and drawn on the surface.
		box(flag_box, -half - 0x1c, -half - 4, 0, 0x15);
		fill(flag_box, civ3::direct_at<civ3::players::color>(c, depth, player(c, u32(owner))), 0x19);
		if (!has_good || !has_tech(owner, good)) continue;
		civ3::direct_at<civ3::map::scenario_record_of>(c, depth, map, good_record, good, record.ptr().as<gaddr<void>>());
		if (!record.get()) continue;
		const int32_t fx = flag_box.left(), fy = flag_box.top();
		const auto icon = [&] { return record->icon().get(); };
		const Sprite shaded = civ3::direct_at<civ3::ui::map_renderer_resource_sprite>(c, depth,
			the_map_renderer(c), icon(), true);
		civ3::direct_at<civ3::engine::sprite_draw_shaded_scaled>(c, depth, shaded,
			self.surface(), u32(fx), u32(fy),
			colony_resource_shade(c).get(), 1, 1, 2, civ3::Palette::none(c));
		const Sprite plain = civ3::direct_at<civ3::ui::map_renderer_resource_sprite>(c, depth,
			the_map_renderer(c), icon(), false);
		civ3::direct_at<civ3::engine::sprite_draw_scaled>(c, depth, plain,
			dest, u32(flag_box.left()), u32(flag_box.top()), 1, 1, 2, civ3::Palette::none(c));
	}
}

} // namespace civ3::ui

CIV3_ADAPTER(main_screen_draw_colony_labels, civ3::ui::main_screen_draw_colony_labels);
