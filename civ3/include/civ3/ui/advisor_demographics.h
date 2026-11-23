// The demographics screen (F11): the five largest cities and the player's
// thirteen statistics with their ranks among the others in the game.
#pragma once

#include "civ3/guest/native.h"
#include "civ3/ui/controls.h"

namespace civ3 {

struct DemographicsLayout {
	embed<Form> form;                  // 0x0000
	uint32_t background;               // 0x0574, a Sprite of the heap
	char labels[25][0x104];            // 0x0578, Text\labels.txt's #DEMO_WIN (Demographics::Label)
	int32_t best_cities[5];            // 0x1edc, the five largest, by id, or -1
	float values[13];                  // 0x1ef0
	int32_t ranks[13];                 // 0x1f24, or -1 for none shown
	int32_t key_after;                 // 0x1f58, a key that closed it, to send on
	embed<Button> exit;                // 0x1f5c
};
static_assert(offsetof(DemographicsLayout, background) == 0x574);
static_assert(offsetof(DemographicsLayout, labels) == 0x578);
static_assert(offsetof(DemographicsLayout, best_cities) == 0x1edc);
static_assert(offsetof(DemographicsLayout, values) == 0x1ef0);
static_assert(offsetof(DemographicsLayout, ranks) == 0x1f24);
static_assert(offsetof(DemographicsLayout, key_after) == 0x1f58);
static_assert(offsetof(DemographicsLayout, exit) == 0x1f5c);

struct Demographics : View<Demographics, DemographicsLayout> {
	using View::View;
	CIV3_FIELDS(form, background, labels, best_cities, values, ranks, key_after, exit)

	// The first of `labels` that are each of these.
	enum Label : uint32_t {
		top_cities = 0, title = 1, statistics = 2, percent = 15, dollars = 16, million = 17, megatons = 18,
		square_miles = 19, tons = 20, years = 21, children = 22, per_capita = 23, rank = 24,
	};
	static constexpr uint32_t statistic_count = 13;
};

namespace ui {

// The statistics, each the screen's player's with its rank among the
// others, by the same reckoning, in `rank`.
double demographics_approval(rc::Cpu& c, Demographics self, gaddr<int32_t> rank);
double demographics_population(rc::Cpu& c, Demographics self, gaddr<int32_t> rank);
double demographics_gnp(rc::Cpu& c, Demographics self, gaddr<int32_t> rank);
double demographics_goods(rc::Cpu& c, Demographics self, gaddr<int32_t> rank);
double demographics_land(rc::Cpu& c, Demographics self, gaddr<int32_t> rank);
double demographics_literacy(rc::Cpu& c, Demographics self, gaddr<int32_t> rank);
double demographics_disease(rc::Cpu& c, Demographics self, gaddr<int32_t> rank);
double demographics_pollution(rc::Cpu& c, Demographics self, gaddr<int32_t> rank);
double demographics_life_expectancy(rc::Cpu& c, Demographics self, gaddr<int32_t> rank);
double demographics_family_size(rc::Cpu& c, Demographics self, gaddr<int32_t> rank);
double demographics_military(rc::Cpu& c, Demographics self, gaddr<int32_t> rank);
double demographics_income(rc::Cpu& c, Demographics self, gaddr<int32_t> rank);
double demographics_productivity(rc::Cpu& c, Demographics self, gaddr<int32_t> rank);

// All thirteen reckoned, into `values` and `ranks`.
void demographics_reckon(rc::Cpu& c, Demographics self);

// The drawing (slot 0x58): the background, the headings and the exit button,
// the five cities and the statistics.
void demographics_draw(rc::Cpu& c, Demographics self);
void demographics_draw_headings(rc::Cpu& c, Demographics self);
void demographics_draw_cities(rc::Cpu& c, Demographics self);
void demographics_draw_statistics(rc::Cpu& c, Demographics self);

// A key (slot 0x8c): Return and Escape close it, F1 to F10 close it and leave
// the key to be sent on. Always 1.
int32_t demographics_key(rc::Cpu& c, Demographics self, int32_t character, int32_t key);

// The exit button (slot 0xd4).
void demographics_button(rc::Cpu& c, Demographics self, int32_t id);

// The five cities of the most culture of their owners' (0x004fd3f0), the
// larger first of two of the same, into `best_cities`, by id.
void demographics_rank_cities(rc::Cpu& c, Demographics self);
// The screen shown until it closes (0x004fd030): its labels (#DEMO_WIN)
// read, its background read anew (a sprite of the heap that its exit
// releases), its window made in the screen's middle, its cities ranked,
// then the modal loop; a key that closed it sent on.
void demographics_show(rc::Cpu& c, Demographics self);

// Its constructor and destructor.
Demographics demographics_construct(rc::Cpu& c, Demographics self);
void demographics_destruct(rc::Cpu& c, Demographics self);
// The deleting destructor (slot 0) and its thunk for the form's surface.
Demographics demographics_delete(rc::Cpu& c, Demographics self, uint32_t flags);
Demographics demographics_surface_delete(rc::Cpu& c, uint32_t surface, uint32_t flags);

} // namespace ui
} // namespace civ3

