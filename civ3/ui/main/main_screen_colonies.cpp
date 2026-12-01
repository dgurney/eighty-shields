#include "civ3/engine/state.h"
#include "civ3/text.h"
#include "civ3/globals.h"
#include "civ3/engine/text.h"
#include "civ3/ui/advisors_form.h"
#include "civ3/engine/drawing.h"
#include "civ3/engine/sprites.h"
#include "civ3/ui/controls.h"
#include "civ3/engine/files.h"
#include "civ3/game/labels.h"
#include "civ3/game/scenario.h"
#include "civ3/game/map_slots.h"
#include "civ3/engine/map_renderer.h"
#include "civ3/source_literals.h"
#include "civ3/game/biq/resource.h"
#include "civ3/game/id_list.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/tile.h"
#include "civ3/exe_names.h"
#include "civ3/ui/main_screen.h"
#include "civ3/game/state.h"
#include "civ3/ui/state.h"

namespace civ3::ui {

namespace {

// Text label offset and RGB555 box colors (original queries IsRGB565, which returns 0).
constexpr uint32_t colony_label = 0xacc;
constexpr uint32_t name_back = 0x80000000;
constexpr uint32_t good_record = 0x444f4f47; // "GOOD"

} // namespace

} // namespace civ3::ui

void civ3::MainScreen::draw_colony_labels(Surface* surface) {
	MainScreen* self = this;
	civ3::FixedString<0x100> owner_text{};
	civ3::FixedString<0x100> good_text{};
	int32_t px{};
	int32_t py{};
	void* record_slot{};
	Clip owner_band_storage{};
	Clip name_box_storage{};
	Clip* name_box = &name_box_storage, *owner_band = &owner_band_storage;
	Clip flag_box_storage{};
	Clip good_band_storage{};
	Clip* good_band = &good_band_storage, *flag_box = &flag_box_storage;
	if (static_cast<civ3::Window*>(&the_advisors())->Window::shown()) return;
	LineRenderer* gl = &the_line_renderer();
	Surface* dest = surface;
	gl->init(dest);
	gl->set_opacity(0xff);
	gl->set_color(0x80000000);
	gl->set_line_width(1);
	Map* map = &the_map();
	// Zoom getter is pure; query once per label instead of per coordinate term.
	const auto tile = [&](int32_t i) { return map->tile(civ3::game_state, i); };
	const auto fill = [&](Clip* rect, uint32_t color, int32_t percent) {
		JglSurface* jgl(dest->jgl_surface);
		if (jgl) jgl->tint(rect, static_cast<int32_t>(color), percent);
	};
	const auto style = [&] {
		dest->Surface::set_style0(0x80007fffu, 0xffffffff, 2, 2);
	};
	const auto has_tech = [&](int32_t owner, int32_t good) {
		biq::Resource* g = &civ3::the_scenario().resources[good];
		return static_cast<uint8_t>(player(civ3::game_state, owner)->has_tech(civ3::game_state, g->required_tech)) != 0;
	};
	IdList* buildings = &the_colony_list();
	for (int32_t i = 0; i < static_cast<int32_t>(static_cast<uint16_t>(map->tile_count)); ++i) {
		if (!tile(i)->has_colony()) continue;
		bool has_good = false;
		good_text[0] = 0;
		owner_text[0] = 0;
		dest->Surface::set_font(static_cast<civ3::DrawingFont*>(self->city_font), nullptr, nullptr, nullptr);
		if (!tile(i)->has_colony()) continue;
		Tile* here = tile(i);
		const int32_t id = static_cast<int16_t>(here->get_building());
		MapBuilding* colony(static_cast<MapBuilding*>(buildings->object(id)));
		if (!colony) continue;
		const char* const label = text_labels()[ui::colony_label / sizeof(uint32_t)];
		owner_text.append(cstr::view((the_text_buffer().check_ptr(label))));
		owner_text.append(cstr::view((::civ3::source_literals::str_comma_space.ptr())));
		const int32_t owner = colony->owner;
		owner_text.append(cstr::view((player(civ3::game_state, owner)->civ_formal_name(civ3::game_state))));
		// Resource at colony tile (16-bit coordinate indexing matches original).
		int32_t good = 0;
		const auto resource = [&] {
			const uint32_t i = (static_cast<uint32_t>(static_cast<int32_t>(map->width) >> 1) * static_cast<uint16_t>(colony->y) +
			                    static_cast<uint32_t>(static_cast<uint16_t>(colony->x) >> 1)) & 0xffff;
			return static_cast<int32_t>(tile(static_cast<int32_t>(i))->get_resource());
		};
		if (resource() > -1) {
			has_good = true;
			good_text.append(the_scenario().resources[resource()].name.view());
			good = resource();
		}
		self->tile_to_point(colony->x, colony->y, &px, &py);
		const int32_t top = py + 10;
		py = top;
		const auto width_of = [&](const civ3::FixedString<0x100>& text) {
			return static_cast<int32_t>(dest->Surface::text_width(text.ptr()));
		};
		const int32_t owner_width = width_of(owner_text);
		const int32_t good_width = width_of(good_text);
		const int32_t half = width_of(good_width > owner_width ? good_text : owner_text) / 2;
		const int32_t x = px;
		// Tile width and vertical box offset (7/16 of tile height).
		const bool zoom = map->zoomed(civ3::game_state);
		const int32_t width = zoom ? 0x40 : 0x80, below = ((zoom ? 0x20 : 0x40) / 4 * 7) / 2;
		const auto edge = [&](bool left) { return left ? -half - 0x1c : half + 5; };
		const auto frame = [&](bool left1, int32_t dy1, bool left2, int32_t dy2) {
			const int32_t y2 = below + top + dy2, x2 = width / 2 + edge(left2) + x;
			const int32_t y1 = below + top + dy1, x1 = width / 2 + edge(left1) + x;
			gl->draw_line(x1, y1, x2, y2);
		};
		frame(true, 0, false, 0);
		frame(true, 0, true, 0x15);
		frame(false, 0, false, 0x15);
		frame(true, 0x15, false, 0x15);
		const auto box = [&](Clip* rect, int32_t left, int32_t right, int32_t top_by, int32_t bottom_by) {
			const int32_t l = width / 2 + left + x;
			const int32_t r = width / 2 + right + x;
			const int32_t t = below + top + top_by;
			const int32_t bt = below + top + bottom_by;
			rect->left = l;
			rect->right = r;
			rect->top = t;
			rect->bottom = bt;
		};
		box(name_box, -half - 4, half + 4, 0, 0xa);
		style();
		fill(name_box, ui::name_back, 0x32);
		dest->Surface::draw_text_in_rect(owner_text.ptr(), name_box, static_cast<int32_t>(owner_text.size()));
		box(owner_band, -half - 4, half + 4, 0xa, 0xb);
		fill(owner_band, player(civ3::game_state, owner)->color(civ3::game_state), 0x19);
		box(good_band, -half - 4, half + 4, 0xb, 0x15);
		fill(good_band, 0x800024a5u, 0x19);
		style();
		if (has_good && has_tech(owner, good))
			dest->Surface::draw_text_in_rect(good_text.ptr(), good_band, static_cast<int32_t>(good_text.size()));
		box(flag_box, -half - 0x1c, -half - 4, 0, 0x15);
		fill(flag_box, player(civ3::game_state, owner)->color(civ3::game_state), 0x19);
		if (!has_good || !has_tech(owner, good)) continue;
		map->scenario_record(civ3::game_state, ui::good_record, good, &record_slot);
		biq::Resource* const record = static_cast<biq::Resource*>(record_slot);
		if (!record) continue;
		const int32_t fx = flag_box->left, fy = flag_box->top;
		const auto icon = [&] { return record->icon; };
		Sprite* shaded = the_map_renderer().resource_sprite(icon(), true);
		shaded->draw_shaded_scaled(self->surface(), static_cast<uint32_t>(fx), static_cast<uint32_t>(fy), civ3::resource_shade(), 1, 1, 2, nullptr);
		Sprite* plain = the_map_renderer().resource_sprite(icon(), false);
		plain->draw_scaled(dest, static_cast<uint32_t>(flag_box->left), static_cast<uint32_t>(flag_box->top), 1, 1, 2, nullptr);
	}
}

