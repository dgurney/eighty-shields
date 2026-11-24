#include "civ3/ui/front_end.h"
#include "civ3/guest/code.h"
#include "civ3/guest/bytes.h"
#include "civ3/guest/frame.h"
#include "civ3/engine/native/drawing.h"
#include "civ3/engine/native/form.h"
#include "civ3/engine/native/sprites.h"
#include "civ3/engine/native/surface.h"
#include "civ3/engine/native/text_alignment.h"
#include "civ3/engine/native/text_fields.h"
#include "civ3/engine/native/text_flow.h"
#include "civ3/engine/native/timer.h"
// The world setup screen's life and drawing (civ3/include/civ3/ui/front_end.h).

#include "civ3/ui/native/ui_styles.h"
#include "civ3/engine/files.h"
#include "civ3/game/labels.h"
#include "civ3/game/scenario.h"
#include "civ3/ui/native/edit_field.h"
#include "civ3/ui/native/scroll_bar_input.h"
#include "civ3/source_literals.h"
#include <algorithm>
#include <cstring>
#include <utility>

#include "civ3/crt/runtime.h"
#include "civ3/game/biq/world_size.h"
#include "civ3/guest/override.h"
#include "civ3/ui/front_end.h"
#include "civ3/ui/game_popup.h"
#include "civ3/ui/scroll_bar.h"


namespace civ3::ui {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }


uint32_t label(rc::Cpu& c, uint32_t offset) {
	return civ3::direct<civ3::engine::text_buffer_check_ptr>(c, civ3::StringPool(c, civ3::the_text_buffer(c).addr), Bytes(c, civ3::text_labels(c).get()).at<uint32_t>(offset).get()).addr;
}

uint32_t length(rc::Cpu& c, uint32_t text) { return u32(static_cast<int32_t>(Bytes(c, text).str().size())); }

// The colours of a choice's text, chosen and under the mouse, RGB555's; a
// plain one's is black. The original asks jgl's IsRGB565 (slot 0xb4) for
// each, even black, which answers 0 (jgl/include/jgl/surface.h,
// SurfaceFormat).
constexpr uint32_t chosen_colour = 0x800001d7, hovered_colour = 0x80005960, plain_colour = 0x80000000;

void style(rc::Cpu& c, WorldSetup self, uint32_t colour) {
	civ3::direct<civ3::engine::surface_set_style0>(c, self.form().surface(), colour, ~0u, 2, 2);
}

void draw(rc::Cpu& c, WorldSetup self, Sprite sprite, int32_t x, int32_t y) {
	civ3::direct<civ3::engine::sprite_draw>(c, sprite, self.form().surface(), u32(x), u32(y), civ3::Palette(c, 0));
}

// A spot of the hit map, its rectangle filled with its number.
void spot(rc::Cpu& c, WorldSetup self, int32_t x, int32_t y, int32_t w, int32_t h, int32_t number) {
	civ3::direct<civ3::engine::surface_fill>(c, civ3::Surface(c, self.hit_map().addr), u32(x), u32(y), u32(w), u32(h), u32(number));
}

// A heading, where its label has a text.
template <typename Draw> void heading(rc::Cpu& c, uint32_t offset, Draw draw_text) {
	if (const uint32_t text = label(c, offset)) draw_text(text);
}

// The round buttons of the sizes', the barbarians' and the randoms'
// choices, plain, under the mouse and chosen.
Sprite round_button(rc::Cpu& c, WorldSetup::ButtonState state) { return round_button_sprites(c)[state]; }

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
int32_t list_text_y(rc::Cpu& c, WorldSetup self, int32_t y) {
	return (0x14 - DrawingFont(c, self.choice_font().get()).baseline_height()) / 2 + y;
}

