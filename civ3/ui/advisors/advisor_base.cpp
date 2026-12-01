// The advisors' base class (civ3/include/civ3/ui/advisor_base.h).

#include "civ3/ui/ui_styles.h"
#include "civ3/engine/state.h"
#include "civ3/engine/text.h"
#include "civ3/engine/files.h"
#include "civ3/engine/startup.h"
#include "civ3/text.h"
#include "civ3/engine/drawing.h"
#include "civ3/engine/sprites.h"
#include "civ3/game/audio.h"
#include "civ3/game/labels.h"
#include "civ3/source_literals.h"
#include "platform/timer.h"
#include "civ3/net/poll.h"
#include "civ3/ui/advisor_base.h"

#include "civ3/crt/runtime.h"
#include "civ3/exe_names.h"
#include "civ3/engine/window.h"
#include "civ3/ui/game_popup.h"
#include "civ3/ui/radio_list.h"
#include "civ3/ui/scroll_bar.h"
#include "civ3/ui/advisors_form.h"
#include "civ3/game/state.h"
#include "civ3/ui/state.h"

namespace civ3::ui {

namespace {

constexpr uint32_t label_more = 0x4a0;  // "More"

uint32_t now() { return platform::timer::milliseconds(); }

bool on_word_box(int32_t x, int32_t y) { return x >= 0x32c && x <= 0x3ea && y >= 0x75 && y <= 0xef; }

void say_next(Advisor* self) { the_advisor_words().advice(self->kind()); }

} // namespace

} // namespace civ3::ui

char* civ3::AdvisorWords::word(int32_t advisor) {
	AdvisorWords* self = this;
	return advisor == 6 ? 0 : self->words[advisor].ptr();
}


void civ3::Advisor::word_box_click(int32_t x, int32_t y) {
	Advisor* self = this;
	if (self->kind() == 6 || !ui::on_word_box(x, y)) return;
	civ3::game::play_sound_effect(civ3::game_state, 0x13);
	self->said_at = ui::now();
	self->fading = 0;
	// Its callers read the upper parts of edx, its vtable where nothing below
	// leaves another (kept.toml).
	ui::say_next(self);
	self->fading = 0;
	static_cast<::civ3::Window*>(self)->refresh();
	ui::window_refresh(&the_advisors());
}


void civ3::Advisor::word_box_move(int32_t x, int32_t y) {
	Advisor* self = this;
	the_advisors().hover_tabs(x, y);
	if (!engine::feedback_on() || self->kind() == 6) return;
	if (!ui::on_word_box(x, y)) {
		if (!self->mouse_away) self->mouse_away = -1;
		return;
	}
	if (!self->mouse_away) return;
	self->mouse_away = 0;
	if (engine::feedback_on()) engine::feedback_play(::civ3::source_literals::str_mouseoverleft.ptr());
}


void civ3::Advisor::paint() {
	Advisor* self = this;
	if (self->kind() == 6) return;
	Surface* surface = self;
	const char* const text = civ3::temp_str().ptr();
	const auto font = [&](uint32_t style) { return civ3::ui::font_get(0xc, style); };
	const auto style = [&](uint32_t color) { surface->Surface::set_style0(color, ~0u, 2, 2); };
	const auto append_to_temp = [&](char* text) {
		civ3::temp_str()[0] = 0;
		civ3::temp_str().assign(cstr::view(text));
	};
	the_advisors().background_sprites[9].draw(surface, 0x324, 0x6c, nullptr);
	DrawingFont* bold = font(2), *italic = font(1), *plain = font(0);
	surface->Surface::set_font(plain, italic, bold, nullptr);
	if (!self->fading) self->fade = 0;
	// The fade's grey, RGB555's, with a solid colour's top bit: the original
	// asks jgl's IsRGB565 (slot 0xb4) for it and for each colour after, even
	// black, which answers 0 (jgl/include/jgl/surface.h, SurfaceFormat).
	const uint32_t grey = static_cast<uint8_t>(self->fade);
	style(((grey >> 3 | 0xffe00000u) << 5 | grey >> 3) << 5 | grey >> 3);
	append_to_temp(the_advisor_words().word(self->kind()));
	surface->Surface::draw_wrapped_at(text, 0x32c, 0x75, 0xbe);

	// "More" in bold red, against the box's right.
	style(0x80007c00u);
	surface->Surface::set_font(font(2), nullptr, nullptr, nullptr);
	append_to_temp(civ3::the_text_buffer().check_ptr(civ3::text_labels()[ui::label_more / sizeof(uint32_t)]));
	const uint32_t width = surface->Surface::text_width(text);
	surface->Surface::draw_text(text, 0x3e6 - width, 0xdf, static_cast<int32_t>(civ3::temp_str().size()));
	surface->Surface::set_font(font(0), nullptr, nullptr, nullptr);
	style(0x80000000u);
}


int32_t civ3::Advisor::poll_words() {
	Advisor* self = this;
	civ3::net::poll();
	if (ui::now() - self->faded_at > 0x32 && self->fading) {
		const int32_t fade = self->fade + 0x33;
		self->fade = fade > 0xff ? 0xff : fade;
		if (fade >= 0xff) {
			self->fading = 0;
			self->fade = 0;
			ui::say_next(self);
			self->said_at = ui::now();
			civ3::game::play_sound_effect(civ3::game_state, 0x13);
			static_cast<::civ3::Window*>(self)->refresh();
			ui::window_refresh(&the_advisors());
		} else {
			static_cast<::civ3::Window*>(self)->refresh();
		}
		self->faded_at = ui::now();
	}
	if (ui::now() - self->said_at > 0x1388 && !self->fading) {
		self->fading = 1;
		self->faded_at = ui::now();
	}
	return 1;
}


int32_t civ3::Advisor::poll_jump() {
	Advisor* self = this;
	return self->poll_words();
}

uint8_t civ3::Advisor::show_self() {
	Advisor* self = this;
	if (self->kind() != 6) {
		civ3::game::play_sound_effect(civ3::game_state, 0x15);
		self->said_at = ui::now();
		self->fading = 0;
		ui::say_next(self);
	}
	return self->kind() != 6;
}


void civ3::Advisor::advisor_screen_made() {
	Advisor* self = this;
	self->said_at = 0;
	self->faded_at = 0;
	self->fade = 0;
	self->fading = 0;
}


// Its destructor (0x004fc730) only ends its sprite and its form.
void civ3::Advisor::delete_instance(uint32_t flags) {
	Advisor* self = this;
	self->~Advisor();
	if (flags & 1) crt::operator_delete(self);
}

void civ3::Advisor::delete_owned(uint32_t flags) {
	Surface* surface = static_cast<civ3::Surface*>(this);
	static_cast<Advisor*>(Form::from_surface(surface))->Advisor::delete_instance(flags);
}

namespace civ3::ui {

bool advisor_may_close(uint32_t) { return true; }
bool slot_answers_yes(uint32_t) { return true; }
bool slot_answers_no(uint32_t) { return false; }
int32_t screen_no_advisor(uint32_t) { return 6; }

} // namespace civ3::ui

