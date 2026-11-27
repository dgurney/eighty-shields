// A unit's drawing on the map: its picture, its marks and its rectangle on
// the screen.

#include "civ3/game/scenario.h"
#include "civ3/net/multiplayer.h"
#include "civ3/ui/animator.h"
#include "civ3/engine/rectangle.h"
#include "civ3/engine/animation.h"
#include "civ3/engine/flc.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/game.h"
#include "civ3/game/id_list.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/tile.h"
#include "civ3/game/unit.h"
#include "civ3/guest/bytes.h"
#include "civ3/engine/native/animation.h"
#include "civ3/engine/native/sprites.h"
#include "civ3/ui/art_assets.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/main_screen.h"
#include "civ3/ui/unit_draw.h"

namespace civ3::ui {

namespace {

namespace eng = civ3::engine;
CIV3_GLOBAL(clean_map_bits, clean_map_bits, uint32_t);
CIV3_GLOBAL(player_palettes, player_palettes, gaddr<Palette>[32]);
CIV3_GLOBAL(unit_art_mirror, unit_art_mirror, uint32_t[8]);


uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

// The debug bits that a network game clears, and the one that shows
// everything (as map_renderer.cpp's).
constexpr uint32_t network_cleared = 0x0c, reveal_all = 0x08;

uint32_t debug_bits(rc::Cpu& c, uint32_t depth) {
	const Game game = the_game(c);
	if (civ3::direct_at<civ3::net::is_multiplayer>(c, depth)) game.debug_bits() &= ~network_cleared;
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
void repeat_colours(Bytes colours, int32_t times) {
	for (int32_t k = 1; k < times; ++k) (colours + 0x30 * u32(k)).copy(colours, 0x30);
}

} // namespace

// The unit's rectangle on the screen (0x005cbc30), its screen_rect: its
// picture at its animation's place less the view's (dx, dy), halved zoomed
// out; an army's a little aside, a unit in an army whose move is animated
// (Unit::moving) at the army's place; joined with its tile where it is the selected unit, the
// preference 0x800 is set or it is in an army, with the strip of its marker
// beside it, with the unit it was drawn over (its animation's 0x12c bit 0,
// taken off) and with its army's top defender's.
UiRect unit_frame_rect(rc::Cpu& c, Unit self, int32_t dx, int32_t dy, int32_t rest) {
	// The two rectangles joined in, where the original's frame has them, as
	// their addresses are passed on.
	constexpr uint32_t depth = 0x40;

	civ3::storage_t<UiRect> marker_rect_storage{};
	civ3::storage_t<UiRect> tile_rect_storage{};
	const UiRect tile_rect = civ3::local_view<UiRect>(tile_rect_storage), marker_rect = civ3::local_view<UiRect>(marker_rect_storage);
	const Animation a = self.animation();
	Unit army = Unit(c, direct_at<id_list::object>(c, depth, the_unit_list(c), self.container()).as<Unit>());
	if (army && !static_cast<uint8_t>(civ3::direct_at<civ3::units::has_ability>(c, depth,
		army, static_cast<int32_t>(civ3::biq::UnitType::army))))
		army = Unit::none(c);
	const Sprite sprite = a.holds_art() ? direct_at<eng::flc_player_sprite>(c, depth, a.player()) : Sprite::none(c);
	int32_t x = a.x(), y = a.y();
	const bool zoomed = civ3::the_scenario(c).map_zoomed().get() != 0;
	if (civ3::direct_at<civ3::units::has_ability>(c, depth, self,
		static_cast<int32_t>(civ3::biq::UnitType::army)) &&
	    self.army_top_defender() != -1) {
		x += zoomed ? 20 : 40;
		if (a.kind() == 3 && a.unknown_20() == 2) y += zoomed ? -10 : -20;
	} else if (army && army.moving()) {
		x = army.animation().x();
		y = army.animation().y();
	}
	if (zoomed) {
		x /= 2;
		y /= 2;
	}
	x -= dx;
	y -= dy;
	const UiRect r = civ3::cast<UiRect>(c, self.screen_rect());
	{
		const int32_t left = sprite.origin_x() - sprite.width() / 2 + x, top = sprite.origin_y() - sprite.height() / 2 + y;
		r.left() = left;
		r.top() = top;
		r.right() = left + sprite.trimmed_width();
		r.bottom() = top + sprite.trimmed_height();
	}
	// A tile's width or height, asked of the map anew each time.
	const auto tile_size = [&](bool width) {
		const bool z = static_cast<uint8_t>(the_map(c).zoomed_at(c, depth)) != 0;
		return width ? (z ? 0x40 : 0x80) : (z ? 0x20 : 0x40);
	};
	if (civ3::the_main_screen(c).current_unit().get() == self || (the_game(c).preferences() & 0x800) || army) {
		const int32_t w = tile_size(true), h2 = tile_size(false) / 2, w2 = tile_size(true) / 2, h = tile_size(false);
		tile_rect.left() = x - w2;
		tile_rect.top() = y - h2;
		tile_rect.right() = x - w2 + w;
		tile_rect.bottom() = y - h2 + h;
		platform::rect::unite(civ3::rect_storage(c, r), civ3::rect_storage(c, r), civ3::rect_storage(c, tile_rect));
	}
	{
		const int32_t left = x - tile_size(true) / 4 + 4, top = y - tile_size(false) / 2 - 0x17;
		marker_rect.left() = left;
		marker_rect.top() = top;
		marker_rect.right() = left + 2;
		marker_rect.bottom() = top + 0x28;
		platform::rect::unite(civ3::rect_storage(c, r), civ3::rect_storage(c, r), civ3::rect_storage(c, marker_rect));
	}
	if (a.unknown_12c() & 1) {
		a.unknown_12c() = a.unknown_12c() & ~1;
		if (const Unit other = civ3::direct_at<civ3::ui::main_screen_unit_at>(c, depth,
			civ3::the_main_screen(c), self.x(), self.y(), self))
			platform::rect::unite(civ3::rect_storage(c, r), civ3::rect_storage(c, r), civ3::rect_storage(c, civ3::direct_at<civ3::ui::unit_frame_rect>(c,
				depth, other, dx, dy, 0)));
	}
	const biq::UnitType type = the_scenario(c).unit_types()[u32(self.type())];
	if (civ3::direct_at<civ3::biq::unit_type::has_ability>(c, depth,
		type, static_cast<int32_t>(civ3::biq::UnitType::army)) &&
	    self.army_top_defender() != -1) {
		if (const gaddr<void> top = the_unit_list(c).object(self.army_top_defender()))
			platform::rect::unite(civ3::rect_storage(c, r), civ3::rect_storage(c, r), civ3::rect_storage(c, civ3::direct_at<civ3::ui::unit_frame_rect>(c,
				depth, civ3::Unit(c, top.as<civ3::Unit>()), dx, dy, rest)));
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
void unit_draw(rc::Cpu& c, Unit self, Surface surface, int32_t dx, int32_t dy, uint32_t rest) {
	uint8_t colours_storage[0x40 * 3]{};
	// The palette's colours, where the original's frame has them, as their
	// address is passed on.
	constexpr uint32_t depth = 0xdc;
	const Bytes colours(c, civ3::local_view<uint8_t[0x40 * 3]>(colours_storage).ptr());
	if ((debug_bits(c, depth) & 1) == 1 && (clean_map_bits(c).get() & 0x10000)) return;
	const auto screen_player = civ3::the_main_screen(c).screen_player().get();
	const auto has = [&](uint32_t ability) {
		return static_cast<uint8_t>(direct_at<units::has_ability>(c, depth, self, ability)) != 0;
	};
	int32_t owner = self.owner();
	if ((debug_bits(c, depth) & reveal_all) != reveal_all && has(civ3::biq::UnitType::hidden_nationality) && screen_player != -1 && screen_player != 0 &&
	    screen_player != self.owner())
		owner = 0;
	if (self.group_move() && static_cast<uint8_t>(civ3::direct_at<civ3::units::escorters_any>(c, depth,
		self.escorters())))
		return;
	const Animation a = self.animation();
	const Palette palette = direct_at<eng::animation_player_palette>(c, depth, a, owner);
	if (has(civ3::biq::UnitType::army)) {
		// The owner's own colours, the first 16, four times over in the
		// palette's 0x40 to 0x7f.
		const Palette own = *player_palettes(c)[u32(player(c, u32(self.owner())).colour())];
		if (const JglPalette jgl = drawing_palette(c, own)) jgl.get_entries_at(c, depth, colours.ptr<uint8_t>(), 0u, 0x10u);
		repeat_colours(colours, 4);
		if (!palette.jgl_palette()) palette.make_palette_at(c, depth);
		drawing_palette(c, palette).set_entries_at(c, depth, colours.ptr<const uint8_t>(), 0x40u, 0x40u);
		if (self.army_top_defender() != -1) {
			civ3::direct_at<civ3::ui::unit_draw_army>(c, depth, self, surface, dx, dy, palette,
				rest);
			return;
		}
	}
	const bool zoomed = civ3::the_scenario(c).map_zoomed().get() != 0;
	int32_t x = a.x(), y = a.y();
	if (zoomed) {
		x /= 2;
		y /= 2;
	}
	y -= dy;
	x -= dx;
	const auto viewer = civ3::the_main_screen(c).screen_player().get();
	if (!static_cast<uint8_t>(direct_at<units::is_visible_to>(c, depth, self, viewer, 1u)) &&
	    (debug_bits(c, depth) & reveal_all) != reveal_all)
		return;
	const auto on_city = [&] {
		const Map map = the_map(c);
		const uint32_t index = (u32(map.width() >> 1) * u32(self.y()) + ((u32(self.x()) & 0xffff) >> 1)) & 0xffff;
		return static_cast<uint8_t>(direct_at<tile::has_city>(c, depth, direct_at<map::tile>(c, depth, map, index))) != 0;
	};
	const gaddr<Unit> current = civ3::the_main_screen(c).current_unit().get();
	if (!(the_game(c).preferences() & units_on_cities) && on_city() && current != self && !self.unknown_24e()) {
		if (!a.holds_art()) return;
		if (a.kind() < 3 || a.kind() > 6) return;
	}
	if ((the_game(c).preferences() & unit_ovals) && !on_city()) {
		// The oval's scale's and its last arguments, pushed before its
		// colour is asked.
		const Sprite s = zoomed ? art_assets::unit_oval_zoomed_out_sprite(c) : art_assets::unit_oval_sprite(c);
		const int32_t w = s.width(), h = s.height();
		const uint32_t colour = civ3::direct_at<civ3::players::civ_color>(c, depth + 0x10,
			civ3::player(c, u32(owner)));
		if (!zoomed)
			direct_at<eng::sprite_draw_keyed_scaled>(c, depth, s, surface, u32(x - (w >> 1)), u32(y - (h >> 1)), colour, 1u, 1u, 1u, Palette::none(c));
		else
			direct_at<eng::sprite_draw_keyed_scaled>(c, depth, s, surface, u32(x - (w >> 2)), u32(y - (h >> 2)), colour, 1u, 1u, 2u, Palette::none(c));
	}
	if (civ3::the_main_screen(c).current_unit().get() == self) {
		civ3::direct_at<civ3::ui::animator_draw_marker>(c, depth, civ3::the_animator(c), x, y);
		if (static_cast<uint8_t>(direct_at<units::can_perform_command>(c, depth, self, build_city)) && a.kind() == 1)
			civ3::direct_at<civ3::ui::main_screen_draw_city_site>(c, depth,
				civ3::the_main_screen(c));
	}
	// Its frame, its size asked anew for each half, drawn blended onto
	// `surface`, with the screen's under it where that has its key colour.
	const FlcPlayer flc = a.player();
	const auto sprite = [&](uint32_t at) { return direct_at<eng::flc_player_sprite>(c, at, flc); };
	const int32_t h = sprite(depth).height(), w = sprite(depth).width();
	const Surface screen = the_main_screen(c).surface();
	const gaddr<uint8_t> shades = civ3::the_scenario(c).explosion_palette().get();
	if (!zoomed)
		direct_at<eng::sprite_draw_blended>(c, depth, sprite(depth + 0x18), screen, surface, u32(x - w / 2), u32(y - h / 2), shades, palette);
	else
		direct_at<eng::sprite_draw_blended_scaled>(c, depth, sprite(depth + 0x24), screen, surface, u32(x - w / 4), u32(y - h / 4), 1u, 1u, 2u, shades, palette);
	// The health bar, with its stack's lines for a unit asked to be whose
	// move is not being animated (Unit::moving, 0x005cc3b1) and that is not
	// 0x24e's: the flag in the low byte of the frame's dword that holds the
	// palette, the rest of it pushed with it, as the original's call passes
	// it, though the bar reads only the flag.
	const bool framed = (rest & 0xff) && !self.moving() && !self.unknown_24e();
	const auto tile_size = [&](uint32_t at, bool width) {
		const bool z = static_cast<uint8_t>(the_map(c).zoomed_at(c, at)) != 0;
		return width ? (z ? 0x40 : 0x80) : (z ? 0x20 : 0x40);
	};
	const int32_t across = tile_size(depth, true) >> 2, down = tile_size(depth + 4, false) >> 1;
	direct_at<unit_draw_health_bar>(c, depth, self, surface, x - across, y - down, u32(framed));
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
void unit_draw_army(rc::Cpu& c, Unit self, Surface surface, int32_t dx, int32_t dy, Palette palette, uint32_t rest) {
	uint8_t colours_storage[0x40 * 3]{};
	// The colours, where the original's frame has them, as their address is
	// passed on.
	constexpr uint32_t depth = 0xf0;
	const Bytes colours(c, civ3::local_view<uint8_t[0x40 * 3]>(colours_storage).ptr());
	const Unit top(c, the_unit_list(c).object(self.army_top_defender()).as<Unit>());
	const Animation a = self.animation();
	const Animation at = self.moving() ? a : top.animation();
	const bool zoomed = civ3::the_scenario(c).map_zoomed().get() != 0;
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
		const auto screen_player = civ3::the_main_screen(c).screen_player().get();
		if (static_cast<uint8_t>(direct_at<units::has_ability>(c, depth, self, civ3::biq::UnitType::hidden_nationality)) && screen_player != -1 &&
		    screen_player != 0 && screen_player != self.owner())
			owner = 0;
	}
	// The defender's palette of the army's own owner either way: the
	// original pushes the owner it compared, not the 0 it keeps for the oval.
	const Palette top_palette = direct_at<eng::animation_player_palette>(c, depth, top.animation(), self.owner().get());
	const Palette first = *player_palettes(c)[u32(player(c, 0).colour())];
	if (const JglPalette jgl = drawing_palette(c, first)) jgl.get_entries_at(c, depth, colours.ptr<uint8_t>(), 0u, 0x10u);
	const int32_t size = self.army_size() >= 4 ? 4 : self.army_size();
	repeat_colours(colours, size);
	const Palette mine = palette;
	if (!mine.jgl_palette()) mine.make_palette_at(c, depth);
	drawing_palette(c, mine).set_entries_at(c, depth, colours.ptr<const uint8_t>(), 0x40u, u32(size) << 4);
	const auto viewer = civ3::the_main_screen(c).screen_player().get();
	if (!static_cast<uint8_t>(direct_at<units::is_visible_to>(c, depth, self, viewer, 1u)) &&
	    (debug_bits(c, depth) & reveal_all) != reveal_all)
		return;
	const auto on_city = [&] {
		const Map map = the_map(c);
		const uint32_t index = (u32(map.width() >> 1) * u32(self.y()) + ((u32(self.x()) & 0xffff) >> 1)) & 0xffff;
		return static_cast<uint8_t>(direct_at<tile::has_city>(c, depth, direct_at<map::tile>(c, depth, map, index))) != 0;
	};
	if (!(the_game(c).preferences() & units_on_cities) && on_city() && civ3::the_main_screen(c).current_unit().get() != self &&
	    (a.kind() < 3 || a.kind() > 6))
		return;
	if ((the_game(c).preferences() & unit_ovals) && !on_city()) {
		const Sprite s = zoomed ? art_assets::unit_oval_zoomed_out_sprite(c) : art_assets::unit_oval_sprite(c);
		const int32_t w = s.width(), h = s.height();
		const uint32_t colour = civ3::direct_at<civ3::players::civ_color>(c, depth + 0x10,
			civ3::player(c, u32(owner)));
		if (!zoomed)
			direct_at<eng::sprite_draw_keyed_scaled>(c, depth, s, surface, u32(tx - (w >> 1)), u32(ty - (h >> 1)), colour, 1u, 1u, 1u, Palette::none(c));
		else
			direct_at<eng::sprite_draw_keyed_scaled>(c, depth, s, surface, u32(tx - (w >> 2)), u32(ty - (h >> 2)), colour, 1u, 1u, 2u, Palette::none(c));
	}
	if (civ3::the_main_screen(c).current_unit().get() == self)
		civ3::direct_at<civ3::ui::animator_draw_marker>(c, depth, civ3::the_animator(c), tx, ty);
	// The army's frame and then its defender's, each its size asked anew
	// for each half, drawn blended onto `surface`, with the screen's under it
	// where that has its key colour.
	const Surface screen = the_main_screen(c).surface();
	const auto draw = [&](Animation an, int32_t px, int32_t py, Palette with) {
		const FlcPlayer flc = an.player();
		const auto sprite = [&](uint32_t d) { return direct_at<eng::flc_player_sprite>(c, d, flc); };
		const int32_t h = sprite(depth).height(), w = sprite(depth).width();
		const gaddr<uint8_t> shades = civ3::the_scenario(c).explosion_palette().get();
		if (!zoomed)
			direct_at<eng::sprite_draw_blended>(c, depth, sprite(depth + 0x18), screen, surface, u32(px - w / 2), u32(py - h / 2), shades, with);
		else
			direct_at<eng::sprite_draw_blended_scaled>(c, depth, sprite(depth + 0x24), screen, surface, u32(px - w / 4), u32(py - h / 4), 1u, 1u, 2u, shades, with);
	};
	draw(a, x, y, mine);
	draw(top.animation(), tx, ty, top_palette);
	const auto tile_size = [&](uint32_t d, bool width) {
		const bool z = static_cast<uint8_t>(the_map(c).zoomed_at(c, d)) != 0;
		return width ? (z ? 0x40 : 0x80) : (z ? 0x20 : 0x40);
	};
	const int32_t across = tile_size(depth, true) >> 2, down = tile_size(depth + 4, false) >> 1;
	direct_at<unit_draw_health_bar>(c, depth, self, surface, tx - across, ty - down, rest);
}

// The unit drawn still in `box` on `surface` (0x005cca00): its idle art
// attached and decoded facing direction 2 as mirrored (unit_art_mirror's),
// centred in the box by its trimmed size and its origin, in the
// screen player's colours as its idle animation has them (its kind made
// idle for the asking), and an army's with its owner's colours in the
// palette's 0x40 to 0x7f.
void unit_draw_still(rc::Cpu& c, Unit self, Surface surface, gaddr<int32_t> box) {
	uint8_t colours_storage[0x40 * 3]{};
	// The colours, where the original's frame has them, as their address is
	// passed on.
	constexpr uint32_t depth = 0xd0;
	const Bytes colours(c, civ3::local_view<uint8_t[0x40 * 3]>(colours_storage).ptr());
	const Animation a = self.animation();
	const FlcPlayer flc = a.player();
	const UnitTypeArt art(c, a.info().get().as<UnitTypeArt>());
	const Flc idle = *art.flcs().items<gaddr<Flc>>()[Animation::idle];
	direct_at<eng::flc_player_attach>(c, depth, flc, idle, 0u);
	direct_at<eng::flc_player_decode>(c, depth, flc, unit_art_mirror(c)[2].get(), 1u, Sprite::none(c));
	const Sprite sprite = direct_at<eng::flc_player_sprite>(c, depth, flc);
	const int32_t kind = a.kind();
	a.kind() = 1;
	const Palette palette = direct_at<eng::animation_player_palette>(c, depth, a, the_main_screen(c).screen_player().get());
	a.kind() = kind;
	if (static_cast<uint8_t>(direct_at<units::has_ability>(c, depth, self, civ3::biq::UnitType::army))) {
		const Palette own = *player_palettes(c)[u32(player(c, u32(self.owner())).colour())];
		if (const JglPalette jgl = drawing_palette(c, own)) jgl.get_entries_at(c, depth, colours.ptr<uint8_t>(), 0u, 0x10u);
		repeat_colours(colours, 4);
		if (!palette.jgl_palette()) palette.make_palette_at(c, depth);
		drawing_palette(c, palette).set_entries_at(c, depth, colours.ptr<const uint8_t>(), 0x40u, 0x40u);
	}
	const UiRect rect = UiRect(c, box.as<UiRect>());
	const int32_t y = (rect.bottom() - rect.top()) / 2 - sprite.origin_y() - sprite.trimmed_height() / 2 + rect.top();
	const int32_t x = (rect.right() - rect.left()) / 2 - sprite.origin_x() - sprite.trimmed_width() / 2 + rect.left();
	const Surface target = surface;
	direct_at<eng::sprite_draw_blended>(c, depth, sprite, target, target, u32(x), u32(y),
	                                    the_scenario(c).explosion_palette().get(), palette);
}

} // namespace civ3::ui

CIV3_ADAPTER(unit_draw_still, civ3::ui::unit_draw_still);
CIV3_ADAPTER(unit_draw_army, civ3::ui::unit_draw_army);
CIV3_ADAPTER(unit_draw, civ3::ui::unit_draw);
CIV3_ADAPTER(unit_frame_rect, civ3::ui::unit_frame_rect);