// A list of six choices (the world sizes, the barbarians'), with its spots
// from `first`, its buttons at `button_x` and the text of each.
template <typename Text, typename DrawText>
void draw_list(rc::Cpu& c, WorldSetup self, int32_t spot_x, int32_t button_x, int32_t first, int32_t chosen,
               Text text_of, DrawText draw_text) {
	civ3::direct<civ3::engine::surface_set_font>(c, self.form().surface(), civ3::DrawingFont(c, self.choice_font().get()), civ3::DrawingFont(c, 0), civ3::DrawingFont(c, 0), civ3::DrawingFont(c, 0));
	int32_t y = 0x7e;
	for (int32_t k = 0; k <= 5; ++k) {
		spot(c, self, spot_x, y, 0xa6, 0x16, k + first);
		const bool is_chosen = chosen == k, hovered = self.hovered() - first == k;
		draw(c, self, round_button(c, state_of(is_chosen, hovered)), button_x, y);
		style(c, self, colour_of(is_chosen, hovered));
		const int32_t text_y = list_text_y(c, self, y);
		draw_text(text_of(k), text_y);
		y += 0x16;
	}
	style(c, self, plain_colour);
}

// A row of three pictures' buttons (the climate's, the temperature's, the
// age's): each button, its spot from `first`, its label (from
// `label_at`) and its text's colour, of the choice `chosen` of its three.
template <typename Chosen>
void draw_row(rc::Cpu& c, WorldSetup self, Array<Sprite, 9> buttons, int32_t first_x, int32_t first, uint32_t label_at,
              Chosen is_chosen) {
	for (int32_t k = 0, x = first_x; k < 3; ++k, x += 0x51) {
		const bool chosen = is_chosen(k);
		const auto state = state_of(chosen, self.hovered() - first == k);
		draw(c, self, buttons[3 * state + u32(k)], x, 0x254);
		spot(c, self, x, 0x254, 0x4b, 0x32, k + first);
		style(c, self, chosen ? chosen_colour : plain_colour);
		const uint32_t text = label(c, label_at + 4 * u32(k));
		const uint32_t font = civ3::ui::font_get_at(c, 0, 0xc, 0, 0).addr;
		if (text)
			civ3::direct<civ3::engine::surface_draw_text_centered_at_with_font>(c, self.form().surface(), civ3::DrawingFont(c, font), text, u32(x + 0x25), 0x290, length(c, text));
	}
}

// A choice's large picture and heading. The new game's settings supply
// the picture index unchecked.
void draw_picture(rc::Cpu& c, WorldSetup self, Array<Sprite, 3> pictures, int32_t k, int32_t x, uint32_t heading_label) {
	draw(c, self, pictures[u32(k)], x, 0x186);
	style(c, self, plain_colour);
	heading(c, heading_label, [&](uint32_t text) {
		civ3::direct<civ3::engine::surface_draw_text_centered_in>(c, self.form().surface(), civ3::DrawingFont(c, self.heading_font().get()), text, u32(x), 0x23d, 0x12c, length(c, text));
	});
}

// The picture of a choice of three (the climate's and the age's), the
// random's (3) its first.
int32_t picture_of(int32_t choice) { return choice == WorldSetup::random_choice ? 0 : choice; }

} // namespace

WorldSetup world_setup_construct(rc::Cpu& c, WorldSetup self) {
	civ3::direct<civ3::engine::form_construct>(c, civ3::Form(c, self.addr));
	civ3::direct<civ3::engine::sprite_construct>(c, civ3::Sprite(c, self.background().addr));
	for (const auto& [sprites, count] :
	     {std::pair{self.landmass_pictures()[0].addr, 9}, std::pair{self.landmass_buttons()[0].addr, 27},
	      std::pair{self.climate_pictures()[0].addr, 3}, std::pair{self.climate_buttons()[0].addr, 9},
	      std::pair{self.temperature_pictures()[0].addr, 3}, std::pair{self.temperature_buttons()[0].addr, 9},
	      std::pair{self.age_pictures()[0].addr, 3}, std::pair{self.age_buttons()[0].addr, 9}})
		direct<crt::eh_vector_constructor_iterator>(c, gaddr<void>(sprites), Sprite::size, count,
		                                            code_of<&engine::sprite_construct>().addr, code_of<&engine::sprite_destruct>().addr);
	civ3::direct<civ3::ui::text_field_construct>(c, civ3::TextField(c, self.seed().addr));
	direct<button_construct>(c, self.ok_button());
	direct<button_construct>(c, self.back_button());
	civ3::direct<civ3::engine::surface_construct>(c, civ3::Surface(c, self.hit_map().addr));
	self.form().window().vtable() = CIV3_VTABLE(world_setup_vtable).addr;
	self.form().surface().vtable() = CIV3_VTABLE(world_setup_surface_vtable).addr;
	return self;
}

