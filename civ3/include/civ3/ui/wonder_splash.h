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

struct WonderSplashLayout {
	embed<Form> form;                  // 0x0000
	gaddr<Sprite> background;          // 0x0574
	gaddr<Sprite> picture;             // 0x0578
	embed<Sprite> eye[3];              // 0x057c
	char text[0x100];                   // 0x0600
	int32_t building;                  // 0x0700
	uint32_t fade_started;             // 0x0704
	uint8_t faded;                     // 0x0708
	uint8_t pad_709[3];
	float fade;                        // 0x070c
	uint8_t city_cursor_set;           // 0x0710
	uint8_t pad_711[3];
	embed<RadioList> choices;             // 0x0714
	embed<Button> eye_button;          // 0x0db0
	embed<Button> close_button;        // 0x1484
	gaddr<City> city;                  // 0x1b58
	embed<UiRect> movie;               // 0x1b5c
};

struct WonderSplash : View<WonderSplash, WonderSplashLayout> {
	using View::View;
	CIV3_FIELDS(form, background, picture, eye, text, building, fade_started, faded, fade, city_cursor_set,
	            choices, eye_button, close_button, city, movie)
};

CIV3_GLOBAL(the_wonder_splash, wonder_movie, WonderSplash);

} // namespace civ3
