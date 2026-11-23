// A unit's drawing on the map: its picture, its marks and its rectangle on
// the screen.

#include "platform/guest_rect.h"
#include "civ3/engine/animation.h"
#include "civ3/engine/flc.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/game.h"
#include "civ3/game/id_list.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/tile.h"
#include "civ3/game/unit.h"
#include "civ3/guest/override.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/main_screen.h"
#include "civ3/ui/unit_draw.h"

#include <cstring>

CIV3_HAND_WRITTEN(id_list_object);
CIV3_HAND_WRITTEN(unit_has_ability);
CIV3_HAND_WRITTEN(unit_type_has_ability);
CIV3_HAND_WRITTEN(flc_player_sprite);
CIV3_HAND_WRITTEN(main_screen_unit_at);
CIV3_HAND_WRITTEN(unit_frame_rect);
CIV3_HAND_WRITTEN(unit_draw);
CIV3_HAND_WRITTEN(is_multiplayer);
CIV3_HAND_WRITTEN(unit_is_visible_to);
CIV3_HAND_WRITTEN(unit_can_perform_command);
CIV3_HAND_WRITTEN(map_tile);
CIV3_HAND_WRITTEN(tile_has_city);
CIV3_HAND_WRITTEN(player_civ_color);
CIV3_HAND_WRITTEN(sprite_draw_keyed_scaled);
CIV3_HAND_WRITTEN(sprite_draw_blended);
CIV3_HAND_WRITTEN(sprite_draw_blended_scaled);
CIV3_HAND_WRITTEN(animator_draw_marker);
CIV3_HAND_WRITTEN(animation_player_palette);
CIV3_HAND_WRITTEN(unit_escorters_any);
CIV3_HAND_WRITTEN(unit_draw_army);
CIV3_HAND_WRITTEN(unit_draw_still);
CIV3_HAND_WRITTEN(flc_player_attach);
CIV3_HAND_WRITTEN(flc_player_decode);
CIV3_HAND_WRITTEN(main_screen_draw_city_site);
CIV3_HAND_WRITTEN(unit_draw_health_bar);

namespace civ3::ui {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

// The debug bits that a network game clears, and the one that shows
// everything (as map_renderer.cpp's).
constexpr uint32_t network_cleared = 0x0c, reveal_all = 0x08;

uint32_t debug_bits(rc::Cpu& c, uint32_t depth) {
	const Game game = the_game(c);
	if (static_cast<uint8_t>(call_at(c, depth, civ3_is_multiplayer))) game.debug_bits() &= ~network_cleared;
	return game.debug_bits();
}

// The game's preferences: units drawn on a city's tile too (0x2000), and an
// oval under every unit off a city (0x800).
constexpr uint32_t units_on_cities = 0x2000, unit_ovals = 0x800;

// The command that founds a city, whose unit shows the new city's tiles.
constexpr uint32_t build_city = 0x20000002;

// The first 16 colours (0x30 bytes) at `colours` copied into the next
// `times - 1` groups of 16 after them, as the original's calls of memcpy
// (0x0064aa50) do. The copies go past rc/guest.h, so the stack audit is
// told of them: otherwise it takes the frame's bytes for dead, and its
// poison overwrites the colours the palette is then given.
void repeat_colours(rc::Cpu& c, uint32_t colours, int32_t times) {
	for (int32_t k = 1; k < times; ++k) civ3::guest_copy(c.mem, colours + 0x30 * u32(k), c.mem + colours, 0x30);
	if (times > 1) RC_AUDIT_WRITE(colours + 0x30, 0x30 * u32(times - 1));
}

} // namespace