void world_setup_destruct(rc::Cpu& c, WorldSetup self) {
	self.form().window().vtable() = CIV3_VTABLE(world_setup_vtable).addr;
	self.form().surface().vtable() = CIV3_VTABLE(world_setup_surface_vtable).addr;
	civ3::direct<civ3::engine::surface_destruct>(c, civ3::Surface(c, self.hit_map().addr));
	destruct_popup_button<Inline::once>(c, 0, self.back_button());
	destruct_popup_button<Inline::once>(c, 0, self.ok_button());
	// The seed's field, inlined: its vtables, its text, its caret's timer,
	// then its scroll bar's (its vtables, its reset, its two buttons and its
	// form) and its form.
	const TextField field = self.seed();
	const Form form(c, field.addr);
	form.window().vtable() = CIV3_VTABLE(edit_field_vtable).addr;
	form.surface().vtable() = CIV3_VTABLE(edit_field_surface_vtable).addr;
	civ3::direct<civ3::ui::text_field_destroy>(c, civ3::TextField(c, field.addr));
	civ3::direct<civ3::engine::timer_destruct>(c, civ3::EngineTimer(c, field.blink_timer().addr));
	const ScrollBar bar(c, field.addr + sizeof(FormLayout));
	bar.form().window().vtable() = CIV3_VTABLE(scroll_bar_vtable).addr;
	bar.form().surface().vtable() = CIV3_VTABLE(scroll_bar_part_vtable).addr;
	civ3::direct<civ3::ui::scroll_bar_reset>(c, civ3::ScrollBar(c, bar.addr));
	destruct_popup_button<Inline::once>(c, 0, bar.last());
	destruct_popup_button<Inline::once>(c, 0, bar.first());
	civ3::direct<civ3::engine::form_destruct>(c, civ3::Form(c, bar.addr));
	civ3::direct<civ3::engine::form_destruct>(c, civ3::Form(c, field.addr));
	for (const auto& [sprites, count] :
	     {std::pair{self.age_buttons()[0].addr, 9}, std::pair{self.age_pictures()[0].addr, 3},
	      std::pair{self.temperature_buttons()[0].addr, 9}, std::pair{self.temperature_pictures()[0].addr, 3},
	      std::pair{self.climate_buttons()[0].addr, 9}, std::pair{self.climate_pictures()[0].addr, 3},
	      std::pair{self.landmass_buttons()[0].addr, 27}, std::pair{self.landmass_pictures()[0].addr, 9}})
		direct<crt::eh_vector_destructor_iterator>(c, gaddr<void>(sprites), Sprite::size, count, code_of<&engine::sprite_destruct>().addr);
	self.background().vtable() = CIV3_VTABLE(sprite_vtable);
	civ3::direct<civ3::engine::sprite_release>(c, civ3::Sprite(c, self.background().addr));
	civ3::direct<civ3::engine::form_destruct>(c, civ3::Form(c, self.addr));
}

uint32_t world_setup_delete(rc::Cpu& c, WorldSetup self, int32_t flags) {
	direct<world_setup_destruct>(c, self);
	if (flags & 1) direct<crt::operator_delete>(c, gaddr<void>(self.addr));
	return self.addr;
}

