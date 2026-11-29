// The Civilopedia's entries of the terrains (civ3/include/civ3/ui/civilopedia_records.h).

#include "civ3/guest/bytes.h"
#include "civ3/engine/state.h"
#include "civ3/engine/window.h"
#include "civ3/game/biq/terrain.h"
#include "civ3/engine/text.h"
#include "civ3/engine/drawing.h"
#include "civ3/game/clamp.h"
#include "civ3/engine/sprites.h"
#include "civ3/engine/files.h"
#include "civ3/guest/frame.h"
#include "civ3/game/scenario.h"
#include "civ3/ui/source_literals.h"
#include "civ3/guest/override.h"

namespace {
namespace source_literals {

CIV3_STRING(str_label_colon, "%s:");
CIV3_STRING(str_label_percent, "%s: +%d%%");

} // namespace source_literals
} // namespace

#include "civ3/crt/format.h"
#include "civ3/ui/civilopedia_records.h"

#include <algorithm>

#include "civ3/game/labels.h"
#include "civ3/ui/civilopedia_page.h"
#include "civ3/game/state.h"

namespace civ3::ui {

using namespace civilopedia_page;

namespace {

// The terrains made up, by how far their index is past the scenario's.
enum Made : int32_t { river, grassland_with_shield, fresh_water_lake };

// What a record's own code clamps its yields and bonuses, its defence and
// its movement cost to.

void set_name(CivilopediaEntry e, gaddr<const char> name) {
	civ3::bytes_of(e.name()).strcpy(::civ3::Bytes(name));
	e.name().bytes()[0x3f] = 0;
}

} // namespace

CivilopediaMadeEntry civilopedia_terrain_construct(CivilopediaMadeEntry self, int32_t index, uint8_t made) {
	const CivilopediaEntry e = self.entry();
	const civ3::gaddr<biq::Terrain> terrains = civ3::the_scenario().terrains().get();
	e.vtable() = CIV3_VTABLE(civilopedia_terrain_vtable);
	e.allowed().set(0);
	e.allowed_count() = 0;
	self.made() = made;
	e.kind() = CivilopediaEntry::terrain;
	e.record() = index;
	const auto set_key = [&](const char* key) {
		civ3::bytes_of(e.key()).copy(key, std::strlen(key) + 1);
		e.key().bytes()[0x3f] = 0;
	};
	const auto label = [&](uint32_t offset) {
		return civ3::engine::text_buffer_check_ptr(civ3::the_text_buffer(), civ3::text_labels()[(offset) / 4].get());
	};
	if (!made) {
		self.record_at() = biq::Terrain(terrains.plus(index)).ptr();
		set_name(e, civ3::biq::terrain::name(civ3::biq::Terrain(self.record_at().get().as<civ3::biq::Terrain>())));
		civ3::bytes_of(e.key()).strcpy(civ3::bytes_of(biq::Terrain(self.record_at().get().as<biq::Terrain>()).civilopedia_entry()));
		e.key().bytes()[0x3f] = 0;
	} else {
		const biq::Terrain record(crt::operator_new(sizeof(civ3::storage_t<biq::Terrain>)).as<biq::Terrain>());
		self.record_at() = record ? civ3::game::terrain_construct(record).ptr() : nullptr;
		const auto own = [&] { return biq::Terrain(self.record_at().get().as<biq::Terrain>()); };
		switch (static_cast<int32_t>(static_cast<uint32_t>(e.record()) - static_cast<uint32_t>(civ3::the_scenario().terrain_count().get()))) {
		case river:
			set_name(e, label(labels::river));
			set_key("TERR_River");
			own().food() = civ3::clamp_int(0, 0, 25);
			own().shields() = civ3::clamp_int(0, 0, 25);
			own().commerce() = civ3::clamp_int(1, 0, 25);
			break;
		case grassland_with_shield: {
			set_name(e, label(labels::grassland_with_shield));
			set_key("TERR_Grassland_with_Shield");
			const auto of = [&] { return biq::Terrain(terrains.plus(static_cast<int32_t>(biq::Terrain::grassland))); };
			own().food() = civ3::clamp_int(of().food(), 0, 25);
			own().shields() = civ3::clamp_int(static_cast<int32_t>(static_cast<uint32_t>(of().shields()) + 1), 0, 25);
			own().commerce() = civ3::clamp_int(of().commerce(), 0, 25);
			own().irrigation_bonus() = civ3::clamp_int(of().irrigation_bonus(), 0, 25);
			own().mining_bonus() = civ3::clamp_int(of().mining_bonus(), 0, 25);
			own().road_bonus() = civ3::clamp_int(of().road_bonus(), 0, 25);
			own().defence_bonus() = civ3::clamp_int(of().defence_bonus(), -100, 1000);
			own().movement_cost() = civ3::clamp_int(of().movement_cost(), 0, 1000);
			break;
		}
		case fresh_water_lake: {
			set_name(e, label(labels::fresh_water_lake));
			set_key("TERR_Fresh_Water_Lake");
			const auto of = [&] { return biq::Terrain(terrains.plus(static_cast<int32_t>(biq::Terrain::coast))); };
			own().food() = civ3::clamp_int(static_cast<int32_t>(static_cast<uint32_t>(of().food()) + 1), 0, 25);
			own().shields() = civ3::clamp_int(of().shields(), 0, 25);
			own().commerce() = civ3::clamp_int(of().commerce(), 0, 25);
			own().irrigation_bonus() = std::clamp(of().irrigation_bonus().get(), 0, 25);
			own().mining_bonus() = std::clamp(of().mining_bonus().get(), 0, 25);
			own().road_bonus() = std::clamp(of().road_bonus().get(), 0, 25);
			own().defence_bonus() = std::clamp(of().defence_bonus().get(), -100, 1000);
			own().movement_cost() = std::clamp(of().movement_cost().get(), 0, 1000);
			break;
		}
		default: break;
		}
	}
	e.more_count() = -1;
	e.line_count() = -1;
	e.lines() = 0;
	e.more_lines() = 0;
	return self;
}

CivilopediaMadeEntry civilopedia_terrain_delete(CivilopediaMadeEntry self, uint32_t flags) {
	civilopedia_terrain_destruct(self);
	if (flags & 1) crt::operator_delete(self.ptr());
	return self;
}

void civilopedia_terrain_destruct(CivilopediaMadeEntry self) {
	const CivilopediaEntry e = self.entry();
	e.vtable() = CIV3_VTABLE(civilopedia_terrain_vtable);
	free_texts(e);
	if (self.made()) {
		// Its own record, as a terrain's destructor frees one.
		if (const biq::Terrain record = biq::Terrain(self.record_at().get().as<biq::Terrain>())) {
			civ3::game::terrain_set_resource_count(record, 0, 1);
			crt::operator_delete(record.ptr());
		}
		self.record_at() = nullptr;
	}
	free_allowed(e);
	e.vtable() = CIV3_VTABLE(civilopedia_entry_vtable);
}

void civilopedia_terrain_page(CivilopediaMadeEntry self) {
	uint8_t key_storage[0x104]{};
	// The texts' reader and the second one's key, where the original's frame
	// has them; the calls go below them.
	constexpr uint32_t depth = 0x268;
	civ3::storage_t<TextReader> reader_storage{};
	const TextReader reader = civ3::local_view<TextReader>(reader_storage);
	const gaddr<char> key = civ3::local_view<uint8_t[0x104]>(key_storage).ptr().as<char>();
	const Page page(depth);
	const CivilopediaEntry e = self.entry();
	if (!self.made()) self.record_at() = civ3::the_scenario().terrains()[e.record()].ptr();
	page.head(e, 0x80000200, 0x41);
	page.blue_links();
	page.read_texts(e, reader, key);
	if (Page::describes(e)) {
		page.paragraphs(e.more_lines(), e.more_count(), false, 0x33);
		return;
	}
	const biq::Terrain terrain = biq::Terrain(self.record_at().get().as<biq::Terrain>());
	const auto set_heading_font = [&] {
		civ3::engine::surface_set_font(page.surface, civ3::DrawingFont(page.font(heading_font)), civ3::DrawingFont(0), civ3::DrawingFont(0), civ3::DrawingFont(0));
	};
	const auto format = [&](gaddr<const char> format, uint32_t value) {
		civ3::temp_str().bytes()[0] = 0;
		civ3::crt::format(civ3::temp_str().ptr(), format, static_cast<int32_t>(value));
	};
	const auto label = [&](uint32_t offset) {
		civ3::temp_str().bytes()[0] = 0;
		crt::format(civ3::temp_str().ptr(), ::source_literals::str_label_colon.ptr(), crt::string_arg(page.label(offset)));
	};
	// A number right of its icon, a digit's width nearer for a 1.
	const auto number = [&](int32_t value, int32_t x, int32_t y) { page.text_right(civ3::temp_str().ptr(), x - (value != 1 ? 3 : 1), y); };

	set_heading_font();
	int32_t y = page.wrapped(page.label(labels::statistics), 0x36, 0xf0, 0x1a3);
	page.blue_links();
	page.format_number(labels::movement_cost, terrain.movement_cost());
	y = page.wrapped(civ3::temp_str().ptr(), 0xd6, y, 0x1a3) + 3;
	civ3::temp_str().bytes()[0] = 0;
	civ3::crt::format(civ3::temp_str().ptr(), ::source_literals::str_label_percent.ptr(), civ3::crt::string_arg(page.label(labels::defensive_bonus)), static_cast<int32_t>(static_cast<uint32_t>(terrain.defence_bonus())));
	page.wrapped(civ3::temp_str().ptr(), 0xd6, y, 0x1a3);

	// Its yield, each number by its icon in the middle of the text's line.
	set_heading_font();
	y = page.wrapped(page.label(labels::yield), 0x33, 0x147, 0x1a3) + 0x19;
	page.blue_links();
	const auto icon_top = [&](Sprite icon) { return y - (icon.height() - page.baseline(text_font)) / 2 - 1; };
	label(labels::base_tile_yield);
	page.text_right(civ3::temp_str().ptr(), 0xe7, y);
	format(::civ3::source_literals::str_number.ptr(), static_cast<uint32_t>(terrain.food()));
	page.draw_sprite(food_icon(), 0x105, icon_top(food_icon()));
	number(terrain.food(), 0x105, y);
	format(::civ3::source_literals::str_number.ptr(), static_cast<uint32_t>(terrain.shields()));
	page.draw_sprite(shield_icon(), 0x137, icon_top(shield_icon()));
	number(terrain.shields(), 0x137, y);
	// The river's commerce is what it adds.
	const bool river = static_cast<uint32_t>(e.record()) == static_cast<uint32_t>(civ3::the_scenario().terrain_count().get());
	format(river ? ::civ3::source_literals::str_plus_number.ptr() : ::civ3::source_literals::str_number.ptr(), static_cast<uint32_t>(terrain.commerce()));
	page.draw_sprite(commerce_icon(), 0x169, icon_top(commerce_icon()));
	number(terrain.commerce(), 0x169, y);

	// The bonuses, whose icons all sit as the food's would, the last two a
	// pixel lower.
	const auto bonus_top = [&] { return page.baseline(text_font) / 2 - food_icon().height() / 2 + y; };
	y += 0x16;
	label(labels::irrigation_bonus);
	page.text_right(civ3::temp_str().ptr(), 0xe7, y);
	format(::civ3::source_literals::str_plus_number.ptr(), static_cast<uint32_t>(terrain.irrigation_bonus()));
	page.draw_sprite(food_icon(), 0x105, bonus_top() - 1);
	number(terrain.irrigation_bonus(), 0x105, y);
	y += 0x16;
	label(labels::mining_bonus);
	page.text_right(civ3::temp_str().ptr(), 0xe7, y);
	format(::civ3::source_literals::str_plus_number.ptr(), static_cast<uint32_t>(terrain.mining_bonus()));
	page.draw_sprite(shield_icon(), 0x137, bonus_top());
	number(terrain.mining_bonus(), 0x137, y);
	y += 0x16;
	label(labels::road_bonus);
	page.text_right(civ3::temp_str().ptr(), 0xe7, y);
	format(::civ3::source_literals::str_plus_number.ptr(), static_cast<uint32_t>(terrain.road_bonus()));
	page.draw_sprite(commerce_icon(), 0x169, bonus_top());
	number(terrain.road_bonus(), 0x169, y);

	if (page.blank(e)) page.cover(2);
	else page.paragraphs(e.lines(), e.line_count(), false, 0x33);
}

void civilopedia_terrain_picture(CivilopediaMadeEntry self, int32_t x, int32_t y) {
	const CivilopediaEntry e = self.entry();
	const gaddr<const char> path = e.large_picture().bytes()[0] ? e.large_picture().ptr() : ::civ3::source_literals::str_concepts_large.ptr();
	draw_file(path, form_surface(), x + 1, y + 1);
}

void civilopedia_terrain_icon(CivilopediaMadeEntry self, int32_t x, int32_t y, Form form) {
	// The picture's surface and the sprite cut of it, where the original's
	// frame has them; the calls go below them.
	const CivilopediaEntry e = self.entry();
	civ3::storage_t<Surface> picture_storage{};
	const Surface picture = civ3::local_view<Surface>(picture_storage);
	civ3::storage_t<Sprite> cut_storage{};
	const Sprite cut = civ3::local_view<Sprite>(cut_storage);
	civ3::engine::surface_construct(picture);
	civ3::engine::sprite_construct(cut.as<civ3::Sprite>());
	// Green, RGB555's: the original asks jgl's IsRGB565 (slot 0xb4), which
	// answers 0 (jgl/include/jgl/surface.h, SurfaceFormat).
	civ3::engine::window_fill_rect(form, static_cast<uint32_t>(x), static_cast<uint32_t>(y), 0x24, 0x24, 0x800003e0);
	civ3::engine::surface_init(picture, 0x80, 0x80, 0, 1, 0, 0);
	cut_whole(picture, cut, e.small_picture().bytes()[0] ? e.small_picture().ptr() : ::civ3::source_literals::str_concepts_small.ptr());
	civ3::engine::sprite_draw(cut.as<civ3::Sprite>(), window_surface(form), static_cast<uint32_t>(x + 2), static_cast<uint32_t>(y + 2), civ3::Palette(0));
	civ3::engine::surface_release(picture);
	civ3::engine::sprite_release(cut.as<civ3::Sprite>());
	end_sprite(cut);
	civ3::engine::surface_destruct(picture);
}

} // namespace civ3::ui

