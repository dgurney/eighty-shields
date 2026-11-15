// The Civilopedia's entries of the terrains (civ3/include/civ3/ui/civilopedia_records.h).

#include "civ3/crt/format.h"
#include "civ3/ui/civilopedia_records.h"

#include <algorithm>

#include "civ3/game/biq/terrain.h"
#include "civ3/game/labels.h"
#include "civ3/ui/civilopedia_page.h"

CIV3_HAND_WRITTEN(clamp_int);
CIV3_HAND_WRITTEN(terrain_construct);
CIV3_HAND_WRITTEN(terrain_name);
CIV3_HAND_WRITTEN(terrain_set_resource_count);

namespace civ3::ui {

using namespace civilopedia_page;

namespace {

// The terrains made up, by how far their index is past the scenario's.
enum Made : int32_t { river, grassland_with_shield, fresh_water_lake };

// What a record's own code clamps its yields and bonuses, its defence and
// its movement cost to.
int32_t clamp(rc::Cpu& c, int32_t value, int32_t least, int32_t most) {
	return s32(call(c, civ3_clamp_int, {u32(value), u32(least), u32(most)}));
}

void set_name(rc::Cpu& c, CivilopediaEntry e, uint32_t name) {
	copy_str(c, e.name().addr, name);
	e.name().bytes()[0x3f] = 0;
}

} // namespace

CivilopediaMadeEntry civilopedia_terrain_construct(rc::Cpu& c, CivilopediaMadeEntry self, int32_t index, uint8_t made) {
	const CivilopediaEntry e = self.entry();
	const auto terrains = Ptr<biq::Terrain>(c.mem, globals::scenario_terrains);
	e.vtable() = globals::civilopedia_terrain_vtable;
	e.allowed().set(0);
	e.allowed_count() = 0;
	self.made() = made;
	e.kind() = CivilopediaEntry::terrain;
	e.record() = index;
	const auto set_key = [&](const char* key) {
		std::memcpy(ptr(c, e.key().addr), key, std::strlen(key) + 1);
		e.key().bytes()[0x3f] = 0;
	};
	const auto label = [&](uint32_t offset) {
		return call_method(c, civ3_text_buffer_check_ptr, globals::text_buffer,
		                   {rc::rd32(c.mem, rc::rd32(c.mem, globals::text_labels) + offset)});
	};
	if (!made) {
		self.record_at() = terrains[u32(index)].addr;
		set_name(c, e, call_method(c, civ3_terrain_name, self.record_at()));
		copy_str(c, e.key().addr, biq::Terrain(c, self.record_at()).civilopedia_entry().addr);
		e.key().bytes()[0x3f] = 0;
	} else {
		const uint32_t record = direct<crt::operator_new>(c, 0xf0u).addr;
		self.record_at() = record ? call_method(c, civ3_terrain_construct, record) : 0;
		const auto own = [&] { return biq::Terrain(c, self.record_at()); };
		switch (static_cast<int32_t>(u32(e.record()) - rc::rd32(c.mem, globals::scenario_terrain_count))) {
		case river:
			set_name(c, e, label(labels::river));
			set_key("TERR_River");
			own().food() = clamp(c, 0, 0, 25);
			own().shields() = clamp(c, 0, 0, 25);
			own().commerce() = clamp(c, 1, 0, 25);
			break;
		case grassland_with_shield: {
			set_name(c, e, label(labels::grassland_with_shield));
			set_key("TERR_Grassland_with_Shield");
			const auto of = [&] { return terrains[biq::Terrain::grassland]; };
			own().food() = clamp(c, of().food(), 0, 25);
			own().shields() = clamp(c, static_cast<int32_t>(u32(of().shields()) + 1), 0, 25);
			own().commerce() = clamp(c, of().commerce(), 0, 25);
			own().irrigation_bonus() = clamp(c, of().irrigation_bonus(), 0, 25);
			own().mining_bonus() = clamp(c, of().mining_bonus(), 0, 25);
			own().road_bonus() = clamp(c, of().road_bonus(), 0, 25);
			own().defence_bonus() = clamp(c, of().defence_bonus(), -100, 1000);
			own().movement_cost() = clamp(c, of().movement_cost(), 0, 1000);
			break;
		}
		case fresh_water_lake: {
			set_name(c, e, label(labels::fresh_water_lake));
			set_key("TERR_Fresh_Water_Lake");
			const auto of = [&] { return terrains[biq::Terrain::coast]; };
			own().food() = clamp(c, static_cast<int32_t>(u32(of().food()) + 1), 0, 25);
			own().shields() = clamp(c, of().shields(), 0, 25);
			own().commerce() = clamp(c, of().commerce(), 0, 25);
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

CivilopediaMadeEntry civilopedia_terrain_delete(rc::Cpu& c, CivilopediaMadeEntry self, uint32_t flags) {
	direct<civilopedia_terrain_destruct>(c, self);
	if (flags & 1) direct<crt::operator_delete>(c, gaddr<void>(self.addr));
	return self;
}

void civilopedia_terrain_destruct(rc::Cpu& c, CivilopediaMadeEntry self) {
	const CivilopediaEntry e = self.entry();
	e.vtable() = globals::civilopedia_terrain_vtable;
	free_texts(c, e);
	if (self.made()) {
		// Its own record, as a terrain's destructor frees one.
		if (const uint32_t record = self.record_at()) {
			call_method(c, civ3_terrain_set_resource_count, record, {0, 1});
			direct<crt::operator_delete>(c, gaddr<void>(record));
		}
		self.record_at() = 0;
	}
	free_allowed(c, e);
	e.vtable() = globals::civilopedia_entry_vtable;
}

void civilopedia_terrain_page(rc::Cpu& c, CivilopediaMadeEntry self) {
	// The texts' reader and the second one's key, where the original's frame
	// has them; the calls go below them.
	constexpr uint32_t depth = 0x268;
	const uint32_t reader = c.esp - reader_at, key = c.esp - depth;
	const Page page(c, depth);
	const CivilopediaEntry e = self.entry();
	if (!self.made()) self.record_at() = Ptr<biq::Terrain>(c.mem, globals::scenario_terrains)[u32(e.record())].addr;
	page.head(e, 0x80000400, 0x80000200, 0x41);
	page.blue_links();
	page.read_texts(e, reader, key);
	if (Page::describes(e)) {
		page.paragraphs(e.more_lines(), e.more_count(), false, 0x33);
		return;
	}
	const biq::Terrain terrain(c, self.record_at());
	const auto set_heading_font = [&] {
		method_at(c, depth, civ3_surface_set_font, page.surface, {page.font(heading_font), 0, 0, 0});
	};
	const auto format = [&](uint32_t format, uint32_t value) {
		rc::wr8(c.mem, temp, 0);
		civ3::crt::format(c, temp, format, static_cast<int32_t>(value));
	};
	const auto label = [&](uint32_t offset) {
		rc::wr8(c.mem, temp, 0);
		crt::format(c, temp, globals::str_label_colon, crt::string_arg(c, page.label(offset)));
	};
	// A number right of its icon, a digit's width nearer for a 1.
	const auto number = [&](int32_t value, int32_t x, int32_t y) { page.text_right(temp, x - (value != 1 ? 3 : 1), y); };

	set_heading_font();
	int32_t y = page.wrapped(page.label(labels::statistics), 0x36, 0xf0, 0x1a3);
	page.blue_links();
	page.format_number(labels::movement_cost, terrain.movement_cost());
	y = page.wrapped(temp, 0xd6, y, 0x1a3) + 3;
	rc::wr8(c.mem, temp, 0);
	civ3::crt::format(c, temp, globals::str_label_percent,
		civ3::crt::string_arg(c, page.label(labels::defensive_bonus)),
		static_cast<int32_t>(u32(terrain.defence_bonus())));
	page.wrapped(temp, 0xd6, y, 0x1a3);

	// Its yield, each number by its icon in the middle of the text's line.
	set_heading_font();
	y = page.wrapped(page.label(labels::yield), 0x33, 0x147, 0x1a3) + 0x19;
	page.blue_links();
	const auto icon_top = [&](Sprite icon) { return y - (icon.height() - page.baseline(text_font)) / 2 - 1; };
	label(labels::base_tile_yield);
	page.text_right(temp, 0xe7, y);
	format(globals::str_number, u32(terrain.food()));
	page.draw_sprite(food_icon(c), 0x105, icon_top(food_icon(c)));
	number(terrain.food(), 0x105, y);
	format(globals::str_number, u32(terrain.shields()));
	page.draw_sprite(shield_icon(c), 0x137, icon_top(shield_icon(c)));
	number(terrain.shields(), 0x137, y);
	// The river's commerce is what it adds.
	const bool river = u32(e.record()) == rc::rd32(c.mem, globals::scenario_terrain_count);
	format(river ? globals::str_plus_number : globals::str_number, u32(terrain.commerce()));
	page.draw_sprite(commerce_icon(c), 0x169, icon_top(commerce_icon(c)));
	number(terrain.commerce(), 0x169, y);

	// The bonuses, whose icons all sit as the food's would, the last two a
	// pixel lower.
	const auto bonus_top = [&] { return page.baseline(text_font) / 2 - food_icon(c).height() / 2 + y; };
	y += 0x16;
	label(labels::irrigation_bonus);
	page.text_right(temp, 0xe7, y);
	format(globals::str_plus_number, u32(terrain.irrigation_bonus()));
	page.draw_sprite(food_icon(c), 0x105, bonus_top() - 1);
	number(terrain.irrigation_bonus(), 0x105, y);
	y += 0x16;
	label(labels::mining_bonus);
	page.text_right(temp, 0xe7, y);
	format(globals::str_plus_number, u32(terrain.mining_bonus()));
	page.draw_sprite(shield_icon(c), 0x137, bonus_top());
	number(terrain.mining_bonus(), 0x137, y);
	y += 0x16;
	label(labels::road_bonus);
	page.text_right(temp, 0xe7, y);
	format(globals::str_plus_number, u32(terrain.road_bonus()));
	page.draw_sprite(commerce_icon(c), 0x169, bonus_top());
	number(terrain.road_bonus(), 0x169, y);

	if (page.blank(e)) page.cover(2);
	else page.paragraphs(e.lines(), e.line_count(), false, 0x33);
}

void civilopedia_terrain_picture(rc::Cpu& c, CivilopediaMadeEntry self, int32_t x, int32_t y) {
	const CivilopediaEntry e = self.entry();
	const uint32_t path = e.large_picture().bytes()[0] ? e.large_picture().addr : globals::str_concepts_large;
	draw_file(c, path, form_surface(c), x + 1, y + 1);
}

void civilopedia_terrain_icon(rc::Cpu& c, CivilopediaMadeEntry self, int32_t x, int32_t y, uint32_t form) {
	// The picture's surface and the sprite cut of it, where the original's
	// frame has them; the calls go below them.
	constexpr uint32_t depth = icon_depth;
	const CivilopediaEntry e = self.entry();
	const uint32_t picture = c.esp - icon_surface_at, cut = c.esp - icon_sprite_at;
	method_at(c, depth, civ3_surface_construct, picture);
	method_at(c, depth, civ3_sprite_construct, cut);
	const bool rgb565 = virtual_at(c, depth, rc::rd32(c.mem, globals::jgl), jgl_object::is_rgb565) == 1;
	method_at(c, depth, civ3_window_fill_rect, form, {u32(x), u32(y), 0x24, 0x24, rgb565 ? 0x800007e0 : 0x800003e0});
	method_at(c, depth, civ3_surface_init, picture, {0x80, 0x80, 0, 1, 0, 0});
	cut_whole(c, depth, picture, cut, e.small_picture().bytes()[0] ? e.small_picture().addr : globals::str_concepts_small);
	method_at(c, depth, civ3_sprite_draw, cut, {window_surface(form), u32(x + 2), u32(y + 2), 0});
	method_at(c, depth, civ3_surface_release, picture);
	method_at(c, depth, civ3_sprite_release, cut);
	end_sprite(c, depth, cut);
	method_at(c, depth, civ3_surface_destruct, picture);
}

} // namespace civ3::ui

CIV3_ADAPTER(civilopedia_terrain_construct, civ3::ui::civilopedia_terrain_construct);
CIV3_ADAPTER(civilopedia_terrain_delete, civ3::ui::civilopedia_terrain_delete);
CIV3_ADAPTER(civilopedia_terrain_destruct, civ3::ui::civilopedia_terrain_destruct);
CIV3_ADAPTER(civilopedia_terrain_page, civ3::ui::civilopedia_terrain_page);
CIV3_ADAPTER(civilopedia_terrain_picture, civ3::ui::civilopedia_terrain_picture);
CIV3_ADAPTER(civilopedia_terrain_icon, civ3::ui::civilopedia_terrain_icon);