CIV3_NATIVE(thiscall, civ3::ui::demographics_approval, demographics_approval);
CIV3_NATIVE(thiscall, civ3::ui::demographics_population, demographics_population);
CIV3_NATIVE(thiscall, civ3::ui::demographics_gnp, demographics_gnp);
CIV3_NATIVE(thiscall, civ3::ui::demographics_goods, demographics_goods);
CIV3_NATIVE(thiscall, civ3::ui::demographics_land, demographics_land);
CIV3_NATIVE(thiscall, civ3::ui::demographics_literacy, demographics_literacy);
CIV3_NATIVE(thiscall, civ3::ui::demographics_disease, demographics_disease);
CIV3_NATIVE(thiscall, civ3::ui::demographics_pollution, demographics_pollution);
CIV3_NATIVE(thiscall, civ3::ui::demographics_life_expectancy, demographics_life_expectancy);
CIV3_NATIVE(thiscall, civ3::ui::demographics_family_size, demographics_family_size);
CIV3_NATIVE(thiscall, civ3::ui::demographics_military, demographics_military);
CIV3_NATIVE(thiscall, civ3::ui::demographics_income, demographics_income);
CIV3_NATIVE(thiscall, civ3::ui::demographics_productivity, demographics_productivity);
CIV3_NATIVE(thiscall, civ3::ui::demographics_reckon, demographics_reckon);
CIV3_NATIVE(thiscall, civ3::ui::demographics_draw, demographics_draw);
CIV3_NATIVE(thiscall, civ3::ui::demographics_draw_headings, demographics_draw_headings);
CIV3_NATIVE(thiscall, civ3::ui::demographics_draw_cities, demographics_draw_cities);
CIV3_NATIVE(thiscall, civ3::ui::demographics_draw_statistics, demographics_draw_statistics);
CIV3_NATIVE(thiscall, civ3::ui::demographics_key, demographics_key);
CIV3_NATIVE(thiscall, civ3::ui::demographics_button, demographics_button);
CIV3_NATIVE(thiscall, civ3::ui::demographics_construct, demographics_construct);
CIV3_NATIVE(thiscall, civ3::ui::demographics_destruct, demographics_destruct);
CIV3_NATIVE(thiscall, civ3::ui::demographics_delete, demographics_delete);
CIV3_NATIVE(thiscall, civ3::ui::demographics_surface_delete, demographics_surface_delete);
CIV3_NATIVE(thiscall, civ3::ui::demographics_rank_cities, demographics_rank_cities);
CIV3_NATIVE(thiscall, civ3::ui::demographics_show, demographics_show);