// The unit's rectangle on the screen (0x005cbc30), its screen_rect: its
// picture at its animation's place less the view's (dx, dy), halved zoomed
// out; an army's a little aside, a unit in an army whose move is animated
// (Unit::moving) at the army's place; joined with its tile where it is the selected unit, the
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
	if (army.addr && !static_cast<uint8_t>(method_at(c, depth, civ3_unit_has_ability, army.addr, {civ3::biq::UnitType::army})))
		army = Unit(c, 0);
	const Sprite sprite(c, a.holds_art() ? method_at(c, depth, civ3_flc_player_sprite, a.addr + Animation::flc_at) : 0);
	int32_t x = a.x(), y = a.y();
	const bool zoomed = rc::rd8(c.mem, globals::map_zoomed) != 0;
	if (static_cast<uint8_t>(method_at(c, depth, civ3_unit_has_ability, self.addr, {civ3::biq::UnitType::army})) &&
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
		rc::wr32(c.mem, r + 8, u32(left + sprite.trimmed_width()));
		rc::wr32(c.mem, r + 0xc, u32(top + sprite.trimmed_height()));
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
		civ3::platform_at<platform::rect::unite>(c, depth, r, r, tile_rect);
	}
	{
		const int32_t left = x - tile_size(true) / 4 + 4, top = y - tile_size(false) / 2 - 0x17;
		rc::wr32(c.mem, marker_rect, u32(left));
		rc::wr32(c.mem, marker_rect + 4, u32(top));
		rc::wr32(c.mem, marker_rect + 8, u32(left + 2));
		rc::wr32(c.mem, marker_rect + 0xc, u32(top + 0x28));
		civ3::platform_at<platform::rect::unite>(c, depth, r, r, marker_rect);
	}
	if (a.unknown_12c() & 1) {
		a.unknown_12c() = a.unknown_12c() & ~1;
		if (const uint32_t other = method_at(c, depth, civ3_main_screen_unit_at, globals::main_screen,
		                                     {u32(self.x()), u32(self.y()), self.addr}))
			civ3::platform_at<platform::rect::unite>(c, depth, r, r, method_at(c, depth, civ3_unit_frame_rect, other, {u32(dx), u32(dy), 0}));
	}
	const uint32_t type = rc::rd32(c.mem, globals::scenario_unit_types) + u32(self.type()) * 0x138;
	if (static_cast<uint8_t>(method_at(c, depth, civ3_unit_type_has_ability, type, {civ3::biq::UnitType::army})) &&
	    self.army_top_defender() != -1) {
		if (const uint32_t top = the_unit_list(c).object(self.army_top_defender()))
			civ3::platform_at<platform::rect::unite>(c, depth, r, r, method_at(c, depth, civ3_unit_frame_rect, top, {u32(dx), u32(dy), u32(rest)}));
	}
	return r;
}

