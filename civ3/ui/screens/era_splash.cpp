// The splash of a new era (civ3/include/civ3/ui/era_splash.h).

#include "civ3/game/unit_state.h"
#include "civ3/engine/state.h"
#include "civ3/guest/global.h"
#include "civ3/ui/ui_styles.h"
#include "civ3/engine/drawing.h"
#include "civ3/engine/window.h"
#include "civ3/engine/files.h"
#include "civ3/engine/snippets.h"
#include "civ3/engine/sprites.h"
#include "civ3/engine/text.h"
#include "civ3/ui/popup.h"
#include "civ3/game/audio.h"
#include "civ3/ui/error_message.h"
#include "civ3/image_strings.h"
#include "civ3/game/labels.h"
#include "civ3/ui/main_screen.h"
#include "civ3/ui/era_splash.h"
#include "civ3/ui/advisors_form.h"
#include "civ3/ui/list_box.h"
#include "civ3/ui/list_part.h"
#include "civ3/ui/radio_list.h"
#include "civ3/source_literals.h"
#include "civ3/guest/override.h"
#include "civ3/text.h"

namespace {
namespace source_literals {

CIV3_STRING(str_era_splash_prefix, "ERA_SPLASH_");
CIV3_STRING(str_tech_new_era, "TECH_NEW_ERA");

} // namespace source_literals
} // namespace

#include "platform/timer.h"
#include "civ3/net/poll.h"

#include "civ3/crt/runtime.h"
#include "civ3/crt/strings.h"
#include "civ3/game/biq/era.h"
#include "civ3/game/biq/government.h"
#include "civ3/game/paths.h"
#include "civ3/game/player.h"
#include "civ3/game/scenario.h"
#include "civ3/ui/front_end.h"
#include "civ3/ui/game_popup.h"
#include "civ3/ui/controls.h"
#include "civ3/game/state.h"
#include "civ3/ui/state.h"

#include <cstring>

namespace civ3::ui {

namespace {

// The science advisor, which choice 0 opens.
constexpr uint32_t science_advisor = 5;
// The keys that close it and take the choice.
constexpr int32_t key_escape = 0x1b, key_return = 0xd;
// The fade's step and its end, and the next picture's share's bounds.
constexpr double fade_step = 0.0625, fade_end = 0.0, share_most = 0.9375;

void delete_sprite(Sprite*& picture) {
	if (Sprite* sprite = picture) {
		sprite->delete_with(1u);
		picture = nullptr;
	}
}

// The choice taken: the science advisor (choice 0) sets the screen
// player's research to its era's free tech and opens the advisor; the
// global splash's pictures go and it closes.
void take(bool advisor) {
	if (advisor) {
		Player* p = player(the_main_screen().screen_player);
		const int32_t tech = p->era_free_tech(true);
		Player* again = player(the_main_screen().screen_player);
		again->set_research(tech);
		the_advisors().open_advisor(static_cast<int32_t>(science_advisor));
	}
	EraSplash* g = &the_era_splash();
	delete_sprite(g->next_picture);
	delete_sprite(g->picture);
	g->close();
	g->end_modal();
}
void take_and_clear(bool advisor) {
	take(advisor);
	civ3::engine::form_reset(&the_era_splash());
}
bool advisor_chosen(EraSplash* self) {
	RadioList* list = &self->choices;
	return static_cast<uint32_t>(civ3::ui::list_box_selected_id(list->base())) == 0;
}

// A picture read into the surface and copied into a new sprite, put at
// `at`; whether it was read.
bool picture(Surface* surface, const char* name, Sprite*& at) {
	char* const path = the_scenario().resolve(name, true);
	if (engine::pcx_read(surface, path, nullptr, 0, 0x100, 1)) return false;
	Sprite* sprite = static_cast<Sprite*>(crt::operator_new(sizeof(Sprite)));
	at = sprite ? engine::sprite_construct(sprite) : sprite;
	int32_t w = 0, h = 0;
	if (JglSurface* drawing(surface->jgl_surface); drawing) {
		h = drawing->get_height();
		if (JglSurface* again(surface->jgl_surface); again) w = again->get_width();
	}
	engine::sprite_copy_surface(at, surface, 0, 0, w, h, 1, 1);
	return true;
}

} // namespace

} // namespace civ3::ui

