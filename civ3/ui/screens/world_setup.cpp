#include "civ3/ui/front_end.h"
#include "civ3/engine/state.h"
#include "civ3/guest/code.h"
#include "civ3/guest/frame.h"
#include "civ3/engine/drawing.h"
#include "civ3/engine/window.h"
#include "civ3/engine/sprites.h"
#include "civ3/engine/text.h"
#include "civ3/engine/timer.h"
// The world setup screen's life and drawing (civ3/include/civ3/ui/front_end.h).

#include "civ3/ui/ui_styles.h"
#include "civ3/engine/files.h"
#include "civ3/game/labels.h"
#include "civ3/game/scenario.h"
#include "civ3/ui/edit_field.h"
#include "civ3/ui/scroll_bar.h"
#include "civ3/source_literals.h"
#include <algorithm>
#include <cstring>
#include <utility>

#include "civ3/crt/runtime.h"
#include "civ3/game/biq/world_size.h"
#include "civ3/guest/override.h"
#include "civ3/text.h"
#include "civ3/ui/game_popup.h"
#include "civ3/game/state.h"
#include "civ3/ui/state.h"

namespace civ3::ui {

namespace {

// The colours of a choice's text, chosen and under the mouse, RGB555's; a
// plain one's is black. The original asks jgl's IsRGB565 (slot 0xb4) for
// each, even black, which answers 0 (jgl/include/jgl/surface.h,
// SurfaceFormat).
constexpr uint32_t chosen_colour = 0x800001d7, hovered_colour = 0x80005960, plain_colour = 0x80000000;

void style(WorldSetup self, uint32_t colour) {
	civ3::engine::surface_set_style0(self.form().surface(), colour, ~0u, 2, 2);
}

void draw(WorldSetup self, Sprite sprite, int32_t x, int32_t y) {
	civ3::engine::sprite_draw(sprite, self.form().surface(), static_cast<uint32_t>(x), static_cast<uint32_t>(y), civ3::Palette::none());
}

// A spot of the hit map, its rectangle filled with its number.
void spot(WorldSetup self, int32_t x, int32_t y, int32_t w, int32_t h, int32_t number) {
	civ3::engine::surface_fill(self.hit_map(), static_cast<uint32_t>(x), static_cast<uint32_t>(y), static_cast<uint32_t>(w), static_cast<uint32_t>(h), static_cast<uint32_t>(number));
}

// A heading, where its label has a text.
template <typename Draw> void heading(uint32_t offset, Draw draw_text) {
	if (const gaddr<char> text = civ3::labels::get(offset)) draw_text(text);
}

// The round buttons of the sizes', the barbarians' and the randoms'
// choices, plain, under the mouse and chosen.
Sprite round_button(WorldSetup::ButtonState state) { return round_button_sprites()[state]; }

// A button's state and its text's colour: chosen, else under the mouse,
// else plain.
WorldSetup::ButtonState state_of(bool chosen, bool hovered) {
	return chosen ? WorldSetup::chosen : hovered ? WorldSetup::under_mouse : WorldSetup::plain;
}
uint32_t colour_of(bool chosen, bool hovered) {
	return chosen ? chosen_colour : hovered ? hovered_colour : plain_colour;
}

// The text of a choice of the lists (the world sizes and the
// barbarians'), centred on its line of 0x14.
int32_t list_text_y(WorldSetup self, int32_t y) {
	return (0x14 - DrawingFont(self.choice_font().get()).baseline_height()) / 2 + y;
}

// A list of six choices (the world sizes, the barbarians'), with its spots
// from `first`, its buttons at `button_x` and the text of each.
template <typename Text, typename DrawText>
void draw_list(WorldSetup self, int32_t spot_x, int32_t button_x, int32_t first, int32_t chosen, Text text_of, DrawText draw_text) {
	civ3::engine::surface_set_font(self.form().surface(), civ3::DrawingFont(self.choice_font().get()), civ3::DrawingFont::none(), civ3::DrawingFont::none(), civ3::DrawingFont::none());
	int32_t y = 0x7e;
	for (int32_t k = 0; k <= 5; ++k) {
		spot(self, spot_x, y, 0xa6, 0x16, k + first);
		const bool is_chosen = chosen == k, hovered = self.hovered() - first == k;
		draw(self, round_button(state_of(is_chosen, hovered)), button_x, y);
		style(self, colour_of(is_chosen, hovered));
		const int32_t text_y = list_text_y(self, y);
		draw_text(text_of(k), text_y);
		y += 0x16;
	}
	style(self, plain_colour);
}

// A row of three pictures' buttons (the climate's, the temperature's, the
// age's): each button, its spot from `first`, its label (from
// `label_at`) and its text's colour, of the choice `chosen` of its three.
template <typename Chosen>
void draw_row(WorldSetup self, Array<Sprite, 9> buttons, int32_t first_x, int32_t first, uint32_t label_at, Chosen is_chosen) {
	for (int32_t k = 0, x = first_x; k < 3; ++k, x += 0x51) {
		const bool chosen = is_chosen(k);
		const auto state = state_of(chosen, self.hovered() - first == k);
		draw(self, buttons[3 * state + static_cast<uint32_t>(k)], x, 0x254);
		spot(self, x, 0x254, 0x4b, 0x32, k + first);
		style(self, chosen ? chosen_colour : plain_colour);
		const gaddr<char> text = civ3::labels::get(label_at + 4 * static_cast<uint32_t>(k));
		const DrawingFont font = civ3::ui::font_get(0xc, 0);
		if (text)
			civ3::engine::surface_draw_text_centered_at_with_font(self.form().surface(), font, text, static_cast<uint32_t>(x + 0x25), 0x290, static_cast<uint32_t>(std::strlen(chars(text))));
	}
}

// A choice's large picture and heading. The new game's settings supply
// the picture index unchecked.
void draw_picture(WorldSetup self, Array<Sprite, 3> pictures, int32_t k, int32_t x, uint32_t heading_label) {
	draw(self, pictures[k], x, 0x186);
	style(self, plain_colour);
	heading(heading_label, [&](gaddr<char> text) {
		civ3::engine::surface_draw_text_centered_in(self.form().surface(), civ3::DrawingFont(self.heading_font().get()), text, static_cast<uint32_t>(x), 0x23d, 0x12c, static_cast<uint32_t>(std::strlen(chars(text))));
	});
}

// The picture of a choice of three (the climate's and the age's), the
// random's (3) its first.
int32_t picture_of(int32_t choice) { return choice == WorldSetup::random_choice ? 0 : choice; }

} // namespace

WorldSetup world_setup_construct(WorldSetup self) {
	civ3::engine::form_construct(self.as<civ3::Form>());
	civ3::engine::sprite_construct(self.background());
	for (const auto& [sprites, count] :
	     {std::pair{self.landmass_pictures()[0], 9}, std::pair{self.landmass_buttons()[0], 27},
	      std::pair{self.climate_pictures()[0], 3}, std::pair{self.climate_buttons()[0], 9},
	      std::pair{self.temperature_pictures()[0], 3}, std::pair{self.temperature_buttons()[0], 9},
	      std::pair{self.age_pictures()[0], 3}, std::pair{self.age_buttons()[0], 9}})
		crt::eh_vector_constructor_iterator(sprites.ptr(), Sprite::size, count, code_of<&engine::sprite_construct>(), code_of<&engine::sprite_destruct>());
	civ3::ui::text_field_construct(self.seed());
	button_construct(self.ok_button());
	button_construct(self.back_button());
	civ3::engine::surface_construct(self.hit_map());
	self.form().window().vtable() = CIV3_VTABLE(world_setup_vtable);
	self.form().surface().vtable() = CIV3_VTABLE(world_setup_surface_vtable);
	return self;
}

void world_setup_destruct(WorldSetup self) {
	self.form().window().vtable() = CIV3_VTABLE(world_setup_vtable);
	self.form().surface().vtable() = CIV3_VTABLE(world_setup_surface_vtable);
	civ3::engine::surface_destruct(self.hit_map());
	button_destruct(self.back_button());
	button_destruct(self.ok_button());
	// The seed's field, inlined: its vtables, its text, its caret's timer,
	// then its scroll bar's (its vtables, its reset, its two buttons and its
	// form) and its form.
	const TextField field = self.seed();
	const Form form = field.as<Form>();
	form.window().vtable() = CIV3_VTABLE(edit_field_vtable);
	form.surface().vtable() = CIV3_VTABLE(edit_field_surface_vtable);
	civ3::ui::text_field_destroy(field);
	civ3::engine::timer_destruct(field.blink_timer());
	const ScrollBar bar = field.member_at<ScrollBar>(sizeof(FormLayout));
	bar.form().window().vtable() = CIV3_VTABLE(scroll_bar_vtable);
	bar.form().surface().vtable() = CIV3_VTABLE(scroll_bar_part_vtable);
	civ3::ui::scroll_bar_reset(bar);
	button_destruct(bar.last());
	button_destruct(bar.first());
	civ3::engine::form_destruct(bar.as<civ3::Form>());
	civ3::engine::form_destruct(field.as<civ3::Form>());
	for (const auto& [sprites, count] :
	     {std::pair{self.age_buttons()[0], 9}, std::pair{self.age_pictures()[0], 3},
	      std::pair{self.temperature_buttons()[0], 9}, std::pair{self.temperature_pictures()[0], 3},
	      std::pair{self.climate_buttons()[0], 9}, std::pair{self.climate_pictures()[0], 3},
	      std::pair{self.landmass_buttons()[0], 27}, std::pair{self.landmass_pictures()[0], 9}})
		crt::eh_vector_destructor_iterator(sprites.ptr(), Sprite::size, count, code_of<&engine::sprite_destruct>());
	self.background().vtable() = CIV3_VTABLE(sprite_vtable);
	civ3::engine::sprite_release(self.background());
	civ3::engine::form_destruct(self.as<civ3::Form>());
}

WorldSetup world_setup_delete(WorldSetup self, int32_t flags) {
	world_setup_destruct(self);
	if (flags & 1) crt::operator_delete(self.ptr());
	return self;
}

WorldSetup world_setup_delete_from_surface(Surface surface, int32_t flags) {
	return world_setup_delete(Form::from_surface(surface).as<WorldSetup>(), flags);
}

uint32_t world_setup_release_art(WorldSetup self) {
	const auto release = [&](Sprite sprite) { civ3::engine::sprite_release(sprite); };
	civ3::engine::surface_release(self.hit_map());
	for (uint32_t k = 0; k < 9; ++k) {
		release(self.landmass_pictures()[k]);
		for (uint32_t state = 0; state < 3; ++state) release(self.landmass_buttons()[9 * state + k]);
	}
	// The climate's buttons (by 3 * state + choice, draw_row): the first
	// state's three released three times each, the other states' not at
	// all; the temperature's the same.
	for (uint32_t k = 0; k < 3; ++k) {
		release(self.climate_pictures()[k]);
		for (uint32_t n = 0; n < 3; ++n) release(self.climate_buttons()[k]);
	}
	for (uint32_t k = 0; k < 3; ++k) {
		release(self.temperature_pictures()[k]);
		for (uint32_t n = 0; n < 3; ++n) release(self.temperature_buttons()[k]);
	}
	for (uint32_t k = 0; k < 3; ++k) {
		release(self.age_pictures()[k]);
		for (uint32_t state = 0; state < 3; ++state) release(self.age_buttons()[3 * state + k]);
	}
	release(self.background());
	return civ3::engine::form_reset(self.as<civ3::Form>());
}

void world_setup_draw(WorldSetup self) {
	draw(self, self.background(), 0, 0);
	heading(0x80c, [&](gaddr<char> text) {
		civ3::engine::surface_draw_text_right_with_font(self.form().surface(), civ3::DrawingFont(self.title_font().get()), text, 0x19e, 0x18, static_cast<uint32_t>(std::strlen(chars(text))));
	});
	world_setup_draw_landmass(self);
	world_setup_draw_barbarians(self);
	world_setup_draw_sizes(self);
	world_setup_draw_temperature(self);
	world_setup_draw_climate(self);
	world_setup_draw_age(self);
	heading(0x808, [&](gaddr<char> text) {
		civ3::engine::surface_draw_text_at(self.form().surface(), civ3::DrawingFont(self.heading_font().get()), text, 0x262, 0x1d, static_cast<uint32_t>(std::strlen(chars(text))));
	});
	self.seed().as<::civ3::Window>().refresh();
}

void world_setup_draw_sizes(WorldSetup self) {
	heading(0x810, [&](gaddr<char> text) {
		civ3::engine::surface_draw_text_right_with_font(self.form().surface(), civ3::DrawingFont(self.heading_font().get()), text, 0xeb, 0x6b, static_cast<uint32_t>(std::strlen(chars(text))));
	});
	// The sizes' names are the scenario's WSIZ records', the sixth random.
	const auto name = [&](int32_t k) {
		return k == 5 ? civ3::labels::get(0x478)
		              : civ3::the_scenario().world_sizes()[k].name().ptr();
	};
	draw_list(self, 0x70, 0xdd, 0, self.world_size(), name, [&](gaddr<char> text, int32_t y) {
		civ3::engine::surface_draw_wrapped_right(self.form().surface(), text, 0xd8, static_cast<uint32_t>(y), 0xa6);
	});
}

void world_setup_draw_barbarians(WorldSetup self) {
	heading(0x814, [&](gaddr<char> text) {
		civ3::engine::surface_draw_text_at(self.form().surface(), civ3::DrawingFont(self.heading_font().get()), text, 0x30a, 0x6b, static_cast<uint32_t>(std::strlen(chars(text))));
	});
	const auto name = [&](int32_t k) { return civ3::labels::get(k == 5 ? 0x884 : 0x818 + 4 * static_cast<uint32_t>(k)); };
	draw_list(self, 0x2e5, 0x2f1, WorldSetup::spot_barbarians, self.barbarian_activity(), name, [&](gaddr<char> text, int32_t y) {
		          civ3::engine::surface_draw_wrapped_at(self.form().surface(), text, 0x30a, static_cast<uint32_t>(y), 0xa6);
	          });
}

void world_setup_draw_landmass(WorldSetup self) {
	using S = WorldSetup;
	// The picture shown: by water across and landmass down (the landmass's
	// rows from 2 up, random's 3 where it is), the random (9) its first.
	const int32_t row = self.landmass() == S::random_choice ? S::random_choice : 2 - self.landmass();
	const int32_t shown = std::min(self.ocean_coverage() * 3 + row, 9);
	draw(self, self.landmass_pictures()[shown == 9 ? 0 : shown], 0x169, 0x54);
	heading(0x82c, [&](gaddr<char> text) {
		civ3::engine::surface_draw_text_centered_in(self.form().surface(), civ3::DrawingFont(self.heading_font().get()), text, 0x169, 0x10b, 0x12c, static_cast<uint32_t>(std::strlen(chars(text))));
	});
	style(self, plain_colour);
	// The nine buttons, by water across (k % 3) and landmass down (k / 3);
	// the one chosen is the one whose landmass is the picture's water and
	// whose water its landmass's row.
	for (int32_t k = 0, x = 0x96; x < 0x36f; ++k, x += 0x51) {
		const int32_t column = k % 3, down = k / 3;
		const auto state = shown == down + 3 * column ? S::chosen
		                   : self.hovered() - S::spot_landmass == k ? S::under_mouse
		                                                             : S::plain;
		draw(self, self.landmass_buttons()[9 * state + 3 * static_cast<uint32_t>(column) + static_cast<uint32_t>(down)], x, 0x122);
		spot(self, x, 0x122, 0x4b, 0x32, k + S::spot_landmass);
		if (column != 1) continue;
		// The middle column's names of the landmass, the chosen one's with
		// its water: "<landmass> (<water>)".
		civ3::temp_str()[0] = 0;
		civ3::temp_str().assign(cstr::view(chars(civ3::labels::get(0x83c + 4 * static_cast<uint32_t>(down)))));
		if (2 - self.landmass() == down) {
			civ3::temp_str().append(::civ3::source_literals::str_space.get());
			civ3::temp_str().append(::civ3::source_literals::str_open_paren.get());
			civ3::temp_str().append(cstr::view(chars(civ3::labels::get(0x830 + 4 * static_cast<uint32_t>(self.ocean_coverage().get())))));
			civ3::temp_str().append(::civ3::source_literals::str_close_paren.get());
			style(self, chosen_colour);
		} else {
			style(self, plain_colour);
		}
		const DrawingFont font = civ3::ui::font_get(0xc, 0);
		civ3::engine::surface_draw_text_centered_at_with_font(self.form().surface(), font, civ3::temp_str().ptr(), static_cast<uint32_t>(x + 0x25), 0x15e, static_cast<uint32_t>(civ3::temp_str().size()));
	}
	// The random.
	spot(self, 0x95, 0x16d, 0x2d5, 0x14, S::spot_landmass_random);
	const bool chosen = shown == 9, hovered = self.hovered() - S::spot_landmass == 9;
	style(self, colour_of(chosen, hovered));
	draw(self, round_button(state_of(chosen, hovered)), 0x1d6, 0x16d);
	const int32_t h = DrawingFont(self.choice_font().get()).baseline_height();
	heading(0x884, [&](gaddr<char> text) {
		civ3::engine::surface_draw_text_at(self.form().surface(), civ3::DrawingFont(self.choice_font().get()), text, 0x1ef, static_cast<uint32_t>(0x182 - (h + 0x14) / 2), static_cast<uint32_t>(std::strlen(chars(text))));
	});
	style(self, plain_colour);
}

void world_setup_draw_climate(WorldSetup self) {
	using S = WorldSetup;
	draw_picture(self, self.climate_pictures(), picture_of(self.aridity()), 0x37, 0x848);
	draw_row(self, self.climate_buttons(), 0x55, S::spot_climate, 0x84c, [&](int32_t k) { return self.aridity() == k; });
	// The random of all three, chosen where all three are random.
	const int32_t spot_random = S::spot_climate + 3;
	spot(self, 0x53, 0x2a1, 0x354, 0x14, spot_random);
	const auto all_random = [&] {
		return self.age() == S::random_choice && self.temperature() == S::random_choice &&
		       self.aridity() == S::random_choice;
	};
	const bool hovered = self.hovered() == spot_random;
	style(self, all_random() ? chosen_colour : hovered ? hovered_colour : plain_colour);
	draw(self, round_button(state_of(all_random(), hovered)), 0x1d6, 0x2a1);
	const int32_t h = DrawingFont(self.choice_font().get()).baseline_height();
	heading(0x884, [&](gaddr<char> text) {
		civ3::engine::surface_draw_text_at(self.form().surface(), civ3::DrawingFont(self.choice_font().get()), text, 0x1ef, static_cast<uint32_t>(0x2aa - h / 2), static_cast<uint32_t>(std::strlen(chars(text))));
	});
	style(self, plain_colour);
}

void world_setup_draw_temperature(WorldSetup self) {
	using S = WorldSetup;
	// Its pictures and buttons are in the order opposite its choices'.
	const int32_t shown = self.temperature() == S::random_choice ? 0 : 2 - self.temperature();
	draw_picture(self, self.temperature_pictures(), shown, 0x169, 0x858);
	draw_row(self, self.temperature_buttons(), 0x187, S::spot_temperature, 0x85c, [&](int32_t k) { return 2 - self.temperature() == k; });
	style(self, plain_colour);
}

void world_setup_draw_age(WorldSetup self) {
	using S = WorldSetup;
	draw_picture(self, self.age_pictures(), picture_of(self.age()), 0x29b, 0x868);
	draw_row(self, self.age_buttons(), 0x2b9, S::spot_age, 0x86c, [&](int32_t k) { return self.age() == k; });
	style(self, plain_colour);
}

} // namespace civ3::ui