// The unit drawn on `surface` less the view's (dx, dy) (0x005cbf50): in its
// owner's colours (or in none's, to another player, for a hidden
// nationality's unit), an army's with its owner's colours in the palette's
// 0x40 to 0x7f and, with a top defender, as unit_draw_army draws it; none of a unit that
// escorts others moving with it, nor one that the screen's player does not
// see, nor (but where the preferences say) one on a city's tile that is not
// the selected unit, unless it is fighting (kinds 3 to 6). Under it an oval
// in its owner's colour off a city where the preferences say; the selected
// unit's marker and, for one that can found a city, the new city's tiles;
// over it the health bar, framed where `rest` asks for it.
void unit_draw(rc::Cpu& c, Unit self, uint32_t surface, int32_t dx, int32_t dy, uint32_t rest) {
	// The palette's colours, where the original's frame has them, as their
	// address is passed on.
	constexpr uint32_t depth = 0xdc;
	const uint32_t colours = c.esp - 0xc0;
	if ((debug_bits(c, depth) & 1) == 1 && (rc::rd32(c.mem, globals::clean_map_bits) & 0x10000)) return;
	const auto screen_player = static_cast<int32_t>(rc::rd32(c.mem, globals::screen_player));
	const auto has = [&](uint32_t ability) {
		return static_cast<uint8_t>(direct_at<units::has_ability>(c, depth, self, ability)) != 0;
	};
	int32_t owner = self.owner();
	if ((debug_bits(c, depth) & reveal_all) != reveal_all && has(civ3::biq::UnitType::hidden_nationality) && screen_player != -1 && screen_player != 0 &&
	    screen_player != self.owner())
		owner = 0;
	if (self.group_move() && static_cast<uint8_t>(method_at(c, depth, civ3_unit_escorters_any, self.escorters().addr)))
		return;
	const Animation a = self.animation();
	const uint32_t palette = method_at(c, depth, civ3_animation_player_palette, a.addr, {u32(owner)});
	if (has(civ3::biq::UnitType::army)) {
		// The owner's own colours, the first 16, four times over in the
		// palette's 0x40 to 0x7f.
		const Palette own(c, rc::rd32(c.mem, globals::player_palettes + 4 * u32(civ3::player(c, u32(self.owner())).colour())));
		if (const uint32_t jgl = own.jgl_palette()) virtual_at(c, depth, jgl, 0x10, {colours, 0, 0x10});
		repeat_colours(c, colours, 4);
		const Palette mine(c, palette);
		if (!mine.jgl_palette()) virtual_at(c, depth, palette, 0);
		virtual_at(c, depth, mine.jgl_palette(), 0x14, {colours, 0x40, 0x40});
		if (self.army_top_defender() != -1) {
			method_at(c, depth, civ3_unit_draw_army, self.addr, {surface, u32(dx), u32(dy), palette, rest});
			return;
		}
	}
	const bool zoomed = rc::rd8(c.mem, globals::map_zoomed) != 0;
	int32_t x = a.x(), y = a.y();
	if (zoomed) {
		x /= 2;
		y /= 2;
	}
	y -= dy;
	x -= dx;
	const auto viewer = static_cast<int32_t>(rc::rd32(c.mem, globals::screen_player));
	if (!static_cast<uint8_t>(direct_at<units::is_visible_to>(c, depth, self, viewer, 1u)) &&
	    (debug_bits(c, depth) & reveal_all) != reveal_all)
		return;
	const auto on_city = [&] {
		const Map map = the_map(c);
		const uint32_t index = (u32(map.width() >> 1) * u32(self.y()) + ((u32(self.x()) & 0xffff) >> 1)) & 0xffff;
		return static_cast<uint8_t>(direct_at<tile::has_city>(c, depth, direct_at<map::tile>(c, depth, map, index))) != 0;
	};
	const uint32_t current = rc::rd32(c.mem, globals::current_unit);
	if (!(the_game(c).preferences() & units_on_cities) && on_city() && current != self.addr && !self.unknown_24e()) {
		if (!a.holds_art()) return;
		if (a.kind() < 3 || a.kind() > 6) return;
	}
	if ((the_game(c).preferences() & unit_ovals) && !on_city()) {
		// The oval's scale's and its last arguments, pushed before its
		// colour is asked.
		const uint32_t oval = zoomed ? globals::unit_oval_zoomed_out_sprite : globals::unit_oval_sprite;
		const Sprite s(c, oval);
		const int32_t w = s.width(), h = s.height();
		const uint32_t colour = method_at(c, depth + 0x10, civ3_player_civ_color, civ3::player(c, u32(owner)).addr);
		if (!zoomed)
			method_at(c, depth, civ3_sprite_draw_keyed_scaled, oval, {surface, u32(x - (w >> 1)), u32(y - (h >> 1)), colour, 1, 1, 1, 0});
		else
			method_at(c, depth, civ3_sprite_draw_keyed_scaled, oval, {surface, u32(x - (w >> 2)), u32(y - (h >> 2)), colour, 1, 1, 2, 0});
	}
	if (rc::rd32(c.mem, globals::current_unit) == self.addr) {
		method_at(c, depth, civ3_animator_draw_marker, globals::animator, {u32(x), u32(y)});
		if (static_cast<uint8_t>(direct_at<units::can_perform_command>(c, depth, self, build_city)) && a.kind() == 1)
			method_at(c, depth, civ3_main_screen_draw_city_site, globals::main_screen);
	}
	// Its frame, its size asked anew for each half, drawn blended onto
	// `surface`, with the screen's under it where that has its key colour.
	const uint32_t flc = a.addr + Animation::flc_at;
	const auto sprite = [&](uint32_t at) { return Sprite(c, method_at(c, at, civ3_flc_player_sprite, flc)); };
	const int32_t h = sprite(depth).height(), w = sprite(depth).width();
	const uint32_t screen = globals::main_screen + Form::surface_at;
	const uint32_t shades = rc::rd32(c.mem, globals::explosion_shade_tables);
	if (!zoomed)
		method_at(c, depth, civ3_sprite_draw_blended, sprite(depth + 0x18).addr,
		          {screen, surface, u32(x - w / 2), u32(y - h / 2), shades, palette});
	else
		method_at(c, depth, civ3_sprite_draw_blended_scaled, sprite(depth + 0x24).addr,
		          {screen, surface, u32(x - w / 4), u32(y - h / 4), 1, 1, 2, shades, palette});
	// The health bar, with its stack's lines for a unit asked to be whose
	// move is not being animated (Unit::moving, 0x005cc3b1) and that is not
	// 0x24e's: the flag in the low byte of the frame's dword that holds the
	// palette, the rest of it pushed with it, as the original's call passes
	// it, though the bar reads only the flag.
	const bool framed = (rest & 0xff) && !self.moving() && !self.unknown_24e();
	const auto tile_size = [&](uint32_t at, bool width) {
		const bool z = static_cast<uint8_t>(virtual_at(c, at, globals::map, Map::zoomed_slot)) != 0;
		return width ? (z ? 0x40 : 0x80) : (z ? 0x20 : 0x40);
	};
	const int32_t across = tile_size(depth, true) >> 2, down = tile_size(depth + 4, false) >> 1;
	method_at(c, depth, civ3_unit_draw_health_bar, self.addr,
	          {surface, u32(x - across), u32(y - down), (palette & ~0xffu) | u32(framed)});
}