uint32_t world_setup_delete_from_surface(rc::Cpu& c, uint32_t surface, int32_t flags) {
	return direct<world_setup_delete>(c, WorldSetup(c, Form::from_surface(Surface(c, surface)).addr), flags);
}

uint32_t world_setup_release_art(rc::Cpu& c, WorldSetup self) {
	const auto release = [&](uint32_t sprite) { civ3::direct<civ3::engine::sprite_release>(c, civ3::Sprite(c, sprite)); };
	civ3::direct<civ3::engine::surface_release>(c, civ3::Surface(c, self.hit_map().addr));
	for (uint32_t k = 0; k < 9; ++k) {
		release(self.landmass_pictures()[k].addr);
		for (uint32_t state = 0; state < 3; ++state) release(self.landmass_buttons()[9 * state + k].addr);
	}
	// The climate's buttons (by 3 * state + choice, draw_row): the first
	// state's three released three times each, the other states' not at
	// all; the temperature's the same.
	for (uint32_t k = 0; k < 3; ++k) {
		release(self.climate_pictures()[k].addr);
		for (uint32_t n = 0; n < 3; ++n) release(self.climate_buttons()[k].addr);
	}
	for (uint32_t k = 0; k < 3; ++k) {
		release(self.temperature_pictures()[k].addr);
		for (uint32_t n = 0; n < 3; ++n) release(self.temperature_buttons()[k].addr);
	}
	for (uint32_t k = 0; k < 3; ++k) {
		release(self.age_pictures()[k].addr);
		for (uint32_t state = 0; state < 3; ++state) release(self.age_buttons()[3 * state + k].addr);
	}
	release(self.background().addr);
	return civ3::direct<civ3::engine::form_reset>(c, civ3::Form(c, self.addr));
}

void world_setup_draw(rc::Cpu& c, WorldSetup self) {
	draw(c, self, self.background(), 0, 0);
	heading(c, 0x80c, [&](uint32_t text) {
		civ3::direct<civ3::engine::surface_draw_text_right_with_font>(c, self.form().surface(), civ3::DrawingFont(c, self.title_font().get()), text, 0x19e, 0x18, length(c, text));
	});
	direct<world_setup_draw_landmass>(c, self);
	direct<world_setup_draw_barbarians>(c, self);
	direct<world_setup_draw_sizes>(c, self);
	direct<world_setup_draw_temperature>(c, self);
	direct<world_setup_draw_climate>(c, self);
	direct<world_setup_draw_age>(c, self);
	heading(c, 0x808, [&](uint32_t text) {
		civ3::direct<civ3::engine::surface_draw_text_at>(c, self.form().surface(), civ3::DrawingFont(c, self.heading_font().get()), text, 0x262, 0x1d, length(c, text));
	});
	::civ3::Window(c, self.seed().addr).refresh(c);
}

void world_setup_draw_sizes(rc::Cpu& c, WorldSetup self) {
	heading(c, 0x810, [&](uint32_t text) {
		civ3::direct<civ3::engine::surface_draw_text_right_with_font>(c, self.form().surface(), civ3::DrawingFont(c, self.heading_font().get()), text, 0xeb, 0x6b, length(c, text));
	});
	// The sizes' names are the scenario's WSIZ records', the sixth random.
	const auto name = [&](int32_t k) {
		return k == 5 ? label(c, 0x478)
		              : civ3::the_scenario(c).world_sizes().get() + u32(k) * sizeof(biq::WorldSizeLayout) +
		                    u32(offsetof(biq::WorldSizeLayout, name));
	};
	draw_list(c, self, 0x70, 0xdd, 0, self.world_size(), name, [&](uint32_t text, int32_t y) {
		civ3::direct<civ3::engine::surface_draw_wrapped_right>(c, self.form().surface(), text, 0xd8, u32(y), 0xa6);
	});
}

