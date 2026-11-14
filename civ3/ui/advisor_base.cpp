// The advisors' base class (civ3/include/civ3/ui/advisor_base.h).

#include "civ3/ui/advisor_base.h"

#include <cstring>

#include "civ3/crt/runtime.h"
#include "civ3/override.h"
#include "civ3/ui/screen_lifetimes.h"
#include "civ3/ui/advisors_form.h"

CIV3_HAND_WRITTEN(play_sound_effect);
CIV3_RECOMPILED(mp_poll);
CIV3_HAND_WRITTEN(sprite_draw);
CIV3_HAND_WRITTEN(font_get);
CIV3_HAND_WRITTEN(surface_set_font);
CIV3_HAND_WRITTEN(surface_set_style0);
CIV3_HAND_WRITTEN(surface_draw_wrapped_at);
CIV3_HAND_WRITTEN(surface_text_width);
CIV3_HAND_WRITTEN(surface_draw_text);
CIV3_HAND_WRITTEN(text_buffer_check_ptr);
CIV3_HAND_WRITTEN(feedback_on);
CIV3_HAND_WRITTEN(feedback_play);

namespace civ3::ui {

namespace {

constexpr uint32_t label_more = 0x4a0;  // "More"

int32_t kind(rc::Cpu& c, Advisor self) { return static_cast<int32_t>(call_virtual(c, self.addr, Advisor::kind_slot)); }

uint32_t now(rc::Cpu& c) { return call_import(c, imports::timeGetTime); }

bool on_word_box(int32_t x, int32_t y) { return x >= 0x32c && x <= 0x3ea && y >= 0x75 && y <= 0xef; }

void say_next(rc::Cpu& c, Advisor self) { direct<advisor_advice>(c, AdvisorWords(c, globals::advisor_words), kind(c, self)); }

} // namespace

uint32_t advisor_word(rc::Cpu&, AdvisorWords self, int32_t advisor) {
	return advisor == 6 ? 0 : self.addr + 0x108 + static_cast<uint32_t>(advisor) * 0x100;
}

void advisor_click(rc::Cpu& c, Advisor self, int32_t x, int32_t y) {
	if (kind(c, self) == 6 || !on_word_box(x, y)) return;
	call(c, civ3_play_sound_effect, {0x13});
	self.said_at() = now(c);
	self.fading() = 0;
	// Its callers read the upper parts of edx, its vtable where nothing below
	// leaves another (kept.toml).
	c.edx = self.form().window().vtable();
	say_next(c, self);
	self.fading() = 0;
	call_virtual(c, self.addr, Window::refresh);
	direct<window_refresh>(c, Form(c, globals::advisors));
}

void advisor_mouse_move(rc::Cpu& c, Advisor self, int32_t x, int32_t y) {
	direct<advisors_hover_tabs>(c, AdvisorsForm(c, globals::advisors), x, y);
	if (!call(c, civ3_feedback_on) || kind(c, self) == 6) return;
	if (!on_word_box(x, y)) {
		if (!self.mouse_away()) self.mouse_away() = -1;
		return;
	}
	if (!self.mouse_away()) return;
	self.mouse_away() = 0;
	if (call(c, civ3_feedback_on)) call(c, civ3_feedback_play, {globals::str_mouseoverleft});
}

void advisor_draw(rc::Cpu& c, Advisor self) {
	if (kind(c, self) == 6) return;
	const uint32_t surface = self.addr + Form::surface_at, temp = globals::temp_str;
	const auto font = [&](uint32_t style) { return call(c, civ3_font_get, {0xc, style, 0}); };
	const auto rgb565 = [&] { return call_virtual(c, rc::rd32(c.mem, globals::jgl), 0xb4) == 1; };
	const auto style = [&](uint32_t color) { call_method(c, civ3_surface_set_style0, surface, {color, ~0u, 2, 2}); };
	const auto append_to_temp = [&](uint32_t text) {
		rc::wr8(c.mem, temp, 0);
		copy_str(c, temp, text);
	};
	call_method(c, civ3_sprite_draw, globals::advisors + AdvisorsForm::word_box_sprite, {surface, 0x324, 0x6c, 0});
	const uint32_t bold = font(2), italic = font(1), plain = font(0);
	call_method(c, civ3_surface_set_font, surface, {plain, italic, bold, 0});
	if (!self.fading()) self.fade() = 0;
	// The fade's grey in the screen's format, with a solid colour's top bit.
	const uint32_t grey = static_cast<uint8_t>(self.fade());
	const uint32_t red = grey >> 3;
	const uint32_t high = rgb565() ? (red | 0xfff00000u) << 6 | grey >> 2 : (red | 0xffe00000u) << 5 | grey >> 3;
	style(high << 5 | grey >> 3);
	append_to_temp(direct<advisor_word>(c, AdvisorWords(c, globals::advisor_words), kind(c, self)));
	call_method(c, civ3_surface_draw_wrapped_at, surface, {temp, 0x32c, 0x75, 0xbe});

	// "More" in bold red, against the box's right.
	style(rgb565() ? 0x8000f800u : 0x80007c00u);
	call_method(c, civ3_surface_set_font, surface, {font(2), 0, 0, 0});
	append_to_temp(call_method(c, civ3_text_buffer_check_ptr, globals::text_buffer,
	                           {rc::rd32(c.mem, rc::rd32(c.mem, globals::text_labels) + label_more)}));
	const uint32_t width = call_method(c, civ3_surface_text_width, surface, {temp});
	call_method(c, civ3_surface_draw_text, surface,
	            {temp, 0x3e6 - width, 0xdf, static_cast<uint32_t>(std::strlen(ptr(c, temp)))});
	call_method(c, civ3_surface_set_font, surface, {font(0), 0, 0, 0});
	call_virtual(c, rc::rd32(c.mem, globals::jgl), 0xb4);
	style(0x80000000u);
}

int32_t advisor_poll(rc::Cpu& c, Advisor self) {
	call(c, civ3_mp_poll);
	if (now(c) - self.faded_at() > 0x32 && self.fading()) {
		const int32_t fade = self.fade() + 0x33;
		self.fade() = fade > 0xff ? 0xff : fade;
		if (fade >= 0xff) {
			self.fading() = 0;
			self.fade() = 0;
			say_next(c, self);
			self.said_at() = now(c);
			call(c, civ3_play_sound_effect, {0x13});
			call_virtual(c, self.addr, Window::refresh);
			direct<window_refresh>(c, Form(c, globals::advisors));
		} else {
			call_virtual(c, self.addr, Window::refresh);
		}
		self.faded_at() = now(c);
	}
	if (now(c) - self.said_at() > 0x1388 && !self.fading()) {
		self.fading() = 1;
		self.faded_at() = now(c);
	}
	return 1;
}

int32_t advisor_poll_jump(rc::Cpu& c, Advisor self) { return direct<advisor_poll>(c, self); }

bool advisor_shows_itself(rc::Cpu& c, Advisor self) {
	if (kind(c, self) != 6) {
		call(c, civ3_play_sound_effect, {0x15});
		self.said_at() = now(c);
		self.fading() = 0;
		say_next(c, self);
	}
	return kind(c, self) != 6;
}

void advisor_reset(rc::Cpu&, Advisor self) {
	self.said_at() = 0;
	self.faded_at() = 0;
	self.fade() = 0;
	self.fading() = 0;
}

void advisor_destruct(rc::Cpu& c, Advisor self) { destruct_advisor_base(c, self.addr); }

Advisor advisor_delete(rc::Cpu& c, Advisor self, uint32_t flags) {
	direct<advisor_destruct>(c, self);
	if (flags & 1) direct<crt::operator_delete>(c, gaddr<void>(self.addr));
	return self;
}

Advisor advisor_surface_delete(rc::Cpu& c, uint32_t surface, uint32_t flags) {
	return direct<advisor_delete>(c, Advisor(c, surface - Form::surface_at), flags);
}

bool advisor_may_close(rc::Cpu&, uint32_t) { return true; }
bool slot_answers_yes(rc::Cpu&, uint32_t) { return true; }
bool slot_answers_no(rc::Cpu&, uint32_t) { return false; }
int32_t screen_no_advisor(rc::Cpu&, uint32_t) { return 6; }

} // namespace civ3::ui

