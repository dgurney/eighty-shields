// The wonder movie's window. Its constructor (0x005cf560) places the sprites,
// buttons and rectangle. wonder_splash_draw reads the pictures and fade,
// and wonder_movie_play supplies the city, building and text.
#pragma once

#include "civ3/engine/flc.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/regions.h"
#include "civ3/ui/radio_list.h"

namespace civ3 {

struct City;

struct WonderSplash : Form {
	Vtable class_vtable() const override;
	Vtable surface_class() const override;
	void delete_instance(uint32_t) override;
	uint32_t is_running_modal() override;
	uint32_t invoke_button(int32_t) override;
	void mouse_move(uint32_t, uint32_t) override;
	uint32_t left_button_up(int32_t, int32_t) override;
	uint32_t key_down(uint32_t, int32_t) override;
	void paint() override;
	void right_up(uint32_t, uint32_t) override;
	void delete_owned(uint32_t) override;
	Sprite* background;          // 0x0574
	Sprite* picture;             // 0x0578
	Sprite eye[3];              // 0x057c
	FixedString<0x100> text;            // 0x0600
	int32_t building;                  // 0x0700
	uint32_t fade_started;             // 0x0704
	uint8_t faded;                     // 0x0708
	uint8_t pad_709[3];
	Float<float> fade;                 // 0x070c
	uint8_t city_cursor_set;           // 0x0710
	uint8_t pad_711[3];
	RadioList choices;             // 0x0714
	Button eye_button;          // 0x0db0
	Button close_button;        // 0x1484
	City* city;                  // 0x1b58
	UiRect movie;               // 0x1b5c
	CIV3_FIELDS(background, picture, eye, text, building, fade_started, faded, fade, city_cursor_set,
	            choices, eye_button, close_button, city, movie)
};

} // namespace civ3

namespace civ3::ui {

// The splash of wonder `building` built in `city`, on the splash's window
// `self`.
void wonder_movie_play(WonderSplash* self, int32_t building, City* city);
// The splash's key, button, idle, pointer's move and click (its vtable's
// slots 0x8c, 0xd4, 0x118, 0x6c, 0x74 and 0x80).
int32_t wonder_movie_key(WonderSplash* self, uint32_t modifiers, int32_t key);
void wonder_movie_button(WonderSplash* self, int32_t id);
int32_t wonder_movie_idle(WonderSplash* self);
void wonder_movie_mouse_move(WonderSplash* self, int32_t x, int32_t y);
void wonder_movie_click(WonderSplash* self, int32_t x, int32_t y);

} // namespace civ3::ui
