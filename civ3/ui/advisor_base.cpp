// The advisors' base class (civ3/include/civ3/ui/advisor_base.h).

#include "civ3/ui/native/ui_styles.h"
#include "civ3/engine/native/text_alignment.h"
#include "civ3/engine/native/text_flow.h"
#include "civ3/engine/native/text_markup.h"
#include "civ3/engine/files.h"
#include "civ3/engine/native/feedback.h"
#include "civ3/guest/bytes.h"
#include "civ3/engine/native/drawing.h"
#include "civ3/engine/native/sprites.h"
#include "civ3/engine/native/text_fields.h"
#include "civ3/game/audio.h"
#include "civ3/game/labels.h"
#include "civ3/source_literals.h"
#include "platform/timer.h"
#include "civ3/net/poll.h"
#include "civ3/ui/advisor_base.h"

#include "civ3/crt/runtime.h"
#include "civ3/guest/override.h"
#include "civ3/ui/screen_lifetimes.h"
#include "civ3/ui/advisors_form.h"

namespace civ3::ui {

namespace {

constexpr uint32_t label_more = 0x4a0;  // "More"

uint32_t now() { return platform::timer::milliseconds(); }

bool on_word_box(int32_t x, int32_t y) { return x >= 0x32c && x <= 0x3ea && y >= 0x75 && y <= 0xef; }

void say_next(Advisor self) { advisor_advice(civ3::the_advisor_words(), self.kind()); }

} // namespace

gaddr<char> advisor_word(AdvisorWords self, int32_t advisor) {
	return advisor == 6 ? 0 : self.words()[static_cast<uint32_t>(advisor)].ptr();
}

void advisor_click(Advisor self, int32_t x, int32_t y) {
	if (self.kind() == 6 || !on_word_box(x, y)) return;
	civ3::game::play_sound_effect(0x13);
	self.said_at() = now();
	self.fading() = 0;
	// Its callers read the upper parts of edx, its vtable where nothing below
	// leaves another (kept.toml).
	say_next(self);
	self.fading() = 0;
	self.as<::civ3::Window>().refresh();
	window_refresh(civ3::the_advisors().form());
}

void advisor_mouse_move(Advisor self, int32_t x, int32_t y) {
	advisors_hover_tabs(civ3::the_advisors(), x, y);
	if (!engine::feedback_on() || self.kind() == 6) return;
	if (!on_word_box(x, y)) {
		if (!self.mouse_away()) self.mouse_away() = -1;
		return;
	}
	if (!self.mouse_away()) return;
	self.mouse_away() = 0;
	if (engine::feedback_on()) engine::feedback_play(::civ3::source_literals::str_mouseoverleft.ptr());
}

void advisor_draw(Advisor self) {
	if (self.kind() == 6) return;
	const Surface surface = self.form().surface();
	const Bytes temp = civ3::bytes_of(civ3::temp_str());
	const gaddr<const char> text = temp.ptr<const char>();
	const auto font = [&](uint32_t style) { return civ3::ui::font_get(0xc, style); };
	const auto style = [&](uint32_t color) { civ3::engine::surface_set_style0(surface, color, ~0u, 2, 2); };
	const auto append_to_temp = [&](gaddr<char> text) {
		temp.fill(0, 1);
		temp.strcpy(Bytes(text));
	};
	civ3::engine::sprite_draw(the_advisors().background_sprites()[9], surface, 0x324, 0x6c, civ3::Palette::none());
	const DrawingFont bold = font(2), italic = font(1), plain = font(0);
	civ3::engine::surface_set_font(surface, plain, italic, bold, civ3::DrawingFont::none());
	if (!self.fading()) self.fade() = 0;
	// The fade's grey, RGB555's, with a solid colour's top bit: the original
	// asks jgl's IsRGB565 (slot 0xb4) for it and for each colour after, even
	// black, which answers 0 (jgl/include/jgl/surface.h, SurfaceFormat).
	const uint32_t grey = static_cast<uint8_t>(self.fade());
	style(((grey >> 3 | 0xffe00000u) << 5 | grey >> 3) << 5 | grey >> 3);
	append_to_temp(advisor_word(civ3::the_advisor_words(), self.kind()));
	civ3::engine::surface_draw_wrapped_at(surface, text, 0x32c, 0x75, 0xbe);

	// "More" in bold red, against the box's right.
	style(0x80007c00u);
	civ3::engine::surface_set_font(surface, font(2), civ3::DrawingFont::none(), civ3::DrawingFont::none(), civ3::DrawingFont::none());
	append_to_temp(civ3::engine::text_buffer_check_ptr(civ3::the_text_buffer(), civ3::text_labels()[label_more / sizeof(uint32_t)].get()));
	const uint32_t width = civ3::engine::surface_text_width(surface, text);
	civ3::engine::surface_draw_text(surface, text, 0x3e6 - width, 0xdf, static_cast<int32_t>(temp.str().size()));
	civ3::engine::surface_set_font(surface, font(0), civ3::DrawingFont::none(), civ3::DrawingFont::none(), civ3::DrawingFont::none());
	style(0x80000000u);
}

int32_t advisor_poll(Advisor self) {
	civ3::net::poll();
	if (now() - self.faded_at() > 0x32 && self.fading()) {
		const int32_t fade = self.fade() + 0x33;
		self.fade() = fade > 0xff ? 0xff : fade;
		if (fade >= 0xff) {
			self.fading() = 0;
			self.fade() = 0;
			say_next(self);
			self.said_at() = now();
			civ3::game::play_sound_effect(0x13);
			self.as<::civ3::Window>().refresh();
			window_refresh(civ3::the_advisors().form());
		} else {
			self.as<::civ3::Window>().refresh();
		}
		self.faded_at() = now();
	}
	if (now() - self.said_at() > 0x1388 && !self.fading()) {
		self.fading() = 1;
		self.faded_at() = now();
	}
	return 1;
}

int32_t advisor_poll_jump(Advisor self) { return advisor_poll(self); }

bool advisor_shows_itself(Advisor self) {
	if (self.kind() != 6) {
		civ3::game::play_sound_effect(0x15);
		self.said_at() = now();
		self.fading() = 0;
		say_next(self);
	}
	return self.kind() != 6;
}

void advisor_reset(Advisor self) {
	self.said_at() = 0;
	self.faded_at() = 0;
	self.fade() = 0;
	self.fading() = 0;
}

void advisor_destruct(Advisor self) { destruct_advisor_base(self.as<Advisor>()); }

Advisor advisor_delete(Advisor self, uint32_t flags) {
	advisor_destruct(self);
	if (flags & 1) crt::operator_delete(self.ptr());
	return self;
}

Advisor advisor_surface_delete(Surface surface, uint32_t flags) {
	return advisor_delete(Form::from_surface(surface).as<Advisor>(), flags);
}

bool advisor_may_close(uint32_t) { return true; }
bool slot_answers_yes(uint32_t) { return true; }
bool slot_answers_no(uint32_t) { return false; }
int32_t screen_no_advisor(uint32_t) { return 6; }

} // namespace civ3::ui