CIV3_ADAPTER(advisor_word, civ3::ui::advisor_word);
CIV3_ADAPTER(advisor_click, civ3::ui::advisor_click);
CIV3_ADAPTER(advisor_mouse_move, civ3::ui::advisor_mouse_move);
CIV3_ADAPTER(advisor_draw, civ3::ui::advisor_draw);
CIV3_ADAPTER(advisor_poll, civ3::ui::advisor_poll);
CIV3_ADAPTER(advisor_poll_jump, civ3::ui::advisor_poll_jump);
CIV3_ADAPTER(advisor_shows_itself, civ3::ui::advisor_shows_itself);
CIV3_ADAPTER(advisor_reset, civ3::ui::advisor_reset);
CIV3_ADAPTER(advisor_destruct, civ3::ui::advisor_destruct);
CIV3_ADAPTER(advisor_delete, civ3::ui::advisor_delete);
CIV3_ADAPTER(advisor_surface_delete, civ3::ui::advisor_surface_delete);
CIV3_ADAPTER(advisor_may_close, civ3::ui::advisor_may_close);
CIV3_ADAPTER(slot_answers_yes, civ3::ui::slot_answers_yes);
CIV3_ADAPTER(slot_answers_no, civ3::ui::slot_answers_no);
CIV3_ADAPTER(screen_no_advisor, civ3::ui::screen_no_advisor);
