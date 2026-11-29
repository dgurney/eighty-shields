// The marks drawn beside a unit on the map: its strength bar, its moves'
// light and the lines of the units stacked with it.

#include "civ3/guest/frame.h"
#include "civ3/engine/state.h"
#include "civ3/game/scenario.h"
#include "civ3/engine/flc.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/game.h"
#include "civ3/game/id_list.h"
#include "civ3/game/map.h"
#include "civ3/game/tile.h"
#include "civ3/game/unit.h"
#include "civ3/guest/override.h"
#include "civ3/ui/main_screen.h"
#include "civ3/ui/regions.h"
#include "civ3/ui/unit_draw.h"

#include <string_view>

#include "civ3/engine/drawing.h"
#include "civ3/engine/sprites.h"
#include "civ3/game/clamp.h"
#include "civ3/ui/art_assets.h"
#include "civ3/game/state.h"
#include "civ3/ui/state.h"

namespace civ3::ui {

namespace {

// jgl's IsRGB565 (jgl/include/jgl/surface.h), which picks each colour's
// form: 1 for RGB565, else RGB555. The top bit makes it a colour, not a
// palette index.
constexpr uint32_t black = 0x80000000u;

struct Colour {
	uint32_t rgb565, rgb555;
};
constexpr Colour green{0x800007e0u, 0x800003e0u}, yellow{0x8000ffe0u, 0x80007fe0u}, red{0x8000f800u, 0x80007c00u},
                 white{0x8000ffffu, 0x80007fffu};

uint32_t colour(Colour k) {
	return the_jgl()->is_rgb565() == 1 ? k.rgb565 : k.rgb555;
}

void put_rect(UiRect r, int32_t left, int32_t top, int32_t right, int32_t bottom) {
	r.left() = left;
	r.top() = top;
	r.right() = right;
	r.bottom() = bottom;
}

// The type the original shifts its marks left for, by its Civilopedia entry,
// outside the scenario setup kind 2.
constexpr std::string_view shifted_type = "PRTO_Mech_Infantry";

} // namespace

// The light of the moves left (0x005ba670), for a unit of the screen's
// player only, drawn at (x, y): the third of movement_led_sprites for none
// left where its move is not being animated, the second for some, and the
// first for all of them.
void unit_draw_moves_led(Unit self, Surface surface, int32_t x, int32_t y) {
	const auto mine = [&] { return self.owner() == civ3::the_main_screen().screen_player().get(); };
	const auto led = [&](uint32_t k) {
		engine::sprite_draw(art_assets::movement_led_sprites()[k], surface, static_cast<uint32_t>(x), static_cast<uint32_t>(y), Palette::none());
	};
	if (mine()) {
		const int32_t used = self.moves_used();
		const int32_t left = static_cast<int32_t>(static_cast<uint32_t>(units::max_move_points(self)) - static_cast<uint32_t>(used));
		if ((left < 0 || left == 0) && !self.moving()) return led(2);
	}
	if (mine()) {
		const int32_t used = self.moves_used();
		const int32_t left = static_cast<int32_t>(static_cast<uint32_t>(units::max_move_points(self)) - static_cast<uint32_t>(used));
		const int32_t clamped = left < 0 ? 0 : left > 9999 ? 9999 : left;
		if (clamped != units::max_move_points(self)) return led(1);
	}
	if (mine()) led(0);
}

// The unit's marks at (x, y) on `surface` (0x005ba750), but for a unit in
// an army: for a unit with strength, its bar in black, its hit points left
// in steps of its colour (green while a third or less of them is lost, then
// yellow, then red, and red with one left), framed in white for a fortified
// land unit off the water with moves left (or in an army whose bonus of
// fortification is above 0), where the scenario's bonus is; the light of its
// moves above the bar; and with `stack`, a line for each unit stacked with
// it that the screen shows, up to eight, where there are two or more.
void unit_draw_health_bar(Unit self, Surface surface, int32_t x, int32_t y, uint32_t stack) {
	// The tile's next unit, the bar and its step, where the original's frame
	// has them, as their addresses are passed on.
	civ3::storage_t<int32_t> next_storage{};
	Local<int32_t> next = civ3::local_view<int32_t>(next_storage);
	const Surface dest = surface;
	civ3::storage_t<UiRect> step_storage{};
	civ3::storage_t<UiRect> bar_storage{};
	const UiRect bar = civ3::local_view<UiRect>(bar_storage), step = civ3::local_view<UiRect>(step_storage);
	const IdList units = the_unit_list();
	const auto army = [&] {
		const Unit a(units.object(self.container()).as<Unit>());
		return a && units::has_ability(a, biq::UnitType::army) ? a : Unit::none();
	};
	if (army()) return;
	const biq::UnitType type = civ3::the_scenario().unit_types()[self.type()];
	if (!game::has_setup_kind(the_game(), 2) && type.civilopedia_entry().view() == shifted_type) x -= 4;
	const int32_t most = units::max_hit_points(self);
	const int32_t hp_left = clamp_int(static_cast<int32_t>(static_cast<uint32_t>(units::max_hit_points(self)) - static_cast<uint32_t>(self.damage())), 0, 9999);
	int32_t per = 5;
	if (5 * most - 1 > 0x28) {
		per = 0x29 / most;
		if (per < 2) per = 2;
	}
	int32_t height = per * most - 1;
	if (height > 0x28) height = 0x28;
	{
		const int32_t top = y - height + 0x18;
		put_rect(bar, x + 6, top, x + 8, top + height);
	}
	// The bar's sides are read back from guest memory after the fills it is
	// passed to, as the original reads them.
	if (units::attack_strength(self) > 0 || units::defence_strength(self) > 0) {
		the_jgl()->is_rgb565();
		engine::surface_fill_rect(dest, bar.as<Clip>(), black);
		put_rect(step, bar.left(), bar.top(), bar.right(), bar.bottom());
		const int32_t damage = self.damage();
		uint32_t fill = 3 * damage < most || damage == 0 ? colour(green)
		                : 3 * damage < 2 * most      ? colour(yellow)
		                                             : colour(red);
		if (most - damage <= 1) fill = colour(red);
		for (int32_t n = hp_left < 0x14 ? hp_left : 0x14; n > 0; --n) {
			step.top() = step.bottom() - per + 1;
			engine::surface_fill_rect(dest, step.as<Clip>(), fill);
			step.bottom() -= per;
		}
		int32_t bonus = 0;
		if (const Unit a = army()) {
			bonus = units::fortification_bonus(a);
		} else if (type.unit_class() == biq::UnitType::land) {
			const Tile t = map::tile_at(self.x(), self.y());
			if (!static_cast<uint8_t>(t.is_water()) && self.state() == Unit::fortified &&
			    units::moves_left(self) > 0)
				bonus = static_cast<int32_t>(static_cast<uint32_t>(civ3::the_scenario().rules().fortification_defence_bonus().get()));
		}
		if (bonus > 0) {
			const uint32_t frame = colour(white);
			engine::surface_draw_frame(dest, static_cast<uint32_t>(bar.left() - 1), static_cast<uint32_t>(bar.top() - 1), static_cast<uint32_t>(bar.right()), static_cast<uint32_t>(bar.bottom()), frame, frame);
		}
	}
	const Sprite led = art_assets::movement_led_sprites()[1];
	unit_draw_moves_led(self, surface, (bar.left() - led.trimmed_width() + bar.right()) / 2, bar.top() - led.height());
	if (!static_cast<uint8_t>(stack)) return;
	const Map map = the_map();
	const int32_t ux = self.x(), uy = self.y();
	int32_t id = -1;
	if (map::in_bounds(map, ux, uy)) {
		const uint32_t index = (static_cast<uint32_t>(map.width() >> 1) * static_cast<uint32_t>(uy) + ((static_cast<uint32_t>(ux) & 0xffff) >> 1)) & 0xffff;
		const Tile t = map::tile(map, index);
		id = tile_units::get(the_tile_units(), static_cast<int32_t>(t.get_unit()), next.ptr());
	}
	if (id == -1) return;
	int32_t count = 1;
	const TileUnits list = the_tile_units();
	for (int32_t slot = next; id != -1;) {
		const Unit other(units.object(id).as<Unit>());
		if (other && other != self && !main_screen_hides_unit(civ3::the_main_screen(), other)) ++count;
		if (list.slots().get() && slot >= 0 && slot <= list.last()) {
			const TileUnitSlot s = list.slots()[slot];
			slot = s.next();
			id = s.unit();
		} else {
			slot = -1;
			id = list.no_unit();
		}
		next = slot;
	}
	if (count > 8) count = 8;
	else if (count <= 1) return;
	for (int32_t k = 0, ly = y + 0x1a; k < count; ++k, ly += 2)
		engine::surface_draw_line(dest, static_cast<uint32_t>(x + 5), static_cast<uint32_t>(ly), static_cast<uint32_t>(x + 8), static_cast<uint32_t>(ly), colour(white));
}

} // namespace civ3::ui