void civ3::EraSplash::show(int32_t era) {
	EraSplash* self = this;

	TextReader reader_storage{};
	TextReader* reader = &reader_storage;
	Surface surface_storage{};
	Surface* surface = &surface_storage;
	civ3::FixedString<0x104> name{};
	civ3::FixedString<0x104> first_path{};
	civ3::FixedString<16> number{};
	engine::text_reader_construct(reader);
	engine::surface_construct(surface);
	self->era = era - 1;
	self->faded = 0;
	self->alpha = 1.0f;
	const int32_t sw = civ3::the_scenario().screen_width, sh = civ3::the_scenario().screen_height;
	civ3::engine::window_create(self, (sw - 0x29e) / 2, (sh - 0x280) / 2, 0x29e, 0x280, nullptr, 0x1000020, static_cast<civ3::Window*>(&civ3::the_main_screen()), nullptr, nullptr);
	Surface* canvas = self;
	JglSurface* drawing(canvas->jgl_surface);
	Clip* bounds = drawing ? drawing->bounds_rect() : nullptr;
	engine::surface_draw_sprite_frame(canvas, bounds, &the_popup_frame());
	engine::text_reader_init(reader, 0x820);

	Scenario* scenario = &the_scenario();
	const auto key_of = [&](int32_t k) {
		name[0] = 0;
		name.assign(::source_literals::str_era_splash_prefix.get());
		name.append(scenario->eras[k].civilopedia_entry.view());
	};
	const auto icons = [&] {
		return static_cast<const char*>(scenario->resolve(civ3::source_literals::str_pedia_icons.ptr(), true));
	};
	const auto read_name = [&] {
		name[0] = 0;
		name.assign_capped((engine::text_reader_read_line(reader)), 0x104);
	};
	key_of(era - 1);
	self->next_picture = nullptr;
	self->picture = nullptr;
	const char* const first = icons();
	if (engine::text_reader_open(reader, first, name.ptr())) {
		engine::text_param_string(0, icons(), -1, -1);
		engine::text_param_string(1, name.ptr(), -1, -1);
		ui::error_message(civ3::source_literals::str_pedia_icons_missing_entry.ptr(), 1);
	} else {
		read_name();
		first_path.assign_capped(name.data(), 0x104);
		ui::picture(surface, name.ptr(), self->picture);
		bool next = false;
		if (era < scenario->era_count) {
			key_of(era);
			if (!engine::text_reader_open(reader, icons(), name.ptr())) {
				read_name();
				next = ui::picture(surface, name.ptr(), self->next_picture);
			}
		}
		if (!next) {
			// Use the current era's picture again when the next one is unavailable.
			name[0] = 0;
			name.assign_capped(first_path.data(), 0x104);
			ui::picture(surface, name.ptr(), self->next_picture);
		}
	}

	// The text: the screen player's title and era, the script's
	// TECH_NEW_ERA1 or 2.
	const int32_t s = civ3::the_main_screen().screen_player;
	Player* p = player(s);
	const int32_t gov = p->government;
	const int32_t gender = p->leader_gender();
	char* const title = biq::government::leader_title(&leader_titles(), gov, gender);
	engine::text_param_string(0u, static_cast<const char*>(title), -1, -1);
	const int32_t own_era = player(the_main_screen().screen_player)->era;
	char* const era_name = scenario->researcher_name(static_cast<uint32_t>(own_era));
	engine::text_param_string(1u, static_cast<const char*>(era_name), -1, -1);
	temp_str()[0] = 0;
	temp_str().assign(::source_literals::str_tech_new_era.get());
	const int32_t r = static_cast<int32_t>(crt::rand()) % 2;
	crt::write_decimal(number.ptr(), (r & 0xffff) + 1);
	temp_str().append(number.view());
	const char* const script = static_cast<const char*>(scenario->resolve(civ3::image_strings::script_file(), true));
	if (!engine::text_reader_open(reader, script, temp_str().ptr())) {
		read_name();
		temp_str()[0] = 0;
	}
	engine::process_text_snippet(name.ptr(), temp_str().ptr());
	self->text[0] = 0;
	self->text.assign(temp_str().view());

	// The choices: the science advisor's label and the other's.
	RadioList* list = &self->choices;
	list->reset_list();
	ui::list_part_set_bounds(list->base(), 0xf, 0x22b, 0x118, 0x50, 0);
	const auto label = [&](uint32_t at) {
		civ3::temp_str()[0] = 0;
		char* const text = civ3::engine::text_buffer_check_ptr(&civ3::the_text_buffer(), static_cast<const char*>(text_labels()[static_cast<int32_t>(at / 4)]));
		civ3::temp_str().assign(cstr::view(text));
	};
	label(0x2c0);
	civ3::ui::choice_list_add(list->base(), civ3::temp_str().ptr(), 0);
	label(0x2bc);
	civ3::ui::choice_list_add(list->base(), civ3::temp_str().ptr(), 1);
	auto& radio_sprites = radio_button_sprites();
	list->images[0] = &radio_sprites[0];
	list->images[1] = &radio_sprites[2];
	list->images[2] = &radio_sprites[1];
	civ3::ui::list_part_select_id(list->base(), 1);
	list->on_choice = &ui::era_splash_answer;
	list->base()->attach_to(self, 0xf, 0x22b, 0x20);
	list->window()->close();

	// The buttons, OK (0) and close (1), with their sprites.
	const auto button = [&](Button* control, int32_t id, int32_t x, Sprite (&sprites)[3]) {
		Sprite* normal = &sprites[0];
		control->create_button(static_cast<const char*>(nullptr), id, x, 0x262, normal->width, normal->height, self, 0);
		for (uint32_t i = 0; i < 3; ++i) control->images[i] = &sprites[i];
		control->close();
	};
	button(&self->ok, 0, 0x26c, ok_button_sprites());
	button(&self->close_button, 1, 0x285, close_button_sprites());

	self->last_step = platform::timer::milliseconds();
	self->opened = platform::timer::milliseconds();
	civ3::game::play_sound_effect(0x28);
	civ3::ui::window_open(self, 0);
	self->ok.open(0u);
	self->close_button.open(0u);
	list->window()->open(0u);
	ui::close_popups(false);
	self->run(0, 0, 0);
	civ3::engine::surface_destruct(surface);
	civ3::engine::text_reader_base_destruct(reader);
}

