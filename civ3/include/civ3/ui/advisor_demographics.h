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

	double approval(int32_t* rank);
	double population(int32_t* rank);
	double gnp(int32_t* rank);
	double goods(int32_t* rank);
	double land(int32_t* rank);
	double literacy(int32_t* rank);
	double disease(int32_t* rank);
	double pollution(int32_t* rank);
	double life_expectancy(int32_t* rank);
	double family_size(int32_t* rank);
	double military(int32_t* rank);
	double income(int32_t* rank);
	double productivity(int32_t* rank);

	void reckon();

	void draw_headings();
	void draw_cities();
	void draw_statistics();

	int32_t on_key(int32_t character, int32_t key);
	void button(int32_t id);

	// 0x004fd3f0
	void rank_cities();
	// 0x004fd030
	void show();
	// The demographics screen (0x004fcfc0): its labels empty, no cities, each
	// statistic -1.0 and unranked, no background. It returns 1.
	bool init();
	void destruct();
};

namespace ui {

Demographics* demographics_construct(Demographics* self);

} // namespace ui
} // namespace civ3

