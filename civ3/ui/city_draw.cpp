// A city's parts as the screens draw them (civ3/include/civ3/ui/city_draw.h).

#include "civ3/engine/files.h"
#include "civ3/game/clamp.h"
#include "civ3/guest/bytes.h"
#include "civ3/guest/frame.h"
#include "civ3/ui/interface_art.h"
#include "civ3/engine/native/sprites.h"
#include "civ3/game/scenario.h"
#include "civ3/ui/city_draw.h"

#include "civ3/engine/flc.h"
#include "civ3/game/biq/citizen.h"
#include "civ3/game/biq/civilization.h"
#include "civ3/game/biq/government.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/id_list.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/tile.h"
#include "civ3/game/unit.h"
#include "civ3/guest/override.h"
#include "civ3/ui/advisor_military_text.h"
#include "civ3/ui/city_form.h"
#include "civ3/ui/scenario_art.h"
#include "civ3/ui/unit_draw.h"

namespace {
namespace source_literals {

CIV3_LITERAL(citizen_head_width, int32_t, 49);

} // namespace source_literals
} // namespace

namespace civ3::ui {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

// The sprites of domestic_icons that the city's drawing takes, by their
// index (advisor_domestic.cpp's luxury_icon is the 11th): a citizen's
// luxury, construction, tax, science and corruption, and a shield wasted
// and kept.
enum DomesticIcon : uint32_t {
	shield_icon = 3,
	wasted_shield_icon = 4,
	luxury_icon = 11,
	construction_icon = 12,
	tax_icon = 13,         // tourism_icon
	science_icon = 15,
	corruption_icon = 16,  // maintenance_icon
};
Sprite domestic_icon(const rc::Cpu& c, DomesticIcon k) { return domestic_icons(c)[k]; }

// The step between `count` icons `width` wide in `room`: the width, or
// where they would overflow it, what fits them, at least 1 and at most the
// width.
int32_t squeezed(int32_t count, int32_t width, int32_t room, const auto& clamp) {
	if (count < 2 || count * width <= room) return width;
	return clamp((room - width) / (count - 1), 1, width);
}

// v in [lo, hi], lo where hi is below it, as the original inlines clamp_int.
int32_t clamped(int32_t v, int32_t lo, int32_t hi) { return hi < lo || v < lo ? lo : v > hi ? hi : v; }

// The map's tile at (x, y), its index as the original computes it inline.
int32_t tile_index(const Map& map, int32_t x, int32_t y) {
	return static_cast<int32_t>((u32(map.width() >> 1) * u32(y) + ((u32(x) & 0xffff) >> 1)) & 0xffff);
}

// The citizen in slot `i` of the city's list, as the original inlines the
// lookup (IdList::object).
Citizen citizen_in(const rc::Cpu& c, City city, int32_t i) { return {c, city.citizens().object(i).as<Citizen>()}; }

} // namespace