void world_setup_draw_barbarians(rc::Cpu& c, WorldSetup self) {
	heading(c, 0x814, [&](uint32_t text) {
		civ3::direct<civ3::engine::surface_draw_text_at>(c, self.form().surface(), civ3::DrawingFont(c, self.heading_font().get()), text, 0x30a, 0x6b, length(c, text));
	});
	const auto name = [&](int32_t k) { return label(c, k == 5 ? 0x884 : 0x818 + 4 * u32(k)); };
	draw_list(c, self, 0x2e5, 0x2f1, WorldSetup::spot_barbarians, self.barbarian_activity(), name,
	          [&](uint32_t text, int32_t y) {
		          civ3::direct<civ3::engine::surface_draw_wrapped_at>(c, self.form().surface(), text, 0x30a, u32(y), 0xa6);
	          });
}

void world_setup_draw_landmass(rc::Cpu& c, WorldSetup self) {
	using S = WorldSetup;
	// The picture shown: by water across and landmass down (the landmass's
	// rows from 2 up, random's 3 where it is), the random (9) its first.
	const int32_t row = self.landmass() == S::random_choice ? S::random_choice : 2 - self.landmass();
	const int32_t shown = std::min(self.ocean_coverage() * 3 + row, 9);
	draw(c, self, self.landmass_pictures()[u32(shown == 9 ? 0 : shown)], 0x169, 0x54);
	heading(c, 0x82c, [&](uint32_t text) {
		civ3::direct<civ3::engine::surface_draw_text_centered_in>(c, self.form().surface(), civ3::DrawingFont(c, self.heading_font().get()), text, 0x169, 0x10b, 0x12c, length(c, text));
	});
	style(c, self, plain_colour);
	// The nine buttons, by water across (k % 3) and landmass down (k / 3);
	// the one chosen is the one whose landmass is the picture's water and
	// whose water its landmass's row.
	for (int32_t k = 0, x = 0x96; x < 0x36f; ++k, x += 0x51) {
		const int32_t column = k % 3, down = k / 3;
		const auto state = shown == down + 3 * column ? S::chosen
		                   : self.hovered() - S::spot_landmass == k ? S::under_mouse
		                                                             : S::plain;
		draw(c, self, self.landmass_buttons()[9 * state + 3 * u32(column) + u32(down)], x, 0x122);
		spot(c, self, x, 0x122, 0x4b, 0x32, k + S::spot_landmass);
		if (column != 1) continue;
		// The middle column's names of the landmass, the chosen one's with
		// its water: "<landmass> (<water>)".
		Bytes text(c, civ3::temp_str(c).addr);
		text.at<uint8_t>(0) = 0;
		text.strcpy(Bytes(c, label(c, 0x83c + 4 * u32(down))));
		if (2 - self.landmass() == down) {
			text.strcat(Bytes(c, ::civ3::source_literals::str_space.ptr()));
			text.strcat(Bytes(c, ::civ3::source_literals::str_open_paren.ptr()));
			text.strcat(Bytes(c, label(c, 0x830 + 4 * u32(self.ocean_coverage().get()))));
			text.strcat(Bytes(c, ::civ3::source_literals::str_close_paren.ptr()));
			style(c, self, chosen_colour);
		} else {
			style(c, self, plain_colour);
		}
		const uint32_t font = civ3::ui::font_get_at(c, 0, 0xc, 0, 0).addr;
		civ3::direct<civ3::engine::surface_draw_text_centered_at_with_font>(c, self.form().surface(), civ3::DrawingFont(c, font), civ3::temp_str(c).addr, u32(x + 0x25), 0x15e, length(c, civ3::temp_str(c).addr));
	}
	// The random.
	spot(c, self, 0x95, 0x16d, 0x2d5, 0x14, S::spot_landmass_random);
	const bool chosen = shown == 9, hovered = self.hovered() - S::spot_landmass == 9;
	style(c, self, colour_of(chosen, hovered));
	draw(c, self, round_button(c, state_of(chosen, hovered)), 0x1d6, 0x16d);
	const int32_t h = DrawingFont(c, self.choice_font().get()).baseline_height();
	heading(c, 0x884, [&](uint32_t text) {
		civ3::direct<civ3::engine::surface_draw_text_at>(c, self.form().surface(), civ3::DrawingFont(c, self.choice_font().get()), text, 0x1ef, u32(0x182 - (h + 0x14) / 2), length(c, text));
	});
	style(c, self, plain_colour);
}

