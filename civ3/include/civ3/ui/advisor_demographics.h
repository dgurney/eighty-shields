// The demographics screen (F11): the five largest cities and the player's
// thirteen statistics with their ranks among the others in the game.
#pragma once

#include "civ3/guest/native.h"
#include "civ3/ui/controls.h"

namespace civ3 {

struct DemographicsLayout {
	embed<Form> form;                  // 0x0000
	gaddr<Sprite> background;          // 0x0574, a Sprite of the heap
	char labels[25][0x104];            // 0x0578, Text\labels.txt's #DEMO_WIN (Demographics::Label)
	int32_t best_cities[5];            // 0x1edc, the five largest, by id, or -1
	float values[13];                  // 0x1ef0
	int32_t ranks[13];                 // 0x1f24, or -1 for none shown
	int32_t key_after;                 // 0x1f58, a key that closed it, to send on
	embed<Button> exit;                // 0x1f5c
};
// Original DemographicsLayout.background = 0x574.
// Original DemographicsLayout.labels = 0x578.
// Original DemographicsLayout.best_cities = 0x1edc.
// Original DemographicsLayout.values = 0x1ef0.
// Original DemographicsLayout.ranks = 0x1f24.
// Original DemographicsLayout.key_after = 0x1f58.
// Original DemographicsLayout.exit = 0x1f5c.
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
double demographics_approval(Demographics self, gaddr<int32_t> rank);
double demographics_population(Demographics self, gaddr<int32_t> rank);
double demographics_gnp(Demographics self, gaddr<int32_t> rank);
double demographics_goods(Demographics self, gaddr<int32_t> rank);
double demographics_land(Demographics self, gaddr<int32_t> rank);
double demographics_literacy(Demographics self, gaddr<int32_t> rank);
double demographics_disease(Demographics self, gaddr<int32_t> rank);
double demographics_pollution(Demographics self, gaddr<int32_t> rank);
double demographics_life_expectancy(Demographics self, gaddr<int32_t> rank);
double demographics_family_size(Demographics self, gaddr<int32_t> rank);
double demographics_military(Demographics self, gaddr<int32_t> rank);
double demographics_income(Demographics self, gaddr<int32_t> rank);
double demographics_productivity(Demographics self, gaddr<int32_t> rank);

// All thirteen reckoned, into `values` and `ranks`.
void demographics_reckon(Demographics self);

// The drawing (slot 0x58): the background, the headings and the exit button,
// the five cities and the statistics.
void demographics_draw(Demographics self);
void demographics_draw_headings(Demographics self);
void demographics_draw_cities(Demographics self);
void demographics_draw_statistics(Demographics self);

// A key (slot 0x8c): Return and Escape close it, F1 to F10 close it and leave
// the key to be sent on. Always 1.
int32_t demographics_key(Demographics self, int32_t character, int32_t key);

// The exit button (slot 0xd4).
void demographics_button(Demographics self, int32_t id);

// The five cities of the most culture of their owners' (0x004fd3f0), the
// larger first of two of the same, into `best_cities`, by id.
void demographics_rank_cities(Demographics self);
// The screen shown until it closes (0x004fd030): its labels (#DEMO_WIN)
// read, its background read anew (a sprite of the heap that its exit
// releases), its window made in the screen's middle, its cities ranked,
// then the modal loop; a key that closed it sent on.
void demographics_show(Demographics self);

// Its constructor and destructor.
Demographics demographics_construct(Demographics self);
void demographics_destruct(Demographics self);
// The deleting destructor (slot 0) and its thunk for the form's surface.
Demographics demographics_delete(Demographics self, uint32_t flags);
Demographics demographics_surface_delete(Surface surface, uint32_t flags);

} // namespace ui
} // namespace civ3

