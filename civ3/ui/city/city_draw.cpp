// A city's parts as the screens draw them (civ3/include/civ3/ui/city_draw.h).

#include "civ3/engine/files.h"
#include "civ3/engine/state.h"
#include "civ3/game/clamp.h"
#include "civ3/globals.h"
#include "civ3/ui/interface_art.h"
#include "civ3/engine/sprites.h"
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
#include "civ3/exe_names.h"
#include "civ3/ui/advisor_military_text.h"
#include "civ3/ui/city_form.h"
#include "civ3/ui/scenario_art.h"
#include "civ3/ui/unit_draw.h"
#include "civ3/game/state.h"
#include "civ3/ui/state.h"

#include <algorithm>

namespace {
namespace source_literals {

CIV3_LITERAL(citizen_head_width, int32_t, 49);

} // namespace source_literals
} // namespace

namespace civ3::ui {

namespace {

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
Sprite* domestic_icon(DomesticIcon k) { return &domestic_icons()[k]; }

// The step between `count` icons `width` wide in `room`: the width, or
// where they would overflow it, what fits them, at least 1 and at most the
// width.
int32_t squeezed(int32_t count, int32_t width, int32_t room, const auto& clamp) {
	if (count < 2 || count * width <= room) return width;
	return clamp((room - width) / (count - 1), 1, width);
}

// v in [lo, hi], lo where hi is below it, as the original inlines clamp_int.

// The map's tile at (x, y), its index as the original computes it inline.

// The citizen in slot `i` of the city's list, as the original inlines the
// lookup (IdList::object).
Citizen* citizen_in(City* city, int32_t i) { return static_cast<Citizen*>(city->citizens.object(i)); }

} // namespace

void city_draw_citizens(City* self, Surface* surface, UiRect* rect, uint8_t compact) {
	// The colours of a head's palette, where the original's frame has them;
	// the calls go below it.
	uint8_t colours_storage[0x40 * 3]{};
	const auto colours = colours_storage;
	const int32_t head = ::source_literals::citizen_head_width.get();
	const int32_t step = squeezed(self->population.size + 4, head, rect->right - rect->left, [&](int32_t v, int32_t lo, int32_t hi) {
		return clamp_int(v, lo, hi);
	});
	Player* owner = player(civ3::game_state, self->owner);
	biq::Civilization* civilizations = civ3::the_scenario().civilizations;
	int32_t at = 0;
	for (int32_t mood = Citizen::happy; mood <= Citizen::specialist; ++mood) {
		bool any = false;
		for (int32_t i = 0; i <= self->citizens.last; ++i) {
			Citizen* citizen = citizen_in(self, i);
			if (!citizen || citizen->mood != mood) continue;
			any = true;
			biq::Civilization* civ = &civilizations[citizen->race];
			Sprite* sprite = the_citizen_art().head_sprite(static_cast<uint32_t>(owner->era), static_cast<uint32_t>(citizen->worker_type), static_cast<uint32_t>(citizen->mood), static_cast<uint32_t>(citizen->unknown_12c), static_cast<uint32_t>(civ->culture_group));
			const auto race_owner = static_cast<uint32_t>(civ->player(civ3::game_state));
			recolour_icon(player_palette(player(civ3::game_state, race_owner)->colour), sprite, colours);
			const int32_t x = rect->left + at;
			sprite->draw(surface, static_cast<uint32_t>(x), static_cast<uint32_t>((rect->bottom - rect->top - head) / 2 + rect->top), nullptr);
			if (!compact && !citizen->status) {
				// A row of each kind's icons, half an icon apart, a quarter of
				// the rectangle's height above its bottom.
				const auto row = [&](DomesticIcon k, int32_t n) {
					Sprite* icon = domestic_icon(k);
					for (int32_t j = 0; j < n; ++j) {
						const int32_t y = rect->bottom - (rect->bottom - rect->top) / 4;
						icon->draw(surface, static_cast<uint32_t>(icon->width / 2 * j + x), static_cast<uint32_t>(y), nullptr);
					}
				};
				biq::Citizen* kind = &civ3::the_scenario().citizens[citizen->worker_type];
				row(luxury_icon, kind->luxury);
				row(science_icon, kind->research);
				row(tax_icon, kind->tax);
				if (self->order.type == City::improvement) row(construction_icon, kind->construction);
				row(corruption_icon, kind->corruption);
			}
			at += step;
		}
		if (any) at += step;
	}
}

int32_t city_citizen_at(City* self, int32_t x, int32_t y, UiRect* rect) {
	if (x < rect->left || rect->right < x || rect->bottom < y || y < rect->top) return -1;
	const int32_t heads = self->population.size + 4;
	const int32_t step = squeezed(heads, ::source_literals::citizen_head_width.get(), rect->right - rect->left,
	                              civ3::clamp_int);
	int32_t column = (x - rect->left) / step;
	if (column >= heads || column < 0) return -1;
	// The heads to the column, counting a gap after each mood's group.
	int32_t found = -1;
	for (int32_t mood = Citizen::happy; mood <= Citizen::specialist; ++mood) {
		bool any = false;
		for (int32_t i = 0; i <= self->citizens.last && found == -1; ++i) {
			Citizen* citizen = citizen_in(self, i);
			if (!citizen || citizen->mood != mood) continue;
			any = true;
			if (column-- == 0) found = citizen->index;
		}
		if (any) --column;
	}
	return found;
}

void city_draw_production_income_icons(City* self, Surface* surface, UiRect* rect) {
	Sprite* shield = domestic_icon(shield_icon), *wasted = domestic_icon(wasted_shield_icon);
	const auto waste = [&] { return self->yields[City::shield_waste]; };
	const auto kept = [&] { return self->yields[City::shields_net]; };
	const int32_t step = squeezed(waste() + kept() + 2, shield->width, rect->right - rect->left,
	                              civ3::clamp_int);
	const int32_t y = rect->top + 8;
	int32_t at = 0;
	for (int32_t k = 0; k < waste() + kept(); ++k, at += step) {
		if (k < waste()) {
			wasted->draw(surface, static_cast<uint32_t>(rect->left + at), static_cast<uint32_t>(y), nullptr);
			continue;
		}
		// Where nothing is squeezed, the kept shields end at the right.
		if (k == waste() && step == shield->width) at = rect->right - (kept() + 2) * step - rect->left;
		shield->draw(surface, static_cast<uint32_t>(rect->left + 2 * step + at), static_cast<uint32_t>(y), nullptr);
	}
}

bool city_draw_units(City* self, Surface* surface, UiRect* rect, int32_t skip, int32_t* drawn_at, int32_t compact, int32_t* more) {
	// The walk's next unit and the colours of an icon's palette, where the
	// original's frame has them; the calls go below them.
	int32_t stack_storage{};
	const units::Stack stack{&stack_storage};
	uint8_t colours_storage[0x40 * 3]{};
	const auto colours = colours_storage;
	int32_t& more_count = (*more);
	military::get_font(8);
	military::style_gold(surface);
	bool any_more = false;
	int32_t police = 0, count = 0, at = 0;
	const int32_t limit =
	    civ3::the_scenario().governments[player(civ3::game_state, self->owner)->government].military_police_limit;
	const int32_t x = self->x, y = self->y;
	Map* map = &the_map();
	if (map->in_bounds(x, y)) {
		Tile* tile = map->tile_at(civ3::game_state, x, y);
		for (int32_t id = stack.first(civ3::game_state, tile); id != -1; id = stack.after(civ3::game_state)) {
			Unit* unit(static_cast<Unit*>(the_unit_list().object(id)));
			if (!unit) continue;
			if (compact == 1 && static_cast<uint8_t>(unit->is_leader(civ3::game_state))) continue;
			const auto index = static_cast<uint32_t>(civ3::units::icon_index(civ3::game_state, unit->type, unit->owner, static_cast<uint32_t>(unit->leader_kind)));
			Sprite* icon = &the_unit_icons()[static_cast<int32_t>(index)];
			biq::UnitType* type = &civ3::the_scenario().unit_types[unit->type];
			bool polices = false;
			if (type->unit_class == biq::UnitType::land &&
			    (unit->attack_strength(civ3::game_state) > 0 || unit->defence_strength(civ3::game_state) > 0) &&
			    police < limit) {
				++police;
				polices = true;
			}
			if (count < skip) {
				any_more = true;
				more_count = more_count + 1;
			} else if (at + 0x20 > rect->right - rect->left) {
				more_count = more_count + 1;
				if (drawn_at) (*drawn_at) = -1;
				any_more = true;
			} else {
				const int32_t left = rect->left + at;
				const int32_t top = rect->top + (compact ? (rect->bottom - icon->height - rect->top) / 2 : 0);
				if (polices) happy_icon().draw(surface, static_cast<uint32_t>(left + 10), static_cast<uint32_t>(top - 10), nullptr);
				recolour_icon(player_palette(player(civ3::game_state, self->owner)->colour), icon, colours);
				icon->draw(surface, static_cast<uint32_t>(left), static_cast<uint32_t>(top), nullptr);
				if (!compact) unit_draw_health_bar(unit, surface, left - 6, top, false);
				temp_str()[0] = 0;
				at += 0x20;
			}
			++count;
		}
	}
	if (drawn_at) (*drawn_at) = at;
	return any_more;
}

// The city's HUD icons, drawn on `surface` at (x, y), each kept with where
// it is: for the screen's player's city its intelligence agency's (as
// has_hud_icon's), and for its capital the capital's and, where its
// espionage of kind 1 can act, the embassy's; for another's capital, the
// spy's where the screen's player has one there, the capital's, and the
// embassy's where it has one and is at peace with the owner.
void draw_hud_icon(City* city, Surface* surface, int32_t x, int32_t y) {
	constexpr int32_t spy_icon = 0, capital_icon = 1, embassy_icon = 2;
	for (uint32_t k = 0; k < 9; ++k) city->hud_icons[k] = -1;
	city->hud_drawn = 0;
	int32_t icons[3];
	int32_t n = 0;
	const int32_t owner = city->owner, screen = civ3::the_main_screen().screen_player;
	Player* p = player(civ3::game_state, owner);
	const auto capital = [&] { return city->id == civ3::player(civ3::game_state, owner)->capital; };
	Player* viewer = civ3::player(civ3::game_state, screen);
	if (owner == screen) {
		if (p->count_wonders_with_small_flag(civ3::game_state, biq::Building::allows_spy_missions, city) > 0 &&
		    p->espionage_record(1)->can_run_mission(civ3::game_state))
			icons[n++] = spy_icon;
		if (capital()) {
			icons[n++] = capital_icon;
			if (p->espionage_record(0)->can_run_mission(civ3::game_state)) icons[n++] = embassy_icon;
		}
	} else if (capital()) {
		if (viewer->spy[owner]) icons[n++] = spy_icon;
		icons[n++] = capital_icon;
		if (viewer->embassy[owner] && !viewer->at_war[owner]) icons[n++] = embassy_icon;
	}
	for (int32_t i = 0; i < n; ++i) {
		art_assets::city_icon_sprites()[icons[i]].draw(surface, static_cast<uint32_t>(x), static_cast<uint32_t>(y), nullptr);
		city->hud_icons[3 * i] = icons[i];
		city->hud_icons[3 * i + 1] = x;
		city->hud_icons[3 * i + 2] = y;
		city->hud_drawn = 1;
	}
}

// The kind of the first icon city_draw_hud_icon drew whose square holds
// (x, y), the spy's or the embassy's (not the capital's), or -1. The
// squares are 25 pixels and edges, a constant of .rdata (0x0066d518).
int32_t hud_icon_at(City* city, int32_t x, int32_t y, uint32_t) {
	constexpr int32_t size = 25, capital_icon = 1;
	for (uint32_t k = 0; k < 3; ++k) {
		const int32_t kind = city->hud_icons[static_cast<int32_t>(3 * k)], left = city->hud_icons[static_cast<int32_t>(3 * k + 1)], top = city->hud_icons[static_cast<int32_t>(3 * k + 2)];
		if (kind <= -1 || kind == capital_icon) continue;
		if (x < left || x > left + size || y < top || y > top + size) continue;
		return kind;
	}
	return -1;
}

void draw_framed(City* city, Surface* surface, int32_t x, int32_t y, uint32_t, uint32_t a5, uint32_t a6, int32_t shift) {
	const auto sizes = [&](uint32_t k) -> decltype(auto) { return civ3::the_scenario().rules.city_level_max_size[k]; };
	const int32_t size = city->population.size;
	int32_t level = size > sizes(1) ? 2 : size > sizes(0) ? 1 : 0;
	Player* owner = player(civ3::game_state, city->owner);
	if (city->id == owner->capital) level = std::min(level + 1, 2);
	if (level == 0 && city->size_level(civ3::game_state) <= 0 && city->bombard_defence(civ3::game_state) > 0)
		level = 3;
	const int32_t group = civ3::the_scenario().civilizations[owner->race].culture_group;
	Sprite* sprite = &art_assets::city_sprites()[(owner->era + level * 4) * 5 + group];
	const uint32_t width_shift = static_cast<uint32_t>(shift) & 31;
	sprite->draw_scaled(surface, static_cast<uint32_t>(x - (sprite->width >> width_shift)), static_cast<uint32_t>(y - (sprite->height >> width_shift)), a5, a6, static_cast<uint32_t>(shift), nullptr);
	// The map's zoom asked twice, its answer unread.
	::civ3::the_map().zoomed(civ3::game_state);
	::civ3::the_map().zoomed(civ3::game_state);
}

} // namespace civ3::ui
