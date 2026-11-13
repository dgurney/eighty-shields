// A unit's drawing on the map: its rectangle on the screen.

#include "civ3/engine/animation.h"
#include "civ3/engine/flc.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/game.h"
#include "civ3/game/id_list.h"
#include "civ3/game/map.h"
#include "civ3/game/unit.h"
#include "civ3/override.h"
#include "civ3/ui/unit_draw.h"

CIV3_HAND_WRITTEN(id_list_object);
CIV3_HAND_WRITTEN(unit_has_ability);
CIV3_HAND_WRITTEN(unit_type_has_ability);
CIV3_HAND_WRITTEN(flc_player_sprite);
CIV3_HAND_WRITTEN(main_screen_unit_at);
CIV3_HAND_WRITTEN(unit_frame_rect);

namespace civ3::ui {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

// The army ability (PRTO's 0x12): an army's own units' rectangles join its.
constexpr uint32_t army_ability = 0x12;

} // namespace

// The unit's rectangle on the screen (0x005cbc30), its screen_rect: its
// picture at its animation's place less the view's (dx, dy), halved zoomed
// out; an army's a little aside, a unit in an army that shows at the
// army's place; joined with its tile where it is the selected unit, the
// preference 0x800 is set or it is in an army, with the strip of its marker
// beside it, with the unit it was drawn over (its animation's 0x12c bit 0,
// taken off) and with its army's top defender's.
uint32_t unit_frame_rect(rc::Cpu& c, Unit self, int32_t dx, int32_t dy, int32_t rest) {
	// The two rectangles joined in, where the original's frame has them, as
	// their addresses are passed on.
	constexpr uint32_t depth = 0x40;
	const uint32_t tile_rect = c.esp - 0x20, marker_rect = c.esp - 0x10;
	const Animation a = self.animation();
	Unit army(c, direct_at<id_list::object>(c, depth, the_unit_list(c), self.container()));
	if (army.addr && !static_cast<uint8_t>(method_at(c, depth, civ3_unit_has_ability, army.addr, {army_ability})))
		army = Unit(c, 0);
	const Sprite sprite(c, a.unknown_111() ? method_at(c, depth, civ3_flc_player_sprite, a.addr + Animation::flc_at) : 0);
	int32_t x = a.x(), y = a.y();
	const bool zoomed = rc::rd8(c.mem, globals::map_zoomed) != 0;
	if (static_cast<uint8_t>(method_at(c, depth, civ3_unit_has_ability, self.addr, {army_ability})) &&
	    self.army_top_defender() != -1) {
		x += zoomed ? 20 : 40;
		if (a.kind() == 3 && a.unknown_20() == 2) y += zoomed ? -10 : -20;
	} else if (army.addr && army.moving()) {
		x = army.animation().x();
		y = army.animation().y();
	}
	if (zoomed) {
		x /= 2;
		y /= 2;
	}
	x -= dx;
	y -= dy;
	const uint32_t r = self.screen_rect().addr;
	{
		const int32_t left = sprite.origin_x() - sprite.width() / 2 + x, top = sprite.origin_y() - sprite.height() / 2 + y;
		rc::wr32(c.mem, r, u32(left));
		rc::wr32(c.mem, r + 4, u32(top));
		rc::wr32(c.mem, r + 8, u32(left + sprite.unknown_10()));
		rc::wr32(c.mem, r + 0xc, u32(top + sprite.uncut_height()));
	}
	// A tile's width or height, asked of the map anew each time.
	const auto tile_size = [&](bool width) {
		const bool z = static_cast<uint8_t>(virtual_at(c, depth, globals::map, Map::zoomed_slot)) != 0;
		return width ? (z ? 0x40 : 0x80) : (z ? 0x20 : 0x40);
	};
	if (rc::rd32(c.mem, globals::current_unit) == self.addr || (the_game(c).preferences() & 0x800) || army.addr) {
		const int32_t w = tile_size(true), h2 = tile_size(false) / 2, w2 = tile_size(true) / 2, h = tile_size(false);
		rc::wr32(c.mem, tile_rect, u32(x - w2));
		rc::wr32(c.mem, tile_rect + 4, u32(y - h2));
		rc::wr32(c.mem, tile_rect + 8, u32(x - w2 + w));
		rc::wr32(c.mem, tile_rect + 0xc, u32(y - h2 + h));
		import_at(c, depth, imports::UnionRect, {r, r, tile_rect});
	}
	{
		const int32_t left = x - tile_size(true) / 4 + 4, top = y - tile_size(false) / 2 - 0x17;
		rc::wr32(c.mem, marker_rect, u32(left));
		rc::wr32(c.mem, marker_rect + 4, u32(top));
		rc::wr32(c.mem, marker_rect + 8, u32(left + 2));
		rc::wr32(c.mem, marker_rect + 0xc, u32(top + 0x28));
		import_at(c, depth, imports::UnionRect, {r, r, marker_rect});
	}
	if (a.unknown_12c() & 1) {
		a.unknown_12c() = a.unknown_12c() & ~1;
		if (const uint32_t other = method_at(c, depth, civ3_main_screen_unit_at, globals::main_screen,
		                                     {u32(self.x()), u32(self.y()), self.addr}))
			import_at(c, depth, imports::UnionRect, {r, r, method_at(c, depth, civ3_unit_frame_rect, other, {u32(dx), u32(dy), 0})});
	}
	const uint32_t type = rc::rd32(c.mem, globals::scenario_unit_types) + u32(self.type()) * 0x138;
	if (static_cast<uint8_t>(method_at(c, depth, civ3_unit_type_has_ability, type, {army_ability})) &&
	    self.army_top_defender() != -1) {
		if (const uint32_t top = the_unit_list(c).object(self.army_top_defender()))
			import_at(c, depth, imports::UnionRect,
			          {r, r, method_at(c, depth, civ3_unit_frame_rect, top, {u32(dx), u32(dy), u32(rest)})});
	}
	return r;
}

} // namespace civ3::ui

CIV3_ADAPTER(unit_frame_rect, civ3::ui::unit_frame_rect);
