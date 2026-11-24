// The advisors' base class (civ3/include/civ3/ui/advisor_base.h).

#include "civ3/ui/native/ui_styles.h"
#include "civ3/engine/native/text_alignment.h"
#include "civ3/engine/native/text_flow.h"
#include "civ3/engine/native/text_markup.h"
#include "civ3/engine/files.h"
#include "civ3/engine/native/feedback.h"
#include "civ3/guest/advisor_abi.h"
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

uint32_t now(rc::Cpu& c) { return platform::timer::milliseconds(c); }

bool on_word_box(int32_t x, int32_t y) { return x >= 0x32c && x <= 0x3ea && y >= 0x75 && y <= 0xef; }

void say_next(rc::Cpu& c, Advisor self) { direct<advisor_advice>(c, civ3::the_advisor_words(c), self.kind(c)); }

} // namespace

uint32_t advisor_word(rc::Cpu&, AdvisorWords self, int32_t advisor) {
	return advisor == 6 ? 0 : self.words()[static_cast<uint32_t>(advisor)].addr;
}

void advisor_click(rc::Cpu& c, Advisor self, int32_t x, int32_t y) {
	if (self.kind(c) == 6 || !on_word_box(x, y)) return;
	civ3::direct<civ3::game::play_sound_effect>(c, 0x13);
	self.said_at() = now(c);
	self.fading() = 0;
	// Its callers read the upper parts of edx, its vtable where nothing below
	// leaves another (kept.toml).
	advisor_abi::clicked_vtable(c, self.form().window().vtable());
	say_next(c, self);
	self.fading() = 0;
	::civ3::Window(c, self.addr).refresh(c);
	direct<window_refresh>(c, civ3::the_advisors(c).form());
}

void advisor_mouse_move(rc::Cpu& c, Advisor self, int32_t x, int32_t y) {
	direct<advisors_hover_tabs>(c, civ3::the_advisors(c), x, y);
	if (!direct<engine::feedback_on>(c) || self.kind(c) == 6) return;
	if (!on_word_box(x, y)) {
		if (!self.mouse_away()) self.mouse_away() = -1;
		return;
	}
	if (!self.mouse_away()) return;
	self.mouse_away() = 0;
	if (direct<engine::feedback_on>(c)) direct<engine::feedback_play>(c, ::civ3::source_literals::str_mouseoverleft.ptr());
}

void advisor_draw(rc::Cpu& c, Advisor self) {
	if (self.kind(c) == 6) return;
	const Surface surface = self.form().surface();
	const Bytes temp(c, civ3::temp_str(c).addr);
	const gaddr<const char> text = temp.ptr<const char>();
	const auto font = [&](uint32_t style) { return civ3::ui::font_get_at(c, 0, 0xc, style, 0).addr; };
	const auto style = [&](uint32_t color) { civ3::direct<civ3::engine::surface_set_style0>(c,
		surface, color, ~0u, 2, 2); };
	const auto append_to_temp = [&](uint32_t text) {
		temp.fill(0, 1);
		temp.strcpy(Bytes(c, text));
	};
	civ3::direct<civ3::engine::sprite_draw>(c, the_advisors(c).background_sprites()[9],
		surface, 0x324, 0x6c, civ3::Palette(c, 0));
	const uint32_t bold = font(2), italic = font(1), plain = font(0);
	civ3::direct<civ3::engine::surface_set_font>(c, surface, civ3::DrawingFont(c, plain),
		civ3::DrawingFont(c, italic), civ3::DrawingFont(c, bold), civ3::DrawingFont(c, 0));
	if (!self.fading()) self.fade() = 0;
	// The fade's grey, RGB555's, with a solid colour's top bit: the original
	// asks jgl's IsRGB565 (slot 0xb4) for it and for each colour after, even
	// black, which answers 0 (jgl/include/jgl/surface.h, SurfaceFormat).
	const uint32_t grey = static_cast<uint8_t>(self.fade());
	style(((grey >> 3 | 0xffe00000u) << 5 | grey >> 3) << 5 | grey >> 3);
	append_to_temp(direct<advisor_word>(c, civ3::the_advisor_words(c), self.kind(c)));
	civ3::direct<civ3::engine::surface_draw_wrapped_at>(c, surface, text, 0x32c, 0x75, 0xbe);

	// "More" in bold red, against the box's right.
	style(0x80007c00u);
	civ3::direct<civ3::engine::surface_set_font>(c, surface, civ3::DrawingFont(c, font(2)),
		civ3::DrawingFont(c, 0), civ3::DrawingFont(c, 0), civ3::DrawingFont(c, 0));
	append_to_temp(civ3::direct<civ3::engine::text_buffer_check_ptr>(c,
		civ3::the_text_buffer(c),
		civ3::text_labels(c)[label_more / sizeof(uint32_t)].get()).addr);
	const uint32_t width = civ3::direct<civ3::engine::surface_text_width>(c, surface, text);
	civ3::direct<civ3::engine::surface_draw_text>(c, surface, text, 0x3e6 - width, 0xdf,
		static_cast<int32_t>(temp.str().size()));
	civ3::direct<civ3::engine::surface_set_font>(c, surface, civ3::DrawingFont(c, font(0)),
		civ3::DrawingFont(c, 0), civ3::DrawingFont(c, 0), civ3::DrawingFont(c, 0));
	style(0x80000000u);
}

int32_t advisor_poll(rc::Cpu& c, Advisor self) {
	civ3::direct<civ3::net::poll>(c);
	if (now(c) - self.faded_at() > 0x32 && self.fading()) {
		const int32_t fade = self.fade() + 0x33;
		self.fade() = fade > 0xff ? 0xff : fade;
		if (fade >= 0xff) {
			self.fading() = 0;
			self.fade() = 0;
			say_next(c, self);
			self.said_at() = now(c);
			civ3::direct<civ3::game::play_sound_effect>(c, 0x13);
			::civ3::Window(c, self.addr).refresh(c);
			direct<window_refresh>(c, civ3::the_advisors(c).form());
		} else {
			::civ3::Window(c, self.addr).refresh(c);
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
	if (self.kind(c) != 6) {
		civ3::direct<civ3::game::play_sound_effect>(c, 0x15);
		self.said_at() = now(c);
		self.fading() = 0;
		say_next(c, self);
	}
	return self.kind(c) != 6;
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
	return direct<advisor_delete>(c, Advisor(c, Form::from_surface(Surface(c, surface)).addr), flags);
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
