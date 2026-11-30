// Demographics screen (F11).
#pragma once

#include "civ3/guest/native.h"
#include "civ3/ui/controls.h"

namespace civ3 {

struct Demographics : Form {
	Vtable class_vtable() const override;
	Vtable surface_class() const override;
	void delete_instance(uint32_t) override;
	uint32_t is_running_modal() override;
	uint32_t invoke_button(int32_t) override;
	uint32_t left_button_up(int32_t, int32_t) override;
	uint32_t key_down(uint32_t, int32_t) override;
	void paint() override;
	void delete_owned(uint32_t) override;
	Sprite* background;          // 0x0574
	FixedString<0x104> labels[25];     // 0x0578, Text\labels.txt #DEMO_WIN
	int32_t best_cities[5];            // 0x1edc, top five city ids, or -1
	Float<float> values[13];           // 0x1ef0
	int32_t ranks[13];                 // 0x1f24, or -1 if unranked
	int32_t key_after;                 // 0x1f58, closing key to forward
	Button exit;                // 0x1f5c
	CIV3_FIELDS(background, labels, best_cities, values, ranks, key_after, exit)

	enum Label : uint32_t {
		top_cities = 0, title = 1, statistics = 2, percent = 15, dollars = 16, million = 17, megatons = 18,
		square_miles = 19, tons = 20, years = 21, children = 22, per_capita = 23, rank = 24,
	};
	static constexpr uint32_t statistic_count = 13;
};

namespace ui {

double demographics_approval(Demographics* self, int32_t* rank);
double demographics_population(Demographics* self, int32_t* rank);
double demographics_gnp(Demographics* self, int32_t* rank);
double demographics_goods(Demographics* self, int32_t* rank);
double demographics_land(Demographics* self, int32_t* rank);
double demographics_literacy(Demographics* self, int32_t* rank);
double demographics_disease(Demographics* self, int32_t* rank);
double demographics_pollution(Demographics* self, int32_t* rank);
double demographics_life_expectancy(Demographics* self, int32_t* rank);
double demographics_family_size(Demographics* self, int32_t* rank);
double demographics_military(Demographics* self, int32_t* rank);
double demographics_income(Demographics* self, int32_t* rank);
double demographics_productivity(Demographics* self, int32_t* rank);

void demographics_reckon(Demographics* self);

void demographics_draw(Demographics* self);
void demographics_draw_headings(Demographics* self);
void demographics_draw_cities(Demographics* self);
void demographics_draw_statistics(Demographics* self);

int32_t demographics_key(Demographics* self, int32_t character, int32_t key);
void demographics_button(Demographics* self, int32_t id);

// 0x004fd3f0
void demographics_rank_cities(Demographics* self);
// 0x004fd030
void demographics_show(Demographics* self);

Demographics* demographics_construct(Demographics* self);
void demographics_destruct(Demographics* self);
Demographics* demographics_delete(Demographics* self, uint32_t flags);
Demographics* demographics_surface_delete(Surface* surface, uint32_t flags);

} // namespace ui
} // namespace civ3