void city_draw_citizens(rc::Cpu& c, City self, Surface surface, UiRect rect, uint8_t compact) {
	// The colours of a head's palette, where the original's frame has them;
	// the calls go below it.
	constexpr uint32_t depth = 0x32c;
	civ3::storage_t<uint8_t[0x40 * 3]> colours_storage{};
	const auto colours = civ3::local_view<uint8_t[0x40 * 3]>(colours_storage);
	const int32_t head = ::source_literals::citizen_head_width.get();
	const int32_t step = squeezed(self.population().size() + 4, head, rect.right() - rect.left(), [&](int32_t v, int32_t lo, int32_t hi) {
		return direct_at<clamp_int>(c, depth, v, lo, hi);
	});
	const Player owner = player(c, self.owner());
	const Ptr<biq::Civilization> civilizations = civ3::the_scenario(c).civilizations();
	int32_t at = 0;
	for (int32_t mood = Citizen::happy; mood <= Citizen::specialist; ++mood) {
		bool any = false;
		for (int32_t i = 0; i <= self.citizens().last(); ++i) {
			const Citizen citizen = citizen_in(c, self, i);
			if (!citizen || citizen.mood() != mood) continue;
			any = true;
			const biq::Civilization civ = civilizations[u32(citizen.race())];
			const Sprite sprite = direct_at<citizen_head_sprite>(c, depth, the_citizen_art(c),
				u32(owner.era()), u32(citizen.worker_type()), u32(citizen.mood()),
				u32(citizen.unknown_12c()), u32(civ.culture_group()));
			const auto race_owner = static_cast<uint32_t>(civ3::direct_at<civ3::biq::civilization::player>(c, depth,
				civ));
			recolour_icon(c, depth, player_palette(c, player(c, race_owner).colour()), sprite, colours.ptr());
			const int32_t x = rect.left() + at;
			direct_at<engine::sprite_draw>(c, depth, sprite, surface, u32(x), u32((rect.bottom() - rect.top() - head) / 2 + rect.top()), Palette::none(c));
			if (!compact && !citizen.status()) {
				// A row of each kind's icons, half an icon apart, a quarter of
				// the rectangle's height above its bottom.
				const auto row = [&](DomesticIcon k, int32_t n) {
					const Sprite icon = domestic_icon(c, k);
					for (int32_t j = 0; j < n; ++j) {
						const int32_t y = rect.bottom() - (rect.bottom() - rect.top()) / 4;
						direct_at<engine::sprite_draw>(c, depth, icon, surface, u32(icon.width() / 2 * j + x), u32(y), Palette::none(c));
					}
				};
				const biq::Citizen kind = civ3::the_scenario(c).citizens()[u32(citizen.worker_type())];
				row(luxury_icon, kind.luxury());
				row(science_icon, kind.research());
				row(tax_icon, kind.tax());
				if (self.order().type() == City::improvement) row(construction_icon, kind.construction());
				row(corruption_icon, kind.corruption());
			}
			at += step;
		}
		if (any) at += step;
	}
}

int32_t city_citizen_at(rc::Cpu& c, City self, int32_t x, int32_t y, UiRect rect) {
	if (x < rect.left() || rect.right() < x || rect.bottom() < y || y < rect.top()) return -1;
	const int32_t heads = self.population().size() + 4;
	const int32_t step = squeezed(heads, ::source_literals::citizen_head_width.get(), rect.right() - rect.left(),
	                              clamped);
	int32_t column = (x - rect.left()) / step;
	if (column >= heads || column < 0) return -1;
	// The heads to the column, counting a gap after each mood's group.
	int32_t found = -1;
	for (int32_t mood = Citizen::happy; mood <= Citizen::specialist; ++mood) {
		bool any = false;
		for (int32_t i = 0; i <= self.citizens().last() && found == -1; ++i) {
			const Citizen citizen = citizen_in(c, self, i);
			if (!citizen || citizen.mood() != mood) continue;
			any = true;
			if (column-- == 0) found = citizen.index();
		}
		if (any) --column;
	}
	return found;
}

void city_draw_production_income_icons(rc::Cpu& c, City self, Surface surface, UiRect rect) {
	constexpr uint32_t depth = 0x14;
	const Sprite shield = domestic_icon(c, shield_icon), wasted = domestic_icon(c, wasted_shield_icon);
	const auto waste = [&] { return self.yields()[City::shield_waste].get(); };
	const auto kept = [&] { return self.yields()[City::shields_net].get(); };
	const int32_t step = squeezed(waste() + kept() + 2, shield.width(), rect.right() - rect.left(),
	                              clamped);
	const int32_t y = rect.top() + 8;
	int32_t at = 0;
	for (int32_t k = 0; k < waste() + kept(); ++k, at += step) {
		if (k < waste()) {
			direct_at<engine::sprite_draw>(c, depth, wasted, surface, u32(rect.left() + at), u32(y), Palette::none(c));
			continue;
		}
		// Where nothing is squeezed, the kept shields end at the right.
		if (k == waste() && step == shield.width()) at = rect.right() - (kept() + 2) * step - rect.left();
		direct_at<engine::sprite_draw>(c, depth, shield, surface, u32(rect.left() + 2 * step + at), u32(y), Palette::none(c));
	}
}