// An army drawn with its top defender (0x005cc430), which unit_draw hands
// it with the army's palette: the defender at its own place, or at the
// army's where the army's move is animated (Unit::moving), and the army's
// flag a little aside; the palette's 0x40 on given up to four times the
// first 16 colours of player 0's scheme (not the owner's: the original reads
// the first player's), by the army's size; the oval (in no one's colour to
// another player, for a hidden nationality's army), the marker and the
// health bar at the defender's place, and none of it where unit_draw draws
// no unit.
void unit_draw_army(rc::Cpu& c, Unit self, uint32_t surface, int32_t dx, int32_t dy, uint32_t palette, uint32_t rest) {
	// The colours, where the original's frame has them, as their address is
	// passed on.
	constexpr uint32_t depth = 0xf0;
	const uint32_t colours = c.esp - 0xc0;
	const Unit top(c, the_unit_list(c).object(self.army_top_defender()));
	const Animation a = self.animation();
	const Animation at = self.moving() ? a : top.animation();
	const bool zoomed = rc::rd8(c.mem, globals::map_zoomed) != 0;
	int32_t tx = at.x(), ty = at.y(), x = a.x(), y = a.y();
	if (zoomed) {
		tx /= 2;
		ty /= 2;
		x /= 2;
		y /= 2;
	}
	tx -= dx;
	ty -= dy;
	y -= dy;
	x = x - dx + (zoomed ? 20 : 40);
	if (a.kind() == 3 && a.unknown_20() == 2) y += zoomed ? -10 : -20;
	int32_t owner = self.owner();
	if ((debug_bits(c, depth) & reveal_all) != reveal_all) {
		const auto screen_player = static_cast<int32_t>(rc::rd32(c.mem, globals::screen_player));
		if (static_cast<uint8_t>(direct_at<units::has_ability>(c, depth, self, civ3::biq::UnitType::hidden_nationality)) && screen_player != -1 &&
		    screen_player != 0 && screen_player != self.owner())
			owner = 0;
	}
	// The defender's palette of the army's own owner either way: the
	// original pushes the owner it compared, not the 0 it keeps for the oval.
	const uint32_t top_palette =
	    method_at(c, depth, civ3_animation_player_palette, top.animation().addr, {u32(self.owner())});
	const Palette first(c, rc::rd32(c.mem, globals::player_palettes + 4 * u32(civ3::player(c, 0).colour())));
	if (const uint32_t jgl = first.jgl_palette()) virtual_at(c, depth, jgl, 0x10, {colours, 0, 0x10});
	const int32_t size = self.army_size() >= 4 ? 4 : self.army_size();
	repeat_colours(c, colours, size);
	const Palette mine(c, palette);
	if (!mine.jgl_palette()) virtual_at(c, depth, palette, 0);
	virtual_at(c, depth, mine.jgl_palette(), 0x14, {colours, 0x40, u32(size) << 4});
	const auto viewer = static_cast<int32_t>(rc::rd32(c.mem, globals::screen_player));
	if (!static_cast<uint8_t>(direct_at<units::is_visible_to>(c, depth, self, viewer, 1u)) &&
	    (debug_bits(c, depth) & reveal_all) != reveal_all)
		return;
	const auto on_city = [&] {
		const Map map = the_map(c);
		const uint32_t index = (u32(map.width() >> 1) * u32(self.y()) + ((u32(self.x()) & 0xffff) >> 1)) & 0xffff;
		return static_cast<uint8_t>(direct_at<tile::has_city>(c, depth, direct_at<map::tile>(c, depth, map, index))) != 0;
	};
	if (!(the_game(c).preferences() & units_on_cities) && on_city() && rc::rd32(c.mem, globals::current_unit) != self.addr &&
	    (a.kind() < 3 || a.kind() > 6))
		return;
	if ((the_game(c).preferences() & unit_ovals) && !on_city()) {
		const uint32_t oval = zoomed ? globals::unit_oval_zoomed_out_sprite : globals::unit_oval_sprite;
		const Sprite s(c, oval);
		const int32_t w = s.width(), h = s.height();
		const uint32_t colour = method_at(c, depth + 0x10, civ3_player_civ_color, civ3::player(c, u32(owner)).addr);
		if (!zoomed)
			method_at(c, depth, civ3_sprite_draw_keyed_scaled, oval, {surface, u32(tx - (w >> 1)), u32(ty - (h >> 1)), colour, 1, 1, 1, 0});
		else
			method_at(c, depth, civ3_sprite_draw_keyed_scaled, oval, {surface, u32(tx - (w >> 2)), u32(ty - (h >> 2)), colour, 1, 1, 2, 0});
	}
	if (rc::rd32(c.mem, globals::current_unit) == self.addr)
		method_at(c, depth, civ3_animator_draw_marker, globals::animator, {u32(tx), u32(ty)});
	// The army's frame and then its defender's, each its size asked anew
	// for each half, drawn blended onto `surface`, with the screen's under it
	// where that has its key colour.
	const uint32_t screen = globals::main_screen + Form::surface_at;
	const auto draw = [&](Animation an, int32_t px, int32_t py, uint32_t with) {
		const uint32_t flc = an.addr + Animation::flc_at;
		const auto sprite = [&](uint32_t d) { return Sprite(c, method_at(c, d, civ3_flc_player_sprite, flc)); };
		const int32_t h = sprite(depth).height(), w = sprite(depth).width();
		const uint32_t shades = rc::rd32(c.mem, globals::explosion_shade_tables);
		if (!zoomed)
			method_at(c, depth, civ3_sprite_draw_blended, sprite(depth + 0x18).addr,
			          {screen, surface, u32(px - w / 2), u32(py - h / 2), shades, with});
		else
			method_at(c, depth, civ3_sprite_draw_blended_scaled, sprite(depth + 0x24).addr,
			          {screen, surface, u32(px - w / 4), u32(py - h / 4), 1, 1, 2, shades, with});
	};
	draw(a, x, y, palette);
	draw(top.animation(), tx, ty, top_palette);
	const auto tile_size = [&](uint32_t d, bool width) {
		const bool z = static_cast<uint8_t>(virtual_at(c, d, globals::map, Map::zoomed_slot)) != 0;
		return width ? (z ? 0x40 : 0x80) : (z ? 0x20 : 0x40);
	};
	const int32_t across = tile_size(depth, true) >> 2, down = tile_size(depth + 4, false) >> 1;
	method_at(c, depth, civ3_unit_draw_health_bar, self.addr, {surface, u32(tx - across), u32(ty - down), rest});
}