void world_setup_draw_climate(rc::Cpu& c, WorldSetup self) {
	using S = WorldSetup;
	draw_picture(c, self, self.climate_pictures(), picture_of(self.aridity()), 0x37, 0x848);
	draw_row(c, self, self.climate_buttons(), 0x55, S::spot_climate, 0x84c,
	         [&](int32_t k) { return self.aridity() == k; });
	// The random of all three, chosen where all three are random.
	const int32_t spot_random = S::spot_climate + 3;
	spot(c, self, 0x53, 0x2a1, 0x354, 0x14, spot_random);
	const auto all_random = [&] {
		return self.age() == S::random_choice && self.temperature() == S::random_choice &&
		       self.aridity() == S::random_choice;
	};
	const bool hovered = self.hovered() == spot_random;
	style(c, self, all_random() ? chosen_colour : hovered ? hovered_colour : plain_colour);
	draw(c, self, round_button(c, state_of(all_random(), hovered)), 0x1d6, 0x2a1);
	const int32_t h = DrawingFont(c, self.choice_font().get()).baseline_height();
	heading(c, 0x884, [&](uint32_t text) {
		civ3::direct<civ3::engine::surface_draw_text_at>(c, self.form().surface(), civ3::DrawingFont(c, self.choice_font().get()), text, 0x1ef, u32(0x2aa - h / 2), length(c, text));
	});
	style(c, self, plain_colour);
}

void world_setup_draw_temperature(rc::Cpu& c, WorldSetup self) {
	using S = WorldSetup;
	// Its pictures and buttons are in the order opposite its choices'.
	const int32_t shown = self.temperature() == S::random_choice ? 0 : 2 - self.temperature();
	draw_picture(c, self, self.temperature_pictures(), shown, 0x169, 0x858);
	draw_row(c, self, self.temperature_buttons(), 0x187, S::spot_temperature, 0x85c,
	         [&](int32_t k) { return 2 - self.temperature() == k; });
	style(c, self, plain_colour);
}

void world_setup_draw_age(rc::Cpu& c, WorldSetup self) {
	using S = WorldSetup;
	draw_picture(c, self, self.age_pictures(), picture_of(self.age()), 0x29b, 0x868);
	draw_row(c, self, self.age_buttons(), 0x2b9, S::spot_age, 0x86c, [&](int32_t k) { return self.age() == k; });
	style(c, self, plain_colour);
}

} // namespace civ3::ui

CIV3_ADAPTER(world_setup_construct, civ3::ui::world_setup_construct);
CIV3_ADAPTER(world_setup_destruct, civ3::ui::world_setup_destruct);
CIV3_ADAPTER(world_setup_delete, civ3::ui::world_setup_delete);
CIV3_ADAPTER(world_setup_delete_from_surface, civ3::ui::world_setup_delete_from_surface);
CIV3_ADAPTER(world_setup_release_art, civ3::ui::world_setup_release_art);
CIV3_ADAPTER(world_setup_draw, civ3::ui::world_setup_draw);
CIV3_ADAPTER(world_setup_draw_sizes, civ3::ui::world_setup_draw_sizes);
CIV3_ADAPTER(world_setup_draw_barbarians, civ3::ui::world_setup_draw_barbarians);
CIV3_ADAPTER(world_setup_draw_landmass, civ3::ui::world_setup_draw_landmass);
CIV3_ADAPTER(world_setup_draw_climate, civ3::ui::world_setup_draw_climate);
CIV3_ADAPTER(world_setup_draw_temperature, civ3::ui::world_setup_draw_temperature);
CIV3_ADAPTER(world_setup_draw_age, civ3::ui::world_setup_draw_age);