void civ3::EraSplash::paint() {
	EraSplash* self = this;
	Surface* surface = self;
	JglSurface* drawing(surface->jgl_surface);
	Clip* bounds = drawing ? drawing->bounds_rect() : nullptr;
	engine::surface_draw_sprite_frame(surface, bounds, &the_popup_frame());
	if (self->picture && platform::timer::milliseconds() - self->opened < EraSplash::hold_ms)
		civ3::engine::sprite_draw_direct(self->picture, surface, 0xf, 0xf, nullptr);
	if (self->faded != 1 && self->picture && self->next_picture) {
		civ3::engine::sprite_draw(self->picture, surface, 0xf, 0xf, nullptr);
		// The next picture's share, 1 less the era's, held to its bounds.
		double share = 1.0 - static_cast<double>(self->alpha);
		if (!(ui::share_most < share)) {
			if (share <= ui::fade_end || std::isnan(share)) share = ui::fade_end;
		} else {
			share = ui::share_most;
		}
		const float tint = static_cast<float>(share);
		civ3::engine::sprite_draw_tinted(self->next_picture, surface, 0xf, 0xf, std::bit_cast<uint32_t>(tint), nullptr, 0);
	} else if (self->next_picture) {
		civ3::engine::sprite_draw_direct(self->next_picture, surface, 0xf, 0xf, nullptr);
	}
	DrawingFont* font = civ3::ui::font_get(0x10, 0);
	civ3::engine::surface_set_font(surface, font, nullptr, nullptr, nullptr);
	engine::surface_draw_wrapped_at(surface, static_cast<const char*>(self->text.ptr()), 0xf, 0x1fe, 0x280);
}