// The unit drawn still in `box` on `surface` (0x005cca00): its idle art
// attached and decoded facing direction 2 as mirrored (unit_art_mirror's),
// centred in the box by its trimmed size and its origin, in the
// screen player's colours as its idle animation has them (its kind made
// idle for the asking), and an army's with its owner's colours in the
// palette's 0x40 to 0x7f.
void unit_draw_still(rc::Cpu& c, Unit self, uint32_t surface, gaddr<int32_t> box) {
	// The colours, where the original's frame has them, as their address is
	// passed on.
	constexpr uint32_t depth = 0xd0;
	const uint32_t colours = c.esp - 0xc0;
	const Animation a = self.animation();
	const uint32_t flc = a.addr + Animation::flc_at;
	const uint32_t idle = rc::rd32(c.mem, rc::rd32(c.mem, a.info().get() + 0x13c) + 4);
	method_at(c, depth, civ3_flc_player_attach, flc, {idle, 0});
	method_at(c, depth, civ3_flc_player_decode, flc, {rc::rd32(c.mem, globals::unit_art_mirror + 4 * 2), 1, 0});
	const Sprite sprite(c, method_at(c, depth, civ3_flc_player_sprite, flc));
	const int32_t kind = a.kind();
	a.kind() = 1;
	const uint32_t palette = method_at(c, depth, civ3_animation_player_palette, a.addr, {rc::rd32(c.mem, globals::screen_player)});
	a.kind() = kind;
	if (static_cast<uint8_t>(direct_at<units::has_ability>(c, depth, self, civ3::biq::UnitType::army))) {
		const Palette own(c, rc::rd32(c.mem, globals::player_palettes + 4 * u32(civ3::player(c, u32(self.owner())).colour())));
		if (const uint32_t jgl = own.jgl_palette()) virtual_at(c, depth, jgl, 0x10, {colours, 0, 0x10});
		repeat_colours(c, colours, 4);
		const Palette mine(c, palette);
		if (!mine.jgl_palette()) virtual_at(c, depth, palette, 0);
		virtual_at(c, depth, mine.jgl_palette(), 0x14, {colours, 0x40, 0x40});
	}
	const auto edge = [&](uint32_t i) { return static_cast<int32_t>(rc::rd32(c.mem, box.addr + 4 * i)); };
	const int32_t y = (edge(3) - edge(1)) / 2 - sprite.origin_y() - sprite.trimmed_height() / 2 + edge(1);
	const int32_t x = (edge(2) - edge(0)) / 2 - sprite.origin_x() - sprite.trimmed_width() / 2 + edge(0);
	method_at(c, depth, civ3_sprite_draw_blended, sprite.addr,
	          {surface, surface, u32(x), u32(y), rc::rd32(c.mem, globals::explosion_shade_tables), palette});
}

} // namespace civ3::ui

CIV3_ADAPTER(unit_draw_still, civ3::ui::unit_draw_still);
CIV3_ADAPTER(unit_draw_army, civ3::ui::unit_draw_army);
CIV3_ADAPTER(unit_draw, civ3::ui::unit_draw);
CIV3_ADAPTER(unit_frame_rect, civ3::ui::unit_frame_rect);