bool city_draw_units(rc::Cpu& c, City self, Surface surface, UiRect rect, int32_t skip, gaddr<int32_t> drawn_at,
                     int32_t compact, gaddr<int32_t> more) {
	// The walk's next unit and the colours of an icon's palette, where the
	// original's frame has them; the calls go below them.
	constexpr uint32_t depth = 0x330;
	civ3::storage_t<int32_t> stack_storage{};
	const units::Stack stack{c, civ3::local_view<int32_t>(stack_storage).ptr()};
	civ3::storage_t<uint8_t[0x40 * 3]> colours_storage{};
	const auto colours = civ3::local_view<uint8_t[0x40 * 3]>(colours_storage);
	const Local<int32_t> more_count = deref(c, more);
	military::get_font(c, depth, 8);
	military::style_gold(c, depth, surface);
	bool any_more = false;
	int32_t police = 0, count = 0, at = 0;
	const int32_t limit =
	    civ3::the_scenario(c).governments()[u32(player(c, self.owner()).government())].military_police_limit();
	const int32_t x = self.x(), y = self.y();
	const Map map = the_map(c);
	if (direct_at<map::in_bounds>(c, depth, map, x, y)) {
		const Tile tile = direct_at<map::tile>(c, depth, map, tile_index(map, x, y));
		for (int32_t id = stack.first(tile, depth); id != -1; id = stack.after()) {
			const Unit unit(c, the_unit_list(c).object(id).as<Unit>());
			if (!unit) continue;
			if (compact == 1 && static_cast<uint8_t>(civ3::direct_at<civ3::units::is_leader>(c, depth,
				unit))) continue;
			const auto index = static_cast<uint32_t>(civ3::direct_at<civ3::units::icon_index>(c, depth, unit.type(), unit.owner(),
				u32(unit.leader_kind())));
			const Sprite icon = the_unit_icons(c)[index];
			const biq::UnitType type = civ3::the_scenario(c).unit_types()[u32(unit.type())];
			bool polices = false;
			if (type.unit_class() == biq::UnitType::land &&
			    (direct_at<units::attack_strength>(c, depth, unit) > 0 || direct_at<units::defence_strength>(c, depth, unit) > 0) &&
			    police < limit) {
				++police;
				polices = true;
			}
			if (count < skip) {
				any_more = true;
				more_count.set(more_count.get() + 1);
			} else if (at + 0x20 > rect.right() - rect.left()) {
				more_count.set(more_count.get() + 1);
				if (drawn_at) deref(c, drawn_at).set(-1);
				any_more = true;
			} else {
				const int32_t left = rect.left() + at;
				const int32_t top = rect.top() + (compact ? (rect.bottom() - icon.height() - rect.top()) / 2 : 0);
				if (polices) direct_at<engine::sprite_draw>(c, depth, happy_icon(c), surface, u32(left + 10), u32(top - 10), Palette::none(c));
				recolour_icon(c, depth, player_palette(c, player(c, self.owner()).colour()), icon, colours.ptr());
				direct_at<engine::sprite_draw>(c, depth, icon, surface, u32(left), u32(top), Palette::none(c));
				if (!compact) direct_at<unit_draw_health_bar>(c, depth, unit, surface, left - 6, top, false);
				temp_str(c).bytes()[0] = 0;
				at += 0x20;
			}
			++count;
		}
	}
	if (drawn_at) deref(c, drawn_at).set(at);
	return any_more;
}

} // namespace civ3::ui

CIV3_ADAPTER(city_draw_citizens, civ3::ui::city_draw_citizens);
CIV3_ADAPTER(city_citizen_at, civ3::ui::city_citizen_at);
CIV3_ADAPTER(city_draw_production_income_icons, civ3::ui::city_draw_production_income_icons);
CIV3_ADAPTER(city_draw_units, civ3::ui::city_draw_units);