uint32_t civ3::EraSplash::on_key(int32_t, int32_t key) {
	EraSplash* self = this;
	if (key == ui::key_escape) {
		ui::delete_sprite(self->next_picture);
		ui::delete_sprite(self->picture);
		self->close();
		self->end_modal();
		civ3::engine::form_reset(self);
	} else if (key == ui::key_return) {
		ui::take_and_clear(ui::advisor_chosen(self));
	}
	return 1;
}

void civ3::EraSplash::command(int32_t id) {
	EraSplash* self = this;
	if (id == 1) civ3::ui::list_part_select_id(self->choices.base(), 1);
	ui::take_and_clear(ui::advisor_chosen(self));
}

uint32_t civ3::EraSplash::tick() {
	EraSplash* self = this;
	civ3::net::poll();
	if (platform::timer::milliseconds() - self->opened <= EraSplash::hold_ms || self->faded == 1) return 1;
	if (platform::timer::milliseconds() - self->last_step <= EraSplash::step_ms) return 1;
	const double alpha = static_cast<double>(self->alpha) - ui::fade_step;
	self->alpha = static_cast<float>(alpha);
	if (alpha == ui::fade_end) {
		self->alpha = 1.0f;
		self->faded = self->faded + 1;
	}
	self->refresh();
	self->last_step = platform::timer::milliseconds();
	return 1;
}

namespace civ3::ui {

uint32_t era_splash_answer(int32_t choice) {
	take(choice == 0);
	civ3::engine::form_reset(&the_era_splash());
	return 0;
}

} // namespace civ3::ui

// The splash's constructor: its form, its choices and its two buttons, the
// vtables of its window and surface, and no pictures.
civ3::EraSplash* civ3::ui::era_splash_construct(civ3::EraSplash* self) {
	civ3::engine::form_construct(self);
	civ3::ui::radio_list_construct(&self->choices, 1);
	civ3::ui::button_construct(&self->ok);
	civ3::ui::button_construct(&self->close_button);
	new (self) civ3::EraSplash;
	self->picture = nullptr;
	self->next_picture = nullptr;
	return self;
}
// Its destructor (0x00522f50): its vtables, its buttons (their destructors
// inlined, the last first), then its choices' (the radio list's own, its
// list part's and its form's) and its form.
uint32_t civ3::EraSplash::destruct() {
	EraSplash* self = this;
	new (self) civ3::EraSplash;
	for (Button* button : {&self->close_button, &self->ok})
		civ3::ui::button_destruct(button);
	RadioList* choices = &self->choices;
	civ3::ui::radio_list_destruct(choices->fixed_form());
	civ3::ui::list_part_destruct(choices->fixed_part());
	civ3::engine::form_destruct(choices->fixed_form());
	return civ3::engine::form_destruct(self);
}
// Its scalar deleting destructor, slot 0 of its vtable, and the same from
// its surface's (slot 0xc), which `this` 0x274 into the form is.
void civ3::EraSplash::delete_instance(uint32_t a0) {
	EraSplash* self = this;
	uint32_t flags = a0;
	destruct();
	if (flags & 1) civ3::crt::operator_delete(self);
}
void civ3::EraSplash::delete_owned(uint32_t a0) {
	Surface* surface = static_cast<civ3::Surface*>(this);
	static_cast<EraSplash*>(Form::from_surface(surface))->EraSplash::delete_instance(a0);
}

